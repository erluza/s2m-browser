#include "s2m.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

int s2m_image_last_error;

static int image_decode_max(S2M_Document *doc, const unsigned char *data,
                            int len, uint32_t **pixels, int *w, int *h,
                            long long max_bytes)
{
    int iw = 0, ih = 0, comp = 0;
    unsigned char *rgba;
    uint32_t *dst;
    int i, n;
    s2m_image_last_error = 0;
    if (doc == NULL || data == NULL || len <= 0) {
        s2m_image_last_error = 1;
        return -1;
    }
    rgba = stbi_load_from_memory(data, len, &iw, &ih, &comp, 4);
    if (rgba == NULL) {
        s2m_image_last_error = 2;
        return -1;
    }
    if (iw <= 0 || ih <= 0 || iw > 4096 || ih > 4096) {
        s2m_image_last_error = 3;
        stbi_image_free(rgba);
        return -1;
    }
    n = iw * ih;
    if ((long long)n * 4 > max_bytes) {
        s2m_image_last_error = 4;
        stbi_image_free(rgba);
        return -1;
    }
    dst = (uint32_t *)s2m_arena_alloc(doc->arena, (size_t)n * 4);
    if (dst == NULL) {
        s2m_image_last_error = 5;
        stbi_image_free(rgba);
        return -1;
    }
    for (i = 0; i < n; ++i) {
        unsigned char r = rgba[i * 4 + 0];
        unsigned char g = rgba[i * 4 + 1];
        unsigned char b = rgba[i * 4 + 2];
        unsigned char a = rgba[i * 4 + 3];
        dst[i] = ((uint32_t)a << 24) | ((uint32_t)r << 16) |
                 ((uint32_t)g << 8) | (uint32_t)b;
    }
    stbi_image_free(rgba);
    *pixels = dst;
    *w = iw;
    *h = ih;
    return 0;
}

int s2m_image_decode(S2M_Document *doc, const unsigned char *data, int len,
                     uint32_t **pixels, int *w, int *h)
{
    return image_decode_max(doc, data, len, pixels, w, h, 2 * 1024 * 1024);
}

int s2m_image_decode_bg(S2M_Document *doc, const unsigned char *data, int len,
                        uint32_t **pixels, int *w, int *h)
{
    return image_decode_max(doc, data, len, pixels, w, h, 4 * 1024 * 1024);
}

static S2M_Node *find_tag_node(S2M_Node *n, uint16_t tag)
{
    S2M_Node *c;
    if (n == NULL)
        return NULL;
    if (n->type == S2M_NODE_ELEM && n->tag == tag)
        return n;
    for (c = n->first; c != NULL; c = c->next) {
        S2M_Node *r = find_tag_node(c, tag);
        if (r != NULL)
            return r;
    }
    return NULL;
}

static int count_image_tags(S2M_Node *n)
{
    int count = 0;
    S2M_Node *c;
    if (n == NULL)
        return 0;
    if (n->type == S2M_NODE_ELEM && n->tag == S2M_TAG_IMG)
        count++;
    for (c = n->first; c != NULL; c = c->next)
        count += count_image_tags(c);
    return count;
}

static void walk_images(S2M_Document *doc, S2M_Node *n, const char *base,
                        S2M_ImageLoader loader, void *user, int *count,
                        size_t *bytes)
{
    S2M_Node *c;
    if (n == NULL)
        return;
    if (n->type == S2M_NODE_ELEM && n->tag == S2M_TAG_IMG &&
        n->img_pixels == NULL) {
        const char *src = s2m_attr_cstr(n, "src");
        if (*count < 4 && *bytes < 2 * 1024 * 1024 &&
            src != NULL && *src != 0 &&
            strncasecmp(src, "data:", 5) != 0) {
            unsigned char *data = NULL;
            int len = 0;
            int lr = -1;
            if (loader != NULL)
                lr = loader(src, base, &data, &len, user);
            if (loader == NULL) {
                s2m_image_last_error = 10;
            } else if (lr != 0) {
                s2m_image_last_error = 11;
            } else if (data == NULL || len <= 0) {
                s2m_image_last_error = 12;
            } else {
                uint32_t *px = NULL;
                int iw = 0, ih = 0;
                if (*count < 4 && *bytes < 2 * 1024 * 1024 &&
                    s2m_image_decode(doc, data, len, &px, &iw, &ih) == 0) {
                    n->img_pixels = px;
                    n->img_w = iw;
                    n->img_h = ih;
                    (*count)++;
                    *bytes += (size_t)iw * (size_t)ih * 4;
                }
            }
            free(data);
        }
    }
    for (c = n->first; c != NULL; c = c->next)
        walk_images(doc, c, base, loader, user, count, bytes);
}

int s2m_load_images(S2M_Document *doc, const char *base,
                    S2M_ImageLoader loader, void *user)
{
    int count = 0;
    size_t bytes = 0;
    S2M_Node *body;
    if (doc == NULL || doc->root == NULL)
        return -1;
    if (count_image_tags(doc->root) > 64) {
        doc->too_heavy = 1;
        return 0;
    }
    body = find_tag_node(doc->root, S2M_TAG_BODY);
    if (body != NULL && loader != NULL) {
        const char *bg = s2m_attr_cstr(body, "background");
        if (bg != NULL && *bg != 0 && strncasecmp(bg, "data:", 5) != 0) {
            unsigned char *data = NULL;
            int len = 0;
            if (loader(bg, base != NULL ? base : "", &data, &len, user) == 0 &&
                data != NULL && len > 0) {
                uint32_t *px = NULL;
                int iw = 0, ih = 0;
                if (s2m_image_decode_bg(doc, data, len, &px, &iw, &ih) == 0) {
                    doc->bg_pixels = px;
                    doc->bg_w = iw;
                    doc->bg_h = ih;
                }
            }
            free(data);
        }
    }
    walk_images(doc, doc->root, base != NULL ? base : "", loader, user,
                &count, &bytes);
    return count;
}
