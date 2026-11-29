#include "ps2_input.h"

#include <tamtypes.h>
#include <kernel.h>
#include <delaythread.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <iopheap.h>
#include <sbv_patches.h>
#include <libkbd.h>
#include <libmouse.h>

#include <stdio.h>
#include <string.h>

#include "ps2_hid_irx.h"

static int s_kbd;
static int s_mouse;
static int s_mouse_retry;
static int s_mouse_tries;
static int s_mods;
static int s_caps;
static int s_mouse_x = 360, s_mouse_y = 240;
static int s_buttons, s_prev_buttons;
static int s_wheel;

typedef struct {
    unsigned char hid;
    S2M_Key key;
    char plain;
    char shifted;
} HidMap;

static const HidMap k_map[] = {
    {0x04, S2M_KEY_CHAR, 'a', 'A'}, {0x05, S2M_KEY_CHAR, 'b', 'B'},
    {0x06, S2M_KEY_CHAR, 'c', 'C'}, {0x07, S2M_KEY_CHAR, 'd', 'D'},
    {0x08, S2M_KEY_CHAR, 'e', 'E'}, {0x09, S2M_KEY_CHAR, 'f', 'F'},
    {0x0A, S2M_KEY_CHAR, 'g', 'G'}, {0x0B, S2M_KEY_CHAR, 'h', 'H'},
    {0x0C, S2M_KEY_CHAR, 'i', 'I'}, {0x0D, S2M_KEY_CHAR, 'j', 'J'},
    {0x0E, S2M_KEY_CHAR, 'k', 'K'}, {0x0F, S2M_KEY_CHAR, 'l', 'L'},
    {0x10, S2M_KEY_CHAR, 'm', 'M'}, {0x11, S2M_KEY_CHAR, 'n', 'N'},
    {0x12, S2M_KEY_CHAR, 'o', 'O'}, {0x13, S2M_KEY_CHAR, 'p', 'P'},
    {0x14, S2M_KEY_CHAR, 'q', 'Q'}, {0x15, S2M_KEY_CHAR, 'r', 'R'},
    {0x16, S2M_KEY_CHAR, 's', 'S'}, {0x17, S2M_KEY_CHAR, 't', 'T'},
    {0x18, S2M_KEY_CHAR, 'u', 'U'}, {0x19, S2M_KEY_CHAR, 'v', 'V'},
    {0x1A, S2M_KEY_CHAR, 'w', 'W'}, {0x1B, S2M_KEY_CHAR, 'x', 'X'},
    {0x1C, S2M_KEY_CHAR, 'y', 'Y'}, {0x1D, S2M_KEY_CHAR, 'z', 'Z'},
    {0x1E, S2M_KEY_CHAR, '1', '!'}, {0x1F, S2M_KEY_CHAR, '2', '@'},
    {0x20, S2M_KEY_CHAR, '3', '#'}, {0x21, S2M_KEY_CHAR, '4', '$'},
    {0x22, S2M_KEY_CHAR, '5', '%'}, {0x23, S2M_KEY_CHAR, '6', '^'},
    {0x24, S2M_KEY_CHAR, '7', '&'}, {0x25, S2M_KEY_CHAR, '8', '*'},
    {0x26, S2M_KEY_CHAR, '9', '('}, {0x27, S2M_KEY_CHAR, '0', ')'},
    {0x28, S2M_KEY_ENTER, 0, 0}, {0x29, S2M_KEY_ESC, 0, 0},
    {0x2A, S2M_KEY_BACKSPACE, 0, 0}, {0x2B, S2M_KEY_TAB, 0, 0},
    {0x2C, S2M_KEY_CHAR, ' ', ' '},
    {0x2D, S2M_KEY_CHAR, '-', '_'}, {0x2E, S2M_KEY_CHAR, '=', '+'},
    {0x2F, S2M_KEY_CHAR, '[', '{'}, {0x30, S2M_KEY_CHAR, ']', '}'},
    {0x31, S2M_KEY_CHAR, '\\', '|'}, {0x33, S2M_KEY_CHAR, ';', ':'},
    {0x34, S2M_KEY_CHAR, '\'', '"'}, {0x35, S2M_KEY_CHAR, '`', '~'},
    {0x36, S2M_KEY_CHAR, ',', '<'}, {0x37, S2M_KEY_CHAR, '.', '>'},
    {0x38, S2M_KEY_CHAR, '/', '?'},
    {0x4A, S2M_KEY_HOME, 0, 0}, {0x4C, S2M_KEY_DELETE, 0, 0},
    {0x4D, S2M_KEY_END, 0, 0}, {0x4F, S2M_KEY_RIGHT, 0, 0},
    {0x50, S2M_KEY_LEFT, 0, 0}, {0x51, S2M_KEY_DOWN, 0, 0},
    {0x52, S2M_KEY_UP, 0, 0},
};

static const HidMap *find_map(unsigned char hid)
{
    size_t i;
    for (i = 0; i < sizeof(k_map) / sizeof(k_map[0]); ++i)
        if (k_map[i].hid == hid)
            return &k_map[i];
    return NULL;
}

static void load_irx(void)
{
    SifLoadFileInit();
    SifInitIopHeap();
    sbv_patch_enable_lmb();
    SifExecModuleBuffer(s2m_irx_usbd, s2m_irx_usbd_len, 0, NULL, NULL);
    SifExecModuleBuffer(s2m_irx_kbd, s2m_irx_kbd_len, 0, NULL, NULL);
    SifExecModuleBuffer(s2m_irx_mouse, s2m_irx_mouse_len, 0, NULL, NULL);
}

void s2m_input_init(void)
{
    int r;
    load_irx();
    r = PS2KbdInit();
    if (r > 0) {
        PS2KbdSetReadmode(PS2KBD_READMODE_RAW);
        PS2KbdSetBlockingMode(PS2KBD_NONBLOCKING);
        PS2KbdSetRepeatRate(0);
        s_kbd = 1;
    }
    r = PS2MouseInit();
    if (r >= 0) {
        PS2MouseSetReadMode(PS2MOUSE_READMODE_DIFF);
        PS2MouseSetBoundary(0, 719, 0, 479);
        PS2MouseSetPosition(s_mouse_x, s_mouse_y);
        PS2MouseSetAccel(1.4f);
        s_mouse = 1;
    }
    s_mouse_retry = 120;
    s_mouse_tries = 0;
}

void s2m_input_shutdown(void)
{
    if (s_kbd)
        PS2KbdClose();
    s_kbd = 0;
    s_mouse = 0;
}

static int push_event(S2M_InputFrame *f, S2M_Key key, int ch)
{
    S2M_InputEvent *e;
    if (f->nevents >= S2M_INPUT_EVENTS)
        return 0;
    e = &f->events[f->nevents++];
    e->key = key;
    e->ch = ch;
    e->shift = (s_mods & PS2KBD_SHIFT) != 0;
    e->ctrl = (s_mods & PS2KBD_CTRL) != 0;
    return 1;
}

void s2m_input_poll(S2M_InputFrame *f)
{
    static unsigned char held_hid;
    static S2M_Key held_key;
    static int held_ch;
    static int held_frames;
    int had_key = 0;
    int i;

    memset(f, 0, sizeof(*f));
    if (!s_mouse && s_mouse_tries < 8) {
        if (s_mouse_retry > 0) {
            s_mouse_retry--;
        } else {
            s_mouse_retry = 120;
            s_mouse_tries++;
            if (PS2MouseInit() >= 0) {
                PS2MouseSetReadMode(PS2MOUSE_READMODE_DIFF);
                PS2MouseSetBoundary(0, 719, 0, 479);
                PS2MouseSetPosition(s_mouse_x, s_mouse_y);
                PS2MouseSetAccel(1.4f);
                s_mouse = 1;
            }
        }
    }
    f->kbd_present = s_kbd;
    f->mouse_present = s_mouse;

    if (s_kbd) {
        PS2KbdRawKey k;
        for (i = 0; i < 64; ++i) {
            int down;
            if (PS2KbdReadRaw(&k) <= 0)
                break;
            down = (k.state == PS2KBD_RAWKEY_DOWN || k.state == 1);
            if (k.key >= 0xE0 && k.key <= 0xE7) {
                int bit = 1 << (k.key - 0xE0);
                if (down)
                    s_mods |= bit;
                else
                    s_mods &= ~bit;
                continue;
            }
            if (k.key == 0x39) {
                if (down)
                    s_caps = !s_caps;
                continue;
            }
            if (!down) {
                if (k.key == held_hid) {
                    held_hid = 0;
                    held_frames = 0;
                }
                continue;
            }
            {
                const HidMap *m = find_map(k.key);
                if (m != NULL) {
                    int ch = 0;
                    int shift = (s_mods & PS2KBD_SHIFT) != 0;
                    if (m->key == S2M_KEY_CHAR && m->plain != 0) {
                        int letter = (k.key >= 0x04 && k.key <= 0x1D);
                        int upper = letter ? (shift != s_caps) : shift;
                        ch = (unsigned char)(upper ? m->shifted : m->plain);
                    }
                    push_event(f, m->key, ch);
                    had_key = 1;
                    if (m->key == S2M_KEY_CHAR || m->key == S2M_KEY_BACKSPACE ||
                        m->key == S2M_KEY_DELETE || m->key == S2M_KEY_LEFT ||
                        m->key == S2M_KEY_RIGHT || m->key == S2M_KEY_UP ||
                        m->key == S2M_KEY_DOWN) {
                        held_hid = k.key;
                        held_key = m->key;
                        held_ch = ch;
                        held_frames = 0;
                    }
                }
            }
        }
        if (held_hid != 0) {
            held_frames++;
            if (held_frames > 25 && (held_frames % 4) == 0 && !had_key)
                push_event(f, held_key, held_ch);
        }
    }

    if (s_mouse) {
        PS2MouseData m;
        if (PS2MouseRead(&m) > 0) {
            if (m.x != 0 || m.y != 0) {
                s_mouse_x += (int)m.x;
                s_mouse_y += (int)m.y;
                if (s_mouse_x < 0) s_mouse_x = 0;
                if (s_mouse_y < 0) s_mouse_y = 0;
                if (s_mouse_x > 719) s_mouse_x = 719;
                if (s_mouse_y > 479) s_mouse_y = 479;
                f->mouse_moved = 1;
            }
            s_wheel = (int)m.wheel;
            s_buttons = (int)(m.buttons & (PS2MOUSE_BTN1 | PS2MOUSE_BTN2 | PS2MOUSE_BTN3));
        }
    }
    f->mouse_x = s_mouse_x;
    f->mouse_y = s_mouse_y;
    f->mouse_buttons = s_buttons;
    f->mouse_prev = s_prev_buttons;
    f->mouse_wheel = s_wheel;
    s_prev_buttons = s_buttons;
    s_wheel = 0;
}
