#include "s2m.h"
#include "settings.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PAGE_ARENA (8u * 1024u * 1024u)

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

static char *read_file(const char *path, int *out_len)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *buf;
    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    n = ftell(f);
    if (n < 0 || n > 8 * 1024 * 1024) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = (char *)malloc((size_t)n + 1);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    buf[n] = 0;
    fclose(f);
    *out_len = (int)n;
    return buf;
}

static int is_web_url(const char *s)
{
    return strncasecmp(s, "http://", 7) == 0 ||
           strncasecmp(s, "https://", 8) == 0;
}

static int host_image_loader(const char *src, const char *base,
                            unsigned char **data, int *len, void *user)
{
    char url[1024];
    char path[1024];
    (void)user;
    if (src == NULL || base == NULL)
        return -1;
    if (is_web_url(src)) {
        snprintf(url, sizeof(url), "%s", src);
    } else if (is_web_url(base)) {
        if (s2m_url_join(base, src, url, (int)sizeof(url)) != 0)
            return -1;
    } else if (strncmp(base, "file://", 7) == 0) {
        const char *b = base + 7;
        const char *slash = strrchr(b, '/');
        if (src[0] == '/') {
            snprintf(path, sizeof(path), "%s", src);
        } else if (slash != NULL) {
            int n = (int)(slash - b) + 1;
            snprintf(path, sizeof(path), "%.*s%s", n, b, src);
        } else {
            snprintf(path, sizeof(path), "%s", src);
        }
        snprintf(url, sizeof(url), "file://%.*s", (int)sizeof(url) - 8, path);
    } else {
        snprintf(url, sizeof(url), "file://%s", src);
    }
    if (is_web_url(url)) {
        S2M_HttpResponse r;
        char err[256];
        if (!s2m_http_allows_url(url))
            return -1;
        memset(&r, 0, sizeof(r));
        if (s2m_http_get(url, &r, err, (int)sizeof(err)) != 0)
            return -1;
        if (r.status != 200 && r.status != 206) {
            s2m_http_free(&r);
            return -1;
        }
        *data = (unsigned char *)r.body;
        *len = r.len;
        return 0;
    }
    {
        const char *p = url;
        int n;
        char *buf;
        if (strncmp(p, "file://", 7) == 0)
            p += 7;
        buf = read_file(p, &n);
        if (buf == NULL)
            return -1;
        *data = (unsigned char *)buf;
        *len = n;
        return 0;
    }
}

static void usage(const char *argv0)
{
    fprintf(stderr,
            "usage: %s [options] <url|file>\n"
            "  --dump FILE     write layout dump\n"
            "  --ppm FILE      write 640x448 (or --width/--height) PPM\n"
            "  --width N       viewport width (default 640)\n"
            "  --height N      viewport height (default 448)\n"
            "  --scroll N      first visible line in pixels (default 0)\n"
            "  --select N      highlight link N\n"
            "  --print         print layout to stdout\n"
            "  --post BODY        send a POST body to the URL (host test)\n"
            "  --proxy HOST:PORT  route HTTPS (or all) through S2M proxy\n"
            "  --proxy-mode MODE  off | https (default) | all\n"
            "  --hull             draw the Hull tab strip and toolbar\n"
            "  --ui MODE       preview start|options|loading (needs --ppm)\n",
            argv0);
}

int main(int argc, char **argv)
{
    const char *input = NULL;
    const char *dump_path = NULL;
    const char *ppm_path = NULL;
    int width = 640, height = 448, scroll = 0, selected = -1;
    int do_print = 0;
    int hull = 0;
    const char *ui_mode = NULL;
    const char *post_body = NULL;
    const char *proxy = NULL;
    const char *proxy_mode = NULL;
    int i;
    char *html = NULL;
    int html_len = 0;
    char *owned = NULL;
    char err[512];
    S2M_HttpResponse resp;
    S2M_Arena arena;
    S2M_Document doc;
    S2M_Layout *layout;
    char url[1024];
    double t0, t1;

    memset(&resp, 0, sizeof(resp));
    err[0] = 0;
    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) {
            dump_path = argv[++i];
        } else if (strcmp(argv[i], "--ppm") == 0 && i + 1 < argc) {
            ppm_path = argv[++i];
        } else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            width = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            height = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--scroll") == 0 && i + 1 < argc) {
            scroll = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--select") == 0 && i + 1 < argc) {
            selected = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--print") == 0) {
            do_print = 1;
        } else if (strcmp(argv[i], "--post") == 0 && i + 1 < argc) {
            post_body = argv[++i];
        } else if (strcmp(argv[i], "--proxy") == 0 && i + 1 < argc) {
            proxy = argv[++i];
        } else if (strcmp(argv[i], "--proxy-mode") == 0 && i + 1 < argc) {
            proxy_mode = argv[++i];
        } else if (strcmp(argv[i], "--hull") == 0) {
            hull = 1;
        } else if (strcmp(argv[i], "--ui") == 0 && i + 1 < argc) {
            ui_mode = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else if (argv[i][0] == '-') {
            usage(argv[0]);
            return 2;
        } else {
            input = argv[i];
        }
    }
    if (ui_mode != NULL) {
        S2M_Profile p;
        S2M_Image logo;
        uint32_t *fb;
        S2M_HullState st;
        S2M_UiHits hits;
        static unsigned char logo_arena_mem[128 * 1024];
        S2M_Arena la;
        S2M_Document ld;
        uint32_t *lpx = NULL;
        int lw = 0, lh = 0;
        int ph = height - S2M_HULL_H;
        memset(&logo, 0, sizeof(logo));
        s2m_arena_init(&la, logo_arena_mem, sizeof(logo_arena_mem));
        memset(&ld, 0, sizeof(ld));
        ld.arena = &la;
        {
            int n = 0;
            char *raw = read_file("corpus/s2m-logo.png", &n);
            if (raw != NULL) {
                if (s2m_image_decode(&ld, (unsigned char *)raw, n,
                                     &lpx, &lw, &lh) == 0) {
                    logo.pixels = lpx;
                    logo.sw = lw;
                    logo.sh = lh;
                }
                free(raw);
            }
        }
        s2m_profile_init(&p);
        fb = (uint32_t *)malloc((size_t)width * (size_t)height * 4);
        if (fb == NULL)
            return 1;
        memset(&st, 0, sizeof(st));
        st.tab_title = "New Tab";
        st.url = "s2m://start";
        st.can_back = 1;
        st.proxy_mode = p.settings.proxy_mode;
        if (strcmp(ui_mode, "loading") == 0) {
            s2m_ui_loading_draw(fb, width, height, 62, "Starting network",
                                "DHCP, link and DNS", &logo);
        } else if (strcmp(ui_mode, "options") == 0) {
            S2M_TextInput home, proxy;
            s2m_text_init(&home, p.settings.home);
            s2m_text_init(&proxy, p.settings.proxy);
            s2m_ui_options_draw(fb, width, height, &p, S2M_OPT_SETTINGS, 0, 0, 0,
                                &home, &proxy, "192.0.2.100 gw 192.168.0.1",
                                NULL, 1, &hits);
            st.tab_title = "Options";
            st.url = "s2m://options";
            s2m_hull_draw(fb, width, height, &st);
        } else {
            s2m_ui_start_draw(fb, width, height, &p, &logo, 0, 1, NULL, &hits);
            s2m_hull_draw(fb, width, height, &st);
        }
        (void)ph;
        if (s2m_write_ppm(ppm_path != NULL ? ppm_path : "ui.ppm", fb, width,
                          height) != 0)
            return 1;
        printf("ui: %s %dx%d\n", ui_mode, width, height);
        free(fb);
        return 0;
    }
    if (input == NULL) {
        usage(argv[0]);
        return 2;
    }
    if (width < 160)
        width = 160;
    if (height < 64)
        height = 64;
    s2m_http_set_viewport(width);
    if (proxy != NULL)
        s2m_http_set_proxy(proxy);
    if (proxy_mode != NULL) {
        if (strcmp(proxy_mode, "off") == 0)
            s2m_http_set_proxy_mode(0);
        else if (strcmp(proxy_mode, "all") == 0)
            s2m_http_set_proxy_mode(2);
        else
            s2m_http_set_proxy_mode(1);
    }

    if (strncasecmp(input, "http://", 7) == 0 ||
        strncasecmp(input, "https://", 8) == 0) {
        int rc = post_body != NULL
                     ? s2m_http_post(input, post_body, &resp, err,
                                     (int)sizeof(err))
                     : s2m_http_get(input, &resp, err, (int)sizeof(err));
        if (rc != 0) {
            fprintf(stderr, "fetch failed: %s\n", err);
            return 1;
        }
        html = resp.body;
        html_len = resp.len;
        snprintf(url, sizeof(url), "%s", resp.final_url);
        printf("http: %d (%d bytes, %s)\n", resp.status, resp.len,
               resp.content_type);
    } else {
        const char *path = input;
        if (strncmp(path, "file://", 7) == 0)
            path += 7;
        owned = read_file(path, &html_len);
        if (owned == NULL) {
            fprintf(stderr, "cannot read %s\n", path);
            return 1;
        }
        html = owned;
        snprintf(url, sizeof(url), "file://%.*s", (int)sizeof(url) - 8, path);
    }

    s2m_arena_init(&arena, malloc(PAGE_ARENA), PAGE_ARENA);
    if (arena.base == NULL) {
        fprintf(stderr, "cannot allocate page arena\n");
        return 1;
    }
    layout = (S2M_Layout *)malloc(sizeof(S2M_Layout));
    if (layout == NULL) {
        fprintf(stderr, "cannot allocate layout\n");
        return 1;
    }
    t0 = now_ms();
    if (s2m_html_parse(&doc, &arena, html, html_len, url) != 0) {
        fprintf(stderr, "parse failed\n");
        return 1;
    }
    s2m_css_apply(&doc, width, host_image_loader, NULL);
    s2m_load_images(&doc, url, host_image_loader, NULL);
    s2m_layout(&doc, layout, width);
    t1 = now_ms();

    printf("S2M Browser %s\n", S2M_VERSION);
    printf("url: %s\n", url);
    if (doc.title.len > 0)
        printf("title: %.*s\n", doc.title.len, doc.title.p);
    printf("nodes: %d\n", doc.nodes);
    printf("runs: %d links: %d rects: %d hrefs: %d%s\n", layout->nruns,
           layout->nlinks, layout->nrects, layout->nhrefs,
           layout->truncated ? " (truncated)" : "");
    printf("height: %d\n", layout->height);
    printf("arena: used=%lu high=%lu cap=%u\n",
           (unsigned long)s2m_arena_used(&arena),
           (unsigned long)s2m_arena_high(&arena), PAGE_ARENA);
    printf("time: %.2f ms\n", t1 - t0);

    if (dump_path != NULL) {
        FILE *f = fopen(dump_path, "wb");
        if (f == NULL) {
            fprintf(stderr, "cannot write %s\n", dump_path);
            return 1;
        }
        s2m_dump_layout(layout, f);
        fclose(f);
    }
    if (do_print)
        s2m_dump_layout(layout, stdout);
    if (ppm_path != NULL) {
        uint32_t *fb = (uint32_t *)malloc((size_t)width * (size_t)height * 4);
        int page_h = hull ? height - S2M_HULL_H : height;
        if (page_h < 64)
            page_h = 64;
        if (fb == NULL) {
            fprintf(stderr, "cannot allocate framebuffer\n");
            return 1;
        }
        if (scroll < 0)
            scroll = 0;
        if (scroll > layout->height - page_h)
            scroll = layout->height > page_h ? layout->height - page_h : 0;
        if (hull) {
            uint32_t *page = (uint32_t *)malloc((size_t)width * (size_t)page_h * 4);
            S2M_HullState st;
            int y;
            if (page == NULL) {
                fprintf(stderr, "cannot allocate page buffer\n");
                free(fb);
                return 1;
            }
            s2m_render_theme(layout, page, width, page_h, scroll, selected, 1,
                             0xFF202124u);
            for (y = 0; y < page_h; ++y)
                memcpy(&fb[(y + S2M_HULL_H) * width], &page[y * width],
                       (size_t)width * 4);
            memset(&st, 0, sizeof(st));
            st.tab_title = doc.title.p;
            st.url = url;
            st.link_url = (selected >= 0 && selected < layout->nlinks)
                              ? layout->links[selected].href.p
                              : NULL;
            st.can_back = 1;
            st.can_forward = 0;
            st.loading = 0;
            st.starred = 0;
            s2m_hull_draw(fb, width, height, &st);
            free(page);
        } else {
            s2m_render(layout, fb, width, height, scroll, selected);
        }
        if (s2m_write_ppm(ppm_path, fb, width, height) != 0) {
            fprintf(stderr, "cannot write %s\n", ppm_path);
            free(fb);
            return 1;
        }
        free(fb);
        printf("ppm: %s (%dx%d, scroll %d)\n", ppm_path, width, height, scroll);
    }

    free(layout);
    free(arena.base);
    if (resp.body != NULL)
        s2m_http_free(&resp);
    free(owned);
    return 0;
}
