#include "ui.h"
#include "icons.h"
#include "route.h"

#include <string.h>
#include <stdio.h>

#define C_DARK_BG 0xFF202124u
#define C_DARK_PANEL 0xFF292A2Du
#define C_DARK_HI 0xFF35363Au
#define C_DARK_TEXT 0xFFE8EAEDu
#define C_DARK_DIM 0xFF9AA0A6u
#define C_DARK_BLUE 0xFF8AB4F8u
#define C_DARK_BORDER 0xFF3C4043u
#define C_LIGHT_BG 0xFFFFFFFFu
#define C_LIGHT_PANEL 0xFFF1F3F4u
#define C_LIGHT_HI 0xFFE8F0FEu
#define C_LIGHT_TEXT 0xFF202124u
#define C_LIGHT_DIM 0xFF5F6368u
#define C_LIGHT_BLUE 0xFF1A73E8u
#define C_GREEN 0xFF34A853u
#define C_GRAY 0xFF5F6368u

typedef struct {
    uint32_t bg, panel, hi, text, dim, blue, border;
} Theme;

static Theme theme_for(int dark)
{
    Theme t;
    if (dark) {
        t.bg = C_DARK_BG; t.panel = C_DARK_PANEL; t.hi = C_DARK_HI;
        t.text = C_DARK_TEXT; t.dim = C_DARK_DIM; t.blue = C_DARK_BLUE;
        t.border = C_DARK_BORDER;
    } else {
        t.bg = C_LIGHT_BG; t.panel = C_LIGHT_PANEL; t.hi = C_LIGHT_HI;
        t.text = C_LIGHT_TEXT; t.dim = C_LIGHT_DIM; t.blue = C_LIGHT_BLUE;
        t.border = 0xFFDADCE0u;
    }
    return t;
}

static void fill(uint32_t *fb, int w, int h, int x, int y, int rw, int rh,
                 uint32_t c)
{
    int yy, xx;
    for (yy = y; yy < y + rh; ++yy)
        for (xx = x; xx < x + rw; ++xx)
            if (xx >= 0 && yy >= 0 && xx < w && yy < h)
                fb[yy * w + xx] = c;
}

static void round_rect(uint32_t *fb, int w, int h, int x, int y, int rw,
                       int rh, int r, uint32_t c)
{
    int yy, xx;
    if (r * 2 > rw) r = rw / 2;
    if (r * 2 > rh) r = rh / 2;
    for (yy = 0; yy < rh; ++yy) {
        for (xx = 0; xx < rw; ++xx) {
            int skip = 0;
            if (xx < r && yy < r) {
                int dx = r - 1 - xx, dy = r - 1 - yy;
                skip = dx * dx + dy * dy > r * r;
            } else if (xx >= rw - r && yy < r) {
                int dx = xx - (rw - r), dy = r - 1 - yy;
                skip = dx * dx + dy * dy > r * r;
            } else if (xx < r && yy >= rh - r) {
                int dx = r - 1 - xx, dy = yy - (rh - r);
                skip = dx * dx + dy * dy > r * r;
            } else if (xx >= rw - r && yy >= rh - r) {
                int dx = xx - (rw - r), dy = yy - (rh - r);
                skip = dx * dx + dy * dy > r * r;
            }
            if (!skip && x + xx >= 0 && y + yy >= 0 && x + xx < w &&
                y + yy < h)
                fb[(y + yy) * w + x + xx] = c;
        }
    }
}

static void hit_add(S2M_UiHits *hits, int kind, int index, int x, int y,
                    int w, int h)
{
    S2M_UiHit *hit;
    if (hits == NULL || hits->n >= (int)(sizeof(hits->hits) / sizeof(hits->hits[0])))
        return;
    hit = &hits->hits[hits->n++];
    hit->kind = kind;
    hit->index = index;
    hit->r.x = (int16_t)x;
    hit->r.y = (int16_t)y;
    hit->r.w = (uint16_t)w;
    hit->r.h = (uint16_t)h;
}

void s2m_ui_hits_clear(S2M_UiHits *hits)
{
    if (hits != NULL)
        hits->n = 0;
}

static int hit_rect(const S2M_UiHits *hits, int x, int y)
{
    int i;
    if (hits == NULL)
        return -1;
    for (i = hits->n - 1; i >= 0; --i) {
        const S2M_Rect *r = &hits->hits[i].r;
        if (x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h)
            return i;
    }
    return -1;
}

int s2m_ui_hit_test(const S2M_UiHits *hits, int x, int y)
{
    return hit_rect(hits, x, y);
}

static void center_text(uint32_t *fb, int w, int h, int y, const char *text,
                        uint32_t color, int bold, int scale)
{
    int tw = s2m_ui_text_width(text, bold) * scale;
    s2m_ui_text_scaled(fb, w, h, (w - tw) / 2, y, text, color, bold, scale, 0);
}

void s2m_ui_loading_draw(uint32_t *fb, int w, int h, int progress,
                         const char *stage, const char *detail,
                         const S2M_Image *logo)
{
    Theme t = theme_for(1);
    int bx, by, bw = 420, bh = 10;
    fill(fb, w, h, 0, 0, w, h, t.bg);
    if (logo != NULL && logo->pixels != NULL) {
        int lw = 96, lh = 96;
        s2m_blit_image(fb, w, h, (w - lw) / 2, 90, lw, lh, logo->pixels,
                       logo->sw, logo->sh);
    } else {
        round_rect(fb, w, h, (w - 96) / 2, 90, 96, 96, 20, t.blue);
        center_text(fb, w, h, 122, "S2M", 0xFFFFFFFF, 1, 3);
    }
    center_text(fb, w, h, 210, "S2M Browser", t.text, 1, 2);
    center_text(fb, w, h, 242, stage != NULL ? stage : "", t.text, 0, 1);
    center_text(fb, w, h, 262, detail != NULL ? detail : "", t.dim, 0, 1);
    bx = (w - bw) / 2;
    by = 300;
    round_rect(fb, w, h, bx, by, bw, bh, bh / 2, t.panel);
    if (progress < 0) progress = 0;
    if (progress > 100) progress = 100;
    if (progress > 0)
        round_rect(fb, w, h, bx, by, bw * progress / 100, bh, bh / 2, t.blue);
    {
        char pct[16];
        snprintf(pct, sizeof(pct), "%d%%", progress);
        center_text(fb, w, h, 324, pct, t.dim, 0, 1);
    }
}

void s2m_ui_start_draw(uint32_t *fb, int w, int h, const S2M_Profile *p,
                       const S2M_Image *logo, int selected, int dark,
                       const char *status, S2M_UiHits *hits)
{
    Theme t = theme_for(dark);
    int page_y = S2M_HULL_H;
    int sy = page_y + 10;
    int by = h - 28;
    int compact = (sy + 222 + S2M_START_BOOKMARKS * 34 > by - 4);
    int logo_sz = compact ? 72 : 96;
    int off_y = compact ? 24 : 0;
    int row_step = compact ? 33 : 34;
    int bx, i, n;
    s2m_ui_hits_clear(hits);
    fill(fb, w, h, 0, page_y, w, h - page_y, t.bg);
    if (logo != NULL && logo->pixels != NULL)
        s2m_blit_image(fb, w, h, (w - logo_sz) / 2, sy, logo_sz, logo_sz,
                       logo->pixels, logo->sw, logo->sh);
    else {
        round_rect(fb, w, h, (w - logo_sz) / 2, sy, logo_sz, logo_sz,
                   compact ? 16 : 20, t.blue);
        center_text(fb, w, h, sy + (compact ? 22 : 32), "S2M",
                    0xFFFFFFFF, 1, compact ? 2 : 3);
    }
    center_text(fb, w, h, sy + 100 - off_y, "S2M Browser", t.text, 1, 2);
    center_text(fb, w, h, sy + 128 - off_y, "A text-first web browser for PlayStation 2",
                t.dim, 0, 1);
    bx = (w - 440) / 2;
    round_rect(fb, w, h, bx, sy + 152 - off_y, 440, 36, 18,
               selected == 0 ? t.blue : t.border);
    round_rect(fb, w, h, bx + 1, sy + 153 - off_y, 438, 34, 17, t.panel);
    s2m_draw_icon(fb, w, h, bx + 12, sy + 162 - off_y, S2M_ICON_SEARCH, t.dim);
    s2m_ui_text(fb, w, h, bx + 38, sy + 162 - off_y,
                "Enter an address", t.dim, 0, 390);
    hit_add(hits, S2M_HIT_START_SEARCH, 0, bx, sy + 152 - off_y, 440, 36);

    s2m_ui_text(fb, w, h, 60, sy + 200 - off_y, "Bookmarks", t.text, 1, 220);
    n = p->nbookmarks;
    if (n > S2M_START_BOOKMARKS) n = S2M_START_BOOKMARKS;
    for (i = 0; i < n; ++i) {
        int y = sy + 222 - off_y + i * row_step;
        const S2M_Bookmark *b = &p->bookmarks[i];
        int sel = selected == i + 1;
        round_rect(fb, w, h, 56, y, w - 112, 30, 7, sel ? t.hi : t.panel);
        if (sel)
            round_rect(fb, w, h, 56, y, w - 112, 30, 7, t.blue);
        if (sel)
            round_rect(fb, w, h, 57, y + 1, w - 114, 28, 6, t.hi);
        s2m_draw_icon(fb, w, h, 68, y + 7, S2M_ICON_GLOBE, t.dim);
        s2m_ui_text(fb, w, h, 92, y + 3, b->title[0] ? b->title : b->url,
                    t.text, 0, 360);
        s2m_ui_text(fb, w, h, 92, y + 17, b->url, t.dim, 0, 430);
        hit_add(hits, S2M_HIT_START_BOOKMARK, i, 56, y, w - 112, 30);
    }
    if (n == 0)
        s2m_ui_text(fb, w, h, 60, sy + 228 - off_y,
                    "No bookmarks yet. Press Ctrl+D or the star.", t.dim, 0, 500);
    {
        round_rect(fb, w, h, 14, by, 120, 22, 6, t.panel);
        s2m_draw_icon(fb, w, h, 22, by + 3, S2M_ICON_GEAR, t.dim);
        s2m_ui_text(fb, w, h, 44, by + 3, "Options", t.text, 0, 100);
        hit_add(hits, S2M_HIT_START_OPTIONS, 0, 14, by, 120, 22);
    }
    if (status != NULL && status[0] != 0)
        s2m_ui_text(fb, w, h, 150, h - 24, status, t.dim, 0, w - 170);
}

static void draw_toggle(uint32_t *fb, int w, int h, int x, int y, int on,
                        const Theme *t)
{
    round_rect(fb, w, h, x, y, 52, 20, 10, on ? C_GREEN : C_GRAY);
    s2m_ui_text(fb, w, h, x + 8, y + 2, on ? "ON" : "OFF", 0xFFFFFFFF, 1, 44);
    (void)t;
}

static const char *start_mode_name(int mode)
{
    if (mode == 1) return "Last page";
    if (mode == 2) return "Home URL";
    return "Start page";
}

void s2m_ui_options_draw(uint32_t *fb, int w, int h, const S2M_Profile *p,
                         int tab, int row, int scroll, int field_kind,
                         S2M_TextInput *home, S2M_TextInput *proxy,
                         const char *net_info, const char *status, int dark,
                         S2M_UiHits *hits)
{
    static const char *tabs[] = {"Settings", "Bookmarks", "History", "About"};
    Theme t = theme_for(dark);
    int page_y = S2M_HULL_H;
    int i;
    s2m_ui_hits_clear(hits);
    fill(fb, w, h, 0, page_y, w, h - page_y, t.bg);
    s2m_ui_text_scaled(fb, w, h, 16, page_y + 8, "Options", t.text, 1, 1, 200);
    for (i = 0; i < 4; ++i) {
        int x = 16 + i * 104;
        int tw = s2m_ui_text_width(tabs[i], 0);
        uint32_t c = (i == tab) ? t.text : t.dim;
        s2m_ui_text(fb, w, h, x, page_y + 34, tabs[i], c, 0, 100);
        if (i == tab)
            fill(fb, w, h, x, page_y + 52, tw, 2, t.blue);
        hit_add(hits, S2M_HIT_OPT_TAB, i, x - 4, page_y + 30, 100, 26);
    }
    round_rect(fb, w, h, w - 78, page_y + 6, 64, 22, 6, t.panel);
    s2m_ui_text(fb, w, h, w - 68, page_y + 9, "Back", t.text, 0, 54);
    hit_add(hits, S2M_HIT_OPT_BACK, 0, w - 78, page_y + 6, 64, 22);
    fill(fb, w, h, 8, page_y + 58, w - 16, 1, t.border);

    if (tab == S2M_OPT_SETTINGS) {
        static const char *labels[] = {
            "Load images", "Dark page", "Show scrollbar", "Aspect",
            "Network on boot", "Start page", "Home URL", "Proxy mode",
            "Proxy", "Find LAN proxy", "Clear history", "Reset settings"
        };
        int compact = (h < 465);
        int y0 = page_y + (compact ? 62 : 66);
        int step = compact ? 24 : 26;
        int rh = compact ? 22 : 24;
        for (i = 0; i < 12; ++i) {
            int y = y0 + i * step;
            int sel = (row == i);
            if (sel)
                round_rect(fb, w, h, 8, y - 3, w - 16, rh, 5, t.hi);
            s2m_ui_text(fb, w, h, 20, y - 1, labels[i], t.text, 0, 200);
            if (i == 0) draw_toggle(fb, w, h, w - 76, y - 2,
                                    p->settings.images, &t);
            else if (i == 1) draw_toggle(fb, w, h, w - 76, y - 2,
                                         p->settings.dark, &t);
            else if (i == 2) draw_toggle(fb, w, h, w - 76, y - 2,
                                         p->settings.scrollbar, &t);
            else if (i == 3)
                s2m_ui_text(fb, w, h, w - 110, y - 1,
                            p->settings.aspect ? "16:9" : "4:3", t.dim, 0, 100);
            else if (i == 4) draw_toggle(fb, w, h, w - 76, y - 2,
                                         p->settings.network_on_boot, &t);
            else if (i == 5)
                s2m_ui_text(fb, w, h, w - 150, y - 1,
                            start_mode_name(p->settings.start_mode), t.dim, 0, 140);
            else if (i == 6 || i == 8) {
                S2M_TextInput *f = i == 6 ? home : proxy;
                int fx = 220, fw = w - 240;
                int active = (field_kind == (i == 6 ? 1 : 2));
                round_rect(fb, w, h, fx, y - 3, fw, rh - 1, 5,
                           active ? t.blue : t.border);
                round_rect(fb, w, h, fx + 1, y - 2, fw - 2, rh - 3, 4, t.panel);
                if (f != NULL)
                    s2m_text_draw(fb, w, h, f, fx + 6, y - 1, fw - 12,
                                  t.text, t.blue, t.text,
                                  i == 6 ? "http://..." : "auto or ip:8080");
            } else if (i == 7) {
                s2m_ui_text(fb, w, h, w - 200, y - 1,
                            s2m_route_mode_label(p->settings.proxy_mode),
                            t.blue, 0, 184);
            } else if (i == 9 || i == 10 || i == 11) {
                const char *btxt = i == 9 ? "Scan LAN"
                                 : i == 10 ? "Clear now" : "Reset";
                round_rect(fb, w, h, w - 150, y - 3, 134, rh - 1, 6, t.panel);
                s2m_ui_text(fb, w, h, w - 142, y - 1, btxt, t.text, 0, 120);
            }
            hit_add(hits, S2M_HIT_OPT_ROW, i, 8, y - 3, w - 16, rh);
        }
        (void)scroll;
    } else if (tab == S2M_OPT_BOOKMARKS) {
        int y0 = page_y + 70;
        round_rect(fb, w, h, 16, y0 - 3, 190, 24, 6, t.panel);
        s2m_ui_text(fb, w, h, 26, y0, "Add current page", t.text, 0, 170);
        hit_add(hits, S2M_HIT_OPT_ADD, 0, 16, y0 - 3, 190, 24);
        for (i = scroll; i < p->nbookmarks && i < scroll + 7; ++i) {
            int y = y0 + 34 + (i - scroll) * 34;
            int sel = (row == i + 1);
            const S2M_Bookmark *b = &p->bookmarks[i];
            round_rect(fb, w, h, 16, y - 3, w - 32, 31, 5,
                       sel ? t.hi : t.panel);
            if (sel)
                round_rect(fb, w, h, 16, y - 3, w - 32, 2, 0, t.blue);
            s2m_draw_icon(fb, w, h, 26, y + 6, S2M_ICON_GLOBE, t.dim);
            s2m_ui_text(fb, w, h, 50, y + 2, b->title[0] ? b->title : b->url,
                        t.text, 0, w - 130);
            s2m_ui_text(fb, w, h, 50, y + 17, b->url, t.dim, 0, w - 130);
            s2m_draw_icon(fb, w, h, w - 40, y + 7, S2M_ICON_CLOSE, t.dim);
            hit_add(hits, S2M_HIT_OPT_ROW, i + 1, 16, y - 3, w - 32, 31);
            hit_add(hits, S2M_HIT_OPT_DELETE, i, w - 44, y + 3, 24, 24);
        }
        if (p->nbookmarks == 0)
            s2m_ui_text(fb, w, h, 20, y0 + 40, "No bookmarks saved.",
                        t.dim, 0, 400);
    } else if (tab == S2M_OPT_HISTORY) {
        int y0 = page_y + 70;
        round_rect(fb, w, h, 16, y0 - 3, 130, 24, 6, t.panel);
        s2m_ui_text(fb, w, h, 26, y0, "Clear history", t.text, 0, 120);
        hit_add(hits, S2M_HIT_OPT_CLEAR, 0, 16, y0 - 3, 130, 24);
        for (i = scroll; i < p->nhistory && i < scroll + 7; ++i) {
            int y = y0 + 34 + (i - scroll) * 30;
            int sel = (row == i + 1);
            round_rect(fb, w, h, 16, y - 2, w - 32, 27, 4,
                       sel ? t.hi : t.panel);
            s2m_ui_text(fb, w, h, 26, y, p->history[i], t.text, 0, w - 50);
            hit_add(hits, S2M_HIT_OPT_ROW, i + 1, 16, y - 2, w - 32, 27);
        }
        if (p->nhistory == 0)
            s2m_ui_text(fb, w, h, 20, y0 + 40, "History is empty.",
                        t.dim, 0, 400);
    } else {
        int y = page_y + 76;
        char line[384];
        s2m_ui_text(fb, w, h, 20, y, "S2M Browser " S2M_VERSION, t.text, 1, 400);
        y += 22;
        s2m_ui_text(fb, w, h, 20, y, "Clean-room engine, MIT license.", t.dim, 0, 500);
        y += 22;
        s2m_ui_text(fb, w, h, 20, y, "HTML/CSS subset, images, HTTP, PS2 gsKit.", t.dim, 0, 600);
        y += 22;
        s2m_ui_text(fb, w, h, 20, y, "Font Awesome icons CC BY 4.0; Noto Sans OFL.", t.dim, 0, 620);
        y += 30;
        snprintf(line, sizeof(line), "Network: %s", net_info != NULL ? net_info : "offline");
        s2m_ui_text(fb, w, h, 20, y, line, t.text, 0, w - 40);
        y += 20;
        snprintf(line, sizeof(line), "Storage: %s", p->storage);
        s2m_ui_text(fb, w, h, 20, y, line, t.dim, 0, w - 40);
        y += 20;
        snprintf(line, sizeof(line), "Bookmarks: %d    History: %d",
                 p->nbookmarks, p->nhistory);
        s2m_ui_text(fb, w, h, 20, y, line, t.dim, 0, w - 40);
        y += 20;
        snprintf(line, sizeof(line), "Proxy: %s (%s)",
                 s2m_route_mode_label(p->settings.proxy_mode),
                 p->settings.proxy[0] ? p->settings.proxy : "none");
        s2m_ui_text(fb, w, h, 20, y, line, t.dim, 0, w - 40);
        (void)row;
        (void)scroll;
    }
    if (status != NULL && status[0] != 0)
        s2m_ui_text(fb, w, h, 12, h - 24, status, t.dim, 0, w - 24);
    else
        s2m_ui_text(fb, w, h, 12, h - 24,
                    "UP/DN move   LEFT/RIGHT change   X select   O back",
                    t.dim, 0, w - 24);
}

static int cursor_bit(const unsigned short *arrow, int row, int col)
{
    if (row < 0 || row >= 18 || col < 0 || col >= 16)
        return 0;
    return (arrow[row] & (0x8000u >> col)) != 0;
}

void s2m_ui_cursor(uint32_t *fb, int w, int h, int x, int y)
{
    static const unsigned short arrow[18] = {
        0xC000, 0xF000, 0xFC00, 0xFF00, 0xFFC0, 0xFFF0,
        0xFFFC, 0xFFFF, 0xFFC0, 0xFE00, 0xE600, 0xC300,
        0x8180, 0x0180, 0x0000, 0x0000, 0x0000, 0x0000
    };
    int row, col, pass;
    for (pass = 0; pass < 2; ++pass) {
        for (row = 0; row < 18; ++row) {
            for (col = 0; col < 16; ++col) {
                int px, py;
                if (!cursor_bit(arrow, row, col))
                    continue;
                px = x + col;
                py = y + row;
                if (px < 0 || py < 0 || px >= w || py >= h)
                    continue;
                if (pass == 0) {
                    int dy, dx;
                    for (dy = -1; dy <= 1; ++dy) {
                        for (dx = -1; dx <= 1; ++dx) {
                            int ox = px + dx, oy = py + dy;
                            if (cursor_bit(arrow, row + dy, col + dx))
                                continue;
                            if (ox >= 0 && oy >= 0 && ox < w && oy < h)
                                fb[oy * w + ox] = 0xFF000000u;
                        }
                    }
                } else {
                    fb[py * w + px] = 0xFFFFFFFFu;
                }
            }
        }
    }
}


static const char *kVkRows[4] = {
    "1234567890?",
    "qwertyuiop@",
    "asdfghjkl_=",
    "zxcvbnm/.-:"
};

const char *s2m_vk_rows(int row)
{
    if (row < 0 || row > 3)
        return "";
    return kVkRows[row];
}

int s2m_vk_cols(void)
{
    return 11;
}

void s2m_ui_vk_draw(uint32_t *fb, int w, int h, int row, int col, int shift,
                    int dark, S2M_TextInput *field, S2M_UiHits *hits)
{
    Theme t = theme_for(dark);
    int kw = 48, kh = 28, gap = 4;
    int panel_w = 11 * kw + 10 * gap + 24;
    int panel_h = 4 * (kh + gap) + 72;
    int px = (w - panel_w) / 2;
    int py = h - panel_h - 8;
    int x0 = px + 12;
    int y0 = py + 38;
    int r, c;
    s2m_ui_hits_clear(hits);
    round_rect(fb, w, h, px, py, panel_w, panel_h, 10, t.border);
    round_rect(fb, w, h, px + 1, py + 1, panel_w - 2, panel_h - 2, 9, t.panel);
    if (field != NULL) {
        round_rect(fb, w, h, px + 12, py + 6, panel_w - 24, 24, 5, t.bg);
        s2m_text_draw(fb, w, h, field, px + 18, py + 9, panel_w - 36,
                      t.text, t.blue, t.text, "Type here");
    }
    for (r = 0; r < 4; ++r) {
        for (c = 0; c < 11; ++c) {
            int x = x0 + c * (kw + gap);
            int y = y0 + r * (kh + gap);
            int sel = (r == row && c == col);
            char ch = kVkRows[r][c];
            char label[2];
            label[0] = ch;
            label[1] = 0;
            if (shift && ch >= 'a' && ch <= 'z')
                label[0] = (char)(ch - 'a' + 'A');
            round_rect(fb, w, h, x, y, kw, kh, 5, sel ? t.blue : t.bg);
            if (!sel)
                round_rect(fb, w, h, x + 1, y + 1, kw - 2, kh - 2, 4, t.bg);
            {
                int tw = s2m_ui_text_width(label, 0);
                s2m_ui_text(fb, w, h, x + (kw - tw) / 2, y + 6, label,
                            sel ? 0xFF101010u : t.text, 0, kw);
            }
            hit_add(hits, S2M_HIT_VK_KEY, r * 11 + c, x, y, kw, kh);
        }
    }
    {
        int aw[5] = {82, 196, 62, 74, 44};
        int labels = 5;
        int total = 0, i, x;
        for (i = 0; i < labels; ++i) total += aw[i] + gap;
        total -= gap;
        x = (w - total) / 2;
        for (i = 0; i < labels; ++i) {
            int y = y0 + 4 * (kh + gap) + 2;
            const char *txt = i == 0 ? "Shift" : i == 1 ? "Space" :
                              i == 2 ? "Del" : i == 3 ? "Enter" : "X";
            int sel = (row == 4 && col == i);
            int active = (i == 0 && shift) || sel;
            round_rect(fb, w, h, x, y, aw[i], kh, 5,
                       active ? t.blue : t.bg);
            if (!active)
                round_rect(fb, w, h, x + 1, y + 1, aw[i] - 2, kh - 2, 4, t.bg);
            {
                int tw = s2m_ui_text_width(txt, 0);
                s2m_ui_text(fb, w, h, x + (aw[i] - tw) / 2, y + 6, txt,
                            active ? 0xFF101010u : t.text, 0, aw[i]);
            }
            hit_add(hits, S2M_HIT_VK_KEY, S2M_VK_SHIFT + i, x, y, aw[i], kh);
            (void)sel;
            x += aw[i] + gap;
        }
    }
}

void s2m_ui_modal_draw(uint32_t *fb, int w, int h, const char *title,
                       const char *message, int dark)
{
    Theme t = theme_for(dark);
    int mw = w - 64;
    int mh = 158;
    int mx, my;
    if (mw > 460)
        mw = 460;
    if (mw < 280)
        mw = w - 24;
    mx = (w - mw) / 2;
    my = (h - mh) / 2;
    {
        int y;
        for (y = S2M_HULL_H; y < h; ++y) {
            int x;
            for (x = 0; x < w; ++x) {
                uint32_t c = fb[y * w + x];
                int r = (int)((c >> 16) & 0xFF) * 42 / 100;
                int g = (int)((c >> 8) & 0xFF) * 42 / 100;
                int b = (int)(c & 0xFF) * 42 / 100;
                fb[y * w + x] = 0xFF000000u |
                                ((uint32_t)r << 16) |
                                ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
    }
    round_rect(fb, w, h, mx, my, mw, mh, 10, t.border);
    round_rect(fb, w, h, mx + 1, my + 1, mw - 2, mh - 2, 9, t.panel);
    s2m_ui_text(fb, w, h, mx + 20, my + 16, title, t.text, 1, mw - 40);
    s2m_ui_text(fb, w, h, mx + 20, my + 46, message, t.dim, 0, mw - 40);
    s2m_ui_text(fb, w, h, mx + 20, my + 68,
                "Press X / Enter or click OK", t.dim, 0, mw - 40);
    round_rect(fb, w, h, mx + mw / 2 - 42, my + mh - 46, 84, 28, 6,
               t.blue);
    s2m_ui_text(fb, w, h, mx + mw / 2 - 12, my + mh - 39, "OK",
                0xFF101010u, 1, 40);
}
