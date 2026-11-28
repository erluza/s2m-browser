#include "s2m.h"
#include "../src/demo_images.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

static S2M_Node *find_tag(S2M_Node *n, int tag)
{
    S2M_Node *c;
    if (n == NULL)
        return NULL;
    if (n->type == S2M_NODE_ELEM && n->tag == tag)
        return n;
    for (c = n->first; c != NULL; c = c->next) {
        S2M_Node *r = find_tag(c, tag);
        if (r != NULL)
            return r;
    }
    return NULL;
}

int main(void)
{
    char lat[64];
    S2M_Arena arena;
    S2M_Document doc;
    S2M_Layout *layout;
    static unsigned char page[1024 * 1024];
    const char *html =
        "<html><head><title>Hola &amp; adiós</title>"
        "<script>alert('x')</script></head>"
        "<body><h1>Cabecera</h1>"
        "<p>Texto <b>negrita</b> y <a href=\"/x\">un enlace</a>.</p>"
        "<ul><li>uno</li><li>dos</li></ul>"
        "<p>PalabraLargaSinEspaciosQueDebeCortarseEnVariasLineas</p></body></html>";
    S2M_Node *a;
    S2M_Node *p;
    char out[256];

    s2m_utf8_to_latin1("rápido", 7, lat, (int)sizeof(lat));
    CHECK(strcmp(lat, "r\xE1pido") == 0);

    s2m_arena_init(&arena, page, sizeof(page));
    CHECK(s2m_html_parse(&doc, &arena, html, (int)strlen(html), "test://x") == 0);
    CHECK(doc.title.len == 12);
    CHECK(memcmp(doc.title.p, "Hola & adi\xF3s", 12) == 0);
    CHECK(doc.nodes > 10);
    a = find_tag(doc.root, S2M_TAG_A);
    CHECK(a != NULL);
    CHECK(a != NULL && strcmp(s2m_attr_cstr(a, "href"), "/x") == 0);
    p = find_tag(doc.root, S2M_TAG_P);
    CHECK(p != NULL);

    layout = (S2M_Layout *)malloc(sizeof(S2M_Layout));
    CHECK(layout != NULL);
    s2m_layout(&doc, layout, 320);
    CHECK(layout->height > 0);
    CHECK(layout->nruns > 5);
    CHECK(layout->nlinks >= 1);
    CHECK(layout->truncated == 0);
    if (layout->nlinks > 0)
        CHECK(strcmp(layout->links[0].href.p, "/x") == 0);
    {
        int i, chunks = 0;
        for (i = 0; i < layout->nruns; ++i) {
            S2M_Str t = layout->runs[i].text;
            if (t.len == 38 && memcmp(t.p, "PalabraLargaSinEspaciosQueDebeCortarse", 38) == 0)
                chunks++;
            if (t.len == 14 && memcmp(t.p, "EnVariasLineas", 14) == 0)
                chunks++;
        }
        CHECK(chunks == 2);
    }

    CHECK(s2m_url_join("http://example.com/a/b.html", "../c?x=1", out,
                       (int)sizeof(out)) == 0);
    CHECK(strcmp(out, "http://example.com/c?x=1") == 0);
    CHECK(s2m_url_join("http://example.com/a/b.html", "/root", out,
                       (int)sizeof(out)) == 0);
    CHECK(strcmp(out, "http://example.com/root") == 0);
    CHECK(s2m_url_join("http://example.com/a/b.html", "c.html", out,
                       (int)sizeof(out)) == 0);
    CHECK(strcmp(out, "http://example.com/a/c.html") == 0);

    {
        S2M_Arena ia;
        S2M_Document id;
        static unsigned char ibuf[128 * 1024];
        uint32_t *ipx = NULL;
        int iw = 0, ih = 0;
        s2m_arena_init(&ia, ibuf, sizeof(ibuf));
        memset(&id, 0, sizeof(id));
        id.arena = &ia;
        CHECK(s2m_image_decode(&id, s2m_demo_logo, s2m_demo_logo_len,
                               &ipx, &iw, &ih) == 0);
        CHECK(iw == 96 && ih == 96);
        CHECK(ipx != NULL);
    }

    CHECK(s2m_streq(s2m_str("abc", 3), "abc"));
    CHECK(s2m_str_ieq(s2m_str("HREF", 4), "href"));
    CHECK(!s2m_streq(s2m_str("abc", 3), "abd"));

    free(layout);
    if (failures) {
        fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
