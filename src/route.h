#ifndef S2M_ROUTE_H
#define S2M_ROUTE_H

#define S2M_PROXY_DEFAULT_PORT 8080
#define S2M_PROXY_DISCOVER_PORT 8081
#define S2M_PROXY_DISCOVER_MAGIC "S2M_PROXY_DISCOVER_V1"

typedef enum S2M_ProxyMode {
    S2M_PROXY_OFF = 0,   /* Direct HTTP only; HTTPS blocked */
    S2M_PROXY_HTTPS = 1, /* HTTP direct, HTTPS via proxy (default) */
    S2M_PROXY_ALL = 2    /* Both HTTP and HTTPS via proxy */
} S2M_ProxyMode;

typedef struct S2M_RouteUrl {
    char scheme[16];     /* "http" or "https" */
    char host[256];      /* hostname without port */
    char port[8];        /* "80", "443", or explicit port */
    char host_hdr[272];  /* host or host:port when non-default */
    char path[1024];     /* request target path + optional ?query */
    int is_https;
} S2M_RouteUrl;

/* Parse http:// or https:// URL into components. Returns 0 or -1. */
int s2m_route_parse_url(const char *url, S2M_RouteUrl *u,
                        char *err, int errcap);

/* Resolve configured proxy ("", "auto", "ip", "ip:port") + optional discovered
 * proxy into host + port. Returns 1 if usable proxy is available, 0 if not. */
int s2m_route_resolve_proxy(const char *cfg_proxy,
                            const char *discovered_proxy,
                            char *host_out, int host_cap,
                            char *port_out, int port_cap);

/* Decide whether URL is permitted under proxy_mode and whether it uses proxy.
 * Sets *use_proxy = 1 (proxy) or 0 (direct). Returns 0 or -1 with err. */
int s2m_route_decide(const char *url, int proxy_mode,
                     const char *cfg_proxy, const char *discovered_proxy,
                     int *use_proxy, char *err, int errcap);

/* Format effective "host:port" proxy endpoint into out (empty if none). */
void s2m_route_format_proxy(const char *cfg_proxy,
                            const char *discovered_proxy,
                            char *out, int cap);

/* Cycle mode (OFF -> HTTPS -> ALL -> OFF) and return UI label. */
int s2m_route_next_mode(int mode);
const char *s2m_route_mode_label(int mode);

/* Format X-S2M-Caps header value for the given viewport width. */
void s2m_route_caps_header(int viewport_w, char *out, int cap);

#endif
