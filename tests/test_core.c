#include "s2m.h"
#include "../src/demo_images.h"
#include "../src/route.h"
#include "../src/settings.h"
#include "../src/textinput.h"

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

static S2M_Node *find_class(S2M_Node *n, const char *cls)
{
    S2M_Node *c;
    if (n == NULL)
        return NULL;
    if (n->type == S2M_NODE_ELEM) {
        const char *v = s2m_attr_cstr(n, "class");
        if (v != NULL && strstr(v, cls) != NULL)
            return n;
    }
    for (c = n->first; c != NULL; c = c->next) {
        S2M_Node *r = find_class(c, cls);
        if (r != NULL)
            return r;
    }
    return NULL;
}

static int count_tag(S2M_Node *n, int tag)
{
    S2M_Node *c;
    int count = 0;
    if (n == NULL)
        return 0;
    if (n->type == S2M_NODE_ELEM && n->tag == tag)
        count++;
    for (c = n->first; c != NULL; c = c->next)
        count += count_tag(c, tag);
    return count;
}

static S2M_Node *find_name(S2M_Node *n, const char *name)
{
    S2M_Node *c;
    if (n == NULL)
        return NULL;
    if (n->type == S2M_NODE_ELEM && n->name.len > 0 &&
        (int)strlen(name) == n->name.len &&
        memcmp(n->name.p, name, (size_t)n->name.len) == 0)
        return n;
    for (c = n->first; c != NULL; c = c->next) {
        S2M_Node *r = find_name(c, name);
        if (r != NULL)
            return r;
    }
    return NULL;
}

static int text_has_byte(S2M_Node *n, unsigned char b)
{
    S2M_Node *c;
    if (n == NULL)
        return 0;
    if (n->type == S2M_NODE_TEXT) {
        int i;
        for (i = 0; i < n->text.len; ++i)
            if ((unsigned char)n->text.p[i] == b)
                return 1;
    }
    for (c = n->first; c != NULL; c = c->next)
        if (text_has_byte(c, b))
            return 1;
    return 0;
}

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

    {
        S2M_TextInput t;
        s2m_text_init(&t, "http://example.com/");
        CHECK(t.len == 19);
        t.cursor = t.len;
        s2m_text_key(&t, S2M_KEY_CHAR, 'x', 0, 0);
        CHECK(strcmp(t.text, "http://example.com/x") == 0);
        s2m_text_key(&t, S2M_KEY_BACKSPACE, 0, 0, 0);
        CHECK(strcmp(t.text, "http://example.com/") == 0);
        s2m_text_key(&t, S2M_KEY_HOME, 0, 0, 0);
        s2m_text_key(&t, S2M_KEY_DELETE, 0, 0, 0);
        CHECK(strncmp(t.text, "ttp://", 6) == 0);
        s2m_text_key(&t, S2M_KEY_CHAR, 'h', 0, 0);
        CHECK(strncmp(t.text, "http://", 7) == 0);
        s2m_text_select_all(&t);
        s2m_text_key(&t, S2M_KEY_CHAR, 'c', 0, 1);
        s2m_text_set(&t, "");
        s2m_text_key(&t, S2M_KEY_CHAR, 'v', 0, 1);
        CHECK(t.len > 0);
    }

    {
        S2M_Profile p;
        int idx;
        s2m_profile_init(&p);
        CHECK(p.nbookmarks == 4);
        CHECK(s2m_profile_bookmark_find(&p, "http://theoldnet.com/lite") >= 0);
        CHECK(p.settings.proxy_mode == S2M_PROXY_HTTPS);
        CHECK(strcmp(p.settings.proxy, "auto") == 0);
        idx = s2m_profile_bookmark_add(&p, "Prueba", "http://example.org/");
        CHECK(idx >= 0);
        CHECK(s2m_profile_bookmark_find(&p, "http://example.org/") == idx);
        CHECK(s2m_profile_bookmark_remove(&p, idx) == 0);
        CHECK(s2m_profile_bookmark_find(&p, "http://example.org/") < 0);
        s2m_profile_history_add(&p, "http://a/");
        s2m_profile_history_add(&p, "http://b/");
        s2m_profile_history_add(&p, "http://a/");
        CHECK(p.nhistory == 2);
        CHECK(strcmp(p.history[0], "http://a/") == 0);
        s2m_profile_history_clear(&p);
        CHECK(p.nhistory == 0);
    }

    CHECK(s2m_streq(s2m_str("abc", 3), "abc"));
    CHECK(s2m_str_ieq(s2m_str("HREF", 4), "href"));
    CHECK(!s2m_streq(s2m_str("abc", 3), "abd"));

    /* Hubbub HTML5: implied p, table cells, entities and unknown tags. */
    {
        const char *h5 =
            "<style>my-box{color:#123456;font-weight:bold}</style>"
            "<p>uno<p>dos &copy; &#x1F600;"
            "<my-box>X</my-box><table><tr><td>A<td>B</table>";
        S2M_Node *mybox;
        s2m_arena_reset(&arena);
        CHECK(s2m_html_parse(&doc, &arena, h5, (int)strlen(h5),
                             "test://h5") == 0);
        CHECK(doc.n_css == 1);
        CHECK(count_tag(doc.root, S2M_TAG_P) == 2);
        CHECK(count_tag(doc.root, S2M_TAG_TD) == 2);
        CHECK(text_has_byte(doc.root, 0xA9));
        CHECK(text_has_byte(doc.root, 0x1F));
        mybox = find_name(doc.root, "my-box");
        CHECK(mybox != NULL);
        CHECK(s2m_css_apply(&doc, 640, NULL, NULL) == 0);
        if (mybox != NULL) {
            CHECK((mybox->style.color & 0xFFFFFF) == 0x123456);
            CHECK(mybox->style.bold == 1);
        }
    }

    /* CSS via libcss: selector, cascade, inline style and text inheritance. */
    {
        const char *css_html =
            "<html><head><style>"
            "h1{color:#cc0000;text-align:center;font-size:24px}"
            "p.intro{color:#0000cc;font-weight:bold}"
            ".hidden{display:none}"
            "#special{color:#aa00aa;text-decoration:underline}"
            "</style></head><body>"
            "<h1>Hola</h1><p class=\"intro\">Azul</p>"
            "<p id=\"special\">Violeta</p>"
            "<p class=\"hidden\">Oculto</p><p style=\"color:#008800\">Verde</p>"
            "</body></html>";
        S2M_Node *h1;
        S2M_Node *intro;
        S2M_Node *hidden;
        S2M_Node *inline_p;
        s2m_arena_reset(&arena);
        CHECK(s2m_html_parse(&doc, &arena, css_html,
                             (int)strlen(css_html), "test://css") == 0);
        CHECK(doc.n_css == 1);
        CHECK(s2m_css_apply(&doc, 640, NULL, NULL) == 0);
        h1 = find_tag(doc.root, S2M_TAG_H1);
        CHECK(h1 != NULL);
        if (h1 != NULL) {
            CHECK((h1->style.color & 0xFFFFFF) == 0xCC0000);
            CHECK(h1->style.align == 1);
            CHECK(h1->style.scale == 2);
        }
        intro = find_class(doc.root, "intro");
        CHECK(intro != NULL);
        if (intro != NULL) {
            CHECK((intro->style.color & 0xFFFFFF) == 0x0000CC);
            CHECK(intro->style.bold == 1);
            CHECK(intro->first != NULL && intro->first->type == S2M_NODE_TEXT);
            CHECK(intro->first != NULL &&
                  (intro->first->style.color & 0xFFFFFF) == 0x0000CC);
        }
        hidden = find_class(doc.root, "hidden");
        CHECK(hidden != NULL && hidden->style.display_none == 1);
        inline_p = find_tag(doc.root, S2M_TAG_P);
        while (inline_p != NULL && s2m_attr(inline_p, "style") == NULL)
            inline_p = NULL;
        /* The last paragraph has an inline style; find it by attribute. */
        {
            S2M_Node *n = doc.root;
            S2M_Node *found = NULL;
            while (n != NULL) {
                if (n->type == S2M_NODE_ELEM && s2m_attr(n, "style") != NULL) {
                    found = n;
                    break;
                }
                if (n->first != NULL)
                    n = n->first;
                else {
                    while (n != NULL && n->next == NULL)
                        n = n->parent;
                    n = n != NULL ? n->next : NULL;
                }
            }
            CHECK(found != NULL);
            if (found != NULL)
                CHECK((found->style.color & 0xFFFFFF) == 0x008800);
        }
    }

    /* Proxy routing & URL parsing policy tests. */
    {
        S2M_RouteUrl u;
        char err[128], host[128], port[16], ep[160], caps[128];
        int use_proxy = -1;

        CHECK(s2m_route_parse_url("https://example.com/a?x=1#frag", &u, err,
                                  (int)sizeof(err)) == 0);
        CHECK(u.is_https == 1);
        CHECK(strcmp(u.scheme, "https") == 0);
        CHECK(strcmp(u.host, "example.com") == 0);
        CHECK(strcmp(u.port, "443") == 0);
        CHECK(strcmp(u.host_hdr, "example.com") == 0);
        CHECK(strcmp(u.path, "/a?x=1") == 0);

        CHECK(s2m_route_parse_url("http://theoldnet.com:8080?q=ps2", &u, err,
                                  (int)sizeof(err)) == 0);
        CHECK(u.is_https == 0);
        CHECK(strcmp(u.port, "8080") == 0);
        CHECK(strcmp(u.host_hdr, "theoldnet.com:8080") == 0);
        CHECK(strcmp(u.path, "/?q=ps2") == 0);
        CHECK(s2m_route_parse_url("ftp://example.com/", &u, err,
                                  (int)sizeof(err)) != 0);

        CHECK(s2m_route_resolve_proxy("192.168.1.42", NULL, host,
                                      (int)sizeof(host), port,
                                      (int)sizeof(port)) == 1);
        CHECK(strcmp(host, "192.168.1.42") == 0);
        CHECK(strcmp(port, "8080") == 0);

        CHECK(s2m_route_resolve_proxy("http://10.0.0.2:9000", NULL, host,
                                      (int)sizeof(host), port,
                                      (int)sizeof(port)) == 1);
        CHECK(strcmp(host, "10.0.0.2") == 0);
        CHECK(strcmp(port, "9000") == 0);

        CHECK(s2m_route_resolve_proxy("auto", NULL, host, (int)sizeof(host),
                                      port, (int)sizeof(port)) == 0);
        CHECK(s2m_route_resolve_proxy("auto", "192.168.1.10:8080", host,
                                      (int)sizeof(host), port,
                                      (int)sizeof(port)) == 1);
        s2m_route_format_proxy("auto", "192.168.1.10:8080", ep,
                               (int)sizeof(ep));
        CHECK(strcmp(ep, "192.168.1.10:8080") == 0);

        /* OFF: HTTP direct ok, HTTPS blocked */
        CHECK(s2m_route_decide("http://info.cern.ch/", S2M_PROXY_OFF,
                               "auto", "192.168.1.10:8080", &use_proxy,
                               err, (int)sizeof(err)) == 0);
        CHECK(use_proxy == 0);
        CHECK(s2m_route_decide("https://example.com/", S2M_PROXY_OFF,
                               "auto", "192.168.1.10:8080", &use_proxy,
                               err, (int)sizeof(err)) != 0);

        /* HTTPS mode (default): HTTP direct, HTTPS via proxy */
        CHECK(s2m_route_decide("http://theoldnet.com/lite", S2M_PROXY_HTTPS,
                               "auto", NULL, &use_proxy,
                               err, (int)sizeof(err)) == 0);
        CHECK(use_proxy == 0);
        CHECK(s2m_route_decide("https://example.com/", S2M_PROXY_HTTPS,
                               "auto", NULL, &use_proxy,
                               err, (int)sizeof(err)) != 0);
        CHECK(s2m_route_decide("https://example.com/", S2M_PROXY_HTTPS,
                               "auto", "192.168.1.10:8080", &use_proxy,
                               err, (int)sizeof(err)) == 0);
        CHECK(use_proxy == 1);

        /* ALL mode: both HTTP and HTTPS via proxy */
        CHECK(s2m_route_decide("http://theoldnet.com/", S2M_PROXY_ALL,
                               "192.168.1.10", NULL, &use_proxy,
                               err, (int)sizeof(err)) == 0);
        CHECK(use_proxy == 1);
        CHECK(s2m_route_next_mode(S2M_PROXY_OFF) == S2M_PROXY_HTTPS);
        CHECK(s2m_route_next_mode(S2M_PROXY_HTTPS) == S2M_PROXY_ALL);
        CHECK(s2m_route_next_mode(S2M_PROXY_ALL) == S2M_PROXY_OFF);
        s2m_route_caps_header(640, caps, (int)sizeof(caps));
        CHECK(strstr(caps, "vw=640") != NULL);
    }

    free(layout);
    if (failures) {
        fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
