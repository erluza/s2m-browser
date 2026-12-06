#include "route.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static void set_route_err(char *err, int cap, const char *fmt, ...)
{
    va_list ap;
    if (err == NULL || cap <= 0)
        return;
    va_start(ap, fmt);
    vsnprintf(err, (size_t)cap, fmt, ap);
    va_end(ap);
}

static const char *skip_ws(const char *s)
{
    while (*s && isspace((unsigned char)*s))
        s++;
    return s;
}

static void trim_copy(const char *src, char *dst, int cap)
{
    int n;
    if (dst == NULL || cap <= 0)
        return;
    dst[0] = 0;
    if (src == NULL)
        return;
    src = skip_ws(src);
    n = (int)strlen(src);
    while (n > 0 && isspace((unsigned char)src[n - 1]))
        n--;
    if (n >= cap)
        n = cap - 1;
    memcpy(dst, src, (size_t)n);
    dst[n] = 0;
}

static int valid_port(const char *s)
{
    int val = 0;
    const char *p;
    if (s == NULL || *s == 0)
        return 0;
    for (p = s; *p; ++p) {
        if (!isdigit((unsigned char)*p))
            return 0;
        val = val * 10 + (*p - '0');
        if (val > 65535)
            return 0;
    }
    return val >= 1;
}

int s2m_route_parse_url(const char *url, S2M_RouteUrl *u,
                        char *err, int errcap)
{
    const char *p;
    const char *sep;
    const char *hash;
    int alen, def_port;
    if (u == NULL)
        return -1;
    memset(u, 0, sizeof(*u));
    if (url == NULL || url[0] == 0) {
        set_route_err(err, errcap, "empty URL");
        return -1;
    }
    if (strncasecmp(url, "https://", 8) == 0) {
        strcpy(u->scheme, "https");
        u->is_https = 1;
        def_port = 443;
        p = url + 8;
    } else if (strncasecmp(url, "http://", 7) == 0) {
        strcpy(u->scheme, "http");
        u->is_https = 0;
        def_port = 80;
        p = url + 7;
    } else {
        set_route_err(err, errcap, "only http:// and https:// are supported");
        return -1;
    }

    sep = p;
    while (*sep && *sep != '/' && *sep != '?' && *sep != '#')
        sep++;
    alen = (int)(sep - p);
    if (alen <= 0 || alen >= (int)sizeof(u->host)) {
        set_route_err(err, errcap, "bad host");
        return -1;
    }
    memcpy(u->host, p, (size_t)alen);
    u->host[alen] = 0;

    {
        char *colon = strrchr(u->host, ':');
        if (colon != NULL) {
            if (!valid_port(colon + 1)) {
                set_route_err(err, errcap, "bad port");
                return -1;
            }
            *colon = 0;
            snprintf(u->port, sizeof(u->port), "%s", colon + 1);
        } else {
            snprintf(u->port, sizeof(u->port), "%d", def_port);
        }
    }
    if (u->host[0] == 0) {
        set_route_err(err, errcap, "bad host");
        return -1;
    }
    if ((u->is_https && strcmp(u->port, "443") == 0) ||
        (!u->is_https && strcmp(u->port, "80") == 0)) {
        snprintf(u->host_hdr, sizeof(u->host_hdr), "%s", u->host);
    } else {
        snprintf(u->host_hdr, sizeof(u->host_hdr), "%s:%s", u->host, u->port);
    }

    if (*sep == 0 || *sep == '#') {
        strcpy(u->path, "/");
    } else if (*sep == '?') {
        hash = strchr(sep, '#');
        if (hash != NULL) {
            int plen = (int)(hash - sep);
            if (plen >= (int)sizeof(u->path) - 1)
                plen = (int)sizeof(u->path) - 2;
            snprintf(u->path, sizeof(u->path), "/%.*s", plen, sep);
        } else {
            snprintf(u->path, sizeof(u->path), "/%.*s",
                     (int)sizeof(u->path) - 2, sep);
        }
    } else {
        hash = strchr(sep, '#');
        if (hash != NULL) {
            int plen = (int)(hash - sep);
            if (plen >= (int)sizeof(u->path))
                plen = (int)sizeof(u->path) - 1;
            memcpy(u->path, sep, (size_t)plen);
            u->path[plen] = 0;
        } else {
            snprintf(u->path, sizeof(u->path), "%.*s",
                     (int)sizeof(u->path) - 1, sep);
        }
    }
    return 0;
}

static int parse_host_port(const char *spec, char *host_out, int host_cap,
                           char *port_out, int port_cap)
{
    char tmp[256];
    const char *s;
    const char *slash;
    const char *colon;
    int n;
    trim_copy(spec, tmp, (int)sizeof(tmp));
    s = tmp;
    if (strncasecmp(s, "http://", 7) == 0)
        s += 7;
    else if (strncasecmp(s, "https://", 8) == 0)
        s += 8;
    slash = strchr(s, '/');
    n = slash != NULL ? (int)(slash - s) : (int)strlen(s);
    if (n <= 0)
        return 0;
    if (n >= (int)sizeof(tmp))
        n = (int)sizeof(tmp) - 1;
    memmove(tmp, s, (size_t)n);
    tmp[n] = 0;

    colon = strrchr(tmp, ':');
    if (colon != NULL) {
        int hlen = (int)(colon - tmp);
        if (hlen <= 0)
            return 0;
        if (hlen >= host_cap)
            hlen = host_cap - 1;
        memcpy(host_out, tmp, (size_t)hlen);
        host_out[hlen] = 0;
        if (valid_port(colon + 1)) {
            snprintf(port_out, (size_t)port_cap, "%s", colon + 1);
        } else if (colon[1] == 0) {
            snprintf(port_out, (size_t)port_cap, "%d", S2M_PROXY_DEFAULT_PORT);
        } else {
            return 0;
        }
    } else {
        snprintf(host_out, (size_t)host_cap, "%.*s", host_cap - 1, tmp);
        snprintf(port_out, (size_t)port_cap, "%d", S2M_PROXY_DEFAULT_PORT);
    }
    return host_out[0] != 0;
}

int s2m_route_resolve_proxy(const char *cfg_proxy,
                            const char *discovered_proxy,
                            char *host_out, int host_cap,
                            char *port_out, int port_cap)
{
    char clean[256];
    if (host_out != NULL && host_cap > 0)
        host_out[0] = 0;
    if (port_out != NULL && port_cap > 0)
        port_out[0] = 0;
    if (host_out == NULL || host_cap <= 0 || port_out == NULL || port_cap <= 0)
        return 0;
    trim_copy(cfg_proxy, clean, (int)sizeof(clean));
    if (clean[0] == 0 || strcasecmp(clean, "none") == 0 ||
        strcasecmp(clean, "off") == 0)
        return 0;
    if (strcasecmp(clean, "auto") == 0) {
        if (discovered_proxy == NULL || discovered_proxy[0] == 0)
            return 0;
        return parse_host_port(discovered_proxy, host_out, host_cap,
                               port_out, port_cap);
    }
    return parse_host_port(clean, host_out, host_cap, port_out, port_cap);
}

void s2m_route_format_proxy(const char *cfg_proxy,
                            const char *discovered_proxy,
                            char *out, int cap)
{
    char host[256];
    char port[16];
    if (out == NULL || cap <= 0)
        return;
    out[0] = 0;
    if (s2m_route_resolve_proxy(cfg_proxy, discovered_proxy,
                                host, (int)sizeof(host),
                                port, (int)sizeof(port))) {
        snprintf(out, (size_t)cap, "%s:%s", host, port);
    }
}

int s2m_route_decide(const char *url, int proxy_mode,
                     const char *cfg_proxy, const char *discovered_proxy,
                     int *use_proxy, char *err, int errcap)
{
    S2M_RouteUrl u;
    char host[256];
    char port[16];
    char clean[256];
    int has_proxy;
    if (use_proxy != NULL)
        *use_proxy = 0;
    if (s2m_route_parse_url(url, &u, err, errcap) != 0)
        return -1;
    if (proxy_mode < S2M_PROXY_OFF || proxy_mode > S2M_PROXY_ALL)
        proxy_mode = S2M_PROXY_HTTPS;

    if (proxy_mode == S2M_PROXY_OFF) {
        if (u.is_https) {
            set_route_err(err, errcap,
                          "HTTPS needs Proxy (Ctrl+P or Options)");
            return -1;
        }
        return 0;
    }

    has_proxy = s2m_route_resolve_proxy(cfg_proxy, discovered_proxy,
                                        host, (int)sizeof(host),
                                        port, (int)sizeof(port));
    if (proxy_mode == S2M_PROXY_HTTPS && !u.is_https)
        return 0;

    if (!has_proxy) {
        trim_copy(cfg_proxy, clean, (int)sizeof(clean));
        if (strcasecmp(clean, "auto") == 0) {
            set_route_err(err, errcap,
                          "No S2M proxy found on LAN (port %d)",
                          S2M_PROXY_DEFAULT_PORT);
        } else {
            set_route_err(err, errcap,
                          "Set Proxy IP in Options (port %d)",
                          S2M_PROXY_DEFAULT_PORT);
        }
        return -1;
    }
    if (use_proxy != NULL)
        *use_proxy = 1;
    return 0;
}

int s2m_route_next_mode(int mode)
{
    if (mode == S2M_PROXY_OFF)
        return S2M_PROXY_HTTPS;
    if (mode == S2M_PROXY_HTTPS)
        return S2M_PROXY_ALL;
    return S2M_PROXY_OFF;
}

const char *s2m_route_mode_label(int mode)
{
    if (mode == S2M_PROXY_OFF)
        return "Off (HTTP only)";
    if (mode == S2M_PROXY_ALL)
        return "All via Proxy";
    return "Auto (HTTPS Proxy)";
}

void s2m_route_caps_header(int viewport_w, char *out, int cap)
{
    if (out == NULL || cap <= 0)
        return;
    if (viewport_w <= 0)
        viewport_w = 720;
    snprintf(out, (size_t)cap,
             "vw=%d;html=512k;img=4;imgmax=64;fmt=png,jpg,gif,bmp;css=lite",
             viewport_w);
}
