/*
 * CSS selection for S2M.
 *
 * Uses the MIT-licensed libcss, libparserutils and libwapcaplet from
 * NetSurf 3.11. The NetSurf browser core is GPLv2 and is NOT used here.
 */
#include "s2m.h"

#include <libcss/libcss.h>

#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct CssNodeInfo {
    lwc_string **classes;
    uint32_t nclasses;
    lwc_string *id;
} CssNodeInfo;

typedef struct CssCtx {
    S2M_Document *doc;
    lwc_string *tags[S2M_TAG_MAX];
} CssCtx;

static const char kUaCss[] =
    "html,body,p,div,h1,h2,h3,h4,h5,h6,ul,ol,li,dl,dt,dd,blockquote,"
    "pre,table,thead,tbody,tfoot,tr,caption,form,center{display:block}"
    "head,title,meta,link,base,script,style,iframe,object,embed,svg,"
    "canvas,video,audio{display:none}"
    "body{color:#101010}"
    "h1{font-size:24px;font-weight:bold}"
    "h2{font-size:20px;font-weight:bold}"
    "h3,h4,h5,h6,b,strong,th{font-weight:bold}"
    "i,em{font-style:italic}"
    "u{text-decoration:underline}"
    "a[href]{color:#0645ad;text-decoration:underline}"
    "small{font-size:12px;color:#444444}"
    "pre{white-space:pre;color:#202020}"
    "code,tt{color:#303030}"
    "center{text-align:center}";

static CssNodeInfo *info_of(void *n)
{
    return (CssNodeInfo *)((S2M_Node *)n)->css_priv;
}

static int tag_is(const S2M_Node *n, const css_qname *qname)
{
    const char *name = n->name.len > 0 ? n->name.p : s2m_tag_name(n->tag);
    size_t len = n->name.len > 0 ? (size_t)n->name.len : strlen(name);
    if (qname == NULL || qname->name == NULL)
        return 0;
    return lwc_string_length(qname->name) == len &&
           strncasecmp(lwc_string_data(qname->name), name, len) == 0;
}

static int attr_name_is(const S2M_Attr *a, const css_qname *qname)
{
    size_t len;
    if (qname == NULL || qname->name == NULL)
        return 0;
    len = lwc_string_length(qname->name);
    return (size_t)a->name.len == len &&
           strncasecmp(a->name.p, lwc_string_data(qname->name), len) == 0;
}

static lwc_error intern(const char *s, size_t len, lwc_string **out)
{
    if (len == 0) {
        *out = NULL;
        return lwc_error_ok;
    }
    return lwc_intern_string(s, len, out);
}

static css_error node_name(void *pw, void *n, css_qname *qname)
{
    CssCtx *c = (CssCtx *)pw;
    S2M_Node *node = (S2M_Node *)n;
    qname->ns = NULL;
    if (node->name.len > 0) {
        if (lwc_intern_string(node->name.p, (size_t)node->name.len,
                              &qname->name) != lwc_error_ok)
            return CSS_NOMEM;
    } else {
        qname->name = lwc_string_ref(c->tags[node->tag]);
    }
    return CSS_OK;
}

static css_error node_classes(void *pw, void *n, lwc_string ***classes,
                              uint32_t *n_classes)
{
    CssNodeInfo *info = info_of(n);
    uint32_t i;
    (void)pw;
    if (info == NULL || info->nclasses == 0) {
        *classes = NULL;
        *n_classes = 0;
        return CSS_OK;
    }
    for (i = 0; i < info->nclasses; ++i)
        lwc_string_ref(info->classes[i]);
    *classes = info->classes;
    *n_classes = info->nclasses;
    return CSS_OK;
}

static css_error node_id(void *pw, void *n, lwc_string **id)
{
    CssNodeInfo *info = info_of(n);
    (void)pw;
    *id = (info != NULL && info->id != NULL) ? lwc_string_ref(info->id) : NULL;
    return CSS_OK;
}

static css_error named_ancestor_node(void *pw, void *n, const css_qname *qname,
                                     void **ancestor)
{
    S2M_Node *p = ((S2M_Node *)n)->parent;
    (void)pw;
    while (p != NULL && p->type == S2M_NODE_ELEM && !tag_is(p, qname))
        p = p->parent;
    *ancestor = (p != NULL && p->type == S2M_NODE_ELEM) ? p : NULL;
    return CSS_OK;
}

static css_error named_parent_node(void *pw, void *n, const css_qname *qname,
                                   void **parent)
{
    S2M_Node *p = ((S2M_Node *)n)->parent;
    (void)pw;
    *parent = (p != NULL && p->type == S2M_NODE_ELEM && tag_is(p, qname))
                  ? p : NULL;
    return CSS_OK;
}

static S2M_Node *prev_element(S2M_Node *n)
{
    S2M_Node *p = n->prev;
    while (p != NULL && p->type != S2M_NODE_ELEM)
        p = p->prev;
    return p;
}

static S2M_Node *next_element(S2M_Node *n)
{
    S2M_Node *p = n->next;
    while (p != NULL && p->type != S2M_NODE_ELEM)
        p = p->next;
    return p;
}

static css_error named_sibling_node(void *pw, void *n, const css_qname *qname,
                                    void **sibling)
{
    S2M_Node *p = prev_element((S2M_Node *)n);
    (void)pw;
    *sibling = (p != NULL && tag_is(p, qname)) ? p : NULL;
    return CSS_OK;
}

static css_error named_generic_sibling_node(void *pw, void *n,
                                            const css_qname *qname,
                                            void **sibling)
{
    S2M_Node *p = prev_element((S2M_Node *)n);
    (void)pw;
    while (p != NULL && !tag_is(p, qname))
        p = prev_element(p);
    *sibling = p;
    return CSS_OK;
}

static css_error parent_node(void *pw, void *n, void **parent)
{
    S2M_Node *p = ((S2M_Node *)n)->parent;
    (void)pw;
    *parent = (p != NULL && p->type == S2M_NODE_ELEM) ? p : NULL;
    return CSS_OK;
}

static css_error sibling_node(void *pw, void *n, void **sibling)
{
    (void)pw;
    *sibling = prev_element((S2M_Node *)n);
    return CSS_OK;
}

static css_error node_has_name(void *pw, void *n, const css_qname *qname,
                               bool *match)
{
    (void)pw;
    if (qname != NULL && qname->name != NULL &&
        lwc_string_length(qname->name) == 1 &&
        lwc_string_data(qname->name)[0] == '*')
        *match = true;
    else
        *match = tag_is((S2M_Node *)n, qname);
    return CSS_OK;
}

static int class_matches(const S2M_Node *n, lwc_string *name)
{
    const char *v = s2m_attr_cstr(n, "class");
    const char *p;
    size_t want = lwc_string_length(name);
    const char *w = lwc_string_data(name);
    if (v == NULL)
        return 0;
    p = v;
    while (*p != 0) {
        const char *s;
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
            p++;
        s = p;
        while (*p != 0 && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
            p++;
        if ((size_t)(p - s) == want && memcmp(s, w, want) == 0)
            return 1;
    }
    return 0;
}

static css_error node_has_class(void *pw, void *n, lwc_string *name,
                                bool *match)
{
    (void)pw;
    *match = class_matches((S2M_Node *)n, name);
    return CSS_OK;
}

static css_error node_has_id(void *pw, void *n, lwc_string *name, bool *match)
{
    const char *id = s2m_attr_cstr((S2M_Node *)n, "id");
    (void)pw;
    *match = id != NULL &&
             strlen(id) == lwc_string_length(name) &&
             memcmp(id, lwc_string_data(name), lwc_string_length(name)) == 0;
    return CSS_OK;
}

static const S2M_Attr *attr_match(const S2M_Node *n, const css_qname *qname)
{
    const S2M_Attr *a;
    for (a = n->attrs; a != NULL; a = a->next)
        if (attr_name_is(a, qname))
            return a;
    return NULL;
}

static css_error node_has_attribute(void *pw, void *n, const css_qname *qname,
                                    bool *match)
{
    (void)pw;
    *match = attr_match((S2M_Node *)n, qname) != NULL;
    return CSS_OK;
}

static css_error node_has_attribute_equal(void *pw, void *n,
                                          const css_qname *qname,
                                          lwc_string *value, bool *match)
{
    const S2M_Attr *a = attr_match((S2M_Node *)n, qname);
    (void)pw;
    *match = a != NULL &&
             (size_t)a->value.len == lwc_string_length(value) &&
             memcmp(a->value.p, lwc_string_data(value),
                    lwc_string_length(value)) == 0;
    return CSS_OK;
}

static css_error node_has_attribute_dashmatch(void *pw, void *n,
                                              const css_qname *qname,
                                              lwc_string *value, bool *match)
{
    const S2M_Attr *a = attr_match((S2M_Node *)n, qname);
    size_t vl = lwc_string_length(value);
    (void)pw;
    *match = a != NULL && (size_t)a->value.len >= vl &&
             memcmp(a->value.p, lwc_string_data(value), vl) == 0 &&
             ((size_t)a->value.len == vl || a->value.p[vl] == '-');
    return CSS_OK;
}

static css_error node_has_attribute_includes(void *pw, void *n,
                                             const css_qname *qname,
                                             lwc_string *value, bool *match)
{
    const S2M_Attr *a = attr_match((S2M_Node *)n, qname);
    const char *p;
    size_t vl = lwc_string_length(value);
    const char *v = lwc_string_data(value);
    (void)pw;
    *match = false;
    if (a == NULL)
        return CSS_OK;
    p = a->value.p;
    while (p < a->value.p + a->value.len) {
        const char *s;
        while (p < a->value.p + a->value.len &&
               (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
            p++;
        s = p;
        while (p < a->value.p + a->value.len &&
               *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
            p++;
        if ((size_t)(p - s) == vl && memcmp(s, v, vl) == 0) {
            *match = true;
            break;
        }
    }
    return CSS_OK;
}

static css_error node_has_attribute_prefix(void *pw, void *n,
                                           const css_qname *qname,
                                           lwc_string *value, bool *match)
{
    const S2M_Attr *a = attr_match((S2M_Node *)n, qname);
    size_t vl = lwc_string_length(value);
    (void)pw;
    *match = a != NULL && (size_t)a->value.len >= vl &&
             memcmp(a->value.p, lwc_string_data(value), vl) == 0;
    return CSS_OK;
}

static css_error node_has_attribute_suffix(void *pw, void *n,
                                           const css_qname *qname,
                                           lwc_string *value, bool *match)
{
    const S2M_Attr *a = attr_match((S2M_Node *)n, qname);
    size_t vl = lwc_string_length(value);
    (void)pw;
    *match = a != NULL && (size_t)a->value.len >= vl &&
             memcmp(a->value.p + a->value.len - vl,
                    lwc_string_data(value), vl) == 0;
    return CSS_OK;
}

static css_error node_has_attribute_substring(void *pw, void *n,
                                              const css_qname *qname,
                                              lwc_string *value, bool *match)
{
    const S2M_Attr *a = attr_match((S2M_Node *)n, qname);
    size_t vl = lwc_string_length(value);
    const char *p, *end;
    (void)pw;
    *match = false;
    if (a == NULL || (size_t)a->value.len < vl)
        return CSS_OK;
    p = a->value.p;
    end = p + a->value.len - vl;
    while (p <= end) {
        if (memcmp(p, lwc_string_data(value), vl) == 0) {
            *match = true;
            break;
        }
        p++;
    }
    return CSS_OK;
}

static css_error node_is_root(void *pw, void *n, bool *match)
{
    S2M_Node *node = (S2M_Node *)n;
    (void)pw;
    *match = node->parent == NULL || node->parent->type == S2M_NODE_DOC;
    return CSS_OK;
}

static css_error node_count_siblings(void *pw, void *n, bool same_name,
                                     bool after, int32_t *count)
{
    S2M_Node *p = after ? next_element((S2M_Node *)n)
                        : prev_element((S2M_Node *)n);
    int32_t cnt = 0;
    (void)pw;
    while (p != NULL) {
        if (!same_name || p->tag == ((S2M_Node *)n)->tag)
            cnt++;
        p = after ? next_element(p) : prev_element(p);
    }
    *count = cnt;
    return CSS_OK;
}

static css_error node_is_empty(void *pw, void *n, bool *match)
{
    (void)pw;
    *match = ((S2M_Node *)n)->first == NULL;
    return CSS_OK;
}

static css_error node_is_link(void *pw, void *n, bool *match)
{
    S2M_Node *node = (S2M_Node *)n;
    (void)pw;
    *match = node->tag == S2M_TAG_A && s2m_attr(node, "href") != NULL;
    return CSS_OK;
}

static css_error node_false(void *pw, void *n, bool *match)
{
    (void)pw;
    (void)n;
    *match = false;
    return CSS_OK;
}

static css_error node_is_lang(void *pw, void *n, lwc_string *lang,
                              bool *match)
{
    (void)pw;
    (void)n;
    (void)lang;
    *match = false;
    return CSS_OK;
}

static css_error node_presentational_hint(void *pw, void *node,
                                          uint32_t *nhints, css_hint **hints)
{
    (void)pw;
    (void)node;
    *nhints = 0;
    *hints = NULL;
    return CSS_OK;
}

static css_error ua_default_for_property(void *pw, uint32_t property,
                                         css_hint *hint)
{
    (void)pw;
    if (property == CSS_PROP_COLOR) {
        hint->data.color = 0xFF101010u;
        hint->status = CSS_COLOR_COLOR;
    } else if (property == CSS_PROP_FONT_FAMILY) {
        hint->data.strings = NULL;
        hint->status = CSS_FONT_FAMILY_SANS_SERIF;
    } else if (property == CSS_PROP_QUOTES) {
        hint->data.strings = NULL;
        hint->status = CSS_QUOTES_NONE;
    } else if (property == CSS_PROP_VOICE_FAMILY) {
        hint->data.strings = NULL;
        hint->status = 0;
    } else {
        return CSS_INVALID;
    }
    return CSS_OK;
}

static css_error set_node_data(void *pw, void *n, void *data)
{
    (void)pw;
    ((S2M_Node *)n)->css_node_data = data;
    return CSS_OK;
}

static css_error get_node_data(void *pw, void *n, void **data)
{
    (void)pw;
    *data = ((S2M_Node *)n)->css_node_data;
    return CSS_OK;
}

static css_error resolve_url(void *pw, const char *base, lwc_string *rel,
                             lwc_string **abs)
{
    (void)pw;
    (void)base;
    *abs = lwc_string_ref(rel);
    return CSS_OK;
}

static css_select_handler kHandler = {
    .handler_version = CSS_SELECT_HANDLER_VERSION_1,
    .node_name = node_name,
    .node_classes = node_classes,
    .node_id = node_id,
    .named_ancestor_node = named_ancestor_node,
    .named_parent_node = named_parent_node,
    .named_sibling_node = named_sibling_node,
    .named_generic_sibling_node = named_generic_sibling_node,
    .parent_node = parent_node,
    .sibling_node = sibling_node,
    .node_has_name = node_has_name,
    .node_has_class = node_has_class,
    .node_has_id = node_has_id,
    .node_has_attribute = node_has_attribute,
    .node_has_attribute_equal = node_has_attribute_equal,
    .node_has_attribute_dashmatch = node_has_attribute_dashmatch,
    .node_has_attribute_includes = node_has_attribute_includes,
    .node_has_attribute_prefix = node_has_attribute_prefix,
    .node_has_attribute_suffix = node_has_attribute_suffix,
    .node_has_attribute_substring = node_has_attribute_substring,
    .node_is_root = node_is_root,
    .node_count_siblings = node_count_siblings,
    .node_is_empty = node_is_empty,
    .node_is_link = node_is_link,
    .node_is_visited = node_false,
    .node_is_hover = node_false,
    .node_is_active = node_false,
    .node_is_focus = node_false,
    .node_is_enabled = node_false,
    .node_is_disabled = node_false,
    .node_is_checked = node_false,
    .node_is_target = node_false,
    .node_is_lang = node_is_lang,
    .node_presentational_hint = node_presentational_hint,
    .ua_default_for_property = ua_default_for_property,
    .set_libcss_node_data = set_node_data,
    .get_libcss_node_data = get_node_data,
};

static int info_build(CssCtx *c, S2M_Node *n)
{
    CssNodeInfo *info;
    const char *v;
    lwc_error err;
    (void)c;
    n->css_priv = NULL;
    info = (CssNodeInfo *)calloc(1, sizeof(*info));
    if (info == NULL)
        return -1;
    v = s2m_attr_cstr(n, "class");
    if (v != NULL) {
        uint32_t count = 0, i = 0;
        const char *p = v;
        while (*p != 0) {
            while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
                p++;
            if (*p == 0)
                break;
            count++;
            while (*p != 0 && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
                p++;
        }
        if (count > 0) {
            info->classes = (lwc_string **)calloc(count, sizeof(lwc_string *));
            if (info->classes == NULL) {
                free(info);
                return -1;
            }
            p = v;
            while (*p != 0 && i < count) {
                const char *s;
                while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
                    p++;
                if (*p == 0)
                    break;
                s = p;
                while (*p != 0 && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
                    p++;
                err = intern(s, (size_t)(p - s), &info->classes[i]);
                if (err != lwc_error_ok) {
                    while (i > 0)
                        lwc_string_unref(info->classes[--i]);
                    free(info->classes);
                    free(info);
                    return -1;
                }
                i++;
            }
            info->nclasses = i;
        }
    }
    v = s2m_attr_cstr(n, "id");
    if (v != NULL && v[0] != 0) {
        err = intern(v, strlen(v), &info->id);
        if (err != lwc_error_ok) {
            while (info->nclasses > 0)
                lwc_string_unref(info->classes[--info->nclasses]);
            free(info->classes);
            free(info);
            return -1;
        }
    }
    n->css_priv = info;
    return 0;
}

static void info_free(S2M_Node *n)
{
    CssNodeInfo *info = (CssNodeInfo *)n->css_priv;
    uint32_t i;
    if (info == NULL)
        return;
    for (i = 0; i < info->nclasses; ++i)
        lwc_string_unref(info->classes[i]);
    if (info->id != NULL)
        lwc_string_unref(info->id);
    free(info->classes);
    free(info);
    n->css_priv = NULL;
}

static int g_viewport_w = 640;

static int unit_px(css_fixed len, css_unit unit, int base_px, int vw)
{
    float v = FIXTOFLT(len);
    switch (unit) {
    case CSS_UNIT_PX: return (int)(v + 0.5f);
    case CSS_UNIT_EM:
    case CSS_UNIT_REM:
    case CSS_UNIT_LH: return (int)(v * (float)base_px + 0.5f);
    case CSS_UNIT_EX:
    case CSS_UNIT_CH: return (int)(v * (float)base_px * 0.5f + 0.5f);
    case CSS_UNIT_PT: return (int)(v * 96.0f / 72.0f + 0.5f);
    case CSS_UNIT_PC: return (int)(v * 16.0f + 0.5f);
    case CSS_UNIT_IN: return (int)(v * 96.0f + 0.5f);
    case CSS_UNIT_CM: return (int)(v * 96.0f / 2.54f + 0.5f);
    case CSS_UNIT_MM: return (int)(v * 96.0f / 25.4f + 0.5f);
    case CSS_UNIT_Q:  return (int)(v * 96.0f / 101.6f + 0.5f);
    case CSS_UNIT_PCT: return (int)(v * (float)vw / 100.0f + 0.5f);
    case CSS_UNIT_VW: return (int)(v * (float)vw / 100.0f + 0.5f);
    default: return (int)(v + 0.5f);
    }
}

static int clamp_px(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int border_px(const css_computed_style *st, int top, int base)
{
    css_fixed len;
    css_unit unit;
    uint8_t v = top ? css_computed_border_top_width(st, &len, &unit)
                    : css_computed_border_bottom_width(st, &len, &unit);
    if (v == CSS_BORDER_WIDTH_WIDTH)
        return unit_px(len, unit, base, g_viewport_w);
    if (v == CSS_BORDER_WIDTH_THIN) return 1;
    if (v == CSS_BORDER_WIDTH_MEDIUM) return 3;
    if (v == CSS_BORDER_WIDTH_THICK) return 5;
    return 0;
}

static void apply_box(S2M_Style *s, const css_computed_style *st, int base)
{
    css_fixed len;
    css_unit unit;
    css_color color;
    uint8_t v;

    v = css_computed_margin_top(st, &len, &unit);
    if (v == CSS_MARGIN_SET) {
        s->margin_t = (int16_t)clamp_px(unit_px(len, unit, base, g_viewport_w), 0, 240);
        s->margin_t_set = 1;
    }
    v = css_computed_margin_bottom(st, &len, &unit);
    if (v == CSS_MARGIN_SET) {
        s->margin_b = (int16_t)clamp_px(unit_px(len, unit, base, g_viewport_w), 0, 240);
        s->margin_b_set = 1;
    }
    v = css_computed_margin_left(st, &len, &unit);
    if (v == CSS_MARGIN_AUTO) {
        s->margin_l_auto = 1;
    } else if (v == CSS_MARGIN_SET) {
        s->margin_l = (int16_t)clamp_px(unit_px(len, unit, base, g_viewport_w), 0, 240);
        s->margin_l_set = 1;
    }
    v = css_computed_margin_right(st, &len, &unit);
    if (v == CSS_MARGIN_AUTO) {
        s->margin_r_auto = 1;
    } else if (v == CSS_MARGIN_SET) {
        s->margin_r = (int16_t)clamp_px(unit_px(len, unit, base, g_viewport_w), 0, 240);
        s->margin_r_set = 1;
    }

    v = css_computed_padding_top(st, &len, &unit);
    if (v == CSS_PADDING_SET) {
        s->pad_t = (int16_t)clamp_px(unit_px(len, unit, base, g_viewport_w), 0, 240);
        s->pad_t_set = 1;
    }
    v = css_computed_padding_bottom(st, &len, &unit);
    if (v == CSS_PADDING_SET) {
        s->pad_b = (int16_t)clamp_px(unit_px(len, unit, base, g_viewport_w), 0, 240);
        s->pad_b_set = 1;
    }
    v = css_computed_padding_left(st, &len, &unit);
    if (v == CSS_PADDING_SET) {
        s->pad_l = (int16_t)clamp_px(unit_px(len, unit, base, g_viewport_w), 0, 240);
        s->pad_l_set = 1;
    }
    v = css_computed_padding_right(st, &len, &unit);
    if (v == CSS_PADDING_SET) {
        s->pad_r = (int16_t)clamp_px(unit_px(len, unit, base, g_viewport_w), 0, 240);
        s->pad_r_set = 1;
    }

    v = css_computed_max_width(st, &len, &unit);
    if (v == CSS_MAX_WIDTH_SET) {
        int px = unit_px(len, unit, base, g_viewport_w);
        if (px > 0 && px < 4096) {
            s->max_width = (int16_t)px;
            s->max_width_set = 1;
        }
    }

    v = css_computed_border_bottom_style(st);
    if (v != CSS_BORDER_STYLE_NONE && v != CSS_BORDER_STYLE_HIDDEN &&
        v != CSS_BORDER_STYLE_INHERIT) {
        int px = border_px(st, 0, base);
        if (px > 0) {
            s->border_b = (int16_t)clamp_px(px, 1, 8);
            s->border_b_set = 1;
            if (css_computed_border_bottom_color(st, &color) ==
                CSS_BORDER_COLOR_COLOR)
                s->border_b_color = color & 0xFFFFFFu;
            else
                s->border_b_color = 0x888888u;
        }
    }
    v = css_computed_border_top_style(st);
    if (v != CSS_BORDER_STYLE_NONE && v != CSS_BORDER_STYLE_HIDDEN &&
        v != CSS_BORDER_STYLE_INHERIT) {
        int px = border_px(st, 1, base);
        if (px > 0) {
            s->border_t = (int16_t)clamp_px(px, 1, 8);
            s->border_t_set = 1;
            if (css_computed_border_top_color(st, &color) ==
                CSS_BORDER_COLOR_COLOR)
                s->border_t_color = color & 0xFFFFFFu;
            else
                s->border_t_color = 0x888888u;
        }
    }
}


static int parse_len(const char **pp, int *is_pct)
{
    const char *p = *pp;
    int v = 0, frac = 0, div = 1, any = 0;
    while (*p == ' ') p++;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; any = 1; }
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') { frac = frac * 10 + (*p - '0'); div *= 10; p++; any = 1; }
    }
    if (!any) { *pp = p; return 0; }
    v = v + (div > 1 ? (frac * 10 + div / 2) / div : 0);
    if (*p == '%') { if (is_pct) *is_pct = 1; p++; }
    else if (is_pct) *is_pct = 0;
    if (*p == 'p' && p[1] == 'x') p += 2;
    else if (*p == 'r' && p[1] == 'e' && p[2] == 'm') { v *= 16; p += 3; }
    else if (*p == 'e' && p[1] == 'm') { v *= 16; p += 2; }
    *pp = p;
    return v;
}

static uint32_t parse_shadow_color(const char *v, int *alpha)
{
    const char *p;
    *alpha = 90;
    if ((p = strstr(v, "rgba(")) != NULL || (p = strstr(v, "rgb(")) != NULL) {
        int r = 0, g = 0, b = 0;
        p += 4;
        while (*p == ' ') p++;
        r = (int)strtol(p, (char **)&p, 10);
        while (*p == ' ' || *p == ',') p++;
        g = (int)strtol(p, (char **)&p, 10);
        while (*p == ' ' || *p == ',') p++;
        b = (int)strtol(p, (char **)&p, 10);
        while (*p == ' ' || *p == ',') p++;
        if (*p != ')') {
            double a = strtod(p, (char **)&p);
            *alpha = (int)(a * 255.0);
            if (*alpha < 0) *alpha = 0;
            if (*alpha > 255) *alpha = 255;
        }
        return ((uint32_t)(r & 255) << 16) | ((uint32_t)(g & 255) << 8) |
               (uint32_t)(b & 255);
    }
    if ((p = strchr(v, '#')) != NULL) {
        unsigned long c = strtoul(p + 1, NULL, 16);
        if (strlen(p + 1) >= 6)
            return (uint32_t)(c & 0xFFFFFFu);
    }
    return 0;
}

static void apply_extra_style(S2M_Node *n)
{
    const char *css = s2m_attr_cstr(n, "style");
    char buf[1024];
    char *p, *end;
    if (css == NULL || *css == 0)
        return;
    snprintf(buf, sizeof(buf), "%s", css);
    p = buf;
    while (p != NULL && *p != 0) {
        char *semi = strchr(p, ';');
        char *colon;
        if (semi != NULL) *semi = 0;
        colon = strchr(p, ':');
        if (colon != NULL) {
            const char *v = colon + 1;
            *colon = 0;
            while (*p == ' ') p++;
            while (*v == ' ') v++;
            if (strcasecmp(p, "border-radius") == 0) {
                int pct = 0;
                n->style.radius = (int16_t)clamp_px(parse_len(&v, &pct), 0, 64);
            } else if (strcasecmp(p, "box-shadow") == 0) {
                int alpha = 90, pct = 0;
                uint32_t col = parse_shadow_color(v, &alpha);
                const char *q = v;
                int dx, dy, blur;
                while (*q == ' ') q++;
                if (strncmp(q, "rgba(", 5) == 0 || strncmp(q, "rgb(", 4) == 0) {
                    const char *close = strchr(q, ')');
                    q = close != NULL ? close + 1 : q;
                } else if (*q == '#') {
                    while (*q != 0 && *q != ' ') q++;
                }
                dx = parse_len(&q, &pct);
                dy = parse_len(&q, &pct);
                blur = parse_len(&q, &pct);
                n->style.shadow_dx = (int16_t)clamp_px(dx, -32, 32);
                n->style.shadow_dy = (int16_t)clamp_px(dy, -32, 32);
                n->style.shadow_blur = (int16_t)clamp_px(blur, 0, 48);
                n->style.shadow_color = col;
                n->style.shadow_set = alpha > 0;
                n->style.opacity = (uint8_t)alpha;
            } else if (strcasecmp(p, "filter") == 0) {
                if (strstr(v, "invert(1") != NULL) n->style.filter_invert = 1;
                if (strstr(v, "grayscale(1") != NULL) n->style.filter_gray = 1;
            } else if (strcasecmp(p, "gap") == 0) {
                int pct = 0;
                n->style.gap = (int16_t)clamp_px(parse_len(&v, &pct), 0, 64);
                n->style.gap_set = 1;
            } else if (strcasecmp(p, "grid-template-columns") == 0) {
                int cols = 0;
                const char *q = v;
                while (*q) {
                    if ((*q >= '0' && *q <= '9')) {
                        cols++;
                        while (*q != 0 && *q != ' ') q++;
                    } else {
                        q++;
                    }
                }
                if (cols > 0 && cols <= 8)
                    n->style.grid_cols = (uint8_t)cols;
            } else if (strcasecmp(p, "width") == 0) {
                int pct = 0;
                int w = parse_len(&v, &pct);
                if (w > 0 && w < 4096) {
                    n->style.width = (int16_t)w;
                    n->style.width_is_pct = (uint8_t)pct;
                    n->style.width_set = 1;
                }
            }
        }
        p = semi != NULL ? semi + 1 : NULL;
    }
    (void)end;
}

static void apply_computed(S2M_Node *n, const css_computed_style *st)
{
    S2M_Style *s = &n->style;
    const S2M_Style *ps = NULL;
    css_color color;
    css_fixed len;
    css_unit unit;
    uint8_t v;
    int font_px = 16;

    if (n->parent != NULL && n->parent->type == S2M_NODE_ELEM)
        ps = &n->parent->style;
    if (ps != NULL) {
        s->color = ps->color;
        s->bold = ps->bold;
        s->italic = ps->italic;
        s->underline = ps->underline;
        s->pre = ps->pre;
        s->scale = ps->scale;
        s->align = ps->align;
    }

    if (css_computed_color(st, &color) == CSS_COLOR_COLOR)
        s->color = color & 0xFFFFFFu;

    if (css_computed_background_color(st, &color) == CSS_BACKGROUND_COLOR_COLOR &&
        (color >> 24) != 0) {
        s->bg = color & 0xFFFFFFu;
        s->bg_set = 1;
    }

    if (css_computed_font_size(st, &len, &unit) == CSS_FONT_SIZE_DIMENSION) {
        font_px = clamp_px(unit_px(len, unit, 16, g_viewport_w), 8, 64);
        s->scale = font_px >= 19 ? 2 : 1;
    }

    apply_box(s, st, font_px);

    v = css_computed_font_weight(st);
    if (v != CSS_FONT_WEIGHT_INHERIT)
        s->bold = (v == CSS_FONT_WEIGHT_BOLD || v == CSS_FONT_WEIGHT_BOLDER ||
                   v >= CSS_FONT_WEIGHT_600);

    v = css_computed_font_style(st);
    if (v != CSS_FONT_STYLE_INHERIT)
        s->italic = (v == CSS_FONT_STYLE_ITALIC || v == CSS_FONT_STYLE_OBLIQUE);

    v = css_computed_text_decoration(st);
    if (v != CSS_TEXT_DECORATION_INHERIT)
        s->underline = (v & CSS_TEXT_DECORATION_UNDERLINE) != 0;

    v = css_computed_text_align(st);
    if (v != CSS_TEXT_ALIGN_INHERIT) {
        if (v == CSS_TEXT_ALIGN_CENTER || v == CSS_TEXT_ALIGN_LIBCSS_CENTER)
            s->align = 1;
        else if (v == CSS_TEXT_ALIGN_RIGHT)
            s->align = 2;
        else if (v == CSS_TEXT_ALIGN_LEFT || v == CSS_TEXT_ALIGN_LIBCSS_LEFT)
            s->align = 0;
    }

    v = css_computed_white_space(st);
    if (v != CSS_WHITE_SPACE_INHERIT)
        s->pre = (v == CSS_WHITE_SPACE_PRE || v == CSS_WHITE_SPACE_PRE_WRAP ||
                  v == CSS_WHITE_SPACE_PRE_LINE);

    v = css_computed_display(st, n->parent == NULL ||
                                   n->parent->type == S2M_NODE_DOC);
    s->display_none = (v == CSS_DISPLAY_NONE);
    s->display_block = (v == CSS_DISPLAY_BLOCK ||
                        v == CSS_DISPLAY_LIST_ITEM ||
                        v == CSS_DISPLAY_TABLE ||
                        v == CSS_DISPLAY_FLEX ||
                        v == CSS_DISPLAY_GRID);
    s->is_flex = (v == CSS_DISPLAY_FLEX ||
                  v == CSS_DISPLAY_INLINE_FLEX ||
                  v == CSS_DISPLAY_GRID);
    s->list_none = (css_computed_list_style_type(st) ==
                    CSS_LIST_STYLE_TYPE_NONE);

    v = css_computed_visibility(st);
    if (v != CSS_VISIBILITY_INHERIT &&
        (v == CSS_VISIBILITY_HIDDEN || v == CSS_VISIBILITY_COLLAPSE))
        s->display_none = 1;

    v = css_computed_position(st);
    if (v == CSS_POSITION_RELATIVE) s->position = 1;
    else if (v == CSS_POSITION_ABSOLUTE) s->position = 2;
    else if (v == CSS_POSITION_FIXED) s->position = 3;

    v = css_computed_top(st, &len, &unit);
    if (v == CSS_TOP_SET) {
        s->pos_t = (int16_t)clamp_px(unit_px(len, unit, font_px, g_viewport_w), -2000, 2000);
        s->pos_t_set = 1;
    }
    v = css_computed_left(st, &len, &unit);
    if (v == CSS_TOP_SET) {
        s->pos_l = (int16_t)clamp_px(unit_px(len, unit, font_px, g_viewport_w), -2000, 2000);
        s->pos_l_set = 1;
    }
    v = css_computed_right(st, &len, &unit);
    if (v == CSS_TOP_SET) {
        s->pos_r = (int16_t)clamp_px(unit_px(len, unit, font_px, g_viewport_w), -2000, 2000);
        s->pos_r_set = 1;
    }
    v = css_computed_bottom(st, &len, &unit);
    if (v == CSS_TOP_SET) {
        s->pos_b = (int16_t)clamp_px(unit_px(len, unit, font_px, g_viewport_w), -2000, 2000);
        s->pos_b_set = 1;
    }
    v = css_computed_width(st, &len, &unit);
    if (v == CSS_WIDTH_SET) {
        int pct = (unit == CSS_UNIT_PCT);
        int w = unit_px(len, unit, font_px, g_viewport_w);
        if (w > 0 && w < 4096) {
            s->width = (int16_t)w;
            s->width_is_pct = (uint8_t)pct;
            s->width_set = 1;
        }
    }
    if (css_computed_opacity(st, &len) == CSS_OPACITY_SET) {
        int op = FIXTOINT(len * 255);
        s->opacity = (uint8_t)clamp_px(op, 0, 255);
    }
    v = css_computed_flex_wrap(st);
    s->flex_wrap = (v == CSS_FLEX_WRAP_WRAP || v == CSS_FLEX_WRAP_WRAP_REVERSE);
    v = css_computed_align_items(st);
    s->align_center = (v == CSS_ALIGN_ITEMS_CENTER);
    v = css_computed_justify_content(st);
    if (v == CSS_JUSTIFY_CONTENT_CENTER) s->justify = 1;
    else if (v == CSS_JUSTIFY_CONTENT_FLEX_END) s->justify = 2;
    else if (v == CSS_JUSTIFY_CONTENT_SPACE_BETWEEN ||
             v == CSS_JUSTIFY_CONTENT_SPACE_AROUND ||
             v == CSS_JUSTIFY_CONTENT_SPACE_EVENLY) s->justify = 3;
    {
        int32_t z = 0;
        if (css_computed_z_index(st, &z) == CSS_Z_INDEX_SET)
            s->z_index = (uint8_t)clamp_px((int)z, 0, 255);
    }
    s->is_grid = (css_computed_display(st, false) == CSS_DISPLAY_GRID);

    v = css_computed_line_height(st, &len, &unit);
    if (v == CSS_LINE_HEIGHT_DIMENSION) {
        int px = unit_px(len, unit, font_px, g_viewport_w);
        if (px >= 10 && px <= 96) {
            s->line_height = (int16_t)px;
            s->line_height_set = 1;
        }
    } else if (v == CSS_LINE_HEIGHT_NUMBER) {
        int px = (int)(FIXTOFLT(len) * font_px);
        if (px >= 10 && px <= 96) {
            s->line_height = (int16_t)px;
            s->line_height_set = 1;
        }
    }
    v = css_computed_text_transform(st);
    if (v == CSS_TEXT_TRANSFORM_UPPERCASE) s->text_transform = 1;
    else if (v == CSS_TEXT_TRANSFORM_LOWERCASE) s->text_transform = 2;
    else if (v == CSS_TEXT_TRANSFORM_CAPITALIZE) s->text_transform = 3;
}

static void style_tree(CssCtx *c, css_select_ctx *ctx, const css_unit_ctx *unit,
                       const css_media *media, S2M_Node *n)
{
    S2M_Node *child;
    css_select_results *res = NULL;
    if (n == NULL)
        return;
    if (n->type == S2M_NODE_ELEM) {
        css_error err = css_select_style(ctx, n, unit, media, NULL, &kHandler,
                                        c, &res);
        if (err == CSS_OK && res != NULL &&
            res->styles[CSS_PSEUDO_ELEMENT_NONE] != NULL) {
            apply_computed(n, res->styles[CSS_PSEUDO_ELEMENT_NONE]);
        }
        s2m_apply_presentational(n);
        apply_extra_style(n);
    }
    /* Recurse while the parent's computed style is still alive: libcss
       resolves inheritance through the parent's node data. */
    for (child = n->first; child != NULL; child = child->next) {
        if (child->type == S2M_NODE_TEXT)
            child->style = n->style;
        else
            style_tree(c, ctx, unit, media, child);
    }
    if (res != NULL)
        css_select_results_destroy(res);
}

static int ci_contains(const char *hay, const char *needle)
{
    size_t nl = strlen(needle);
    const char *p;
    for (p = hay; *p; ++p) {
        size_t i;
        int ok = 1;
        for (i = 0; i < nl; ++i) {
            char a = p[i], b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) { ok = 0; break; }
        }
        if (ok)
            return 1;
    }
    return 0;
}

static int append_css(css_stylesheet *sheet, const unsigned char *data,
                      int len)
{
    css_error e = css_stylesheet_append_data(sheet, data, (size_t)len);
    return e == CSS_OK || e == CSS_NEEDDATA;
}

static int load_links(S2M_Node *n, const char *base, css_stylesheet *sheet,
                      S2M_CssLoader loader, void *user, int *total,
                      int *count)
{
    S2M_Node *child;
    int any = 0;
    if (n == NULL)
        return 0;
    for (child = n->first; child != NULL; child = child->next) {
        if (child->type == S2M_NODE_ELEM && child->tag == S2M_TAG_LINK) {
            const char *rel = s2m_attr_cstr(child, "rel");
            const char *href = s2m_attr_cstr(child, "href");
            if (rel != NULL && href != NULL && href[0] != 0 &&
                ci_contains(rel, "stylesheet") && *count < 4 &&
                *total < 256 * 1024) {
                unsigned char *data = NULL;
                int len = 0;
                if (loader(href, base, &data, &len, user) == 0 &&
                    data != NULL && len > 0 && *total + len <= 256 * 1024) {
                    if (append_css(sheet, data, len)) {
                        *total += len;
                        (*count)++;
                        any = 1;
                    }
                }
                free(data);
            }
        }
        any |= load_links(child, base, sheet, loader, user, total, count);
    }
    return any;
}

static css_stylesheet *new_sheet(int lenient)
{
    css_stylesheet_params p;
    css_stylesheet *sheet = NULL;
    memset(&p, 0, sizeof(p));
    p.params_version = CSS_STYLESHEET_PARAMS_VERSION_1;
    p.level = CSS_LEVEL_DEFAULT;
    p.charset = "UTF-8";
    p.url = "";
    p.title = "";
    p.allow_quirks = lenient ? true : false;
    p.inline_style = false;
    p.resolve = resolve_url;
    {
        css_error e = css_stylesheet_create(&p, &sheet);
        if (e != CSS_OK) {
                return NULL;
        }
    }
    return sheet;
}

static css_stylesheet *make_sheet(const char *css, int len, int lenient)
{
    css_stylesheet *sheet = new_sheet(lenient);
    if (sheet == NULL)
        return NULL;
    {
        css_error e = css_stylesheet_append_data(sheet, (const uint8_t *)css,
                                                 (size_t)len);
        if (e != CSS_OK && e != CSS_NEEDDATA) {
                css_stylesheet_destroy(sheet);
            return NULL;
        }
        e = css_stylesheet_data_done(sheet);
        if (e != CSS_OK) {
                css_stylesheet_destroy(sheet);
            return NULL;
        }
    }
    return sheet;
}

static void walk_build(CssCtx *c, S2M_Node *n)
{
    S2M_Node *child;
    for (child = n->first; child != NULL; child = child->next) {
        if (child->type == S2M_NODE_ELEM)
            info_build(c, child);
        walk_build(c, child);
    }
}

static void walk_cleanup(CssCtx *c, S2M_Node *n)
{
    S2M_Node *child;
    for (child = n->first; child != NULL; child = child->next) {
        if (child->type == S2M_NODE_ELEM) {
            info_free(child);
            if (child->css_node_data != NULL) {
                css_libcss_node_data_handler(&kHandler, CSS_NODE_DELETED, c,
                                             child, NULL,
                                             child->css_node_data);
                child->css_node_data = NULL;
            }
        }
        walk_cleanup(c, child);
    }
}

int s2m_css_apply(S2M_Document *doc, int width, S2M_CssLoader loader,
                  void *user)
{
    CssCtx c;
    css_stylesheet *ua = NULL;
    css_stylesheet *author = NULL;
    css_select_ctx *ctx = NULL;
    css_unit_ctx unit;
    css_media media;
    S2M_Node *n;
    int i, rc = -1, any = 0, total = 0, count = 0;

    if (doc == NULL || doc->root == NULL)
        return 0;

    memset(&c, 0, sizeof(c));
    c.doc = doc;

    for (i = 0; i < S2M_TAG_MAX; ++i) {
        const char *name = s2m_tag_name((uint16_t)i);
        if (lwc_intern_string(name, strlen(name), &c.tags[i]) != lwc_error_ok)
            goto out;
    }

    author = new_sheet(1);
    if (author == NULL)
        goto out;

    if (loader != NULL)
        any |= load_links(doc->root, doc->url.p, author, loader, user,
                          &total, &count);
    for (i = 0; i < doc->n_css; ++i) {
        if (doc->css_blocks[i].len > 0 &&
            append_css(author, (const unsigned char *)doc->css_blocks[i].p,
                       doc->css_blocks[i].len)) {
            any = 1;
            total += doc->css_blocks[i].len;
        }
    }
    if (!any) {
        css_stylesheet_destroy(author);
        author = NULL;
        rc = 0;
        goto out;
    }
    {
        css_error e = css_stylesheet_data_done(author);
        if (e != CSS_OK && e != CSS_IMPORTS_PENDING) {
            css_stylesheet_destroy(author);
            author = NULL;
            goto out;
        }
    }

    ua = make_sheet(kUaCss, (int)strlen(kUaCss), 0);
    if (ua == NULL)
        goto out;

    if (css_select_ctx_create(&ctx) != CSS_OK)
        goto out;
    if (css_select_ctx_append_sheet(ctx, ua, CSS_ORIGIN_UA, "screen") != CSS_OK)
        goto out;
    if (css_select_ctx_append_sheet(ctx, author, CSS_ORIGIN_AUTHOR,
                                    "screen") != CSS_OK)
        goto out;

    walk_build(&c, doc->root);

    memset(&unit, 0, sizeof(unit));
    unit.viewport_width = INTTOFIX(width);
    g_viewport_w = width > 0 ? width : 640;
    unit.viewport_height = INTTOFIX(480);
    unit.font_size_default = INTTOFIX(16);
    unit.font_size_minimum = INTTOFIX(8);
    unit.device_dpi = INTTOFIX(96);

    memset(&media, 0, sizeof(media));
    media.type = CSS_MEDIA_SCREEN;
    media.width = INTTOFIX(width);
    media.height = INTTOFIX(480);
    media.color = INTTOFIX(24);
    media.grid = 0;

    for (n = doc->root->first; n != NULL; n = n->next) {
        if (n->type == S2M_NODE_ELEM)
            style_tree(&c, ctx, &unit, &media, n);
    }
    rc = 0;

out:
    walk_cleanup(&c, doc->root);
    for (i = 0; i < S2M_TAG_MAX; ++i)
        if (c.tags[i] != NULL)
            lwc_string_unref(c.tags[i]);
    if (ctx != NULL)
        css_select_ctx_destroy(ctx);
    if (author != NULL)
        css_stylesheet_destroy(author);
    if (ua != NULL)
        css_stylesheet_destroy(ua);
    return rc;
}
