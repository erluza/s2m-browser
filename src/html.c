#include "s2m.h"

#include <string.h>
#include <strings.h>
#include "emoji.h"

/* ------------------------------------------------------------- tag table */

static const struct {
    const char *name;
    uint16_t tag;
} k_tags[] = {
    {"html", S2M_TAG_HTML}, {"head", S2M_TAG_HEAD}, {"body", S2M_TAG_BODY},
    {"title", S2M_TAG_TITLE}, {"meta", S2M_TAG_META}, {"link", S2M_TAG_LINK},
    {"base", S2M_TAG_BASE}, {"script", S2M_TAG_SCRIPT}, {"style", S2M_TAG_STYLE},
    {"noscript", S2M_TAG_NOSCRIPT}, {"p", S2M_TAG_P}, {"br", S2M_TAG_BR},
    {"hr", S2M_TAG_HR}, {"div", S2M_TAG_DIV}, {"span", S2M_TAG_SPAN},
    {"a", S2M_TAG_A}, {"img", S2M_TAG_IMG}, {"h1", S2M_TAG_H1},
    {"h2", S2M_TAG_H2}, {"h3", S2M_TAG_H3}, {"h4", S2M_TAG_H4},
    {"h5", S2M_TAG_H5}, {"h6", S2M_TAG_H6}, {"b", S2M_TAG_B},
    {"strong", S2M_TAG_STRONG}, {"i", S2M_TAG_I}, {"em", S2M_TAG_EM},
    {"u", S2M_TAG_U}, {"s", S2M_TAG_S}, {"small", S2M_TAG_SMALL},
    {"big", S2M_TAG_BIG}, {"font", S2M_TAG_FONT}, {"center", S2M_TAG_CENTER},
    {"ul", S2M_TAG_UL}, {"ol", S2M_TAG_OL}, {"li", S2M_TAG_LI},
    {"dl", S2M_TAG_DL}, {"dt", S2M_TAG_DT}, {"dd", S2M_TAG_DD},
    {"blockquote", S2M_TAG_BLOCKQUOTE}, {"pre", S2M_TAG_PRE},
    {"code", S2M_TAG_CODE}, {"tt", S2M_TAG_TT}, {"table", S2M_TAG_TABLE},
    {"thead", S2M_TAG_THEAD}, {"tbody", S2M_TAG_TBODY},
    {"tfoot", S2M_TAG_TFOOT}, {"tr", S2M_TAG_TR}, {"td", S2M_TAG_TD},
    {"th", S2M_TAG_TH}, {"caption", S2M_TAG_CAPTION}, {"form", S2M_TAG_FORM},
    {"input", S2M_TAG_INPUT}, {"button", S2M_TAG_BUTTON},
    {"select", S2M_TAG_SELECT}, {"option", S2M_TAG_OPTION},
    {"textarea", S2M_TAG_TEXTAREA}, {"label", S2M_TAG_LABEL},
    {"iframe", S2M_TAG_IFRAME}, {"object", S2M_TAG_OBJECT},
    {"embed", S2M_TAG_EMBED}, {"svg", S2M_TAG_SVG},
    {"canvas", S2M_TAG_CANVAS}, {"video", S2M_TAG_VIDEO},
    {"audio", S2M_TAG_AUDIO},
};

static uint16_t tag_id(const char *name)
{
    size_t i;
    for (i = 0; i < sizeof(k_tags) / sizeof(k_tags[0]); ++i)
        if (strcmp(k_tags[i].name, name) == 0)
            return k_tags[i].tag;
    return S2M_TAG_UNKNOWN;
}

uint16_t s2m_tag_from_name(const char *name, int len)
{
    char tmp[32];
    int i;
    if (len <= 0 || len >= (int)sizeof(tmp))
        return S2M_TAG_UNKNOWN;
    for (i = 0; i < len; ++i) {
        char c = name[i];
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        tmp[i] = c;
    }
    tmp[len] = 0;
    return tag_id(tmp);
}

const char *s2m_tag_name(uint16_t tag)
{
    size_t i;
    for (i = 0; i < sizeof(k_tags) / sizeof(k_tags[0]); ++i)
        if (k_tags[i].tag == tag)
            return k_tags[i].name;
    return "unknown";
}

static int tag_is_void(int tag)
{
    switch (tag) {
    case S2M_TAG_BR:
    case S2M_TAG_HR:
    case S2M_TAG_IMG:
    case S2M_TAG_INPUT:
    case S2M_TAG_META:
    case S2M_TAG_LINK:
    case S2M_TAG_BASE:
    case S2M_TAG_EMBED:
        return 1;
    default:
        return 0;
    }
}

int s2m_tag_is_block(int tag)
{
    switch (tag) {
    case S2M_TAG_HTML:
    case S2M_TAG_BODY:
    case S2M_TAG_P:
    case S2M_TAG_HR:
    case S2M_TAG_DIV:
    case S2M_TAG_H1:
    case S2M_TAG_H2:
    case S2M_TAG_H3:
    case S2M_TAG_H4:
    case S2M_TAG_H5:
    case S2M_TAG_H6:
    case S2M_TAG_CENTER:
    case S2M_TAG_UL:
    case S2M_TAG_OL:
    case S2M_TAG_LI:
    case S2M_TAG_DL:
    case S2M_TAG_DT:
    case S2M_TAG_DD:
    case S2M_TAG_BLOCKQUOTE:
    case S2M_TAG_PRE:
    case S2M_TAG_TABLE:
    case S2M_TAG_THEAD:
    case S2M_TAG_TBODY:
    case S2M_TAG_TFOOT:
    case S2M_TAG_TR:
    case S2M_TAG_CAPTION:
    case S2M_TAG_FORM:
        return 1;
    default:
        return 0;
    }
}

/* ------------------------------------------------------------------ parser */

typedef struct {
    S2M_Arena *a;
    S2M_Document *doc;
    const char *s;
    int len;
    int pos;
    S2M_Node *cur;
    int skip;          /* 1 script, 2 style */
    int in_title;
    char title[512];
    int title_len;
} P;

static S2M_Node *node_new(P *p, S2M_NodeType type, uint16_t tag)
{
    S2M_Node *n;
    if (p->doc->nodes >= 20000) {
        p->doc->oom = 1;
        p->pos = p->len;
        return NULL;
    }
    n = (S2M_Node *)s2m_arena_alloc(p->a, sizeof(S2M_Node));
    if (n == NULL) {
        p->doc->oom = 1;
        p->pos = p->len;
        return NULL;
    }
    n->type = type;
    n->tag = tag;
    n->css_priv = NULL;
    n->css_node_data = NULL;
    if (p->cur != NULL) {
        n->parent = p->cur;
        n->prev = p->cur->last;
        n->style = p->cur->style;
        if (p->cur->last != NULL)
            p->cur->last->next = n;
        else
            p->cur->first = n;
        p->cur->last = n;
    }
    p->doc->nodes++;
    return n;
}

static void node_push(P *p, S2M_Node *n)
{
    if (n != NULL)
        p->cur = n;
}

static int find_ci(const char *s, int from, int len, const char *needle)
{
    int nl = (int)strlen(needle);
    int i;
    for (i = from; i + nl <= len; ++i) {
        int k, ok = 1;
        for (k = 0; k < nl; ++k) {
            char a = s[i + k], b = needle[k];
            if (a >= 'A' && a <= 'Z')
                a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z')
                b = (char)(b - 'A' + 'a');
            if (a != b) {
                ok = 0;
                break;
            }
        }
        if (ok)
            return i;
    }
    return -1;
}

/* Entity decoding. Source is already Latin-1. */
static int entity_byte(const char *name, int n)
{
    struct Ent { const char *n; int c; };
    static const struct Ent ents[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''},
        {"nbsp", 0xA0}, {"iexcl", 0xA1}, {"cent", 0xA2}, {"pound", 0xA3},
        {"curren", 0xA4}, {"yen", 0xA5}, {"brvbar", 0xA6}, {"sect", 0xA7},
        {"uml", 0xA8}, {"copy", 0xA9}, {"ordf", 0xAA}, {"laquo", 0xAB},
        {"not", 0xAC}, {"shy", 0xAD}, {"reg", 0xAE}, {"macr", 0xAF},
        {"deg", 0xB0}, {"plusmn", 0xB1}, {"sup2", 0xB2}, {"sup3", 0xB3},
        {"acute", 0xB4}, {"micro", 0xB5}, {"para", 0xB6}, {"middot", 0xB7},
        {"cedil", 0xB8}, {"sup1", 0xB9}, {"ordm", 0xBA}, {"raquo", 0xBB},
        {"frac14", 0xBC}, {"frac12", 0xBD}, {"frac34", 0xBE}, {"iquest", 0xBF},
        {"Agrave", 0xC0}, {"Aacute", 0xC1}, {"Acirc", 0xC2}, {"Atilde", 0xC3},
        {"Auml", 0xC4}, {"Aring", 0xC5}, {"AElig", 0xC6}, {"Ccedil", 0xC7},
        {"Egrave", 0xC8}, {"Eacute", 0xC9}, {"Ecirc", 0xCA}, {"Euml", 0xCB},
        {"Igrave", 0xCC}, {"Iacute", 0xCD}, {"Icirc", 0xCE}, {"Iuml", 0xCF},
        {"ETH", 0xD0}, {"Ntilde", 0xD1}, {"Ograve", 0xD2}, {"Oacute", 0xD3},
        {"Ocirc", 0xD4}, {"Otilde", 0xD5}, {"Ouml", 0xD6}, {"times", 0xD7},
        {"Oslash", 0xD8}, {"Ugrave", 0xD9}, {"Uacute", 0xDA}, {"Ucirc", 0xDB},
        {"Uuml", 0xDC}, {"Yacute", 0xDD}, {"THORN", 0xDE}, {"szlig", 0xDF},
        {"agrave", 0xE0}, {"aacute", 0xE1}, {"acirc", 0xE2}, {"atilde", 0xE3},
        {"auml", 0xE4}, {"aring", 0xE5}, {"aelig", 0xE6}, {"ccedil", 0xE7},
        {"egrave", 0xE8}, {"eacute", 0xE9}, {"ecirc", 0xEA}, {"euml", 0xEB},
        {"igrave", 0xEC}, {"iacute", 0xED}, {"icirc", 0xEE}, {"iuml", 0xEF},
        {"eth", 0xF0}, {"ntilde", 0xF1}, {"ograve", 0xF2}, {"oacute", 0xF3},
        {"ocirc", 0xF4}, {"otilde", 0xF5}, {"ouml", 0xF6}, {"divide", 0xF7},
        {"oslash", 0xF8}, {"ugrave", 0xF9}, {"uacute", 0xFA}, {"ucirc", 0xFB},
        {"uuml", 0xFC}, {"yacute", 0xFD}, {"thorn", 0xFE}, {"yuml", 0xFF},
        {"mdash", '-'}, {"ndash", '-'}, {"hellip", '.'}, {"lsquo", '\''},
        {"rsquo", '\''}, {"ldquo", '"'}, {"rdquo", '"'}, {"bull", '*'},
        {"trade", 'T'}, {"euro", 'E'},
    };
    size_t i;
    for (i = 0; i < sizeof(ents) / sizeof(ents[0]); ++i) {
        if ((int)strlen(ents[i].n) == n && memcmp(ents[i].n, name, (size_t)n) == 0)
            return ents[i].c;
    }
    return -1;
}

static int decode_entities(const char *s, int len, char *out, int cap)
{
    int i = 0, o = 0;
    while (i < len) {
        if (s[i] == '&') {
            int j = i + 1;
            int semi = -1;
            while (j < len && j < i + 12) {
                if (s[j] == ';') {
                    semi = j;
                    break;
                }
                j++;
            }
            if (semi >= 0) {
                int v = -1;
                if (s[i + 1] == '#') {
                    int k = i + 2, base = 10, any = 0;
                    if (k < semi && (s[k] == 'x' || s[k] == 'X')) {
                        base = 16;
                        k++;
                    }
                    v = 0;
                    while (k < semi) {
                        int d = s[k];
                        if (d >= '0' && d <= '9')
                            d -= '0';
                        else if (base == 16 && d >= 'a' && d <= 'f')
                            d = d - 'a' + 10;
                        else if (base == 16 && d >= 'A' && d <= 'F')
                            d = d - 'A' + 10;
                        else {
                            v = -1;
                            break;
                        }
                        v = v * base + d;
                        any = 1;
                        k++;
                    }
                    if (!any)
                        v = -1;
                } else {
                    v = entity_byte(s + i + 1, semi - i - 1);
                }
                if (v >= 0) {
                    int ej = -1;
                    if (v > 255) {
                        ej = s2m_emoji_index((unsigned int)v);
                        if (ej < 0)
                            v = '?';
                    }
                    if (ej >= 0) {
                        if (o < cap - 2) {
                            out[o++] = 0x1F;
                            out[o++] = (char)(ej + 1);
                        }
                    } else if (o < cap - 1) {
                        out[o++] = (char)v;
                    }
                    i = semi + 1;
                    continue;
                }
            }
        }
        if (o < cap - 1)
            out[o++] = s[i];
        i++;
    }
    if (cap > 0)
        out[o] = 0;
    return o;
}

/* Decode a source segment (UTF-8 + entities) into Latin-1 in the arena. */
static S2M_Str decode_segment(P *p, int start, int len)
{
    char *tmp;
    char *out;
    int n;
    S2M_Str s;
    if (len <= 0)
        return s2m_str("", 0);
    tmp = (char *)s2m_arena_alloc(p->a, (size_t)len + 1);
    out = (char *)s2m_arena_alloc(p->a, (size_t)len * 2 + 32);
    if (tmp == NULL || out == NULL)
        return s2m_str("", 0);
    n = s2m_utf8_to_latin1(p->s + start, len, tmp, len + 1);
    n = decode_entities(tmp, n, out, len * 2 + 31);
    s.p = out;
    s.len = n;
    return s;
}

static int color_named(const char *s, int len, uint32_t *out)
{
    struct C { const char *n; uint32_t v; };
    static const struct C colors[] = {
        {"black", 0x000000}, {"white", 0xFFFFFF}, {"red", 0xFF0000},
        {"green", 0x008000}, {"blue", 0x0000FF}, {"yellow", 0xFFFF00},
        {"gray", 0x808080}, {"grey", 0x808080}, {"silver", 0xC0C0C0},
        {"maroon", 0x800000}, {"navy", 0x000080}, {"teal", 0x008080},
        {"purple", 0x800080}, {"orange", 0xFFA500}, {"lime", 0x00FF00},
        {"aqua", 0x00FFFF}, {"fuchsia", 0xFF00FF},
    };
    size_t i;
    for (i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i) {
        if ((int)strlen(colors[i].n) == len &&
            strncasecmp(colors[i].n, s, (size_t)len) == 0) {
            *out = colors[i].v;
            return 1;
        }
    }
    return 0;
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int color_parse(const char *s, int len, uint32_t *out)
{
    int i;
    while (len > 0 && s2m_isspace((unsigned char)s[0])) {
        s++;
        len--;
    }
    while (len > 0 && s2m_isspace((unsigned char)s[len - 1]))
        len--;
    if (len == 0)
        return 0;
    if (s[0] == '#') {
        if (len == 4) {
            int r = hexval(s[1]), g = hexval(s[2]), b = hexval(s[3]);
            if (r < 0 || g < 0 || b < 0)
                return 0;
            *out = ((uint32_t)(r * 17) << 16) | ((uint32_t)(g * 17) << 8) |
                   (uint32_t)(b * 17);
            return 1;
        }
        if (len == 7) {
            int r = hexval(s[1]) * 16 + hexval(s[2]);
            int g = hexval(s[3]) * 16 + hexval(s[4]);
            int b = hexval(s[5]) * 16 + hexval(s[6]);
            if (r < 0 || g < 0 || b < 0)
                return 0;
            *out = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            return 1;
        }
        return 0;
    }
    if (color_named(s, len, out))
        return 1;
    /* rgb(r,g,b) is intentionally not supported in v1. */
    (void)i;
    return 0;
}

static int style_prop(S2M_Style *st, const char *name, int nlen,
                      const char *val, int vlen)
{
    while (vlen > 0 && s2m_isspace((unsigned char)val[0])) {
        val++;
        vlen--;
    }
    while (vlen > 0 && s2m_isspace((unsigned char)val[vlen - 1]))
        vlen--;
    if (nlen == 11 && strncasecmp(name, "font-weight", 11) == 0) {
        st->bold = (vlen == 4 && strncasecmp(val, "bold", 4) == 0) ||
                   (vlen > 0 && val[0] >= '6' && val[0] <= '9');
        return 1;
    }
    if (nlen == 10 && strncasecmp(name, "font-style", 10) == 0) {
        st->italic = (vlen >= 6 && strncasecmp(val, "italic", 6) == 0);
        return 1;
    }
    if (nlen == 15 && strncasecmp(name, "text-decoration", 15) == 0) {
        if (vlen >= 9 && strncasecmp(val, "underline", 9) == 0)
            st->underline = 1;
        return 1;
    }
    if (nlen == 10 && strncasecmp(name, "text-align", 10) == 0) {
        if (vlen == 6 && strncasecmp(val, "center", 6) == 0)
            st->align = 1;
        else if (vlen == 5 && strncasecmp(val, "right", 5) == 0)
            st->align = 2;
        else if (vlen == 4 && strncasecmp(val, "left", 4) == 0)
            st->align = 0;
        return 1;
    }
    if (nlen == 16 && strncasecmp(name, "background-color", 16) == 0) {
        uint32_t c;
        if (color_parse(val, vlen, &c)) {
            st->bg = c;
            st->bg_set = 1;
        }
        return 1;
    }
    if (nlen == 5 && strncasecmp(name, "color", 5) == 0) {
        uint32_t c;
        if (color_parse(val, vlen, &c))
            st->color = c;
        return 1;
    }
    if (nlen == 9 && strncasecmp(name, "font-size", 9) == 0) {
        int px = 0, ok = 1, i;
        for (i = 0; i < vlen; ++i) {
            if (val[i] >= '0' && val[i] <= '9')
                px = px * 10 + (val[i] - '0');
            else if (val[i] != 'p' && val[i] != 'x')
                ok = 0;
        }
        if (ok && px > 0) {
            st->scale = px >= 19 ? 2 : 1;
        } else if (vlen >= 7 && strncasecmp(val, "x-large", 7) == 0) {
            st->scale = 2;
        } else if (vlen >= 5 && strncasecmp(val, "large", 5) == 0) {
            st->scale = 2;
        } else if (vlen >= 5 && strncasecmp(val, "small", 5) == 0) {
            st->scale = 1;
        }
        return 1;
    }
    if (nlen == 7 && strncasecmp(name, "display", 7) == 0) {
        if (vlen == 4 && strncasecmp(val, "none", 4) == 0)
            st->display_none = 1;
        return 1;
    }
    if (nlen == 11 && strncasecmp(name, "white-space", 11) == 0) {
        if (vlen >= 3 && strncasecmp(val, "pre", 3) == 0)
            st->pre = 1;
        return 1;
    }
    return 0;
}

static void style_parse(S2M_Style *st, S2M_Str css)
{
    int i = 0;
    while (i < css.len) {
        int start = i, colon = -1, semi;
        while (i < css.len && css.p[i] != ';') {
            if (css.p[i] == ':' && colon < 0)
                colon = i;
            i++;
        }
        semi = i;
        if (colon > start) {
            int n0 = start, n1 = colon;
            int v0 = colon + 1, v1 = semi;
            while (n0 < n1 && s2m_isspace((unsigned char)css.p[n0]))
                n0++;
            while (n1 > n0 && s2m_isspace((unsigned char)css.p[n1 - 1]))
                n1--;
            style_prop(st, css.p + n0, n1 - n0, css.p + v0, v1 - v0);
        }
        if (i < css.len && css.p[i] == ';')
            i++;
    }
}

static void apply_tag_style(S2M_Node *n)
{
    S2M_Style *st = &n->style;
    switch (n->tag) {
    case S2M_TAG_B:
    case S2M_TAG_STRONG:
    case S2M_TAG_TH:
    case S2M_TAG_H1:
    case S2M_TAG_H2:
    case S2M_TAG_H3:
    case S2M_TAG_H4:
    case S2M_TAG_H5:
    case S2M_TAG_H6:
        st->bold = 1;
        break;
    default:
        break;
    }
    if (n->tag == S2M_TAG_H1 || n->tag == S2M_TAG_H2)
        st->scale = 2;
    if (n->tag == S2M_TAG_I || n->tag == S2M_TAG_EM)
        st->italic = 1;
    if (n->tag == S2M_TAG_U)
        st->underline = 1;
    if (n->tag == S2M_TAG_A) {
        st->underline = 1;
        st->color = 0x0645AD;
    }
    if (n->tag == S2M_TAG_SMALL)
        st->color = 0x444444;
    if (n->tag == S2M_TAG_CENTER)
        st->align = 1;
    if (n->tag == S2M_TAG_PRE) {
        st->pre = 1;
        st->color = 0x202020;
    }
    if (n->tag == S2M_TAG_TT || n->tag == S2M_TAG_CODE)
        st->color = 0x303030;
    switch (n->tag) {
    case S2M_TAG_HEAD:
    case S2M_TAG_TITLE:
    case S2M_TAG_META:
    case S2M_TAG_LINK:
    case S2M_TAG_BASE:
    case S2M_TAG_SCRIPT:
    case S2M_TAG_STYLE:
    case S2M_TAG_IFRAME:
    case S2M_TAG_OBJECT:
    case S2M_TAG_EMBED:
    case S2M_TAG_SVG:
    case S2M_TAG_CANVAS:
    case S2M_TAG_VIDEO:
    case S2M_TAG_AUDIO:
        st->display_none = 1;
        break;
    default:
        break;
    }
}

static int attr_int(const S2M_Node *n, const char *name, int def)
{
    const char *s = s2m_attr_cstr(n, name);
    int v = 0, any = 0;
    if (s == NULL)
        return def;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        any = 1;
        s++;
    }
    return any ? v : def;
}

static void apply_attrs(S2M_Node *n)
{
    const char *v;
    v = s2m_attr_cstr(n, "align");
    if (v != NULL) {
        if (strcasecmp(v, "center") == 0)
            n->style.align = 1;
        else if (strcasecmp(v, "right") == 0)
            n->style.align = 2;
        else if (strcasecmp(v, "left") == 0)
            n->style.align = 0;
    }
    if (s2m_attr(n, "hidden") != NULL)
        n->style.display_none = 1;
    v = s2m_attr_cstr(n, "bgcolor");
    if (v != NULL) {
        uint32_t c;
        if (color_parse(v, (int)strlen(v), &c)) {
            n->style.bg = c;
            n->style.bg_set = 1;
        }
    }
    if (n->tag == S2M_TAG_FONT) {
        v = s2m_attr_cstr(n, "color");
        if (v != NULL) {
            uint32_t c;
            if (color_parse(v, (int)strlen(v), &c))
                n->style.color = c;
        }
        if (s2m_attr(n, "size") != NULL) {
            int sz = attr_int(n, "size", 3);
            n->style.scale = sz >= 5 ? 2 : 1;
            if (sz <= 2)
                n->style.color = 0x444444;
        }
    }
    if (n->tag == S2M_TAG_BODY) {
        v = s2m_attr_cstr(n, "text");
        if (v != NULL) {
            uint32_t c;
            if (color_parse(v, (int)strlen(v), &c))
                n->style.color = c;
        }
    }
    v = s2m_attr_cstr(n, "style");
    if (v != NULL)
        style_parse(&n->style, s2m_str(v, (int)strlen(v)));
}

static void autoclose(P *p, uint16_t tag)
{
    if (tag == S2M_TAG_P) {
        while (p->cur != NULL && p->cur->tag == S2M_TAG_P)
            p->cur = p->cur->parent;
    } else if (tag == S2M_TAG_LI) {
        while (p->cur != NULL && p->cur->tag == S2M_TAG_LI)
            p->cur = p->cur->parent;
    } else if (tag == S2M_TAG_TD || tag == S2M_TAG_TH) {
        while (p->cur != NULL &&
               (p->cur->tag == S2M_TAG_TD || p->cur->tag == S2M_TAG_TH))
            p->cur = p->cur->parent;
    } else if (tag == S2M_TAG_TR) {
        while (p->cur != NULL &&
               (p->cur->tag == S2M_TAG_TD || p->cur->tag == S2M_TAG_TH ||
                p->cur->tag == S2M_TAG_TR))
            p->cur = p->cur->parent;
    } else if (tag == S2M_TAG_OPTION) {
        while (p->cur != NULL && p->cur->tag == S2M_TAG_OPTION)
            p->cur = p->cur->parent;
    }
}

static S2M_Attr *attr_new(P *p, S2M_Node *n, S2M_Str name, S2M_Str value)
{
    S2M_Attr *a = (S2M_Attr *)s2m_arena_alloc(p->a, sizeof(S2M_Attr));
    if (a == NULL)
        return NULL;
    a->name = name;
    a->value = value;
    a->next = n->attrs;
    n->attrs = a;
    return a;
}

static void parse_start(P *p)
{
    char name[32];
    int nlen = 0;
    uint16_t tag;
    S2M_Node *n;
    p->pos++; /* '<' */
    while (p->pos < p->len && nlen < (int)sizeof(name) - 1) {
        char c = p->s[p->pos];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == ':' || c == '_') {
            if (c >= 'A' && c <= 'Z')
                c = (char)(c - 'A' + 'a');
            name[nlen++] = c;
            p->pos++;
        } else {
            break;
        }
    }
    name[nlen] = 0;
    if (nlen == 0) {
        /* Not a tag after all. */
        S2M_Str t = decode_segment(p, p->pos - 1, 1);
        S2M_Node *tn = node_new(p, S2M_NODE_TEXT, 0);
        if (tn != NULL)
            tn->text = t;
        return;
    }
    tag = tag_id(name);
    if (tag == S2M_TAG_BODY) {
        while (p->cur != NULL && p->cur->tag == S2M_TAG_HEAD)
            p->cur = p->cur->parent;
    }
    autoclose(p, tag);
    n = node_new(p, S2M_NODE_ELEM, tag);
    if (n == NULL)
        return;
    apply_tag_style(n);
    if (tag == S2M_TAG_UNKNOWN)
        n->name = s2m_str_dup(p->a, name, nlen);

    /* attributes */
    while (p->pos < p->len) {
        int n0, n1, v0, v1;
        S2M_Str an, av;
        char c;
        while (p->pos < p->len && s2m_isspace((unsigned char)p->s[p->pos]))
            p->pos++;
        if (p->pos >= p->len)
            break;
        c = p->s[p->pos];
        if (c == '>') {
            p->pos++;
            break;
        }
        if (c == '/' && p->pos + 1 < p->len && p->s[p->pos + 1] == '>') {
            p->pos += 2;
            break;
        }
        if (c == '/') {
            p->pos++;
            continue;
        }
        n0 = p->pos;
        while (p->pos < p->len) {
            c = p->s[p->pos];
            if (s2m_isspace((unsigned char)c) || c == '=' || c == '>' || c == '/')
                break;
            p->pos++;
        }
        n1 = p->pos;
        while (p->pos < p->len && s2m_isspace((unsigned char)p->s[p->pos]))
            p->pos++;
        v0 = v1 = p->pos;
        if (p->pos < p->len && p->s[p->pos] == '=') {
            p->pos++;
            while (p->pos < p->len && s2m_isspace((unsigned char)p->s[p->pos]))
                p->pos++;
            if (p->pos < p->len && (p->s[p->pos] == '"' || p->s[p->pos] == '\'')) {
                char q = p->s[p->pos++];
                v0 = p->pos;
                while (p->pos < p->len && p->s[p->pos] != q)
                    p->pos++;
                v1 = p->pos;
                if (p->pos < p->len)
                    p->pos++;
            } else {
                v0 = p->pos;
                while (p->pos < p->len &&
                       !s2m_isspace((unsigned char)p->s[p->pos]) &&
                       p->s[p->pos] != '>')
                    p->pos++;
                v1 = p->pos;
            }
        }
        if (n1 > n0) {
            an = decode_segment(p, n0, n1 - n0);
            av = (v1 > v0) ? decode_segment(p, v0, v1 - v0) : s2m_str("", 0);
            attr_new(p, n, an, av);
        }
    }

    apply_attrs(n);

    if (tag == S2M_TAG_SCRIPT || tag == S2M_TAG_STYLE) {
        const char *close = tag == S2M_TAG_SCRIPT ? "</script" : "</style";
        int at = find_ci(p->s, p->pos, p->len, close);
        if (tag == S2M_TAG_STYLE && p->doc->n_css < S2M_MAX_CSS_BLOCKS) {
            int end = at >= 0 ? at : p->len;
            p->doc->css_blocks[p->doc->n_css].p = p->s + p->pos;
            p->doc->css_blocks[p->doc->n_css].len = end - p->pos;
            p->doc->n_css++;
        }
        if (at >= 0) {
            p->pos = at + (int)strlen(close);
            while (p->pos < p->len && p->s[p->pos] != '>')
                p->pos++;
            if (p->pos < p->len)
                p->pos++;
        } else {
            p->pos = p->len;
        }
        return; /* display:none, not pushed */
    }

    if (tag == S2M_TAG_TITLE) {
        p->in_title = 1;
        node_push(p, n);
        return;
    }

    if (!tag_is_void(tag))
        node_push(p, n);
}

static void parse_end(P *p)
{
    char name[32];
    int nlen = 0;
    uint16_t tag;
    S2M_Node *c;
    p->pos += 2; /* "</" */
    while (p->pos < p->len && nlen < (int)sizeof(name) - 1) {
        char ch = p->s[p->pos];
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == ':') {
            if (ch >= 'A' && ch <= 'Z')
                ch = (char)(ch - 'A' + 'a');
            name[nlen++] = ch;
            p->pos++;
        } else {
            break;
        }
    }
    name[nlen] = 0;
    while (p->pos < p->len && p->s[p->pos] != '>')
        p->pos++;
    if (p->pos < p->len)
        p->pos++;
    if (nlen == 0)
        return;
    tag = tag_id(name);
    if (tag == S2M_TAG_TITLE)
        p->in_title = 0;
    for (c = p->cur; c != NULL; c = c->parent) {
        if (c->type == S2M_NODE_ELEM && c->tag == tag) {
            if (c->parent != NULL)
                p->cur = c->parent;
            return;
        }
    }
}

static void parse_text(P *p, int start, int len)
{
    S2M_Node *n;
    S2M_Str t;
    if (len <= 0)
        return;
    t = decode_segment(p, start, len);
    if (p->in_title) {
        int room = (int)sizeof(p->title) - 1 - p->title_len;
        int take = t.len < room ? t.len : room;
        if (take > 0) {
            memcpy(p->title + p->title_len, t.p, (size_t)take);
            p->title_len += take;
            p->title[p->title_len] = 0;
        }
    }
    n = node_new(p, S2M_NODE_TEXT, 0);
    if (n != NULL)
        n->text = t;
}

static void collect_text(S2M_Node *n, char *dst, int cap, int *used)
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
        collect_text(c, dst, cap, used);
}

static S2M_Node *find_first(S2M_Node *n, uint16_t tag)
{
    S2M_Node *c;
    if (n == NULL)
        return NULL;
    if (n->type == S2M_NODE_ELEM && n->tag == tag)
        return n;
    for (c = n->first; c != NULL; c = c->next) {
        S2M_Node *r = find_first(c, tag);
        if (r != NULL)
            return r;
    }
    return NULL;
}

int s2m_html_parse_legacy(S2M_Document *doc, S2M_Arena *a,
                          const char *html, int len, const char *url)
{
    P p;
    S2M_Node *root;
    if (doc == NULL || a == NULL || html == NULL || len < 0)
        return -1;
    memset(doc, 0, sizeof(*doc));
    doc->arena = a;
    memset(&p, 0, sizeof(p));
    p.a = a;
    p.doc = doc;
    p.s = html;
    p.len = len;
    root = (S2M_Node *)s2m_arena_alloc(a, sizeof(S2M_Node));
    if (root == NULL)
        return -1;
    root->type = S2M_NODE_DOC;
    root->style.color = 0x101010;
    root->style.scale = 1;
    root->css_priv = NULL;
    root->css_node_data = NULL;
    doc->root = root;
    p.cur = root;
    doc->url = s2m_str_dup(a, url != NULL ? url : "", url != NULL ? (int)strlen(url) : 0);

    while (p.pos < p.len) {
        char c = p.s[p.pos];
        if (c == '<') {
            if (p.pos + 3 < p.len && p.s[p.pos + 1] == '!' &&
                p.s[p.pos + 2] == '-' && p.s[p.pos + 3] == '-') {
                int at = find_ci(p.s, p.pos + 4, p.len, "-->");
                p.pos = at >= 0 ? at + 3 : p.len;
                continue;
            }
            if (p.pos + 1 < p.len && p.s[p.pos + 1] == '!') {
                while (p.pos < p.len && p.s[p.pos] != '>')
                    p.pos++;
                if (p.pos < p.len)
                    p.pos++;
                continue;
            }
            if (p.pos + 1 < p.len && p.s[p.pos + 1] == '?') {
                while (p.pos < p.len && p.s[p.pos] != '>')
                    p.pos++;
                if (p.pos < p.len)
                    p.pos++;
                continue;
            }
            if (p.pos + 1 < p.len && p.s[p.pos + 1] == '/') {
                parse_end(&p);
                continue;
            }
            if (p.pos + 1 < p.len) {
                char d = p.s[p.pos + 1];
                if ((d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z')) {
                    parse_start(&p);
                    continue;
                }
            }
            /* Lone '<' */
            {
                S2M_Node *tn = node_new(&p, S2M_NODE_TEXT, 0);
                if (tn != NULL)
                    tn->text = s2m_str_dup(a, "<", 1);
            }
            p.pos++;
            continue;
        }
        {
            int start = p.pos;
            while (p.pos < p.len && p.s[p.pos] != '<')
                p.pos++;
            parse_text(&p, start, p.pos - start);
        }
    }

    if (p.title_len > 0) {
        doc->title = s2m_str_dup(a, p.title, p.title_len);
    } else {
        S2M_Node *h = find_first(root, S2M_TAG_H1);
        char buf[512];
        int used = 0;
        if (h == NULL)
            h = find_first(root, S2M_TAG_H2);
        buf[0] = 0;
        if (h != NULL) {
            collect_text(h, buf, (int)sizeof(buf), &used);
            doc->title = s2m_str_dup(a, buf, used);
        }
    }
    return 0;
}

S2M_Attr *s2m_attr(const S2M_Node *n, const char *name)
{
    S2M_Attr *a;
    if (n == NULL || name == NULL)
        return NULL;
    for (a = n->attrs; a != NULL; a = a->next) {
        if (s2m_str_ieq(a->name, name))
            return a;
    }
    return NULL;
}

const char *s2m_attr_cstr(const S2M_Node *n, const char *name)
{
    S2M_Attr *a = s2m_attr(n, name);
    return a != NULL ? a->value.p : NULL;
}

void s2m_apply_defaults(S2M_Node *n)
{
    if (n == NULL)
        return;
    apply_tag_style(n);
    apply_attrs(n);
}

void s2m_apply_presentational(S2M_Node *n)
{
    if (n != NULL)
        apply_attrs(n);
}
