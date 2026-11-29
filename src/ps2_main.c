#include <tamtypes.h>
#include <kernel.h>
#include <delaythread.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gsKit.h>
#include <dmaKit.h>
#include <libpad.h>

#include "s2m.h"
#include "demo_pages.h"
#include "demo_images.h"
#include "ps2_net.h"

#define SCR_W 640
#define SCR_H 448
#define PAGE_H (SCR_H - S2M_CHROME_H)

static uint32_t g_fb[SCR_W * SCR_H] __attribute__((aligned(64)));
static uint32_t g_page[SCR_W * PAGE_H];
static unsigned char g_arena_mem[6u * 1024u * 1024u] __attribute__((aligned(64)));
static unsigned char g_pad_buf[256] __attribute__((aligned(64)));
static S2M_Arena g_arena;
static S2M_Document g_doc;
static S2M_Layout g_layout;

typedef struct {
    const char *url;
    const unsigned char *data;
    int len;
} Page;

static Page g_pages[] = {
    {"s2m://index", s2m_demo_index, 0},
    {"s2m://article", s2m_demo_article, 0},
    {"", NULL, 0},
};

static char g_start_url[512];
static char g_remote_url[512];
static GSGLOBAL *g_gs;
static GSTEXTURE g_tex;

static int g_page_index;
static int g_scroll;
static int g_selected;
static int g_starred;
static char g_note[160];
static int g_hist[16] = {0};
static int g_hist_n = 1;
static int g_hist_pos = 0;

static void load_remote_url(const char *url);

static int contains_ci(const char *hay, const char *needle)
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
        if (ok) return 1;
    }
    return 0;
}

static void clamp_scroll(void)
{
    int max = g_layout.height - PAGE_H;
    if (max < 0)
        max = 0;
    if (g_scroll < 0)
        g_scroll = 0;
    if (g_scroll > max)
        g_scroll = max;
}

static int read_whole(const char *path, unsigned char **out, int *len)
{
    FILE *f = fopen(path, "rb");
    long n;
    unsigned char *buf;
    if (f == NULL)
        return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    n = ftell(f);
    if (n <= 0 || n > 2 * 1024 * 1024) {
        fclose(f);
        return -1;
    }
    rewind(f);
    buf = (unsigned char *)malloc((size_t)n);
    if (buf == NULL) {
        fclose(f);
        return -1;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    *out = buf;
    *len = (int)n;
    return 0;
}

static char g_ext_url[256];

static void try_external_index(void)
{
    static const char *paths[] = {
        "host:corpus/index.html", "host:index.html",
        "mass:/S2M/index.html", "mass:/index.html"
    };
    size_t i;
    for (i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        unsigned char *buf = NULL;
        int len = 0;
        if (read_whole(paths[i], &buf, &len) == 0) {
            snprintf(g_ext_url, sizeof(g_ext_url), "file://%s", paths[i]);
            g_pages[0].data = buf;
            g_pages[0].len = len;
            g_pages[0].url = g_ext_url;
            return;
        }
    }
}

static void load_url_config(void)
{
    static const char *paths[] = {
        "host:corpus/url.txt", "host:url.txt",
        "mass:/S2M/url.txt", "mass:/url.txt"
    };
    size_t i;
    for (i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        unsigned char *buf = NULL;
        int len = 0;
        if (read_whole(paths[i], &buf, &len) == 0) {
            int n = 0;
            while (n < len && n < 511 && buf[n] != 13 && buf[n] != 10)
                n++;
            if (n > 7 && strncmp((char *)buf, "http://", 7) == 0) {
                memcpy(g_start_url, buf, (size_t)n);
                g_start_url[n] = 0;
            }
            free(buf);
            return;
        }
    }
}

static int ps2_image_loader(const char *src, const char *base,
                            unsigned char **data, int *len, void *user)
{
    static const char *prefixes[] = {
        "host:", "host:corpus/", "mass:/S2M/", "mass:/", "mc0:/S2M/"
    };
    char path[512];
    size_t i;
    (void)user;
    if (src == NULL)
        return -1;
    {
        char url[1024];
        url[0] = 0;
        if (strncmp(src, "http://", 7) == 0) {
            snprintf(url, sizeof(url), "%s", src);
        } else if (base != NULL && strncmp(base, "http://", 7) == 0) {
            s2m_url_join(base, src, url, (int)sizeof(url));
        }
        if (url[0] != 0) {
            unsigned char *buf = NULL;
            int n = 0;
            char err[128];
            char final[512];
            if (s2m_ps2_net_init(err, (int)sizeof(err)) == 0 &&
                s2m_ps2_http_get(url, &buf, &n, final, (int)sizeof(final),
                                 err, (int)sizeof(err)) >= 0 &&
                buf != NULL) {
                *data = buf;
                *len = n;
                return 0;
            }
        }
    }
    if (strstr(src, "s2m-icon") != NULL) {
        unsigned char *buf = (unsigned char *)malloc((size_t)s2m_demo_icon_len);
        if (buf == NULL)
            return -1;
        memcpy(buf, s2m_demo_icon, (size_t)s2m_demo_icon_len);
        *data = buf;
        *len = s2m_demo_icon_len;
        return 0;
    }
    if (strstr(src, "s2m-logo") != NULL) {
        unsigned char *buf = (unsigned char *)malloc((size_t)s2m_demo_logo_len);
        if (buf == NULL)
            return -1;
        memcpy(buf, s2m_demo_logo, (size_t)s2m_demo_logo_len);
        *data = buf;
        *len = s2m_demo_logo_len;
        return 0;
    }
    for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i) {
        snprintf(path, sizeof(path), "%s%s", prefixes[i], src);
        if (read_whole(path, data, len) == 0)
            return 0;
    }
    return -1;
}

static void prepare_page(int index)
{
    const Page *p;
    if (index < 0 || index >= (int)(sizeof(g_pages) / sizeof(g_pages[0])))
        return;
    p = &g_pages[index];
    g_page_index = index;
    s2m_arena_reset(&g_arena);
    g_note[0] = 0;
    g_scroll = 0;
    g_selected = 0;
    if (s2m_html_parse(&g_doc, &g_arena, (const char *)p->data, p->len,
                       p->url) != 0) {
        snprintf(g_note, sizeof(g_note), "parse error");
    }
    s2m_load_images(&g_doc, p->url, ps2_image_loader, NULL);
}

static void finish_page(void)
{
    s2m_layout(&g_doc, &g_layout, SCR_W);
    clamp_scroll();
}

static void load_page(int index)
{
    prepare_page(index);
    finish_page();
}

static void navigate(int index, int push)
{
    if (push) {
        if (g_hist_pos + 1 >= 16) {
            memmove(g_hist, g_hist + 1, sizeof(g_hist[0]) * 15);
            g_hist_pos = 14;
            g_hist_n = 15;
        }
        g_hist_pos++;
        g_hist[g_hist_pos] = index;
        g_hist_n = g_hist_pos + 1;
    }
    load_page(index);
}

static void go_back(void)
{
    if (g_hist_pos > 0) {
        g_hist_pos--;
        load_page(g_hist[g_hist_pos]);
    }
}

static void go_forward(void)
{
    if (g_hist_pos + 1 < g_hist_n) {
        g_hist_pos++;
        load_page(g_hist[g_hist_pos]);
    }
}

static void reload_page(void)
{
    load_page(g_hist[g_hist_pos]);
}

static void select_link(int delta)
{
    int n = g_layout.nlinks;
    if (n <= 0)
        return;
    if (g_selected < 0)
        g_selected = 0;
    g_selected = (g_selected + delta + n) % n;
    {
        int ly = g_layout.links[g_selected].y;
        if (ly < g_scroll + 4)
            g_scroll = ly - 4;
        if (ly + 18 > g_scroll + PAGE_H)
            g_scroll = ly + 18 - PAGE_H;
    }
    clamp_scroll();
}

static void open_link(void)
{
    const char *href;
    if (g_selected < 0 || g_selected >= g_layout.nlinks)
        return;
    href = g_layout.links[g_selected].href.p;
    if (href == NULL)
        return;
    if (g_page_index == 2) {
        char abs[1024];
        if (strncmp(href, "http://", 7) == 0)
            snprintf(abs, sizeof(abs), "%s", href);
        else if (s2m_url_join(g_remote_url, href, abs, (int)sizeof(abs)) != 0) {
            snprintf(g_note, sizeof(g_note), "URL invalida");
            return;
        }
        load_remote_url(abs);
        return;
    }
    if (contains_ci(href, "article"))
        navigate(1, 1);
    else if (contains_ci(href, "index"))
        navigate(0, 1);
    else {
        snprintf(g_note, sizeof(g_note), "sin red: %.110s", href);
    }
}

static void compose(void)
{
    S2M_ChromeState st;
    int y;
    s2m_render_theme(&g_layout, g_page, SCR_W, PAGE_H, g_scroll, g_selected,
                     1, 0xFF202124u);
    for (y = 0; y < PAGE_H; ++y)
        memcpy(&g_fb[(y + S2M_CHROME_H) * SCR_W], &g_page[y * SCR_W],
               (size_t)SCR_W * sizeof(uint32_t));
    memset(&st, 0, sizeof(st));
    st.tab_title = (g_doc.title.p != NULL && g_doc.title.len > 0)
                       ? g_doc.title.p
                       : "New Tab";
    st.url = g_pages[g_page_index].url;
    st.link_url = (g_selected >= 0 && g_selected < g_layout.nlinks)
                      ? g_layout.links[g_selected].href.p
                      : NULL;
    if (g_note[0] != 0)
        st.link_url = g_note;
    st.can_back = g_hist_pos > 0;
    st.can_forward = g_hist_pos + 1 < g_hist_n;
    st.loading = 0;
    st.starred = g_starred;
    s2m_chrome_draw(g_fb, SCR_W, SCR_H, &st);
    /* GS PSM_CT32 expects RGBA byte order; our framebuffer is 0xAARRGGBB. */
    {
        int i;
        for (i = 0; i < SCR_W * SCR_H; ++i) {
            uint32_t c = g_fb[i];
            g_fb[i] = (c & 0xFF00FF00u) | ((c & 0xFFu) << 16) |
                      ((c >> 16) & 0xFFu);
        }
    }
}

static void present(void)
{
    compose();
    gsKit_texture_send_inline(g_gs, (u32 *)g_fb, SCR_W, SCR_H, g_tex.Vram,
                              GS_PSM_CT32, SCR_W / 64, 0);
    gsKit_clear(g_gs, GS_SETREG_RGBAQ(0, 0, 0, 0, 0));
    gsKit_prim_sprite_texture(g_gs, &g_tex, 0, 0, 0, 0, SCR_W, SCR_H,
                              SCR_W, SCR_H, 1, 0x80808080);
    gsKit_queue_exec(g_gs);
    gsKit_sync_flip(g_gs);
}

static void load_remote_url(const char *url)
{
    unsigned char *data = NULL;
    int len = 0;
    char final[512];
    char err[160];
    int status;
    if (url == NULL || url[0] == 0) {
        snprintf(g_note, sizeof(g_note), "sin URL");
        return;
    }
    snprintf(g_note, sizeof(g_note), "Conectando...");
    present();
    if (s2m_ps2_net_init(err, (int)sizeof(err)) != 0) {
        snprintf(g_note, sizeof(g_note), "Red: %.110s", err);
        return;
    }
    status = s2m_ps2_http_get(url, &data, &len, final, (int)sizeof(final),
                              err, (int)sizeof(err));
    if (status < 0 || data == NULL) {
        free(data);
        snprintf(g_note, sizeof(g_note), "HTTP: %.110s", err);
        return;
    }
    if (status >= 300 && status < 400) {
        free(data);
        snprintf(g_note, sizeof(g_note), "HTTP %d", status);
        return;
    }
    free((void *)g_pages[2].data);
    g_pages[2].data = data;
    g_pages[2].len = len;
    snprintf(g_remote_url, sizeof(g_remote_url), "%s", final);
    g_pages[2].url = g_remote_url;
    navigate(2, 1);
}

int main(int argc, char **argv)
{
    struct padButtonStatus pad;
    unsigned short prev = 0;
    int dirty = 1;
    int running = 1;

    (void)argc;
    (void)argv;

    g_pages[0].len = s2m_demo_index_len;
    g_pages[1].len = s2m_demo_article_len;

    SifInitRpc(0);
    s2m_arena_init(&g_arena, g_arena_mem, sizeof(g_arena_mem));
    load_url_config();
    try_external_index();

    g_gs = gsKit_init_global();
    g_gs->Mode = GS_MODE_NTSC;
    g_gs->Interlace = GS_INTERLACED;
    g_gs->Field = GS_FIELD;
    g_gs->Width = SCR_W;
    g_gs->Height = SCR_H;
    g_gs->PSM = GS_PSM_CT32;
    g_gs->PSMZ = GS_PSMZ_32;
    g_gs->DoubleBuffering = GS_SETTING_OFF;
    g_gs->ZBuffering = GS_SETTING_OFF;
    g_gs->PrimAlphaEnable = GS_SETTING_OFF;
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 0);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(g_gs);
    gsKit_mode_switch(g_gs, GS_ONESHOT);
    gsKit_clear(g_gs, GS_SETREG_RGBAQ(0, 0, 0, 0, 0));
    gsKit_queue_exec(g_gs);
    gsKit_sync_flip(g_gs);

    prepare_page(0);
    finish_page();

    memset(&g_tex, 0, sizeof(g_tex));
    g_tex.Width = SCR_W;
    g_tex.Height = SCR_H;
    g_tex.PSM = GS_PSM_CT32;
    g_tex.Filter = GS_FILTER_NEAREST;
    g_tex.Mem = (u32 *)g_fb;
    g_tex.TBW = SCR_W / 64;
    g_tex.Vram = gsKit_vram_alloc(g_gs, gsKit_texture_size(SCR_W, SCR_H,
                                                       GS_PSM_CT32),
                                GSKIT_ALLOC_USERBUFFER);
    if (g_tex.Vram == 0) {
        for (;;) {
            gsKit_clear(g_gs, GS_SETREG_RGBAQ(0xFF, 0x00, 0x00, 0x80, 0));
            gsKit_queue_exec(g_gs);
            gsKit_sync_flip(g_gs);
            DelayThread(16000);
        }
    }

    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    padInit(0);
    padPortOpen(0, 0, g_pad_buf);

    while (running) {
        if (padRead(0, 0, &pad)) {
            unsigned short buttons = (unsigned short)(0xFFFF ^ pad.btns);
            unsigned short pressed = (unsigned short)(buttons & ~prev);
            prev = buttons;
            if (pressed & PAD_UP) { g_scroll -= 24; clamp_scroll(); dirty = 1; }
            if (pressed & PAD_DOWN) { g_scroll += 24; clamp_scroll(); dirty = 1; }
            if (pressed & PAD_LEFT) { select_link(-1); dirty = 1; }
            if (pressed & PAD_RIGHT) { select_link(1); dirty = 1; }
            if (pressed & PAD_L1) { g_scroll -= PAGE_H - 32; clamp_scroll(); dirty = 1; }
            if (pressed & PAD_R1) { g_scroll += PAGE_H - 32; clamp_scroll(); dirty = 1; }
            if (pressed & PAD_CROSS) { open_link(); dirty = 1; }
            if (pressed & PAD_TRIANGLE) { go_back(); dirty = 1; }
            if (pressed & PAD_SQUARE) { go_forward(); dirty = 1; }
            if (pressed & PAD_CIRCLE) { reload_page(); dirty = 1; }
            if (pressed & PAD_SELECT) { g_starred = !g_starred; dirty = 1; }
            if (pressed & PAD_L2) {
                if (g_start_url[0] != 0)
                    load_remote_url(g_start_url);
                else
                    snprintf(g_note, sizeof(g_note), "falta host:corpus/url.txt");
                dirty = 1;
            }
            if (pressed & PAD_START) running = 0;
        }
        if (dirty) {
            present();
            dirty = 0;
        }
        DelayThread(16000);
    }

    padPortClose(0, 0);
    gsKit_deinit_global(g_gs);
    return 0;
}
