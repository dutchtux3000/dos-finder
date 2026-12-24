#include <stdio.h>

#include "apps/settings/settings_internal.h"

#define SET_TEST     44
#define SET_MOUSE_GROUP_H 150
#define SET_MOUSE_TEST_Y (16 + SET_MOUSE_GROUP_H + 16)
#define SET_MOUSE_TEST_H 76
#define SET_SLIDER_N 8
#define SET_WHEEL_LBL "Scroll with the mouse wheel"
#define SET_SWAP_BUTTONS_LBL "Swap left and right mouse buttons"

static int g_sample;
static long g_sample_t;
static int g_sample_x;
static int g_sample_y;
static int
dbl_index(int ms)
{
    int idx;

    if (ms < PREFS_DBL_MIN) {
        ms = PREFS_DBL_MIN;
    }
    if (ms > PREFS_DBL_MAX) {
        ms = PREFS_DBL_MAX;
    }
    idx = (PREFS_DBL_MAX - ms) / 100;
    if (idx < 0) {
        idx = 0;
    }
    if (idx > SET_SLIDER_N) {
        idx = SET_SLIDER_N;
    }
    return idx;
}

static int
dbl_ms(int idx)
{
    if (idx < 0) {
        idx = 0;
    }
    if (idx > SET_SLIDER_N) {
        idx = SET_SLIDER_N;
    }
    return PREFS_DBL_MAX - idx * 100;
}

static int
slider_value(int mx, int track_x)
{
    return (int)ui_slider_value_at(mx - track_x, SET_TRACK_W, SET_SLIDER_N, 1);
}

static void
draw_test(const SetLay *L)
{
    const char *result;
    int tw;
    UiColor fg, bg;

    if (g_sample == 2) {
        ui_fill_black(L->test_x, L->test_y, L->test_x + SET_TEST - 1,
                      L->test_y + SET_TEST - 1);
        fg = ui_color_white();
        bg = ui_color_black();
        result = "Double-click";
    } else {
        ui_fill_white(L->test_x, L->test_y, L->test_x + SET_TEST - 1,
                      L->test_y + SET_TEST - 1);
        fg = ui_color_black();
        bg = ui_color_white();
        result = (g_sample == 1) ? "Click" : "Click twice";
    }
    ui_rect(L->test_x, L->test_y, L->test_x + SET_TEST - 1, L->test_y + SET_TEST - 1,
            ui_color_black());
    tw = settings_font8_width("Test");
    ui_text_face(UI_FONT_PC8X8, L->test_x + (SET_TEST - tw) / 2,
                 L->test_y + (SET_TEST - 8) / 2, "Test", fg, bg);
    ui_text_face(UI_FONT_PC8X8, L->test_x + SET_TEST + 12,
                 L->test_y + (SET_TEST - 8) / 2, result, ui_color_black(),
                 ui_color_white());
}

static void
wheel_from_draft(void)
{
    ui_set_wheel(settings_draft.wheel);
}

void
settings_restore_wheel(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_set_wheel(live.wheel);
}

void
settings_mouse_sample(int mx, int my, long t)
{
    int dx, dy;
    long dt;

    dx = mx - g_sample_x;
    dy = my - g_sample_y;
    dt = t - g_sample_t;
    if (g_sample_t != 0 && dt >= 0 && dt < (long)settings_draft.dblclick_ms && dx < 4
        && dx > -4 && dy < 4 && dy > -4) {
        g_sample = 2;
    } else {
        g_sample = 1;
    }
    g_sample_t = t;
    g_sample_x = mx;
    g_sample_y = my;
}

static void
set_slider(int hit, int value)
{
    if (value < 0) {
        value = 0;
    }
    if (value > SET_SLIDER_N) {
        value = SET_SLIDER_N;
    }
    if (hit == HIT_SPEED) {
        settings_draft.mouse = value;
    } else {
        settings_draft.dblclick_ms = dbl_ms(value);
    }
    settings_invalidate(NULL);
}

static void
layout_mouse(SetLay *L)
{
    L->mouse_y = L->py + 16;
    L->speed_x = L->gx + 60;
    L->swap_buttons_y = L->mouse_y + 20;
    L->wheel_y = L->swap_buttons_y + 18;
    L->speed_y = L->py + 94;
    L->dbl_y = L->speed_y + 44;
    L->fast_x = L->speed_x + SET_TRACK_W + 8;
    L->ms_x = L->gx + 244;
    L->test_x = L->gx + SET_IN;
    L->test_y = L->py + SET_MOUSE_TEST_Y + 16;
}

static int
hit_mouse(const SetLay *L, int mx, int my, int *idx)
{
    int lw;

    (void)idx;
    lw = ui_text_width(SET_SWAP_BUTTONS_LBL);
    if (ui_in_rect(mx, my, L->gx + SET_IN, L->swap_buttons_y, SET_BOX + 8 + lw, 16)) {
        return HIT_SWAP_BUTTONS;
    }
    lw = ui_text_width(SET_WHEEL_LBL);
    if (ui_in_rect(mx, my, L->gx + SET_IN, L->wheel_y, SET_BOX + 8 + lw, 16)) {
        return HIT_WHEEL;
    }
    if (ui_in_rect(mx, my, L->speed_x, L->speed_y, SET_TRACK_W, 20)) {
        return HIT_SPEED;
    }
    if (ui_in_rect(mx, my, L->speed_x, L->dbl_y, SET_TRACK_W, 20)) {
        return HIT_DBL;
    }
    if (ui_in_rect(mx, my, L->test_x, L->test_y, SET_TEST, SET_TEST)) {
        return HIT_SAMPLE;
    }
    return HIT_NONE;
}

void
settings_draw_mouse(const SetLay *L, int focus)
{
    char ms[32];

    ui_draw_group(L->gx, L->mouse_y, L->gw, SET_MOUSE_GROUP_H, "Mouse");
    ui_draw_group(L->gx, L->py + SET_MOUSE_TEST_Y, L->gw, SET_MOUSE_TEST_H,
                  "Double-click test");
    settings_draw_check(L->gx + SET_IN, L->swap_buttons_y + 1,
                        settings_draft.swapbuttons, HIT_SWAP_BUTTONS);
    if (focus == HIT_SWAP_BUTTONS) {
        ui_draw_focus_outline(L->gx + SET_IN, L->swap_buttons_y + 1, SET_BOX, SET_BOX,
                              UI_DEFAULT_RING);
    }
    ui_text(L->gx + SET_IN + SET_BOX + 8, L->swap_buttons_y, SET_SWAP_BUTTONS_LBL,
            ui_color_black(), ui_color_white());
    settings_draw_check(L->gx + SET_IN, L->wheel_y + 1, settings_draft.wheel,
                        HIT_WHEEL);
    if (focus == HIT_WHEEL) {
        ui_draw_focus_outline(L->gx + SET_IN, L->wheel_y + 1, SET_BOX, SET_BOX,
                              UI_DEFAULT_RING);
    }
    ui_text(L->gx + SET_IN + SET_BOX + 8, L->wheel_y, SET_WHEEL_LBL, ui_color_black(),
            ui_color_white());
    ui_text(L->gx + SET_IN, L->speed_y - 18, "Speed", ui_color_black(),
            ui_color_white());
    ui_text_face(UI_FONT_PC8X8, L->slow_x, L->speed_y + 4, "Slow", ui_color_black(),
                 ui_color_white());
    settings_draw_slider_steps(L->speed_x, L->speed_y, settings_draft.mouse,
                               SET_SLIDER_N);
    if (focus == HIT_SPEED) {
        ui_draw_focus_outline(L->speed_x, L->speed_y, SET_TRACK_W, 20, UI_DEFAULT_RING);
    }
    ui_text_face(UI_FONT_PC8X8, L->fast_x, L->speed_y + 4, "Fast", ui_color_black(),
                 ui_color_white());

    ui_text(L->gx + SET_IN, L->dbl_y - 18, "Double-click", ui_color_black(),
            ui_color_white());
    ui_text_face(UI_FONT_PC8X8, L->slow_x, L->dbl_y + 4, "Slow", ui_color_black(),
                 ui_color_white());
    settings_draw_slider_steps(L->speed_x, L->dbl_y,
                               dbl_index(settings_draft.dblclick_ms), SET_SLIDER_N);
    if (focus == HIT_DBL) {
        ui_draw_focus_outline(L->speed_x, L->dbl_y, SET_TRACK_W, 20, UI_DEFAULT_RING);
    }
    ui_text_face(UI_FONT_PC8X8, L->fast_x, L->dbl_y + 4, "Fast", ui_color_black(),
                 ui_color_white());
    sprintf(ms, "%d ms", settings_draft.dblclick_ms);
    ui_text_face(UI_FONT_PC8X8, L->ms_x, L->dbl_y + 4, ms, ui_color_black(),
                 ui_color_white());
    draw_test(L);
}

static void
defaults_mouse(const FinderPrefs *defaults)
{
    settings_draft.mouse = defaults->mouse;
    settings_draft.swapbuttons = defaults->swapbuttons;
    settings_draft.dblclick_ms = defaults->dblclick_ms;
    settings_draft.wheel = defaults->wheel;
    g_sample = 0;
    g_sample_t = 0;
    wheel_from_draft();
}

static void
activate_mouse(UiWindow *w, int focus)
{
    if (focus == HIT_SWAP_BUTTONS) {
        settings_draft.swapbuttons =
            settings_draft.swapbuttons ? FINDER_FALSE : FINDER_TRUE;
        settings_invalidate(w);
    }
    if (focus == HIT_WHEEL) {
        settings_draft.wheel = settings_draft.wheel ? 0 : 1;
        wheel_from_draft();
        settings_invalidate(w);
    }
}

static int
focus_mouse(const SetLay *L, int focus, int *y, int *h)
{
    (void)h;
    switch (focus) {
    case HIT_SPEED:
        *y = L->speed_y;
        break;
    case HIT_DBL:
        *y = L->dbl_y;
        break;
    case HIT_SWAP_BUTTONS:
        *y = L->swap_buttons_y;
        break;
    case HIT_WHEEL:
        *y = L->wheel_y;
        break;
    default:
        return 0;
    }
    return 1;
}

void
settings_mouse_reset(void)
{
    g_sample = 0;
    g_sample_t = 0;
}

void
settings_mouse_slider(const SetLay *L, int hit, int mx)
{
    int v;

    v = slider_value(mx, L->speed_x);
    if (hit == HIT_SPEED) {
        settings_draft.mouse = v;
    } else {
        settings_draft.dblclick_ms = dbl_ms(v);
    }
}

int
settings_mouse_key(int focus, long k)
{
    unsigned long slider;

    if (focus != HIT_SPEED && focus != HIT_DBL) return 0;
    slider = focus == HIT_SPEED ? settings_draft.mouse
                                : dbl_index(settings_draft.dblclick_ms);
    if (!ui_slider_key(k, SET_SLIDER_N, 1, &slider)) return 0;
    set_slider(focus, (int)slider);
    return 1;
}

static const int k_mouse[] = {HIT_PAGES, HIT_SWAP_BUTTONS, HIT_WHEEL,
                              HIT_SPEED, HIT_DBL,          HIT_DEFAULTS,
                              HIT_OK,    HIT_CANCEL,       HIT_APPLY};

const SettingsPage settings_mouse = {
    .height = SET_MOUSE_TEST_Y + SET_MOUSE_TEST_H + 8,
    .layout = layout_mouse,
    .hit = hit_mouse,
    .focus_chain = k_mouse,
    .focus_count = sizeof(k_mouse) / sizeof(k_mouse[0]),
    .focus_bounds = focus_mouse,
    .defaults = defaults_mouse,
    .activate = activate_mouse,
};
