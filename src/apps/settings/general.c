#include <stdio.h>
#include <string.h>

#include "apps/settings/settings_internal.h"
#include "res/resources.h"
#include "shell/app.h"

#define SET_PREV     64
#define SET_BAR      7
#define SET_SW       16
#define SET_SW_GAP   3
#define SET_PW       28
#define SET_PH       16
#define SET_PG       4
#define SET_CLEAR_VIEWS_W 176
#define SET_GENERAL_H    400
#define SET_REMEMBER_LBL "Remember open windows"
#define SET_CLEAR_VIEWS_LBL "Clear saved views..."
#define SET_DARK_LBL  "Dark mode"

static const char *const k_folder_views[PREFS_FOLDER_VIEW_N] = {
    "Icon view", "List by Name", "List by Size", "List by Kind", "List by Date"};
/* The compact grids share coordinates for painting and hit-testing. */
static void
swatch_xy(const SetLay *L, int pattern, int index, int *x, int *y)
{
    int columns;

    columns = pattern ? 5 : 8;
    *x = (pattern ? L->pat_x : L->color_x)
         + (index % columns) * (pattern ? SET_PW + SET_PG : SET_SW + SET_SW_GAP);
    *y = (pattern ? L->pat_y : L->color_y)
         + (index / columns) * (pattern ? SET_PH + 8 : SET_SW + 6);
}

static void
draw_preview(int x, int y)
{
    int s;

    s = SET_PREV;
    patterns_preview(x + 1, y + 1, x + s - 2, y + s - 2, settings_draft.color,
                     settings_draft.pattern);
    ui_fill_white(x + 1, y + 1, x + s - 2, y + SET_BAR - 1);
    ui_line(x + 1, y + SET_BAR, x + s - 2, y + SET_BAR, ui_color_black());
    ui_rect(x, y, x + s - 1, y + s - 1, ui_color_black());
}

static void
dark_apply(int on)
{
    int before;

    before = ui_dark();
    ui_set_dark(on);
    if (ui_dark() != before) {
        ui_mark_dirty();
    }
}

static void
dark_from_draft(void)
{
    dark_apply(settings_draft.dark);
}

void
settings_restore_dark(void)
{
    FinderPrefs live;

    prefs_get(&live);
    dark_apply(live.dark);
}

static void
layout_general(SetLay *L)
{
    L->desk_y = L->py + 16;
    L->prev_x = L->gx + SET_IN;
    L->color_x = L->prev_x + SET_PREV + 12;
    L->color_y = L->py + 48;
    L->pat_x = L->color_x;
    L->pat_y = L->py + 112;
    L->dark_y = L->py + 160;
    L->prev_y = L->color_y;
    L->files_y = L->py + 208;
    L->folderview_y = L->files_y + 20;
    L->clear_views_x = (L->gx + L->gw - SET_IN) - SET_CLEAR_VIEWS_W;
    L->clear_views_y = L->files_y + 56;
    L->remember_y = L->files_y + 86;
    L->menu_y = L->py + 352;
}

static int
hit_general(const SetLay *L, int mx, int my, int *idx)
{
    int i, x, y;

    if (ui_in_rect(mx, my, L->key_x, L->menu_y, SET_TRACK_W, 20)) {
        return HIT_MENUBLINK;
    }
    for (i = 0; i < 16; i++) {
        swatch_xy(L, 0, i, &x, &y);
        if (ui_in_rect(mx, my, x, y, SET_SW, SET_SW)) {
            *idx = i;
            return HIT_COLOR;
        }
    }
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        swatch_xy(L, 1, i, &x, &y);
        if (ui_in_rect(mx, my, x, y, SET_PW, SET_PH)) {
            *idx = i;
            return HIT_PAT;
        }
    }
    if (ui_in_rect(mx, my, L->drag_x, L->dark_y,
                   SET_BOX + 8 + ui_text_width(SET_DARK_LBL), 16)) {
        return HIT_DARK;
    }
    if (settings_hit_popup(L, mx, my, POP_FOLDERVIEW)) return HIT_FOLDERVIEW;
    if (ui_in_rect(mx, my, L->drag_x, L->remember_y,
                   SET_BOX + 8 + ui_text_width(SET_REMEMBER_LBL), 16)) {
        return HIT_REMEMBER;
    }
    if (ui_in_rect(mx, my, L->clear_views_x, L->clear_views_y, SET_CLEAR_VIEWS_W,
                   UI_BTN_H)) {
        return HIT_CLEAR_VIEWS;
    }
    return HIT_NONE;
}

void
settings_draw_general(const SetLay *L, int focus)
{
    int i, sx, sy, tw;
    char ms[32];

    ui_draw_group(L->gx, L->desk_y, L->gw, 176, "Desktop");
    ui_draw_group(L->gx, L->files_y, L->gw, 112, "Files Windows");
    ui_draw_group(L->gx, L->menu_y - 16, L->gw, 48, "Menu blinking");
    ui_text_face(UI_FONT_PC8X8, L->slow_x, L->menu_y + 4, "Off", ui_color_black(),
                 ui_color_white());
    settings_draw_slider_steps(L->key_x, L->menu_y, settings_draft.menublink, 3);
    if (focus == HIT_MENUBLINK) {
        ui_draw_focus_outline(L->key_x, L->menu_y, SET_TRACK_W, 20, UI_DEFAULT_RING);
    }
    ui_text_face(UI_FONT_PC8X8, L->fast_x, L->menu_y + 4, "3", ui_color_black(),
                 ui_color_white());
    if (settings_draft.menublink == 0) {
        strcpy(ms, "Off");
    } else {
        sprintf(ms, "%d", settings_draft.menublink);
    }
    ui_text_face(UI_FONT_PC8X8, L->ms_x, L->menu_y + 4, ms, ui_color_black(),
                 ui_color_white());
    ui_text(L->color_x, L->color_y - 18, "Color", ui_color_black(), ui_color_white());
    for (i = 0; i < 16; i++) {
        swatch_xy(L, 0, i, &sx, &sy);
        ui_draw_swatch(sx, sy, SET_SW, SET_SW, i, -1, i == settings_draft.color,
                       focus == HIT_COLOR && i == settings_draft.color);
    }
    ui_text(L->pat_x, L->pat_y - 18, "Pattern", ui_color_black(), ui_color_white());
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        swatch_xy(L, 1, i, &sx, &sy);
        ui_draw_swatch(sx, sy, SET_PW, SET_PH, settings_draft.color, i,
                       i == settings_draft.pattern,
                       focus == HIT_PAT && i == settings_draft.pattern);
    }
    tw = settings_font8_width("Preview");
    ui_text_face(UI_FONT_PC8X8, L->prev_x + (SET_PREV - tw) / 2, L->color_y - 16,
                 "Preview", ui_color_black(), ui_color_white());
    draw_preview(L->prev_x, L->prev_y);
    settings_draw_check(L->drag_x, L->dark_y + 1, settings_draft.dark, HIT_DARK);
    if (focus == HIT_DARK) {
        ui_draw_focus_outline(L->drag_x, L->dark_y + 1, SET_BOX, SET_BOX,
                              UI_DEFAULT_RING);
    }
    ui_text(L->drag_x + SET_BOX + 8, L->dark_y, SET_DARK_LBL, ui_color_black(),
            ui_color_white());

    ui_text(L->gx + SET_IN, L->folderview_y + (UI_BTN_H - 14) / 2, "Default view",
            ui_color_black(), ui_color_white());
    if (settings_popup != POP_FOLDERVIEW) {
        ui_draw_popup(L->pop_x, L->folderview_y, SET_POP_W, UI_BTN_H,
                      k_folder_views[settings_draft.folderview], 0,
                      focus == HIT_FOLDERVIEW);
    }
    ui_draw_button(L->clear_views_x, L->clear_views_y, SET_CLEAR_VIEWS_W, UI_BTN_H,
                   SET_CLEAR_VIEWS_LBL,
                   settings_hit == HIT_CLEAR_VIEWS && settings_over,
                   focus == HIT_CLEAR_VIEWS);
    settings_draw_check(L->drag_x, L->remember_y + 1, settings_remember, HIT_REMEMBER);
    if (focus == HIT_REMEMBER) {
        ui_draw_focus_outline(L->drag_x, L->remember_y + 1, SET_BOX, SET_BOX,
                              UI_DEFAULT_RING);
    }
    ui_text(L->drag_x + SET_BOX + 8, L->remember_y, SET_REMEMBER_LBL, ui_color_black(),
            ui_color_white());
}

static void
defaults_general(const FinderPrefs *defaults)
{
    settings_draft.color = defaults->color;
    settings_draft.pattern = defaults->pattern;
    settings_draft.folderview = defaults->folderview;
    settings_draft.menublink = defaults->menublink;
    settings_draft.dark = defaults->dark;
    dark_from_draft();
    settings_remember = 0;
}

static void
activate_general(UiWindow *w, int focus)
{
    int choice;

    if (focus == HIT_CLEAR_VIEWS) {
        choice = ui_confirm3(
            "Clear saved views for all locations, or only for FTP folders, floppies, and CDs?",
            "All", "Cancel", "Remote / Media");
        if ((choice == 1 || choice == 2) && app_clear_folder_views(choice == 2) != 0) {
            ui_error("Cannot clear saved views.");
        }
        return;
    }
    if (focus == HIT_REMEMBER) {
        settings_remember = !settings_remember;
        settings_invalidate(w);
    }
    if (focus == HIT_DARK) {
        settings_draft.dark = settings_draft.dark ? 0 : 1;
        dark_from_draft();
        settings_invalidate(w);
    }
}

static int
focus_general(const SetLay *L, int focus, int *y, int *h)
{
    switch (focus) {
    case HIT_COLOR:
        *y = L->color_y - 16;
        *h = 60;
        break;
    case HIT_PAT:
        *y = L->pat_y - 16;
        *h = 60;
        break;
    case HIT_DARK:
        *y = L->dark_y;
        break;
    case HIT_FOLDERVIEW:
        *y = L->folderview_y;
        break;
    case HIT_REMEMBER:
        *y = L->remember_y;
        break;
    case HIT_CLEAR_VIEWS:
        *y = L->clear_views_y;
        break;
    case HIT_MENUBLINK:
        *y = L->menu_y;
        break;
    default:
        return 0;
    }
    return 1;
}

const char *
settings_folder_view_label(int row)
{
    return k_folder_views[row];
}

int
settings_general_key(UiWindow *w, int focus, long k)
{
    int n, *value;

    if (focus != HIT_COLOR && focus != HIT_PAT) return 0;
    value = focus == HIT_COLOR ? &settings_draft.color : &settings_draft.pattern;
    n = focus == HIT_COLOR ? 16 : UI_DESK_PATTERNS;
    if (!ui_swatch_key(k, n, value)) return 0;
    settings_invalidate(w);
    return 1;
}

static const int k_general[] = {HIT_PAGES,    HIT_COLOR,      HIT_PAT,
                                HIT_DARK,     HIT_FOLDERVIEW, HIT_CLEAR_VIEWS,
                                HIT_REMEMBER, HIT_MENUBLINK,  HIT_DEFAULTS,
                                HIT_OK,       HIT_CANCEL,     HIT_APPLY};

const SettingsPage settings_general = {
    .height = SET_GENERAL_H,
    .layout = layout_general,
    .hit = hit_general,
    .focus_chain = k_general,
    .focus_count = sizeof(k_general) / sizeof(k_general[0]),
    .focus_bounds = focus_general,
    .defaults = defaults_general,
    .activate = activate_general,
};
