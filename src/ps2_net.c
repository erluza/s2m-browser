#include "ps2_net.h"
#include "route.h"

#include <tamtypes.h>
#include <kernel.h>
#include <delaythread.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <iopheap.h>
#include <sbv_patches.h>
#include <netman.h>
#include <ps2ip.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/select.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <unistd.h>

#undef lwip_fcntl
extern int lwip_fcntl(int fd, int cmd, int val);

#include "ps2_irx.h"
#include "s2m.h"

#define S2M_NET_MAX (1024 * 1024)

static int g_inited;
static int g_online;
static char g_proxy[256];
static char g_proxy_discovered[128];
static int g_proxy_mode = S2M_PROXY_HTTPS;
static int g_viewport = 720;

typedef struct {
    char domain[96];
    char path[96];
    char name[64];
    char value[256];
} S2M_Cookie;

static S2M_Cookie g_cookies[64];
static int g_ncookies;

static char *trim_dup(char *s)
{
    char *e;
    while (*s && isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

static int host_matches(const char *host, const char *domain)
{
    size_t hl = strlen(host), dl = strlen(domain);
    if (dl == 0 || hl < dl)
        return 0;
    if (strcasecmp(host + (hl - dl), domain) != 0)
        return 0;
    return hl == dl || host[hl - dl - 1] == '.';
}

static void cookie_add(const char *host, const char *header, int hlen)
{
    char line[512];
    char *semi;
    char *eq;
    char *name;
    char *value;
    char domain[96];
    char path[96];
    int i, max_age = -1;
    domain[0] = 0;
    path[0] = 0;
    if (hlen <= 0 || hlen >= (int)sizeof(line))
        return;
    memcpy(line, header, (size_t)hlen);
    line[hlen] = 0;
    while (hlen > 0 && (line[hlen - 1] == '\r' || line[hlen - 1] == '\n'))
        line[--hlen] = 0;
    semi = strchr(line, ';');
    if (semi != NULL) {
        char *opt = semi + 1;
        *semi = 0;
        while (*opt) {
            char *next = strchr(opt, ';');
            char *v;
            if (next != NULL)
                *next = 0;
            v = trim_dup(opt);
            if (strncasecmp(v, "Domain=", 7) == 0) {
                snprintf(domain, sizeof(domain), "%s", v + 7);
                if (domain[0] == '.')
                    memmove(domain, domain + 1, strlen(domain));
            } else if (strncasecmp(v, "Path=", 5) == 0) {
                snprintf(path, sizeof(path), "%s", v + 5);
            } else if (strncasecmp(v, "Max-Age=", 8) == 0) {
                max_age = atoi(v + 8);
            }
            if (next == NULL)
                break;
            opt = next + 1;
        }
    }
    eq = strchr(line, '=');
    if (eq == NULL)
        return;
    *eq = 0;
    name = trim_dup(line);
    value = trim_dup(eq + 1);
    if (*name == 0)
        return;
    if (domain[0] == 0)
        snprintf(domain, sizeof(domain), "%.95s", host);
    if (path[0] == 0)
        strcpy(path, "/");
    if (!host_matches(host, domain))
        return;
    for (i = 0; i < g_ncookies; ++i) {
        if (strcasecmp(g_cookies[i].domain, domain) == 0 &&
            strcmp(g_cookies[i].path, path) == 0 &&
            strcmp(g_cookies[i].name, name) == 0)
            break;
    }
    if (max_age == 0) {
        if (i < g_ncookies) {
            memmove(&g_cookies[i], &g_cookies[i + 1],
                    (size_t)(g_ncookies - i - 1) * sizeof(g_cookies[0]));
            g_ncookies--;
        }
        return;
    }
    if (i == g_ncookies) {
        if (g_ncookies >= (int)(sizeof(g_cookies) / sizeof(g_cookies[0])))
            i = 0;
        else
            g_ncookies++;
    }
    snprintf(g_cookies[i].domain, sizeof(g_cookies[i].domain), "%s", domain);
    snprintf(g_cookies[i].path, sizeof(g_cookies[i].path), "%s", path);
    snprintf(g_cookies[i].name, sizeof(g_cookies[i].name), "%s", name);
    snprintf(g_cookies[i].value, sizeof(g_cookies[i].value), "%s", value);
}

static void cookie_header(const char *host, const char *path, char *out, int cap)
{
    int i, used = 0;
    out[0] = 0;
    for (i = 0; i < g_ncookies && used < cap - 1; ++i) {
        size_t pl = strlen(g_cookies[i].path);
        int n;
        if (!host_matches(host, g_cookies[i].domain))
            continue;
        if (pl > 0 && strncmp(path, g_cookies[i].path, pl) != 0)
            continue;
        n = snprintf(out + used, (size_t)(cap - used), "%s%s=%s",
                     used ? "; " : "", g_cookies[i].name, g_cookies[i].value);
        if (n <= 0)
            break;
        used += n;
    }
}

void s2m_ps2_net_clear_cookies(void)
{
    g_ncookies = 0;
}

static void seterr(char *err, int cap, const char *fmt, ...)
{
    va_list ap;
    if (err == NULL || cap <= 0)
        return;
    va_start(ap, fmt);
    vsnprintf(err, (size_t)cap, fmt, ap);
    va_end(ap);
}

static int wait_link(int ms)
{
    int i;
    for (i = 0; i < ms / 100; ++i) {
        if (NetManIoctl(NETMAN_NETIF_IOCTL_GET_LINK_STATUS, NULL, 0, NULL, 0) ==
            NETMAN_NETIF_ETH_LINK_STATE_UP)
            return 0;
        DelayThread(100000);
    }
    return -1;
}

static int wait_dhcp(int ms)
{
    int i;
    for (i = 0; i < ms / 100; ++i) {
        t_ip_info info;
        if (ps2ip_getconfig("sm0", &info) >= 0) {
            if (info.dhcp_status == DHCP_STATE_BOUND ||
                (info.dhcp_enabled && info.ipaddr.s_addr != 0))
                return 0;
        }
        DelayThread(100000);
    }
    return -1;
}

void s2m_ps2_net_set_proxy(const char *proxy)
{
    snprintf(g_proxy, sizeof(g_proxy), "%s", proxy != NULL ? proxy : "");
    if (strcasecmp(g_proxy, "auto") != 0)
        g_proxy_discovered[0] = 0;
}

void s2m_ps2_net_set_proxy_mode(int mode)
{
    if (mode < S2M_PROXY_OFF || mode > S2M_PROXY_ALL)
        mode = S2M_PROXY_HTTPS;
    g_proxy_mode = mode;
}

void s2m_ps2_net_set_viewport(int width)
{
    if (width >= 160 && width <= 1280)
        g_viewport = width;
}

void s2m_ps2_net_proxy_status(char *buf, int cap)
{
    char ep[280];
    if (buf == NULL || cap <= 0)
        return;
    s2m_route_format_proxy(g_proxy, g_proxy_discovered, ep, (int)sizeof(ep));
    snprintf(buf, (size_t)cap, "%s (%s)",
             s2m_route_mode_label(g_proxy_mode),
             ep[0] != 0 ? ep : "no proxy");
}

int s2m_ps2_net_discover_proxy(char *out, int cap, int timeout_ms)
{
    int fd;
    int bc = 1;
    struct sockaddr_in dst;
    struct sockaddr_in from;
    socklen_t fromlen = sizeof(from);
    t_ip_info info;
    fd_set rf;
    struct timeval tv;
    char rbuf[128];
    int n;
    int port = S2M_PROXY_DEFAULT_PORT;
    if (out != NULL && cap > 0)
        out[0] = 0;
    if (!g_online)
        return -1;
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return -1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &bc, sizeof(bc));

    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(S2M_PROXY_DISCOVER_PORT);
    dst.sin_addr.s_addr = (unsigned int)PP_HTONL(0xFFFFFFFFUL);
    sendto(fd, S2M_PROXY_DISCOVER_MAGIC, strlen(S2M_PROXY_DISCOVER_MAGIC), 0,
           (struct sockaddr *)&dst, sizeof(dst));

    if (ps2ip_getconfig("sm0", &info) >= 0 && info.ipaddr.s_addr != 0 &&
        info.netmask.s_addr != 0) {
        unsigned int bcast = (unsigned int)info.ipaddr.s_addr |
                             ~(unsigned int)info.netmask.s_addr;
        if (bcast != 0xFFFFFFFFu) {
            dst.sin_addr.s_addr = bcast;
            sendto(fd, S2M_PROXY_DISCOVER_MAGIC,
                   strlen(S2M_PROXY_DISCOVER_MAGIC), 0,
                   (struct sockaddr *)&dst, sizeof(dst));
        }
    }

    if (timeout_ms <= 0)
        timeout_ms = 250;
    FD_ZERO(&rf);
    FD_SET(fd, &rf);
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    n = select(fd + 1, &rf, NULL, NULL, &tv);
    if (n <= 0) {
        close(fd);
        return -1;
    }
    n = (int)recvfrom(fd, rbuf, sizeof(rbuf) - 1, 0,
                      (struct sockaddr *)&from, &fromlen);
    close(fd);
    if (n <= 0)
        return -1;
    rbuf[n] = 0;
    if (strncmp(rbuf, "S2M_PROXY_HERE", 14) != 0)
        return -1;
    {
        const char *p = strstr(rbuf, "port=");
        if (p != NULL) {
            int pv = atoi(p + 5);
            if (pv >= 1 && pv <= 65535)
                port = pv;
        }
    }
    {
        unsigned int fa = (unsigned int)ntohl(from.sin_addr.s_addr);
        snprintf(g_proxy_discovered, sizeof(g_proxy_discovered),
                 "%u.%u.%u.%u:%d",
                 (fa >> 24) & 0xFFu, (fa >> 16) & 0xFFu,
                 (fa >> 8) & 0xFFu, fa & 0xFFu, port);
    }
    if (out != NULL && cap > 0)
        snprintf(out, (size_t)cap, "%s", g_proxy_discovered);
    return 0;
}

int s2m_ps2_net_allows_url(const char *url, char *err, int errcap)
{
    int use_proxy = 0;
    if (s2m_route_decide(url, g_proxy_mode, g_proxy, g_proxy_discovered,
                         &use_proxy, err, errcap) == 0)
        return 1;
    if (g_online && strcasecmp(g_proxy, "auto") == 0 &&
        g_proxy_discovered[0] == 0 &&
        s2m_ps2_net_discover_proxy(NULL, 0, 250) == 0) {
        if (s2m_route_decide(url, g_proxy_mode, g_proxy, g_proxy_discovered,
                             &use_proxy, err, errcap) == 0)
            return 1;
    }
    return 0;
}

int s2m_ps2_net_ready(void)
{
    return g_online;
}

void s2m_ps2_net_info(char *buf, int cap)
{
    t_ip_info info;
    const ip_addr_t *dns;
    if (buf == NULL || cap <= 0)
        return;
    if (!g_online || ps2ip_getconfig("sm0", &info) < 0) {
        snprintf(buf, (size_t)cap, "offline");
        return;
    }
    dns = dns_getserver(0);
    snprintf(buf, (size_t)cap, "%u.%u.%u.%u  gw %u.%u.%u.%u  dns %u.%u.%u.%u",
             ip4_addr1((struct ip4_addr *)&info.ipaddr),
             ip4_addr2((struct ip4_addr *)&info.ipaddr),
             ip4_addr3((struct ip4_addr *)&info.ipaddr),
             ip4_addr4((struct ip4_addr *)&info.ipaddr),
             ip4_addr1((struct ip4_addr *)&info.gw),
             ip4_addr2((struct ip4_addr *)&info.gw),
             ip4_addr3((struct ip4_addr *)&info.gw),
             ip4_addr4((struct ip4_addr *)&info.gw),
             ip4_addr1((struct ip4_addr *)dns),
             ip4_addr2((struct ip4_addr *)dns),
             ip4_addr3((struct ip4_addr *)dns),
             ip4_addr4((struct ip4_addr *)dns));
}

int s2m_ps2_net_init(char *err, int errcap)
{
    struct ip4_addr ip, nm, gw;
    t_ip_info info;
    int r;

    if (g_inited) {
        if (g_online)
            return 0;
        if (wait_dhcp(5000) == 0) {
            g_online = 1;
            return 0;
        }
        seterr(err, errcap, "network offline");
        return -1;
    }

    SifLoadFileInit();
    SifInitIopHeap();
    sbv_patch_enable_lmb();

    r = SifExecModuleBuffer((void *)s2m_irx_dev9, s2m_irx_dev9_len, 0, NULL, NULL);
    (void)r;
    r = SifExecModuleBuffer((void *)s2m_irx_netman, s2m_irx_netman_len, 0, NULL, NULL);
    (void)r;
    r = SifExecModuleBuffer((void *)s2m_irx_smap, s2m_irx_smap_len, 0, NULL, NULL);
    (void)r;

    NetManInit();

    ip4_addr_set_zero(&ip);
    ip4_addr_set_zero(&nm);
    ip4_addr_set_zero(&gw);
    if (ps2ipInit(&ip, &nm, &gw) < 0) {
        seterr(err, errcap, "ps2ipInit failed");
        return -1;
    }
    g_inited = 1;

    if (ps2ip_getconfig("sm0", &info) < 0) {
        seterr(err, errcap, "sm0 not registered");
        return -1;
    }
    if (!info.dhcp_enabled) {
        info.dhcp_enabled = 1;
        ps2ip_setconfig(&info);
    }

    if (wait_link(10000) != 0) {
        seterr(err, errcap, "Ethernet link down");
        return -1;
    }
    if (wait_dhcp(12000) != 0) {
        g_online = 0;
        seterr(err, errcap, "DHCP timeout");
        return -1;
    }
    {
        struct ip4_addr dns;
        dns.addr = PP_HTONL(0x01010101UL); /* 1.1.1.1: PCSX2 DHCP DNS often dead */
        dns_setserver(0, (ip_addr_t *)&dns);
    }
    g_online = 1;
    if (strcasecmp(g_proxy, "auto") == 0 && g_proxy_discovered[0] == 0)
        s2m_ps2_net_discover_proxy(NULL, 0, 250);
    return 0;
}

/* ---------------------------------------------------------------- HTTP */

static const char *ci_find(const char *hay, const char *needle)
{
    size_t nl = strlen(needle);
    const char *p;
    for (p = hay; *p; ++p) {
        size_t i;
        int ok = 1;
        for (i = 0; i < nl; ++i) {
            char a = p[i], b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) { ok = 0; break; }
        }
        if (ok) return p;
    }
    return NULL;
}

static int send_all(int fd, const char *buf, int len)
{
    int off = 0;
    while (off < len) {
        int n = (int)send(fd, buf + off, (size_t)(len - off), 0);
        if (n <= 0)
            return -1;
        off += n;
    }
    return 0;
}

static char *dechunk(const char *body, int len, int *out_len)
{
    char *out = (char *)malloc((size_t)len + 1);
    int i = 0, o = 0;
    if (out == NULL)
        return NULL;
    while (i < len) {
        int sz = 0, any = 0, d;
        while (i < len) {
            if (body[i] >= '0' && body[i] <= '9')
                d = body[i] - '0';
            else if (body[i] >= 'a' && body[i] <= 'f')
                d = body[i] - 'a' + 10;
            else if (body[i] >= 'A' && body[i] <= 'F')
                d = body[i] - 'A' + 10;
            else
                break;
            sz = sz * 16 + d;
            any = 1;
            i++;
        }
        if (!any)
            break;
        while (i < len && body[i] != '\n')
            i++;
        if (i < len)
            i++;
        if (sz == 0)
            break;
        if (i + sz > len)
            sz = len - i;
        memcpy(out + o, body + i, (size_t)sz);
        o += sz;
        i += sz;
        while (i < len && (body[i] == '\r' || body[i] == '\n'))
            i++;
    }
    out[o] = 0;
    *out_len = o;
    return out;
}

static int parse_ipv4(const char *s, unsigned int *out)
{
    unsigned int v = 0;
    int part = 0, digits = 0;
    while (*s) {
        if (*s >= '0' && *s <= '9') {
            part = part * 10 + (*s - '0');
            if (part > 255)
                return -1;
            digits++;
        } else if (*s == '.') {
            if (digits == 0)
                return -1;
            v = (v << 8) | (unsigned int)part;
            part = 0;
            digits = 0;
        } else {
            return -1;
        }
        s++;
    }
    if (digits == 0)
        return -1;
    v = (v << 8) | (unsigned int)part;
    *out = htonl(v);
    return 0;
}

static int http_once(const char *method, const char *url,
                     const char *req_body, int req_body_len,
                     unsigned char **body, int *len,
                     char *final_url, int final_cap, char *location,
                     int location_cap, char *err, int errcap)
{
    S2M_RouteUrl u;
    int use_proxy = 0;
    struct sockaddr_in addr;
    struct hostent *he;
    unsigned int ip = 0;
    int fd;
    char req[4096];
    int reqlen;
    char *buf;
    int cap = 16384, total = 0;
    int header_end = -1;
    int status = 0;
    int content_length = -1;
    int chunked = 0;
    char *p;
    const char *he_end;
    char cookie[2048];
    char caps[128];
    if (location != NULL && location_cap > 0)
        location[0] = 0;

    if (s2m_route_parse_url(url, &u, err, errcap) != 0)
        return -1;
    if (s2m_route_decide(url, g_proxy_mode, g_proxy, g_proxy_discovered,
                         &use_proxy, err, errcap) != 0) {
        if (g_online && strcasecmp(g_proxy, "auto") == 0 &&
            g_proxy_discovered[0] == 0 &&
            s2m_ps2_net_discover_proxy(NULL, 0, 250) == 0 &&
            s2m_route_decide(url, g_proxy_mode, g_proxy, g_proxy_discovered,
                             &use_proxy, err, errcap) == 0) {
            /* discovered lazily */
        } else {
            return -1;
        }
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    {
        char connect_host[256];
        char connect_port[16];
        if (use_proxy) {
            if (!s2m_route_resolve_proxy(g_proxy, g_proxy_discovered,
                                         connect_host, (int)sizeof(connect_host),
                                         connect_port, (int)sizeof(connect_port))) {
                seterr(err, errcap, "proxy not configured");
                return -1;
            }
        } else {
            snprintf(connect_host, sizeof(connect_host), "%.*s",
                     (int)sizeof(connect_host) - 1, u.host);
            snprintf(connect_port, sizeof(connect_port), "%s", u.port);
        }
        addr.sin_port = htons((unsigned short)atoi(connect_port));
        if (parse_ipv4(connect_host, &ip) == 0) {
            addr.sin_addr.s_addr = ip;
        } else {
            he = gethostbyname(connect_host);
            if (he == NULL || he->h_addr_list == NULL || he->h_addr_list[0] == NULL) {
                struct ip4_addr dns;
                dns.addr = PP_HTONL(0x01010101UL);
                dns_setserver(0, (ip_addr_t *)&dns);
                he = gethostbyname(connect_host);
            }
            if (he == NULL || he->h_addr_list == NULL || he->h_addr_list[0] == NULL) {
                seterr(err, errcap, "DNS failed: %s", connect_host);
                return -1;
            }
            memcpy(&addr.sin_addr, he->h_addr_list[0], 4);
        }
    }
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        seterr(err, errcap, "socket failed");
        return -1;
    }
    {
        int flags = lwip_fcntl(fd, F_GETFL, 0);
        int rc;
        lwip_fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        rc = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
        if (rc < 0) {
            fd_set wf;
            struct timeval tv;
            FD_ZERO(&wf);
            FD_SET(fd, &wf);
            tv.tv_sec = 5;
            tv.tv_usec = 0;
            if (select(fd + 1, NULL, &wf, NULL, &tv) <= 0) {
                close(fd);
                if (use_proxy && strcasecmp(g_proxy, "auto") == 0)
                    g_proxy_discovered[0] = 0;
                seterr(err, errcap, use_proxy ? "proxy connect timeout" : "connect timeout");
                return -1;
            }
            {
                int soerr = 0;
                socklen_t sl = sizeof(soerr);
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl);
                if (soerr != 0) {
                    close(fd);
                    if (use_proxy && strcasecmp(g_proxy, "auto") == 0)
                        g_proxy_discovered[0] = 0;
                    seterr(err, errcap, "connect failed (%d)", soerr);
                    return -1;
                }
            }
        }
        lwip_fcntl(fd, F_SETFL, flags);
        {
            struct timeval tv;
            tv.tv_sec = 8;
            tv.tv_usec = 0;
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        }
    }

    cookie_header(u.host, u.path, cookie, (int)sizeof(cookie));
    if (use_proxy) {
        s2m_route_caps_header(g_viewport, caps, (int)sizeof(caps));
        reqlen = snprintf(req, sizeof(req),
                          "%s %s://%s%s HTTP/1.1\r\nHost: %s\r\n"
                          "User-Agent: S2M/%s\r\n"
                          "X-S2M-Client: S2M/%s\r\n"
                          "X-S2M-Caps: %s\r\n"
                          "Accept: */*\r\n"
                          "Accept-Encoding: identity\r\nConnection: close\r\n",
                          method, u.scheme, u.host_hdr, u.path, u.host_hdr,
                          S2M_VERSION, S2M_VERSION, caps);
    } else {
        reqlen = snprintf(req, sizeof(req),
                          "%s %s HTTP/1.1\r\nHost: %s\r\n"
                          "User-Agent: S2M/%s\r\nAccept: */*\r\n"
                          "Accept-Encoding: identity\r\nConnection: close\r\n",
                          method, u.path, u.host_hdr, S2M_VERSION);
    }
    if (cookie[0] && reqlen > 0 && reqlen < (int)sizeof(req))
        reqlen += snprintf(req + reqlen, sizeof(req) - (size_t)reqlen,
                           "Cookie: %s\r\n", cookie);
    if (req_body_len >= 0 && reqlen > 0 && reqlen < (int)sizeof(req))
        reqlen += snprintf(req + reqlen, sizeof(req) - (size_t)reqlen,
                           "Content-Type: application/x-www-form-urlencoded\r\n"
                           "Content-Length: %d\r\n", req_body_len);
    if (reqlen > 0 && reqlen < (int)sizeof(req))
        reqlen += snprintf(req + reqlen, sizeof(req) - (size_t)reqlen, "\r\n");
    if (reqlen >= (int)sizeof(req))
        reqlen = (int)sizeof(req) - 1;
    if (send_all(fd, req, reqlen) != 0) {
        close(fd);
        seterr(err, errcap, "send failed");
        return -1;
    }
    if (req_body_len > 0 &&
        send_all(fd, req_body, req_body_len) != 0) {
        close(fd);
        seterr(err, errcap, "send failed");
        return -1;
    }

    buf = (char *)malloc((size_t)cap);
    if (buf == NULL) {
        close(fd);
        seterr(err, errcap, "out of memory");
        return -1;
    }
    for (;;) {
        fd_set rf;
        struct timeval tv;
        int n;
        if (total >= S2M_NET_MAX)
            break;
        if (total == cap) {
            int ncap = cap * 2;
            char *nb;
            if (ncap > S2M_NET_MAX)
                ncap = S2M_NET_MAX;
            nb = (char *)realloc(buf, (size_t)ncap);
            if (nb == NULL)
                break;
            buf = nb;
            cap = ncap;
        }
        FD_ZERO(&rf);
        FD_SET(fd, &rf);
        tv.tv_sec = 8;
        tv.tv_usec = 0;
        n = select(fd + 1, &rf, NULL, NULL, &tv);
        if (n <= 0)
            break;
        n = (int)recv(fd, buf + total, (size_t)(cap - total), 0);
        if (n <= 0)
            break;
        total += n;
        if (header_end < 0) {
            int i;
            for (i = 0; i + 3 < total; ++i) {
                if (buf[i] == '\r' && buf[i + 1] == '\n' &&
                    buf[i + 2] == '\r' && buf[i + 3] == '\n') {
                    header_end = i + 4;
                    break;
                }
            }
            if (header_end >= 0) {
                char saved = buf[header_end];
                buf[header_end] = 0;
                sscanf(buf, "HTTP/%*s %d", &status);
                p = strstr(buf, "\r\n");
                while (p != NULL) {
                    p += 2;
                    if (p[0] == '\r' && p[1] == '\n')
                        break;
                    if (strncasecmp(p, "Content-Length:", 15) == 0)
                        content_length = atoi(p + 15);
                    else if (strncasecmp(p, "Transfer-Encoding:", 18) == 0 &&
                             ci_find(p, "chunked") != NULL)
                        chunked = 1;
                    else if (strncasecmp(p, "Location:", 9) == 0 &&
                             location != NULL && location_cap > 0) {
                        char *e = strstr(p, "\r\n");
                        char *v = p + 9;
                        int n = e != NULL ? (int)(e - v) : (int)strlen(v);
                        while (n > 0 && isspace((unsigned char)*v)) { v++; n--; }
                        while (n > 0 && isspace((unsigned char)v[n - 1])) n--;
                        snprintf(location, (size_t)location_cap, "%.*s",
                                 n > 0 ? n : 0, v);
                    } else if (strncasecmp(p, "Set-Cookie:", 11) == 0) {
                        char *e = strstr(p, "\r\n");
                        int n = e != NULL ? (int)(e - p - 11) : (int)strlen(p + 11);
                        cookie_add(u.host, p + 11, n);
                    }
                    p = strstr(p, "\r\n");
                }
                buf[header_end] = saved;
            }
        }
        if (header_end >= 0 && content_length >= 0 &&
            total - header_end >= content_length)
            break;
    }
    close(fd);
    if (header_end < 0) {
        free(buf);
        seterr(err, errcap, "no HTTP headers");
        return -1;
    }
    if (status == 0) {
        free(buf);
        seterr(err, errcap, "bad HTTP status");
        return -1;
    }
    if (final_url != NULL && final_cap > 0)
        snprintf(final_url, (size_t)final_cap, "%s", url);
    {
        int blen = total - header_end;
        if (content_length >= 0 && blen > content_length)
            blen = content_length;
        if (blen < 0)
            blen = 0;
        if (chunked) {
            char *dec = dechunk(buf + header_end, blen, &blen);
            free(buf);
            if (dec == NULL) {
                seterr(err, errcap, "chunk decode failed");
                return -1;
            }
            *body = (unsigned char *)dec;
        } else {
            char *out = (char *)malloc((size_t)blen + 1);
            if (out == NULL) {
                free(buf);
                seterr(err, errcap, "out of memory");
                return -1;
            }
            memcpy(out, buf + header_end, (size_t)blen);
            out[blen] = 0;
            free(buf);
            *body = (unsigned char *)out;
        }
        *len = blen;
    }
    (void)he_end;
    return status;
}

int s2m_ps2_http_post(const char *url, const char *post_body,
                      unsigned char **body, int *len,
                      char *final_url, int final_cap, char *err, int errcap)
{
    char current[1024];
    int redirects = 0;
    const char *method = "POST";
    const char *payload = post_body != NULL ? post_body : "";
    int payload_len = (int)strlen(payload);
    if (body == NULL || len == NULL || url == NULL)
        return -1;
    *body = NULL;
    *len = 0;
    snprintf(current, sizeof(current), "%s", url);
    for (;;) {
        char location[1024];
        char next[1024];
        int was_post = strcmp(method, "POST") == 0;
        int keep_post;
        int status = http_once(method, current, payload, payload_len,
                               body, len, final_url, final_cap,
                               location, (int)sizeof(location), err, errcap);
        if (status < 0)
            return -1;
        if (status == 301 || status == 302 || status == 303 ||
            status == 307 || status == 308) {
            keep_post = status == 307 || status == 308;
            if (location[0] == 0)
                return status;
            if (++redirects > 5) {
                free(*body);
                *body = NULL;
                *len = 0;
                seterr(err, errcap, "too many redirects");
                return -1;
            }
            if (s2m_url_join(current, location, next, (int)sizeof(next)) != 0) {
                free(*body);
                *body = NULL;
                *len = 0;
                seterr(err, errcap, "bad redirect URL");
                return -1;
            }
            free(*body);
            *body = NULL;
            *len = 0;
            snprintf(current, sizeof(current), "%s", next);
            if (was_post && !keep_post) {
                method = "GET";
                payload = "";
                payload_len = -1;
            }
            continue;
        }
        return status;
    }
}

int s2m_ps2_http_get(const char *url, unsigned char **body, int *len,
                     char *final_url, int final_cap, char *err, int errcap)
{
    char current[1024];
    int redirects = 0;
    if (body == NULL || len == NULL || url == NULL)
        return -1;
    *body = NULL;
    *len = 0;
    snprintf(current, sizeof(current), "%s", url);
    for (;;) {
        char location[1024];
        char next[1024];
        int status = http_once("GET", current, NULL, -1, body, len,
                               final_url, final_cap, location,
                               (int)sizeof(location), err, errcap);
        if (status < 0)
            return -1;
        if (status == 301 || status == 302 || status == 303 ||
            status == 307 || status == 308) {
            if (location[0] == 0)
                return status;
            if (++redirects > 5) {
                free(*body);
                *body = NULL;
                *len = 0;
                seterr(err, errcap, "too many redirects");
                return -1;
            }
            if (s2m_url_join(current, location, next, (int)sizeof(next)) != 0) {
                free(*body);
                *body = NULL;
                *len = 0;
                seterr(err, errcap, "bad redirect URL");
                return -1;
            }
            free(*body);
            *body = NULL;
            *len = 0;
            snprintf(current, sizeof(current), "%s", next);
            continue;
        }
        return status;
    }
    (void)redirects;
}
