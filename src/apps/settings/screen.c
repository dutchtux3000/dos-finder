#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/settings/settings_internal.h"
#include "shell/app.h"

#define SET_MIN_FIELD_W 32
#define SET_MIN_UNIT_GAP 8
#define SET_MIN_UNIT "min"
#define SET_SCREEN_H     312
#define SET_PERF_H       72
#define SET_DRAG_LBL   "Show window while dragging"
#define SET_SCROLL_LBL "Show contents while scrolling"

static const char *const k_saver_styles[PREFS_SAVER_N] = {"Blank", "Random Icons",
                                                          "DVD"};
/* Minutes are a plain field with a caller-defined numeric filter. */
static char g_minutes_text[13];
static UiTextField g_minutes_field;
static int g_minutes_drag;
/* One label at a time. ui_text draws it before the next call. */
static char g_size_label[20];

static int
minutes_accept(void *ctx, const char *text)
{
    (void)ctx;
    return text[strspn(text, "0123456789")] == '\0';
}

void
settings_minutes_set(int value, int select_all)
{
    char text[4];

    settings_draft.savermin = plat_clamp_int(value, 1, 60);
    sprintf(text, "%d", settings_draft.savermin);
    ui_field_set(g_minutes_text, &g_minutes_field, text, select_all,
                 sizeof(g_minutes_text));
    g_minutes_field.maxlen = 2;
    g_minutes_field.accept = minutes_accept;
}

void
settings_minutes_edit(int value, int select_all)
{
    char text[4];

    settings_draft.savermin = plat_clamp_int(value, 1, 60);
    sprintf(text, "%d", settings_draft.savermin);
    ui_field_replace_all(g_minutes_text, &g_minutes_field, text);
    if (select_all) {
        ui_field_key(g_minutes_text, &g_minutes_field, UI_KEY_CONTROL_A, 0);
    }
}

static const char *
depth_name(int bpp)
{
    if (bpp == 4) {
        return "16 colors";
    }
    if (bpp == 8) {
        return "256 colors";
    }
    if (bpp == 16) {
        return "16-bit";
    }
    if (bpp == 24) {
        return "24-bit";
    }
    if (bpp == 32) {
        return "32-bit";
    }
    return "Custom";
}

static const char *
size_text(int w, int h)
{
    sprintf(g_size_label, "%d x %d", w, h);
    return g_size_label;
}

static int
res_index(int width, int height)
{
    int i, n, w, h;

    n = finder_mode_count();
    for (i = 0; i < n; i++) {
        finder_mode_size(i, &w, &h);
        if (w == width && h == height) {
            return i;
        }
    }
    return -1;
}

static int
bpp_row(void)
{
    int i, n, bpp;

    n = finder_mode_depth_count(settings_draft.width, settings_draft.height);
    for (i = 0; i < n; i++) {
        bpp = finder_mode_depth_at(settings_draft.width, settings_draft.height, i);
        if (bpp == settings_draft.bpp) {
            return i;
        }
    }
    return -1;
}

static const char *
res_caption(void)
{
    if (res_index(settings_draft.width, settings_draft.height) < 0) {
        return "Custom";
    }
    return size_text(settings_draft.width, settings_draft.height);
}

static const char *
bpp_caption(void)
{
    if (!finder_mode_has(settings_draft.width, settings_draft.height,
                         settings_draft.bpp)) {
        return "Custom";
    }
    return depth_name(settings_draft.bpp);
}

static void
drag_from_draft(void)
{
    ui_set_live_drag(settings_draft.livedrag);
}

void
settings_restore_drag(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_set_live_drag(live.livedrag);
}

static void
scroll_from_draft(void)
{
    ui_set_live_scroll(settings_draft.livescroll);
}

void
settings_restore_scroll(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_set_live_scroll(live.livescroll);
}

static void
apply_size(int row)
{
    int w, h, keep, n, i, bpp;

    finder_mode_size(row, &w, &h);
    if (w <= 0 || h <= 0) {
        return;
    }
    keep = settings_draft.bpp;
    settings_draft.width = w;
    settings_draft.height = h;
    n = finder_mode_depth_count(w, h);
    for (i = 0; i < n; i++) {
        bpp = finder_mode_depth_at(w, h, i);
        if (bpp == keep) {
            return;
        }
    }
    if (n > 0) {
        settings_draft.bpp = finder_mode_depth_at(w, h, 0);
    }
}

static void
layout_screen(SetLay *L)
{
    L->screen_y = L->py + 16;
    L->res_y = L->py + 36;
    L->bpp_y = L->res_y + 32;
    L->saver_y = L->py + 152;
    L->saverstyle_y = L->saver_y + 28;
    L->minutes_unit_x =
        (L->gx + L->gw - SET_IN)
        - ui_text_measure(UI_FONT_PC6X8, SET_MIN_UNIT, sizeof(SET_MIN_UNIT) - 1);
    L->minutes_plus_x = L->minutes_unit_x - SET_MIN_UNIT_GAP - UI_BTN_H;
    L->minutes_field_x = L->minutes_plus_x - SET_MIN_FIELD_W;
    L->minutes_x = L->minutes_field_x - UI_BTN_H;
    L->perf_y = L->py + 232;
    L->drag_x = L->gx + SET_IN;
    L->drag_y = L->perf_y + 20;
    L->live_x = L->drag_x;
    L->live_y = L->drag_y + 24;
}

static int
hit_screen(const SetLay *L, int mx, int my, int *idx)
{
    if (ui_in_rect(mx, my, L->gx + SET_IN, L->saver_y, 116, 20)) return HIT_SAVER;
    if (ui_in_rect(mx, my, L->minutes_x, L->saver_y - 2,
                   L->minutes_plus_x + UI_BTN_H - L->minutes_x, UI_BTN_H)) {
        *idx = mx < L->minutes_field_x ? -1 : mx >= L->minutes_plus_x ? 1 : 0;
        return HIT_SAVERMIN;
    }
    if (settings_hit_popup(L, mx, my, POP_RES)) {
        return HIT_RES;
    }
    if (settings_hit_popup(L, mx, my, POP_BPP)) {
        return HIT_BPP;
    }
    if (settings_hit_popup(L, mx, my, POP_SAVERSTYLE)) return HIT_SAVERSTYLE;
    if (ui_in_rect(mx, my, L->drag_x, L->drag_y,
                   SET_BOX + 8 + ui_text_width(SET_DRAG_LBL), 16)) {
        return HIT_DRAG;
    }
    if (ui_in_rect(mx, my, L->live_x, L->live_y,
                   SET_BOX + 8 + ui_text_width(SET_SCROLL_LBL), 16)) {
        return HIT_SCROLL;
    }
    return HIT_NONE;
}

void
settings_draw_screen(const SetLay *L, int focus)
{
    ui_draw_group(L->gx, L->screen_y, L->gw, 96, "Screen");
    ui_text(L->gx + SET_IN, L->res_y + (UI_BTN_H - 14) / 2, "Resolution",
            ui_color_black(), ui_color_white());
    if (settings_popup != POP_RES) {
        ui_draw_popup(L->pop_x, L->res_y, SET_POP_W, UI_BTN_H, res_caption(), 0,
                      focus == HIT_RES);
    }
    ui_text(L->gx + SET_IN, L->bpp_y + (UI_BTN_H - 14) / 2, "Colors", ui_color_black(),
            ui_color_white());
    if (settings_popup != POP_BPP) {
        ui_draw_popup(L->pop_x, L->bpp_y, SET_POP_W, UI_BTN_H, bpp_caption(), 0,
                      focus == HIT_BPP);
    }

    ui_draw_group(L->gx, L->py + 128, L->gw, 88, "Screensaver");
    settings_draw_check(L->gx + SET_IN, L->saver_y + 1, settings_draft.saver,
                        HIT_SAVER);
    ui_text(L->gx + SET_IN + SET_BOX + 8, L->saver_y, "Screensaver", ui_color_black(),
            ui_color_white());
    if (focus == HIT_SAVER) {
        ui_draw_focus_outline(L->gx + SET_IN, L->saver_y + 1, SET_BOX, SET_BOX,
                              UI_DEFAULT_RING);
    }
    ui_draw_button(L->minutes_x, L->saver_y - 2, UI_BTN_H, UI_BTN_H, "-", 0, 0);
    g_minutes_field.focused = focus == HIT_SAVERMIN;
    ui_field_draw(L->minutes_field_x, L->saver_y - 2, SET_MIN_FIELD_W, UI_BTN_H,
                  g_minutes_text, &g_minutes_field);
    ui_draw_button(L->minutes_plus_x, L->saver_y - 2, UI_BTN_H, UI_BTN_H, "+", 0, 0);
    ui_text_face(UI_FONT_PC6X8, L->minutes_unit_x, L->saver_y + 4, SET_MIN_UNIT,
                 ui_color_black(), ui_color_white());
    ui_text(L->gx + SET_IN, L->saverstyle_y + (UI_BTN_H - 14) / 2, "Style",
            ui_color_black(), ui_color_white());
    if (settings_popup != POP_SAVERSTYLE) {
        ui_draw_popup(L->pop_x, L->saverstyle_y, SET_POP_W, UI_BTN_H,
                      k_saver_styles[settings_draft.saverstyle], 0,
                      focus == HIT_SAVERSTYLE);
    }

    ui_draw_group(L->gx, L->perf_y, L->gw, SET_PERF_H, "Performance");
    settings_draw_check(L->drag_x, L->drag_y + 1, settings_draft.livedrag, HIT_DRAG);
    if (focus == HIT_DRAG) {
        ui_draw_focus_outline(L->drag_x, L->drag_y + 1, SET_BOX, SET_BOX,
                              UI_DEFAULT_RING);
    }
    ui_text(L->drag_x + SET_BOX + 8, L->drag_y, SET_DRAG_LBL, ui_color_black(),
            ui_color_white());
    settings_draw_check(L->live_x, L->live_y + 1, settings_draft.livescroll,
                        HIT_SCROLL);
    if (focus == HIT_SCROLL) {
        ui_draw_focus_outline(L->live_x, L->live_y + 1, SET_BOX, SET_BOX,
                              UI_DEFAULT_RING);
    }
    ui_text(L->live_x + SET_BOX + 8, L->live_y, SET_SCROLL_LBL, ui_color_black(),
            ui_color_white());
}

static void
defaults_screen(const FinderPrefs *defaults)
{
    settings_draft.livedrag = defaults->livedrag;
    settings_draft.livescroll = defaults->livescroll;
    drag_from_draft();
    scroll_from_draft();
    settings_draft.width = defaults->width;
    settings_draft.height = defaults->height;
    settings_draft.bpp = defaults->bpp;
    settings_draft.saver = defaults->saver;
    settings_draft.saverstyle = defaults->saverstyle;
    settings_minutes_set(defaults->savermin, 0);
    /* Keep the default size usable on drivers without 16 colors. */
    if (!finder_mode_has(defaults->width, defaults->height, defaults->bpp)
        && finder_mode_depth_count(defaults->width, defaults->height) > 0) {
        settings_draft.bpp = finder_mode_depth_at(defaults->width, defaults->height, 0);
    }
}

static void
activate_screen(UiWindow *w, int focus)
{
    if (focus == HIT_SAVER) {
        settings_draft.saver = !settings_draft.saver;
        settings_invalidate(w);
        return;
    }
    if (focus == HIT_DRAG) {
        settings_draft.livedrag = settings_draft.livedrag ? 0 : 1;
        drag_from_draft();
        settings_invalidate(w);
        return;
    }
    if (focus == HIT_SCROLL) {
        settings_draft.livescroll = settings_draft.livescroll ? 0 : 1;
        scroll_from_draft();
        settings_invalidate(w);
    }
}

static int
focus_screen(const SetLay *L, int focus, int *y, int *h)
{
    (void)h;
    switch (focus) {
    case HIT_DRAG:
        *y = L->drag_y;
        break;
    case HIT_SCROLL:
        *y = L->live_y;
        break;
    case HIT_RES:
        *y = L->res_y;
        break;
    case HIT_BPP:
        *y = L->bpp_y;
        break;
    case HIT_SAVER:
    case HIT_SAVERMIN:
        *y = L->saver_y;
        break;
    case HIT_SAVERSTYLE:
        *y = L->saverstyle_y;
        break;
    default:
        return 0;
    }
    return 1;
}

int
settings_minutes_ibeam(const SetLay *L, int mx, int my)
{
    return ui_in_rect(mx, my, L->gx, L->vy, L->gw, L->vh)
           && ui_in_rect(mx, my, L->minutes_field_x, L->saver_y - 2, SET_MIN_FIELD_W,
                         UI_BTN_H);
}

const UiTextField *
settings_minutes_field(void)
{
    return &g_minutes_field;
}

void
settings_minutes_press(const SetLay *L, int idx, int mx, int my, long t, int shift)
{
    g_minutes_drag = idx == 0;
    if (idx != 0) {
        settings_minutes_edit(settings_draft.savermin + idx, 1);
    } else {
        ui_field_press(g_minutes_text, &g_minutes_field, mx, my,
                       ui_field_text_x(L->minutes_field_x), t, shift);
    }
}

int
settings_minutes_move(UiWindow *w, const SetLay *L, int mx)
{
    if (!g_minutes_drag) return 0;
    ui_field_drag(g_minutes_text, &g_minutes_field, mx,
                  ui_field_text_x(L->minutes_field_x));
    settings_invalidate(w);
    return 1;
}

int
settings_minutes_key(UiWindow *w, const UiInputEvent *ev)
{
    long k;

    k = ev->key;
    if (k == UI_KEY_RETURN || k == '\r' || k == '\n') {
        settings_minutes_edit(settings_draft.savermin, 1);
    } else if (k == UI_KEY_UP || k == UI_KEY_DOWN || k == '+' || k == '-') {
        settings_minutes_edit(
            settings_draft.savermin + ((k == UI_KEY_UP || k == '+') ? 1 : -1), 1);
    } else {
        if (!ui_field_input(g_minutes_text, &g_minutes_field, ev)) return 0;
        settings_draft.savermin = plat_clamp_int(atoi(g_minutes_text), 1, 60);
    }
    settings_invalidate(w);
    return 1;
}

int
settings_screen_pop_count(int pop)
{
    if (pop == POP_SAVERSTYLE) return PREFS_SAVER_N;
    if (pop == POP_RES) return finder_mode_count();
    if (pop == POP_BPP) {
        return finder_mode_depth_count(settings_draft.width, settings_draft.height);
    }
    return 0;
}

const char *
settings_screen_pop_label(int pop, int row)
{
    int w, h, bpp;

    if (pop == POP_SAVERSTYLE) return k_saver_styles[row];
    if (pop == POP_RES) {
        finder_mode_size(row, &w, &h);
        return size_text(w, h);
    }
    bpp = finder_mode_depth_at(settings_draft.width, settings_draft.height, row);
    return depth_name(bpp);
}

int
settings_screen_pop_selected(int pop)
{
    if (pop == POP_SAVERSTYLE) return settings_draft.saverstyle;
    if (pop == POP_RES) return res_index(settings_draft.width, settings_draft.height);
    if (pop == POP_BPP) return bpp_row();
    return -1;
}

void
settings_screen_pop_choose(int pop, int row)
{
    if (pop == POP_SAVERSTYLE) {
        settings_draft.saverstyle = row;
    } else if (pop == POP_RES) {
        apply_size(row);
    } else if (pop == POP_BPP) {
        settings_draft.bpp =
            finder_mode_depth_at(settings_draft.width, settings_draft.height, row);
    }
}

static const int k_screen[] = {HIT_PAGES,    HIT_RES,        HIT_BPP,    HIT_SAVER,
                               HIT_SAVERMIN, HIT_SAVERSTYLE, HIT_DRAG,   HIT_SCROLL,
                               HIT_DEFAULTS, HIT_OK,         HIT_CANCEL, HIT_APPLY};

const SettingsPage settings_screen = {
    .height = SET_SCREEN_H,
    .layout = layout_screen,
    .hit = hit_screen,
    .focus_chain = k_screen,
    .focus_count = sizeof(k_screen) / sizeof(k_screen[0]),
    .focus_bounds = focus_screen,
    .defaults = defaults_screen,
    .activate = activate_screen,
};
