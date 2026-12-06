#include "s2m.h"
#include "route.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <strings.h>

#ifdef _WIN32
#error "S2M host HTTP client needs POSIX sockets"
#endif

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#define S2M_MAX_HTTP (2 * 1024 * 1024)
#define S2M_MAX_HEADER 65536

static char g_http_proxy[256];
static int g_http_proxy_set;
static int g_http_proxy_mode = S2M_PROXY_HTTPS;
static int g_http_viewport = 640;

static const char *effective_proxy(void)
{
    if (g_http_proxy_set)
        return g_http_proxy;
    {
        const char *env = getenv("S2M_PROXY");
        return env != NULL ? env : "";
    }
}

void s2m_http_set_proxy(const char *proxy)
{
    g_http_proxy_set = 1;
    snprintf(g_http_proxy, sizeof(g_http_proxy), "%s",
             proxy != NULL ? proxy : "");
}

void s2m_http_set_proxy_mode(int mode)
{
    if (mode < S2M_PROXY_OFF || mode > S2M_PROXY_ALL)
        mode = S2M_PROXY_HTTPS;
    g_http_proxy_mode = mode;
}

void s2m_http_set_viewport(int width)
{
    if (width >= 160 && width <= 1280)
        g_http_viewport = width;
}

int s2m_http_allows_url(const char *url)
{
    int use_proxy = 0;
    return s2m_route_decide(url, g_http_proxy_mode, effective_proxy(),
                            NULL, &use_proxy, NULL, 0) == 0;
}

static void ms_timeout(struct timeval *tv, int ms)
{
    tv->tv_sec = ms / 1000;
    tv->tv_usec = (ms % 1000) * 1000;
}

static int connect_host(const char *host, const char *port, int timeout_ms,
                        char *err, int errcap)
{
    struct addrinfo hints, *res = NULL, *ai;
    int fd = -1;
    int rc;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    rc = getaddrinfo(host, port, &hints, &res);
    if (rc != 0 || res == NULL) {
        snprintf(err, (size_t)errcap, "DNS failed for %s", host);
        return -1;
    }
    for (ai = res; ai != NULL; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0)
            continue;
        {
            int flags = fcntl(fd, F_GETFL, 0);
            fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        }
        rc = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc < 0 && errno == EINPROGRESS) {
            fd_set wf;
            struct timeval tv;
            FD_ZERO(&wf);
            FD_SET(fd, &wf);
            ms_timeout(&tv, timeout_ms);
            rc = select(fd + 1, NULL, &wf, NULL, &tv);
            if (rc > 0) {
                int soerr = 0;
                socklen_t sl = sizeof(soerr);
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl);
                if (soerr == 0)
                    rc = 0;
                else {
                    close(fd);
                    fd = -1;
                    continue;
                }
            } else {
                close(fd);
                fd = -1;
                continue;
            }
        } else if (rc < 0) {
            close(fd);
            fd = -1;
            continue;
        }
        {
            int flags = fcntl(fd, F_GETFL, 0);
            fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
        }
        {
            struct timeval tv;
            ms_timeout(&tv, timeout_ms);
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        }
        break;
    }
    freeaddrinfo(res);
    if (fd < 0)
        snprintf(err, (size_t)errcap, "connect failed to %s:%s", host, port);
    return fd;
}

static int send_all(int fd, const char *buf, int len)
{
    int sent = 0;
    while (sent < len) {
        int n = (int)send(fd, buf + sent, (size_t)(len - sent), 0);
        if (n <= 0)
            return -1;
        sent += n;
    }
    return 0;
}

static const char *header_value(const char *headers, const char *name,
                                char *out, int cap)
{
    const char *p = headers;
    int nlen = (int)strlen(name);
    while (*p) {
        const char *eol = strstr(p, "\r\n");
        if (eol == NULL)
            eol = p + strlen(p);
        if (eol - p > nlen && strncasecmp(p, name, (size_t)nlen) == 0 &&
            p[nlen] == ':') {
            const char *v = p + nlen + 1;
            while (v < eol && (*v == ' ' || *v == '\t'))
                v++;
            int n = (int)(eol - v);
            if (n >= cap)
                n = cap - 1;
            memcpy(out, v, (size_t)n);
            out[n] = 0;
            return out;
        }
        p = eol;
        if (*p == 0)
            break;
        p += 2;
    }
    return NULL;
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

static int hexnum(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static char *dechunk(const char *body, int len, int *out_len)
{
    char *out = (char *)malloc((size_t)len + 1);
    int i = 0, o = 0;
    if (out == NULL)
        return NULL;
    while (i < len) {
        int sz = 0, any = 0, d;
        while (i < len && (d = hexnum((unsigned char)body[i])) >= 0) {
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

static int http_once(const char *method, const char *url,
                     const char *req_body, int req_body_len,
                     S2M_HttpResponse *r, char *next_url,
                     int next_cap, char *err, int errcap)
{
    S2M_RouteUrl u;
    int use_proxy = 0;
    char proxy_host[256];
    char proxy_port[16];
    char caps[128];
    int fd;
    char req[4096];
    int reqlen;
    char *buf = NULL;
    int cap = 16384, len = 0;
    int header_end = -1;
    int status = 0;
    int content_length = -1;
    int chunked = 0;
    char value[1024];
    char *body = NULL;
    int body_len = 0;
    const char *cfg_proxy = effective_proxy();

    if (s2m_route_parse_url(url, &u, err, errcap) != 0)
        return -1;
    if (s2m_route_decide(url, g_http_proxy_mode, cfg_proxy, NULL,
                         &use_proxy, err, errcap) != 0)
        return -1;
    if (use_proxy) {
        if (!s2m_route_resolve_proxy(cfg_proxy, NULL, proxy_host,
                                     (int)sizeof(proxy_host), proxy_port,
                                     (int)sizeof(proxy_port))) {
            snprintf(err, (size_t)errcap, "proxy not configured");
            return -1;
        }
        fd = connect_host(proxy_host, proxy_port, 8000, err, errcap);
    } else {
        fd = connect_host(u.host, u.port, 8000, err, errcap);
    }
    if (fd < 0)
        return -1;
    if (use_proxy) {
        s2m_route_caps_header(g_http_viewport, caps, (int)sizeof(caps));
        reqlen = snprintf(req, sizeof(req),
                          "%s %s://%s%s HTTP/1.1\r\n"
                          "Host: %s\r\n"
                          "User-Agent: S2M/%s\r\n"
                          "X-S2M-Client: S2M/%s\r\n"
                          "X-S2M-Caps: %s\r\n"
                          "Accept: text/html,text/plain;q=0.9,*/*;q=0.1\r\n"
                          "Accept-Encoding: identity\r\n"
                          "Connection: close\r\n",
                          method, u.scheme, u.host_hdr, u.path, u.host_hdr,
                          S2M_VERSION, S2M_VERSION, caps);
    } else {
        reqlen = snprintf(req, sizeof(req),
                          "%s %s HTTP/1.1\r\n"
                          "Host: %s\r\n"
                          "User-Agent: S2M/%s\r\n"
                          "Accept: text/html,text/plain;q=0.9,*/*;q=0.1\r\n"
                          "Accept-Encoding: identity\r\n"
                          "Connection: close\r\n",
                          method, u.path, u.host_hdr, S2M_VERSION);
    }
    if (req_body_len >= 0 && reqlen > 0 && reqlen < (int)sizeof(req)) {
        reqlen += snprintf(req + reqlen, sizeof(req) - (size_t)reqlen,
                           "Content-Type: application/x-www-form-urlencoded\r\n"
                           "Content-Length: %d\r\n", req_body_len);
    }
    if (reqlen > 0 && reqlen < (int)sizeof(req))
        reqlen += snprintf(req + reqlen, sizeof(req) - (size_t)reqlen, "\r\n");
    if (reqlen >= (int)sizeof(req))
        reqlen = (int)sizeof(req) - 1;
    if (send_all(fd, req, reqlen) != 0) {
        close(fd);
        snprintf(err, (size_t)errcap, "send failed");
        return -1;
    }
    if (req_body_len > 0 &&
        send_all(fd, req_body, req_body_len) != 0) {
        close(fd);
        snprintf(err, (size_t)errcap, "send failed");
        return -1;
    }
    buf = (char *)malloc((size_t)cap);
    if (buf == NULL) {
        close(fd);
        snprintf(err, (size_t)errcap, "out of memory");
        return -1;
    }
    for (;;) {
        int n;
        if (len >= S2M_MAX_HTTP + S2M_MAX_HEADER) {
            close(fd);
            free(buf);
            snprintf(err, (size_t)errcap, "response too large");
            return -1;
        }
        if (len == cap) {
            int ncap = cap * 2;
            char *nb;
            if (ncap > S2M_MAX_HTTP + S2M_MAX_HEADER)
                ncap = S2M_MAX_HTTP + S2M_MAX_HEADER;
            nb = (char *)realloc(buf, (size_t)ncap);
            if (nb == NULL)
                break;
            buf = nb;
            cap = ncap;
        }
        n = (int)recv(fd, buf + len, (size_t)(cap - len), 0);
        if (n <= 0)
            break;
        len += n;
        if (header_end < 0) {
            char *he = NULL;
            int i;
            for (i = 0; i + 3 < len; ++i) {
                if (buf[i] == '\r' && buf[i + 1] == '\n' &&
                    buf[i + 2] == '\r' && buf[i + 3] == '\n') {
                    he = buf + i + 4;
                    break;
                }
            }
            if (he != NULL) {
                header_end = (int)(he - buf);
                {
                    char *line_end = strstr(buf, "\r\n");
                    if (line_end != NULL) {
                        if (sscanf(buf, "HTTP/%*s %d", &status) != 1)
                            status = 0;
                    }
                }
                {
                    char *headers = buf;
                    char saved = buf[header_end];
                    buf[header_end] = 0;
                    if (header_value(headers, "Content-Length", value,
                                     (int)sizeof(value)) != NULL)
                        content_length = atoi(value);
                    if (header_value(headers, "Transfer-Encoding", value,
                                     (int)sizeof(value)) != NULL &&
                        ci_find(value, "chunked") != NULL)
                        chunked = 1;
                    if (header_value(headers, "Content-Type", value,
                                     (int)sizeof(value)) != NULL)
                        snprintf(r->content_type, sizeof(r->content_type),
                                 "%.*s", (int)sizeof(r->content_type) - 1, value);
                    if (header_value(headers, "Location", value,
                                     (int)sizeof(value)) != NULL) {
                        if (next_url != NULL && next_cap > 0)
                            snprintf(next_url, (size_t)next_cap, "%s", value);
                    }
                    buf[header_end] = saved;
                }
            }
        }
        if (header_end >= 0 && content_length >= 0 &&
            len - header_end >= content_length)
            break;
        if (header_end >= 0 && header_end > S2M_MAX_HEADER)
            break;
    }
    close(fd);
    if (header_end < 0) {
        free(buf);
        snprintf(err, (size_t)errcap, "no HTTP headers in response");
        return -1;
    }
    if (status == 0) {
        free(buf);
        snprintf(err, (size_t)errcap, "bad HTTP status line");
        return -1;
    }
    r->status = status;
    snprintf(r->final_url, sizeof(r->final_url), "%s", url);
    body_len = len - header_end;
    if (content_length >= 0 && body_len > content_length)
        body_len = content_length;
    if (body_len < 0)
        body_len = 0;
    if (chunked) {
        body = dechunk(buf + header_end, body_len, &body_len);
    } else {
        body = (char *)malloc((size_t)body_len + 1);
        if (body != NULL) {
            memcpy(body, buf + header_end, (size_t)body_len);
            body[body_len] = 0;
        }
    }
    free(buf);
    if (body == NULL) {
        snprintf(err, (size_t)errcap, "out of memory");
        return -1;
    }
    r->body = body;
    r->len = body_len;
    return 0;
}

int s2m_http_get(const char *url, S2M_HttpResponse *r, char *err, int errcap)
{
    char current[1024];
    int redirects = 0;
    char next[1024];
    if (r == NULL || url == NULL)
        return -1;
    memset(r, 0, sizeof(*r));
    if ((int)strlen(url) >= (int)sizeof(current)) {
        snprintf(err, (size_t)errcap, "URL too long");
        return -1;
    }
    strcpy(current, url);
    for (;;) {
        next[0] = 0;
        if (http_once("GET", current, NULL, -1, r, next,
                      (int)sizeof(next), err, errcap) != 0)
            return -1;
        if (r->status == 301 || r->status == 302 || r->status == 303 ||
            r->status == 307 || r->status == 308) {
            char joined[1024];
            s2m_http_free(r);
            if (next[0] == 0) {
                snprintf(err, (size_t)errcap, "redirect without Location");
                return -1;
            }
            if (s2m_url_join(current, next, joined, (int)sizeof(joined)) != 0) {
                snprintf(err, (size_t)errcap, "bad redirect URL");
                return -1;
            }
            if (++redirects > 5) {
                snprintf(err, (size_t)errcap, "too many redirects");
                return -1;
            }
            snprintf(current, sizeof(current), "%s", joined);
            continue;
        }
        return 0;
    }
}

int s2m_http_post(const char *url, const char *body, S2M_HttpResponse *r,
                  char *err, int errcap)
{
    char current[1024];
    int redirects = 0;
    const char *method = "POST";
    const char *payload = body != NULL ? body : "";
    int payload_len = (int)strlen(payload);
    char next[1024];
    if (r == NULL || url == NULL)
        return -1;
    memset(r, 0, sizeof(*r));
    if ((int)strlen(url) >= (int)sizeof(current)) {
        snprintf(err, (size_t)errcap, "URL too long");
        return -1;
    }
    strcpy(current, url);
    for (;;) {
        next[0] = 0;
        if (http_once(method, current, payload, payload_len, r, next,
                      (int)sizeof(next), err, errcap) != 0)
            return -1;
        if (r->status == 301 || r->status == 302 || r->status == 303 ||
            r->status == 307 || r->status == 308) {
            char joined[1024];
            int was_post = strcmp(method, "POST") == 0;
            int keep_post = r->status == 307 || r->status == 308;
            s2m_http_free(r);
            if (next[0] == 0) {
                snprintf(err, (size_t)errcap, "redirect without Location");
                return -1;
            }
            if (s2m_url_join(current, next, joined, (int)sizeof(joined)) != 0) {
                snprintf(err, (size_t)errcap, "bad redirect URL");
                return -1;
            }
            if (++redirects > 5) {
                snprintf(err, (size_t)errcap, "too many redirects");
                return -1;
            }
            snprintf(current, sizeof(current), "%s", joined);
            if (was_post && !keep_post) {
                method = "GET";
                payload = "";
                payload_len = -1;
            }
            continue;
        }
        return 0;
    }
}

void s2m_http_free(S2M_HttpResponse *r)
{
    if (r == NULL)
        return;
    free(r->body);
    r->body = NULL;
    r->len = 0;
}
