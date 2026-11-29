#ifndef S2M_PS2_INPUT_H
#define S2M_PS2_INPUT_H

#include "textinput.h"

#define S2M_INPUT_EVENTS 16

typedef struct S2M_InputEvent {
    S2M_Key key;
    int ch;
    int shift;
    int ctrl;
} S2M_InputEvent;

typedef struct S2M_InputFrame {
    S2M_InputEvent events[S2M_INPUT_EVENTS];
    int nevents;
    int mouse_x, mouse_y;
    int mouse_buttons;
    int mouse_prev;
    int mouse_wheel;
    int mouse_moved;
    int kbd_present;
    int mouse_present;
} S2M_InputFrame;

void s2m_input_init(void);
void s2m_input_poll(S2M_InputFrame *f);
void s2m_input_shutdown(void);

#endif
