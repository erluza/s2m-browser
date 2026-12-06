#ifndef S2M_UI_H
#define S2M_UI_H

#include "s2m.h"
#include "settings.h"
#include "textinput.h"

#define S2M_START_BOOKMARKS 4

enum {
    S2M_HIT_NONE = 0,
    S2M_HIT_START_SEARCH,
    S2M_HIT_START_BOOKMARK,
    S2M_HIT_START_OPTIONS,
    S2M_HIT_OPT_TAB,
    S2M_HIT_OPT_ROW,
    S2M_HIT_OPT_DELETE,
    S2M_HIT_OPT_ADD,
    S2M_HIT_OPT_CLEAR,
    S2M_HIT_OPT_BACK,
    S2M_HIT_VK_KEY
};

typedef struct S2M_UiHit {
    int kind;
    int index;
    S2M_Rect r;
} S2M_UiHit;

typedef struct S2M_UiHits {
    S2M_UiHit hits[96];
    int n;
} S2M_UiHits;

#define S2M_START_BOOKMARKS 4

enum {
    S2M_OPT_SETTINGS = 0,
    S2M_OPT_BOOKMARKS,
    S2M_OPT_HISTORY,
    S2M_OPT_ABOUT
};

void s2m_ui_hits_clear(S2M_UiHits *h);
int s2m_ui_hit_test(const S2M_UiHits *hits, int x, int y);
void s2m_ui_loading_draw(uint32_t *fb, int w, int h, int progress,
                         const char *stage, const char *detail,
                         const S2M_Image *logo);
void s2m_ui_start_draw(uint32_t *fb, int w, int h, const S2M_Profile *p,
                       const S2M_Image *logo, int selected, int dark,
                       const char *status, S2M_UiHits *hits);
void s2m_ui_options_draw(uint32_t *fb, int w, int h, const S2M_Profile *p,
                         int tab, int row, int scroll, int field_kind,
                         S2M_TextInput *home, S2M_TextInput *proxy,
                         const char *net_info, const char *status, int dark,
                         S2M_UiHits *hits);
void s2m_ui_cursor(uint32_t *fb, int w, int h, int x, int y);
void s2m_ui_vk_draw(uint32_t *fb, int w, int h, int row, int col, int shift,
                    int dark, S2M_TextInput *field, S2M_UiHits *hits);
void s2m_ui_modal_draw(uint32_t *fb, int w, int h, const char *title,
                       const char *message, int dark);
const char *s2m_vk_rows(int row);
int s2m_vk_cols(void);

#define S2M_VK_SHIFT 100
#define S2M_VK_SPACE 101
#define S2M_VK_BACKSPACE 102
#define S2M_VK_ENTER 103
#define S2M_VK_CLOSE 104

#endif
