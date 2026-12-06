#include <tamtypes.h>
#include <kernel.h>
#include <delaythread.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include <gsKit.h>
#include <dmaKit.h>
#include <libpad.h>

#include "s2m.h"
#include "demo_pages.h"
#include "demo_images.h"
#include "ps2_net.h"
#include "route.h"
#include "settings.h"
#include "textinput.h"
#include "ui.h"
#include "ps2_input.h"

#define GS_W 720
#define GS_H 480
#define PAGE_H (GS_H - S2M_HULL_H)

enum { VIEW_START = 0, VIEW_BROWSER = 1, VIEW_OPTIONS = 2 };
enum { SRC_NONE = 0, SRC_INDEX, SRC_ARTICLE, SRC_REMOTE };

static uint32_t g_fb[GS_W * GS_H] __attribute__((aligned(64)));
static uint32_t g_base[GS_W * GS_H] __attribute__((aligned(64)));
static uint32_t g_scene[GS_W * GS_H] __attribute__((aligned(64)));
static int g_base_valid;
static int g_cursor_drawn;
static int g_cursor_x, g_cursor_y;
static int g_cursor_dirty;
static int g_cursor_moved;
static int g_hover_pending;
static uint32_t g_page[GS_W * PAGE_H];
static int g_content_w = GS_W;
static int g_content_h = GS_H;
static int g_off_x;
static unsigned char g_arena_mem[6u * 1024u * 1024u] __attribute__((aligned(64)));
static unsigned char g_pad_buf[256] __attribute__((aligned(64)));
static S2M_Arena g_arena;
static S2M_Document g_doc;
static S2M_Layout g_layout;

static GSGLOBAL *g_gs;
static GSTEXTURE g_tex;
static S2M_InputFrame g_input;

static S2M_Profile g_profile;
static S2M_TextInput g_url_edit;
static S2M_TextInput g_home_edit;
static S2M_TextInput g_proxy_edit;
static int g_url_focus;
static int g_opt_field;       /* 0 none, 1 home, 2 proxy */
static int g_opt_tab;
static int g_opt_row;
static int g_opt_scroll;
static int g_start_sel;
static S2M_UiHits g_hits;
static S2M_UiHits g_vk_hits;
static int g_vk_visible;
static int g_vk_row, g_vk_col, g_vk_shift;
static S2M_TextInput *g_vk_target;

static int g_vmouse_on;
static int g_vmouse_x;
static int g_vmouse_y;
static int g_vmouse_cx = 128, g_vmouse_cy = 128, g_vmouse_cal;
static int g_wheel_cx = 128, g_wheel_cy = 128, g_wheel_cal;
static int g_wheel_dir, g_wheel_wait;

static int g_view;
static int g_src;
static int g_scroll;
static int g_selected;
static int g_dirty = 1;
static int g_quit;
static char g_url[512];
static char g_title[160];
static char g_status[200];
static int g_menu_open;
static int g_modal;
static int g_modal_lock;
static char g_modal_title[80];
static char g_modal_msg[200];
static int g_form_field = -1;
static S2M_TextInput g_form_edit;
static int g_menu_sel;
static char g_net_info[160];
static int g_net_ready;

static unsigned char *g_remote_html;
static int g_remote_len;

static char g_nav[32][512];
static int g_nav_n;
static int g_nav_pos;

#define S2M_MAX_TABS 4

typedef struct S2M_TabState {
    char url[512];
    char title[160];
    int src;
    int scroll;
    int selected;
    unsigned char *html;
    int html_len;
    char nav[32][512];
    int nav_n;
    int nav_pos;
} S2M_TabState;

static S2M_TabState g_tabs[S2M_MAX_TABS];
static int g_ntabs = 1;
static int g_tab;

static S2M_Arena g_logo_arena;
static unsigned char g_logo_mem[64 * 1024] __attribute__((aligned(64)));
static S2M_Image g_logo;

typedef struct {
    const char *url;
    const unsigned char *data;
    int len;
} Page;

static Page g_pages[] = {
    {"s2m://index", s2m_demo_index, 0},
    {"s2m://article", s2m_demo_article, 0},
};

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
            g_pages[0].data = buf;
            g_pages[0].len = len;
            return;
        }
    }
}

static int is_web_url(const char *s)
{
    return s != NULL &&
           (strncasecmp(s, "http://", 7) == 0 ||
            strncasecmp(s, "https://", 8) == 0);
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
        if (is_web_url(src))
            snprintf(url, sizeof(url), "%s", src);
        else if (is_web_url(base))
            s2m_url_join(base, src, url, (int)sizeof(url));
        if (url[0] != 0 && s2m_ps2_net_allows_url(url, NULL, 0)) {
            unsigned char *buf = NULL;
            int n = 0;
            char err[128];
            char final[512];
            if (s2m_ps2_net_init(err, (int)sizeof(err)) == 0 &&
                s2m_ps2_http_get(url, &buf, &n, final, (int)sizeof(final),
                                 err, (int)sizeof(err)) >= 0 && buf != NULL) {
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

static void set_status(const char *text)
{
    snprintf(g_status, sizeof(g_status), "%s", text != NULL ? text : "");
    g_dirty = 1;
}

static void dismiss_modal(void)
{
    g_modal = 0;
    g_modal_lock = 60;
    g_dirty = 1;
}

static void show_modal(const char *title, const char *msg)
{
    snprintf(g_modal_title, sizeof(g_modal_title), "%s",
             title != NULL ? title : "S2M Browser");
    snprintf(g_modal_msg, sizeof(g_modal_msg), "%s", msg != NULL ? msg : "");
    g_modal = 1;
    g_dirty = 1;
}

static void present(void);
static void submit_url(void);
static void options_save_field(void);
static void unfocus_url(void);
static void clamp_scroll(void);
static void release_remote(void);
static void menu_action(int idx);
static void vk_close(void);
static void sync_form_edit(void);
static void form_activate(int index);
static void confirm_form_field(void);
static void tab_save(void);
static void set_start_page(void);

static int prepare_html(const unsigned char *data, int len, const char *url,
                        int src)
{
    if (data == NULL || len <= 0)
        return -1;
    g_form_field = -1;
    g_form_edit.focused = 0;
    vk_close();
    if (len > 512 * 1024) {
        show_modal("Cannot load this site",
                   "The page is too large for the PS2 memory.");
        g_status[0] = 0;
        unfocus_url();
        return -1;
    }
    s2m_arena_reset(&g_arena);
    if (s2m_html_parse(&g_doc, &g_arena, (const char *)data, len, url) != 0) {
        if (g_doc.oom)
            show_modal("Cannot load this site",
                       "Not enough memory to build this page.");
        else
            show_modal("Cannot load this site",
                       "The page could not be parsed.");
        set_start_page();
        unfocus_url();
        tab_save();
        return -1;
    }
    s2m_css_apply(&g_doc, g_content_w, ps2_image_loader, NULL);
    if (g_profile.settings.images)
        s2m_load_images(&g_doc, url, ps2_image_loader, NULL);
    if (g_doc.too_heavy) {
        show_modal("Cannot load this site",
                   "Not enough PS2 memory for this site's images.");
        set_start_page();
        unfocus_url();
        tab_save();
        return -1;
    }
    s2m_layout(&g_doc, &g_layout, g_content_w);
    if (g_layout.truncated)
        show_modal("Page too large",
                   "The page was truncated to keep the browser responsive.");
    g_src = src;
    g_scroll = 0;
    g_selected = 0;
    snprintf(g_url, sizeof(g_url), "%s", url != NULL ? url : "");
    if (g_doc.title.p != NULL && g_doc.title.len > 0)
        snprintf(g_title, sizeof(g_title), "%.*s", g_doc.title.len, g_doc.title.p);
    else
        snprintf(g_title, sizeof(g_title), "%s", url != NULL ? url : "");
    g_view = VIEW_BROWSER;
    g_menu_open = 0;
    g_status[0] = 0;
    g_dirty = 1;
    return 0;
}

static int load_embedded(int index, int remember)
{
    (void)remember;
    if (index < 0 || index >= 2)
        return -1;
    release_remote();
    return prepare_html(g_pages[index].data, g_pages[index].len,
                        g_pages[index].url,
                        index == 0 ? SRC_INDEX : SRC_ARTICLE);
}

static void nav_push(const char *url)
{
    if (g_nav_n > 0 && strcmp(g_nav[g_nav_pos], url) == 0)
        return;
    if (g_nav_pos + 1 < g_nav_n)
        g_nav_n = g_nav_pos + 1;
    if (g_nav_n >= 32) {
        memmove(g_nav, g_nav + 1, sizeof(g_nav[0]) * 31);
        g_nav_n = 31;
        g_nav_pos = 30;
    }
    snprintf(g_nav[g_nav_n], sizeof(g_nav[0]), "%s", url);
    g_nav_pos = g_nav_n;
    g_nav_n++;
}

static void release_remote(void)
{
    if (g_tab >= 0 && g_tab < S2M_MAX_TABS) {
        g_tabs[g_tab].html = NULL;
        g_tabs[g_tab].html_len = 0;
    }
    free(g_remote_html);
    g_remote_html = NULL;
    g_remote_len = 0;
}

static void set_start_page(void)
{
    release_remote();
    g_view = VIEW_START;
    g_menu_open = 0;
    g_form_field = -1;
    g_form_edit.focused = 0;
    g_src = SRC_NONE;
    g_scroll = 0;
    g_selected = -1;
    g_start_sel = 0;
    g_status[0] = 0;
    snprintf(g_url, sizeof(g_url), "s2m://start");
    snprintf(g_title, sizeof(g_title), "New Tab");
    g_dirty = 1;
}

static void tab_save(void)
{
    S2M_TabState *t;
    if (g_tab < 0 || g_tab >= S2M_MAX_TABS)
        return;
    t = &g_tabs[g_tab];
    snprintf(t->url, sizeof(t->url), "%s", g_url);
    snprintf(t->title, sizeof(t->title), "%s", g_title);
    t->src = g_src;
    t->scroll = g_scroll;
    t->selected = g_selected;
    t->html = g_remote_html;
    t->html_len = g_remote_len;
    memcpy(t->nav, g_nav, sizeof(g_nav));
    t->nav_n = g_nav_n;
    t->nav_pos = g_nav_pos;
}

static void tab_load(int index)
{
    S2M_TabState *t;
    if (index < 0 || index >= g_ntabs)
        return;
    g_tab = index;
    t = &g_tabs[index];
    g_remote_html = t->html;
    g_remote_len = t->html_len;
    memcpy(g_nav, t->nav, sizeof(g_nav));
    g_nav_n = t->nav_n;
    g_nav_pos = t->nav_pos;
    if (t->src == SRC_NONE) {
        set_start_page();
    } else if (t->src == SRC_INDEX || t->src == SRC_ARTICLE) {
        prepare_html(g_pages[t->src == SRC_INDEX ? 0 : 1].data,
                     g_pages[t->src == SRC_INDEX ? 0 : 1].len,
                     g_pages[t->src == SRC_INDEX ? 0 : 1].url, t->src);
    } else if (t->src == SRC_REMOTE && t->html != NULL) {
        prepare_html(t->html, t->html_len, t->url, SRC_REMOTE);
    } else {
        set_start_page();
    }
    g_scroll = t->scroll;
    g_selected = t->selected;
    clamp_scroll();
    g_dirty = 1;
}

static void tab_new(void)
{
    S2M_TabState *t;
    tab_save();
    if (g_ntabs >= S2M_MAX_TABS) {
        set_status("Maximo de 4 pestañas");
        return;
    }
    t = &g_tabs[g_ntabs];
    memset(t, 0, sizeof(*t));
    g_tab = g_ntabs++;
    g_remote_html = NULL;
    g_remote_len = 0;
    set_start_page();
    g_nav_n = 0;
    g_nav_pos = 0;
    nav_push("s2m://start");
    tab_save();
    g_dirty = 1;
}

static void tab_close(void)
{
    int closing = g_tab;
    tab_save();
    if (g_ntabs <= 1) {
        release_remote();
        g_nav_n = 0;
        g_nav_pos = 0;
        set_start_page();
        nav_push("s2m://start");
        tab_save();
        return;
    }
    free(g_tabs[closing].html);
    g_tabs[closing].html = NULL;
    if (closing + 1 < g_ntabs)
        memmove(&g_tabs[closing], &g_tabs[closing + 1],
                (size_t)(g_ntabs - closing - 1) * sizeof(g_tabs[0]));
    g_ntabs--;
    if (closing < g_tab)
        g_tab--;
    g_remote_html = NULL;
    g_remote_len = 0;
    if (g_tab >= g_ntabs)
        g_tab = g_ntabs - 1;
    tab_load(g_tab);
}

static void tab_switch(int index)
{
    if (index < 0 || index >= g_ntabs || index == g_tab)
        return;
    tab_save();
    tab_load(index);
}

static void save_profile(void)
{
    if (s2m_profile_save(&g_profile) != 0) {
        snprintf(g_profile.storage, sizeof(g_profile.storage), "memory");
        set_status("Settings kept in memory (storage read-only)");
    }
}

static int ensure_net_ready(void)
{
    char err[160];
    if (g_net_ready)
        return 0;
    if (s2m_ps2_net_init(err, (int)sizeof(err)) != 0) {
        g_net_ready = 0;
        snprintf(g_status, sizeof(g_status), "Network: %s", err);
        g_dirty = 1;
        return -1;
    }
    g_net_ready = 1;
    s2m_ps2_net_info(g_net_info, (int)sizeof(g_net_info));
    return 0;
}

static int check_remote_route(const char *url, int modal)
{
    char err[160];
    if (strncasecmp(url, "https://", 8) == 0 &&
        g_profile.settings.proxy_mode != S2M_PROXY_OFF &&
        strcasecmp(g_profile.settings.proxy, "auto") == 0)
        ensure_net_ready();
    if (s2m_ps2_net_allows_url(url, err, (int)sizeof(err)))
        return 1;
    if (modal)
        show_modal("Proxy required", err);
    else
        set_status(err);
    return 0;
}

static void toggle_proxy_mode(int delta)
{
    char pstat[128];
    int m = g_profile.settings.proxy_mode;
    if (delta < 0)
        m = (m + 2) % 3;
    else
        m = s2m_route_next_mode(m);
    g_profile.settings.proxy_mode = m;
    s2m_ps2_net_set_proxy_mode(m);
    if (m != S2M_PROXY_OFF &&
        strcasecmp(g_profile.settings.proxy, "auto") == 0 && g_net_ready)
        s2m_ps2_net_discover_proxy(NULL, 0, 250);
    save_profile();
    s2m_ps2_net_proxy_status(pstat, (int)sizeof(pstat));
    snprintf(g_status, sizeof(g_status), "Proxy: %s", pstat);
    g_dirty = 1;
}

static int load_remote_ex(const char *url, const char *post_body,
                          int post_len, int record)
{
    char err[160];
    char final[512];
    unsigned char *data = NULL;
    int len = 0;
    int st;
    snprintf(g_status, sizeof(g_status), "Loading %s", url);
    g_dirty = 1;
    present();
    if (ensure_net_ready() != 0)
        return -1;
    if (!check_remote_route(url, 0))
        return -1;
    if (post_body != NULL)
        st = s2m_ps2_http_post(url, post_body, &data, &len, final,
                               (int)sizeof(final), err, (int)sizeof(err));
    else
        st = s2m_ps2_http_get(url, &data, &len, final, (int)sizeof(final),
                              err, (int)sizeof(err));
    if (st < 0 || data == NULL) {
        free(data);
        snprintf(g_status, sizeof(g_status), "HTTP: %s", err);
        g_dirty = 1;
        return -1;
    }
    if (st >= 300 && st < 400) {
        free(data);
        snprintf(g_status, sizeof(g_status), "HTTP %d (redirect)", st);
        g_dirty = 1;
        return -1;
    }
    free(g_remote_html);
    g_remote_html = data;
    g_remote_len = len;
    g_tabs[g_tab].html = data;
    g_tabs[g_tab].html_len = len;
    if (prepare_html(data, len, final, SRC_REMOTE) != 0)
        return -1;
    if (record) {
        nav_push(g_url);
        s2m_profile_history_add(&g_profile, g_url);
        snprintf(g_profile.settings.last_url,
                 sizeof(g_profile.settings.last_url), "%s", g_url);
        save_profile();
    }
    return 0;
}

static int load_remote(const char *url, int record)
{
    return load_remote_ex(url, NULL, -1, record);
}

static int navigate_url(const char *input, int record);

static int go_back(void)
{
    if (g_nav_pos <= 0)
        return -1;
    g_nav_pos--;
    return navigate_url(g_nav[g_nav_pos], 0);
}

static int go_forward(void)
{
    if (g_nav_pos + 1 >= g_nav_n)
        return -1;
    g_nav_pos++;
    return navigate_url(g_nav[g_nav_pos], 0);
}

static int navigate_url(const char *input, int record)
{
    char url[1024];
    char *t;
    size_t n;
    if (input == NULL)
        return -1;
    snprintf(url, sizeof(url), "%s", input);
    t = url;
    while (*t && isspace((unsigned char)*t))
        t++;
    n = strlen(t);
    while (n > 0 && isspace((unsigned char)t[n - 1]))
        t[--n] = 0;
    if (*t == 0)
        return -1;
    if (strcasecmp(t, "s2m://start") == 0 || strcasecmp(t, "start") == 0) {
        set_start_page();
        if (record) nav_push(g_url);
        tab_save();
        return 0;
    }
    if (strcasecmp(t, "s2m://index") == 0 || strcasecmp(t, "index") == 0) {
        if (load_embedded(0, record) != 0)
            return -1;
        if (record) {
            nav_push(g_url);
            s2m_profile_history_add(&g_profile, g_url);
            snprintf(g_profile.settings.last_url,
                     sizeof(g_profile.settings.last_url), "%s", g_url);
            save_profile();
        }
        tab_save();
        return 0;
    }
    if (strcasecmp(t, "s2m://article") == 0 || strcasecmp(t, "article") == 0) {
        if (load_embedded(1, record) != 0)
            return -1;
        if (record) {
            nav_push(g_url);
            s2m_profile_history_add(&g_profile, g_url);
            snprintf(g_profile.settings.last_url,
                     sizeof(g_profile.settings.last_url), "%s", g_url);
            save_profile();
        }
        tab_save();
        return 0;
    }
    if (is_web_url(t)) {
        if (!check_remote_route(t, 0))
            return -1;
        if (load_remote(t, record) != 0)
            return -1;
        tab_save();
        return 0;
    }
    if (strchr(t, ':') != NULL) {
        const char *colon = strchr(t, ':');
        const char *p;
        int port_ok = colon[1] != 0;
        for (p = colon + 1; *p; ++p)
            if (!isdigit((unsigned char)*p))
                port_ok = 0;
        if (port_ok && strchr(t, '.') != NULL) {
            char full[1024];
            snprintf(full, sizeof(full), "http://%s", t);
            if (load_remote(full, record) != 0)
                return -1;
            tab_save();
            return 0;
        }
        set_status("Unsupported URL scheme");
        return -1;
    }
    if (strchr(t, '.') != NULL && strchr(t, ' ') == NULL) {
        char full[1024];
        snprintf(full, sizeof(full), "http://%s", t);
        if (load_remote(full, record) != 0)
            return -1;
        tab_save();
        return 0;
    }
    set_status("Not a URL");
    return -1;
}

static void reload_current(void)
{
    if (g_view == VIEW_START) {
        g_dirty = 1;
        return;
    }
    if (g_src == SRC_REMOTE)
        load_remote(g_url, 0);
    else if (g_src == SRC_INDEX)
        load_embedded(0, 0);
    else if (g_src == SRC_ARTICLE)
        load_embedded(1, 0);
    tab_save();
}

static void vk_close(void)
{
    g_vk_visible = 0;
    g_vk_target = NULL;
    g_dirty = 1;
}

static void vk_open(S2M_TextInput *field)
{
    if (field == NULL)
        return;
    g_vk_visible = 1;
    g_vk_row = 0;
    g_vk_col = 0;
    g_vk_shift = 0;
    g_vk_target = field;
    field->focused = 1;
    field->blink = 1;
    g_dirty = 1;
}

static void vk_press(int index);

static int vk_row_len(int row)
{
    return row == 4 ? 5 : 11;
}

static void vk_move(int dx, int dy)
{
    int row = g_vk_row;
    int col = g_vk_col;
    if (dy != 0) {
        row = (row + dy + 5) % 5;
        if (col >= vk_row_len(row))
            col = vk_row_len(row) - 1;
    }
    if (dx != 0) {
        col = (col + dx + vk_row_len(row)) % vk_row_len(row);
    }
    g_vk_row = row;
    g_vk_col = col;
    g_dirty = 1;
}

static void vk_type_current(void)
{
    char ch;
    if (!g_vk_visible || g_vk_target == NULL)
        return;
    if (g_vk_row == 4) {
        vk_press(S2M_VK_SHIFT + g_vk_col);
        return;
    }
    ch = s2m_vk_rows(g_vk_row)[g_vk_col];
    if (g_vk_shift && ch >= 'a' && ch <= 'z')
        ch = (char)(ch - 'a' + 'A');
    s2m_text_key(g_vk_target, S2M_KEY_CHAR, (unsigned char)ch, 0, 0);
    g_dirty = 1;
}

static void vk_press(int index)
{
    if (g_vk_target == NULL)
        return;
    if (index >= 0 && index < 44) {
        g_vk_row = index / 11;
        g_vk_col = index % 11;
        vk_type_current();
    } else if (index == S2M_VK_SHIFT) {
        g_vk_shift = !g_vk_shift;
        g_dirty = 1;
    } else if (index == S2M_VK_SPACE) {
        s2m_text_key(g_vk_target, S2M_KEY_CHAR, ' ', 0, 0);
        g_dirty = 1;
    } else if (index == S2M_VK_BACKSPACE) {
        s2m_text_key(g_vk_target, S2M_KEY_BACKSPACE, 0, 0, 0);
        g_dirty = 1;
    } else if (index == S2M_VK_ENTER) {
        if (g_vk_target == &g_url_edit)
            submit_url();
        else if (g_opt_field != 0)
            options_save_field();
        else if (g_vk_target == &g_form_edit) {
            sync_form_edit();
            if (g_form_field >= 0) {
                S2M_FormField *f = &g_doc.forms[g_form_field];
                if (f->type == S2M_FIELD_TEXT ||
                    f->type == S2M_FIELD_PASSWORD) {
                    vk_close();
                    confirm_form_field();
                    return;
                }
            }
        }
        vk_close();
    } else if (index == S2M_VK_CLOSE) {
        vk_close();
        if (g_vk_target == &g_url_edit)
            unfocus_url();
    }
}

static void copy_text(char *dst, size_t cap, const char *src)
{
    size_t n = src != NULL ? strlen(src) : 0;
    if (n >= cap)
        n = cap - 1;
    if (n > 0)
        memcpy(dst, src, n);
    dst[n] = 0;
}

static void refresh_field_rect(int index)
{
    S2M_FormField *f;
    int i;
    if (index < 0 || index >= g_doc.n_forms)
        return;
    f = &g_doc.forms[index];
    for (i = 0; i < g_layout.nfields; ++i) {
        S2M_FieldRect *r = &g_layout.fields[i];
        if (r->index == index) {
            r->text.p = f->value;
            r->text.len = (int)strlen(f->value);
            r->checked = (uint8_t)f->checked;
        }
    }
}

static void sync_form_edit(void)
{
    S2M_FormField *f;
    if (g_form_field < 0 || g_form_field >= g_doc.n_forms)
        return;
    f = &g_doc.forms[g_form_field];
    if (f->type == S2M_FIELD_TEXT || f->type == S2M_FIELD_PASSWORD ||
        f->type == S2M_FIELD_TEXTAREA) {
        copy_text(f->value, sizeof(f->value), g_form_edit.text);
        refresh_field_rect(g_form_field);
    }
}

static void unfocus_form(void)
{
    sync_form_edit();
    g_form_field = -1;
    g_form_edit.focused = 0;
    vk_close();
    g_dirty = 1;
}

static void focus_form_field(int index, int open_vk)
{
    S2M_FormField *f;
    if (index < 0 || index >= g_doc.n_forms)
        return;
    sync_form_edit();
    g_form_field = index;
    f = &g_doc.forms[index];
    if (f->type == S2M_FIELD_TEXT || f->type == S2M_FIELD_PASSWORD ||
        f->type == S2M_FIELD_TEXTAREA) {
        s2m_text_set(&g_form_edit, f->value);
        g_form_edit.focused = 1;
        g_form_edit.blink = 1;
        if (open_vk)
            vk_open(&g_form_edit);
        else
            vk_close();
    } else {
        g_form_edit.focused = 0;
        vk_close();
    }
    g_dirty = 1;
}

static S2M_Node *form_ancestor(S2M_Node *n)
{
    while (n != NULL) {
        if (n->type == S2M_NODE_ELEM && n->tag == S2M_TAG_FORM)
            return n;
        n = n->parent;
    }
    return NULL;
}

static int node_has_textarea(S2M_Node *n)
{
    S2M_Node *c;
    if (n == NULL)
        return 0;
    if (n->type == S2M_NODE_ELEM && n->tag == S2M_TAG_TEXTAREA)
        return 1;
    for (c = n->first; c != NULL; c = c->next)
        if (node_has_textarea(c))
            return 1;
    return 0;
}

static int ci_contains(const char *hay, const char *needle)
{
    size_t n;
    if (hay == NULL || needle == NULL || *needle == 0)
        return 0;
    n = strlen(needle);
    for (; *hay != 0; ++hay)
        if (strncasecmp(hay, needle, n) == 0)
            return 1;
    return 0;
}

static int form_is_guestbook(S2M_Node *form)
{
    return ci_contains(s2m_attr_cstr(form, "action"), "guestbook");
}

static S2M_FormField *field_for_node(S2M_Node *n)
{
    if (n == NULL || n->form_index <= 0 || n->form_index > g_doc.n_forms)
        return NULL;
    return &g_doc.forms[n->form_index - 1];
}

static void q_char(char *out, int cap, int *used, char ch)
{
    if (*used + 1 < cap) {
        out[(*used)++] = ch;
        out[*used] = 0;
    }
}

static void q_encode(char *out, int cap, int *used, const char *s, int len)
{
    static const char hex[] = "0123456789ABCDEF";
    int i;
    for (i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            q_char(out, cap, used, (char)c);
        } else if (c == ' ') {
            q_char(out, cap, used, '+');
        } else {
            q_char(out, cap, used, '%');
            q_char(out, cap, used, hex[c >> 4]);
            q_char(out, cap, used, hex[c & 15]);
        }
    }
}

static void q_pair(char *out, int cap, int *used, const char *name,
                   const char *value, int *overflow)
{
    if (name == NULL || *name == 0)
        return;
    if (*used > 0)
        q_char(out, cap, used, '&');
    q_encode(out, cap, used, name, (int)strlen(name));
    q_char(out, cap, used, '=');
    q_encode(out, cap, used, value != NULL ? value : "",
             value != NULL ? (int)strlen(value) : 0);
    if (*used >= cap - 1)
        *overflow = 1;
}

static void form_query_walk(S2M_Node *n, S2M_Node *button, char *out, int cap,
                            int *used, int *overflow)
{
    S2M_Node *c;
    if (n == NULL)
        return;
    if (n->type == S2M_NODE_ELEM) {
        if (n->tag == S2M_TAG_INPUT) {
            const char *type = s2m_attr_cstr(n, "type");
            const char *name = s2m_attr_cstr(n, "name");
            S2M_FormField *f = field_for_node(n);
            if (name == NULL || *name == 0)
                return;
            if (type == NULL)
                type = "text";
            if (strcasecmp(type, "hidden") == 0) {
                q_pair(out, cap, used, name,
                       s2m_attr_cstr(n, "value"), overflow);
            } else if (strcasecmp(type, "checkbox") == 0 ||
                       strcasecmp(type, "radio") == 0) {
                int checked = f != NULL ? f->checked :
                              (s2m_attr(n, "checked") != NULL);
                if (checked)
                    q_pair(out, cap, used, name,
                           f != NULL && f->value[0] != 0 ? f->value : "on",
                           overflow);
            } else if (strcasecmp(type, "submit") == 0 ||
                       strcasecmp(type, "button") == 0 ||
                       strcasecmp(type, "reset") == 0 ||
                       strcasecmp(type, "image") == 0) {
                if (n == button)
                    q_pair(out, cap, used, name,
                           f != NULL ? f->value : s2m_attr_cstr(n, "value"),
                           overflow);
            } else {
                q_pair(out, cap, used, name,
                       f != NULL ? f->value : s2m_attr_cstr(n, "value"),
                       overflow);
            }
            return;
        }
        if (n->tag == S2M_TAG_TEXTAREA || n->tag == S2M_TAG_SELECT) {
            const char *name = s2m_attr_cstr(n, "name");
            S2M_FormField *f = field_for_node(n);
            if (name != NULL && *name != 0)
                q_pair(out, cap, used, name, f != NULL ? f->value : "",
                       overflow);
            return;
        }
        if (n->tag == S2M_TAG_BUTTON) {
            const char *name = s2m_attr_cstr(n, "name");
            if (n == button && name != NULL && *name != 0) {
                const char *v = s2m_attr_cstr(n, "value");
                S2M_FormField *f = field_for_node(n);
                q_pair(out, cap, used, name,
                       v != NULL ? v : (f != NULL ? f->value : ""),
                       overflow);
            }
            return;
        }
    }
    for (c = n->first; c != NULL; c = c->next)
        form_query_walk(c, button, out, cap, used, overflow);
}

static void select_cycle(int index)
{
    S2M_FormField *f = &g_doc.forms[index];
    if (f->option_count <= 0)
        return;
    f->option_index = (f->option_index + 1) % f->option_count;
    {
        const char *sel = f->options[f->option_index];
        size_t slen = strlen(sel);
        if (slen >= sizeof(f->value))
            slen = sizeof(f->value) - 1;
        memcpy(f->value, sel, slen);
        f->value[slen] = 0;
    }
    refresh_field_rect(index);
    g_dirty = 1;
}

static void submit_get_form(S2M_FormField *button, S2M_Node *form)
{
    char action[1024];
    char query[2048];
    char target[3072];
    char resolved[3072];
    const char *a;
    char *hash;
    int used = 0, overflow = 0;
    a = s2m_attr_cstr(form, "action");
    if (a == NULL || *a == 0)
        a = g_url;
    snprintf(action, sizeof(action), "%s", a);
    hash = strchr(action, '#');
    if (hash != NULL)
        *hash = 0;
    form_query_walk(form, button->node, query, (int)sizeof(query), &used,
                    &overflow);
    if (overflow) {
        show_modal("Form too large",
                   "This form has too many values for the PS2 memory.");
        return;
    }
    if (used > 0) {
        snprintf(target, sizeof(target), "%s%s%s", action,
                 strchr(action, '?') != NULL ? "&" : "?", query);
    } else {
        snprintf(target, sizeof(target), "%s", action);
    }
    if (s2m_url_join(g_url, target, resolved, (int)sizeof(resolved)) != 0) {
        set_status("Bad form URL");
        return;
    }
    if (!check_remote_route(resolved, 1))
        return;
    navigate_url(resolved, 1);
}

static void submit_post_form(S2M_FormField *button, S2M_Node *form)
{
    char action[1024];
    char body[2048];
    char resolved[3072];
    const char *a;
    char *hash;
    int used = 0, overflow = 0;
    a = s2m_attr_cstr(form, "action");
    if (a == NULL || *a == 0)
        a = g_url;
    snprintf(action, sizeof(action), "%s", a);
    hash = strchr(action, '#');
    if (hash != NULL)
        *hash = 0;
    form_query_walk(form, button != NULL ? button->node : NULL, body,
                    (int)sizeof(body), &used, &overflow);
    if (overflow) {
        show_modal("Form too large",
                   "This form has too many values for the PS2 memory.");
        return;
    }
    if (s2m_url_join(g_url, action, resolved, (int)sizeof(resolved)) != 0) {
        set_status("Bad form URL");
        return;
    }
    if (!check_remote_route(resolved, 1))
        return;
    set_status("Sending form...");
    g_dirty = 1;
    load_remote_ex(resolved, body, used, 1);
}

static int form_submit_button(S2M_Node *form)
{
    int i;
    for (i = 0; i < g_doc.n_forms; ++i) {
        S2M_FormField *f = &g_doc.forms[i];
        if (f->type == S2M_FIELD_BUTTON && f->button_type == 0 &&
            form_ancestor(f->node) == form)
            return i;
    }
    return -1;
}

static void reset_form(S2M_Node *form)
{
    int i;
    for (i = 0; i < g_doc.n_forms; ++i) {
        S2M_FormField *f = &g_doc.forms[i];
        if (form_ancestor(f->node) != form)
            continue;
        if (f->type == S2M_FIELD_TEXT || f->type == S2M_FIELD_PASSWORD ||
            f->type == S2M_FIELD_TEXTAREA) {
            copy_text(f->value, sizeof(f->value), f->initial);
        } else if (f->type == S2M_FIELD_CHECKBOX ||
                   f->type == S2M_FIELD_RADIO) {
            f->checked = f->initial_checked;
            copy_text(f->value, sizeof(f->value),
                      f->checked ? f->initial : "");
        } else if (f->type == S2M_FIELD_SELECT) {
            if (f->option_count > 0) {
                f->option_index = f->initial_option_index;
                copy_text(f->value, sizeof(f->value), f->initial);
            }
        } else {
            continue;
        }
        refresh_field_rect(i);
    }
    g_form_field = -1;
    g_form_edit.focused = 0;
    vk_close();
    g_dirty = 1;
}

static void form_activate(int index)
{
    S2M_FormField *f;
    if (index < 0 || index >= g_doc.n_forms)
        return;
    f = &g_doc.forms[index];
    if (f->type == S2M_FIELD_BUTTON) {
        S2M_Node *form = form_ancestor(f->node);
        const char *method = form != NULL
                                 ? s2m_attr_cstr(form, "method") : NULL;
        if (form == NULL) {
            show_modal("Form demo",
                       "This button has no form to submit.");
            return;
        }
        if (f->button_type == 2) {
            set_status("This button has no action");
            return;
        }
        if (f->button_type == 1) {
            reset_form(form);
            return;
        }
        if (form_is_guestbook(form)) {
            submit_post_form(f, form);
            return;
        }
        if (node_has_textarea(form)) {
            show_modal("Form demo",
                       "This demo does not send message forms.");
            return;
        }
        if (method != NULL && strcasecmp(method, "post") == 0) {
            show_modal("Form demo",
                       "This demo does not submit POST forms.");
            return;
        }
        submit_get_form(f, form);
        return;
    }
    if (f->type == S2M_FIELD_SELECT) {
        if (g_form_field == index) {
            select_cycle(index);
        } else {
            if (g_form_field >= 0)
                sync_form_edit();
            g_form_field = index;
            g_form_edit.focused = 0;
            vk_close();
            g_dirty = 1;
        }
        return;
    }
    if (f->type == S2M_FIELD_CHECKBOX || f->type == S2M_FIELD_RADIO) {
        if (f->type == S2M_FIELD_RADIO) {
            if (!f->checked) {
                S2M_Node *form = form_ancestor(f->node);
                int i;
                for (i = 0; i < g_doc.n_forms; ++i) {
                    S2M_FormField *o = &g_doc.forms[i];
                    if (o != f && o->type == S2M_FIELD_RADIO &&
                        strcmp(o->name, f->name) == 0 &&
                        form_ancestor(o->node) == form && o->checked) {
                        o->checked = 0;
                        o->value[0] = 0;
                        refresh_field_rect(i);
                    }
                }
                f->checked = 1;
                copy_text(f->value, sizeof(f->value),
                          f->initial[0] != 0 ? f->initial : "1");
            }
        } else {
            f->checked = !f->checked;
            copy_text(f->value, sizeof(f->value),
                      f->checked ? (f->initial[0] != 0 ? f->initial : "1")
                                 : "");
        }
        g_form_field = index;
        refresh_field_rect(index);
        g_dirty = 1;
        return;
    }
    focus_form_field(index, 1);
}

static void confirm_form_field(void)
{
    S2M_FormField *f;
    int bi;
    if (g_form_field < 0 || g_form_field >= g_doc.n_forms)
        return;
    f = &g_doc.forms[g_form_field];
    if (f->type != S2M_FIELD_TEXT && f->type != S2M_FIELD_PASSWORD)
        return;
    bi = form_submit_button(form_ancestor(f->node));
    if (bi >= 0)
        form_activate(bi);
}

static void focus_next_form(int dir)
{
    int n = g_doc.n_forms;
    int next;
    if (n <= 0)
        return;
    if (g_form_field < 0)
        next = dir > 0 ? 0 : n - 1;
    else if (dir > 0)
        next = (g_form_field + 1) % n;
    else
        next = (g_form_field + n - 1) % n;
    focus_form_field(next, 1);
}

static void focus_url(int select_all, const char *initial)
{
    int n;
    g_url_focus = 1;
    s2m_text_set(&g_url_edit, initial != NULL ? initial : g_url);
    if (select_all)
        s2m_text_select_all(&g_url_edit);
    else
        g_url_edit.cursor = n = g_url_edit.len;
    g_url_edit.focused = 1;
    g_url_edit.blink = 1;
    vk_open(&g_url_edit);
    g_dirty = 1;
}

static void unfocus_url(void)
{
    g_url_focus = 0;
    vk_close();
    g_dirty = 1;
}

static void submit_url(void)
{
    char text[512];
    snprintf(text, sizeof(text), "%s", g_url_edit.text);
    vk_close();
    unfocus_url();
    if (text[0] == 0)
        return;
    navigate_url(text, 1);
}

static void toggle_bookmark(void)
{
    int idx;
    if (g_view != VIEW_BROWSER || g_url[0] == 0)
        return;
    idx = s2m_profile_bookmark_find(&g_profile, g_url);
    if (idx >= 0) {
        s2m_profile_bookmark_remove(&g_profile, idx);
        set_status("Bookmark removed");
    } else {
        s2m_profile_bookmark_add(&g_profile, g_title, g_url);
        set_status("Bookmark added");
    }
    save_profile();
    g_dirty = 1;
}

static void open_link(void)
{
    const char *href;
    char abs[1024];
    if (g_view != VIEW_BROWSER || g_selected < 0 ||
        g_selected >= g_layout.nlinks)
        return;
    href = g_layout.links[g_selected].href.p;
    if (href == NULL || *href == 0)
        return;
    if (g_src == SRC_REMOTE) {
        if (is_web_url(href))
            snprintf(abs, sizeof(abs), "%s", href);
        else if (s2m_url_join(g_url, href, abs, (int)sizeof(abs)) != 0) {
            set_status("Invalid link");
            return;
        }
        navigate_url(abs, 1);
        return;
    }
    if (is_web_url(href)) {
        navigate_url(href, 1);
        return;
    }
    if (strstr(href, "article") != NULL) {
        navigate_url("s2m://article", 1);
        return;
    }
    if (strstr(href, "index") != NULL) {
        navigate_url("s2m://index", 1);
        return;
    }
    set_status("Local link not available");
}

static void options_open(int tab)
{
    g_menu_open = 0;
    g_form_field = -1;
    g_form_edit.focused = 0;
    g_view = VIEW_OPTIONS;
    g_opt_tab = tab;
    g_opt_row = 0;
    g_opt_scroll = 0;
    g_opt_field = 0;
    s2m_text_init(&g_home_edit, g_profile.settings.home);
    s2m_text_init(&g_proxy_edit, g_profile.settings.proxy);
    g_home_edit.focused = 0;
    g_proxy_edit.focused = 0;
    g_dirty = 1;
}

static int options_count(void)
{
    if (g_opt_tab == S2M_OPT_SETTINGS) return 12;
    if (g_opt_tab == S2M_OPT_BOOKMARKS) return 1 + g_profile.nbookmarks;
    if (g_opt_tab == S2M_OPT_HISTORY) return 1 + g_profile.nhistory;
    return 0;
}

static void options_move(int delta)
{
    int n = options_count();
    if (n <= 0)
        return;
    g_opt_row += delta;
    if (g_opt_row < 0) g_opt_row = 0;
    if (g_opt_row >= n) g_opt_row = n - 1;
    if (g_opt_tab == S2M_OPT_BOOKMARKS && g_opt_row > 0) {
        int i = g_opt_row - 1;
        if (i < g_opt_scroll) g_opt_scroll = i;
        if (i >= g_opt_scroll + 7) g_opt_scroll = i - 6;
    } else if (g_opt_tab == S2M_OPT_HISTORY && g_opt_row > 0) {
        int i = g_opt_row - 1;
        if (i < g_opt_scroll) g_opt_scroll = i;
        if (i >= g_opt_scroll + 7) g_opt_scroll = i - 6;
    }
    g_dirty = 1;
}

static void options_save_field(void)
{
    if (g_opt_field == 1) {
        snprintf(g_profile.settings.home, sizeof(g_profile.settings.home),
                 "%s", g_home_edit.text);
    } else if (g_opt_field == 2) {
        char pstat[128];
        snprintf(g_profile.settings.proxy, sizeof(g_profile.settings.proxy),
                 "%.*s", (int)sizeof(g_profile.settings.proxy) - 1,
                 g_proxy_edit.text);
        s2m_ps2_net_set_proxy(g_profile.settings.proxy);
        if (g_net_ready && strcasecmp(g_profile.settings.proxy, "auto") == 0)
            s2m_ps2_net_discover_proxy(NULL, 0, 250);
        s2m_ps2_net_proxy_status(pstat, (int)sizeof(pstat));
        snprintf(g_status, sizeof(g_status), "Proxy: %s", pstat);
    }
    g_home_edit.focused = 0;
    g_proxy_edit.focused = 0;
    g_opt_field = 0;
    vk_close();
    save_profile();
    g_dirty = 1;
}

static void options_activate(void)
{
    if (g_opt_tab == S2M_OPT_SETTINGS) {
        switch (g_opt_row) {
        case 0: {
            int view = g_view;
            g_profile.settings.images = !g_profile.settings.images;
            save_profile();
            reload_current();
            g_view = view;
            break;
        }
        case 1:
            g_profile.settings.dark = !g_profile.settings.dark;
            save_profile();
            break;
        case 2:
            g_profile.settings.scrollbar = !g_profile.settings.scrollbar;
            save_profile();
            break;
        case 3: {
            int view = g_view;
            g_profile.settings.aspect = !g_profile.settings.aspect;
            g_content_w = g_profile.settings.aspect ? GS_W : 640;
            g_off_x = (GS_W - g_content_w) / 2;
            if (g_vmouse_x >= g_content_w)
                g_vmouse_x = g_content_w - 1;
            s2m_ps2_net_set_viewport(g_content_w);
            s2m_layout(&g_doc, &g_layout, g_content_w);
            clamp_scroll();
            g_view = view;
            save_profile();
            break;
        }
        case 4:
            g_profile.settings.network_on_boot =
                !g_profile.settings.network_on_boot;
            save_profile();
            break;
        case 5:
            g_profile.settings.start_mode =
                (g_profile.settings.start_mode + 1) % 3;
            save_profile();
            break;
        case 6:
            g_opt_field = 1;
            s2m_text_set(&g_home_edit, g_profile.settings.home);
            g_home_edit.focused = 1;
            vk_open(&g_home_edit);
            break;
        case 7:
            toggle_proxy_mode(1);
            break;
        case 8:
            g_opt_field = 2;
            s2m_text_set(&g_proxy_edit, g_profile.settings.proxy);
            g_proxy_edit.focused = 1;
            vk_open(&g_proxy_edit);
            break;
        case 9: {
            char found[128];
            if (ensure_net_ready() != 0)
                break;
            if (s2m_ps2_net_discover_proxy(found, (int)sizeof(found), 600) == 0) {
                snprintf(g_profile.settings.proxy,
                         sizeof(g_profile.settings.proxy), "%s", found);
                s2m_ps2_net_set_proxy(found);
                s2m_text_set(&g_proxy_edit, found);
                save_profile();
                snprintf(g_status, sizeof(g_status), "Found LAN proxy: %s",
                         found);
            } else {
                set_status("No S2M proxy found on LAN (port 8080/8081)");
            }
            break;
        }
        case 10:
            s2m_profile_history_clear(&g_profile);
            save_profile();
            set_status("History cleared");
            break;
        case 11:
            s2m_profile_reset(&g_profile);
            s2m_ps2_net_clear_cookies();
            s2m_ps2_net_set_proxy(g_profile.settings.proxy);
            s2m_ps2_net_set_proxy_mode(g_profile.settings.proxy_mode);
            save_profile();
            set_status("Settings and cookies reset");
            break;
        default:
            break;
        }
        g_dirty = 1;
    } else if (g_opt_tab == S2M_OPT_BOOKMARKS) {
        if (g_opt_row == 0) {
            if (g_url[0]) {
                s2m_profile_bookmark_add(&g_profile, g_title, g_url);
                save_profile();
                set_status("Bookmark added");
            }
        } else {
            int i = g_opt_row - 1;
            if (i >= 0 && i < g_profile.nbookmarks)
                navigate_url(g_profile.bookmarks[i].url, 1);
        }
        g_dirty = 1;
    } else if (g_opt_tab == S2M_OPT_HISTORY) {
        if (g_opt_row == 0) {
            s2m_profile_history_clear(&g_profile);
            save_profile();
            set_status("History cleared");
        } else {
            int i = g_opt_row - 1;
            if (i >= 0 && i < g_profile.nhistory)
                navigate_url(g_profile.history[i], 1);
        }
        g_dirty = 1;
    }
}

static void options_delete_bookmark(void)
{
    int i;
    if (g_opt_tab != S2M_OPT_BOOKMARKS || g_opt_row <= 0)
        return;
    i = g_opt_row - 1;
    if (i >= 0 && i < g_profile.nbookmarks) {
        s2m_profile_bookmark_remove(&g_profile, i);
        save_profile();
        if (g_opt_row >= options_count())
            g_opt_row = options_count() - 1;
        g_dirty = 1;
    }
}

static void options_close(void)
{
    g_view = (g_src == SRC_NONE) ? VIEW_START : VIEW_BROWSER;
    g_opt_field = 0;
    g_home_edit.focused = 0;
    g_proxy_edit.focused = 0;
    vk_close();
    g_dirty = 1;
}

static void handle_key(S2M_InputEvent *e)
{
    int ch = e->ch;
    if (g_modal) {
        if (e->key == S2M_KEY_ENTER || e->key == S2M_KEY_ESC)
            dismiss_modal();
        return;
    }
    if (g_modal_lock > 0) {
        if (e->key == S2M_KEY_CHAR && !e->ctrl)
            return;
        g_modal_lock = 0;
    }
    if (g_menu_open) {
        if (e->key == S2M_KEY_ESC) {
            g_menu_open = 0;
            g_dirty = 1;
            return;
        }
        if (e->key == S2M_KEY_UP) {
            if (g_menu_sel > 0) g_menu_sel--;
            g_dirty = 1;
            return;
        }
        if (e->key == S2M_KEY_DOWN) {
            if (g_menu_sel < S2M_MENU_ITEMS - 1) g_menu_sel++;
            g_dirty = 1;
            return;
        }
        if (e->key == S2M_KEY_ENTER) {
            menu_action(g_menu_sel);
            return;
        }
    }
    if (g_vk_visible) {
        if (e->key == S2M_KEY_ESC) {
            vk_close();
            return;
        }
        if (g_vk_target != NULL) {
            if (e->key == S2M_KEY_ENTER) {
                if (g_vk_target == &g_url_edit)
                    submit_url();
                else if (g_opt_field != 0)
                    options_save_field();
                else if (g_vk_target == &g_form_edit) {
                    sync_form_edit();
                    if (g_form_field >= 0) {
                        S2M_FormField *f = &g_doc.forms[g_form_field];
                        if (f->type == S2M_FIELD_TEXT ||
                            f->type == S2M_FIELD_PASSWORD) {
                            vk_close();
                            confirm_form_field();
                            return;
                        }
                    }
                }
                vk_close();
                return;
            }
            if (e->key == S2M_KEY_CHAR || e->key == S2M_KEY_BACKSPACE ||
                e->key == S2M_KEY_DELETE || e->key == S2M_KEY_LEFT ||
                e->key == S2M_KEY_RIGHT || e->key == S2M_KEY_HOME ||
                e->key == S2M_KEY_END) {
                s2m_text_key(g_vk_target, e->key, ch, e->shift, e->ctrl);
                if (g_vk_target == &g_form_edit)
                    sync_form_edit();
                g_dirty = 1;
                return;
            }
        }
        vk_close();
    }
    if (g_url_focus) {
        int r = s2m_text_key(&g_url_edit, e->key, ch, e->shift, e->ctrl);
        if (r == S2M_TEXT_SUBMIT)
            submit_url();
        else if (r == S2M_TEXT_CANCEL)
            unfocus_url();
        g_dirty = 1;
        return;
    }
    if (g_view == VIEW_OPTIONS) {
        if (g_opt_field != 0) {
            S2M_TextInput *f = g_opt_field == 1 ? &g_home_edit : &g_proxy_edit;
            int r = s2m_text_key(f, e->key, ch, e->shift, e->ctrl);
            if (r == S2M_TEXT_SUBMIT)
                options_save_field();
            else if (r == S2M_TEXT_CANCEL) {
                g_opt_field = 0;
                f->focused = 0;
            }
            g_dirty = 1;
            return;
        }
        if (e->key == S2M_KEY_UP) options_move(-1);
        else if (e->key == S2M_KEY_DOWN) options_move(1);
        else if (e->key == S2M_KEY_ENTER) options_activate();
        else if (e->key == S2M_KEY_TAB) {
            g_opt_tab = (g_opt_tab + 1) % 4;
            g_opt_row = 0;
            g_opt_scroll = 0;
            g_dirty = 1;
        } else if (e->key == S2M_KEY_ESC)
            options_close();
        else if (e->key == S2M_KEY_DELETE)
            options_delete_bookmark();
        else if (e->key == S2M_KEY_LEFT || e->key == S2M_KEY_RIGHT) {
            if (g_opt_tab == S2M_OPT_SETTINGS) {
                if (g_opt_row <= 5)
                    options_activate();
                else if (g_opt_row == 7)
                    toggle_proxy_mode(e->key == S2M_KEY_LEFT ? -1 : 1);
            }
        }
        return;
    }
    if (e->ctrl && e->key == S2M_KEY_TAB) {
        tab_switch((g_tab + (e->shift ? g_ntabs - 1 : 1)) % g_ntabs);
        return;
    }
    if (e->ctrl) {
        if (ch == 'l' || ch == 'L') { focus_url(1, NULL); return; }
        if (ch == 'r' || ch == 'R') { reload_current(); return; }
        if (ch == 'd' || ch == 'D') { toggle_bookmark(); return; }
        if (ch == 'o' || ch == 'O') { options_open(S2M_OPT_SETTINGS); return; }
        if (ch == 'p' || ch == 'P') { toggle_proxy_mode(1); return; }
        if (ch == 'h' || ch == 'H') { navigate_url(g_profile.settings.home, 1); return; }
        if (ch == 't' || ch == 'T') { tab_new(); return; }
        if (ch == 'w' || ch == 'W') { tab_close(); return; }
        if (ch == 'm' || ch == 'M') {
            g_menu_open = !g_menu_open;
            if (g_menu_open) g_menu_sel = 0;
            g_dirty = 1;
            return;
        }
    }
    if (g_view == VIEW_BROWSER && e->key == S2M_KEY_TAB &&
        g_layout.nfields > 0) {
        focus_next_form(e->shift ? -1 : 1);
        return;
    }
    if (g_view == VIEW_BROWSER && g_form_field >= 0 && !e->ctrl) {
        S2M_FormField *f = &g_doc.forms[g_form_field];
        if (e->key == S2M_KEY_ESC) {
            unfocus_form();
            return;
        }
        if (e->key == S2M_KEY_TAB) {
            focus_next_form(e->shift ? -1 : 1);
            return;
        }
        if (e->key == S2M_KEY_ENTER) {
            if (f->type == S2M_FIELD_TEXT ||
                f->type == S2M_FIELD_PASSWORD) {
                int bi = form_submit_button(form_ancestor(f->node));
                if (bi >= 0) {
                    form_activate(bi);
                    return;
                }
            }
            form_activate(g_form_field);
            return;
        }
        if (f->type == S2M_FIELD_TEXT || f->type == S2M_FIELD_PASSWORD ||
            f->type == S2M_FIELD_TEXTAREA) {
            if (e->key == S2M_KEY_CHAR || e->key == S2M_KEY_BACKSPACE ||
                e->key == S2M_KEY_DELETE || e->key == S2M_KEY_LEFT ||
                e->key == S2M_KEY_RIGHT || e->key == S2M_KEY_HOME ||
                e->key == S2M_KEY_END) {
                s2m_text_key(&g_form_edit, e->key, ch, e->shift, e->ctrl);
                sync_form_edit();
                g_dirty = 1;
                return;
            }
        }
    }
    if (e->key == S2M_KEY_CHAR && ch >= 32 && g_view == VIEW_START) {
        focus_url(0, "");
        s2m_text_key(&g_url_edit, S2M_KEY_CHAR, ch, 0, 0);
        g_dirty = 1;
        return;
    }
    if (e->key == S2M_KEY_UP) { g_scroll -= 24; g_dirty = 1; }
    else if (e->key == S2M_KEY_DOWN) { g_scroll += 24; g_dirty = 1; }
    else if (e->key == S2M_KEY_LEFT) {
        if (g_selected > 0) g_selected--;
        g_dirty = 1;
    } else if (e->key == S2M_KEY_RIGHT) {
        if (g_selected + 1 < g_layout.nlinks) g_selected++;
        g_dirty = 1;
    } else if (e->key == S2M_KEY_ENTER && g_view == VIEW_BROWSER) {
        open_link();
    } else if (e->key == S2M_KEY_ESC) {
        g_status[0] = 0;
        g_dirty = 1;
    }
}

static int start_bookmark_count(void)
{
    return g_profile.nbookmarks > S2M_START_BOOKMARKS
               ? S2M_START_BOOKMARKS
               : g_profile.nbookmarks;
}

static void start_activate(void)
{
    int n = start_bookmark_count();
    if (g_start_sel == 0) {
        focus_url(0, "");
    } else if (g_start_sel >= 1 && g_start_sel <= n) {
        navigate_url(g_profile.bookmarks[g_start_sel - 1].url, 1);
    } else {
        options_open(S2M_OPT_SETTINGS);
    }
}

static void clamp_scroll(void)
{
    int max = g_layout.height - PAGE_H;
    if (max < 0) max = 0;
    if (g_scroll < 0) g_scroll = 0;
    if (g_scroll > max) g_scroll = max;
}

static void menu_action(int idx)
{
    g_menu_open = 0;
    g_menu_sel = 0;
    switch (idx) {
    case 0: tab_new(); break;
    case 1: reload_current(); break;
    case 2: toggle_bookmark(); break;
    case 3: navigate_url(g_profile.settings.home, 1); break;
    case 4: options_open(S2M_OPT_BOOKMARKS); break;
    case 5: options_open(S2M_OPT_HISTORY); break;
    case 6: options_open(S2M_OPT_SETTINGS); break;
    case 7: toggle_proxy_mode(1); break;
    case 8: options_open(S2M_OPT_ABOUT); break;
    case 9: tab_close(); break;
    case 10: g_quit = 1; break;
    default: break;
    }
    g_dirty = 1;
}

static int hull_click(int x, int y)
{
    if (g_menu_open) {
        int mx = g_content_w - S2M_MENU_W - 8;
        int my = S2M_HULL_H + 4;
        if (x >= mx && x < mx + S2M_MENU_W &&
            y >= my + 4 && y < my + 4 + S2M_MENU_ITEMS * S2M_MENU_ITEM_H) {
            int idx = (y - (my + 4)) / S2M_MENU_ITEM_H;
            menu_action(idx);
        } else {
            g_menu_open = 0;
            g_dirty = 1;
        }
        return 1;
    }

    if (y < S2M_HULL_TABS_H) {
        int i;
        for (i = 0; i < g_ntabs; ++i) {
            int tx = 8 + i * 148;
            if (x >= tx + 126 && x <= tx + 144) {
                g_tab = i;
                tab_close();
                return 1;
            }
            if (x >= tx && x < tx + 126) {
                tab_switch(i);
                return 1;
            }
        }
        if (x >= 8 + g_ntabs * 148 && x <= 24 + g_ntabs * 148) {
            tab_new();
            return 1;
        }
        return 0;
    }
    if (y >= 34 && y <= 62) {
        if (x >= 10 && x <= 34) { go_back(); return 1; }
        if (x >= 36 && x <= 60) { go_forward(); return 1; }
        if (x >= 62 && x <= 88) { reload_current(); return 1; }
        if (x >= g_content_w - 112 && x < g_content_w - 88) { toggle_proxy_mode(1); return 1; }
        if (x >= g_content_w - 88 && x <= g_content_w - 60) { toggle_bookmark(); return 1; }
        if (x >= g_content_w - 52 && x <= g_content_w - 8) {
            g_menu_open = !g_menu_open;
            if (g_menu_open)
                g_menu_sel = 0;
            g_dirty = 1;
            return 1;
        }
        if (x >= 96 && x <= g_content_w - 48) {
            if (!g_url_focus)
                focus_url(1, NULL);
            s2m_text_click(&g_url_edit, x - 130, g_content_w - 240);
            g_dirty = 1;
            return 1;
        }
    }
    if (g_url_focus) {
        g_url_focus = 0;
        g_dirty = 1;
    }
    return 0;
}

static int link_at(int x, int y)
{
    int i;
    int py = y - S2M_HULL_H + g_scroll;
    for (i = 0; i < g_layout.nlinks; ++i) {
        const S2M_Link *l = &g_layout.links[i];
        if (x >= l->x && x < l->x + l->w && py >= l->y && py < l->y + l->h)
            return i;
    }
    return -1;
}

static int field_at(int x, int y)
{
    int i;
    int py = y - S2M_HULL_H + g_scroll;
    for (i = 0; i < g_layout.nfields; ++i) {
        const S2M_FieldRect *f = &g_layout.fields[i];
        if (x >= f->x && x < f->x + f->w &&
            py >= f->y && py < f->y + f->h)
            return f->index;
    }
    return -1;
}

static void handle_mouse_click(int x, int y)
{
    if (g_modal) {
        dismiss_modal();
        return;
    }
    if (g_vk_visible) {
        int i = s2m_ui_hit_test(&g_vk_hits, x, y);
        if (i >= 0 && g_vk_hits.hits[i].kind == S2M_HIT_VK_KEY) {
            vk_press(g_vk_hits.hits[i].index);
            return;
        }
        return;
    }
    if (hull_click(x, y))
        return;
    if (g_view == VIEW_START) {
        int i = s2m_ui_hit_test(&g_hits, x, y);
        if (i >= 0) {
            S2M_UiHit *h = &g_hits.hits[i];
            if (h->kind == S2M_HIT_START_SEARCH) {
                focus_url(0, "");
            } else if (h->kind == S2M_HIT_START_OPTIONS) {
                options_open(S2M_OPT_SETTINGS);
            } else if (h->kind == S2M_HIT_START_BOOKMARK) {
                if (h->index < g_profile.nbookmarks)
                    navigate_url(g_profile.bookmarks[h->index].url, 1);
            }
        }
        return;
    }
    if (g_view == VIEW_OPTIONS) {
        int i = s2m_ui_hit_test(&g_hits, x, y);
        if (i >= 0) {
            S2M_UiHit *h = &g_hits.hits[i];
            if (h->kind == S2M_HIT_OPT_BACK) options_close();
            else if (h->kind == S2M_HIT_OPT_TAB) {
                g_opt_tab = h->index;
                g_opt_row = 0;
                g_opt_scroll = 0;
                g_opt_field = 0;
                g_dirty = 1;
            } else if (h->kind == S2M_HIT_OPT_DELETE) {
                int bi = h->index;
                if (bi >= 0 && bi < g_profile.nbookmarks) {
                    s2m_profile_bookmark_remove(&g_profile, bi);
                    save_profile();
                    g_dirty = 1;
                }
            } else if (h->kind == S2M_HIT_OPT_ADD) {
                g_opt_row = 0;
                options_activate();
            } else if (h->kind == S2M_HIT_OPT_CLEAR) {
                g_opt_row = 0;
                options_activate();
            } else if (h->kind == S2M_HIT_OPT_ROW) {
                g_opt_row = h->index;
                if (g_opt_tab == S2M_OPT_BOOKMARKS && g_opt_row > 0) {
                    int bi = g_opt_row - 1;
                    if (bi < g_profile.nbookmarks)
                        navigate_url(g_profile.bookmarks[bi].url, 1);
                } else if (g_opt_tab == S2M_OPT_HISTORY && g_opt_row > 0) {
                    int hi = g_opt_row - 1;
                    if (hi < g_profile.nhistory)
                        navigate_url(g_profile.history[hi], 1);
                } else {
                    options_activate();
                }
            }
        }
        return;
    }
    if (g_view == VIEW_BROWSER) {
        int fi = field_at(x, y);
        if (fi >= 0) {
            form_activate(fi);
            return;
        }
        if (g_form_field >= 0)
            unfocus_form();
        {
        int li = link_at(x, y);
        if (li >= 0) {
            g_selected = li;
            open_link();
            return;
        }
        if (x >= g_content_w - 8 && g_layout.height > PAGE_H) {
            int max = g_layout.height - PAGE_H;
            int rel = y - S2M_HULL_H;
            if (rel < 0) rel = 0;
            g_scroll = rel * max / PAGE_H;
            g_dirty = 1;
        }
        }
    }
}

static void handle_mouse_move(int x, int y)
{
    if (g_view == VIEW_BROWSER && y >= S2M_HULL_H) {
        int li = link_at(x, y);
        if (li != g_selected) {
            g_selected = li;
            g_hover_pending = 12;
        }
    }
}

static void vmouse_off(void)
{
    if (!g_vmouse_on)
        return;
    g_vmouse_on = 0;
    g_dirty = 1;
}

static void vmouse_update(const struct padButtonStatus *pad)
{
    int ax, ay, dx = 0, dy = 0;
    if (pad == NULL)
        return;
    if (pad->mode != 0x73 && pad->mode != 0x79)
        return; /* only analog DualShock modes have a usable stick */
    if (!g_vmouse_cal) {
        g_vmouse_cx = pad->ljoy_h;
        g_vmouse_cy = pad->ljoy_v;
        g_vmouse_cal = 1;
        return;
    }
    ax = (int)pad->ljoy_h - g_vmouse_cx;
    ay = (int)pad->ljoy_v - g_vmouse_cy;
    if (ax > 32)
        dx = 1 + (ax - 32) / 24;
    else if (ax < -32)
        dx = -1 + (ax + 32) / 24;
    if (ay > 32)
        dy = 1 + (ay - 32) / 24;
    else if (ay < -32)
        dy = -1 + (ay + 32) / 24;
    if (dx > 6) dx = 6;
    if (dx < -6) dx = -6;
    if (dy > 6) dy = 6;
    if (dy < -6) dy = -6;
    if (dx == 0 && dy == 0)
        return;
    if (!g_vmouse_on) {
        g_vmouse_on = 1;
        g_vmouse_x = g_content_w / 2;
        g_vmouse_y = (S2M_HULL_H + GS_H) / 2;
        set_status("Virtual mouse: left stick + X");
    }
    g_vmouse_x += dx;
    g_vmouse_y += dy;
    if (g_vmouse_x < 0) g_vmouse_x = 0;
    if (g_vmouse_x >= g_content_w) g_vmouse_x = g_content_w - 1;
    if (g_vmouse_y < 0) g_vmouse_y = 0;
    if (g_vmouse_y >= GS_H) g_vmouse_y = GS_H - 1;
    handle_mouse_move(g_vmouse_x, g_vmouse_y);
    g_cursor_moved = 1;
    g_cursor_dirty = 1;
}

static void wheel_scroll(int dir)
{
    if (g_view == VIEW_BROWSER) {
        g_scroll += dir > 0 ? 48 : -48;
        clamp_scroll();
        g_dirty = 1;
    } else if (g_view == VIEW_OPTIONS &&
               (g_opt_tab == S2M_OPT_BOOKMARKS ||
                g_opt_tab == S2M_OPT_HISTORY)) {
        options_move(dir);
    } else if (g_view == VIEW_START) {
        int n = start_bookmark_count();
        g_start_sel += dir;
        if (g_start_sel < 0) g_start_sel = 0;
        if (g_start_sel > n + 1) g_start_sel = n + 1;
        g_dirty = 1;
    }
}

static void wheel_update(const struct padButtonStatus *pad)
{
    int d, dir;
    if (pad == NULL)
        return;
    if (pad->mode != 0x73 && pad->mode != 0x79)
        return;
    if (!g_wheel_cal) {
        g_wheel_cx = pad->rjoy_h;
        g_wheel_cy = pad->rjoy_v;
        g_wheel_cal = 1;
        return;
    }
    if (g_menu_open || g_vk_visible)
        return;
    d = (int)pad->rjoy_v - g_wheel_cy;
    if (abs((int)pad->rjoy_h - g_wheel_cx) > abs(d))
        d = (int)pad->rjoy_h - g_wheel_cx;
    dir = d < -40 ? -1 : d > 40 ? 1 : 0;
    if (dir == 0) {
        g_wheel_dir = 0;
        g_wheel_wait = 0;
        return;
    }
    if (dir != g_wheel_dir) {
        g_wheel_dir = dir;
        g_wheel_wait = 10;
        wheel_scroll(dir);
    } else if (g_wheel_wait > 0) {
        g_wheel_wait--;
    } else {
        g_wheel_wait = 4;
        wheel_scroll(dir);
    }
}

static void handle_pad(unsigned short pressed)
{
    if (g_modal) {
        if (pressed)
            dismiss_modal();
        return;
    }
    if (g_menu_open) {
        if (pressed & PAD_UP) {
            if (g_menu_sel > 0) g_menu_sel--;
            g_dirty = 1;
            return;
        }
        if (pressed & PAD_DOWN) {
            if (g_menu_sel < S2M_MENU_ITEMS - 1) g_menu_sel++;
            g_dirty = 1;
            return;
        }
        if (pressed & PAD_CROSS) {
            menu_action(g_menu_sel);
            return;
        }
        if (pressed & (PAD_CIRCLE | PAD_TRIANGLE | PAD_START)) {
            g_menu_open = 0;
            g_dirty = 1;
            return;
        }
    }
    if (g_vmouse_on) {
        if (pressed & PAD_CROSS) {
            handle_mouse_click(g_vmouse_x, g_vmouse_y);
            g_dirty = 1;
            return;
        }
        if (pressed & PAD_CIRCLE) {
            vmouse_off();
            set_status("Virtual mouse off");
            return;
        }
        if (pressed & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT |
                       PAD_TRIANGLE | PAD_SQUARE |
                       PAD_L1 | PAD_R1 | PAD_L2 | PAD_R2 |
                       PAD_SELECT | PAD_START)) {
            vmouse_off();
            set_status("Virtual mouse off");
            /* fall through so the same press keeps its normal action */
        }
    }
    if (g_vk_visible) {
        if (pressed & PAD_UP) vk_move(0, -1);
        if (pressed & PAD_DOWN) vk_move(0, 1);
        if (pressed & PAD_LEFT) vk_move(-1, 0);
        if (pressed & PAD_RIGHT) vk_move(1, 0);
        if (pressed & PAD_CROSS) vk_type_current();
        if (pressed & PAD_SQUARE) {
            if (g_vk_target != NULL) {
                s2m_text_key(g_vk_target, S2M_KEY_BACKSPACE, 0, 0, 0);
                g_dirty = 1;
            }
        }
        if (pressed & PAD_TRIANGLE) vk_press(S2M_VK_ENTER);
        if (pressed & PAD_CIRCLE) vk_press(S2M_VK_CLOSE);
        if (pressed & PAD_L1) { g_vk_shift = !g_vk_shift; g_dirty = 1; }
        if (pressed & PAD_R1) {
            if (g_vk_target != NULL) {
                s2m_text_key(g_vk_target, S2M_KEY_CHAR, ' ', 0, 0);
                g_dirty = 1;
            }
        }
        if (pressed & PAD_START) vk_close();
        return;
    }
    if (g_url_focus) {
        if (pressed & PAD_SELECT) {
            if (g_vk_visible)
                vk_close();
            else
                vk_open(&g_url_edit);
            return;
        }
        if (pressed & (PAD_CIRCLE | PAD_TRIANGLE)) {
            unfocus_url();
        } else if (pressed & PAD_CROSS) {
            submit_url();
        } else if (pressed & PAD_START) {
            g_quit = 1;
        }
        return;
    }
    if (g_view == VIEW_OPTIONS) {
        if (g_opt_field != 0) {
            S2M_TextInput *f = g_opt_field == 1 ? &g_home_edit : &g_proxy_edit;
            if (pressed & PAD_SELECT) {
                if (g_vk_visible)
                    vk_close();
                else
                    vk_open(f);
                return;
            }
            if (pressed & PAD_CROSS) options_save_field();
            if (pressed & (PAD_CIRCLE | PAD_TRIANGLE)) {
                g_opt_field = 0;
                vk_close();
            }
            g_dirty = 1;
            return;
        }
        if (pressed & PAD_L1) {
            g_opt_tab = (g_opt_tab + 3) % 4;
            g_opt_row = 0; g_opt_scroll = 0; g_dirty = 1;
        }
        if (pressed & PAD_R1) {
            g_opt_tab = (g_opt_tab + 1) % 4;
            g_opt_row = 0; g_opt_scroll = 0; g_dirty = 1;
        }
        if (pressed & PAD_UP) options_move(-1);
        if (pressed & PAD_DOWN) options_move(1);
        if (pressed & PAD_LEFT) {
            if (g_opt_tab == S2M_OPT_SETTINGS) {
                if (g_opt_row <= 5) options_activate();
                else if (g_opt_row == 7) toggle_proxy_mode(-1);
            }
        }
        if (pressed & PAD_RIGHT) {
            if (g_opt_tab == S2M_OPT_SETTINGS) {
                if (g_opt_row <= 5) options_activate();
                else if (g_opt_row == 7) toggle_proxy_mode(1);
            }
        }
        if (pressed & PAD_CROSS) options_activate();
        if (pressed & PAD_SQUARE) options_delete_bookmark();
        if (pressed & (PAD_CIRCLE | PAD_TRIANGLE | PAD_START)) options_close();
        return;
    }
    if (g_view == VIEW_START) {
        int n = start_bookmark_count();
        if (pressed & PAD_UP) { if (g_start_sel > 0) g_start_sel--; g_dirty = 1; }
        if (pressed & PAD_DOWN) { if (g_start_sel < n + 1) g_start_sel++; g_dirty = 1; }
        if (pressed & PAD_CROSS) start_activate();
        if (pressed & PAD_L3) {
            if (g_ntabs > 1) tab_switch((g_tab + g_ntabs - 1) % g_ntabs);
        }
        if (pressed & PAD_R3) {
            if (g_ntabs > 1) tab_switch((g_tab + 1) % g_ntabs);
        }
        if (pressed & PAD_L2) focus_url(1, NULL);
        if (pressed & PAD_SELECT) options_open(S2M_OPT_SETTINGS);
        if (pressed & PAD_START) g_quit = 1;
        return;
    }
    if (g_form_field >= 0) {
        if (pressed & PAD_SELECT) {
            if (g_vk_visible)
                vk_close();
            else
                vk_open(&g_form_edit);
            return;
        }
        if (pressed & PAD_CROSS) {
            form_activate(g_form_field);
            return;
        }
        if (pressed & (PAD_CIRCLE | PAD_TRIANGLE)) {
            unfocus_form();
            return;
        }
    }
    if (pressed & PAD_UP) { g_scroll -= 24; clamp_scroll(); g_dirty = 1; }
    if (pressed & PAD_DOWN) { g_scroll += 24; clamp_scroll(); g_dirty = 1; }
    if (pressed & PAD_LEFT) { if (g_selected > 0) g_selected--; g_dirty = 1; }
    if (pressed & PAD_RIGHT) {
        if (g_selected + 1 < g_layout.nlinks) g_selected++;
        g_dirty = 1;
    }
    if (pressed & PAD_L1) { g_scroll -= PAGE_H - 32; clamp_scroll(); g_dirty = 1; }
    if (pressed & PAD_R1) { g_scroll += PAGE_H - 32; clamp_scroll(); g_dirty = 1; }
    if (pressed & PAD_CROSS) open_link();
    if (pressed & PAD_TRIANGLE) go_back();
    if (pressed & PAD_SQUARE) go_forward();
    if (pressed & PAD_CIRCLE) reload_current();
    if (pressed & PAD_L3) {
        if (g_layout.nfields > 0)
            focus_next_form(-1);
        else if (g_ntabs > 1)
            tab_switch((g_tab + g_ntabs - 1) % g_ntabs);
    }
    if (pressed & PAD_R3) {
        if (g_layout.nfields > 0)
            focus_next_form(1);
        else if (g_ntabs > 1)
            tab_switch((g_tab + 1) % g_ntabs);
    }
    if (pressed & PAD_L2) focus_url(1, NULL);
    if (pressed & PAD_R2) toggle_bookmark();
    if (pressed & PAD_SELECT) options_open(S2M_OPT_SETTINGS);
    if (pressed & PAD_START) g_quit = 1;
}

static void swap_bgr(void)
{
    int i;
    for (i = 0; i < GS_W * GS_H; ++i) {
        uint32_t c = g_fb[i];
        g_fb[i] = (c & 0xFF00FF00u) | ((c & 0xFFu) << 16) |
                  ((c >> 16) & 0xFFu);
    }
}

static void send_frame(void)
{
    gsKit_texture_send_inline(g_gs, (u32 *)g_fb, GS_W, GS_H, g_tex.Vram,
                              GS_PSM_CT32, GS_W / 64, 0);
    gsKit_clear(g_gs, GS_SETREG_RGBAQ(0, 0, 0, 0, 0));
    gsKit_prim_sprite_texture(g_gs, &g_tex, 0, 0, 0, 0, GS_W, GS_H,
                              GS_W, GS_H, 1, 0x80808080);
    gsKit_queue_exec(g_gs);
    gsKit_vsync_nowait();
}

static void upload_frame(void)
{
    swap_bgr();
    send_frame();
}

static void fill_hull_tabs(S2M_HullState *st)
{
    int i;
    for (i = 0; i < g_ntabs && i < 4; ++i)
        st->tab_titles[i] = g_tabs[i].title;
    st->tab_count = g_ntabs;
    st->tab_active = g_tab;
}

static void compose(void)
{
    S2M_HullState st;
    int y;
    if (g_view == VIEW_START) {
        s2m_ui_start_draw(g_scene, g_content_w, g_content_h, &g_profile, &g_logo,
                          g_start_sel, g_profile.settings.dark, g_status, &g_hits);
        memset(&st, 0, sizeof(st));
        st.tab_title = "New Tab";
        st.url = "s2m://start";
        st.can_back = g_nav_pos > 0;
        st.can_forward = g_nav_pos + 1 < g_nav_n;
        st.starred = 0;
        st.proxy_mode = g_profile.settings.proxy_mode;
        st.menu_open = g_menu_open;
        st.menu_sel = g_menu_sel;
        fill_hull_tabs(&st);
        st.url_focused = g_url_focus;
        st.url_edit = g_url_focus ? &g_url_edit : NULL;
        s2m_hull_draw(g_scene, g_content_w, g_content_h, &st);
    } else if (g_view == VIEW_OPTIONS) {
        s2m_ui_options_draw(g_scene, g_content_w, g_content_h, &g_profile, g_opt_tab,
                            g_opt_row, g_opt_scroll, g_opt_field,
                            &g_home_edit, &g_proxy_edit, g_net_info,
                            g_status, g_profile.settings.dark, &g_hits);
        memset(&st, 0, sizeof(st));
        st.tab_title = "Options";
        st.url = "s2m://options";
        st.can_back = g_nav_pos > 0;
        st.can_forward = g_nav_pos + 1 < g_nav_n;
        st.proxy_mode = g_profile.settings.proxy_mode;
        st.menu_open = g_menu_open;
        st.menu_sel = g_menu_sel;
        fill_hull_tabs(&st);
        st.url_focused = g_url_focus;
        st.url_edit = g_url_focus ? &g_url_edit : NULL;
        s2m_hull_draw(g_scene, g_content_w, g_content_h, &st);
    } else {
        s2m_render_set_scrollbar(g_profile.settings.scrollbar);
        g_layout.active_field = g_form_field;
        s2m_render_theme(&g_layout, g_page, g_content_w, PAGE_H, g_scroll, g_selected,
                         g_profile.settings.dark,
                         g_profile.settings.dark ? 0xFF202124u : 0xFFFFFFFFu);
        for (y = 0; y < PAGE_H; ++y)
            memcpy(&g_scene[(y + S2M_HULL_H) * g_content_w],
                   &g_page[y * g_content_w],
                   (size_t)g_content_w * sizeof(uint32_t));
        memset(&st, 0, sizeof(st));
        st.tab_title = g_title;
        st.url = g_url;
        st.link_url = (g_status[0] != 0)
                          ? g_status
                          : (g_selected >= 0 && g_selected < g_layout.nlinks
                                 ? g_layout.links[g_selected].href.p
                                 : NULL);
        st.can_back = g_nav_pos > 0;
        st.can_forward = g_nav_pos + 1 < g_nav_n;
        st.starred = s2m_profile_bookmark_find(&g_profile, g_url) >= 0;
        st.proxy_mode = g_profile.settings.proxy_mode;
        st.menu_open = g_menu_open;
        st.menu_sel = g_menu_sel;
        fill_hull_tabs(&st);
        st.url_focused = g_url_focus;
        st.url_edit = g_url_focus ? &g_url_edit : NULL;
        s2m_hull_draw(g_scene, g_content_w, g_content_h, &st);
    }
    if (g_vk_visible)
        s2m_ui_vk_draw(g_scene, g_content_w, g_content_h, g_vk_row, g_vk_col,
                       g_vk_shift, g_profile.settings.dark, g_vk_target,
                       &g_vk_hits);
    {
        int yy;
        for (yy = 0; yy < GS_H; ++yy)
            memset(&g_fb[yy * GS_W], 0, (size_t)GS_W * sizeof(uint32_t));
        for (yy = 0; yy < g_content_h; ++yy)
            memcpy(&g_fb[yy * GS_W + g_off_x],
                   &g_scene[yy * g_content_w],
                   (size_t)g_content_w * sizeof(uint32_t));
    }
    if (g_modal)
        s2m_ui_modal_draw(g_fb, GS_W, GS_H, g_modal_title, g_modal_msg,
                          g_profile.settings.dark);
}

static int cursor_pos(int *x, int *y)
{
    if (g_vmouse_on) {
        *x = g_vmouse_x + g_off_x;
        *y = g_vmouse_y;
        return 1;
    }
    if (g_input.mouse_present) {
        *x = g_input.mouse_x;
        *y = g_input.mouse_y;
        return 1;
    }
    return 0;
}

static void cursor_restore(void)
{
    int x0 = g_cursor_x - 2, y0 = g_cursor_y - 2;
    int x1 = g_cursor_x + 18, y1 = g_cursor_y + 20;
    int y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= GS_W) x1 = GS_W - 1;
    if (y1 >= GS_H) y1 = GS_H - 1;
    if (x1 < x0 || y1 < y0)
        return;
    for (y = y0; y <= y1; ++y)
        memcpy(&g_fb[y * GS_W + x0], &g_base[y * GS_W + x0],
               (size_t)(x1 - x0 + 1) * sizeof(uint32_t));
}

static void cursor_draw(void)
{
    int x, y;
    if (g_cursor_drawn)
        cursor_restore();
    g_cursor_drawn = 0;
    if (!cursor_pos(&x, &y))
        return;
    s2m_ui_cursor(g_fb, GS_W, GS_H, x, y);
    g_cursor_drawn = 1;
    g_cursor_x = x;
    g_cursor_y = y;
}

static void cursor_update(void)
{
    if (!g_base_valid) {
        g_dirty = 1;
        return;
    }
    cursor_draw();
    send_frame();
    g_cursor_dirty = 0;
}

static void present(void)
{
    compose();
    swap_bgr();
    memcpy(g_base, g_fb, sizeof(g_fb));
    g_base_valid = 1;
    g_cursor_drawn = 0;
    cursor_draw();
    send_frame();
    g_dirty = 0;
    g_cursor_dirty = 0;
    g_hover_pending = 0;
}

static void loading_step(int progress, const char *stage, const char *detail)
{
    s2m_ui_loading_draw(g_fb, GS_W, GS_H, progress, stage, detail, &g_logo);
    upload_frame();
}

static void init_logo(void)
{
    S2M_Document d;
    uint32_t *px = NULL;
    int w = 0, h = 0;
    s2m_arena_init(&g_logo_arena, g_logo_mem, sizeof(g_logo_mem));
    memset(&d, 0, sizeof(d));
    d.arena = &g_logo_arena;
    if (s2m_image_decode(&d, s2m_demo_logo, s2m_demo_logo_len,
                         &px, &w, &h) == 0) {
        g_logo.pixels = px;
        g_logo.sw = w;
        g_logo.sh = h;
        g_logo.w = (uint16_t)w;
        g_logo.h = (uint16_t)h;
        g_logo.x = 0;
        g_logo.y = 0;
    }
}

static void boot_start_page(void)
{
    int mode = g_profile.settings.start_mode;
    if (mode == 1 && g_profile.settings.last_url[0] != 0) {
        if (navigate_url(g_profile.settings.last_url, 0) == 0)
            return;
    } else if (mode == 2 && g_profile.settings.home[0] != 0) {
        if (navigate_url(g_profile.settings.home, 0) == 0)
            return;
    }
    set_start_page();
}

static void pad_configure(void)
{
    int tries;
    for (tries = 0; tries < 100; ++tries) {
        int st = padGetState(0, 0);
        if (st == PAD_STATE_STABLE)
            break;
        if (st == PAD_STATE_DISCONN || st == PAD_STATE_ERROR)
            return;
        DelayThread(16000);
    }
    /* DualShock analog mode: right/left sticks are only reported here. */
    padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
}

static void init_gs(void)
{
    g_gs = gsKit_init_global();
    g_gs->Mode = GS_MODE_DTV_480P;
    g_gs->Interlace = GS_NONINTERLACED;
    g_gs->Field = GS_FRAME;
    g_gs->Width = GS_W;
    g_gs->Height = GS_H;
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
    gsKit_vsync_nowait();

    memset(&g_tex, 0, sizeof(g_tex));
    g_tex.Width = GS_W;
    g_tex.Height = GS_H;
    g_tex.PSM = GS_PSM_CT32;
    g_tex.Filter = GS_FILTER_NEAREST;
    g_tex.Mem = (u32 *)g_fb;
    g_tex.TBW = GS_W / 64;
    g_tex.Vram = gsKit_vram_alloc(g_gs, gsKit_texture_size(GS_W, GS_H,
                                                           GS_PSM_CT32),
                                  GSKIT_ALLOC_USERBUFFER);
}

int main(int argc, char **argv)
{
    struct padButtonStatus pad;
    unsigned short prev = 0;
    int i = 0;
    (void)argc;
    (void)argv;

    SifInitRpc(0);
    s2m_arena_init(&g_arena, g_arena_mem, sizeof(g_arena_mem));
    init_gs();
    if (g_tex.Vram == 0) {
        for (;;) {
            gsKit_clear(g_gs, GS_SETREG_RGBAQ(0xFF, 0, 0, 0x80, 0));
            gsKit_queue_exec(g_gs);
            gsKit_sync_flip(g_gs);
            DelayThread(16000);
        }
    }
    init_logo();
    loading_step(3, "Starting S2M Browser", "Initializing the engine");
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    padInit(0);
    padPortOpen(0, 0, g_pad_buf);
    pad_configure();
    loading_step(6, "Starting pad", "Controller services ready");

    s2m_profile_load(&g_profile);
    g_content_w = g_profile.settings.aspect ? GS_W : 640;
    g_content_h = GS_H;
    g_off_x = (GS_W - g_content_w) / 2;
    s2m_text_init(&g_url_edit, "");
    s2m_text_init(&g_form_edit, "");
    s2m_ps2_net_set_proxy(g_profile.settings.proxy);
    s2m_ps2_net_set_proxy_mode(g_profile.settings.proxy_mode);
    s2m_ps2_net_set_viewport(g_content_w);
    loading_step(12, "Loading settings", "Reading search path and bookmarks");
    s2m_input_init();
    loading_step(24, "Starting USB input", "Keyboard and mouse are optional");

    g_net_ready = 0;
    if (g_profile.settings.network_on_boot) {
        char err[160];
        loading_step(38, "Starting network", "DHCP, link and DNS");
        if (s2m_ps2_net_init(err, (int)sizeof(err)) == 0) {
            g_net_ready = 1;
            s2m_ps2_net_info(g_net_info, (int)sizeof(g_net_info));
            loading_step(66, "Network ready", g_net_info);
        } else {
            snprintf(g_net_info, sizeof(g_net_info), "offline");
            snprintf(g_status, sizeof(g_status), "Network: %s", err);
            loading_step(66, "Network unavailable", "Continuing offline");
        }
    } else {
        snprintf(g_net_info, sizeof(g_net_info), "disabled");
        loading_step(66, "Network disabled", "Set it in Options");
    }

    loading_step(74, "Preparing start page", "Loading index and bookmarks");
    try_external_index();
    boot_start_page();
    if (g_nav_n == 0)
        nav_push(g_view == VIEW_START ? "s2m://start" : g_url);
    tab_save();
    loading_step(92, "Rendering start page", "Fonts, layout and hull");
    compose();
    upload_frame();
    loading_step(100, "Ready", "Starting the browser loop");
    DelayThread(200000);

    while (!g_quit) {
        int j;
        unsigned short pressed = 0;
        g_cursor_moved = 0;
        s2m_input_poll(&g_input);
        for (j = 0; j < g_input.nevents; ++j)
            handle_key(&g_input.events[j]);
        if (padRead(0, 0, &pad)) {
            unsigned short buttons = (unsigned short)(0xFFFF ^ pad.btns);
            pressed = (unsigned short)(buttons & ~prev);
            prev = buttons;
            vmouse_update(&pad);
            wheel_update(&pad);
        }
        if (pressed)
            handle_pad(pressed);

        if (g_input.mouse_prev != g_input.mouse_buttons) {
            if ((g_input.mouse_buttons & 1) && !(g_input.mouse_prev & 1)) {
                int mx = g_input.mouse_x - g_off_x;
                if (mx >= 0 && mx < g_content_w)
                    handle_mouse_click(mx, g_input.mouse_y);
            }
            if ((g_input.mouse_buttons & 2) && !(g_input.mouse_prev & 2))
                go_back();
        }
        if (g_input.mouse_moved) {
            int mx = g_input.mouse_x - g_off_x;
            if (mx >= 0 && mx < g_content_w)
                handle_mouse_move(mx, g_input.mouse_y);
            g_cursor_moved = 1;
            g_cursor_dirty = 1;
        }
        if (g_input.mouse_wheel != 0) {
            if (g_view == VIEW_BROWSER) {
                g_scroll += (g_input.mouse_wheel > 0 ? -48 : 48);
                clamp_scroll();
                g_dirty = 1;
            } else if (g_view == VIEW_OPTIONS &&
                       (g_opt_tab == S2M_OPT_BOOKMARKS ||
                        g_opt_tab == S2M_OPT_HISTORY)) {
                options_move(g_input.mouse_wheel > 0 ? -1 : 1);
            }
        }
        if (g_modal_lock > 0)
            g_modal_lock--;
        if (g_url_focus)
            g_url_edit.blink = ((i++ / 30) & 1) ? 1 : 0;
        if (g_form_field >= 0) {
            sync_form_edit();
            g_form_edit.blink = ((i++ / 30) & 1) ? 1 : 0;
        }

        if (g_hover_pending > 0 && !g_cursor_moved) {
            g_hover_pending--;
            if (g_hover_pending == 0)
                g_dirty = 1;
        }
        if (g_dirty) {
            clamp_scroll();
            present();
        } else if (g_cursor_dirty) {
            cursor_update();
        }
        DelayThread(16000);
    }

    s2m_input_shutdown();
    padPortClose(0, 0);
    gsKit_deinit_global(g_gs);
    return 0;
}
