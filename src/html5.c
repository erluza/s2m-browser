/*
 * HTML5 parsing via NetSurf's MIT-licensed Hubbub tree builder.
 *
 * Hubbub builds a tree through callbacks; this file materializes it in
 * S2M's arena as S2M_Node elements/text. If parsing fails, the caller
 * falls back to the legacy S2M tokenizer.
 */
#include "s2m.h"

#include <hubbub/parser.h>
#include <hubbub/tree.h>

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define H5_MAX_NODES 20000
#define H5_MAX_CSS_BLOCK (64 * 1024)

typedef struct H5Ctx {
    S2M_Arena *a;
    S2M_Document *doc;
    S2M_Node *root;
    int failed;
    int oom;
    char encoding[64];
} H5Ctx;

static S2M_Node *h5_node(H5Ctx *c, S2M_NodeType type, uint16_t tag)
{
    S2M_Node *n;
    if (c->failed || c->doc->nodes >= H5_MAX_NODES) {
        c->failed = 1;
        c->oom = 1;
        return NULL;
    }
    n = (S2M_Node *)s2m_arena_alloc(c->a, sizeof(S2M_Node));
    if (n == NULL) {
        c->failed = 1;
        c->oom = 1;
        return NULL;
    }
    n->type = type;
    n->tag = tag;
    c->doc->nodes++;
    return n;
}

static S2M_Str h5_string(H5Ctx *c, const uint8_t *ptr, size_t len)
{
    char *buf;
    int n;
    S2M_Str s = { "", 0 };
    if (c->failed || ptr == NULL || len == 0)
        return s;
    if (len > 1024 * 1024)
        len = 1024 * 1024;
    buf = (char *)s2m_arena_alloc(c->a, len + 1);
    if (buf == NULL) {
        c->failed = 1;
        return s;
    }
    n = s2m_utf8_to_latin1((const char *)ptr, (int)len, buf, (int)len + 1);
    s.p = buf;
    s.len = n;
    return s;
}

static void h5_detach(S2M_Node *n)
{
    S2M_Node *p;
    if (n == NULL || n->parent == NULL)
        return;
    p = n->parent;
    if (n->prev != NULL)
        n->prev->next = n->next;
    else
        p->first = n->next;
    if (n->next != NULL)
        n->next->prev = n->prev;
    else
        p->last = n->prev;
    n->parent = NULL;
    n->prev = NULL;
    n->next = NULL;
}

static void h5_link(S2M_Node *parent, S2M_Node *child, S2M_Node *before)
{
    if (parent == NULL || child == NULL)
        return;
    h5_detach(child);
    child->parent = parent;
    if (before == NULL) {
        child->prev = parent->last;
        child->next = NULL;
        if (parent->last != NULL)
            parent->last->next = child;
        else
            parent->first = child;
        parent->last = child;
    } else {
        child->next = before;
        child->prev = before->prev;
        if (before->prev != NULL)
            before->prev->next = child;
        else
            parent->first = child;
        before->prev = child;
    }
    if (child->type == S2M_NODE_ELEM) {
        child->style = parent->style;
        s2m_apply_defaults(child);
    } else {
        child->style = parent->style;
    }
}

static void h5_add_attr(H5Ctx *c, S2M_Node *n, const hubbub_attribute *a)
{
    S2M_Attr *attr;
    if (c->failed || n == NULL || a == NULL)
        return;
    attr = (S2M_Attr *)s2m_arena_alloc(c->a, sizeof(S2M_Attr));
    if (attr == NULL) {
        c->failed = 1;
        return;
    }
    attr->name = h5_string(c, a->name.ptr, a->name.len);
    attr->value = h5_string(c, a->value.ptr, a->value.len);
    attr->next = n->attrs;
    n->attrs = attr;
}

static hubbub_error h5_create_comment(void *ctx, const hubbub_string *data,
                                      void **result)
{
    H5Ctx *c = (H5Ctx *)ctx;
    S2M_Node *n = h5_node(c, S2M_NODE_TEXT, 0);
    (void)data;
    if (n == NULL)
        return HUBBUB_NOMEM;
    n->text = s2m_str("", 0);
    *result = n;
    return HUBBUB_OK;
}

static hubbub_error h5_create_doctype(void *ctx, const hubbub_doctype *doctype,
                                      void **result)
{
    H5Ctx *c = (H5Ctx *)ctx;
    S2M_Node *n = h5_node(c, S2M_NODE_TEXT, 0);
    (void)doctype;
    if (n == NULL)
        return HUBBUB_NOMEM;
    n->text = s2m_str("", 0);
    *result = n;
    return HUBBUB_OK;
}

static hubbub_error h5_create_element(void *ctx, const hubbub_tag *tag,
                                      void **result)
{
    H5Ctx *c = (H5Ctx *)ctx;
    S2M_Node *n;
    uint16_t id;
    uint32_t i;
    if (tag == NULL || tag->name.ptr == NULL) {
        c->failed = 1;
        return HUBBUB_BADPARM;
    }
    id = s2m_tag_from_name((const char *)tag->name.ptr, (int)tag->name.len);
    n = h5_node(c, S2M_NODE_ELEM, id);
    if (n == NULL)
        return HUBBUB_NOMEM;
    if (id == S2M_TAG_UNKNOWN) {
        n->name = h5_string(c, tag->name.ptr, tag->name.len);
        if (c->failed)
            return HUBBUB_NOMEM;
    }
    for (i = 0; i < tag->n_attributes; ++i)
        h5_add_attr(c, n, &tag->attributes[i]);
    if (c->failed)
        return HUBBUB_NOMEM;
    *result = n;
    return HUBBUB_OK;
}

static hubbub_error h5_create_text(void *ctx, const hubbub_string *data,
                                   void **result)
{
    H5Ctx *c = (H5Ctx *)ctx;
    S2M_Node *n = h5_node(c, S2M_NODE_TEXT, 0);
    if (n == NULL)
        return HUBBUB_NOMEM;
    n->text = h5_string(c, data != NULL ? data->ptr : NULL,
                        data != NULL ? data->len : 0);
    if (c->failed)
        return HUBBUB_NOMEM;
    *result = n;
    return HUBBUB_OK;
}

static hubbub_error h5_ref_node(void *ctx, void *node)
{
    (void)ctx;
    (void)node;
    return HUBBUB_OK;
}

static hubbub_error h5_unref_node(void *ctx, void *node)
{
    (void)ctx;
    (void)node;
    return HUBBUB_OK;
}

static hubbub_error h5_append_child(void *ctx, void *parent, void *child,
                                    void **result)
{
    H5Ctx *c = (H5Ctx *)ctx;
    if (parent == NULL || child == NULL || c->failed)
        return c->failed ? HUBBUB_NOMEM : HUBBUB_BADPARM;
    h5_link((S2M_Node *)parent, (S2M_Node *)child, NULL);
    *result = child;
    return c->failed ? HUBBUB_NOMEM : HUBBUB_OK;
}

static hubbub_error h5_insert_before(void *ctx, void *parent, void *child,
                                     void *ref_child, void **result)
{
    H5Ctx *c = (H5Ctx *)ctx;
    S2M_Node *p = (S2M_Node *)parent;
    S2M_Node *ref = (S2M_Node *)ref_child;
    if (parent == NULL || child == NULL || c->failed)
        return c->failed ? HUBBUB_NOMEM : HUBBUB_BADPARM;
    if (ref == NULL || ref->parent != p)
        h5_link(p, (S2M_Node *)child, NULL);
    else
        h5_link(p, (S2M_Node *)child, ref);
    *result = child;
    return c->failed ? HUBBUB_NOMEM : HUBBUB_OK;
}

static hubbub_error h5_remove_child(void *ctx, void *parent, void *child,
                                    void **result)
{
    H5Ctx *c = (H5Ctx *)ctx;
    (void)parent;
    if (child == NULL)
        return HUBBUB_BADPARM;
    h5_detach((S2M_Node *)child);
    *result = child;
    return c->failed ? HUBBUB_NOMEM : HUBBUB_OK;
}

static S2M_Node *h5_clone(H5Ctx *c, S2M_Node *n, bool deep)
{
    S2M_Node *copy;
    S2M_Attr *a;
    S2M_Node *ch;
    if (n == NULL)
        return NULL;
    copy = h5_node(c, n->type, n->tag);
    if (copy == NULL)
        return NULL;
    copy->style = n->style;
    copy->text = n->text;
    copy->name = n->name;
    for (a = n->attrs; a != NULL; a = a->next) {
        S2M_Attr *na = (S2M_Attr *)s2m_arena_alloc(c->a, sizeof(S2M_Attr));
        if (na == NULL) {
            c->failed = 1;
            return NULL;
        }
        na->name = a->name;
        na->value = a->value;
        na->next = copy->attrs;
        copy->attrs = na;
    }
    if (deep) {
        for (ch = n->first; ch != NULL; ch = ch->next) {
            S2M_Node *cc = h5_clone(c, ch, true);
            if (cc == NULL)
                return NULL;
            h5_link(copy, cc, NULL);
        }
    }
    return copy;
}

static hubbub_error h5_clone_node(void *ctx, void *node, bool deep,
                                  void **result)
{
    H5Ctx *c = (H5Ctx *)ctx;
    S2M_Node *n = h5_clone(c, (S2M_Node *)node, deep);
    if (n == NULL)
        return HUBBUB_NOMEM;
    *result = n;
    return HUBBUB_OK;
}

static hubbub_error h5_reparent_children(void *ctx, void *node,
                                         void *new_parent)
{
    H5Ctx *c = (H5Ctx *)ctx;
    S2M_Node *from = (S2M_Node *)node;
    S2M_Node *to = (S2M_Node *)new_parent;
    S2M_Node *ch;
    S2M_Node *next;
    if (from == NULL || to == NULL)
        return HUBBUB_BADPARM;
    ch = from->first;
    while (ch != NULL) {
        next = ch->next;
        h5_link(to, ch, NULL);
        ch = next;
    }
    return c->failed ? HUBBUB_NOMEM : HUBBUB_OK;
}

static hubbub_error h5_get_parent(void *ctx, void *node, bool element_only,
                                  void **result)
{
    S2M_Node *p;
    (void)ctx;
    if (node == NULL)
        return HUBBUB_BADPARM;
    p = ((S2M_Node *)node)->parent;
    if (element_only && (p == NULL || p->type != S2M_NODE_ELEM))
        p = NULL;
    *result = p;
    return HUBBUB_OK;
}

static hubbub_error h5_has_children(void *ctx, void *node, bool *result)
{
    (void)ctx;
    if (node == NULL)
        return HUBBUB_BADPARM;
    *result = ((S2M_Node *)node)->first != NULL;
    return HUBBUB_OK;
}

static hubbub_error h5_form_associate(void *ctx, void *form, void *node)
{
    (void)ctx;
    (void)form;
    (void)node;
    return HUBBUB_OK;
}

static hubbub_error h5_add_attributes(void *ctx, void *node,
                                      const hubbub_attribute *attrs,
                                      uint32_t n)
{
    H5Ctx *c = (H5Ctx *)ctx;
    uint32_t i;
    for (i = 0; i < n; ++i)
        h5_add_attr(c, (S2M_Node *)node, &attrs[i]);
    return c->failed ? HUBBUB_NOMEM : HUBBUB_OK;
}

static hubbub_error h5_set_quirks(void *ctx, hubbub_quirks_mode mode)
{
    (void)ctx;
    (void)mode;
    return HUBBUB_OK;
}

static hubbub_error h5_encoding_change(void *ctx, const char *encname)
{
    H5Ctx *c = (H5Ctx *)ctx;
    if (encname != NULL)
        snprintf(c->encoding, sizeof(c->encoding), "%s", encname);
    return HUBBUB_ENCODINGCHANGE;
}

static hubbub_error h5_complete_script(void *ctx, void *script)
{
    (void)ctx;
    (void)script;
    return HUBBUB_OK;
}

static hubbub_tree_handler kH5Handler = {
    .create_comment = h5_create_comment,
    .create_doctype = h5_create_doctype,
    .create_element = h5_create_element,
    .create_text = h5_create_text,
    .ref_node = h5_ref_node,
    .unref_node = h5_unref_node,
    .append_child = h5_append_child,
    .insert_before = h5_insert_before,
    .remove_child = h5_remove_child,
    .clone_node = h5_clone_node,
    .reparent_children = h5_reparent_children,
    .get_parent = h5_get_parent,
    .has_children = h5_has_children,
    .form_associate = h5_form_associate,
    .add_attributes = h5_add_attributes,
    .set_quirks_mode = h5_set_quirks,
    .encoding_change = h5_encoding_change,
    .complete_script = h5_complete_script,
    .ctx = NULL
};

static int h5_text_len(S2M_Node *n)
{
    S2M_Node *c;
    int len = 0;
    if (n == NULL)
        return 0;
    if (n->type == S2M_NODE_TEXT)
        return n->text.len;
    for (c = n->first; c != NULL; c = c->next)
        len += h5_text_len(c);
    return len;
}

static void h5_copy_text(S2M_Node *n, char *dst, int cap, int *used)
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
        h5_copy_text(c, dst, cap, used);
}

static void h5_collect(H5Ctx *c, S2M_Node *n)
{
    S2M_Node *ch;
    for (ch = n->first; ch != NULL; ch = ch->next) {
        if (ch->type == S2M_NODE_ELEM && ch->tag == S2M_TAG_TITLE) {
            int len = h5_text_len(ch);
            if (len > 0) {
                char *buf = (char *)s2m_arena_alloc(c->a, (size_t)len + 1);
                int used = 0;
                if (buf != NULL) {
                    h5_copy_text(ch, buf, len + 1, &used);
                    c->doc->title = s2m_str(buf, used);
                }
            }
        } else if (ch->type == S2M_NODE_ELEM && ch->tag == S2M_TAG_STYLE) {
            int len = h5_text_len(ch);
            if (len > 0 && c->doc->n_css < S2M_MAX_CSS_BLOCKS) {
                char *buf = (char *)s2m_arena_alloc(c->a, (size_t)len + 1);
                int used = 0;
                if (buf != NULL) {
                    if (len > H5_MAX_CSS_BLOCK)
                        len = H5_MAX_CSS_BLOCK;
                    h5_copy_text(ch, buf, len + 1, &used);
                    c->doc->css_blocks[c->doc->n_css].p = buf;
                    c->doc->css_blocks[c->doc->n_css].len = used;
                    c->doc->n_css++;
                }
            }
        }
        h5_collect(c, ch);
    }
}

static hubbub_error h5_run(H5Ctx *c, const char *html, int len,
                           const char *enc)
{
    hubbub_parser *parser = NULL;
    hubbub_parser_optparams params;
    hubbub_tree_handler handler = kH5Handler;
    hubbub_error err;
    err = hubbub_parser_create(enc, false, &parser);
    if (err != HUBBUB_OK)
        return err;
    handler.ctx = c;
    params.tree_handler = &handler;
    err = hubbub_parser_setopt(parser, HUBBUB_PARSER_TREE_HANDLER, &params);
    if (err == HUBBUB_OK) {
        params.document_node = c->root;
        err = hubbub_parser_setopt(parser, HUBBUB_PARSER_DOCUMENT_NODE,
                                   &params);
    }
    if (err == HUBBUB_OK) {
        err = hubbub_parser_parse_chunk(parser, (const uint8_t *)html,
                                        (size_t)len);
        if (err == HUBBUB_OK || err == HUBBUB_NEEDDATA)
            err = hubbub_parser_completed(parser);
    }
    hubbub_parser_destroy(parser);
    return err;
}

int s2m_html5_parse(S2M_Document *doc, S2M_Arena *a,
                    const char *html, int len, const char *url)
{
    H5Ctx c;
    hubbub_error err;
    int attempt;
    if (doc == NULL || a == NULL || html == NULL || len < 0)
        return -1;
    memset(doc, 0, sizeof(*doc));
    doc->arena = a;
    doc->url = s2m_str_dup(a, url != NULL ? url : "",
                           url != NULL ? (int)strlen(url) : 0);
    c.a = a;
    c.doc = doc;
    c.failed = 0;
    c.oom = 0;
    c.encoding[0] = 0;
    c.root = NULL;
    for (attempt = 0; attempt < 2; ++attempt) {
        memset(doc->css_blocks, 0, sizeof(doc->css_blocks));
        doc->n_css = 0;
        doc->nodes = 0;
        c.failed = 0;
        c.root = (S2M_Node *)s2m_arena_alloc(a, sizeof(S2M_Node));
        if (c.root == NULL)
            return -1;
        c.root->type = S2M_NODE_DOC;
        c.root->style.color = 0x101010;
        c.root->style.scale = 1;
        doc->root = c.root;
        err = h5_run(&c, html, len,
                     attempt == 0 ? "UTF-8" : c.encoding);
        if (err == HUBBUB_OK && !c.failed && c.root->first != NULL)
            break;
        if (err != HUBBUB_ENCODINGCHANGE || c.encoding[0] == 0)
            return -1;
        s2m_arena_reset(a);
        doc->url = s2m_str_dup(a, url != NULL ? url : "",
                               url != NULL ? (int)strlen(url) : 0);
        doc->title.p = NULL;
        doc->title.len = 0;
        doc->root = NULL;
    }
    if (err != HUBBUB_OK || c.failed || c.root == NULL || c.root->first == NULL) {
        if (c.oom || err == HUBBUB_NOMEM)
            doc->oom = 1;
        return -1;
    }
    h5_collect(&c, c.root);
    return 0;
}

int s2m_html_parse(S2M_Document *doc, S2M_Arena *a,
                   const char *html, int len, const char *url)
{
    int rc;
    if (s2m_html5_parse(doc, a, html, len, url) == 0) {
        s2m_collect_forms(doc);
        return 0;
    }
    if (doc != NULL && doc->oom)
        return -1;
    s2m_arena_reset(a);
    rc = s2m_html_parse_legacy(doc, a, html, len, url);
    if (rc == 0 && doc->oom)
        rc = -1;
    if (rc == 0)
        s2m_collect_forms(doc);
    return rc;
}
