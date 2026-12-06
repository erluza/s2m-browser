#include "s2m.h"
#include "icons.h"
#include "ui_font.h"
#include "textinput.h"
#include "emoji.h"

#include <string.h>

#define C_FRAME 0xFF202124u
#define C_TAB 0xFF35363Au
#define C_TOOLBAR 0xFF292A2Du
#define C_PILL 0xFF202124u
#define C_BORDER 0xFF3C4043u
#define C_TEXT 0xFFE8EAEDu
#define C_DIM 0xFF9AA0A6u
#define C_DISABLED 0xFF5F6368u
#define C_BLUE 0xFF8AB4F8u
#define C_STAR 0xFFFDD663u

static void fill_rect(uint32_t *fb, int w, int h, int x, int y, int rw, int rh,
                      uint32_t c)
{
    int yy, xx;
    for (yy = y; yy < y + rh; ++yy)
        for (xx = x; xx < x + rw; ++xx)
            if (xx >= 0 && yy >= 0 && xx < w && yy < h)
                fb[yy * w + xx] = c;
}

static void fill_round(uint32_t *fb, int w, int h, int x, int y, int rw, int rh,
                       int r, uint32_t c)
{
    int yy, xx;
    if (r * 2 > rw)
        r = rw / 2;
    if (r * 2 > rh)
        r = rh / 2;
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
                fb[(y + yy) * w + (x + xx)] = c;
        }
    }
}

static int ui_index(unsigned char c)
{
    if (c >= 32 && c <= 126)
        return c - 32;
    if (c >= 160)
        return 95 + (c - 160);
    return -1;
}

static int font_width(int idx, int bold)
{
    return (bold ? s2m_ui_bold : s2m_ui_regular)[idx].w;
}

static const unsigned char *font_rows(int idx, int bold, int row)
{
    return (bold ? s2m_ui_bold : s2m_ui_regular)[idx].rows[row];
}

int s2m_ui_char_width(unsigned char ch, int bold)
{
    const S2M_UiGlyph *font = bold ? s2m_ui_bold : s2m_ui_regular;
    int idx = ui_index(ch);
    return idx >= 0 ? font[idx].w : 0;
}

void s2m_ui_glyph(uint32_t *fb, int fbw, int fbh, int x, int y,
                  unsigned char ch, uint32_t color, int bold)
{
    const S2M_UiGlyph *font = bold ? s2m_ui_bold : s2m_ui_regular;
    int idx = ui_index(ch);
    int row, col;
    if (idx < 0)
        return;
    for (row = 0; row < 16; ++row) {
        const unsigned char *rb = font[idx].rows[row];
        for (col = 0; col < 16; ++col) {
            int a = (rb[col >> 1] >> ((col & 1) ? 0 : 4)) & 0xF;
            if (a) {
                int px = x + col, py = y + row;
                uint32_t d;
                if (px < 0 || py < 0 || px >= fbw || py >= fbh)
                    continue;
                d = fb[py * fbw + px];
                fb[py * fbw + px] =
                    0xFF000000u |
                    ((((color >> 16) & 0xFF) * (uint32_t)(a * 17) +
                      ((d >> 16) & 0xFF) * (uint32_t)(255 - a * 17)) / 255 << 16) |
                    ((((color >> 8) & 0xFF) * (uint32_t)(a * 17) +
                      ((d >> 8) & 0xFF) * (uint32_t)(255 - a * 17)) / 255 << 8) |
                    (((color & 0xFF) * (uint32_t)(a * 17) +
                      (d & 0xFF) * (uint32_t)(255 - a * 17)) / 255);
            }
        }
    }
}

int s2m_ui_text_scaled(uint32_t *fb, int fbw, int fbh, int x, int y,
                       const char *text, uint32_t color, int bold, int scale,
                       int max_w)
{
    int x0 = x;
    if (scale < 1)
        scale = 1;
    while (text != NULL && *text) {
        int idx = ui_index((unsigned char)*text);
        int adv, row, col;
        if (idx < 0) {
            text++;
            continue;
        }
        adv = font_width(idx, bold) * scale;
        if (max_w > 0 && x - x0 + adv > max_w)
            break;
        for (row = 0; row < 16; ++row) {
            const unsigned char *rb = font_rows(idx, bold, row);
            for (col = 0; col < 16; ++col) {
                int a = (rb[col >> 1] >> ((col & 1) ? 0 : 4)) & 0xF;
                if (a) {
                    int px = x + col * scale;
                    int py = y + row * scale;
                    int sy, sx;
                    for (sy = 0; sy < scale; ++sy)
                        for (sx = 0; sx < scale; ++sx) {
                            int xx = px + sx, yy = py + sy;
                            uint32_t d;
                            if (xx < 0 || yy < 0 || xx >= fbw || yy >= fbh)
                                continue;
                            d = fb[yy * fbw + xx];
                            fb[yy * fbw + xx] = 0xFF000000u |
                                ((((color >> 16) & 0xFF) * (uint32_t)(a * 17) +
                                  ((d >> 16) & 0xFF) * (uint32_t)(255 - a * 17)) / 255 << 16) |
                                ((((color >> 8) & 0xFF) * (uint32_t)(a * 17) +
                                  ((d >> 8) & 0xFF) * (uint32_t)(255 - a * 17)) / 255 << 8) |
                                (((color & 0xFF) * (uint32_t)(a * 17) +
                                  (d & 0xFF) * (uint32_t)(255 - a * 17)) / 255);
                        }
                }
            }
        }
        x += adv;
        text++;
    }
    return x;
}

int s2m_ui_text_width(const char *text, int bold)
{
    const S2M_UiGlyph *font = bold ? s2m_ui_bold : s2m_ui_regular;
    int x = 0;
    if (text == NULL)
        return 0;
    while (*text) {
        unsigned char ch = (unsigned char)*text;
        if (ch == 0x1F && text[1] != 0) {
            x += 16;
            text += 2;
            continue;
        }
        {
            int idx = ui_index(ch);
            if (idx >= 0)
                x += font[idx].w;
        }
        text++;
    }
    return x;
}

int s2m_ui_text(uint32_t *fb, int fbw, int fbh, int x, int y,
                const char *text, uint32_t color, int bold, int max_w)
{
    const S2M_UiGlyph *font = bold ? s2m_ui_bold : s2m_ui_regular;
    int x0 = x;
    int truncated = 0;
    if (text == NULL)
        return x;
    while (*text) {
        unsigned char ch = (unsigned char)*text;
        if (ch == 0x1F && text[1] != 0) {
            int idx = (int)(unsigned char)text[1] - 1;
            const unsigned int *px = s2m_emoji_pixels(idx);
            int ey, ex;
            if (max_w > 0 && x - x0 + 16 > max_w) {
                truncated = 1;
                break;
            }
            if (px != NULL)
                for (ey = 0; ey < 16; ++ey)
                    for (ex = 0; ex < 16; ++ex) {
                        uint32_t c = px[ey * 16 + ex];
                        int a = (int)(c >> 24);
                        int xx = x + ex, yy = y + ey;
                        if (a && xx >= 0 && yy >= 0 && xx < fbw && yy < fbh) {
                            uint32_t d = fb[yy * fbw + xx];
                            fb[yy * fbw + xx] = 0xFF000000u |
                                ((((c >> 16) & 0xFF) * (uint32_t)a +
                                  ((d >> 16) & 0xFF) * (uint32_t)(255 - a)) / 255 << 16) |
                                ((((c >> 8) & 0xFF) * (uint32_t)a +
                                  ((d >> 8) & 0xFF) * (uint32_t)(255 - a)) / 255 << 8) |
                                (((c & 0xFF) * (uint32_t)a +
                                  (d & 0xFF) * (uint32_t)(255 - a)) / 255);
                        }
                    }
            x += 16;
            text += 2;
            continue;
        }
        {
            int idx = ui_index(ch);
            int adv;
            int row;
            if (idx < 0) {
                text++;
                continue;
            }
            adv = font[idx].w;
            if (max_w > 0 && x - x0 + adv > max_w) {
                truncated = 1;
                break;
            }
            for (row = 0; row < 16; ++row) {
                const unsigned char *rb = font[idx].rows[row];
                int col;
                for (col = 0; col < 16; ++col) {
                    int a = (rb[col >> 1] >> ((col & 1) ? 0 : 4)) & 0xF;
                    if (a) {
                        int px = x + col, py = y + row;
                        uint32_t d;
                        if (px < 0 || py < 0 || px >= fbw || py >= fbh)
                            continue;
                        d = fb[py * fbw + px];
                        fb[py * fbw + px] = 0xFF000000u |
                            ((((color >> 16) & 0xFF) * (uint32_t)(a * 17) +
                              ((d >> 16) & 0xFF) * (uint32_t)(255 - a * 17)) / 255 << 16) |
                            ((((color >> 8) & 0xFF) * (uint32_t)(a * 17) +
                              ((d >> 8) & 0xFF) * (uint32_t)(255 - a * 17)) / 255 << 8) |
                            (((color & 0xFF) * (uint32_t)(a * 17) +
                              (d & 0xFF) * (uint32_t)(255 - a * 17)) / 255);
                    }
                }
            }
            x += adv;
            text++;
        }
    }
    if (truncated && max_w >= 10) {
        int i;
        for (i = 0; i < 3; ++i) {
            int cx = x0 + max_w - (3 - i) * 4;
            int row;
            for (row = 14; row < 16; ++row) {
                int col;
                for (col = 0; col < 2; ++col) {
                    int px = cx + col, py = y + row;
                    if (px >= 0 && py >= 0 && px < fbw && py < fbh)
                        fb[py * fbw + px] = color;
                }
            }
        }
    }
    return x;
}

void s2m_draw_icon(uint32_t *fb, int fbw, int fbh, int x, int y, int icon,
                   uint32_t color)
{
    int row, col;
    if (icon < 0 || icon >= S2M_ICON_COUNT)
        return;
    for (row = 0; row < 16; ++row) {
        unsigned short bits = s2m_icons[icon][row];
        for (col = 0; col < 16; ++col) {
            if (bits & (1 << col)) {
                int px = x + col, py = y + row;
                if (px >= 0 && py >= 0 && px < fbw && py < fbh)
                    fb[py * fbw + px] = color;
            }
        }
    }
}

static const char *display_url(const char *url)
{
    if (url == NULL)
        return "";
    if (strncmp(url, "https://", 8) == 0)
        return url + 8;
    if (strncmp(url, "http://", 7) == 0)
        return url + 7;
    if (strncmp(url, "file://", 7) == 0)
        return url + 7;
    return url;
}

void s2m_hull_draw(uint32_t *fb, int w, int h, const S2M_HullState *st)
{
    int toolbar_y = S2M_HULL_TABS_H;
    int icon_y = toolbar_y + 12;
    const char *title = st->tab_title != NULL && st->tab_title[0] != 0
                            ? st->tab_title
                            : "New Tab";
    const char *url = display_url(st->url);

    /* Tab strip. */
    fill_rect(fb, w, h, 0, 0, w, S2M_HULL_TABS_H, C_FRAME);
    {
        int n = st->tab_count;
        int i;
        if (n < 1) n = 1;
        if (n > 4) n = 4;
        for (i = 0; i < n; ++i) {
            int x = 8 + i * 148;
            const char *tt = (st->tab_titles[i] != NULL &&
                              st->tab_titles[i][0] != 0)
                                 ? st->tab_titles[i]
                                 : (i == 0 ? title : "New Tab");
            if (i == st->tab_active)
                fill_round(fb, w, h, x, 6, 144, 22, 8, C_TAB);
            s2m_draw_icon(fb, w, h, x + 6, 9, S2M_ICON_GLOBE, C_DIM);
            s2m_ui_text(fb, w, h, x + 26, 9, tt, C_TEXT, 0, 96);
            s2m_draw_icon(fb, w, h, x + 126, 9, S2M_ICON_CLOSE, C_DIM);
        }
        s2m_draw_icon(fb, w, h, 8 + n * 148, 9, S2M_ICON_PLUS, C_DIM);
    }
    fill_rect(fb, w, h, 0, S2M_HULL_TABS_H - 1, w, 1, C_BORDER);

    /* Toolbar. */
    fill_rect(fb, w, h, 0, toolbar_y, w, S2M_HULL_TOOLBAR_H, C_TOOLBAR);
    s2m_draw_icon(fb, w, h, 12, icon_y, S2M_ICON_BACK,
                  st->can_back ? C_TEXT : C_DISABLED);
    s2m_draw_icon(fb, w, h, 40, icon_y, S2M_ICON_FORWARD,
                  st->can_forward ? C_TEXT : C_DISABLED);
    s2m_draw_icon(fb, w, h, 68, icon_y, S2M_ICON_RELOAD,
                  st->loading ? C_BLUE : C_TEXT);

    /* Omnibox pill. */
    fill_round(fb, w, h, 96, toolbar_y + 6, w - 144, 28, 14,
               st->url_focused ? C_BLUE : C_BORDER);
    fill_round(fb, w, h, 97, toolbar_y + 7, w - 146, 26, 13, C_PILL);
    s2m_draw_icon(fb, w, h, 108, icon_y + 2,
                  strncmp(st->url != NULL ? st->url : "", "https://", 8) == 0
                      ? S2M_ICON_LOCK
                      : S2M_ICON_SEARCH,
                  C_DIM);
    if (st->url_focused && st->url_edit != NULL)
        s2m_text_draw(fb, w, h, st->url_edit, 130, toolbar_y + 12, w - 246,
                      C_TEXT, C_BLUE, C_TEXT, "Enter an address");
    else
        s2m_ui_text(fb, w, h, 130, toolbar_y + 12, url, C_TEXT, 0, w - 246);
    {
        uint32_t shield_col = st->proxy_mode == 2 ? 0xFF34A853u
                            : st->proxy_mode == 1 ? C_BLUE
                                                  : C_DISABLED;
        s2m_draw_icon(fb, w, h, w - 108, icon_y + 2, S2M_ICON_SHIELD,
                      shield_col);
    }
    s2m_draw_icon(fb, w, h, w - 84, icon_y + 2,
                  st->starred ? S2M_ICON_STAR : S2M_ICON_STAR_OUTLINE,
                  st->starred ? C_STAR : C_DIM);
    s2m_draw_icon(fb, w, h, w - 40, icon_y + 2, S2M_ICON_MENU, C_DIM);
    fill_rect(fb, w, h, 0, S2M_HULL_H - 1, w, 1, C_BORDER);

    if (st->menu_open) {
        static const char *items[S2M_MENU_ITEMS] = {
            "New tab", "Reload", "Bookmark this page", "Home",
            "Bookmarks", "History", "Settings", "Proxy mode",
            "About", "Close tab", "Exit"
        };
        int mx = w - S2M_MENU_W - 8;
        int my = S2M_HULL_H + 4;
        int mh = S2M_MENU_ITEMS * S2M_MENU_ITEM_H + 8;
        int i;
        fill_round(fb, w, h, mx, my, S2M_MENU_W, mh, 8, C_BORDER);
        fill_round(fb, w, h, mx + 1, my + 1, S2M_MENU_W - 2, mh - 2, 7,
                   C_TOOLBAR);
        for (i = 0; i < S2M_MENU_ITEMS; ++i) {
            int iy = my + 4 + i * S2M_MENU_ITEM_H;
            if (i == 3 || i == 9)
                fill_rect(fb, w, h, mx + 10, iy + 2, S2M_MENU_W - 20, 1,
                          C_BORDER);
            if (i == st->menu_sel)
                fill_rect(fb, w, h, mx + 6, iy, S2M_MENU_W - 12, 24,
                          C_TAB);
            s2m_ui_text(fb, w, h, mx + 14, iy + 5, items[i], C_TEXT, 0,
                        S2M_MENU_W - 24);
        }
    }

    /* Link status bubble, like Hull's bottom-left target preview. */
    if (st->link_url != NULL && st->link_url[0] != 0) {
        int tw = s2m_ui_text_width(st->link_url, 0);
        int bw = tw + 24;
        int bh = 22;
        int bx = 8, by = h - bh - 8;
        if (bw > 460)
            bw = 460;
        if (bw < 80)
            bw = 80;
        fill_round(fb, w, h, bx, by, bw, bh, 6, C_BORDER);
        fill_round(fb, w, h, bx + 1, by + 1, bw - 2, bh - 2, 5, C_FRAME);
        s2m_ui_text(fb, w, h, bx + 12, by + 3, st->link_url, C_BLUE, 0,
                    bw - 20);
    }
}
