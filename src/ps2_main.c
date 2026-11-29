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
#include "settings.h"
#include "textinput.h"
#include "ui.h"
#include "ps2_input.h"

#define SCR_W 640
#define SCR_H 448
#define PAGE_H (SCR_H - S2M_CHROME_H)

enum { VIEW_START = 0, VIEW_BROWSER = 1, VIEW_OPTIONS = 2 };
enum { SRC_NONE = 0, SRC_INDEX, SRC_ARTICLE, SRC_REMOTE };

static uint32_t g_fb[SCR_W * SCR_H] __attribute__((aligned(64)));
static uint32_t g_page[SCR_W * PAGE_H];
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

static int g_view;
static int g_src;
static int g_scroll;
static int g_selected;
static int g_dirty = 1;
static int g_quit;
static char g_url[512];
static char g_title[160];
static char g_status[200];
static char g_net_info[160];
static int g_net_ready;

static unsigned char *g_remote_html;
static int g_remote_len;

static char g_nav[32][512];
static int g_nav_n;
static int g_nav_pos;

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
        if (strncmp(src, "http://", 7) == 0)
            snprintf(url, sizeof(url), "%s", src);
        else if (base != NULL && strncmp(base, "http://", 7) == 0)
            s2m_url_join(base, src, url, (int)sizeof(url));
        if (url[0] != 0) {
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

static void present(void);

static int prepare_html(const unsigned char *data, int len, const char *url,
                        int src)
{
    if (data == NULL || len <= 0)
        return -1;
    s2m_arena_reset(&g_arena);
    if (s2m_html_parse(&g_doc, &g_arena, (const char *)data, len, url) != 0) {
        set_status("Parse error");
        return -1;
    }
    if (g_profile.settings.images)
        s2m_load_images(&g_doc, url, ps2_image_loader, NULL);
    s2m_layout(&g_doc, &g_layout, SCR_W);
    g_src = src;
    g_scroll = 0;
    g_selected = 0;
    snprintf(g_url, sizeof(g_url), "%s", url != NULL ? url : "");
    if (g_doc.title.p != NULL && g_doc.title.len > 0)
        snprintf(g_title, sizeof(g_title), "%.*s", g_doc.title.len, g_doc.title.p);
    else
        snprintf(g_title, sizeof(g_title), "%s", url != NULL ? url : "");
    g_view = VIEW_BROWSER;
    g_status[0] = 0;
    g_dirty = 1;
    return 0;
}

static int load_embedded(int index, int remember)
{
    (void)remember;
    if (index < 0 || index >= 2)
        return -1;
    if (g_remote_html != NULL) {
        free(g_remote_html);
        g_remote_html = NULL;
        g_remote_len = 0;
    }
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

static void set_start_page(void)
{
    g_view = VIEW_START;
    g_src = SRC_NONE;
    g_scroll = 0;
    g_selected = -1;
    g_start_sel = 0;
    snprintf(g_url, sizeof(g_url), "s2m://start");
    snprintf(g_title, sizeof(g_title), "New Tab");
    g_dirty = 1;
}

static void save_profile(void)
{
    if (s2m_profile_save(&g_profile) != 0) {
        snprintf(g_profile.storage, sizeof(g_profile.storage), "memory");
        set_status("Settings kept in memory (storage read-only)");
    }
}

static int load_remote(const char *url, int record)
{
    char err[160];
    char final[512];
    unsigned char *data = NULL;
    int len = 0;
    int st;
    snprintf(g_status, sizeof(g_status), "Loading %s", url);
    g_dirty = 1;
    present();
    if (!g_net_ready) {
        if (s2m_ps2_net_init(err, (int)sizeof(err)) != 0) {
            g_net_ready = 0;
            snprintf(g_status, sizeof(g_status), "Network: %s", err);
            g_dirty = 1;
            return -1;
        }
        g_net_ready = 1;
        s2m_ps2_net_info(g_net_info, (int)sizeof(g_net_info));
    }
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
        return 0;
    }
    if (strncasecmp(t, "https://", 8) == 0) {
        set_status("HTTPS needs the S2M proxy (not yet)");
        return -1;
    }
    if (strncasecmp(t, "http://", 7) == 0) {
        if (load_remote(t, record) != 0)
            return -1;
        return 0;
    }
    if (strchr(t, ':') != NULL) {
        set_status("Unsupported URL scheme");
        return -1;
    }
    if (strchr(t, '.') != NULL && strchr(t, ' ') == NULL) {
        char full[1024];
        snprintf(full, sizeof(full), "http://%s", t);
        if (load_remote(full, record) != 0)
            return -1;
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
    g_dirty = 1;
}

static void unfocus_url(void)
{
    g_url_focus = 0;
    g_dirty = 1;
}

static void submit_url(void)
{
    char text[512];
    snprintf(text, sizeof(text), "%s", g_url_edit.text);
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
        if (strncmp(href, "http://", 7) == 0)
            snprintf(abs, sizeof(abs), "%s", href);
        else if (s2m_url_join(g_url, href, abs, (int)sizeof(abs)) != 0) {
            set_status("Invalid link");
            return;
        }
        if (strncmp(abs, "https://", 8) == 0) {
            set_status("HTTPS needs the proxy (not yet)");
            return;
        }
        navigate_url(abs, 1);
        return;
    }
    if (strncmp(href, "http://", 7) == 0) {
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
    if (g_opt_tab == S2M_OPT_SETTINGS) return 9;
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
        snprintf(g_profile.settings.proxy, sizeof(g_profile.settings.proxy),
                 "%s", g_proxy_edit.text);
        s2m_ps2_net_set_proxy(g_profile.settings.proxy);
    }
    g_home_edit.focused = 0;
    g_proxy_edit.focused = 0;
    g_opt_field = 0;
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
        case 3:
            g_profile.settings.network_on_boot =
                !g_profile.settings.network_on_boot;
            save_profile();
            break;
        case 4:
            g_profile.settings.start_mode =
                (g_profile.settings.start_mode + 1) % 3;
            save_profile();
            break;
        case 5:
            g_opt_field = 1;
            s2m_text_set(&g_home_edit, g_profile.settings.home);
            g_home_edit.focused = 1;
            break;
        case 6:
            g_opt_field = 2;
            s2m_text_set(&g_proxy_edit, g_profile.settings.proxy);
            g_proxy_edit.focused = 1;
            break;
        case 7:
            s2m_profile_history_clear(&g_profile);
            save_profile();
            set_status("History cleared");
            break;
        case 8:
            s2m_profile_reset(&g_profile);
            s2m_ps2_net_set_proxy(g_profile.settings.proxy);
            save_profile();
            set_status("Settings reset");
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
    g_dirty = 1;
}

static void handle_key(S2M_InputEvent *e)
{
    int ch = e->ch;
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
            if (g_opt_tab == S2M_OPT_SETTINGS && g_opt_row <= 4)
                options_activate();
        }
        return;
    }
    if (e->ctrl) {
        if (ch == 'l' || ch == 'L') { focus_url(1, NULL); return; }
        if (ch == 'r' || ch == 'R') { reload_current(); return; }
        if (ch == 'd' || ch == 'D') { toggle_bookmark(); return; }
        if (ch == 'o' || ch == 'O') { options_open(S2M_OPT_SETTINGS); return; }
        if (ch == 'h' || ch == 'H') { navigate_url(g_profile.settings.home, 1); return; }
    }
    if (e->key == S2M_KEY_CHAR && ch >= 32) {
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

static void start_activate(void)
{
    int n = g_profile.nbookmarks;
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

static int chrome_click(int x, int y)
{
    if (y < S2M_CHROME_TABS_H) {
        if (x >= 200 && x <= 220) { navigate_url("s2m://start", 1); return 1; }
        if (x >= 234 && x <= 254) { set_start_page(); g_dirty = 1; return 1; }
        return 0;
    }
    if (y >= 34 && y <= 62) {
        if (x >= 12 && x <= 28) { go_back(); return 1; }
        if (x >= 40 && x <= 56) { go_forward(); return 1; }
        if (x >= 68 && x <= 84) { reload_current(); return 1; }
        if (x >= 556 && x <= 572) { toggle_bookmark(); return 1; }
        if (x >= 596 && x <= 620) { options_open(S2M_OPT_SETTINGS); return 1; }
        if (x >= 96 && x <= 592) {
            if (!g_url_focus)
                focus_url(1, NULL);
            s2m_text_click(&g_url_edit, x - 130, 410);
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
    int py = y - S2M_CHROME_H + g_scroll;
    for (i = 0; i < g_layout.nlinks; ++i) {
        const S2M_Link *l = &g_layout.links[i];
        if (x >= l->x && x < l->x + l->w && py >= l->y && py < l->y + l->h)
            return i;
    }
    return -1;
}

static void handle_mouse_click(int x, int y)
{
    if (chrome_click(x, y))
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
        int li = link_at(x, y);
        if (li >= 0) {
            g_selected = li;
            open_link();
            return;
        }
        if (x >= 632 && g_layout.height > PAGE_H) {
            int max = g_layout.height - PAGE_H;
            int rel = y - S2M_CHROME_H;
            if (rel < 0) rel = 0;
            g_scroll = rel * max / PAGE_H;
            g_dirty = 1;
        }
    }
}

static void handle_mouse_move(int x, int y)
{
    if (g_view == VIEW_BROWSER && y >= S2M_CHROME_H) {
        int li = link_at(x, y);
        if (li != g_selected) {
            g_selected = li;
            g_dirty = 1;
        }
    }
}

static void handle_pad(unsigned short pressed)
{
    if (g_url_focus) {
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
            if (pressed & PAD_CROSS) options_save_field();
            if (pressed & (PAD_CIRCLE | PAD_TRIANGLE)) g_opt_field = 0;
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
            if (g_opt_tab == S2M_OPT_SETTINGS && g_opt_row <= 4)
                options_activate();
        }
        if (pressed & PAD_RIGHT) {
            if (g_opt_tab == S2M_OPT_SETTINGS && g_opt_row <= 4)
                options_activate();
        }
        if (pressed & PAD_CROSS) options_activate();
        if (pressed & PAD_SQUARE) options_delete_bookmark();
        if (pressed & (PAD_CIRCLE | PAD_TRIANGLE | PAD_START)) options_close();
        return;
    }
    if (g_view == VIEW_START) {
        int n = g_profile.nbookmarks;
        if (pressed & PAD_UP) { if (g_start_sel > 0) g_start_sel--; g_dirty = 1; }
        if (pressed & PAD_DOWN) { if (g_start_sel < n + 1) g_start_sel++; g_dirty = 1; }
        if (pressed & PAD_CROSS) start_activate();
        if (pressed & PAD_L2) focus_url(1, NULL);
        if (pressed & PAD_SELECT) options_open(S2M_OPT_SETTINGS);
        if (pressed & PAD_START) g_quit = 1;
        return;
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
    if (pressed & PAD_L2) focus_url(1, NULL);
    if (pressed & PAD_R2) toggle_bookmark();
    if (pressed & PAD_SELECT) options_open(S2M_OPT_SETTINGS);
    if (pressed & PAD_START) g_quit = 1;
}

static void swap_bgr(void)
{
    int i;
    for (i = 0; i < SCR_W * SCR_H; ++i) {
        uint32_t c = g_fb[i];
        g_fb[i] = (c & 0xFF00FF00u) | ((c & 0xFFu) << 16) |
                  ((c >> 16) & 0xFFu);
    }
}

static void upload_frame(void)
{
    swap_bgr();
    gsKit_texture_send_inline(g_gs, (u32 *)g_fb, SCR_W, SCR_H, g_tex.Vram,
                              GS_PSM_CT32, SCR_W / 64, 0);
    gsKit_clear(g_gs, GS_SETREG_RGBAQ(0, 0, 0, 0, 0));
    gsKit_prim_sprite_texture(g_gs, &g_tex, 0, 0, 0, 0, SCR_W, SCR_H,
                              SCR_W, SCR_H, 1, 0x80808080);
    gsKit_queue_exec(g_gs);
    gsKit_sync_flip(g_gs);
}

static void compose(void)
{
    S2M_ChromeState st;
    int y;
    if (g_view == VIEW_START) {
        s2m_ui_start_draw(g_fb, SCR_W, SCR_H, &g_profile, &g_logo,
                          g_start_sel, g_profile.settings.dark, g_status, &g_hits);
        memset(&st, 0, sizeof(st));
        st.tab_title = "New Tab";
        st.url = "s2m://start";
        st.can_back = g_nav_pos > 0;
        st.can_forward = g_nav_pos + 1 < g_nav_n;
        st.starred = 0;
        st.url_focused = g_url_focus;
        st.url_edit = g_url_focus ? &g_url_edit : NULL;
        s2m_chrome_draw(g_fb, SCR_W, SCR_H, &st);
    } else if (g_view == VIEW_OPTIONS) {
        s2m_ui_options_draw(g_fb, SCR_W, SCR_H, &g_profile, g_opt_tab,
                            g_opt_row, g_opt_scroll, g_opt_field,
                            &g_home_edit, &g_proxy_edit, g_net_info,
                            g_status, g_profile.settings.dark, &g_hits);
        memset(&st, 0, sizeof(st));
        st.tab_title = "Options";
        st.url = "s2m://options";
        st.can_back = g_nav_pos > 0;
        st.can_forward = g_nav_pos + 1 < g_nav_n;
        st.url_focused = g_url_focus;
        st.url_edit = g_url_focus ? &g_url_edit : NULL;
        s2m_chrome_draw(g_fb, SCR_W, SCR_H, &st);
    } else {
        s2m_render_set_scrollbar(g_profile.settings.scrollbar);
        s2m_render_theme(&g_layout, g_page, SCR_W, PAGE_H, g_scroll, g_selected,
                         g_profile.settings.dark,
                         g_profile.settings.dark ? 0xFF202124u : 0xFFFFFFFFu);
        for (y = 0; y < PAGE_H; ++y)
            memcpy(&g_fb[(y + S2M_CHROME_H) * SCR_W], &g_page[y * SCR_W],
                   (size_t)SCR_W * sizeof(uint32_t));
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
        st.url_focused = g_url_focus;
        st.url_edit = g_url_focus ? &g_url_edit : NULL;
        s2m_chrome_draw(g_fb, SCR_W, SCR_H, &st);
    }
    if (g_input.mouse_present)
        s2m_ui_cursor(g_fb, SCR_W, SCR_H, g_input.mouse_x, g_input.mouse_y);
}

static void present(void)
{
    compose();
    upload_frame();
    g_dirty = 0;
}

static void loading_step(int progress, const char *stage, const char *detail)
{
    s2m_ui_loading_draw(g_fb, SCR_W, SCR_H, progress, stage, detail, &g_logo);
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

static void init_gs(void)
{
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

    s2m_profile_load(&g_profile);
    s2m_text_init(&g_url_edit, "");
    s2m_ps2_net_set_proxy(g_profile.settings.proxy);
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
    loading_step(92, "Rendering start page", "Fonts, layout and chrome");
    compose();
    upload_frame();
    loading_step(100, "Ready", "Starting the browser loop");
    DelayThread(200000);

    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    padInit(0);
    padPortOpen(0, 0, g_pad_buf);

    while (!g_quit) {
        int j;
        unsigned short pressed = 0;
        s2m_input_poll(&g_input);
        for (j = 0; j < g_input.nevents; ++j)
            handle_key(&g_input.events[j]);
        if (padRead(0, 0, &pad)) {
            unsigned short buttons = (unsigned short)(0xFFFF ^ pad.btns);
            pressed = (unsigned short)(buttons & ~prev);
            prev = buttons;
        }
        if (pressed)
            handle_pad(pressed);

        if (g_input.mouse_prev != g_input.mouse_buttons) {
            if ((g_input.mouse_buttons & 1) && !(g_input.mouse_prev & 1))
                handle_mouse_click(g_input.mouse_x, g_input.mouse_y);
            if ((g_input.mouse_buttons & 2) && !(g_input.mouse_prev & 2))
                go_back();
        }
        if (g_input.mouse_moved)
            handle_mouse_move(g_input.mouse_x, g_input.mouse_y);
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
        if (g_url_focus)
            g_url_edit.blink = ((i++ / 30) & 1) ? 1 : 0;

        if (g_dirty) {
            clamp_scroll();
            present();
        }
        DelayThread(16000);
    }

    s2m_input_shutdown();
    padPortClose(0, 0);
    gsKit_deinit_global(g_gs);
    return 0;
}
