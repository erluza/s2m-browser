#include "s2m.h"
#include "font8x16.h"

#include <string.h>

#define COL_BG 0xFFFFFFFFu
#define COL_SCROLL 0xFFB0B0B0u
#define COL_SCROLL_BG 0xFFE8E8E8u
#define COL_SEL 0xFFFF8C00u

static void putpx(uint32_t *fb, int fbw, int fbh, int x, int y, uint32_t c)
{
    if (x < 0 || y < 0 || x >= fbw || y >= fbh)
        return;
    fb[y * fbw + x] = c;
}

static void fill(uint32_t *fb, int fbw, int fbh, int x, int y, int w, int h,
                 uint32_t c)
{
    int yy, xx;
    for (yy = y; yy < y + h; ++yy)
        for (xx = x; xx < x + w; ++xx)
            putpx(fb, fbw, fbh, xx, yy, c);
}

static void draw_image(uint32_t *fb, int fbw, int fbh,
                       const S2M_Image *im, int scroll)
{
    int top = im->y - scroll;
    int dy, dx;
    if (im->pixels == NULL || im->sw <= 0 || im->sh <= 0)
        return;
    if (top >= fbh || top + im->h <= 0)
        return;
    for (dy = 0; dy < im->h; ++dy) {
        int sy = (int)((long long)dy * im->sh / im->h);
        int py = top + dy;
        if (py < 0 || py >= fbh)
            continue;
        for (dx = 0; dx < im->w; ++dx) {
            int sx = (int)((long long)dx * im->sw / im->w);
            uint32_t s = im->pixels[sy * im->sw + sx];
            uint32_t a = (s >> 24) & 0xFF;
            int px = im->x + dx;
            if (px < 0 || px >= fbw)
                continue;
            if (a == 0)
                continue;
            if (a == 255) {
                fb[py * fbw + px] = s | 0xFF000000u;
            } else {
                uint32_t d = fb[py * fbw + px];
                uint32_t r = (((s >> 16) & 0xFF) * a + ((d >> 16) & 0xFF) * (255 - a)) / 255;
                uint32_t g = (((s >> 8) & 0xFF) * a + ((d >> 8) & 0xFF) * (255 - a)) / 255;
                uint32_t b = ((s & 0xFF) * a + (d & 0xFF) * (255 - a)) / 255;
                fb[py * fbw + px] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
    }
}

static int g_scrollbar = 1;

void s2m_render_set_scrollbar(int enabled)
{
    g_scrollbar = enabled != 0;
}

static uint32_t theme_color(uint32_t c, int dark)
{
    if (!dark)
        return c;
    switch (c & 0xFFFFFFu) {
    case 0x101010: return 0xFFE8EAEDu;
    case 0x0645AD: return 0xFF8AB4F8u;
    case 0x303030: return 0xFFC0C4C8u;
    case 0x444444: return 0xFF9AA0A6u;
    case 0x666666: return 0xFF9AA0A6u;
    case 0x202020: return 0xFFD0D4D8u;
    case 0xB0B0B0: return 0xFF5F6368u;
    case 0xD8D8D8: return 0xFF3C4043u;
    default: return c;
    }
}

static void draw_run(uint32_t *fb, int fbw, int fbh, const S2M_Run *r,
                     int scroll, int dark)
{
    int i, scale = r->scale > 1 ? 2 : 1;
    const unsigned char (*font)[16] = r->bold ? s2m_font_bold : s2m_font_regular;
    int top = r->y - scroll;
    uint32_t color = theme_color(r->color, dark);
    if (top + S2M_CELL_H * scale < 0 || top > fbh)
        return;
    for (i = 0; i < r->text.len; ++i) {
        unsigned char ch = (unsigned char)r->text.p[i];
        int gx = r->x + i * S2M_CELL_W * scale;
        int row;
        if (ch < 32)
            ch = '?';
        for (row = 0; row < 16; ++row) {
            unsigned char bits = font[ch][row];
            int col;
            if (!bits)
                continue;
            for (col = 0; col < 8; ++col) {
                if (bits & (0x80u >> col)) {
                    int px = gx + col * scale;
                    int py = top + row * scale;
                    int sy, sx;
                    for (sy = 0; sy < scale; ++sy)
                        for (sx = 0; sx < scale; ++sx)
                            putpx(fb, fbw, fbh, px + sx, py + sy, color);
                }
            }
        }
    }
    if (r->underline) {
        int uy = top + 14 * scale;
        fill(fb, fbw, fbh, r->x, uy, r->w, scale, color);
    }
}

void s2m_render_theme(const S2M_Layout *l, uint32_t *fb, int fbw, int fbh,
                      int scroll, int selected_link, int dark, uint32_t bg)
{
    int i;
    uint32_t scroll_col = dark ? 0xFF5F6368u : COL_SCROLL;
    uint32_t scroll_bg = dark ? 0xFF292A2Du : COL_SCROLL_BG;
    uint32_t sel = dark ? 0xFF8AB4F8u : COL_SEL;
    fill(fb, fbw, fbh, 0, 0, fbw, fbh, bg);
    for (i = 0; i < l->nrects; ++i) {
        const S2M_Rect *r = &l->rects[i];
        int y = r->y - scroll;
        uint32_t c = theme_color(r->color, dark);
        if (r->kind == 0) {
            fill(fb, fbw, fbh, r->x, y, r->w, r->h > 0 ? r->h : 1, c);
        } else {
            fill(fb, fbw, fbh, r->x, y, r->w, 1, c);
            fill(fb, fbw, fbh, r->x, y + r->h - 1, r->w, 1, c);
            fill(fb, fbw, fbh, r->x, y, 1, r->h, c);
            fill(fb, fbw, fbh, r->x + r->w - 1, y, 1, r->h, c);
        }
    }
    for (i = 0; i < l->nimages; ++i)
        draw_image(fb, fbw, fbh, &l->images[i], scroll);
    for (i = 0; i < l->nruns; ++i)
        draw_run(fb, fbw, fbh, &l->runs[i], scroll, dark);
    if (selected_link >= 0 && selected_link < l->nlinks) {
        const S2M_Link *lk = &l->links[selected_link];
        int x = lk->x, y = lk->y - scroll;
        fill(fb, fbw, fbh, x, y, lk->w, 2, sel);
        fill(fb, fbw, fbh, x, y + lk->h - 2, lk->w, 2, sel);
        fill(fb, fbw, fbh, x, y, 2, lk->h, sel);
        fill(fb, fbw, fbh, x + lk->w - 2, y, 2, lk->h, sel);
    }
    if (g_scrollbar && l->height > fbh) {
        int track_x = fbw - 6;
        int track_h = fbh;
        int thumb_h = track_h * fbh / l->height;
        int max_scroll = l->height - fbh;
        int thumb_y = max_scroll > 0 ? (track_h - thumb_h) * scroll / max_scroll : 0;
        if (thumb_h < 16)
            thumb_h = 16;
        fill(fb, fbw, fbh, track_x, 0, 6, track_h, scroll_bg);
        fill(fb, fbw, fbh, track_x + 1, thumb_y, 4, thumb_h, scroll_col);
    }
}

void s2m_render(const S2M_Layout *l, uint32_t *fb, int fbw, int fbh,
                int scroll, int selected_link)
{
    s2m_render_theme(l, fb, fbw, fbh, scroll, selected_link, 0, COL_BG);
}

void s2m_draw_text(uint32_t *fb, int fbw, int fbh, int x, int y,
                   const char *text, uint32_t color)
{
    int i;
    if (text == NULL)
        return;
    for (i = 0; text[i] != 0; ++i) {
        unsigned char ch = (unsigned char)text[i];
        int gx = x + i * S2M_CELL_W;
        int row;
        if (ch < 32)
            ch = '?';
        for (row = 0; row < 16; ++row) {
            unsigned char bits = s2m_font_regular[ch][row];
            int col;
            for (col = 0; col < 8; ++col) {
                if (bits & (0x80u >> col))
                    putpx(fb, fbw, fbh, gx + col, y + row, color);
            }
        }
    }
}

void s2m_blit_image(uint32_t *fb, int fbw, int fbh, int x, int y, int w, int h,
                    const uint32_t *pixels, int sw, int sh)
{
    S2M_Image im;
    im.x = (int16_t)x;
    im.y = (int16_t)y;
    im.w = (uint16_t)w;
    im.h = (uint16_t)h;
    im.sw = sw;
    im.sh = sh;
    im.pixels = pixels;
    draw_image(fb, fbw, fbh, &im, 0);
}

int s2m_write_ppm(const char *path, const uint32_t *fb, int w, int h)
{
    FILE *f = fopen(path, "wb");
    int x, y;
    if (f == NULL)
        return -1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            uint32_t c = fb[y * w + x];
            unsigned char rgb[3];
            rgb[0] = (unsigned char)((c >> 16) & 0xFF);
            rgb[1] = (unsigned char)((c >> 8) & 0xFF);
            rgb[2] = (unsigned char)(c & 0xFF);
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
    return 0;
}
