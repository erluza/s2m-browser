#include "s2m.h"

#include <string.h>

typedef struct {
    S2M_Layout *L;
    S2M_Document *doc;
    int left, right;
    int x, y;
    int line_h;
    int line_used;
    int line_start_run;
    int line_align;
} B;

static int cw(const S2M_Style *s)
{
    return S2M_CELL_W * (s->scale > 1 ? 2 : 1);
}

static int text_px(S2M_Str text, int scale)
{
    int i = 0, w = 0;
    while (i < text.len) {
        if ((unsigned char)text.p[i] == 0x1F && i + 1 < text.len) {
            w += 16 * scale;
            i += 2;
        } else {
            w += 8 * scale;
            i++;
        }
    }
    return w;
}

static int lh(const S2M_Style *s)
{
    return S2M_CELL_H * (s->scale > 1 ? 2 : 1);
}

static void add_rect(B *b, int x, int y, int w, int h, uint32_t color, int kind)
{
    S2M_Rect *r;
    if (b->L->nrects >= S2M_MAX_RECTS)
        return;
    r = &b->L->rects[b->L->nrects++];
    r->x = (int16_t)x;
    r->y = (int16_t)y;
    r->w = (uint16_t)(w > 0 ? w : 0);
    r->h = (uint16_t)(h > 0 ? h : 0);
    r->color = color;
    r->kind = (uint8_t)kind;
}

static void add_image(B *b, int x, int y, int w, int h,
                     const uint32_t *pixels, int sw, int sh)
{
    S2M_Image *im;
    if (b->L->nimages >= S2M_MAX_IMAGES)
        return;
    im = &b->L->images[b->L->nimages++];
    im->x = (int16_t)x;
    im->y = (int16_t)y;
    im->w = (uint16_t)w;
    im->h = (uint16_t)h;
    im->sw = sw;
    im->sh = sh;
    im->pixels = pixels;
}

static int href_id(B *b, S2M_Str href)
{
    int i;
    if (href.p == NULL || href.len <= 0)
        return -1;
    for (i = 0; i < b->L->nhrefs; ++i)
        if (s2m_str_cmp(b->L->hrefs[i], href) == 0)
            return i;
    if (b->L->nhrefs >= S2M_MAX_HREFS)
        return -1;
    b->L->hrefs[b->L->nhrefs] = href;
    return b->L->nhrefs++;
}

static int add_run(B *b, S2M_Str text, const S2M_Style *st, int href)
{
    S2M_Run *r;
    if (b->L->nruns >= S2M_MAX_RUNS) {
        b->L->truncated = 1;
        return -1;
    }
    r = &b->L->runs[b->L->nruns++];
    r->text = text;
    r->x = (int16_t)b->x;
    r->y = (int16_t)b->y;
    r->w = (uint16_t)text_px(text, st->scale > 1 ? 2 : 1);
    r->color = st->color;
    r->href = (int16_t)href;
    r->bold = st->bold;
    r->underline = st->underline || href >= 0;
    r->scale = (uint8_t)(st->scale > 1 ? 2 : 1);
    if (lh(st) > b->line_h)
        b->line_h = lh(st);
    b->line_used = 1;
    return b->L->nruns - 1;
}

static void flush_line(B *b)
{
    int i, dx = 0;
    if (!b->line_used)
        return;
    if (b->line_align == 1)
        dx = (b->right - b->left - (b->x - b->left)) / 2;
    else if (b->line_align == 2)
        dx = b->right - b->left - (b->x - b->left);
    if (dx > 0) {
        for (i = b->line_start_run; i < b->L->nruns; ++i)
            b->L->runs[i].x = (int16_t)(b->L->runs[i].x + dx);
    }
    b->y += b->line_h;
    if (b->y > b->L->height)
        b->L->height = b->y;
    b->x = b->left;
    b->line_h = S2M_CELL_H;
    b->line_used = 0;
    b->line_start_run = b->L->nruns;
}

static void emit_space(B *b, const S2M_Style *st, int n)
{
    if (!b->line_used || n <= 0)
        return;
    b->x += cw(st) * n;
}

static void emit_word(B *b, S2M_Str text, const S2M_Style *st, int href)
{
    int cell = cw(st);
    int w;
    if (text.len <= 0)
        return;
    w = text_px(text, st->scale > 1 ? 2 : 1);
    if (b->line_used && b->x + w > b->right)
        flush_line(b);
    while (w > b->right - b->left && b->right - b->left >= cell) {
        int i = 0, acc = 0;
        S2M_Str part;
        while (i < text.len) {
            int adv;
            int step = 1;
            if ((unsigned char)text.p[i] == 0x1F && i + 1 < text.len) {
                adv = 16 * (st->scale > 1 ? 2 : 1);
                step = 2;
            } else {
                adv = cell;
            }
            if (acc + adv > b->right - b->left)
                break;
            acc += adv;
            i += step;
        }
        if (i == 0)
            return;
        part.p = text.p;
        part.len = i;
        add_run(b, part, st, href);
        b->x += acc;
        flush_line(b);
        text.p += i;
        text.len -= i;
        w = text_px(text, st->scale > 1 ? 2 : 1);
        if (w <= 0)
            return;
    }
    add_run(b, text, st, href);
    b->x += w;
}

static void inline_text(B *b, S2M_Str text, const S2M_Style *st, int href, int pre);

static void inline_children(B *b, S2M_Node *n, int href);

static void layout_block(B *b, S2M_Node *n);

static void emit_pre_line(B *b, S2M_Str line, const S2M_Style *st, int href)
{
    if (line.len <= 0) {
        flush_line(b);
        return;
    }
    emit_word(b, line, st, href);
    flush_line(b);
}

static void emit_pre_text(B *b, S2M_Str text, const S2M_Style *st, int href)
{
    int i = 0, start = 0;
    char *buf = NULL;
    while (i <= text.len) {
        if (i == text.len || text.p[i] == '\n') {
            S2M_Str line;
            int j, o = 0;
            line.p = text.p + start;
            line.len = i - start;
            if (line.len > 0) {
                /* Expand tabs to four spaces. */
                int has_tab = 0;
                for (j = 0; j < line.len; ++j)
                    if (line.p[j] == '\t')
                        has_tab = 1;
                if (has_tab) {
                    /* The arena is not available here; expand into a stack
                     * buffer for the common case and fall back to literal. */
                    static char tmp[4096];
                    int cap = (int)sizeof(tmp) - 1;
                    for (j = 0; j < line.len && o < cap; ++j) {
                        if (line.p[j] == '\t') {
                            int k;
                            for (k = 0; k < 4 && o < cap; ++k)
                                tmp[o++] = ' ';
                        } else {
                            tmp[o++] = line.p[j];
                        }
                    }
                    tmp[o] = 0;
                    line = s2m_str_dup(b->doc->arena, tmp, o);
                }
            }
            emit_pre_line(b, line, st, href);
            start = i + 1;
        }
        i++;
    }
    (void)buf;
}

static void inline_text(B *b, S2M_Str text, const S2M_Style *st, int href, int pre)
{
    int i;
    if (text.p == NULL || text.len <= 0)
        return;
    if (pre) {
        emit_pre_text(b, text, st, href);
        return;
    }
    i = 0;
    {
        int last_ws = 0;
        while (i < text.len) {
            int ws = 0, start;
            while (i < text.len && s2m_isspace((unsigned char)text.p[i])) {
                i++;
                ws = 1;
            }
            last_ws = ws;
            if (i >= text.len)
                break;
            start = i;
            while (i < text.len && !s2m_isspace((unsigned char)text.p[i]))
                i++;
            if (ws)
                emit_space(b, st, 1);
            {
                S2M_Str word;
                word.p = text.p + start;
                word.len = i - start;
                emit_word(b, word, st, href);
            }
            last_ws = 0;
        }
        if (last_ws)
            emit_space(b, st, 1);
    }
}

static void layout_input(B *b, S2M_Node *n)
{
    const char *type = s2m_attr_cstr(n, "type");
    const char *value = s2m_attr_cstr(n, "value");
    const char *name = s2m_attr_cstr(n, "name");
    char buf[256];
    S2M_Str out;
    S2M_Style st = n->style;
    int i = 0;
    if (type != NULL && strcasecmp(type, "hidden") == 0)
        return;
    st.color = 0x303030;
    if (type != NULL && (strcasecmp(type, "checkbox") == 0 ||
                         strcasecmp(type, "radio") == 0)) {
        int checked = s2m_attr(n, "checked") != NULL;
        out = s2m_str(checked ? "[x]" : "[ ]", 3);
        emit_word(b, out, &st, -1);
        return;
    }
    if (type != NULL && (strcasecmp(type, "submit") == 0 ||
                         strcasecmp(type, "button") == 0 ||
                         strcasecmp(type, "reset") == 0)) {
        const char *label = value;
        if (label == NULL)
            label = strcasecmp(type, "reset") == 0 ? "Reset" : "Submit";
        buf[i++] = '[';
        while (*label && i < (int)sizeof(buf) - 3)
            buf[i++] = *label++;
        buf[i++] = ']';
        out = s2m_str_dup(b->doc->arena, buf, i);
        emit_word(b, out, &st, -1);
        return;
    }
    if (type != NULL && strcasecmp(type, "image") == 0) {
        out = s2m_str("[image]", 7);
        emit_word(b, out, &st, -1);
        return;
    }
    if (type != NULL && strcasecmp(type, "file") == 0) {
        out = s2m_str("[file]", 6);
        emit_word(b, out, &st, -1);
        return;
    }
    {
        int size = 20;
        const char *s = s2m_attr_cstr(n, "size");
        if (s != NULL) {
            size = 0;
            while (*s >= '0' && *s <= '9') {
                size = size * 10 + (*s - '0');
                s++;
            }
        }
        if (size < 6)
            size = 6;
        if (size > 60)
            size = 60;
        buf[i++] = '[';
        if (value != NULL) {
            int vlen = (int)strlen(value);
            int k;
            int limit = size - 2;
            int show = vlen < limit ? vlen : limit;
            if (type != NULL && strcasecmp(type, "password") == 0) {
                for (k = 0; k < show && i < (int)sizeof(buf) - 2; ++k)
                    buf[i++] = '*';
            } else {
                for (k = 0; k < show && i < (int)sizeof(buf) - 2; ++k)
                    buf[i++] = value[k];
            }
        }
        while (i < size - 1 && i < (int)sizeof(buf) - 2)
            buf[i++] = '_';
        buf[i++] = ']';
        out = s2m_str_dup(b->doc->arena, buf, i);
        emit_word(b, out, &st, -1);
    }
    (void)name;
}

static void layout_select(B *b, S2M_Node *n)
{
    S2M_Node *c;
    S2M_Style st = n->style;
    char buf[128];
    int o = 0;
    const char *v = NULL;
    for (c = n->first; c != NULL; c = c->next) {
        if (c->type == S2M_NODE_ELEM && c->tag == S2M_TAG_OPTION) {
            S2M_Node *t;
            for (t = c->first; t != NULL; t = t->next) {
                if (t->type == S2M_NODE_TEXT) {
                    int k;
                    for (k = 0; k < t->text.len && o < (int)sizeof(buf) - 6; ++k)
                        buf[o++] = t->text.p[k];
                }
            }
            v = s2m_attr_cstr(c, "value");
            break;
        }
    }
    if (o == 0 && v != NULL) {
        while (*v && o < (int)sizeof(buf) - 6)
            buf[o++] = *v++;
    }
    buf[o++] = ' ';
    buf[o++] = 'v';
    buf[o++] = ']';
    {
        char tmp[132];
        int i;
        tmp[0] = '[';
        for (i = 0; i < o && i < (int)sizeof(tmp) - 2; ++i)
            tmp[i + 1] = buf[i];
        tmp[o + 1] = 0;
        st.color = 0x303030;
        emit_word(b, s2m_str_dup(b->doc->arena, tmp, o + 1), &st, -1);
    }
}

static void layout_textarea(B *b, S2M_Node *n)
{
    S2M_Style st = n->style;
    const char *v = s2m_attr_cstr(n, "value");
    char buf[128];
    int o = 0;
    st.color = 0x303030;
    buf[o++] = '[';
    if (v != NULL) {
        while (*v && o < (int)sizeof(buf) - 10)
            buf[o++] = *v++;
    } else {
        const char *t = "textarea";
        while (*t && o < (int)sizeof(buf) - 10)
            buf[o++] = *t++;
    }
    buf[o++] = ']';
    emit_word(b, s2m_str_dup(b->doc->arena, buf, o), &st, -1);
}

static void layout_img(B *b, S2M_Node *n)
{
    const char *alt;
    if (n->img_pixels != NULL && n->img_w > 0 && n->img_h > 0) {
        int maxw = b->right - b->left;
        int dw = n->img_w, dh = n->img_h;
        if (maxw < 32)
            maxw = 32;
        if (dw > maxw) {
            dh = dh * maxw / dw;
            dw = maxw;
        }
        if (dh > 240) {
            dw = dw * 240 / dh;
            dh = 240;
        }
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        if (b->line_used && b->x + dw > b->right)
            flush_line(b);
        add_image(b, b->x, b->y, dw, dh, n->img_pixels, n->img_w, n->img_h);
        b->x += dw;
        if (dh > b->line_h)
            b->line_h = dh;
        b->line_used = 1;
        if (dw >= 64)
            flush_line(b);
        return;
    }
    alt = s2m_attr_cstr(n, "alt");
    S2M_Style st = n->style;
    char buf[256];
    int o = 0;
    st.color = 0x666666;
    buf[o++] = '[';
    if (alt != NULL && *alt) {
        while (*alt && o < (int)sizeof(buf) - 3)
            buf[o++] = *alt++;
    } else {
        const char *t = "img";
        while (*t && o < (int)sizeof(buf) - 3)
            buf[o++] = *t++;
    }
    buf[o++] = ']';
    emit_word(b, s2m_str_dup(b->doc->arena, buf, o), &st, -1);
}

static void layout_inline_elem(B *b, S2M_Node *n, int href)
{
    if (n->style.display_none)
        return;
    switch (n->tag) {
    case S2M_TAG_BR:
        flush_line(b);
        return;
    case S2M_TAG_IMG:
        layout_img(b, n);
        return;
    case S2M_TAG_INPUT:
        layout_input(b, n);
        return;
    case S2M_TAG_SELECT:
        layout_select(b, n);
        return;
    case S2M_TAG_TEXTAREA:
        layout_textarea(b, n);
        return;
    case S2M_TAG_BUTTON: {
        S2M_Style st = n->style;
        char buf[128];
        int o = 0;
        S2M_Node *c;
        st.color = 0x303030;
        buf[o++] = '[';
        for (c = n->first; c != NULL; c = c->next)
            if (c->type == S2M_NODE_TEXT)
                for (int k = 0; k < c->text.len && o < (int)sizeof(buf) - 2; ++k)
                    buf[o++] = c->text.p[k];
        buf[o++] = ']';
        emit_word(b, s2m_str_dup(b->doc->arena, buf, o), &st, -1);
        return;
    }
    case S2M_TAG_A: {
        const char *h = s2m_attr_cstr(n, "href");
        int id = href;
        if (h != NULL)
            id = href_id(b, s2m_str_dup(b->doc->arena, h, (int)strlen(h)));
        inline_children(b, n, id);
        return;
    }
    default:
        inline_children(b, n, href);
        return;
    }
}

static void inline_children(B *b, S2M_Node *n, int href)
{
    S2M_Node *c;
    for (c = n->first; c != NULL; c = c->next) {
        if (c->type == S2M_NODE_TEXT) {
            inline_text(b, c->text, &c->style, href, c->style.pre);
        } else if (c->type == S2M_NODE_ELEM) {
            if (c->style.display_none)
                continue;
            if (s2m_tag_is_block((int)c->tag)) {
                flush_line(b);
                layout_block(b, c);
                b->x = b->left;
                b->line_start_run = b->L->nruns;
                b->line_used = 0;
                b->line_h = S2M_CELL_H;
            } else {
                layout_inline_elem(b, c, href);
            }
        }
    }
}

static int top_gap(int tag)
{
    switch (tag) {
    case S2M_TAG_H1: return 14;
    case S2M_TAG_H2: return 12;
    case S2M_TAG_H3: return 10;
    case S2M_TAG_H4:
    case S2M_TAG_H5:
    case S2M_TAG_H6: return 8;
    case S2M_TAG_P: return 8;
    case S2M_TAG_HR: return 8;
    case S2M_TAG_UL:
    case S2M_TAG_OL:
    case S2M_TAG_DL:
    case S2M_TAG_BLOCKQUOTE:
    case S2M_TAG_PRE:
    case S2M_TAG_TABLE:
    case S2M_TAG_FORM: return 8;
    case S2M_TAG_DIV:
    case S2M_TAG_CENTER: return 4;
    default: return 0;
    }
}

static int bottom_gap(int tag)
{
    switch (tag) {
    case S2M_TAG_H1: return 8;
    case S2M_TAG_H2: return 6;
    case S2M_TAG_H3: return 4;
    case S2M_TAG_P: return 8;
    case S2M_TAG_HR: return 8;
    case S2M_TAG_UL:
    case S2M_TAG_OL:
    case S2M_TAG_DL:
    case S2M_TAG_BLOCKQUOTE:
    case S2M_TAG_PRE:
    case S2M_TAG_TABLE:
    case S2M_TAG_FORM: return 6;
    default: return 0;
    }
}

static void layout_pre(B *b, S2M_Node *n)
{
    S2M_Node *c;
    for (c = n->first; c != NULL; c = c->next) {
        if (c->type == S2M_NODE_TEXT) {
            inline_text(b, c->text, &c->style, -1, 1);
        } else if (c->type == S2M_NODE_ELEM) {
            if (c->tag == S2M_TAG_BR) {
                flush_line(b);
            } else if (c->style.display_none) {
                continue;
            } else {
                inline_children(b, c, -1);
            }
        }
    }
    if (b->line_used)
        flush_line(b);
}

static void layout_list(B *b, S2M_Node *n)
{
    S2M_Node *c;
    int save_left = b->left, save_right = b->right;
    int ordered = n->tag == S2M_TAG_OL;
    int num = 1;
    const char *s = s2m_attr_cstr(n, "start");
    if (s != NULL) {
        int v = 0;
        while (*s >= '0' && *s <= '9') {
            v = v * 10 + (*s - '0');
            s++;
        }
        if (v > 0)
            num = v;
    }
    for (c = n->first; c != NULL; c = c->next) {
        char bullet[16];
        int blen = 0;
        if (c->type != S2M_NODE_ELEM || c->tag != S2M_TAG_LI)
            continue;
        flush_line(b);
        b->left = save_left;
        b->right = save_right;
        b->x = b->left;
        b->line_align = 0;
        b->line_start_run = b->L->nruns;
        if (ordered) {
            int v = num++;
            char tmp[12];
            int ti = 0;
            const char *va = s2m_attr_cstr(c, "value");
            if (va != NULL) {
                int x = 0;
                while (*va >= '0' && *va <= '9') {
                    x = x * 10 + (*va - '0');
                    va++;
                }
                if (x > 0)
                    v = x;
            }
            if (v >= 10) {
                tmp[ti++] = (char)('0' + (v / 10) % 10);
                tmp[ti++] = (char)('0' + v % 10);
            } else {
                tmp[ti++] = (char)('0' + v);
            }
            tmp[ti++] = '.';
            memcpy(bullet, tmp, (size_t)ti);
            blen = ti;
        } else {
            bullet[0] = '-';
            blen = 1;
        }
        emit_word(b, s2m_str_dup(b->doc->arena, bullet, blen),
                  &c->style, -1);
        b->left = save_left + (ordered ? (blen + 1) * S2M_CELL_W : 16);
        b->x = b->left;
        inline_children(b, c, -1);
        flush_line(b);
        b->y += 2;
        b->left = save_left;
        b->right = save_right;
    }
    b->left = save_left;
    b->right = save_right;
}

static void layout_row(B *b, S2M_Node *row, int save_left, int save_right)
{
    S2M_Node *cell;
    int ncols = 0, i = 0, y0, maxy, colw;
    for (cell = row->first; cell != NULL; cell = cell->next)
        if (cell->type == S2M_NODE_ELEM &&
            (cell->tag == S2M_TAG_TD || cell->tag == S2M_TAG_TH))
            ncols++;
    if (ncols == 0)
        return;
    flush_line(b);
    colw = (save_right - save_left) / ncols;
    if (colw < 32)
        colw = 32;
    y0 = b->y;
    maxy = y0;
    for (cell = row->first; cell != NULL; cell = cell->next) {
        if (cell->type != S2M_NODE_ELEM ||
            (cell->tag != S2M_TAG_TD && cell->tag != S2M_TAG_TH))
            continue;
        b->left = save_left + i * colw + 2;
        b->right = save_left + (i + 1) * colw - 2;
        if (b->right > save_right)
            b->right = save_right;
        b->x = b->left;
        b->y = y0;
        b->line_h = S2M_CELL_H;
        b->line_used = 0;
        b->line_align = 0;
        b->line_start_run = b->L->nruns;
        inline_children(b, cell, -1);
        flush_line(b);
        if (b->y > maxy)
            maxy = b->y;
        if (i > 0)
            add_rect(b, save_left + i * colw, y0, 1, maxy - y0, 0xD8D8D8, 0);
        i++;
    }
    b->y = maxy + 4;
    b->left = save_left;
    b->right = save_right;
    b->x = b->left;
    b->line_used = 0;
    b->line_start_run = b->L->nruns;
}

static void layout_table(B *b, S2M_Node *n)
{
    int save_left = b->left, save_right = b->right;
    S2M_Node *section;
    for (section = n->first; section != NULL; section = section->next) {
        if (section->type != S2M_NODE_ELEM)
            continue;
        if (section->tag == S2M_TAG_TR) {
            layout_row(b, section, save_left, save_right);
        } else if (section->tag == S2M_TAG_THEAD ||
                   section->tag == S2M_TAG_TBODY ||
                   section->tag == S2M_TAG_TFOOT) {
            S2M_Node *row;
            for (row = section->first; row != NULL; row = row->next)
                if (row->type == S2M_NODE_ELEM && row->tag == S2M_TAG_TR)
                    layout_row(b, row, save_left, save_right);
        }
    }
    b->left = save_left;
    b->right = save_right;
}

static void layout_block(B *b, S2M_Node *n)
{
    int save_left, save_right;
    if (n == NULL || n->style.display_none)
        return;
    flush_line(b);
    b->y += top_gap(n->tag);
    if (b->y > b->L->height)
        b->L->height = b->y;
    save_left = b->left;
    save_right = b->right;
    b->line_align = n->style.align;
    switch (n->tag) {
    case S2M_TAG_HR:
        add_rect(b, b->left, b->y + 3, b->right - b->left, 1, 0xB0B0B0, 0);
        b->y += 7;
        break;
    case S2M_TAG_UL:
    case S2M_TAG_OL:
        layout_list(b, n);
        break;
    case S2M_TAG_TABLE:
        layout_table(b, n);
        break;
    case S2M_TAG_PRE:
        layout_pre(b, n);
        break;
    case S2M_TAG_BLOCKQUOTE:
        b->left += 16;
        b->x = b->left;
        inline_children(b, n, -1);
        flush_line(b);
        b->left = save_left;
        break;
    default:
        b->x = b->left;
        inline_children(b, n, -1);
        flush_line(b);
        break;
    }
    b->left = save_left;
    b->right = save_right;
    b->line_align = 0;
    b->y += bottom_gap(n->tag);
    if (b->y > b->L->height)
        b->L->height = b->y;
}

static void build_links(S2M_Layout *L)
{
    int id, i;
    L->nlinks = 0;
    for (id = 0; id < L->nhrefs; ++id) {
        int open = 0, y = 0, x0 = 0, x1 = 0;
        for (i = 0; i <= L->nruns; ++i) {
            int match = i < L->nruns && L->runs[i].href == id;
            if (match) {
                int rx = L->runs[i].x;
                int rw = L->runs[i].w;
                if (!open || L->runs[i].y != y || rx > x1 + S2M_CELL_W) {
                    if (open && L->nlinks < S2M_MAX_LINKS) {
                        S2M_Link *lk = &L->links[L->nlinks++];
                        lk->x = (int16_t)x0;
                        lk->y = (int16_t)y;
                        lk->w = (uint16_t)(x1 - x0);
                        lk->h = S2M_CELL_H + 2;
                        lk->href = L->hrefs[id];
                    }
                    open = 1;
                    y = L->runs[i].y;
                    x0 = rx;
                    x1 = rx + rw;
                } else {
                    if (rx + rw > x1)
                        x1 = rx + rw;
                }
            } else if (open) {
                if (L->nlinks < S2M_MAX_LINKS) {
                    S2M_Link *lk = &L->links[L->nlinks++];
                    lk->x = (int16_t)x0;
                    lk->y = (int16_t)y;
                    lk->w = (uint16_t)(x1 - x0);
                    lk->h = S2M_CELL_H + 2;
                    lk->href = L->hrefs[id];
                }
                open = 0;
            }
        }
    }
    /* Sort by y then x for stable keyboard navigation. */
    for (i = 1; i < L->nlinks; ++i) {
        S2M_Link key = L->links[i];
        int j = i - 1;
        while (j >= 0 && (L->links[j].y > key.y ||
                          (L->links[j].y == key.y && L->links[j].x > key.x))) {
            L->links[j + 1] = L->links[j];
            j--;
        }
        L->links[j + 1] = key;
    }
}

void s2m_layout(S2M_Document *doc, S2M_Layout *L, int width)
{
    B b;
    memset(L, 0, sizeof(*L));
    L->width = width;
    L->height = 0;
    memset(&b, 0, sizeof(b));
    b.L = L;
    b.doc = doc;
    b.left = 8;
    b.right = width - 8;
    b.x = b.left;
    b.y = 4;
    b.line_h = S2M_CELL_H;
    b.line_start_run = 0;
    if (b.right <= b.left) {
        b.left = 0;
        b.right = width;
    }
    if (doc != NULL && doc->root != NULL)
        layout_block(&b, doc->root);
    flush_line(&b);
    L->height = b.y + 8;
    if (L->height < 16)
        L->height = 16;
    build_links(L);
}

int s2m_page_build(S2M_Arena *a, S2M_Document *doc, S2M_Layout *l,
                   const char *html, int len, const char *url, int width)
{
    if (s2m_html_parse(doc, a, html, len, url) != 0)
        return -1;
    s2m_css_apply(doc, width, NULL, NULL);
    s2m_layout(doc, l, width);
    return 0;
}
