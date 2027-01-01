#ifndef FINDER_UI_INPUT_H
#define FINDER_UI_INPUT_H

/* Key IDs retain DOS control bytes and the extended values used by menu
 * shortcuts. An input backend supplies these IDs. */
enum {
    UI_KEY_ALT_LEFT = 0x01bd,
    UI_KEY_ALT_RIGHT = 0x01c0,
    UI_KEY_BACKSPACE = 0x0008,
    UI_KEY_BACK_TAB = 0x010f,
    UI_KEY_CONTROL_A = 0x0001,
    UI_KEY_CONTROL_AT = 0x0103,
    UI_KEY_CONTROL_BACKSPACE = 0x007f,
    UI_KEY_CONTROL_C = 0x0003,
    UI_KEY_CONTROL_D = 0x0004,
    UI_KEY_CONTROL_F = 0x0006,
    UI_KEY_CONTROL_G = 0x0007,
    UI_KEY_CONTROL_I = 0x0009,
    UI_KEY_CONTROL_K = 0x000b,
    UI_KEY_CONTROL_L = 0x000c,
    UI_KEY_CONTROL_LBRACKET = 0x001b,
    UI_KEY_CONTROL_LEFT = 0x0173,
    UI_KEY_CONTROL_N = 0x000e,
    UI_KEY_CONTROL_O = 0x000f,
    UI_KEY_CONTROL_Q = 0x0011,
    UI_KEY_CONTROL_R = 0x0012,
    UI_KEY_CONTROL_RBRACKET = 0x001d,
    UI_KEY_CONTROL_RIGHT = 0x0174,
    UI_KEY_CONTROL_S = 0x0013,
    UI_KEY_CONTROL_T = 0x0014,
    UI_KEY_CONTROL_V = 0x0016,
    UI_KEY_CONTROL_W = 0x0017,
    UI_KEY_CONTROL_X = 0x0018,
    UI_KEY_CONTROL_Y = 0x0019,
    UI_KEY_CONTROL_Z = 0x001a,
    UI_KEY_DELETE = 0x0153,
    UI_KEY_DOWN = 0x0150,
    UI_KEY_END = 0x014f,
    UI_KEY_ESCAPE = 0x001b,
    UI_KEY_F1 = 0x013b,
    UI_KEY_F4 = 0x013e,
    UI_KEY_F5 = 0x013f,
    UI_KEY_HOME = 0x0147,
    UI_KEY_LEFT = 0x014b,
    UI_KEY_PAGE_DOWN = 0x0151,
    UI_KEY_PAGE_UP = 0x0149,
    UI_KEY_RETURN = 0x000d,
    UI_KEY_RIGHT = 0x014d,
    UI_KEY_SHIFT_DOWN = 0x01c9,
    UI_KEY_SHIFT_END = 0x01b9,
    UI_KEY_SHIFT_HOME = 0x01b8,
    UI_KEY_SHIFT_LEFT = 0x01cb,
    UI_KEY_SHIFT_PAGE_DOWN = 0x01bb,
    UI_KEY_SHIFT_PAGE_UP = 0x01ba,
    UI_KEY_SHIFT_RIGHT = 0x01ca,
    UI_KEY_SHIFT_UP = 0x01c8,
    UI_KEY_SPACE = 0x0020,
    UI_KEY_TAB = 0x0009,
    UI_KEY_UP = 0x0148,
};

enum {
    UI_INPUT_NONE,
    UI_INPUT_KEY,
    UI_INPUT_BUTTON,
    UI_INPUT_MOTION,
};

enum {
    UI_BUTTON_LEFT_DOWN = 1,
    UI_BUTTON_MIDDLE_DOWN = 2,
    UI_BUTTON_RIGHT_DOWN = 3,
    UI_BUTTON_LEFT_UP = 4,
    UI_BUTTON_MIDDLE_UP = 5,
    UI_BUTTON_RIGHT_UP = 6,
    UI_BUTTON_WHEEL_UP = 7,
    UI_BUTTON_WHEEL_DOWN = 9,
    UI_BUTTON_WHEEL_LEFT = 11,
    UI_BUTTON_WHEEL_RIGHT = 13,
};

enum {
    UI_MOD_RIGHT_SHIFT = 1,
    UI_MOD_LEFT_SHIFT = 2,
    UI_MOD_SHIFT = UI_MOD_LEFT_SHIFT | UI_MOD_RIGHT_SHIFT,
    UI_MOD_CTRL = 4,
    UI_MOD_ALT = 8,
};

typedef struct {
    int type;
    long time;
    int modifiers;
    long key;
    /* Zero for an extended key ID. Otherwise the number of input bytes. */
    int key_bytes;
    /* Button action on a button event, held-button bits on a motion event. */
    int button;
    int x, y;
} UiInputEvent;

#endif
