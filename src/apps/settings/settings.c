#include "res/resources.h"
#include "shell/window.h"
#include "apps/help/topics.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgrx.h>
#include <mgrxkeys.h>

#include "shell/app.h"
#include "apps/settings/settings.h"
#include "shell/prefs.h"
#include "shell/session.h"
#include "platform/ftp_net.h"
#include "platform/plat.h"
#include "ui/finderui.h"

/* A compact file-style page list and shared footer surround framed groups.
 * Live previews roll back on Cancel. Keyboard timing stays draft
 * until committed, except inside the Keyboard test field. */
#define SET_MARGIN   8
#define SET_IN       12
#define SET_COLUMN   96
#define SET_ICON_W   84
#define SET_PAGE_ROW 72
#define SET_PAGE_W   (SET_ICON_W - UI_SCROLL_W)
#define SET_POP_W    144
#define SET_POP_ROW  16
#define SET_MIN_FIELD_W 32
#define SET_MIN_UNIT_GAP 8
#define SET_MIN_UNIT "min"
#define SET_TRACK_W  120
#define SET_TEST     44
#define SET_PREV     64
#define SET_BAR      7
#define SET_SW       16
#define SET_SW_GAP   3
#define SET_PW       28
#define SET_PH       16
#define SET_PG       4
#define SET_DEFAULT_W 80
#define SET_CLEAR_VIEWS_W 176
#define SET_REFRESH_W 80
#define SET_NETWORK_GROUP_Y 16
#define SET_NETWORK_GROUP_PAD 28
#define SET_NETWORK_FIXED_ROWS 4
#define SET_NETWORK_ROW_H 14
#define SET_BOX      UI_CHECKBOX_SIZE
#define SET_SLIDER_N 8
#define SET_DRAG_LBL   "Show window while dragging"
#define SET_SCROLL_LBL "Show contents while scrolling"
#define SET_REMEMBER_LBL "Remember open windows"
#define SET_CLEAR_VIEWS_LBL "Clear saved views..."
#define SET_SOUND_LBL "Continue playing out of focus"
#define SET_WHEEL_LBL "Scroll with the mouse wheel"
#define SET_DARK_LBL  "Dark mode"

enum {
    HIT_NONE = 0,
    HIT_PAGES,
    HIT_DELAY,
    HIT_RATE,
    HIT_BLINK,
    HIT_KEYTEST,
    HIT_RES,
    HIT_BPP,
    HIT_SAVER,
    HIT_SAVERMIN,
    HIT_SAVERSTYLE,
    HIT_SPEED,
    HIT_DBL,
    HIT_WHEEL,
    HIT_SAMPLE,
    HIT_COLOR,
    HIT_PAT,
    HIT_DARK,
    HIT_TIMEFORMAT,
    HIT_DATEFORMAT,
    HIT_SECONDS,
    HIT_DRAG,
    HIT_FOLDERVIEW,
    HIT_REMEMBER,
    HIT_CLEAR_VIEWS,
    HIT_SCROLL,
    HIT_MENUBLINK,
    HIT_SOUND,
    HIT_REFRESH,
    HIT_BAR,
    HIT_DEFAULTS,
    HIT_CANCEL,
    HIT_APPLY,
    HIT_OK
};

enum {
    POP_NONE = 0,
    POP_RES = 1,
    POP_BPP = 2,
    POP_TIMEFORMAT,
    POP_DATEFORMAT,
    POP_FOLDERVIEW,
    POP_SAVERSTYLE
};

enum {
    PAGE_GENERAL, PAGE_SCREEN, PAGE_MOUSE, PAGE_KEYBOARD, PAGE_DATETIME,
    PAGE_NETWORK, PAGE_COUNT
};
static int g_page;
static NetworkInfo g_network_info;
static const char *g_network_status;
static int g_network_loaded;
static char g_keytext[64];
static UiTextField g_keyfield;
static FinderPrefs g_draft;
static int g_remember;
/* Minutes are a plain field with a caller-defined numeric filter. */
static char g_minutes_text[13];
static UiTextField g_minutes_field;
static int g_minutes_drag;
static int g_scroll[PAGE_COUNT];
static int g_page_scroll;
static int g_selector_tracking;
static int g_scroll_part, g_scroll_grab;
static int g_scroll_pending;
static long g_scroll_next;
/* One label at a time. ui_text draws it before the next call. */
static char g_size_label[20];
static int g_hit;
static int g_over;
static int g_sample;
static long g_sample_t;
static int g_sample_x;
static int g_sample_y;
static int g_pop;
static int g_pop_hilite;
static int g_pop_arm;
/* Opening release lands on the button the list covers, so that
 * release does not choose. A drag onto a later row, or a later click, does. */
static int g_pop_skip;
/* One control owns the keys. The window opens on OK. */
static int g_focus = HIT_OK;
/* On-screen order: page controls, then Defaults, OK, Cancel, Apply. */
static const int k_general[] = {
    HIT_PAGES, HIT_COLOR, HIT_PAT, HIT_DARK, HIT_FOLDERVIEW, HIT_CLEAR_VIEWS,
    HIT_REMEMBER, HIT_MENUBLINK,
    HIT_DEFAULTS, HIT_OK, HIT_CANCEL, HIT_APPLY
};
static const int k_screen[] = {
    HIT_PAGES, HIT_RES, HIT_BPP, HIT_SAVER, HIT_SAVERMIN, HIT_SAVERSTYLE,
    HIT_DRAG, HIT_SCROLL, HIT_SOUND,
    HIT_DEFAULTS, HIT_OK, HIT_CANCEL, HIT_APPLY
};

static const char *const k_folder_views[PREFS_FOLDER_VIEW_N] = {
    "by Icon", "by Name", "by Size", "by Kind", "by Date"
};
static const char *const k_saver_styles[PREFS_SAVER_N] = {
    "Blank", "Random Icons"
};
static const int k_mouse[] = {
    HIT_PAGES, HIT_SPEED, HIT_DBL, HIT_WHEEL,
    HIT_DEFAULTS, HIT_OK, HIT_CANCEL, HIT_APPLY
};
static const int k_keyboard[] = {
    HIT_PAGES, HIT_DELAY, HIT_RATE, HIT_BLINK, HIT_KEYTEST,
    HIT_DEFAULTS, HIT_OK, HIT_CANCEL, HIT_APPLY
};

static const int k_datetime[] = {
    HIT_PAGES, HIT_TIMEFORMAT, HIT_DATEFORMAT, HIT_SECONDS,
    HIT_DEFAULTS, HIT_OK, HIT_CANCEL, HIT_APPLY
};

static const int k_network[] = {
    HIT_PAGES, HIT_REFRESH, HIT_OK, HIT_CANCEL, HIT_APPLY
};

typedef struct {
    int cx, cy, cw, ch;
    int py, vy, vh, bar_x;
    int footer_y, separator_y;
    int icon_x, icon_y, icon_h;
    int key_x, key_y, field_y;
    int gx, gw;
    int screen_y, mouse_y, desk_y, datetime_y, perf_y;
    int pop_x, res_y, bpp_y;
    int saver_y, saverstyle_y, minutes_x, minutes_field_x, minutes_plus_x, minutes_unit_x;
    int slow_x, speed_x, speed_y, dbl_y, wheel_y;
    int fast_x, ms_x, test_x, test_y;
    int color_x, color_y, pat_x, pat_y, dark_y;
    int prev_x, prev_y;
    int sec_x, sec_y;
    int time_y, date_y;
    int drag_x, drag_y;
    int files_y, folderview_y, clear_views_x, clear_views_y, remember_y;
    int live_x, live_y;
    int menu_y;
    int sound_y;
    int network_y, network_h, refresh_y;
} SetLay;

static int find_settings(void);

/* Local controls never damage the desktop or unrelated document windows. */
static void
invalidate_settings(UiWindow *w)
{
    int idx;

    if (w == NULL) {
        idx = find_settings();
        if (idx < 0) return;
        w = &ui_get()->windows[idx];
    }
    ui_invalidate_window(w);
}

static void close_settings(UiWindow *w);
static int commit_draft(void);
static void pop_close(UiWindow *w);
static void apply_size(int row);

static int
minutes_accept(void *ctx, const char *text)
{
    (void)ctx;
    return text[strspn(text, "0123456789")] == '\0';
}

static void
minutes_set(int value, int select_all)
{
    char text[4];

    g_draft.savermin = plat_clamp_int(value, 1, 60);
    sprintf(text, "%d", g_draft.savermin);
    ui_field_set(g_minutes_text, &g_minutes_field, text, select_all, sizeof(g_minutes_text));
    g_minutes_field.maxlen = 2;
    g_minutes_field.accept = minutes_accept;
}

static void
minutes_edit(int value, int select_all)
{
    char text[4];

    g_draft.savermin = plat_clamp_int(value, 1, 60);
    sprintf(text, "%d", g_draft.savermin);
    ui_field_replace_all(g_minutes_text, &g_minutes_field, text);
    if (select_all) ui_field_key(g_minutes_text, &g_minutes_field, GrKey_Control_A, 0);
}

static int
win_index(const UiWindow *w)
{
    return (int)(w - ui_get()->windows);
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

    n = finder_mode_depth_count(g_draft.width, g_draft.height);
    for (i = 0; i < n; i++) {
        bpp = finder_mode_depth_at(g_draft.width, g_draft.height, i);
        if (bpp == g_draft.bpp) {
            return i;
        }
    }
    return -1;
}

static const char *
res_caption(void)
{
    if (res_index(g_draft.width, g_draft.height) < 0) {
        return "Custom";
    }
    return size_text(g_draft.width, g_draft.height);
}

static const char *
bpp_caption(void)
{
    if (!finder_mode_has(g_draft.width, g_draft.height, g_draft.bpp)) {
        return "Custom";
    }
    return depth_name(g_draft.bpp);
}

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

static int
font8_w(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC8x8, s, (int)strlen(s), GR_BYTE_TEXT);
}

static int
network_group_height(void)
{
    int dns_rows;

    if (g_network_status)
        return SET_NETWORK_GROUP_PAD + ICON_SIZE;
    dns_rows = g_network_info.dns_count ? g_network_info.dns_count : 1;
    return SET_NETWORK_GROUP_PAD + (SET_NETWORK_FIXED_ROWS + dns_rows) * SET_NETWORK_ROW_H;
}

static int
page_height(void)
{
    static const int heights[PAGE_COUNT] = {
        392, 336, 244, 256, 128,
        SET_NETWORK_GROUP_Y + SET_NETWORK_GROUP_PAD + 2 * SET_IN + UI_BTN_H
            + (SET_NETWORK_FIXED_ROWS + NETWORK_DNS_MAX) * SET_NETWORK_ROW_H
    };
    return heights[g_page];
}

static void
set_lay(const UiWindow *w, SetLay *L)
{
    int control_right;

    ui_window_content_rect(w, &L->cx, &L->cy, &L->cw, &L->ch);
    L->icon_x = L->cx + SET_MARGIN;
    L->icon_y = L->cy + SET_MARGIN;
    L->separator_y = L->cy + L->ch - SET_IN - UI_DEFAULT_RING - UI_BTN_H - 8;
    L->footer_y = L->separator_y + 1
        + (L->cy + L->ch - L->separator_y - 1 - UI_BTN_H) / 2;
    L->icon_h = L->separator_y - SET_MARGIN - L->icon_y;
    L->gx = L->cx + SET_MARGIN + SET_COLUMN;
    L->gw = L->cw - 2 * SET_MARGIN - SET_COLUMN - UI_SCROLL_W - 8;
    L->bar_x = L->gx + L->gw + 8;
    L->vy = L->cy + SET_MARGIN;
    L->vh = L->separator_y - SET_MARGIN - L->vy;
    if (L->vh < 1) L->vh = 1;
    g_scroll[g_page] = plat_clamp_int(g_scroll[g_page], 0,
                                     page_height() > L->vh ? page_height() - L->vh : 0);
    L->py = L->cy - g_scroll[g_page];
    L->network_y = L->py + SET_NETWORK_GROUP_Y;
    L->network_h = network_group_height();
    L->refresh_y = L->network_y + L->network_h + SET_IN;
    L->screen_y = L->py + 16;
    L->mouse_y = L->screen_y;
    L->desk_y = L->screen_y;
    L->key_x = L->gx + 60;
    L->key_y = L->py + 48;
    L->field_y = L->py + 220;

    /* Each setting occupies its own row. */
    control_right = L->gx + L->gw - SET_IN;
    L->pop_x = control_right - SET_POP_W;
    L->res_y = L->py + 36;
    L->bpp_y = L->res_y + 32;
    L->saver_y = L->py + 152;
    L->saverstyle_y = L->saver_y + 28;
    L->minutes_unit_x = control_right - GrFontStringWidth(&GrFont_PC6x8,
        SET_MIN_UNIT, sizeof(SET_MIN_UNIT) - 1, GR_BYTE_TEXT);
    L->minutes_plus_x = L->minutes_unit_x - SET_MIN_UNIT_GAP - UI_BTN_H;
    L->minutes_field_x = L->minutes_plus_x - SET_MIN_FIELD_W;
    L->minutes_x = L->minutes_field_x - UI_BTN_H;

    L->slow_x = L->gx + SET_IN;
    L->speed_x = L->gx + 60;
    L->speed_y = L->py + 40;
    L->dbl_y = L->py + 84;
    L->wheel_y = L->py + 116;
    L->fast_x = L->speed_x + SET_TRACK_W + 8;
    L->ms_x = L->gx + 244;
    L->test_x = L->gx + SET_IN;
    L->test_y = L->py + 176;

    L->prev_x = L->gx + SET_IN;
    L->color_x = L->prev_x + SET_PREV + 12;
    L->color_y = L->py + 48;
    L->pat_x = L->color_x;
    L->pat_y = L->py + 112;
    L->dark_y = L->py + 160;
    L->prev_y = L->color_y;
    L->sec_x = L->gx + SET_IN;
    L->sec_y = L->py + 100;
    L->datetime_y = L->py + 16;
    L->time_y = L->datetime_y + 20;
    L->date_y = L->time_y + 32;
    L->perf_y = L->py + 232;
    L->drag_x = L->gx + SET_IN;
    L->drag_y = L->perf_y + 20;
    L->live_x = L->drag_x;
    L->files_y = L->py + 208;
    L->folderview_y = L->files_y + 20;
    L->clear_views_x = control_right - SET_CLEAR_VIEWS_W;
    L->clear_views_y = L->files_y + 56;
    L->remember_y = L->files_y + 86;
    L->live_y = L->drag_y + 24;
    L->sound_y = L->live_y + 24;
    L->menu_y = L->py + 352;
}

/* Fixed-height rows keep icons readable as more sections are added. */
static int
page_row_y(const SetLay *L, int row)
{
    return L->icon_y + 1 + row * SET_PAGE_ROW - g_page_scroll;
}

static void
page_scroll_to(UiWindow *w, int value)
{
    SetLay L;
    int next;

    set_lay(w, &L);
    next = plat_clamp_int(value, 0, PAGE_COUNT * SET_PAGE_ROW - (L.icon_h - 2));
    if (next != g_page_scroll) {
        g_page_scroll = next;
        invalidate_settings(w);
    }
}

static void
page_reveal(UiWindow *w)
{
    SetLay L;
    int y;

    set_lay(w, &L);
    y = page_row_y(&L, g_page);
    if (y < L.icon_y + 1) page_scroll_to(w, g_page_scroll + y - L.icon_y - 1);
    else if (y + SET_PAGE_ROW > L.icon_y + L.icon_h - 1) {
        page_scroll_to(w, g_page_scroll + y + SET_PAGE_ROW - L.icon_y - L.icon_h + 1);
    }
}

static int
key_slider_y(const SetLay *L, int row)
{
    return row == 2 ? L->py + 156 : L->key_y + row * 44;
}

static void
scroll_to(UiWindow *w, int value)
{
    SetLay L;
    int old, maxs;

    set_lay(w, &L);
    old = g_scroll[g_page];
    maxs = page_height() - L.vh;
    if (maxs < 0) maxs = 0;
    g_scroll[g_page] = plat_clamp_int(value, 0, maxs);
    if (old != g_scroll[g_page]) invalidate_settings(w);
}

static void
reveal_focus(UiWindow *w)
{
    SetLay L;
    int y, h, value;

    set_lay(w, &L);
    h = 20;
    switch (g_focus) {
    case HIT_PAGES: page_reveal(w); return;
    case HIT_COLOR: y = L.color_y - 16; h = 60; break;
    case HIT_PAT: y = L.pat_y - 16; h = 60; break;
    case HIT_DARK: y = L.dark_y; break;
    case HIT_TIMEFORMAT: y = L.time_y; break;
    case HIT_DATEFORMAT: y = L.date_y; break;
    case HIT_SECONDS: y = L.sec_y; break;
    case HIT_DRAG: y = L.drag_y; break;
    case HIT_SCROLL: y = L.live_y; break;
    case HIT_FOLDERVIEW: y = L.folderview_y; break;
    case HIT_REMEMBER: y = L.remember_y; break;
    case HIT_CLEAR_VIEWS: y = L.clear_views_y; break;
    case HIT_MENUBLINK: y = L.menu_y; break;
    case HIT_SOUND: y = L.sound_y; break;
    case HIT_REFRESH: y = L.refresh_y; break;
    case HIT_RES: y = L.res_y; break;
    case HIT_BPP: y = L.bpp_y; break;
    case HIT_SAVER:
    case HIT_SAVERMIN: y = L.saver_y; break;
    case HIT_SAVERSTYLE: y = L.saverstyle_y; break;
    case HIT_SPEED: y = L.speed_y; break;
    case HIT_DBL: y = L.dbl_y; break;
    case HIT_WHEEL: y = L.wheel_y; break;
    case HIT_DELAY: y = key_slider_y(&L, 0); break;
    case HIT_RATE: y = key_slider_y(&L, 1); break;
    case HIT_BLINK: y = key_slider_y(&L, 2); break;
    case HIT_KEYTEST: y = L.field_y; h = 24; break;
    default: return;
    }
    value = g_scroll[g_page];
    if (y - 3 < L.vy) value -= L.vy - (y - 3);
    else if (y + h + 3 > L.vy + L.vh) value += y + h + 3 - (L.vy + L.vh);
    scroll_to(w, value);
}

/* Share scrollbar tracking, repeat, and deferred scrolling between panes. */
static int
scroll_geometry(const UiWindow *w, SetLay *L)
{
    set_lay(w, L);
    if (g_selector_tracking) {
        L->bar_x = L->icon_x + SET_PAGE_W;
        L->vy = L->icon_y;
        L->vh = L->icon_h;
        return PAGE_COUNT * SET_PAGE_ROW + 2;
    }
    return page_height();
}

static int
scroll_value(void)
{
    return g_selector_tracking ? g_page_scroll : g_scroll[g_page];
}

static void
scroll_active_to(UiWindow *w, int value)
{
    if (g_selector_tracking) page_scroll_to(w, value);
    else scroll_to(w, value);
}

static int
scroll_press(UiWindow *w, int mx, int my)
{
    SetLay L;
    UiState *ui;
    int track, thumb, pos, total;

    set_lay(w, &L);
    g_selector_tracking = ui_in_rect(mx, my, L.icon_x + SET_PAGE_W,
                                     L.icon_y, UI_SCROLL_W, L.icon_h);
    total = scroll_geometry(w, &L);
    if (total <= L.vh) return 0;
    if (!ui_in_rect(mx, my, L.bar_x, L.vy, UI_SCROLL_W, L.vh)) return 0;
    track = L.vh - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, L.vh, total);
    if (thumb <= 0) return 1;
    pos = L.vy + UI_ARROW + ui_thumb_pos(track, thumb, scroll_value(), L.vh, total);
    g_scroll_part = 4;
    g_scroll_pending = scroll_value();
    if (my < L.vy + UI_ARROW) g_scroll_part = 1;
    else if (my >= L.vy + L.vh - UI_ARROW) g_scroll_part = 2;
    else if (my >= pos && my < pos + thumb) {
        g_scroll_part = 3;
        g_scroll_grab = my - pos;
    } else scroll_active_to(w, scroll_value() + (my < pos ? -1 : 1) * (L.vh - 16));
    if (g_scroll_part <= 2) scroll_active_to(w, scroll_value() + (g_scroll_part == 1 ? -16 : 16));
    g_scroll_next = GrMsecTime() + UI_SCROLL_ARROW_DELAY;
    g_hit = HIT_BAR;
    g_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);
    invalidate_settings(w);
    return 1;
}

static void
scroll_move(UiWindow *w, int mx, int my)
{
    SetLay L;
    int track, thumb, range, pos, over, value, total;

    total = scroll_geometry(w, &L);
    if (g_scroll_part == 3) {
        track = L.vh - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, L.vh, total);
        range = track - thumb;
        pos = plat_clamp_int(my - g_scroll_grab - L.vy - UI_ARROW, 0, range);
        if (range > 0) {
            value = (int)((long)pos * (total - L.vh) / range);
            if (g_scroll_pending != value) invalidate_settings(w);
            g_scroll_pending = value;
            if (ui_live_scroll()) scroll_active_to(w, value);
        }
    } else {
        over = ui_in_rect(mx, my, L.bar_x,
                            g_scroll_part == 1 ? L.vy : L.vy + L.vh - UI_ARROW,
                            UI_SCROLL_W, UI_ARROW);
        if (over != g_over) invalidate_settings(w);
        g_over = over;
    }
}

void
app_settings_tick(void)
{
    UiState *ui;
    long now;

    if (g_hit != HIT_BAR || !g_over || g_scroll_part < 1 || g_scroll_part > 2) return;
    ui = ui_get();
    if (ui->tracking != UI_TRACK_BTN || ui->track_win < 0 || ui->track_win >= UI_MAX_WINDOWS) return;
    now = GrMsecTime();
    if (now < g_scroll_next) return;
    scroll_active_to(&ui->windows[ui->track_win], scroll_value() + (g_scroll_part == 1 ? -16 : 16));
    g_scroll_next = now + UI_SCROLL_ARROW_REPEAT;
}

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
btn_rect(const UiWindow *w, int which, int *x, int *y)
{
    SetLay L;

    set_lay(w, &L);
    *y = L.footer_y;
    if (which == 3) {
        *x = L.cx + SET_IN;
    } else {
        *x = L.cx + L.cw - SET_IN - UI_BTN_W
            - (2 - which) * (UI_BTN_W + 12);
    }
}

static int
pop_anchor_y(const SetLay *L, int which)
{
    switch (which) {
    case POP_TIMEFORMAT: return L->time_y;
    case POP_DATEFORMAT: return L->date_y;
    case POP_FOLDERVIEW: return L->folderview_y;
    case POP_SAVERSTYLE: return L->saverstyle_y;
    case POP_BPP: return L->bpp_y;
    default: return L->res_y;
    }
}

static int
hit_pop_btn(const SetLay *L, int mx, int my, int which)
{
    return ui_in_rect(mx, my, L->pop_x, pop_anchor_y(L, which), SET_POP_W, UI_BTN_H);
}

static int
pop_count(void)
{
    if (g_pop == POP_TIMEFORMAT) return 2;
    if (g_pop == POP_DATEFORMAT) return UI_DATE_FORMAT_N;
    if (g_pop == POP_FOLDERVIEW) return PREFS_FOLDER_VIEW_N;
    if (g_pop == POP_SAVERSTYLE) return PREFS_SAVER_N;
    if (g_pop == POP_RES) {
        return finder_mode_count();
    }
    if (g_pop == POP_BPP) {
        return finder_mode_depth_count(g_draft.width, g_draft.height);
    }
    return 0;
}

static const char *
pop_label(int i)
{
    int w, h, bpp;

    if (g_pop == POP_TIMEFORMAT) return i ? "12-hour (AM/PM)" : "24-hour";
    if (g_pop == POP_DATEFORMAT) return ui_date_format_label(i);
    if (g_pop == POP_FOLDERVIEW) return k_folder_views[i];
    if (g_pop == POP_SAVERSTYLE) return k_saver_styles[i];
    if (g_pop == POP_RES) {
        finder_mode_size(i, &w, &h);
        return size_text(w, h);
    }
    bpp = finder_mode_depth_at(g_draft.width, g_draft.height, i);
    return depth_name(bpp);
}

static void
pop_rect(const UiWindow *w, int *x, int *y, int *pw, int *ph)
{
    SetLay L;

    set_lay(w, &L);
    *x = L.pop_x;
    *y = pop_anchor_y(&L, g_pop);
    *pw = SET_POP_W;
    *ph = pop_count() * SET_POP_ROW + 2;
    if (*ph < 2) {
        *ph = 2;
    }
    /* Keep a long list inside the window. The button stays covered
     * when the list still fits under it. */
    if (*y + *ph > L.cy + L.ch) {
        *y = L.cy + L.ch - *ph;
    }
    if (*y < L.cy) {
        *y = L.cy;
    }
}

static int
pop_row_at(const UiWindow *w, int mx, int my)
{
    int x, y, pw, ph;

    pop_rect(w, &x, &y, &pw, &ph);
    return ui_choice_row_at(x, y, pw, SET_POP_ROW, pop_count(),
                             0, pop_count(), mx, my);
}

static int
hit_test(const UiWindow *w, int mx, int my, int *idx)
{
    SetLay L;
    int i, x, y, bw, bh, lw;

    *idx = 0;
    set_lay(w, &L);
    if (ui_in_rect(mx, my, L.icon_x + 1, L.icon_y + 1, SET_PAGE_W - 1, L.icon_h - 2)) {
        for (i = 0; i < PAGE_COUNT; i++) {
            if (my >= page_row_y(&L, i) && my < page_row_y(&L, i + 1)) {
                *idx = i;
                return HIT_PAGES;
            }
        }
        return HIT_NONE;
    }
    if (ui_in_rect(mx, my, L.gx - 2, L.vy, L.gw + 4, L.vh)) {
        if (g_page == PAGE_KEYBOARD) {
            for (i = 0; i < 3; i++) {
                if (ui_in_rect(mx, my, L.key_x, key_slider_y(&L, i),
                               SET_TRACK_W, 20)) {
                    return HIT_DELAY + i;
                }
            }
            if (ui_in_rect(mx, my, L.gx + SET_IN, L.field_y, L.gw - 2 * SET_IN, 24)) {
                return HIT_KEYTEST;
            }
        }
        if (g_page == PAGE_SCREEN) {
            if (ui_in_rect(mx, my, L.gx + SET_IN, L.saver_y,
                           116, 20)) return HIT_SAVER;
            if (ui_in_rect(mx, my, L.minutes_x, L.saver_y - 2,
                           L.minutes_plus_x + UI_BTN_H - L.minutes_x, UI_BTN_H)) {
                *idx = mx < L.minutes_field_x ? -1 : mx >= L.minutes_plus_x ? 1 : 0;
                return HIT_SAVERMIN;
            }
            if (hit_pop_btn(&L, mx, my, POP_RES)) {
                return HIT_RES;
            }
            if (hit_pop_btn(&L, mx, my, POP_BPP)) {
                return HIT_BPP;
            }
            if (hit_pop_btn(&L, mx, my, POP_SAVERSTYLE)) return HIT_SAVERSTYLE;
            if (ui_in_rect(mx, my, L.drag_x, L.drag_y,
                           SET_BOX + 8 + ui_text_width(SET_DRAG_LBL), 16)) return HIT_DRAG;
            if (ui_in_rect(mx, my, L.live_x, L.live_y,
                           SET_BOX + 8 + ui_text_width(SET_SCROLL_LBL), 16)) return HIT_SCROLL;
            if (ui_in_rect(mx, my, L.drag_x, L.sound_y,
                           SET_BOX + 8 + ui_text_width(SET_SOUND_LBL), 16)) return HIT_SOUND;
        }
        if (g_page == PAGE_MOUSE) {
            if (ui_in_rect(mx, my, L.speed_x, L.speed_y, SET_TRACK_W, 20)) {
                return HIT_SPEED;
            }
            if (ui_in_rect(mx, my, L.speed_x, L.dbl_y, SET_TRACK_W, 20)) {
                return HIT_DBL;
            }
            lw = ui_text_width(SET_WHEEL_LBL);
            if (ui_in_rect(mx, my, L.gx + SET_IN, L.wheel_y,
                           SET_BOX + 8 + lw, 16)) {
                return HIT_WHEEL;
            }
            if (ui_in_rect(mx, my, L.test_x, L.test_y, SET_TEST, SET_TEST)) {
                return HIT_SAMPLE;
            }
        }
        if (g_page == PAGE_DATETIME) {
            lw = ui_text_width("Show seconds");
            if (ui_in_rect(mx, my, L.sec_x, L.sec_y, SET_BOX + 8 + lw, 16)) {
                return HIT_SECONDS;
            }
            if (hit_pop_btn(&L, mx, my, POP_TIMEFORMAT)) return HIT_TIMEFORMAT;
            if (hit_pop_btn(&L, mx, my, POP_DATEFORMAT)) return HIT_DATEFORMAT;
        }
        if (g_page == PAGE_NETWORK
            && ui_in_rect(mx, my, L.gx + SET_IN, L.refresh_y,
                          SET_REFRESH_W, UI_BTN_H)) {
            return HIT_REFRESH;
        }
        if (g_page == PAGE_GENERAL) {
            if (ui_in_rect(mx, my, L.key_x, L.menu_y, SET_TRACK_W, 20)) {
                return HIT_MENUBLINK;
            }
            for (i = 0; i < 16; i++) {
                swatch_xy(&L, 0, i, &x, &y);
                if (ui_in_rect(mx, my, x, y, SET_SW, SET_SW)) {
                    *idx = i;
                    return HIT_COLOR;
                }
            }
            for (i = 0; i < UI_DESK_PATTERNS; i++) {
                swatch_xy(&L, 1, i, &x, &y);
                if (ui_in_rect(mx, my, x, y, SET_PW, SET_PH)) {
                    *idx = i;
                    return HIT_PAT;
                }
            }
            if (ui_in_rect(mx, my, L.drag_x, L.dark_y,
                           SET_BOX + 8 + ui_text_width(SET_DARK_LBL), 16)) {
                return HIT_DARK;
            }
            if (hit_pop_btn(&L, mx, my, POP_FOLDERVIEW)) return HIT_FOLDERVIEW;
            if (ui_in_rect(mx, my, L.drag_x, L.remember_y,
                           SET_BOX + 8 + ui_text_width(SET_REMEMBER_LBL), 16)) {
                return HIT_REMEMBER;
            }
            if (ui_in_rect(mx, my, L.clear_views_x, L.clear_views_y,
                           SET_CLEAR_VIEWS_W, UI_BTN_H)) return HIT_CLEAR_VIEWS;
        }
    }
    btn_rect(w, 3, &x, &y);
    if (g_page != PAGE_NETWORK && ui_in_rect(mx, my, x, y, SET_DEFAULT_W, UI_BTN_H)) {
        return HIT_DEFAULTS;
    }
    bw = UI_BTN_W;
    bh = UI_BTN_H;
    btn_rect(w, 0, &x, &y);
    if (ui_in_rect(mx, my, x, y, bw, bh)) {
        return HIT_OK;
    }
    btn_rect(w, 1, &x, &y);
    if (ui_in_rect(mx, my, x, y, bw, bh)) {
        return HIT_CANCEL;
    }
    btn_rect(w, 2, &x, &y);
    if (ui_in_rect(mx, my, x, y, bw, bh)) {
        return HIT_APPLY;
    }
    return HIT_NONE;
}

static int
settings_ibeam(UiWindow *w, int mx, int my)
{
    SetLay L;

    if (g_pop != POP_NONE) return 0;
    set_lay(w, &L);
    if (g_page == PAGE_SCREEN) {
        return ui_in_rect(mx, my, L.gx, L.vy, L.gw, L.vh)
            && ui_in_rect(mx, my, L.minutes_field_x, L.saver_y - 2,
                          SET_MIN_FIELD_W, UI_BTN_H);
    }
    if (g_page != PAGE_KEYBOARD) return 0;
    if (g_hit == HIT_KEYTEST && ui_get()->tracking == UI_TRACK_BTN
        && ui_get()->track_win == win_index(w)) {
        return 1;
    }
    set_lay(w, &L);
    return ui_in_rect(mx, my, L.gx, L.vy, L.gw, L.vh)
        && ui_in_rect(mx, my, L.gx + SET_IN, L.field_y,
                       L.gw - 2 * SET_IN, 24);
}

static const int *
key_steps(int hit, int *n, int **value)
{
    static const int menu_steps[] = { 0, 1, 2, 3 };

    if (hit == HIT_MENUBLINK) {
        *n = 4;
        *value = &g_draft.menublink;
        return menu_steps;
    }
    if (hit == HIT_DELAY) {
        *n = PREFS_KEY_DELAY_N;
        *value = &g_draft.keydelay;
        return prefs_key_delays;
    }
    if (hit == HIT_RATE) {
        *n = PREFS_KEY_RATE_N;
        *value = &g_draft.keyrate;
        return prefs_key_rates;
    }
    *n = 5;
    *value = &g_draft.blink;
    return prefs_blink_rates;
}

static void
keyboard_preview(UiWindow *w)
{
    g_keyfield.focused = g_page == PAGE_KEYBOARD && g_focus == HIT_KEYTEST;
    ui_keyboard_preview(w, &g_keyfield, g_draft.keydelay,
                         g_draft.keyrate, g_draft.blink);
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
    invalidate_settings(NULL);
}

static void
key_slider_mouse(const SetLay *L, int hit, int mx)
{
    int n, *value, index;

    key_steps(hit, &n, &value);
    index = (int)ui_slider_value_at(mx - L->key_x, SET_TRACK_W, n - 1, 1);
    key_slider(hit, index);
}

static void
draw_check(int x, int y, int on, int hit)
{
    ui_draw_checkbox(x, y, SET_BOX, on, g_hit == hit && g_over);
}

static void
draw_slider_steps(int x, int y, int value, int last)
{
    ui_draw_slider(x, y, SET_TRACK_W, 0, value, last);
}

static void
draw_preview(int x, int y)
{
    int s;

    s = SET_PREV;
    patterns_preview(x + 1, y + 1, x + s - 2, y + s - 2,
                     g_draft.color, g_draft.pattern);
    ui_fill_white(x + 1, y + 1, x + s - 2, y + SET_BAR - 1);
    GrLine(x + 1, y + SET_BAR, x + s - 2, y + SET_BAR, GrBlack());
    GrBox(x, y, x + s - 1, y + s - 1, GrBlack());
}

static void
draw_test(const SetLay *L)
{
    const char *result;
    int tw;
    GrColor fg, bg;

    if (g_sample == 2) {
        ui_fill_black(L->test_x, L->test_y,
                      L->test_x + SET_TEST - 1, L->test_y + SET_TEST - 1);
        fg = GrWhite();
        bg = GrBlack();
        result = "Double-click";
    } else {
        ui_fill_white(L->test_x, L->test_y,
                      L->test_x + SET_TEST - 1, L->test_y + SET_TEST - 1);
        fg = GrBlack();
        bg = GrWhite();
        result = (g_sample == 1) ? "Click" : "Click twice";
    }
    GrBox(L->test_x, L->test_y,
          L->test_x + SET_TEST - 1, L->test_y + SET_TEST - 1, GrBlack());
    tw = font8_w("Test");
    ui_text_font(&GrFont_PC8x8,
                 L->test_x + (SET_TEST - tw) / 2,
                 L->test_y + (SET_TEST - 8) / 2,
                 "Test", fg, bg);
    ui_text_font(&GrFont_PC8x8,
                 L->test_x + SET_TEST + 12,
                 L->test_y + (SET_TEST - 8) / 2,
                 result, GrBlack(), GrWhite());
}

/* The row that matches the draft. Custom sizes have no row. */
static int
pop_selected(void)
{
    if (g_pop == POP_TIMEFORMAT) return g_draft.hour12;
    if (g_pop == POP_DATEFORMAT) return g_draft.dateformat;
    if (g_pop == POP_FOLDERVIEW) return g_draft.folderview;
    if (g_pop == POP_SAVERSTYLE) return g_draft.saverstyle;
    if (g_pop == POP_RES) {
        return res_index(g_draft.width, g_draft.height);
    }
    if (g_pop == POP_BPP) {
        return bpp_row();
    }
    return -1;
}

static const char *
choice_label(void *ctx, int index)
{
    (void)ctx;
    return pop_label(index);
}

static void
draw_pop(const UiWindow *w)
{
    int x, y, pw, ph, n;

    n = pop_count();
    if (n < 1) return;
    pop_rect(w, &x, &y, &pw, &ph);
    ui_draw_choice_list(x, y, pw, SET_POP_ROW, n, 0, n,
                         pop_selected(), g_pop_hilite, choice_label, NULL);
}

static void
draw_network_page(const SetLay *L)
{
    static const char *labels[] = {
        "MAC address", "IP address", "Subnet mask", "Gateway", "DNS servers"
    };
    const char *values[] = {
        g_network_info.mac, g_network_info.address, g_network_info.mask,
        g_network_info.gateway, g_network_info.dns[0]
    };
    int x, y, i;
    GrColor fg, bg;

    x = L->gx + SET_IN;
    y = L->network_y + 20;
    fg = GrBlack();
    bg = GrWhite();
    ui_draw_group(L->gx, L->network_y, L->gw, L->network_h, "Network");
    ui_icon_blit(x, y, icon_settings(PAGE_NETWORK), 0);
    ui_draw_button(x, L->refresh_y, SET_REFRESH_W, UI_BTN_H, "Refresh",
                   g_hit == HIT_REFRESH && g_over, g_focus == HIT_REFRESH);
    x += ICON_SIZE + SET_IN;
    if (g_network_status) {
        ui_text_font(&GrFont_PC6x8, x, y, g_network_status, fg, bg);
        return;
    }
    for (i = 0; i < (int)(sizeof(labels) / sizeof(labels[0])); i++) {
        ui_text_font(&GrFont_PC8x8, x, y, labels[i], fg, bg);
        ui_text_font(&GrFont_PC6x8, x + 104, y, values[i][0] ? values[i] : "Not set", fg, bg);
        y += SET_NETWORK_ROW_H;
    }
    for (i = 1; i < g_network_info.dns_count; i++, y += SET_NETWORK_ROW_H) {
        ui_text_font(&GrFont_PC6x8, x + 104, y, g_network_info.dns[i], fg, bg);
    }
}

static void
draw_settings(UiWindow *w)
{
    SetLay L;
    int focus;
    int i, sx, sy, bx, by, tw;
    char ms[32];

    set_lay(w, &L);
    focus = ui_get()->active_win == win_index(w) ? g_focus : HIT_NONE;
    GrBox(L.icon_x, L.icon_y, L.icon_x + SET_ICON_W - 1,
          L.icon_y + L.icon_h - 1, GrBlack());
    ui_clip_push(L.icon_x + 1, L.icon_y + 1,
                 L.icon_x + SET_PAGE_W - 1, L.icon_y + L.icon_h - 2);
    for (i = 0; i < PAGE_COUNT; i++) {
        static const char *names[PAGE_COUNT] = {
            "General", "Screen", "Mouse", "Keyboard", "Date and", "Network"
        };
        int iy, bottom, icon_y, chosen;
        GrColor fg, bg;

        iy = page_row_y(&L, i);
        bottom = page_row_y(&L, i + 1);
        icon_y = iy + (bottom - iy - ICON_SIZE - UI_ICON_LABEL_GAP - 8) / 2;
        chosen = i == g_page;
        fg = chosen ? GrWhite() : GrBlack();
        bg = chosen ? GrBlack() : GrWhite();
        GrFilledBox(L.icon_x + 1, iy, L.icon_x + SET_PAGE_W - 1,
                    bottom - 1, bg);
        ui_icon_blit(L.icon_x + (SET_PAGE_W - ICON_SIZE) / 2,
                     icon_y, icon_settings(i), chosen);
        ui_text_font(&GrFont_PC6x8,
                     L.icon_x + (SET_PAGE_W - 6 * (int)strlen(names[i])) / 2,
                     icon_y + ICON_SIZE + UI_ICON_LABEL_GAP, names[i], fg, bg);
        if (i == PAGE_DATETIME) {
            ui_text_font(&GrFont_PC6x8, L.icon_x + (SET_PAGE_W - 24) / 2,
                         icon_y + ICON_SIZE + UI_ICON_LABEL_GAP + 10, "Time", fg, bg);
        }
    }
    ui_clip_pop();
    ui_draw_vscroll(L.icon_x + SET_PAGE_W, L.icon_y, L.icon_h,
                    g_hit == HIT_BAR && g_selector_tracking && g_scroll_part == 3
                        ? g_scroll_pending : g_page_scroll,
                    L.icon_h, PAGE_COUNT * SET_PAGE_ROW + 2,
                    g_hit == HIT_BAR && g_selector_tracking && g_over ? g_scroll_part : 0);
    ui_clip_push(L.gx - 2, L.vy, L.gx + L.gw + 1, L.vy + L.vh - 1);
    if (g_page == PAGE_SCREEN) {
        ui_draw_group(L.gx, L.screen_y, L.gw, 96, "Screen");
        ui_text(L.gx + SET_IN, L.res_y + (UI_BTN_H - 14) / 2,
                     "Resolution", GrBlack(), GrWhite());
        if (g_pop != POP_RES) {
            ui_draw_popup(L.pop_x, L.res_y, SET_POP_W, UI_BTN_H,
                          res_caption(), 0, focus == HIT_RES);
        }
        ui_text(L.gx + SET_IN, L.bpp_y + (UI_BTN_H - 14) / 2,
                     "Colors", GrBlack(), GrWhite());
        if (g_pop != POP_BPP) {
            ui_draw_popup(L.pop_x, L.bpp_y, SET_POP_W, UI_BTN_H,
                          bpp_caption(), 0, focus == HIT_BPP);
        }

        ui_draw_group(L.gx, L.py + 128, L.gw, 88, "Screensaver");
        draw_check(L.gx + SET_IN, L.saver_y + 1, g_draft.saver, HIT_SAVER);
        ui_text(L.gx + SET_IN + SET_BOX + 8, L.saver_y,
                "Screensaver", GrBlack(), GrWhite());
        if (focus == HIT_SAVER) {
            ui_draw_focus_outline(L.gx + SET_IN, L.saver_y + 1, SET_BOX, SET_BOX, UI_DEFAULT_RING);
        }
        ui_draw_button(L.minutes_x, L.saver_y - 2, UI_BTN_H, UI_BTN_H, "-", 0, 0);
        g_minutes_field.focused = focus == HIT_SAVERMIN;
        ui_field_draw(L.minutes_field_x, L.saver_y - 2, SET_MIN_FIELD_W, UI_BTN_H,
                      g_minutes_text, &g_minutes_field);
        ui_draw_button(L.minutes_plus_x, L.saver_y - 2, UI_BTN_H, UI_BTN_H, "+", 0, 0);
        ui_text_font(&GrFont_PC6x8, L.minutes_unit_x, L.saver_y + 4,
                     SET_MIN_UNIT, GrBlack(), GrWhite());
        ui_text(L.gx + SET_IN, L.saverstyle_y + (UI_BTN_H - 14) / 2,
                "Style", GrBlack(), GrWhite());
        if (g_pop != POP_SAVERSTYLE) {
            ui_draw_popup(L.pop_x, L.saverstyle_y, SET_POP_W, UI_BTN_H,
                          k_saver_styles[g_draft.saverstyle], 0, focus == HIT_SAVERSTYLE);
        }

        ui_draw_group(L.gx, L.perf_y, L.gw, 96, "Performance");
        draw_check(L.drag_x, L.drag_y + 1, g_draft.livedrag, HIT_DRAG);
        if (focus == HIT_DRAG) {
            ui_draw_focus_outline(L.drag_x, L.drag_y + 1, SET_BOX, SET_BOX, UI_DEFAULT_RING);
        }
        ui_text(L.drag_x + SET_BOX + 8, L.drag_y, SET_DRAG_LBL, GrBlack(), GrWhite());
        draw_check(L.live_x, L.live_y + 1, g_draft.livescroll, HIT_SCROLL);
        if (focus == HIT_SCROLL) {
            ui_draw_focus_outline(L.live_x, L.live_y + 1, SET_BOX, SET_BOX, UI_DEFAULT_RING);
        }
        ui_text(L.live_x + SET_BOX + 8, L.live_y, SET_SCROLL_LBL, GrBlack(), GrWhite());
        draw_check(L.drag_x, L.sound_y + 1, g_draft.soundbg, HIT_SOUND);
        if (focus == HIT_SOUND) {
            ui_draw_focus_outline(L.drag_x, L.sound_y + 1, SET_BOX, SET_BOX, UI_DEFAULT_RING);
        }
        ui_text(L.drag_x + SET_BOX + 8, L.sound_y, SET_SOUND_LBL, GrBlack(), GrWhite());
    }
    if (g_page == PAGE_MOUSE) {
        ui_draw_group(L.gx, L.mouse_y, L.gw, 128, "Mouse");
        ui_draw_group(L.gx, L.py + 160, L.gw, 76, "Double-click test");
        ui_text(L.gx + SET_IN, L.speed_y - 18,
                     "Speed", GrBlack(), GrWhite());
        ui_text_font(&GrFont_PC8x8, L.slow_x, L.speed_y + 4,
                     "Slow", GrBlack(), GrWhite());
        draw_slider_steps(L.speed_x, L.speed_y, g_draft.mouse, SET_SLIDER_N);
        if (focus == HIT_SPEED) {
            ui_draw_focus_outline(L.speed_x, L.speed_y, SET_TRACK_W, 20, UI_DEFAULT_RING);
        }
        ui_text_font(&GrFont_PC8x8, L.fast_x, L.speed_y + 4,
                     "Fast", GrBlack(), GrWhite());

        ui_text(L.gx + SET_IN, L.dbl_y - 18,
                     "Double-click", GrBlack(), GrWhite());
        ui_text_font(&GrFont_PC8x8, L.slow_x, L.dbl_y + 4,
                     "Slow", GrBlack(), GrWhite());
        draw_slider_steps(L.speed_x, L.dbl_y, dbl_index(g_draft.dblclick_ms), SET_SLIDER_N);
        if (focus == HIT_DBL) {
            ui_draw_focus_outline(L.speed_x, L.dbl_y, SET_TRACK_W, 20, UI_DEFAULT_RING);
        }
        ui_text_font(&GrFont_PC8x8, L.fast_x, L.dbl_y + 4,
                     "Fast", GrBlack(), GrWhite());
        sprintf(ms, "%d ms", g_draft.dblclick_ms);
        ui_text_font(&GrFont_PC8x8, L.ms_x, L.dbl_y + 4, ms, GrBlack(), GrWhite());
        draw_check(L.gx + SET_IN, L.wheel_y + 1, g_draft.wheel, HIT_WHEEL);
        if (focus == HIT_WHEEL) {
            ui_draw_focus_outline(L.gx + SET_IN, L.wheel_y + 1, SET_BOX, SET_BOX, UI_DEFAULT_RING);
        }
        ui_text(L.gx + SET_IN + SET_BOX + 8, L.wheel_y,
                SET_WHEEL_LBL, GrBlack(), GrWhite());
        draw_test(&L);

    }
    if (g_page == PAGE_GENERAL) {
        ui_draw_group(L.gx, L.desk_y, L.gw, 176, "Desktop");
        ui_draw_group(L.gx, L.files_y, L.gw, 112, "Files Windows");
        ui_draw_group(L.gx, L.menu_y - 16, L.gw, 48, "Menu blinking");
        ui_text_font(&GrFont_PC8x8, L.slow_x, L.menu_y + 4,
                     "Off", GrBlack(), GrWhite());
        draw_slider_steps(L.key_x, L.menu_y, g_draft.menublink, 3);
        if (focus == HIT_MENUBLINK) {
            ui_draw_focus_outline(L.key_x, L.menu_y, SET_TRACK_W, 20, UI_DEFAULT_RING);
        }
        ui_text_font(&GrFont_PC8x8, L.fast_x, L.menu_y + 4,
                     "3", GrBlack(), GrWhite());
        if (g_draft.menublink == 0) {
            strcpy(ms, "Off");
        } else {
            sprintf(ms, "%d", g_draft.menublink);
        }
        ui_text_font(&GrFont_PC8x8, L.ms_x, L.menu_y + 4,
                     ms, GrBlack(), GrWhite());
        ui_text(L.color_x, L.color_y - 18,
                     "Color", GrBlack(), GrWhite());
        for (i = 0; i < 16; i++) {
            swatch_xy(&L, 0, i, &sx, &sy);
            ui_draw_swatch(sx, sy, SET_SW, SET_SW, i, -1, i == g_draft.color,
                           focus == HIT_COLOR && i == g_draft.color);
        }
        ui_text(L.pat_x, L.pat_y - 18,
                     "Pattern", GrBlack(), GrWhite());
        for (i = 0; i < UI_DESK_PATTERNS; i++) {
            swatch_xy(&L, 1, i, &sx, &sy);
            ui_draw_swatch(sx, sy, SET_PW, SET_PH, g_draft.color, i,
                           i == g_draft.pattern, focus == HIT_PAT && i == g_draft.pattern);
        }
        tw = font8_w("Preview");
        ui_text_font(&GrFont_PC8x8, L.prev_x + (SET_PREV - tw) / 2, L.color_y - 16,
                     "Preview", GrBlack(), GrWhite());
        draw_preview(L.prev_x, L.prev_y);
        draw_check(L.drag_x, L.dark_y + 1, g_draft.dark, HIT_DARK);
        if (focus == HIT_DARK) {
            ui_draw_focus_outline(L.drag_x, L.dark_y + 1, SET_BOX, SET_BOX, UI_DEFAULT_RING);
        }
        ui_text(L.drag_x + SET_BOX + 8, L.dark_y, SET_DARK_LBL, GrBlack(), GrWhite());

        ui_text(L.gx + SET_IN, L.folderview_y + (UI_BTN_H - 14) / 2,
                "Default view", GrBlack(), GrWhite());
        if (g_pop != POP_FOLDERVIEW) {
            ui_draw_popup(L.pop_x, L.folderview_y, SET_POP_W, UI_BTN_H,
                          k_folder_views[g_draft.folderview], 0, focus == HIT_FOLDERVIEW);
        }
        ui_draw_button(L.clear_views_x, L.clear_views_y, SET_CLEAR_VIEWS_W, UI_BTN_H,
                       SET_CLEAR_VIEWS_LBL, g_hit == HIT_CLEAR_VIEWS && g_over,
                       focus == HIT_CLEAR_VIEWS);
        draw_check(L.drag_x, L.remember_y + 1, g_remember, HIT_REMEMBER);
        if (focus == HIT_REMEMBER) {
            ui_draw_focus_outline(L.drag_x, L.remember_y + 1, SET_BOX, SET_BOX, UI_DEFAULT_RING);
        }
        ui_text(L.drag_x + SET_BOX + 8, L.remember_y, SET_REMEMBER_LBL, GrBlack(), GrWhite());
    }
    if (g_page == PAGE_DATETIME) {
        ui_draw_group(L.gx, L.datetime_y, L.gw, 112, "Date and Time");
        ui_text(L.gx + SET_IN, L.time_y + (UI_BTN_H - 14) / 2,
                     "Time format", GrBlack(), GrWhite());
        if (g_pop != POP_TIMEFORMAT) {
            ui_draw_popup(L.pop_x, L.time_y, SET_POP_W, UI_BTN_H,
                          g_draft.hour12 ? "12-hour (AM/PM)" : "24-hour",
                          0, focus == HIT_TIMEFORMAT);
        }
        ui_text(L.gx + SET_IN, L.date_y + (UI_BTN_H - 14) / 2,
                     "Date format", GrBlack(), GrWhite());
        if (g_pop != POP_DATEFORMAT) {
            ui_draw_popup(L.pop_x, L.date_y, SET_POP_W, UI_BTN_H,
                          ui_date_format_label(g_draft.dateformat),
                          0, focus == HIT_DATEFORMAT);
        }
        draw_check(L.sec_x, L.sec_y + 1, g_draft.seconds, HIT_SECONDS);
        if (focus == HIT_SECONDS) {
            ui_draw_focus_outline(L.sec_x, L.sec_y + 1, SET_BOX, SET_BOX, UI_DEFAULT_RING);
        }
        ui_text(L.sec_x + SET_BOX + 8, L.sec_y, "Show seconds", GrBlack(), GrWhite());
    }
    if (g_page == PAGE_KEYBOARD) {
        static const char *labels[] = {
            "Delay until repeat", "Key repeat rate", "Blink rate"
        };
        const int *steps;
        int n, *value, index, ky, hit;

        ui_draw_group(L.gx, L.py + 16, L.gw, 108, "Key repeat");
        ui_draw_group(L.gx, L.py + 140, L.gw, 48, "Blink rate");
        ui_draw_group(L.gx, L.py + 204, L.gw, 52, "Test");
        for (i = 0; i < 3; i++) {
            hit = HIT_DELAY + i;
            steps = key_steps(hit, &n, &value);
            index = prefs_step_index(*value, steps, n);
            ky = key_slider_y(&L, i);
            if (i < 2) {
                ui_text(L.gx + SET_IN, ky - 18,
                             labels[i], GrBlack(), GrWhite());
            }
            ui_text_font(&GrFont_PC8x8, L.slow_x, ky + 4,
                         i == 0 ? "Long" : "Slow", GrBlack(), GrWhite());
            draw_slider_steps(L.key_x, ky, index, n - 1);
            if (focus == hit) {
                ui_draw_focus_outline(L.key_x, ky, SET_TRACK_W, 20, UI_DEFAULT_RING);
            }
            ui_text_font(&GrFont_PC8x8, L.key_x + SET_TRACK_W + 8, ky + 4,
                         i == 0 ? "Short" : "Fast", GrBlack(), GrWhite());
            if (*value == 0) {
                strcpy(ms, "Off");
            } else {
                sprintf(ms, "%d %s", *value, i == 1 ? "/sec" : "ms");
            }
            ui_text_font(&GrFont_PC8x8, L.ms_x, ky + 4, ms, GrBlack(), GrWhite());
        }
        g_keyfield.focused = focus == HIT_KEYTEST;
        ui_field_draw(L.gx + SET_IN, L.field_y, L.gw - 2 * SET_IN, 24,
                       g_keytext, &g_keyfield);
    }

    if (g_page == PAGE_NETWORK) {
        draw_network_page(&L);
    }

    ui_clip_pop();
    if (page_height() > L.vh) {
        ui_draw_vscroll(L.bar_x, L.vy, L.vh,
                        g_hit == HIT_BAR && !g_selector_tracking && g_scroll_part == 3 ? g_scroll_pending : g_scroll[g_page], L.vh,
                        page_height(), g_hit == HIT_BAR && !g_selector_tracking && g_over ? g_scroll_part : 0);
    }
    btn_rect(w, 0, &bx, &by);
    GrLine(L.cx, L.separator_y, L.cx + L.cw - 1, L.separator_y, GrBlack());
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "OK",
                   g_hit == HIT_OK && g_over, focus == HIT_OK);
    btn_rect(w, 1, &bx, &by);
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "Cancel",
                   g_hit == HIT_CANCEL && g_over, focus == HIT_CANCEL);
    btn_rect(w, 2, &bx, &by);
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "Apply",
                   g_hit == HIT_APPLY && g_over, focus == HIT_APPLY);

    btn_rect(w, 3, &bx, &by);
    if (g_page == PAGE_NETWORK) {
        ui_draw_button_disabled(bx, by, SET_DEFAULT_W, UI_BTN_H, "Defaults");
    } else {
        ui_draw_button(bx, by, SET_DEFAULT_W, UI_BTN_H, "Defaults",
                       g_hit == HIT_DEFAULTS && g_over, focus == HIT_DEFAULTS);
    }

    if (g_pop != POP_NONE) {
        draw_pop(w);
    }
}

static void
clock_from_draft(void)
{
    ui_datetime_set(g_draft.hour12, g_draft.dateformat);
    ui_clock_set_seconds(g_draft.seconds);
    ui_mark_dirty();
}

static void
clock_from_saved(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_datetime_set(live.hour12, live.dateformat);
    ui_clock_set_seconds(live.seconds);
    /* A cancelled date/time preview also changes timestamps in other windows. */
    if (g_draft.hour12 != live.hour12 || g_draft.dateformat != live.dateformat
        || g_draft.seconds != live.seconds) ui_mark_dirty();
}

static void
drag_from_draft(void)
{
    ui_set_live_drag(g_draft.livedrag);
}

static void
drag_from_saved(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_set_live_drag(live.livedrag);
}

static void
scroll_from_draft(void)
{
    ui_set_live_scroll(g_draft.livescroll);
}

static void
scroll_from_saved(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_set_live_scroll(live.livescroll);
}

static void
wheel_from_draft(void)
{
    ui_set_wheel(g_draft.wheel);
}

static void
wheel_from_saved(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_set_wheel(live.wheel);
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
    dark_apply(g_draft.dark);
}

static void
dark_from_saved(void)
{
    FinderPrefs live;

    prefs_get(&live);
    dark_apply(live.dark);
}

/* Reset only the visible page, including its live previews. */
static void
defaults_for_page(void)
{
    FinderPrefs defaults;

    prefs_defaults(&defaults);
    if (g_page == PAGE_GENERAL) {
        g_draft.color = defaults.color;
        g_draft.pattern = defaults.pattern;
        g_draft.folderview = defaults.folderview;
        g_draft.menublink = defaults.menublink;
        g_draft.dark = defaults.dark;
        dark_from_draft();
        g_remember = 0;
    } else if (g_page == PAGE_DATETIME) {
        g_draft.hour12 = defaults.hour12;
        g_draft.dateformat = defaults.dateformat;
        g_draft.seconds = defaults.seconds;
        clock_from_draft();
    } else if (g_page == PAGE_SCREEN) {
        g_draft.livedrag = defaults.livedrag;
        g_draft.livescroll = defaults.livescroll;
        g_draft.soundbg = defaults.soundbg;
        drag_from_draft();
        scroll_from_draft();
        g_draft.width = defaults.width;
        g_draft.height = defaults.height;
        g_draft.bpp = defaults.bpp;
        g_draft.saver = defaults.saver;
        g_draft.saverstyle = defaults.saverstyle;
        minutes_set(defaults.savermin, 0);
        /* Keep the default size usable on drivers without 16 colors. */
        if (!finder_mode_has(defaults.width, defaults.height, defaults.bpp)
            && finder_mode_depth_count(defaults.width, defaults.height) > 0) {
            g_draft.bpp = finder_mode_depth_at(defaults.width, defaults.height, 0);
        }
    } else if (g_page == PAGE_MOUSE) {
        g_draft.mouse = defaults.mouse;
        g_draft.dblclick_ms = defaults.dblclick_ms;
        g_draft.wheel = defaults.wheel;
        g_sample = 0;
        g_sample_t = 0;
        wheel_from_draft();
    } else if (g_page == PAGE_KEYBOARD) {
        g_draft.keydelay = defaults.keydelay;
        g_draft.keyrate = defaults.keyrate;
        g_draft.blink = defaults.blink;
    }
    invalidate_settings(NULL);
}

static void
load_draft_from_live(void)
{
    int bpp;

    prefs_get(&g_draft);
    minutes_set(g_draft.savermin, 0);
    g_remember = session_enabled();
    g_draft.width = GrScreenX();
    g_draft.height = GrScreenY();
    bpp = finder_bpp_label(finder_screen_bpp());
    if (bpp != 0) {
        g_draft.bpp = bpp;
    }
    g_page = PAGE_GENERAL;
    g_network_loaded = 0;
    g_network_status = NULL;
    memset(&g_network_info, 0, sizeof(g_network_info));
    memset(g_scroll, 0, sizeof(g_scroll));
    g_page_scroll = 0;
    g_selector_tracking = 0;
    g_scroll_part = 0;
    memset(&g_keyfield, 0, sizeof(g_keyfield));
    g_keytext[0] = '\0';
    g_keyfield.maxlen = 36;
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
    g_sample = 0;
    g_sample_t = 0;
    g_hit = HIT_NONE;
    g_over = 0;
    g_focus = HIT_OK;
    g_pop = POP_NONE;
    g_pop_hilite = -1;
    g_pop_arm = 0;
    g_pop_skip = 0;
}

static void
sample_click(int mx, int my, long t)
{
    int dx, dy;
    long dt;

    dx = mx - g_sample_x;
    dy = my - g_sample_y;
    dt = t - g_sample_t;
    if (g_sample_t != 0 && dt >= 0 && dt < (long)g_draft.dblclick_ms
        && dx < 4 && dx > -4 && dy < 4 && dy > -4) {
        g_sample = 2;
    } else {
        g_sample = 1;
    }
    g_sample_t = t;
    g_sample_x = mx;
    g_sample_y = my;
}

static int
commit_draft(void)
{
    FinderPrefs cur, next;
    int want, ok, bpp, appearance_changed;

    prefs_get(&cur);
    next = g_draft;
    prefs_sanitize(&next);
    appearance_changed = cur.color != next.color || cur.pattern != next.pattern
        || cur.dark != next.dark
        || cur.hour12 != next.hour12 || cur.dateformat != next.dateformat
        || cur.seconds != next.seconds;
    cur.mouse = next.mouse;
    cur.dblclick_ms = next.dblclick_ms;
    cur.wheel = next.wheel;
    cur.color = next.color;
    cur.pattern = next.pattern;
    cur.dark = next.dark;
    cur.hour12 = next.hour12;
    cur.dateformat = next.dateformat;
    cur.seconds = next.seconds;
    cur.saver = next.saver;
    cur.savermin = next.savermin;
    cur.saverstyle = next.saverstyle;
    cur.livedrag = next.livedrag;
    cur.livescroll = next.livescroll;
    cur.keydelay = next.keydelay;
    cur.keyrate = next.keyrate;
    cur.blink = next.blink;
    cur.menublink = next.menublink;
    cur.folderview = next.folderview;
    cur.soundbg = next.soundbg;

    bpp = finder_bpp_label(finder_screen_bpp());
    if (bpp == 0) {
        bpp = finder_screen_bpp();
    }
    want = (GrScreenX() != next.width || GrScreenY() != next.height
            || bpp != next.bpp);
    ok = 1;
    if (want) {
        /* Keep the new mouse and desktop if the mode switch fails.
         * An unlisted pair is not sent to GrSetMode. */
        prefs_set(&cur);
        prefs_apply();
        finder_modes_scan();
        if (!finder_mode_has(next.width, next.height, next.bpp)) {
            plat_log("Settings mode %dx%d %d-bit unavailable; previous mode retained",
                     next.width, next.height, next.bpp);
            ok = 0;
        } else {
            ok = app_set_video(next.width, next.height, next.bpp);
        }
    }
    if (ok == 1) {
        cur.width = next.width;
        cur.height = next.height;
        cur.bpp = next.bpp;
    } else {
        cur.width = GrScreenX();
        cur.height = GrScreenY();
        bpp = finder_bpp_label(finder_screen_bpp());
        if (bpp != 0) {
            cur.bpp = bpp;
        }
    }
    prefs_set(&cur);
    prefs_apply();
    if (ok != 1) {
        prefs_get(&g_draft);
        minutes_set(g_draft.savermin, 0);
        ui_mark_dirty();
        if (ok < 0) {
            ui_error("Not enough memory for that screen mode.");
        } else {
            ui_error("Cannot set that screen mode.");
        }
    }
    if (prefs_save() != 0) {
        ui_error("Cannot save Finder settings.");
    }
    if (session_save_enabled(g_remember) != 0) {
        ui_error("Cannot save window settings.");
        ok = 0;
    }
    g_remember = session_enabled();
    prefs_get(&g_draft);
    minutes_set(g_draft.savermin, 0);
    if (want || appearance_changed) ui_mark_dirty();
    else invalidate_settings(NULL);
    return ok == 1;
}

static void
pop_close(UiWindow *w)
{
    g_pop = POP_NONE;
    g_pop_hilite = -1;
    g_pop_arm = 0;
    g_pop_skip = 0;
    if (w != NULL) {
        w->pop_open = 0;
    }
    invalidate_settings(w);
}

static int g_blink_row;
static UiWindow *g_blink_win;

static void
pop_blink_paint(int inverted, void *ctx)
{
    int x, y, pw, ph;

    (void)ctx;
    g_pop_hilite = inverted ? g_blink_row : -1;
    if (g_blink_win == NULL) {
        invalidate_settings(NULL);
        return;
    }
    pop_rect(g_blink_win, &x, &y, &pw, &ph);
    ui_invalidate(x, y, pw + UI_SHADOW, ph + UI_SHADOW);
}

static void
pop_choose(UiWindow *w, int row)
{
    int n;

    n = pop_count();
    if (row < 0 || row >= n) {
        pop_close(w);
        return;
    }
    g_blink_row = row;
    g_blink_win = w;
    g_pop_hilite = row;
    ui_choice_blink(pop_blink_paint, NULL);
    if (g_pop == POP_TIMEFORMAT) {
        g_draft.hour12 = row;
        clock_from_draft();
    } else if (g_pop == POP_DATEFORMAT) {
        g_draft.dateformat = row;
        clock_from_draft();
    } else if (g_pop == POP_FOLDERVIEW) {
        g_draft.folderview = row;
    } else if (g_pop == POP_SAVERSTYLE) {
        g_draft.saverstyle = row;
    } else if (g_pop == POP_RES) {
        apply_size(row);
    } else if (g_pop == POP_BPP) {
        g_draft.bpp = finder_mode_depth_at(g_draft.width, g_draft.height, row);
    }
    pop_close(w);
}

static void
apply_size(int row)
{
    int w, h, keep, n, i, bpp;

    finder_mode_size(row, &w, &h);
    if (w <= 0 || h <= 0) {
        return;
    }
    keep = g_draft.bpp;
    g_draft.width = w;
    g_draft.height = h;
    n = finder_mode_depth_count(w, h);
    for (i = 0; i < n; i++) {
        bpp = finder_mode_depth_at(w, h, i);
        if (bpp == keep) {
            return;
        }
    }
    if (n > 0) {
        g_draft.bpp = finder_mode_depth_at(w, h, 0);
    }
}

static void
open_pop(UiWindow *w, int which, int opening_press)
{
    UiState *ui;

    g_pop = which;
    if (pop_count() < 1) {
        g_pop = POP_NONE;
        plat_beep();
        return;
    }
    g_pop_hilite = -1;
    g_pop_arm = g_pop_skip = opening_press;
    g_hit = HIT_NONE;
    g_over = 0;
    if (w != NULL) {
        w->pop_open = 1;
    }
    if (opening_press) {
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = win_index(w);
    }
    invalidate_settings(w);
}

static int
pop_key(UiWindow *w, long k)
{
    int n, previous = g_pop_hilite;

    g_pop_arm = 0;
    g_pop_skip = 0;
    n = pop_count();
    if (k == GrKey_Escape || k == 27) {
        pop_close(w);
        return 1;
    }
    if (ui_choice_navigate(k, n, &g_pop_hilite)) {
        if (previous != g_pop_hilite) invalidate_settings(w);
        return 1;
    }
    if (k == GrKey_Return || k == '\n' || k == '\r') {
        if (g_pop_hilite >= 0) {
            pop_choose(w, g_pop_hilite);
        }
        return 1;
    }
    return 1;
}

static void
settings_pop_dismiss(UiWindow *w)
{
    pop_close(w);
}

static void
refresh_network(UiWindow *w)
{
    ui_cursor_begin_wait();
    g_network_status = network_info_read(&g_network_info);
    g_network_loaded = 1;
    ui_cursor_end_wait();
    invalidate_settings(w);
}

static void
select_page(UiWindow *w, int page)
{
    g_page = page;
    page_reveal(w);
    keyboard_preview(w);
    if (page == PAGE_NETWORK && !g_network_loaded)
        refresh_network(w);
    else
        invalidate_settings(w);
}

static void
on_press(UiWindow *w, int mx, int my, long t, int shift)
{
    UiState *ui;
    SetLay L;
    int idx, hit, v, row;

    if (g_pop == POP_NONE && scroll_press(w, mx, my)) return;
    hit = hit_test(w, mx, my, &idx);
    if (hit == HIT_PAGES) {
        if (g_focus == HIT_SAVERMIN) minutes_edit(g_draft.savermin, 0);
        pop_close(w);
        g_focus = HIT_PAGES;
        g_hit = HIT_NONE;
        select_page(w, idx);
        return;
    }
    if (g_pop != POP_NONE) {
        row = pop_row_at(w, mx, my);
        if (row >= 0) {
            g_pop_hilite = row;
            g_pop_arm = 1;
            g_pop_skip = 0;
            g_hit = HIT_NONE;
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = win_index(w);
            invalidate_settings(w);
            return;
        }
        pop_close(w);
        return;
    }

    hit = hit_test(w, mx, my, &idx);
    if (hit == HIT_NONE) {
        return;
    }
    /* The Test square stays a mouse control. */
    if (g_focus == HIT_SAVERMIN && hit != HIT_SAVERMIN) {
        minutes_edit(g_draft.savermin, 0);
    }
    if (hit != HIT_SAMPLE) {
        g_focus = hit;
    }
    keyboard_preview(w);
    if (hit == HIT_KEYTEST) {
        set_lay(w, &L);
        ui_field_press(g_keytext, &g_keyfield, mx, my,
                       ui_field_text_x(L.gx + SET_IN), t,
                       shift);
    }
    if (hit == HIT_TIMEFORMAT || hit == HIT_DATEFORMAT) {
        open_pop(w, hit == HIT_TIMEFORMAT ? POP_TIMEFORMAT : POP_DATEFORMAT, 1);
        return;
    }
    if (hit == HIT_RES) {
        open_pop(w, POP_RES, 1);
        return;
    }
    if (hit == HIT_BPP) {
        open_pop(w, POP_BPP, 1);
        return;
    }
    if (hit == HIT_FOLDERVIEW) {
        open_pop(w, POP_FOLDERVIEW, 1);
        return;
    }
    if (hit == HIT_SAVERSTYLE) {
        open_pop(w, POP_SAVERSTYLE, 1);
        return;
    }

    g_hit = hit;
    g_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);

    if (hit == HIT_COLOR) {
        g_draft.color = idx;
    } else if (hit == HIT_PAT) {
        g_draft.pattern = idx;
    } else if (hit == HIT_SAVERMIN) {
        g_minutes_drag = idx == 0;
        set_lay(w, &L);
        if (idx != 0) {
            minutes_edit(g_draft.savermin + idx, 1);
        } else {
            ui_field_press(g_minutes_text, &g_minutes_field, mx, my,
                           ui_field_text_x(L.minutes_field_x), t, shift);
        }
    } else if (hit == HIT_SPEED || hit == HIT_DBL) {
        set_lay(w, &L);
        v = slider_value(mx, L.speed_x);
        if (hit == HIT_SPEED) {
            g_draft.mouse = v;
        } else {
            g_draft.dblclick_ms = dbl_ms(v);
        }
    } else if ((hit >= HIT_DELAY && hit <= HIT_BLINK) || hit == HIT_MENUBLINK) {
        set_lay(w, &L);
        key_slider_mouse(&L, hit, mx);
        keyboard_preview(w);
    } else if (hit == HIT_SAMPLE) {
        sample_click(mx, my, t);
    }
    invalidate_settings(w);
}

static void
on_move(UiWindow *w, int mx, int my)
{
    SetLay L;
    int idx, hit, v, row;

    if (g_hit == HIT_BAR) { scroll_move(w, mx, my); return; }
    if (g_pop != POP_NONE) {
        set_lay(w, &L);
        row = pop_row_at(w, mx, my);
        if (g_pop_skip
            && (row == 0 || hit_pop_btn(&L, mx, my, g_pop))) {
            row = -1;
        }
        if (row != g_pop_hilite) {
            g_pop_hilite = row;
            invalidate_settings(w);
        }
        return;
    }
    if ((g_hit >= HIT_DELAY && g_hit <= HIT_BLINK) || g_hit == HIT_MENUBLINK) {
        set_lay(w, &L);
        key_slider_mouse(&L, g_hit, mx);
        keyboard_preview(w);
        return;
    }
    if (g_hit == HIT_SAVERMIN && g_minutes_drag) {
        set_lay(w, &L);
        ui_field_drag(g_minutes_text, &g_minutes_field, mx,
                      ui_field_text_x(L.minutes_field_x));
        invalidate_settings(w);
        return;
    }
    if (g_hit == HIT_KEYTEST) {
        set_lay(w, &L);
        ui_field_drag(g_keytext, &g_keyfield, mx, ui_field_text_x(L.gx + SET_IN));
        invalidate_settings(w);
        return;
    }
    if (g_hit == HIT_SPEED || g_hit == HIT_DBL) {
        set_lay(w, &L);
        v = slider_value(mx, L.speed_x);
        if (g_hit == HIT_SPEED) {
            g_draft.mouse = v;
        } else {
            g_draft.dblclick_ms = dbl_ms(v);
        }
        invalidate_settings(w);
        return;
    }
    if (g_hit == HIT_REFRESH || g_hit == HIT_CLEAR_VIEWS || g_hit == HIT_DEFAULTS || g_hit == HIT_CANCEL
        || g_hit == HIT_APPLY || g_hit == HIT_OK || g_hit == HIT_SAVER
        || g_hit == HIT_SECONDS || g_hit == HIT_DRAG || g_hit == HIT_REMEMBER
        || g_hit == HIT_SCROLL || g_hit == HIT_WHEEL || g_hit == HIT_SOUND
        || g_hit == HIT_DARK) {
        hit = hit_test(w, mx, my, &idx);
        g_over = (hit == g_hit);
        invalidate_settings(w);
    }
}

static void focus_activate(UiWindow *w);

static void
on_release(UiWindow *w, int mx, int my)
{
    SetLay L;
    int idx, hit, which, row, on_btn;

    if (g_hit == HIT_BAR) {
        if (g_scroll_part == 3) scroll_active_to(w, g_scroll_pending);
        g_hit = HIT_NONE;
        g_scroll_part = g_over = 0;
        invalidate_settings(w);
        return;
    }
    if (g_pop != POP_NONE && g_pop_arm) {
        set_lay(w, &L);
        row = pop_row_at(w, mx, my);
        on_btn = hit_pop_btn(&L, mx, my, g_pop);
        g_pop_arm = 0;
        row = ui_choice_release(row, g_pop_skip, on_btn);
        g_pop_skip = 0;
        if (row >= 0) pop_choose(w, row);
        else if (row != UI_CHOICE_KEEP) pop_close(w);
        g_hit = HIT_NONE;
        g_over = 0;
        invalidate_settings(w);
        return;
    }

    which = g_hit;
    g_hit = HIT_NONE;
    g_over = 0;
    hit = hit_test(w, mx, my, &idx);
    invalidate_settings(w);
    if (hit != which) {
        return;
    }
    if (which == g_focus) focus_activate(w);
}

static void
focus_move(int dir)
{
    const int *chain;
    int n;

    if (g_page == PAGE_SCREEN) {
        chain = k_screen;
        n = sizeof(k_screen) / sizeof(k_screen[0]);
    } else if (g_page == PAGE_MOUSE) {
        chain = k_mouse;
        n = sizeof(k_mouse) / sizeof(k_mouse[0]);
    } else if (g_page == PAGE_KEYBOARD) {
        chain = k_keyboard;
        n = sizeof(k_keyboard) / sizeof(k_keyboard[0]);
    } else if (g_page == PAGE_DATETIME) {
        chain = k_datetime;
        n = sizeof(k_datetime) / sizeof(k_datetime[0]);
    } else if (g_page == PAGE_NETWORK) {
        chain = k_network;
        n = sizeof(k_network) / sizeof(k_network[0]);
    } else {
        chain = k_general;
        n = sizeof(k_general) / sizeof(k_general[0]);
    }
    if (g_focus == HIT_SAVERMIN) minutes_edit(g_draft.savermin, 0);
    g_focus = ui_focus_next(chain, n, g_focus, dir);
    if (g_focus == HIT_SAVERMIN) minutes_edit(g_draft.savermin, 1);
    ui_keyboard_activity();
    invalidate_settings(NULL);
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
        g_draft.mouse = value;
    } else {
        g_draft.dblclick_ms = dbl_ms(value);
    }
    invalidate_settings(NULL);
}

static void
focus_activate(UiWindow *w)
{
    int choice;

    if (g_focus == HIT_REFRESH) {
        refresh_network(w);
        return;
    }
    if (g_focus == HIT_CLEAR_VIEWS) {
        choice = ui_confirm3("Clear saved views for all locations, or only for FTP folders, floppies, and CDs?",
                             "All", "Cancel", "Remote / Media");
        if ((choice == 1 || choice == 2) && app_clear_folder_views(choice == 2) != 0)
            ui_error("Cannot clear saved views.");
        return;
    }
    if (g_focus == HIT_DEFAULTS) {
        defaults_for_page();
        return;
    }
    if (g_focus == HIT_OK) {
        if (commit_draft()) {
            close_settings(w);
        }
        return;
    }
    if (g_focus == HIT_APPLY) {
        commit_draft();
        return;
    }
    if (g_focus == HIT_CANCEL) {
        close_settings(w);
        return;
    }
    if (g_focus == HIT_TIMEFORMAT || g_focus == HIT_DATEFORMAT) {
        open_pop(w, g_focus == HIT_TIMEFORMAT ? POP_TIMEFORMAT : POP_DATEFORMAT, 0);
        return;
    }
    if (g_focus == HIT_RES) {
        open_pop(w, POP_RES, 0);
        return;
    }
    if (g_focus == HIT_BPP) {
        open_pop(w, POP_BPP, 0);
        return;
    }
    if (g_focus == HIT_FOLDERVIEW) {
        open_pop(w, POP_FOLDERVIEW, 0);
        return;
    }
    if (g_focus == HIT_SAVERSTYLE) {
        open_pop(w, POP_SAVERSTYLE, 0);
        return;
    }
    if (g_focus == HIT_SAVER) {
        g_draft.saver = !g_draft.saver;
        invalidate_settings(w);
        return;
    }
    if (g_focus == HIT_SECONDS) {
        g_draft.seconds = g_draft.seconds ? 0 : 1;
        clock_from_draft();
        invalidate_settings(w);
        return;
    }
    if (g_focus == HIT_DRAG) {
        g_draft.livedrag = g_draft.livedrag ? 0 : 1;
        drag_from_draft();
        invalidate_settings(w);
        return;
    }
    if (g_focus == HIT_SCROLL) {
        g_draft.livescroll = g_draft.livescroll ? 0 : 1;
        scroll_from_draft();
        invalidate_settings(w);
    }
    if (g_focus == HIT_WHEEL) {
        g_draft.wheel = g_draft.wheel ? 0 : 1;
        wheel_from_draft();
        invalidate_settings(w);
    }
    if (g_focus == HIT_REMEMBER) {
        g_remember = !g_remember;
        invalidate_settings(w);
    }
    if (g_focus == HIT_SOUND) {
        g_draft.soundbg = g_draft.soundbg ? 0 : 1;
        invalidate_settings(w);
    }
    if (g_focus == HIT_DARK) {
        g_draft.dark = g_draft.dark ? 0 : 1;
        dark_from_draft();
        invalidate_settings(w);
    }
}

static int
key_is_tab(long k)
{
    return k == '\t' || k == GrKey_Tab;
}

/* The test field owns editing shortcuts while it has the ring. */
static const UiTextField *
settings_edit_field(const UiWindow *w)
{
    (void)w;
    if (g_pop != POP_NONE) return NULL;
    if (g_page == PAGE_SCREEN && g_focus == HIT_SAVERMIN) return &g_minutes_field;
    if (g_page == PAGE_KEYBOARD && g_focus == HIT_KEYTEST) return &g_keyfield;
    return NULL;
}

static int
settings_capture_key(UiWindow *w, GrEvent *ev)
{
    long k;

    (void)w;
    k = ev->p1;
    if (g_pop != POP_NONE) return pop_key(w, k);
    if (k == GrKey_Escape || k == 27 || key_is_tab(k) || k == GrKey_BackTab || k == GrKey_PageUp || k == GrKey_PageDown
        || (ev->kbstat & GRKBS_ALT) != 0) {
        return 0;
    }
    if (g_page == PAGE_SCREEN && g_focus == HIT_SAVERMIN) {
        if (k == GrKey_Return || k == '\r' || k == '\n') {
            minutes_edit(g_draft.savermin, 1);
        } else if (k == GrKey_Up || k == GrKey_Down || k == '+' || k == '-') {
            minutes_edit(g_draft.savermin
                         + ((k == GrKey_Up || k == '+') ? 1 : -1), 1);
        } else {
            if (!ui_field_event(g_minutes_text, &g_minutes_field, ev)) return 0;
            g_draft.savermin = plat_clamp_int(atoi(g_minutes_text), 1, 60);
        }
        invalidate_settings(w);
        return 1;
    }
    if (g_page != PAGE_KEYBOARD || g_focus != HIT_KEYTEST) return 0;
    if (ui_field_event(g_keytext, &g_keyfield, ev)) {
        invalidate_settings(w);
        return 1;
    }
    return k == GrKey_Up || k == GrKey_Down;
}

static void
settings_key(UiWindow *w, GrEvent *ev)
{
    long k;
    int v, n, *value;
    unsigned long slider;
    const int *steps;

    k = ev->p1;
    if (g_pop != POP_NONE) {
        pop_key(w, k);
        return;
    }
    if (k == GrKey_Escape || k == 27) {
        close_settings(w);
        return;
    }
    if (k == GrKey_PageUp || k == GrKey_PageDown) {
        SetLay L;
        set_lay(w, &L);
        if (g_focus == HIT_PAGES) {
            page_scroll_to(w, g_page_scroll + (k == GrKey_PageUp ? -1 : 1) * SET_PAGE_ROW * 3);
        } else {
            scroll_to(w, g_scroll[g_page] + (k == GrKey_PageUp ? -1 : 1) * (L.vh - 16));
        }
        return;
    }
    if (settings_capture_key(w, ev)) {
        return;
    }
    if (g_focus == HIT_PAGES && (k == GrKey_Up || k == GrKey_Down)) {
        select_page(w, (g_page + (k == GrKey_Up ? PAGE_COUNT - 1 : 1)) % PAGE_COUNT);
        return;
    }
    if ((g_focus >= HIT_DELAY && g_focus <= HIT_BLINK) || g_focus == HIT_MENUBLINK) {
        steps = key_steps(g_focus, &n, &value);
        slider = prefs_step_index(*value, steps, n);
        if (ui_slider_key(k, n - 1, 1, &slider)) {
            key_slider(g_focus, (int)slider);
            return;
        }
    }
    if (k == GrKey_Return || k == '\n' || k == '\r' || k == ' ') {
        focus_activate(w);
        return;
    }
    v = ui_tab_direction(ev);
    if (v != 0) {
        focus_move(v);
        return;
    }
    /* Sliders and swatch rows own Left and Right. Up and Down leave. */
    if (g_focus == HIT_SPEED || g_focus == HIT_DBL) {
        slider = g_focus == HIT_SPEED ? g_draft.mouse : dbl_index(g_draft.dblclick_ms);
        if (ui_slider_key(k, SET_SLIDER_N, 1, &slider)) {
            set_slider(g_focus, (int)slider);
            return;
        }
    }
    if (g_focus == HIT_COLOR || g_focus == HIT_PAT) {
        value = g_focus == HIT_COLOR ? &g_draft.color : &g_draft.pattern;
        n = g_focus == HIT_COLOR ? 16 : UI_DESK_PATTERNS;
        if (ui_swatch_key(k, n, value)) {
            invalidate_settings(w);
            return;
        }
    }
    if (k == GrKey_Right || k == GrKey_Down) {
        focus_move(1);
        return;
    }
    if (k == GrKey_Left || k == GrKey_Up) {
        focus_move(-1);
    }
}

/* The shared handler calls this. A second path here would move the pane twice. */
static int
settings_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    SetLay L;

    (void)dx;
    if (dy == 0) {
        return 1;
    }
    set_lay(w, &L);
    if (ui_in_rect(mx, my, L.icon_x, L.icon_y, SET_ICON_W, L.icon_h)) {
        page_scroll_to(w, g_page_scroll + dy * SET_PAGE_ROW);
    } else if (ui_in_rect(mx, my, L.gx, L.vy, L.gw + 8 + UI_SCROLL_W, L.vh)) {
        scroll_to(w, g_scroll[g_page] + dy * 48);
    }
    return 1;
}

static int
settings_event(UiWindow *w, GrEvent *ev)
{
    if (ev->type == GREV_KEY) {
        settings_key(w, ev);
        if (w->in_use && ev->p1 != GrKey_PageUp && ev->p1 != GrKey_PageDown) reveal_focus(w);
        if (w->in_use) {
            keyboard_preview(w);
        }
        ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        on_press(w, (int)ev->p2, (int)ev->p3, ev->time,
                  (ev->kbstat & GRKBS_SHIFT) != 0);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        on_release(w, (int)ev->p2, (int)ev->p3);
        return 1;
    }
    if (ev->type == GREV_MMOVE) {
        on_move(w, (int)ev->p2, (int)ev->p3);
        return 1;
    }
    return 0;
}

static int
settings_close(UiWindow *w)
{
    g_remember = session_enabled();
    g_hit = HIT_NONE;
    g_over = 0;
    pop_close(w);
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
    clock_from_saved();
    drag_from_saved();
    scroll_from_saved();
    wheel_from_saved();
    dark_from_saved();
    return 1;
}

static void
close_settings(UiWindow *w)
{
    ui_close_window(win_index(w));
}

static int
find_settings(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use
            && strcmp(ui->windows[i].title, "Settings") == 0) {
            return i;
        }
    }
    return -1;
}

void
app_settings(void)
{
    UiWindow *w;
    int idx, x, y;

    idx = find_settings();
    if (idx >= 0) {
        ui_window_raise(idx);
        return;
    }

    x = (UI_SCREEN_W - UI_SETTINGS_W) / 2;
    y = (UI_SCREEN_H - UI_SETTINGS_H) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = app_window_create(UI_WK_DIALOG, "Settings",
                           x, y, UI_SETTINGS_W, UI_SETTINGS_H);
    if (idx < 0) {
        return;
    }
    finder_modes_scan();
    load_draft_from_live();
    w = &ui_get()->windows[idx];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = UI_SETTINGS_W;
    w->min_h = UI_SETTINGS_H;
    w->context_tag = HELP_SETTINGS;
    w->draw_content = draw_settings;
    w->event_content = settings_event;
    w->on_wheel = settings_wheel;
    w->capture_key = settings_capture_key;
    w->edit_field = settings_edit_field;
    w->ibeam_at = settings_ibeam;
    w->close_query = settings_close;
    w->pop_open = 0;
    w->pop_dismiss = settings_pop_dismiss;
    invalidate_settings(w);
}
