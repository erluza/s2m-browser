#include "ps2_net.h"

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
#include <unistd.h>

#undef lwip_fcntl
extern int lwip_fcntl(int fd, int cmd, int val);

#include "ps2_irx.h"
#include "s2m.h"

#define S2M_NET_MAX (1024 * 1024)

static int g_inited;
static int g_online;
static char g_proxy[160];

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
    return 0;
}

/* ---------------------------------------------------------------- HTTP */

typedef struct {
    char host[128];
    char port[8];
    char path[512];
} NetUrl;

static int parse_url(const char *url, NetUrl *u, char *err, int cap)
{
    const char *p, *slash;
    int n;
    memset(u, 0, sizeof(*u));
    if (url == NULL || strncasecmp(url, "http://", 7) != 0) {
        seterr(err, cap, "only http:// is supported");
        return -1;
    }
    p = url + 7;
    slash = strchr(p, '/');
    n = slash != NULL ? (int)(slash - p) : (int)strlen(p);
    if (n <= 0 || n >= (int)sizeof(u->host)) {
        seterr(err, cap, "bad host");
        return -1;
    }
    memcpy(u->host, p, (size_t)n);
    u->host[n] = 0;
    {
        char *colon = strrchr(u->host, ':');
        if (colon != NULL) {
            *colon = 0;
            snprintf(u->port, sizeof(u->port), "%s", colon + 1);
        } else {
            strcpy(u->port, "80");
        }
    }
    snprintf(u->path, sizeof(u->path), "%s", slash != NULL ? slash : "/");
    return 0;
}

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
    *out = v;
    return 0;
}

static int http_once(const char *url, unsigned char **body, int *len,
                     char *final_url, int final_cap, char *err, int errcap)
{
    NetUrl u;
    struct sockaddr_in addr;
    struct hostent *he;
    unsigned long ip;
    int fd;
    char req[1024];
    int reqlen;
    char *buf;
    int cap = 16384, total = 0;
    int header_end = -1;
    int status = 0;
    int content_length = -1;
    int chunked = 0;
    char *p;
    const char *he_end;

    if (parse_url(url, &u, err, errcap) != 0)
        return -1;

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    {
        char connect_host[128];
        char connect_port[8];
        if (g_proxy[0] != 0) {
            const char *colon = strrchr(g_proxy, ':');
            if (colon != NULL) {
                int n = (int)(colon - g_proxy);
                if (n >= (int)sizeof(connect_host))
                    n = (int)sizeof(connect_host) - 1;
                memcpy(connect_host, g_proxy, (size_t)n);
                connect_host[n] = 0;
                snprintf(connect_port, sizeof(connect_port), "%s", colon + 1);
            } else {
                snprintf(connect_host, sizeof(connect_host), "%s", g_proxy);
                strcpy(connect_port, "8080");
            }
        } else {
            snprintf(connect_host, sizeof(connect_host), "%s", u.host);
            snprintf(connect_port, sizeof(connect_port), "%s", u.port);
        }
        addr.sin_port = htons((unsigned short)atoi(connect_port));
        if (parse_ipv4(connect_host, (unsigned int *)&ip) == 0) {
            addr.sin_addr.s_addr = (unsigned int)ip;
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
                seterr(err, errcap, "connect timeout");
                return -1;
            }
            {
                int soerr = 0;
                socklen_t sl = sizeof(soerr);
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl);
                if (soerr != 0) {
                    close(fd);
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

    reqlen = snprintf(req, sizeof(req),
                      "GET %s%s%s HTTP/1.1\r\nHost: %s\r\n"
                      "User-Agent: S2M/%s\r\nAccept: */*\r\n"
                      "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
                      g_proxy[0] != 0 ? "http://" : "",
                      g_proxy[0] != 0 ? u.host : "",
                      u.path, u.host, S2M_VERSION);
    if (send_all(fd, req, reqlen) != 0) {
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
                    if (strncasecmp(p, "Content-Length:", 15) == 0)
                        content_length = atoi(p + 15);
                    else if (strncasecmp(p, "Transfer-Encoding:", 18) == 0 &&
                             ci_find(p, "chunked") != NULL)
                        chunked = 1;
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
        int status = http_once(current, body, len, final_url, final_cap,
                               err, errcap);
        if (status < 0)
            return -1;
        if (status == 301 || status == 302 || status == 303 ||
            status == 307 || status == 308) {
            /* http_once does not expose Location; keep the page on 3xx. */
            return status;
        }
        return status;
    }
    (void)redirects;
}
