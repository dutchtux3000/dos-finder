#include "apps/settings/settings_internal.h"

void
settings_preview_clock(void)
{
    ui_datetime_set(settings_draft.hour12, settings_draft.dateformat);
    ui_clock_set_seconds(settings_draft.seconds);
    ui_mark_dirty();
}

void
settings_restore_clock(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_datetime_set(live.hour12, live.dateformat);
    ui_clock_set_seconds(live.seconds);
    /* A cancelled date/time preview also changes timestamps in other windows. */
    if (settings_draft.hour12 != live.hour12
        || settings_draft.dateformat != live.dateformat
        || settings_draft.seconds != live.seconds) {
        ui_mark_dirty();
    }
}

static void
layout_datetime(SetLay *L)
{
    L->sec_x = L->gx + SET_IN;
    L->sec_y = L->py + 100;
    L->datetime_y = L->py + 16;
    L->time_y = L->datetime_y + 20;
    L->date_y = L->time_y + 32;
    L->zone_y = L->sec_y + 24;
}

static int
hit_datetime(const SetLay *L, int mx, int my, int *idx)
{
    int lw;

    (void)idx;
    lw = ui_text_width("Show seconds");
    if (ui_in_rect(mx, my, L->sec_x, L->sec_y, SET_BOX + 8 + lw, 16)) {
        return HIT_SECONDS;
    }
    if (settings_hit_popup(L, mx, my, POP_TIMEFORMAT)) return HIT_TIMEFORMAT;
    if (settings_hit_popup(L, mx, my, POP_DATEFORMAT)) return HIT_DATEFORMAT;
    if (settings_hit_popup(L, mx, my, POP_TIMEZONE)) return HIT_TIMEZONE;
    return HIT_NONE;
}

void
settings_draw_datetime(const SetLay *L, int focus)
{
    ui_draw_group(L->gx, L->datetime_y, L->gw, 140, "Date and Time");
    ui_text(L->gx + SET_IN, L->time_y + (UI_BTN_H - 14) / 2, "Time format",
            ui_color_black(), ui_color_white());
    if (settings_popup != POP_TIMEFORMAT) {
        ui_draw_popup(L->pop_x, L->time_y, SET_POP_W, UI_BTN_H,
                      settings_draft.hour12 ? "12-hour (AM/PM)" : "24-hour", 0,
                      focus == HIT_TIMEFORMAT);
    }
    ui_text(L->gx + SET_IN, L->date_y + (UI_BTN_H - 14) / 2, "Date format",
            ui_color_black(), ui_color_white());
    if (settings_popup != POP_DATEFORMAT) {
        ui_draw_popup(L->pop_x, L->date_y, SET_POP_W, UI_BTN_H,
                      ui_date_format_label(settings_draft.dateformat), 0,
                      focus == HIT_DATEFORMAT);
    }
    settings_draw_check(L->sec_x, L->sec_y + 1, settings_draft.seconds, HIT_SECONDS);
    if (focus == HIT_SECONDS) {
        ui_draw_focus_outline(L->sec_x, L->sec_y + 1, SET_BOX, SET_BOX,
                              UI_DEFAULT_RING);
    }
    ui_text(L->sec_x + SET_BOX + 8, L->sec_y, "Show seconds", ui_color_black(),
            ui_color_white());
    ui_text(L->gx + SET_IN, L->zone_y + (UI_BTN_H - 14) / 2, "Time zone",
            ui_color_black(), ui_color_white());
    if (settings_popup != POP_TIMEZONE) {
        ui_draw_popup(L->pop_x, L->zone_y, SET_POP_W, UI_BTN_H,
                      plat_timezone_label(settings_draft.timezone), 0,
                      focus == HIT_TIMEZONE);
    }
}

static void
defaults_datetime(const FinderPrefs *defaults)
{
    settings_draft.hour12 = defaults->hour12;
    settings_draft.dateformat = defaults->dateformat;
    settings_draft.timezone = defaults->timezone;
    settings_draft.seconds = defaults->seconds;
    settings_preview_clock();
}

static void
activate_datetime(UiWindow *w, int focus)
{
    if (focus == HIT_SECONDS) {
        settings_draft.seconds = settings_draft.seconds ? 0 : 1;
        settings_preview_clock();
        settings_invalidate(w);
        return;
    }
}

static int
focus_datetime(const SetLay *L, int focus, int *y, int *h)
{
    (void)h;
    switch (focus) {
    case HIT_TIMEFORMAT:
        *y = L->time_y;
        break;
    case HIT_DATEFORMAT:
        *y = L->date_y;
        break;
    case HIT_TIMEZONE:
        *y = L->zone_y;
        break;
    case HIT_SECONDS:
        *y = L->sec_y;
        break;
    default:
        return 0;
    }
    return 1;
}

static const int k_datetime[] = {HIT_PAGES,   HIT_TIMEFORMAT, HIT_DATEFORMAT,
                                 HIT_SECONDS, HIT_TIMEZONE,   HIT_DEFAULTS,
                                 HIT_OK,      HIT_CANCEL,     HIT_APPLY};

const SettingsPage settings_datetime = {
    .height = 156,
    .layout = layout_datetime,
    .hit = hit_datetime,
    .focus_chain = k_datetime,
    .focus_count = sizeof(k_datetime) / sizeof(k_datetime[0]),
    .focus_bounds = focus_datetime,
    .defaults = defaults_datetime,
    .activate = activate_datetime,
};
