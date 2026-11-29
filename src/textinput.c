#include "textinput.h"

#include <string.h>

static char s_clipboard[512];

static int sel_start(const S2M_TextInput *t)
{
    return t->cursor < t->anchor ? t->cursor : t->anchor;
}

static int sel_end(const S2M_TextInput *t)
{
    return t->cursor < t->anchor ? t->anchor : t->cursor;
}

void s2m_text_init(S2M_TextInput *t, const char *text)
{
    memset(t, 0, sizeof(*t));
    t->max_len = (int)sizeof(t->text) - 1;
    s2m_text_set(t, text != NULL ? text : "");
}

void s2m_text_set(S2M_TextInput *t, const char *text)
{
    int n = text != NULL ? (int)strlen(text) : 0;
    if (n > t->max_len)
        n = t->max_len;
    if (n > 0)
        memcpy(t->text, text, (size_t)n);
    t->text[n] = 0;
    t->len = n;
    t->cursor = n;
    t->anchor = n;
    t->scroll = 0;
}

static void delete_range(S2M_TextInput *t, int a, int b)
{
    if (a < 0)
        a = 0;
    if (b > t->len)
        b = t->len;
    if (a >= b)
        return;
    memmove(t->text + a, t->text + b, (size_t)(t->len - b + 1));
    t->len -= b - a;
    t->cursor = a;
    t->anchor = a;
}

static void insert_text(S2M_TextInput *t, const char *s)
{
    int n = (int)strlen(s);
    int a = sel_start(t), b = sel_end(t);
    int room = t->max_len - (t->len - (b - a));
    if (room <= 0)
        return;
    if (n > room)
        n = room;
    if (a != b)
        delete_range(t, a, b);
    memmove(t->text + a + n, t->text + a, (size_t)(t->len - a + 1));
    memcpy(t->text + a, s, (size_t)n);
    t->len += n;
    t->cursor = a + n;
    t->anchor = t->cursor;
}

static int word_left(const S2M_TextInput *t, int pos)
{
    while (pos > 0 && t->text[pos - 1] == ' ')
        pos--;
    while (pos > 0 && t->text[pos - 1] != ' ')
        pos--;
    return pos;
}

static int word_right(const S2M_TextInput *t, int pos)
{
    while (pos < t->len && t->text[pos] != ' ')
        pos++;
    while (pos < t->len && t->text[pos] == ' ')
        pos++;
    return pos;
}

int s2m_text_key(S2M_TextInput *t, S2M_Key key, int ch, int shift, int ctrl)
{
    int start, end;
    if (t == NULL)
        return S2M_TEXT_UNCHANGED;
    start = sel_start(t);
    end = sel_end(t);
    switch (key) {
    case S2M_KEY_CHAR:
        if (ctrl) {
            if (ch == 'a' || ch == 'A') {
                s2m_text_select_all(t);
                return S2M_TEXT_CHANGED;
            }
            if (ch == 'c' || ch == 'C') {
                int n = end - start;
                if (n > 0 && n < (int)sizeof(s_clipboard)) {
                    memcpy(s_clipboard, t->text + start, (size_t)n);
                    s_clipboard[n] = 0;
                }
                return S2M_TEXT_UNCHANGED;
            }
            if (ch == 'x' || ch == 'X') {
                int n = end - start;
                if (n > 0 && n < (int)sizeof(s_clipboard)) {
                    memcpy(s_clipboard, t->text + start, (size_t)n);
                    s_clipboard[n] = 0;
                    delete_range(t, start, end);
                }
                return S2M_TEXT_CHANGED;
            }
            if (ch == 'v' || ch == 'V') {
                insert_text(t, s_clipboard);
                return S2M_TEXT_CHANGED;
            }
            return S2M_TEXT_UNCHANGED;
        }
        if (ch < 32 || ch > 255)
            return S2M_TEXT_UNCHANGED;
        {
            char s[2];
            s[0] = (char)ch;
            s[1] = 0;
            insert_text(t, s);
        }
        return S2M_TEXT_CHANGED;
    case S2M_KEY_BACKSPACE:
        if (start != end) {
            delete_range(t, start, end);
        } else if (t->cursor > 0) {
            delete_range(t, t->cursor - 1, t->cursor);
        }
        return S2M_TEXT_CHANGED;
    case S2M_KEY_DELETE:
        if (start != end) {
            delete_range(t, start, end);
        } else if (t->cursor < t->len) {
            delete_range(t, t->cursor, t->cursor + 1);
        }
        return S2M_TEXT_CHANGED;
    case S2M_KEY_LEFT:
        if (ctrl) {
            t->cursor = word_left(t, t->cursor);
        } else if (start != end && !shift) {
            t->cursor = start;
        } else if (t->cursor > 0) {
            t->cursor--;
        }
        if (!shift)
            t->anchor = t->cursor;
        return S2M_TEXT_CHANGED;
    case S2M_KEY_RIGHT:
        if (ctrl) {
            t->cursor = word_right(t, t->cursor);
        } else if (start != end && !shift) {
            t->cursor = end;
        } else if (t->cursor < t->len) {
            t->cursor++;
        }
        if (!shift)
            t->anchor = t->cursor;
        return S2M_TEXT_CHANGED;
    case S2M_KEY_HOME:
        t->cursor = 0;
        if (!shift)
            t->anchor = 0;
        return S2M_TEXT_CHANGED;
    case S2M_KEY_END:
        t->cursor = t->len;
        if (!shift)
            t->anchor = t->len;
        return S2M_TEXT_CHANGED;
    case S2M_KEY_ENTER:
        return S2M_TEXT_SUBMIT;
    case S2M_KEY_ESC:
        return S2M_TEXT_CANCEL;
    case S2M_KEY_TAB:
        return S2M_TEXT_SUBMIT;
    default:
        break;
    }
    (void)ch;
    return S2M_TEXT_UNCHANGED;
}

void s2m_text_select_all(S2M_TextInput *t)
{
    t->anchor = 0;
    t->cursor = t->len;
}

void s2m_text_click(S2M_TextInput *t, int x, int field_w)
{
    int i, px = 0;
    int target = t->len;
    (void)field_w;
    x += t->scroll;
    for (i = 0; i < t->len; ++i) {
        int w = s2m_ui_char_width((unsigned char)t->text[i], 0);
        if (x < px + w / 2) {
            target = i;
            break;
        }
        px += w;
    }
    t->cursor = target;
    t->anchor = target;
}

static int prefix_width(const S2M_TextInput *t, int n)
{
    int i, w = 0;
    for (i = 0; i < n && i < t->len; ++i)
        w += s2m_ui_char_width((unsigned char)t->text[i], 0);
    return w;
}

void s2m_text_draw(uint32_t *fb, int fbw, int fbh, S2M_TextInput *t,
                   int x, int y, int field_w, uint32_t color, uint32_t sel_bg,
                   uint32_t caret_color, const char *placeholder)
{
    int start = sel_start(t), end = sel_end(t);
    int caret, i;
    int scroll = t->scroll;
    if (t->len == 0 && !t->focused) {
        s2m_ui_text(fb, fbw, fbh, x, y, placeholder != NULL ? placeholder : "",
                    color, 0, field_w);
        return;
    }
    caret = prefix_width(t, t->cursor) - scroll;
    if (caret > field_w - 3)
        scroll = prefix_width(t, t->cursor) - field_w + 3;
    if (caret < 0)
        scroll = prefix_width(t, t->cursor);
    if (scroll < 0)
        scroll = 0;
    if (start != end) {
        int x1 = prefix_width(t, start) - scroll;
        int x2 = prefix_width(t, end) - scroll;
        int a = x1 > x ? x1 : x;
        int b = x2 < x + field_w ? x2 : x + field_w;
        int yy;
        if (b > a)
            for (yy = y; yy < y + 16; ++yy) {
                int xx;
                for (xx = a; xx < b; ++xx)
                    if (xx >= 0 && yy >= 0 && xx < fbw && yy < fbh)
                        fb[yy * fbw + xx] = sel_bg;
            }
    }
    for (i = 0; i < t->len; ++i) {
        int px = x + prefix_width(t, i) - scroll;
        int cw = s2m_ui_char_width((unsigned char)t->text[i], 0);
        if (px + cw < x || px > x + field_w)
            continue;
        s2m_ui_glyph(fb, fbw, fbh, px, y, (unsigned char)t->text[i], color, 0);
    }
    if (t->focused && t->blink) {
        int cx = x + caret;
        int yy;
        if (cx >= x && cx <= x + field_w)
            for (yy = y; yy < y + 16; ++yy)
                if (cx >= 0 && yy >= 0 && cx < fbw && yy < fbh)
                    fb[yy * fbw + cx] = caret_color;
    }
    t->scroll = scroll;
}
