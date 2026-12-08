#include "s2m.h"
#include "font8x16.h"
#include "emoji.h"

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

static void putpx_alpha(uint32_t *fb, int fbw, int fbh, int x, int y,
                        uint32_t c, int alpha)
{
    uint32_t d;
    uint32_t r, g, b;
    if (alpha <= 0 || x < 0 || y < 0 || x >= fbw || y >= fbh)
        return;
    if (alpha >= 255) {
        fb[y * fbw + x] = c;
        return;
    }
    d = fb[y * fbw + x];
    r = (((c >> 16) & 0xFF) * (uint32_t)alpha +
         ((d >> 16) & 0xFF) * (uint32_t)(255 - alpha)) / 255;
    g = (((c >> 8) & 0xFF) * (uint32_t)alpha +
         ((d >> 8) & 0xFF) * (uint32_t)(255 - alpha)) / 255;
    b = ((c & 0xFF) * (uint32_t)alpha +
         (d & 0xFF) * (uint32_t)(255 - alpha)) / 255;
    fb[y * fbw + x] = 0xFF000000u | (r << 16) | (g << 8) | b;
}

static void fill(uint32_t *fb, int fbw, int fbh, int x, int y, int w, int h,
                 uint32_t c)
{
    int yy, xx;
    for (yy = y; yy < y + h; ++yy)
        for (xx = x; xx < x + w; ++xx)
            putpx(fb, fbw, fbh, xx, yy, c);
}

static int in_round(int cx, int cy, int w, int h, int r)
{
    int dx, dy;
    if (r <= 0 || w <= 0 || h <= 0)
        return 1;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (cx < r && cy < r) {
        dx = r - 1 - cx; dy = r - 1 - cy;
        return dx * dx + dy * dy <= r * r;
    }
    if (cx >= w - r && cy < r) {
        dx = cx - (w - r); dy = r - 1 - cy;
        return dx * dx + dy * dy <= r * r;
    }
    if (cx < r && cy >= h - r) {
        dx = r - 1 - cx; dy = cy - (h - r);
        return dx * dx + dy * dy <= r * r;
    }
    if (cx >= w - r && cy >= h - r) {
        dx = cx - (w - r); dy = cy - (h - r);
        return dx * dx + dy * dy <= r * r;
    }
    return 1;
}

static void fill_round(uint32_t *fb, int fbw, int fbh, int x, int y,
                       int w, int h, uint32_t c, int r, int alpha)
{
    int yy, xx;
    for (yy = 0; yy < h; ++yy) {
        int py = y + yy;
        if (py < 0 || py >= fbh) continue;
        for (xx = 0; xx < w; ++xx) {
            int px = x + xx;
            if (px < 0 || px >= fbw) continue;
            if (!in_round(xx, yy, w, h, r)) continue;
            if (alpha > 0)
                putpx_alpha(fb, fbw, fbh, px, py, c, alpha);
            else
                putpx(fb, fbw, fbh, px, py, c);
        }
    }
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
            uint32_t sr = (s >> 16) & 0xFF, sg = (s >> 8) & 0xFF, sb = s & 0xFF;
            int px = im->x + dx;
            if (px < 0 || px >= fbw)
                continue;
            if (im->radius > 0 &&
                !in_round(dx, dy, im->w, im->h, im->radius))
                continue;
            if (im->invert) {
                sr = 255 - sr; sg = 255 - sg; sb = 255 - sb;
            }
            if (im->gray) {
                uint32_t l = (sr * 77 + sg * 150 + sb * 29) >> 8;
                sr = sg = sb = l;
            }
            if (im->opacity < 255)
                a = a * im->opacity / 255;
            s = (a << 24) | (sr << 16) | (sg << 8) | sb;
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
    case 0x000000: return 0xFFE8EAEDu;
    case 0x111111: return 0xFFE8EAEDu;
    case 0x222222: return 0xFFE8EAEDu;
    case 0x333333: return 0xFFC0C4C8u;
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
    int i = 0, scale = r->scale > 1 ? 2 : 1;
    const unsigned char (*font)[16][8] = r->bold ? s2m_font_bold : s2m_font_regular;
    int top = r->y - scroll;
    uint32_t color = r->on_light ? r->color : theme_color(r->color, dark);
    int pen = r->x;
    if (top + S2M_CELL_H * scale < 0 || top > fbh)
        return;
    while (i < r->text.len) {
        unsigned char ch = (unsigned char)r->text.p[i];
        if (ch == 0x1F && i + 1 < r->text.len) {
            int idx = (int)(unsigned char)r->text.p[i + 1] - 1;
            const unsigned int *px = s2m_emoji_pixels(idx);
            int ey, ex;
            if (px != NULL) {
                for (ey = 0; ey < 16; ++ey)
                    for (ex = 0; ex < 16; ++ex) {
                        uint32_t c = px[ey * 16 + ex];
                        int a = (int)(c >> 24);
                        int py = top + ey * scale;
                        int pxx = pen + ex * scale;
                        int sy, sx;
                        for (sy = 0; sy < scale; ++sy)
                            for (sx = 0; sx < scale; ++sx)
                                putpx_alpha(fb, fbw, fbh, pxx + sx,
                                            py + sy, c | 0xFF000000u, a);
                    }
            }
            pen += 16 * scale;
            i += 2;
            continue;
        }
        if (ch < 32)
            ch = '?';
        {
            int row;
            for (row = 0; row < 16; ++row) {
                const unsigned char *rb = font[ch][row];
                int col;
                for (col = 0; col < 8; ++col) {
                    int a = (rb[col >> 1] >> ((col & 1) ? 0 : 4)) & 0xF;
                    int px = pen + col * scale;
                    int py = top + row * scale;
                    int sy, sx;
                    if (a == 0)
                        continue;
                    for (sy = 0; sy < scale; ++sy)
                        for (sx = 0; sx < scale; ++sx)
                            putpx_alpha(fb, fbw, fbh, px + sx, py + sy,
                                        color, a * 17);
                }
            }
        }
        pen += 8 * scale;
        i++;
    }
    if (r->underline) {
        int uy = top + 14 * scale;
        fill(fb, fbw, fbh, r->x, uy, r->w, scale, color);
    }
}

static void draw_field(uint32_t *fb, int fbw, int fbh, const S2M_FieldRect *f,
                       int scroll, int active)
{
    int y = f->y - scroll;
    uint32_t border = active ? 0xFF1A73E8u : 0xFF606060u;
    char buf[128];
    int i, n;
    if (y + f->h < 0 || y > fbh)
        return;
    if (f->type == S2M_FIELD_CHECKBOX || f->type == S2M_FIELD_RADIO) {
        fill(fb, fbw, fbh, f->x, y, f->w, f->h, 0xFFFFFFFFu);
        fill(fb, fbw, fbh, f->x, y, f->w, 1, border);
        fill(fb, fbw, fbh, f->x, y + f->h - 1, f->w, 1, border);
        fill(fb, fbw, fbh, f->x, y, 1, f->h, border);
        fill(fb, fbw, fbh, f->x + f->w - 1, y, 1, f->h, border);
        if (f->checked)
            s2m_draw_text(fb, fbw, fbh, f->x + 3, y + 2, "x", 0xFF000000u);
        return;
    }
    fill(fb, fbw, fbh, f->x, y, f->w, f->h,
         f->type == S2M_FIELD_BUTTON ? 0xFFE0E0E0u : 0xFFFFFFFFu);
    fill(fb, fbw, fbh, f->x, y, f->w, 1, border);
    fill(fb, fbw, fbh, f->x, y + f->h - 1, f->w, 1, border);
    fill(fb, fbw, fbh, f->x, y, 1, f->h, border);
    fill(fb, fbw, fbh, f->x + f->w - 1, y, 1, f->h, border);
    if (f->type == S2M_FIELD_BUTTON) {
        n = f->text.len;
        if (n > (f->w - 8) / 8)
            n = (f->w - 8) / 8;
        for (i = 0; i < n; ++i)
            buf[i] = f->text.p[i];
        buf[n] = 0;
        s2m_draw_text(fb, fbw, fbh, f->x + (f->w - n * 8) / 2, y + 3,
                      buf, 0xFF000000u);
        return;
    }
    if (f->text.len == 0) {
        const char *ph = f->type == S2M_FIELD_TEXTAREA ? "Message" :
                         (f->type == S2M_FIELD_SELECT ? "Select" : "Text");
        s2m_draw_text(fb, fbw, fbh, f->x + 4, y + 3, ph, 0xFF808080u);
        if (f->type == S2M_FIELD_SELECT)
            s2m_draw_text(fb, fbw, fbh, f->x + f->w - 12, y + 3,
                          "v", 0xFF000000u);
        return;
    }
    n = f->text.len;
    if (n > (f->w - 8) / 8)
        n = (f->w - 8) / 8;
    for (i = 0; i < n; ++i)
        buf[i] = (f->type == S2M_FIELD_PASSWORD) ? '*' : f->text.p[i];
    buf[n] = 0;
    s2m_draw_text(fb, fbw, fbh, f->x + 4, y + 3, buf, 0xFF000000u);
    if (f->type == S2M_FIELD_SELECT)
        s2m_draw_text(fb, fbw, fbh, f->x + f->w - 12, y + 3,
                      "v", 0xFF000000u);
}

void s2m_render_theme(const S2M_Layout *l, uint32_t *fb, int fbw, int fbh,
                      int scroll, int selected_link, int dark, uint32_t bg)
{
    int i;
    uint32_t scroll_col = dark ? 0xFF5F6368u : COL_SCROLL;
    uint32_t scroll_bg = dark ? 0xFF292A2Du : COL_SCROLL_BG;
    uint32_t sel = dark ? 0xFF8AB4F8u : COL_SEL;
    fill(fb, fbw, fbh, 0, 0, fbw, fbh, bg);
    if (l->bg_pixels != NULL && l->bg_w > 0 && l->bg_h > 0) {
        int bx, by;
        for (by = 0; by < fbh; by += l->bg_h)
            for (bx = 0; bx < fbw; bx += l->bg_w)
                s2m_blit_image(fb, fbw, fbh, bx, by, l->bg_w, l->bg_h,
                               l->bg_pixels, l->bg_w, l->bg_h);
    }
    for (i = 0; i < l->nrects; ++i) {
        const S2M_Rect *r = &l->rects[i];
        int y = r->y - scroll;
        uint32_t c = r->on_light ? r->color : theme_color(r->color, dark);
        if (r->kind == 2) {
            if (r->radius > 0 || r->alpha > 0)
                fill_round(fb, fbw, fbh, r->x, y, r->w, r->h, c,
                           r->radius, r->alpha);
            else
                fill(fb, fbw, fbh, r->x, y, r->w, r->h, c);
        } else if (r->kind == 0) {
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
    for (i = 0; i < l->nfields; ++i)
        draw_field(fb, fbw, fbh, &l->fields[i], scroll,
                   i == l->active_field);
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
            const unsigned char *rb = s2m_font_regular[ch][row];
            int col;
            for (col = 0; col < 8; ++col) {
                int a = (rb[col >> 1] >> ((col & 1) ? 0 : 4)) & 0xF;
                if (a)
                    putpx_alpha(fb, fbw, fbh, gx + col, y + row, color, a * 17);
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
    im.radius = 0;
    im.invert = 0;
    im.gray = 0;
    im.opacity = 255;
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
