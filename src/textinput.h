#ifndef S2M_TEXTINPUT_H
#define S2M_TEXTINPUT_H

#include "s2m.h"

typedef enum {
    S2M_KEY_NONE = 0,
    S2M_KEY_CHAR,
    S2M_KEY_BACKSPACE,
    S2M_KEY_DELETE,
    S2M_KEY_LEFT,
    S2M_KEY_RIGHT,
    S2M_KEY_HOME,
    S2M_KEY_END,
    S2M_KEY_ENTER,
    S2M_KEY_ESC,
    S2M_KEY_TAB,
    S2M_KEY_UP,
    S2M_KEY_DOWN
} S2M_Key;

enum {
    S2M_TEXT_UNCHANGED = 0,
    S2M_TEXT_CHANGED = 1,
    S2M_TEXT_SUBMIT = 2,
    S2M_TEXT_CANCEL = 3
};

typedef struct S2M_TextInput {
    char text[512];
    int len;
    int cursor;
    int anchor;
    int scroll;
    int focused;
    int blink;
    int max_len;
} S2M_TextInput;

void s2m_text_init(S2M_TextInput *t, const char *text);
void s2m_text_set(S2M_TextInput *t, const char *text);
int s2m_text_key(S2M_TextInput *t, S2M_Key key, int ch, int shift, int ctrl);
void s2m_text_click(S2M_TextInput *t, int x, int field_w);
void s2m_text_select_all(S2M_TextInput *t);
void s2m_text_draw(uint32_t *fb, int fbw, int fbh, S2M_TextInput *t,
                   int x, int y, int field_w, uint32_t color, uint32_t sel_bg,
                   uint32_t caret_color, const char *placeholder);

#endif
