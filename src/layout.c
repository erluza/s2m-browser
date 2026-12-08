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
    int on_light;
    int force_dark;
    int cell_pad;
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
    if (s->line_height_set && s->line_height > 0)
        return s->line_height;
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
    r->on_light = (uint8_t)b->on_light;
    r->radius = 0;
    r->alpha = 0;
}

static void add_fill_rect(B *b, int x, int y, int w, int h, uint32_t color)
{
    int i;
    if (w <= 0 || h <= 0)
        return;
    add_rect(b, x, y, w, h, color, 2);
    i = b->L->nrects - 1;
    if (i >= 0)
        b->L->rects[i].on_light = (uint8_t)b->on_light;
}

static void add_fill_round(B *b, int x, int y, int w, int h, uint32_t color,
                           int radius, int alpha)
{
    add_fill_rect(b, x, y, w, h, color);
    if (b->L->nrects > 0) {
        S2M_Rect *r = &b->L->rects[b->L->nrects - 1];
        r->radius = (uint8_t)(radius < 0 ? 0 : radius > 64 ? 64 : radius);
        r->alpha = (uint8_t)(alpha < 0 ? 0 : alpha > 255 ? 255 : alpha);
        r->on_light = 1;
    }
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

static void add_link_rect(B *b, int x, int y, int w, int h, int href)
{
    S2M_Link *l;
    if (href < 0 || href >= b->L->nhrefs ||
        b->L->nlinks >= S2M_MAX_LINKS)
        return;
    l = &b->L->links[b->L->nlinks++];
    l->x = (int16_t)x;
    l->y = (int16_t)y;
    l->w = (uint16_t)(w > 0 ? w : 0);
    l->h = (uint16_t)(h > 0 ? h : 0);
    l->href = b->L->hrefs[href];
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

static int very_light(uint32_t c)
{
    int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    return (r + g + b) / 3 > 200;
}

static int add_run(B *b, S2M_Str text, const S2M_Style *st, int href)
{
    S2M_Run *r;
    if (b->L->nruns >= S2M_MAX_RUNS) {
        b->L->truncated = 1;
        return -1;
    }
    if (st->text_transform && text.len > 0 && text.p != NULL) {
        char *buf = (char *)s2m_arena_alloc(b->doc->arena, (size_t)text.len + 1);
        int i, word = 1;
        if (buf != NULL) {
            for (i = 0; i < text.len; ++i) {
                unsigned char c = (unsigned char)text.p[i];
                if (st->text_transform == 1) {
                    if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
                } else if (st->text_transform == 2) {
                    if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
                } else if (st->text_transform == 3) {
                    if (word && c >= 'a' && c <= 'z')
                        c = (unsigned char)(c - 32);
                    word = (c == ' ' || c == '\t' || c == '\n');
                }
                buf[i] = (char)c;
            }
            buf[text.len] = 0;
            text.p = buf;
        }
    }
    r = &b->L->runs[b->L->nruns++];
    r->text = text;
    r->x = (int16_t)b->x;
    r->y = (int16_t)b->y;
    r->w = (uint16_t)text_px(text, st->scale > 1 ? 2 : 1);
    r->color = st->color;
    if (b->force_dark && very_light(r->color))
        r->color = 0x202020;
    r->href = (int16_t)href;
    r->bold = st->bold;
    r->underline = st->underline || href >= 0;
    r->scale = (uint8_t)(st->scale > 1 ? 2 : 1);
    r->on_light = (uint8_t)(b->on_light || st->on_light);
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

static int node_is_block(S2M_Node *n);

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

static void add_field(B *b, S2M_Node *n, int type, int w, int h)
{
    S2M_FormField *f;
    S2M_FieldRect *fr;
    int idx;
    if (n == NULL || n->form_index <= 0 || b->L->nfields >= S2M_MAX_FIELDS)
        return;
    idx = n->form_index - 1;
    if (idx < 0 || idx >= b->doc->n_forms)
        return;
    f = &b->doc->forms[idx];
    if (w < 24) w = 24;
    if (h < 18) h = 18;
    if (w > b->right - b->left)
        w = b->right - b->left;
    if (b->line_used && b->x + w > b->right)
        flush_line(b);
    if (b->x + w > b->right)
        w = b->right - b->x;
    if (w < 24)
        return;
    fr = &b->L->fields[b->L->nfields++];
    fr->x = (int16_t)b->x;
    fr->y = (int16_t)b->y;
    fr->w = (uint16_t)w;
    fr->h = (uint16_t)h;
    fr->type = (uint8_t)type;
    fr->index = (uint8_t)idx;
    fr->checked = (uint8_t)f->checked;
    fr->text = s2m_str(f->value, (int)strlen(f->value));
    b->x += w + 4;
    if (h > b->line_h)
        b->line_h = h;
    b->line_used = 1;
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
    if (n->form_index > 0) {
        S2M_FormField *f = &b->doc->forms[n->form_index - 1];
        if (f->type == S2M_FIELD_CHECKBOX || f->type == S2M_FIELD_RADIO) {
            add_field(b, n, f->type, 16, 16);
            return;
        }
        if (f->type == S2M_FIELD_BUTTON) {
            int w = f->value[0] != 0 ? 16 + (int)strlen(f->value) * 8 : 80;
            add_field(b, n, f->type, w, 22);
            return;
        }
        add_field(b, n, f->type, f->size * 8 + 10, 22);
        return;
    }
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
    if (n->form_index > 0) {
        S2M_FormField *f = &b->doc->forms[n->form_index - 1];
        int w = f->value[0] != 0 ? (int)strlen(f->value) * 8 + 24 : 80;
        add_field(b, n, S2M_FIELD_SELECT, w, 22);
        return;
    }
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
    if (n->form_index > 0) {
        S2M_FormField *f = &b->doc->forms[n->form_index - 1];
        int w = f->cols * 8 + 10;
        int h = f->rows * 16 + 8;
        if (w > b->right - b->left)
            w = b->right - b->left;
        add_field(b, n, S2M_FIELD_TEXTAREA, w, h);
        return;
    }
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

static int attr_dim(S2M_Node *n, const char *name, int *out)
{
    const char *v = s2m_attr_cstr(n, name);
    int val = 0, any = 0;
    if (v == NULL)
        return 0;
    while (*v >= '0' && *v <= '9') {
        val = val * 10 + (*v - '0');
        v++;
        any = 1;
    }
    if (!any || val <= 0)
        return 0;
    *out = val;
    return 1;
}

static void layout_img(B *b, S2M_Node *n, int href)
{
    const char *alt;
    if (n->img_pixels != NULL && n->img_w > 0 && n->img_h > 0) {
        int maxw = b->right - b->left;
        int dw = n->img_w, dh = n->img_h;
        int aw = 0, ah = 0;
        int has_w = attr_dim(n, "width", &aw);
        int has_h = attr_dim(n, "height", &ah);
        if (has_w && has_h) {
            dw = aw;
            dh = ah;
        } else if (has_w) {
            dw = aw;
            dh = n->img_h * aw / n->img_w;
        } else if (has_h) {
            dh = ah;
            dw = n->img_w * ah / n->img_h;
        }
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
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
        {
            int ix = (!b->line_used && b->line_align == 1)
                         ? b->left + (b->right - b->left - dw) / 2
                         : b->x;
            add_image(b, ix, b->y, dw, dh, n->img_pixels, n->img_w,
                      n->img_h);
            if (b->L->nimages > 0) {
                S2M_Image *im = &b->L->images[b->L->nimages - 1];
                im->radius = (uint8_t)(n->style.radius > 0 ? n->style.radius : 0);
                im->invert = n->style.filter_invert;
                im->gray = n->style.filter_gray;
                im->opacity = n->style.opacity ? n->style.opacity : 255;
            }
            add_link_rect(b, ix, b->y, dw, dh, href);
        }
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
    if (alt == NULL || *alt == 0)
        return;  /* missing icon/decoration: do not print "[img]" noise */
    st.color = 0x666666;
    buf[o++] = '[';
    while (*alt && o < (int)sizeof(buf) - 3)
        buf[o++] = *alt++;
    buf[o++] = ']';
    emit_word(b, s2m_str_dup(b->doc->arena, buf, o), &st, href);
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
        layout_img(b, n, href);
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
        if (n->form_index > 0) {
            S2M_FormField *f = &b->doc->forms[n->form_index - 1];
            int w = f->value[0] != 0 ? 16 + (int)strlen(f->value) * 8 : 80;
            add_field(b, n, S2M_FIELD_BUTTON, w, 22);
            return;
        }
        char buf[128];
        int o = 0;
        S2M_Node *c;
        st.color = 0x303030;
        for (c = n->first; c != NULL; c = c->next)
            if (c->type == S2M_NODE_TEXT)
                for (int k = 0; k < c->text.len && o < (int)sizeof(buf) - 2; ++k)
                    buf[o++] = c->text.p[k];
        if (o == 0)
            return;  /* icon-only button */
        {
            char out[132];
            int j = 0;
            out[j++] = '[';
            for (int k = 0; k < o; ++k) out[j++] = buf[k];
            out[j++] = ']';
            emit_word(b, s2m_str_dup(b->doc->arena, out, j), &st, -1);
        }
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
            if (c->style.display_none || c->style.position >= 2)
                continue;
            if (node_is_block(c)) {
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
        if (ordered && !n->style.list_none) {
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
        b->left = save_left + i * colw + b->cell_pad;
        b->right = save_left + (i + 1) * colw - b->cell_pad;
        if (b->right > save_right)
            b->right = save_right;
        b->x = b->left;
        b->y = y0 + b->cell_pad;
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
    b->y = maxy + b->cell_pad;
    b->left = save_left;
    b->right = save_right;
    b->x = b->left;
    b->line_used = 0;
    b->line_start_run = b->L->nruns;
}

static int attr_int_node(S2M_Node *n, const char *name, int def)
{
    const char *v = s2m_attr_cstr(n, name);
    int x = 0, any = 0;
    if (v == NULL)
        return def;
    while (*v >= '0' && *v <= '9') {
        x = x * 10 + (*v - '0');
        v++;
        any = 1;
    }
        return any ? x : def;
}

static int is_light_color(uint32_t c)
{
    int r = (int)((c >> 16) & 0xFF);
    int g = (int)((c >> 8) & 0xFF);
    int b = (int)(c & 0xFF);
    return (r * 299 + g * 587 + b * 114) / 1000 > 160;
}

static void layout_table(B *b, S2M_Node *n)
{
    int save_left = b->left, save_right = b->right;
    int avail = save_right - save_left;
    int tw = avail, pad, spacing, border, old_light, old_pad;
    int table_left = save_left;
    int y0 = b->y;
    S2M_Node *section;
    const char *w = s2m_attr_cstr(n, "width");
    if (w != NULL) {
        int pct = 0, px = 0, any = 0;
        while (*w >= '0' && *w <= '9') {
            px = px * 10 + (*w - '0');
            w++;
            any = 1;
        }
        if (any && *w == '%') {
            pct = px;
            if (pct < 20) pct = 20;
            if (pct > 100) pct = 100;
            tw = avail * pct / 100;
        } else if (any) {
            tw = px;
        }
    }
    if (tw > avail) tw = avail;
    if (tw < 32) tw = avail;
    if (n->style.align == 1)
        table_left = save_left + (avail - tw) / 2;
    pad = attr_int_node(n, "cellpadding", 2);
    spacing = attr_int_node(n, "cellspacing", 2);
    border = attr_int_node(n, "border", 0);
    if (pad < 0) pad = 0;
    if (pad > 24) pad = 24;
    if (spacing < 0) spacing = 0;
    if (spacing > 24) spacing = 24;
    old_light = b->on_light;
    old_pad = b->cell_pad;
    if (n->style.bg_set && is_light_color(n->style.bg))
        b->on_light = 1;
    b->cell_pad = pad;
    b->left = table_left + spacing;
    b->right = table_left + tw - spacing;
    b->x = b->left;
    b->y = y0 + spacing;

    for (section = n->first; section != NULL; section = section->next) {
        if (section->type != S2M_NODE_ELEM)
            continue;
        if (section->tag == S2M_TAG_TR) {
            int row_end = b->y;
            layout_row(b, section, b->left, b->right);
            if (border > 0)
                add_rect(b, table_left, row_end + b->cell_pad + spacing / 2,
                         tw, 1, 0xA0A0A0, 0);
            b->y += spacing;
            b->x = b->left;
        } else if (section->tag == S2M_TAG_THEAD ||
                   section->tag == S2M_TAG_TBODY ||
                   section->tag == S2M_TAG_TFOOT) {
            S2M_Node *row;
            for (row = section->first; row != NULL; row = row->next) {
                if (row->type == S2M_NODE_ELEM && row->tag == S2M_TAG_TR) {
                    int row_end = b->y;
                    layout_row(b, row, b->left, b->right);
                    if (border > 0)
                        add_rect(b, table_left,
                                 row_end + b->cell_pad + spacing / 2,
                                 tw, 1, 0xA0A0A0, 0);
                    b->y += spacing;
                    b->x = b->left;
                }
            }
        }
    }
    if (n->style.bg_set)
        add_fill_rect(b, table_left, y0, tw, b->y - y0, n->style.bg);
    if (border > 0)
        add_rect(b, table_left, y0, tw, b->y - y0, 0x808080, 1);
    b->on_light = old_light;
    b->cell_pad = old_pad;
    b->left = save_left;
    b->right = save_right;
    b->x = b->left;
}

static int name_is(S2M_Str name, const char *s)
{
    size_t n = strlen(s);
    if (name.p == NULL || (size_t)name.len != n)
        return 0;
    return strncasecmp(name.p, s, n) == 0;
}

static int node_is_block(S2M_Node *n)
{
    static const char *semantic[] = {
        "header", "nav", "main", "section", "article", "aside", "footer",
        "figure", "figcaption", "hgroup", "address", "details", "summary",
        "fieldset", "legend", "html", "body"
    };
    size_t i;
    if (n == NULL || n->type != S2M_NODE_ELEM)
        return 0;
    if (n->style.display_block)
        return 1;
    if (s2m_tag_is_block((int)n->tag))
        return 1;
    if (n->tag == S2M_TAG_UNKNOWN) {
        for (i = 0; i < sizeof(semantic) / sizeof(semantic[0]); ++i)
            if (name_is(n->name, semantic[i]))
                return 1;
    }
    return 0;
}

static int node_top_gap(S2M_Node *n)
{
    int g = top_gap(n->tag);
    if (n->style.margin_t_set)
        return n->style.margin_t;
    if (g == 0 && node_is_block(n))
        return 6;
    return g;
}

static int node_bottom_gap(S2M_Node *n)
{
    int g = bottom_gap(n->tag);
    if (n->style.margin_b_set)
        return n->style.margin_b;
    if (g == 0 && node_is_block(n))
        return 6;
    return g;
}

static int flex_children(S2M_Node *n, S2M_Node **kids, int cap)
{
    int count = 0;
    S2M_Node *c;
    for (c = n->first; c != NULL; c = c->next) {
        if (c->type != S2M_NODE_ELEM || c->style.display_none)
            continue;
        if (c->style.position >= 2)
            continue;
        if (!node_is_block(c))
            return -1;
        if (count < cap)
            kids[count] = c;
        count++;
        if (count > cap)
            return -1;
    }
    return count;
}

static int child_width(S2M_Node *c, int avail, int *is_auto)
{
    if (c->style.width_set && c->style.width > 0) {
        *is_auto = 0;
        if (c->style.width_is_pct)
            return avail * c->style.width / 100;
        return c->style.width;
    }
    *is_auto = 1;
    return 0;
}

static int layout_flex_row(B *b, S2M_Node *n)
{
    S2M_Node *kids[8];
    int count = flex_children(n, kids, 8);
    int avail, gap, cols, i, y;
    if (count < 2)
        return 0;
    avail = b->right - b->left;
    if (avail < 240)
        return 0;
    gap = n->style.gap_set ? n->style.gap : 8;
    if (gap > 32) gap = 32;
    cols = n->style.grid_cols > 0 ? n->style.grid_cols : count;
    if (cols > count) cols = count;
    if (cols > 4) cols = 4;
    if (cols < 1) cols = 1;

    y = b->y;
    i = 0;
    while (i < count) {
        int row_n = count - i < cols ? count - i : cols;
        int widths[8];
        int fixed = 0, autos = 0, remaining, x, total;
        int justify = n->style.justify;
        int gap_extra = 0;
        int j;
        if (row_n > 1 && (avail - gap * (row_n - 1)) / row_n < 64) {
            row_n = 1;
        }
        for (j = 0; j < row_n; ++j) {
            int is_auto = 0;
            widths[j] = child_width(kids[i + j], avail, &is_auto);
            if (is_auto) autos++;
            else fixed += widths[j];
        }
        remaining = avail - fixed - gap * (row_n - 1);
        if (remaining < 0) remaining = 0;
        for (j = 0; j < row_n; ++j)
            if (widths[j] == 0 && autos > 0)
                widths[j] = remaining / autos;
        total = 0;
        for (j = 0; j < row_n; ++j) total += widths[j];
        total += gap * (row_n - 1);
        x = b->left;
        if (justify == 1) x += (avail - total) / 2;
        else if (justify == 2) x += avail - total;
        else if (justify == 3 && row_n > 1)
            gap_extra = (avail - total) / (row_n - 1);
        {
            int row_start = y, row_end = y;
            for (j = 0; j < row_n; ++j) {
                b->left = x;
                b->right = x + widths[j];
                b->x = b->left;
                b->line_used = 0;
                b->line_h = S2M_CELL_H;
                b->line_start_run = b->L->nruns;
                b->line_align = 0;
                b->y = row_start;
                layout_block(b, kids[i + j]);
                if (b->y > row_end) row_end = b->y;
                x += widths[j] + gap + gap_extra;
            }
            y = row_end + gap;
        }
        i += row_n;
    }
    b->y = y - gap;
    b->x = b->left;
    if (b->y > b->L->height)
        b->L->height = b->y;
    return 1;
}

static void layout_absolute_children(B *b, S2M_Node *n, int left, int top,
                                     int right, int bottom)
{
    S2M_Node *c;
    for (c = n->first; c != NULL; c = c->next) {
        int x, y, w, save_left, save_right, save_y;
        if (c->type != S2M_NODE_ELEM || c->style.display_none ||
            c->style.position < 2)
            continue;
        w = c->style.width_set
                ? (c->style.width_is_pct ? (right - left) * c->style.width / 100
                                         : c->style.width)
                : (right - left);
        if (w < 8) w = right - left;
        x = left + (c->style.pos_l_set ? c->style.pos_l : 0);
        if (c->style.pos_r_set && !c->style.pos_l_set)
            x = right - c->style.pos_r - w;
        y = top + (c->style.pos_t_set ? c->style.pos_t : 0);
        if (c->style.pos_b_set && !c->style.pos_t_set)
            y = bottom - c->style.pos_b;
        if (c->style.position == 3) {
            x = (c->style.pos_l_set ? c->style.pos_l : x - left);
            y = (c->style.pos_t_set ? c->style.pos_t : y - top);
        }
        if (x < -2000) x = -2000;
        if (y < -2000) y = -2000;
        save_left = b->left;
        save_right = b->right;
        save_y = b->y;
        b->left = x;
        b->right = x + w;
        b->x = x;
        b->y = y;
        b->line_used = 0;
        b->line_h = S2M_CELL_H;
        b->line_start_run = b->L->nruns;
        layout_block(b, c);
        b->left = save_left;
        b->right = save_right;
        b->y = save_y;
    }
}

static void layout_block(B *b, S2M_Node *n)
{
    int save_left, save_right;
    int indent_l, indent_r;
    int y0, bg_idx = -1, bg_x = 0, bg_w = 0, old_dark, shadow_idx = -1;
    int cl, cr;
    if (n == NULL || n->style.display_none)
        return;
    flush_line(b);
    b->y += node_top_gap(n);
    y0 = b->y;
    if (n->style.border_t_set) {
        add_fill_rect(b, b->left, b->y, b->right - b->left,
                      n->style.border_t, n->style.border_t_color);
        b->y += n->style.border_t;
    }
    old_dark = b->force_dark;
    shadow_idx = -1;
    if (n->style.bg_set) {
        bg_x = b->left;
        bg_w = b->right - b->left;
        if (n->style.shadow_set) {
            int grow = n->style.shadow_blur / 2;
            int sa = n->style.opacity ? n->style.opacity : 90;
            add_fill_round(b, bg_x + n->style.shadow_dx - grow,
                           b->y + n->style.shadow_dy - grow,
                           bg_w + 2 * grow, 1,
                           n->style.shadow_color,
                           n->style.radius + grow, sa);
            shadow_idx = b->L->nrects - 1;
        }
        add_fill_round(b, bg_x, b->y, bg_w, 1, n->style.bg,
                       n->style.radius, 0);
        bg_idx = b->L->nrects - 1;
        if (is_light_color(n->style.bg))
            b->force_dark = 1;
    }
    if (n->style.pad_t_set)
        b->y += n->style.pad_t;
    if (b->y > b->L->height)
        b->L->height = b->y;
    save_left = b->left;
    save_right = b->right;

    indent_l = (n->style.margin_l_set ? n->style.margin_l : 0) +
               (n->style.pad_l_set ? n->style.pad_l : 0);
    indent_r = (n->style.margin_r_set ? n->style.margin_r : 0) +
               (n->style.pad_r_set ? n->style.pad_r : 0);
    if (indent_l > 0)
        b->left += indent_l;
    if (indent_r > 0)
        b->right -= indent_r;
    if (b->right <= b->left) {
        b->left = save_left;
        b->right = save_right;
    }
    if (n->style.max_width_set && n->style.max_width > 0) {
        int avail = b->right - b->left;
        if (avail > n->style.max_width) {
            int extra = avail - n->style.max_width;
            if (n->style.margin_l_auto || n->style.margin_r_auto)
                b->left += extra / 2;
            b->right = b->left + n->style.max_width;
        }
    }
    if (n->style.width_set) {
        int avail = b->right - b->left;
        int w = n->style.width_is_pct ? avail * n->style.width / 100
                                      : n->style.width;
        if (w > 0 && w < avail)
            b->right = b->left + w;
    }
    cl = b->left;
    cr = b->right;

    b->line_align = n->style.align;
    if (n->tag == S2M_TAG_FORM)
        b->line_align = 0;
    if (n->style.is_flex && n->tag != S2M_TAG_TABLE &&
        layout_flex_row(b, n)) {
        /* Children were laid out side by side. */
    } else {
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
    }
    layout_absolute_children(b, n, cl, y0, cr, b->y);
    b->left = save_left;
    b->right = save_right;
    b->line_align = 0;
    if (n->style.pad_b_set)
        b->y += n->style.pad_b;
    if (bg_idx >= 0 && bg_idx < b->L->nrects) {
        int top = y0 + (n->style.border_t_set ? n->style.border_t : 0);
        if (b->y > top)
            b->L->rects[bg_idx].h = (uint16_t)(b->y - top);
        if (shadow_idx >= 0 && shadow_idx < b->L->nrects) {
            int grow = n->style.shadow_blur / 2;
            b->L->rects[shadow_idx].h =
                (uint16_t)(b->y - top + 2 * grow);
        }
    }
    if (n->style.border_b_set) {
        add_fill_rect(b, bg_x ? bg_x : b->left, b->y,
                      bg_w > 0 ? bg_w : b->right - b->left,
                      n->style.border_b, n->style.border_b_color);
        b->y += n->style.border_b;
    }
    b->y += node_bottom_gap(n);
    b->force_dark = old_dark;
    if (b->y > b->L->height)
        b->L->height = b->y;
}

static void form_copy_text(S2M_Node *n, char *dst, int cap, int *used)
{
    S2M_Node *c;
    if (n == NULL)
        return;
    if (n->type == S2M_NODE_TEXT) {
        int room = cap - 1 - *used;
        int take = n->text.len < room ? n->text.len : room;
        if (take > 0) {
            memcpy(dst + *used, n->text.p, (size_t)take);
            *used += take;
            dst[*used] = 0;
        }
        return;
    }
    for (c = n->first; c != NULL; c = c->next)
        form_copy_text(c, dst, cap, used);
}

static int form_attr_int(S2M_Node *n, const char *name, int def)
{
    const char *v = s2m_attr_cstr(n, name);
    int x = 0, any = 0;
    if (v == NULL)
        return def;
    while (*v >= '0' && *v <= '9') {
        x = x * 10 + (*v - '0');
        v++;
        any = 1;
    }
    return any ? x : def;
}

static void copy_cstr(char *dst, size_t cap, const char *src)
{
    size_t n = src != NULL ? strlen(src) : 0;
    if (n >= cap)
        n = cap - 1;
    if (n > 0)
        memcpy(dst, src, n);
    dst[n] = 0;
}

static void collect_form_node(S2M_Document *doc, S2M_Node *n)
{
    S2M_FormField *f;
    const char *v;
    const char *type;
    int idx;
    if (n == NULL || n->type != S2M_NODE_ELEM || doc->n_forms >= S2M_MAX_FIELDS)
        return;
    if (n->tag != S2M_TAG_INPUT && n->tag != S2M_TAG_TEXTAREA &&
        n->tag != S2M_TAG_BUTTON && n->tag != S2M_TAG_SELECT)
        return;
    f = &doc->forms[doc->n_forms];
    memset(f, 0, sizeof(*f));
    f->node = n;
    v = s2m_attr_cstr(n, "name");
    if (v != NULL)
        snprintf(f->name, sizeof(f->name), "%s", v);
    if (n->tag == S2M_TAG_INPUT) {
        type = s2m_attr_cstr(n, "type");
        if (type != NULL && strcasecmp(type, "hidden") == 0)
            return;
        if (type == NULL || strcasecmp(type, "text") == 0)
            f->type = S2M_FIELD_TEXT;
        else if (strcasecmp(type, "password") == 0)
            f->type = S2M_FIELD_PASSWORD;
        else if (strcasecmp(type, "checkbox") == 0)
            f->type = S2M_FIELD_CHECKBOX;
        else if (strcasecmp(type, "radio") == 0)
            f->type = S2M_FIELD_RADIO;
        else if (strcasecmp(type, "submit") == 0 ||
                 strcasecmp(type, "button") == 0 ||
                 strcasecmp(type, "reset") == 0 ||
                 strcasecmp(type, "image") == 0)
            f->type = S2M_FIELD_BUTTON;
        else
            f->type = S2M_FIELD_TEXT;
        f->size = form_attr_int(n, "size", 20);
        if (f->size < 4) f->size = 4;
        if (f->size > 80) f->size = 80;
        f->checked = s2m_attr(n, "checked") != NULL;
        if (f->type == S2M_FIELD_BUTTON) {
            if (type != NULL && strcasecmp(type, "reset") == 0)
                f->button_type = 1;
            else if (type != NULL && strcasecmp(type, "button") == 0)
                f->button_type = 2;
            v = s2m_attr_cstr(n, "value");
            if (v == NULL)
                v = f->button_type == 1 ? "Reset" : "Submit";
            snprintf(f->value, sizeof(f->value), "%s", v);
        } else if (f->type == S2M_FIELD_CHECKBOX || f->type == S2M_FIELD_RADIO) {
            v = s2m_attr_cstr(n, "value");
            snprintf(f->initial, sizeof(f->initial), "%s",
                     v != NULL ? v : "1");
            if (f->checked)
                copy_cstr(f->value, sizeof(f->value), f->initial);
        } else {
            v = s2m_attr_cstr(n, "value");
            if (v != NULL)
                snprintf(f->value, sizeof(f->value), "%s", v);
        }
    } else if (n->tag == S2M_TAG_TEXTAREA) {
        int used = 0;
        f->type = S2M_FIELD_TEXTAREA;
        f->rows = form_attr_int(n, "rows", 3);
        f->cols = form_attr_int(n, "cols", 40);
        if (f->rows < 1) f->rows = 1;
        if (f->rows > 8) f->rows = 8;
        if (f->cols < 8) f->cols = 8;
        if (f->cols > 80) f->cols = 80;
        form_copy_text(n, f->value, (int)sizeof(f->value), &used);
    } else if (n->tag == S2M_TAG_BUTTON) {
        int used = 0;
        f->type = S2M_FIELD_BUTTON;
        type = s2m_attr_cstr(n, "type");
        if (type != NULL && strcasecmp(type, "reset") == 0)
            f->button_type = 1;
        else if (type != NULL && strcasecmp(type, "button") == 0)
            f->button_type = 2;
        form_copy_text(n, f->value, (int)sizeof(f->value), &used);
        if (used == 0) {
            const char *label = s2m_attr_cstr(n, "aria-label");
            if (label == NULL || *label == 0)
                label = s2m_attr_cstr(n, "title");
            if (label != NULL && *label != 0) {
                snprintf(f->value, sizeof(f->value), "%s", label);
                used = 1;
            }
        }
        if (used == 0)
            return;  /* icon-only button: no accessible name, skip it */
    } else {
        S2M_Node *c;
        f->type = S2M_FIELD_SELECT;
        f->option_count = 0;
        f->option_index = 0;
        for (c = n->first; c != NULL; c = c->next) {
            char opt[64];
            int used = 0;
            if (c->type != S2M_NODE_ELEM || c->tag != S2M_TAG_OPTION)
                continue;
            if (f->option_count >= S2M_MAX_SELECT_OPTIONS)
                break;
            opt[0] = 0;
            v = s2m_attr_cstr(c, "value");
            if (v != NULL)
                snprintf(opt, sizeof(opt), "%s", v);
            else
                form_copy_text(c, opt, (int)sizeof(opt), &used);
            snprintf(f->options[f->option_count],
                     sizeof(f->options[f->option_count]), "%s", opt);
            if (s2m_attr(c, "selected") != NULL)
                f->option_index = f->option_count;
            f->option_count++;
        }
        if (f->option_count > 0) {
            const char *sel = f->options[f->option_index];
            size_t slen = strlen(sel);
            if (slen >= sizeof(f->value))
                slen = sizeof(f->value) - 1;
            memcpy(f->value, sel, slen);
            f->value[slen] = 0;
        }
    }
    f->initial_checked = f->checked;
    if (f->type == S2M_FIELD_SELECT) {
        f->initial_option_index = f->option_index;
        copy_cstr(f->initial, sizeof(f->initial), f->value);
    } else if (f->type == S2M_FIELD_TEXT || f->type == S2M_FIELD_PASSWORD ||
               f->type == S2M_FIELD_TEXTAREA) {
        copy_cstr(f->initial, sizeof(f->initial), f->value);
    }
    idx = doc->n_forms;
    doc->n_forms++;
    n->form_index = idx + 1;
}

static void collect_forms_walk(S2M_Document *doc, S2M_Node *n)
{
    S2M_Node *c;
    if (n == NULL)
        return;
    if (n->type == S2M_NODE_ELEM)
        collect_form_node(doc, n);
    for (c = n->first; c != NULL; c = c->next)
        collect_forms_walk(doc, c);
}

void s2m_collect_forms(S2M_Document *doc)
{
    if (doc == NULL)
        return;
    doc->n_forms = 0;
    collect_forms_walk(doc, doc->root);
}

static void build_links(S2M_Layout *L)
{
    int id, i;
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
    L->active_field = -1;
    L->bg_pixels = doc != NULL ? doc->bg_pixels : NULL;
    L->bg_w = doc != NULL ? doc->bg_w : 0;
    L->bg_h = doc != NULL ? doc->bg_h : 0;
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
