#include <stdio.h>
#include <string.h>

#include "apps/settings/settings_internal.h"

static char g_keytext[64];
static UiTextField g_keyfield;

static int
key_slider_y(const SetLay *L, int row)
{
    return row == 2 ? L->py + 156 : L->key_y + row * 44;
}

static const int *
key_steps(int hit, int *n, int **value)
{
    static const int menu_steps[] = {0, 1, 2, 3};

    if (hit == HIT_MENUBLINK) {
        *n = 4;
        *value = &settings_draft.menublink;
        return menu_steps;
    }
    if (hit == HIT_DELAY) {
        *n = PREFS_KEY_DELAY_N;
        *value = &settings_draft.keydelay;
        return prefs_key_delays;
    }
    if (hit == HIT_RATE) {
        *n = PREFS_KEY_RATE_N;
        *value = &settings_draft.keyrate;
        return prefs_key_rates;
    }
    *n = 5;
    *value = &settings_draft.blink;
    return prefs_blink_rates;
}

void
settings_keyboard_preview(UiWindow *w, int focused)
{
    g_keyfield.focused = focused;
    ui_keyboard_preview(w, &g_keyfield, settings_draft.keydelay, settings_draft.keyrate,
                        settings_draft.blink);
}

static void
key_slider(int hit, int index)
{
    const int *steps;
    int n, *value;

    steps = key_steps(hit, &n, &value);
    if (index < 0) {
        index = 0;
    }
    if (index >= n) {
        index = n - 1;
    }
    *value = steps[index];
    ui_keyboard_activity();
    settings_invalidate(NULL);
}

void
key_slider_mouse(const SetLay *L, int hit, int mx)
{
    int n, *value, index;

    key_steps(hit, &n, &value);
    index = (int)ui_slider_value_at(mx - L->key_x, SET_TRACK_W, n - 1, 1);
    key_slider(hit, index);
}

static void
layout_keyboard(SetLay *L)
{
    L->key_y = L->py + 48;
    L->field_y = L->py + 220;
}

static int
hit_keyboard(const SetLay *L, int mx, int my, int *idx)
{
    int i;

    (void)idx;
    for (i = 0; i < 3; i++) {
        if (ui_in_rect(mx, my, L->key_x, key_slider_y(L, i), SET_TRACK_W, 20)) {
            return HIT_DELAY + i;
        }
    }
    if (ui_in_rect(mx, my, L->gx + SET_IN, L->field_y, L->gw - 2 * SET_IN, 24)) {
        return HIT_KEYTEST;
    }
    return HIT_NONE;
}

void
settings_draw_keyboard(const SetLay *L, int focus)
{
    static const char *labels[] = {"Delay until repeat", "Key repeat rate",
                                   "Blink rate"};
    const int *steps;
    char ms[32];
    int i, n, *value, index, ky, hit;

    ui_draw_group(L->gx, L->py + 16, L->gw, 108, "Key repeat");
    ui_draw_group(L->gx, L->py + 140, L->gw, 48, "Blink rate");
    ui_draw_group(L->gx, L->py + 204, L->gw, 52, "Test");
    for (i = 0; i < 3; i++) {
        hit = HIT_DELAY + i;
        steps = key_steps(hit, &n, &value);
        index = prefs_step_index(*value, steps, n);
        ky = key_slider_y(L, i);
        if (i < 2) {
            ui_text(L->gx + SET_IN, ky - 18, labels[i], ui_color_black(),
                    ui_color_white());
        }
        ui_text_face(UI_FONT_PC8X8, L->slow_x, ky + 4, i == 0 ? "Long" : "Slow",
                     ui_color_black(), ui_color_white());
        settings_draw_slider_steps(L->key_x, ky, index, n - 1);
        if (focus == hit) {
            ui_draw_focus_outline(L->key_x, ky, SET_TRACK_W, 20, UI_DEFAULT_RING);
        }
        ui_text_face(UI_FONT_PC8X8, L->key_x + SET_TRACK_W + 8, ky + 4,
                     i == 0 ? "Short" : "Fast", ui_color_black(), ui_color_white());
        if (*value == 0) {
            strcpy(ms, "Off");
        } else {
            sprintf(ms, "%d %s", *value, i == 1 ? "/sec" : "ms");
        }
        ui_text_face(UI_FONT_PC8X8, L->ms_x, ky + 4, ms, ui_color_black(),
                     ui_color_white());
    }
    g_keyfield.focused = focus == HIT_KEYTEST;
    ui_field_draw(L->gx + SET_IN, L->field_y, L->gw - 2 * SET_IN, 24, g_keytext,
                  &g_keyfield);
}

static void
defaults_keyboard(const FinderPrefs *defaults)
{
    settings_draft.keydelay = defaults->keydelay;
    settings_draft.keyrate = defaults->keyrate;
    settings_draft.blink = defaults->blink;
}

static int
focus_keyboard(const SetLay *L, int focus, int *y, int *h)
{
    switch (focus) {
    case HIT_DELAY:
        *y = key_slider_y(L, 0);
        break;
    case HIT_RATE:
        *y = key_slider_y(L, 1);
        break;
    case HIT_BLINK:
        *y = key_slider_y(L, 2);
        break;
    case HIT_KEYTEST:
        *y = L->field_y;
        *h = 24;
        break;
    default:
        return 0;
    }
    return 1;
}

void
settings_keyboard_reset(void)
{
    memset(&g_keyfield, 0, sizeof(g_keyfield));
    g_keytext[0] = '\0';
    g_keyfield.maxlen = 36;
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
}

int
settings_keyboard_ibeam(UiWindow *w, const SetLay *L, int mx, int my)
{
    if (settings_hit == HIT_KEYTEST && ui_get()->tracking == UI_TRACK_BTN
        && ui_get()->track_win == settings_window_index(w)) {
        return 1;
    }
    return ui_in_rect(mx, my, L->gx, L->vy, L->gw, L->vh)
           && ui_in_rect(mx, my, L->gx + SET_IN, L->field_y, L->gw - 2 * SET_IN, 24);
}

const UiTextField *
settings_keyboard_field(void)
{
    return &g_keyfield;
}

void
settings_keyboard_press(const SetLay *L, int mx, int my, long t, int shift)
{
    ui_field_press(g_keytext, &g_keyfield, mx, my, ui_field_text_x(L->gx + SET_IN), t,
                   shift);
}

void
settings_keyboard_move(UiWindow *w, const SetLay *L, int mx)
{
    ui_field_drag(g_keytext, &g_keyfield, mx, ui_field_text_x(L->gx + SET_IN));
    settings_invalidate(w);
}

int
settings_keyboard_test_key(UiWindow *w, const UiInputEvent *ev)
{
    if (ui_field_input(g_keytext, &g_keyfield, ev)) {
        settings_invalidate(w);
        return 1;
    }
    return ev->key == UI_KEY_UP || ev->key == UI_KEY_DOWN;
}

int
settings_key_slider_key(int hit, long k)
{
    const int *steps;
    int n, *value;
    unsigned long slider;

    steps = key_steps(hit, &n, &value);
    slider = prefs_step_index(*value, steps, n);
    if (!ui_slider_key(k, n - 1, 1, &slider)) return 0;
    key_slider(hit, (int)slider);
    return 1;
}

static const int k_keyboard[] = {HIT_PAGES, HIT_DELAY,   HIT_RATE,
                                 HIT_BLINK, HIT_KEYTEST, HIT_DEFAULTS,
                                 HIT_OK,    HIT_CANCEL,  HIT_APPLY};

const SettingsPage settings_keyboard = {
    .height = 256,
    .layout = layout_keyboard,
    .hit = hit_keyboard,
    .focus_chain = k_keyboard,
    .focus_count = sizeof(k_keyboard) / sizeof(k_keyboard[0]),
    .focus_bounds = focus_keyboard,
    .defaults = defaults_keyboard,
};
