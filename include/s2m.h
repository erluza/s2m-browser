#ifndef S2M_H
#define S2M_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define S2M_VERSION "0.6.2"

/* Monospace cell. The embedded font is 8x16, baseline at row 12. */
#define S2M_CELL_W 8
#define S2M_CELL_H 16
#define S2M_ASCENT 12

/* Hull-like tab strip + toolbar. */
#define S2M_HULL_TABS_H 28
#define S2M_HULL_TOOLBAR_H 40
#define S2M_HULL_H (S2M_HULL_TABS_H + S2M_HULL_TOOLBAR_H)
#define S2M_MENU_W 184
#define S2M_MENU_ITEM_H 26
#define S2M_MENU_ITEMS 11

#define S2M_MAX_RUNS 8192
#define S2M_MAX_LINKS 1024
#define S2M_MAX_RECTS 512
#define S2M_MAX_HREFS 256
#define S2M_MAX_IMAGES 8

/* ---------------------------------------------------------------- arena */

typedef struct S2M_Arena {
    unsigned char *base;
    size_t cap;
    size_t used;
    size_t high;
} S2M_Arena;

void s2m_arena_init(S2M_Arena *a, void *buf, size_t cap);
void s2m_arena_reset(S2M_Arena *a);
void *s2m_arena_alloc(S2M_Arena *a, size_t n);
size_t s2m_arena_used(const S2M_Arena *a);
size_t s2m_arena_high(const S2M_Arena *a);

/* ---------------------------------------------------------------- strings */

typedef struct S2M_Str {
    const char *p;
    int len;
} S2M_Str;

S2M_Str s2m_str(const char *p, int len);
S2M_Str s2m_str_dup(S2M_Arena *a, const char *p, int len);
int s2m_streq(S2M_Str s, const char *z);
int s2m_str_ieq(S2M_Str s, const char *z);
int s2m_str_cmp(S2M_Str a, S2M_Str b);
int s2m_isspace(int c);

/* ------------------------------------------------------------------ dom */

typedef enum {
    S2M_TAG_UNKNOWN = 0,
    S2M_TAG_HTML, S2M_TAG_HEAD, S2M_TAG_BODY, S2M_TAG_TITLE, S2M_TAG_META,
    S2M_TAG_LINK, S2M_TAG_BASE, S2M_TAG_SCRIPT, S2M_TAG_STYLE, S2M_TAG_NOSCRIPT,
    S2M_TAG_P, S2M_TAG_BR, S2M_TAG_HR, S2M_TAG_DIV, S2M_TAG_SPAN, S2M_TAG_A,
    S2M_TAG_IMG, S2M_TAG_H1, S2M_TAG_H2, S2M_TAG_H3, S2M_TAG_H4, S2M_TAG_H5,
    S2M_TAG_H6, S2M_TAG_B, S2M_TAG_STRONG, S2M_TAG_I, S2M_TAG_EM, S2M_TAG_U,
    S2M_TAG_S, S2M_TAG_SMALL, S2M_TAG_BIG, S2M_TAG_FONT, S2M_TAG_CENTER,
    S2M_TAG_UL, S2M_TAG_OL, S2M_TAG_LI, S2M_TAG_DL, S2M_TAG_DT, S2M_TAG_DD,
    S2M_TAG_BLOCKQUOTE, S2M_TAG_PRE, S2M_TAG_CODE, S2M_TAG_TT,
    S2M_TAG_TABLE, S2M_TAG_THEAD, S2M_TAG_TBODY, S2M_TAG_TFOOT, S2M_TAG_TR,
    S2M_TAG_TD, S2M_TAG_TH, S2M_TAG_CAPTION,
    S2M_TAG_FORM, S2M_TAG_INPUT, S2M_TAG_BUTTON, S2M_TAG_SELECT,
    S2M_TAG_OPTION, S2M_TAG_TEXTAREA, S2M_TAG_LABEL,
    S2M_TAG_IFRAME, S2M_TAG_OBJECT, S2M_TAG_EMBED, S2M_TAG_SVG,
    S2M_TAG_CANVAS, S2M_TAG_VIDEO, S2M_TAG_AUDIO,
    S2M_TAG_MAX
} S2M_Tag;

typedef struct S2M_Style {
    uint32_t color;      /* 0xRRGGBB */
    uint32_t bg;         /* 0xRRGGBB */
    int16_t margin_t, margin_b, margin_l, margin_r;   /* px */
    int16_t pad_t, pad_b, pad_l, pad_r;               /* px */
    int16_t max_width;   /* px, 0 = none */
    uint32_t border_t_color, border_b_color;
    int16_t border_t, border_b;   /* px */
    uint8_t border_t_set, border_b_set;
    uint8_t bold;
    uint8_t italic;
    uint8_t underline;
    uint8_t pre;
    uint8_t display_none;
    uint8_t display_block;
    uint8_t is_flex;
    uint8_t is_grid;
    uint8_t list_none;
    uint8_t position;      /* 0 static, 1 relative, 2 absolute, 3 fixed */
    int16_t pos_t, pos_r, pos_b, pos_l;
    uint8_t pos_t_set, pos_r_set, pos_b_set, pos_l_set;
    int16_t width, width_pct;   /* width_pct: 0..100 */
    uint8_t width_set, width_is_pct;
    int16_t gap; uint8_t gap_set;
    int16_t line_height; uint8_t line_height_set;
    uint8_t text_transform;  /* 0 none, 1 upper, 2 lower, 3 capitalize */
    uint8_t grid_cols;
    uint8_t flex_wrap;
    uint8_t align_center;
    uint8_t justify;       /* 0 start, 1 center, 2 end, 3 between */
    int16_t radius;
    int16_t shadow_dx, shadow_dy, shadow_blur;
    uint32_t shadow_color;
    uint8_t shadow_set;
    uint8_t filter_invert, filter_gray;
    uint8_t opacity;       /* 0..255 */
    uint8_t z_index;
    uint8_t scale;       /* 1 or 2 */
    uint8_t align;       /* 0 left, 1 center, 2 right */
    uint8_t bg_set;
    uint8_t on_light;    /* text drawn over a light box */
    uint8_t margin_t_set, margin_b_set, margin_l_set, margin_r_set;
    uint8_t pad_t_set, pad_b_set, pad_l_set, pad_r_set;
    uint8_t max_width_set;
    uint8_t margin_l_auto, margin_r_auto;
} S2M_Style;

typedef struct S2M_Attr {
    S2M_Str name;
    S2M_Str value;
    struct S2M_Attr *next;
} S2M_Attr;

typedef enum { S2M_NODE_DOC, S2M_NODE_ELEM, S2M_NODE_TEXT } S2M_NodeType;

typedef struct S2M_Node S2M_Node;
struct S2M_Node {
    S2M_NodeType type;
    uint16_t tag;
    S2M_Style style;
    S2M_Str text;
    S2M_Str name;           /* element tag name when not in S2M_Tag */
    int form_index;         /* 1-based form field index, 0 = none */
    S2M_Attr *attrs;
    S2M_Node *parent;
    S2M_Node *prev;
    S2M_Node *first;
    S2M_Node *last;
    S2M_Node *next;
    uint32_t *img_pixels;   /* ARGB, decoded image for <img> */
    int img_w, img_h;
    void *css_priv;         /* private libcss node info */
    void *css_node_data;    /* libcss selection cache */
};

#define S2M_MAX_CSS_BLOCKS 8

typedef struct S2M_CssBlock {
    const char *p;
    int len;
} S2M_CssBlock;

#define S2M_MAX_FIELDS 16
#define S2M_MAX_SELECT_OPTIONS 24

enum {
    S2M_FIELD_TEXT = 1,
    S2M_FIELD_PASSWORD,
    S2M_FIELD_TEXTAREA,
    S2M_FIELD_BUTTON,
    S2M_FIELD_CHECKBOX,
    S2M_FIELD_RADIO,
    S2M_FIELD_SELECT
};

typedef struct S2M_FormField {
    int type;
    S2M_Node *node;
    char name[64];
    char value[512];
    char initial[512];
    char options[S2M_MAX_SELECT_OPTIONS][64];
    int option_count;
    int option_index;
    int initial_option_index;
    int rows, cols, size;
    int checked;
    int initial_checked;
    int button_type;   /* 0 submit, 1 reset, 2 plain */
} S2M_FormField;

typedef struct S2M_Document {
    S2M_Arena *arena;
    S2M_Node *root;
    S2M_Str title;
    S2M_Str url;
    int nodes;
    S2M_CssBlock css_blocks[S2M_MAX_CSS_BLOCKS];
    int n_css;
    S2M_FormField forms[S2M_MAX_FIELDS];
    int n_forms;
    uint32_t *bg_pixels;
    int bg_w, bg_h;
    int oom;
    int too_heavy;
} S2M_Document;

int s2m_html_parse(S2M_Document *doc, S2M_Arena *a,
                   const char *html, int len, const char *url);
int s2m_html_parse_legacy(S2M_Document *doc, S2M_Arena *a,
                          const char *html, int len, const char *url);
uint16_t s2m_tag_from_name(const char *name, int len);
S2M_Attr *s2m_attr(const S2M_Node *n, const char *name);
const char *s2m_attr_cstr(const S2M_Node *n, const char *name);
const char *s2m_tag_name(uint16_t tag);
int s2m_tag_is_block(int tag);
void s2m_apply_defaults(S2M_Node *n);
void s2m_apply_presentational(S2M_Node *n);

/* NetSurf libcss (MIT) style selection. */
typedef int (*S2M_CssLoader)(const char *href, const char *base,
                             unsigned char **data, int *len, void *user);
int s2m_css_apply(S2M_Document *doc, int width, S2M_CssLoader loader,
                  void *user);

/* ---------------------------------------------------------------- layout */

typedef struct S2M_Run {
    S2M_Str text;
    int16_t x, y;
    uint16_t w;
    uint32_t color;
    int16_t href;       /* index into Layout.hrefs, -1 if none */
    uint8_t bold;
    uint8_t underline;
    uint8_t scale;
    uint8_t on_light;
} S2M_Run;

typedef struct S2M_Link {
    int16_t x, y;
    uint16_t w, h;
    S2M_Str href;
} S2M_Link;

typedef struct S2M_Rect {
    int16_t x, y;
    uint16_t w, h;
    uint32_t color;
    uint8_t kind;       /* 0 rule, 1 box, 2 filled background */
    uint8_t on_light;
    uint8_t radius;
    uint8_t alpha;      /* 0 = opaque */
} S2M_Rect;

typedef struct S2M_Image {
    int16_t x, y;
    uint16_t w, h;
    int sw, sh;
    const uint32_t *pixels; /* ARGB */
    uint8_t radius;
    uint8_t invert;
    uint8_t gray;
    uint8_t opacity;
} S2M_Image;

typedef struct S2M_FieldRect {
    int16_t x, y;
    uint16_t w, h;
    uint8_t type;
    uint8_t index;      /* 0-based form index */
    uint8_t checked;
    S2M_Str text;
} S2M_FieldRect;

typedef struct S2M_Layout {
    int width;
    int height;
    int nruns, nlinks, nrects, nhrefs, nimages, nfields;
    int truncated;
    int active_field;
    S2M_Run runs[S2M_MAX_RUNS];
    S2M_Link links[S2M_MAX_LINKS];
    S2M_Rect rects[S2M_MAX_RECTS];
    S2M_Str hrefs[S2M_MAX_HREFS];
    S2M_Image images[S2M_MAX_IMAGES];
    S2M_FieldRect fields[S2M_MAX_FIELDS];
    uint32_t *bg_pixels;
    int bg_w, bg_h;
} S2M_Layout;

void s2m_layout(S2M_Document *doc, S2M_Layout *l, int width);
void s2m_collect_forms(S2M_Document *doc);
int s2m_page_build(S2M_Arena *a, S2M_Document *doc, S2M_Layout *l,
                   const char *html, int len, const char *url, int width);

/* Images: loader returns malloc'd bytes in *data (caller frees). */
typedef int (*S2M_ImageLoader)(const char *src, const char *base,
                               unsigned char **data, int *len, void *user);
int s2m_image_decode(S2M_Document *doc, const unsigned char *data, int len,
                     uint32_t **pixels, int *w, int *h);
int s2m_image_decode_bg(S2M_Document *doc, const unsigned char *data, int len,
                        uint32_t **pixels, int *w, int *h);
int s2m_load_images(S2M_Document *doc, const char *base,
                    S2M_ImageLoader loader, void *user);
extern int s2m_image_last_error;

/* -------------------------------------------------------------- renderer */

void s2m_render(const S2M_Layout *l, uint32_t *fb, int fbw, int fbh,
                int scroll, int selected_link);
void s2m_render_theme(const S2M_Layout *l, uint32_t *fb, int fbw, int fbh,
                      int scroll, int selected_link, int dark, uint32_t bg);
void s2m_render_set_scrollbar(int enabled);
void s2m_draw_text(uint32_t *fb, int fbw, int fbh, int x, int y,
                   const char *text, uint32_t color);

/* Hull-style UI. */
struct S2M_TextInput;

typedef struct S2M_HullState {
    const char *tab_title;
    const char *url;
    const char *link_url;
    int can_back;
    int can_forward;
    int loading;
    int starred;
    int proxy_mode;
    int url_focused;
    struct S2M_TextInput *url_edit;
    const char *tab_titles[4];
    int tab_count;
    int tab_active;
    int menu_open;
    int menu_sel;
} S2M_HullState;

void s2m_hull_draw(uint32_t *fb, int w, int h, const S2M_HullState *st);
void s2m_draw_icon(uint32_t *fb, int fbw, int fbh, int x, int y, int icon,
                   uint32_t color);
int s2m_ui_text_scaled(uint32_t *fb, int fbw, int fbh, int x, int y,
                       const char *text, uint32_t color, int bold, int scale,
                       int max_w);
void s2m_blit_image(uint32_t *fb, int fbw, int fbh, int x, int y, int w, int h,
                    const uint32_t *pixels, int sw, int sh);
int s2m_ui_text(uint32_t *fb, int fbw, int fbh, int x, int y,
                const char *text, uint32_t color, int bold, int max_w);
int s2m_ui_text_width(const char *text, int bold);
int s2m_ui_char_width(unsigned char ch, int bold);
void s2m_ui_glyph(uint32_t *fb, int fbw, int fbh, int x, int y,
                  unsigned char ch, uint32_t color, int bold);
int s2m_write_ppm(const char *path, const uint32_t *fb, int w, int h);
void s2m_dump_layout(const S2M_Layout *l, FILE *out);

/* ------------------------------------------------------------------- net */

typedef struct S2M_HttpResponse {
    char final_url[1024];
    char content_type[128];
    char *body;
    int len;
    int status;
} S2M_HttpResponse;

void s2m_http_set_proxy(const char *proxy);
void s2m_http_set_proxy_mode(int mode);
void s2m_http_set_viewport(int width);
int s2m_http_allows_url(const char *url);
int s2m_http_get(const char *url, S2M_HttpResponse *r, char *err, int errcap);
int s2m_http_post(const char *url, const char *body, S2M_HttpResponse *r,
                  char *err, int errcap);
void s2m_http_free(S2M_HttpResponse *r);
int s2m_url_join(const char *base, const char *rel, char *out, int cap);

/* --------------------------------------------------------------- helpers */

int s2m_utf8_to_latin1(const char *src, int len, char *dst, int cap);

#endif /* S2M_H */
