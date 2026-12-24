#include "host/app_alloc.h"

#include <string.h>

#include "apps/help/topics.h"
#include "apps/settings/settings.h"
#include "apps/settings/settings_internal.h"
#include "res/resources.h"
#include "shell/app.h"
#include "shell/session.h"
#include "shell/window.h"

#define SET_MARGIN   8
#define SET_COLUMN   96
#define SET_ICON_W   84
#define SET_PAGE_ROW 72
#define SET_PAGE_W   (SET_ICON_W - UI_SCROLL_W)
#define SET_POP_ROW  16
#define SET_DEFAULT_W 80

/* A compact file-style page list and shared footer surround framed groups.
 * Live previews roll back on Cancel. Keyboard timing stays draft
 * until committed, except inside the Keyboard test field. */
static const SettingsPage *const pages[PAGE_COUNT] = {
    &settings_general,  &settings_applications, &settings_screen,  &settings_mouse,
    &settings_keyboard, &settings_datetime,     &settings_network,
};

APP_ALLOC_DEFINE_OWNER()

static int g_page;
FinderPrefs settings_draft;
int settings_remember;
static int g_scroll[PAGE_COUNT];
static int g_page_scroll;
static int g_selector_tracking;
static int g_scroll_part, g_scroll_grab;
static int g_scroll_pending;
static long g_scroll_next;
int settings_hit;
int settings_over;
int settings_popup;
static int g_pop_hilite;
static int g_pop_top, g_pop_rows;
static int g_pop_arm;
/* Opening release lands on the button the list covers, so that
 * release does not choose. A drag onto a later row, or a later click, does. */
static int g_pop_skip;
/* One control owns the keys. The window opens on OK. */
static int g_focus = HIT_OK;

static int find_settings(void);

/* Local controls never damage the desktop or unrelated document windows. */
void
settings_invalidate(UiWindow *w)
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
static void focus_activate(UiWindow *w);

int
settings_window_index(const UiWindow *w)
{
    return (int)(w - ui_get()->windows);
}

int
settings_font8_width(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    return ui_text_measure(UI_FONT_PC8X8, s, (int)strlen(s));
}

static int
page_height(void)
{
    return pages[g_page]->height;
}

void
settings_layout(const UiWindow *w, SetLay *L)
{
    int i;

    ui_window_content_rect(w, &L->cx, &L->cy, &L->cw, &L->ch);
    L->icon_x = L->cx + SET_MARGIN;
    L->icon_y = L->cy + SET_MARGIN;
    L->separator_y = L->cy + L->ch - SET_IN - UI_DEFAULT_RING - UI_BTN_H - 8;
    L->footer_y =
        L->separator_y + 1 + (L->cy + L->ch - L->separator_y - 1 - UI_BTN_H) / 2;
    L->icon_h = L->separator_y - SET_MARGIN - L->icon_y;
    L->gx = L->cx + SET_MARGIN + SET_COLUMN;
    L->gw = L->cw - 2 * SET_MARGIN - SET_COLUMN - UI_SCROLL_W - 8;
    L->bar_x = L->gx + L->gw + 8;
    L->vy = L->cy + SET_MARGIN;
    L->vh = L->separator_y - SET_MARGIN - L->vy;
    if (L->vh < 1) {
        L->vh = 1;
    }
    g_scroll[g_page] = plat_clamp_int(
        g_scroll[g_page], 0, page_height() > L->vh ? page_height() - L->vh : 0);
    L->py = L->cy - g_scroll[g_page];
    L->pop_x = L->gx + L->gw - SET_IN - SET_POP_W;
    L->key_x = L->gx + 60;
    L->slow_x = L->gx + SET_IN;
    L->ms_x = L->gx + 244;
    L->fast_x = L->key_x + SET_TRACK_W + 8;
    L->drag_x = L->gx + SET_IN;
    for (i = 0; i < PAGE_COUNT; i++) {
        pages[i]->layout(L);
    }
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

    settings_layout(w, &L);
    next = plat_clamp_int(value, 0, PAGE_COUNT * SET_PAGE_ROW - (L.icon_h - 2));
    if (next != g_page_scroll) {
        g_page_scroll = next;
        settings_invalidate(w);
    }
}

static void
page_reveal(UiWindow *w)
{
    SetLay L;
    int y;

    settings_layout(w, &L);
    y = page_row_y(&L, g_page);
    if (y < L.icon_y + 1) {
        page_scroll_to(w, g_page_scroll + y - L.icon_y - 1);
    } else if (y + SET_PAGE_ROW > L.icon_y + L.icon_h - 1) {
        page_scroll_to(w, g_page_scroll + y + SET_PAGE_ROW - L.icon_y - L.icon_h + 1);
    }
}

static void
scroll_to(UiWindow *w, int value)
{
    SetLay L;
    int old, maxs;

    settings_layout(w, &L);
    old = g_scroll[g_page];
    maxs = page_height() - L.vh;
    if (maxs < 0) {
        maxs = 0;
    }
    g_scroll[g_page] = plat_clamp_int(value, 0, maxs);
    if (old != g_scroll[g_page]) {
        settings_invalidate(w);
    }
}

static void
reveal_focus(UiWindow *w)
{
    SetLay L;
    int y, h, value;

    if (g_focus == HIT_PAGES) {
        page_reveal(w);
        return;
    }
    settings_layout(w, &L);
    h = UI_BTN_H;
    if (!pages[g_page]->focus_bounds(&L, g_focus, &y, &h)) return;
    value = g_scroll[g_page];
    if (y - 3 < L.vy) {
        value -= L.vy - (y - 3);
    } else if (y + h + 3 > L.vy + L.vh) {
        value += y + h + 3 - (L.vy + L.vh);
    }
    scroll_to(w, value);
}

/* Share scrollbar tracking, repeat, and deferred scrolling between panes. */
static int
scroll_geometry(const UiWindow *w, SetLay *L)
{
    settings_layout(w, L);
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
    if (g_selector_tracking) {
        page_scroll_to(w, value);
    } else {
        scroll_to(w, value);
    }
}

static int
scroll_press(UiWindow *w, int mx, int my)
{
    SetLay L;
    UiState *ui;
    int track, thumb, pos, total;

    settings_layout(w, &L);
    g_selector_tracking =
        ui_in_rect(mx, my, L.icon_x + SET_PAGE_W, L.icon_y, UI_SCROLL_W, L.icon_h);
    total = scroll_geometry(w, &L);
    if (total <= L.vh) return 0;
    if (!ui_in_rect(mx, my, L.bar_x, L.vy, UI_SCROLL_W, L.vh)) return 0;
    track = L.vh - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, L.vh, total);
    if (thumb <= 0) return 1;
    pos = L.vy + UI_ARROW + ui_thumb_pos(track, thumb, scroll_value(), L.vh, total);
    g_scroll_part = 4;
    g_scroll_pending = scroll_value();
    if (my < L.vy + UI_ARROW) {
        g_scroll_part = 1;
    } else if (my >= L.vy + L.vh - UI_ARROW) {
        g_scroll_part = 2;
    } else if (my >= pos && my < pos + thumb) {
        g_scroll_part = 3;
        g_scroll_grab = my - pos;
    } else {
        scroll_active_to(w, scroll_value() + (my < pos ? -1 : 1) * (L.vh - 16));
    }
    if (g_scroll_part <= 2) {
        scroll_active_to(w, scroll_value() + (g_scroll_part == 1 ? -16 : 16));
    }
    g_scroll_next = ui_now_ms() + UI_SCROLL_ARROW_DELAY;
    settings_hit = HIT_BAR;
    settings_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = settings_window_index(w);
    settings_invalidate(w);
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
            if (g_scroll_pending != value) {
                settings_invalidate(w);
            }
            g_scroll_pending = value;
            if (ui_live_scroll()) {
                scroll_active_to(w, value);
            }
        }
    } else {
        over = ui_in_rect(mx, my, L.bar_x,
                          g_scroll_part == 1 ? L.vy : L.vy + L.vh - UI_ARROW,
                          UI_SCROLL_W, UI_ARROW);
        if (over != settings_over) {
            settings_invalidate(w);
        }
        settings_over = over;
    }
}

void
app_settings_tick(void)
{
    UiState *ui;
    long now;

    ui = ui_get();
    now = ui_now_ms();
    if (settings_applications_tick(ui, now)) return;
    if (settings_hit != HIT_BAR || !settings_over || g_scroll_part < 1
        || g_scroll_part > 2)
        return;
    if (ui->tracking != UI_TRACK_BTN || ui->track_win < 0
        || ui->track_win >= UI_MAX_WINDOWS) {
        return;
    }
    if (now < g_scroll_next) return;
    scroll_active_to(&ui->windows[ui->track_win],
                     scroll_value() + (g_scroll_part == 1 ? -16 : 16));
    g_scroll_next = now + UI_SCROLL_ARROW_REPEAT;
}

static void
btn_rect(const UiWindow *w, int which, int *x, int *y)
{
    SetLay L;

    settings_layout(w, &L);
    *y = L.footer_y;
    if (which == 3) {
        *x = L.cx + SET_IN;
    } else {
        *x = L.cx + L.cw - SET_IN - UI_BTN_W - (2 - which) * (UI_BTN_W + 12);
    }
}

static int
pop_for_hit(int hit)
{
    switch (hit) {
    case HIT_RES:
        return POP_RES;
    case HIT_BPP:
        return POP_BPP;
    case HIT_TIMEFORMAT:
        return POP_TIMEFORMAT;
    case HIT_DATEFORMAT:
        return POP_DATEFORMAT;
    case HIT_TIMEZONE:
        return POP_TIMEZONE;
    case HIT_FOLDERVIEW:
        return POP_FOLDERVIEW;
    case HIT_SAVERSTYLE:
        return POP_SAVERSTYLE;
    default:
        return POP_NONE;
    }
}

static int
pop_anchor_y(const SetLay *L, int which)
{
    switch (which) {
    case POP_TIMEFORMAT:
        return L->time_y;
    case POP_DATEFORMAT:
        return L->date_y;
    case POP_TIMEZONE:
        return L->zone_y;
    case POP_FOLDERVIEW:
        return L->folderview_y;
    case POP_SAVERSTYLE:
        return L->saverstyle_y;
    case POP_BPP:
        return L->bpp_y;
    default:
        return L->res_y;
    }
}

int
settings_hit_popup(const SetLay *L, int mx, int my, int which)
{
    return ui_in_rect(mx, my, L->pop_x, pop_anchor_y(L, which), SET_POP_W, UI_BTN_H);
}

static int
pop_count(void)
{
    if (settings_popup == POP_TIMEFORMAT) return 2;
    if (settings_popup == POP_DATEFORMAT) return UI_DATE_FORMAT_N;
    if (settings_popup == POP_TIMEZONE) return plat_timezone_count();
    if (settings_popup == POP_FOLDERVIEW) return PREFS_FOLDER_VIEW_N;
    return settings_screen_pop_count(settings_popup);
}

static const char *
pop_label(int i)
{
    if (settings_popup == POP_TIMEFORMAT) return i ? "12-hour (AM/PM)" : "24-hour";
    if (settings_popup == POP_DATEFORMAT) return ui_date_format_label(i);
    if (settings_popup == POP_TIMEZONE) return plat_timezone_label(i);
    if (settings_popup == POP_FOLDERVIEW) return settings_folder_view_label(i);
    return settings_screen_pop_label(settings_popup, i);
}

static int
pop_rect(const UiWindow *w, UiBox *box)
{
    SetLay L;

    settings_layout(w, &L);
    box->x = L.pop_x;
    box->y = pop_anchor_y(&L, settings_popup);
    box->w = SET_POP_W;
    return ui_choice_popup_layout(box, UI_SCREEN_W, UI_SCREEN_H, SET_POP_ROW,
                                  pop_count());
}

static int
pop_row_at(const UiWindow *w, int mx, int my)
{
    UiBox box;

    box = (UiBox){.x = w->pop_x, .y = w->pop_y, .w = w->pop_w, .h = w->pop_h};
    return ui_choice_popup_hit(&box, SET_POP_ROW, pop_count(), g_pop_top, g_pop_rows,
                               mx, my);
}

static int
hit_test(const UiWindow *w, int mx, int my, int *idx)
{
    SetLay L;
    int i, x, y, bw, bh, hit;

    *idx = 0;
    settings_layout(w, &L);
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
        hit = pages[g_page]->hit(&L, mx, my, idx);
        if (hit != HIT_NONE) return hit;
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

    if (settings_popup != POP_NONE) return 0;
    settings_layout(w, &L);
    if (g_page == PAGE_SCREEN) return settings_minutes_ibeam(&L, mx, my);
    return g_page == PAGE_KEYBOARD && settings_keyboard_ibeam(w, &L, mx, my);
}

void
settings_draw_check(int x, int y, int on, int hit)
{
    ui_draw_checkbox(x, y, SET_BOX, on, settings_hit == hit && settings_over);
}

void
settings_draw_slider_steps(int x, int y, int value, int last)
{
    ui_draw_slider(x, y, SET_TRACK_W, 0, value, last);
}

/* The row that matches the draft. Custom sizes have no row. */
static int
pop_selected(void)
{
    if (settings_popup == POP_TIMEFORMAT) return settings_draft.hour12;
    if (settings_popup == POP_DATEFORMAT) return settings_draft.dateformat;
    if (settings_popup == POP_TIMEZONE) return settings_draft.timezone;
    if (settings_popup == POP_FOLDERVIEW) return settings_draft.folderview;
    return settings_screen_pop_selected(settings_popup);
}

static const char *
choice_label(void *ctx, int index)
{
    (void)ctx;
    return pop_label(index);
}

static void
draw_pop(UiWindow *w)
{
    ui_draw_choice_list(w->pop_x, w->pop_y, w->pop_w, SET_POP_ROW, pop_count(),
                        g_pop_top, g_pop_rows, pop_selected(), g_pop_hilite,
                        choice_label, NULL);
}

static void
draw_settings(UiWindow *w)
{
    static void (*const draw_page[PAGE_COUNT])(const SetLay *, int) = {
        [PAGE_GENERAL] = settings_draw_general,
        [PAGE_APPLICATIONS] = settings_draw_applications,
        [PAGE_SCREEN] = settings_draw_screen,
        [PAGE_MOUSE] = settings_draw_mouse,
        [PAGE_KEYBOARD] = settings_draw_keyboard,
        [PAGE_DATETIME] = settings_draw_datetime,
        [PAGE_NETWORK] = settings_draw_network,
    };
    SetLay L;
    int focus;
    int i, bx, by;

    settings_layout(w, &L);
    focus = ui_get()->active_win == settings_window_index(w) ? g_focus : HIT_NONE;
    ui_rect(L.icon_x, L.icon_y, L.icon_x + SET_ICON_W - 1, L.icon_y + L.icon_h - 1,
            ui_color_black());
    ui_clip_push(L.icon_x + 1, L.icon_y + 1, L.icon_x + SET_PAGE_W - 1,
                 L.icon_y + L.icon_h - 2);
    for (i = 0; i < PAGE_COUNT; i++) {
        static const char *names[PAGE_COUNT] = {
            "General", "Applica", "Screen", "Mouse", "Keyboard", "Date and", "Network"};
        int iy, bottom, icon_y, chosen;
        UiColor fg, bg;

        iy = page_row_y(&L, i);
        bottom = page_row_y(&L, i + 1);
        icon_y = iy + (bottom - iy - ICON_SIZE - UI_ICON_LABEL_GAP - 8) / 2;
        chosen = i == g_page;
        fg = chosen ? ui_color_white() : ui_color_black();
        bg = chosen ? ui_color_black() : ui_color_white();
        ui_fill_rect(L.icon_x + 1, iy, L.icon_x + SET_PAGE_W - 1, bottom - 1, bg);
        ui_icon_blit(L.icon_x + (SET_PAGE_W - ICON_SIZE) / 2, icon_y, icon_settings(i),
                     chosen);
        ui_text_face(UI_FONT_PC6X8,
                     L.icon_x + (SET_PAGE_W - 6 * (int)strlen(names[i])) / 2,
                     icon_y + ICON_SIZE + UI_ICON_LABEL_GAP, names[i], fg, bg);
        if (i == PAGE_APPLICATIONS || i == PAGE_DATETIME) {
            const char *second;

            second = i == PAGE_APPLICATIONS ? "tions" : "Time";
            ui_text_face(UI_FONT_PC6X8,
                         L.icon_x + (SET_PAGE_W - 6 * (int)strlen(second)) / 2,
                         icon_y + ICON_SIZE + UI_ICON_LABEL_GAP + 10, second, fg, bg);
        }
    }
    ui_clip_pop();
    ui_draw_vscroll(L.icon_x + SET_PAGE_W, L.icon_y, L.icon_h,
                    settings_hit == HIT_BAR && g_selector_tracking && g_scroll_part == 3
                        ? g_scroll_pending
                        : g_page_scroll,
                    L.icon_h, PAGE_COUNT * SET_PAGE_ROW + 2,
                    settings_hit == HIT_BAR && g_selector_tracking && settings_over
                        ? g_scroll_part
                        : 0);
    ui_clip_push(L.gx - 2, L.vy, L.gx + L.gw + 1, L.vy + L.vh - 1);
    draw_page[g_page](&L, g_page == PAGE_NETWORK ? g_focus : focus);
    ui_clip_pop();
    if (page_height() > L.vh) {
        ui_draw_vscroll(L.bar_x, L.vy, L.vh,
                        settings_hit == HIT_BAR && !g_selector_tracking
                                && g_scroll_part == 3
                            ? g_scroll_pending
                            : g_scroll[g_page],
                        L.vh, page_height(),
                        settings_hit == HIT_BAR && !g_selector_tracking && settings_over
                            ? g_scroll_part
                            : 0);
    }
    btn_rect(w, 0, &bx, &by);
    ui_line(L.cx, L.separator_y, L.cx + L.cw - 1, L.separator_y, ui_color_black());
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "OK",
                   settings_hit == HIT_OK && settings_over, focus == HIT_OK);
    btn_rect(w, 1, &bx, &by);
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "Cancel",
                   settings_hit == HIT_CANCEL && settings_over, focus == HIT_CANCEL);
    btn_rect(w, 2, &bx, &by);
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "Apply",
                   settings_hit == HIT_APPLY && settings_over, focus == HIT_APPLY);

    btn_rect(w, 3, &bx, &by);
    if (g_page == PAGE_NETWORK) {
        ui_draw_button_disabled(bx, by, SET_DEFAULT_W, UI_BTN_H, "Defaults");
    } else {
        ui_draw_button(bx, by, SET_DEFAULT_W, UI_BTN_H, "Defaults",
                       settings_hit == HIT_DEFAULTS && settings_over,
                       focus == HIT_DEFAULTS);
    }
}

/* Reset only the visible page, including its live previews. */
static void
defaults_for_page(void)
{
    FinderPrefs defaults;

    prefs_defaults(&defaults);
    if (pages[g_page]->defaults != NULL) {
        pages[g_page]->defaults(&defaults);
    }
    settings_invalidate(NULL);
}

static void
load_draft_from_live(void)
{
    int bpp;

    prefs_get(&settings_draft);
    settings_minutes_set(settings_draft.savermin, 0);
    settings_remember = session_enabled();
    settings_draft.width = ui_screen_width();
    settings_draft.height = ui_screen_height();
    bpp = finder_bpp_label(finder_screen_bpp());
    if (bpp != 0) {
        settings_draft.bpp = bpp;
    }
    g_page = PAGE_GENERAL;
    settings_network_reset();
    memset(g_scroll, 0, sizeof(g_scroll));
    g_page_scroll = 0;
    g_selector_tracking = 0;
    g_scroll_part = 0;
    settings_keyboard_reset();
    settings_mouse_reset();
    settings_hit = HIT_NONE;
    settings_over = 0;
    g_focus = HIT_OK;
    settings_popup = POP_NONE;
    g_pop_hilite = -1;
    g_pop_arm = 0;
    g_pop_skip = 0;
    settings_applications_reset();
}

static int
commit_draft(void)
{
    FinderPrefs cur, next;
    int want, ok, bpp, appearance_changed, assoc_changed;

    prefs_get(&cur);
    next = settings_draft;
    prefs_sanitize(&next);
    appearance_changed = cur.color != next.color || cur.pattern != next.pattern
                         || cur.dark != next.dark || cur.hour12 != next.hour12
                         || cur.dateformat != next.dateformat
                         || cur.seconds != next.seconds;
    cur.mouse = next.mouse;
    cur.swapbuttons = next.swapbuttons;
    cur.dblclick_ms = next.dblclick_ms;
    cur.wheel = next.wheel;
    cur.color = next.color;
    cur.pattern = next.pattern;
    cur.dark = next.dark;
    cur.hour12 = next.hour12;
    cur.dateformat = next.dateformat;
    cur.timezone = next.timezone;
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
    assoc_changed =
        cur.assoc_count != next.assoc_count
        || memcmp(cur.assoc_ext, next.assoc_ext, sizeof(cur.assoc_ext)) != 0
        || memcmp(cur.assoc_app, next.assoc_app, sizeof(cur.assoc_app)) != 0;
    cur.app_pin_count = next.app_pin_count;
    memcpy(cur.app_pins, next.app_pins, sizeof(cur.app_pins));
    cur.assoc_count = next.assoc_count;
    memcpy(cur.assoc_ext, next.assoc_ext, sizeof(cur.assoc_ext));
    memcpy(cur.assoc_app, next.assoc_app, sizeof(cur.assoc_app));
    cur.folderview = next.folderview;

    bpp = finder_bpp_label(finder_screen_bpp());
    if (bpp == 0) {
        bpp = finder_screen_bpp();
    }
    want = (ui_screen_width() != next.width || ui_screen_height() != next.height
            || bpp != next.bpp);
    ok = 1;
    if (want) {
        /* Keep the new mouse and desktop if the mode switch fails. */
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
        cur.width = ui_screen_width();
        cur.height = ui_screen_height();
        bpp = finder_bpp_label(finder_screen_bpp());
        if (bpp != 0) {
            cur.bpp = bpp;
        }
    }
    prefs_set(&cur);
    prefs_apply();
    if (ok != 1) {
        prefs_get(&settings_draft);
        settings_minutes_set(settings_draft.savermin, 0);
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
    if (assoc_changed) {
        app_refresh_folders();
        ui_mark_dirty();
    }
    if (session_save_enabled(settings_remember) != 0) {
        ui_error("Cannot save window settings.");
        ok = 0;
    }
    settings_remember = session_enabled();
    prefs_get(&settings_draft);
    settings_minutes_set(settings_draft.savermin, 0);
    if (want || appearance_changed) {
        ui_mark_dirty();
    } else {
        settings_invalidate(NULL);
    }
    return ok == 1;
}

static void
pop_close(UiWindow *w)
{
    settings_popup = POP_NONE;
    g_pop_hilite = -1;
    g_pop_arm = 0;
    g_pop_skip = 0;
    if (w != NULL) {
        ui_popup_invalidate(w);
        w->pop_open = 0;
        w->pop_w = w->pop_h = 0;
    }
    settings_invalidate(w);
}

static int g_blink_row;
static UiWindow *g_blink_win;

static void
pop_blink_paint(int inverted, void *ctx)
{
    (void)ctx;
    g_pop_hilite = inverted ? g_blink_row : -1;
    ui_popup_invalidate(g_blink_win);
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
    if (settings_popup == POP_TIMEFORMAT) {
        settings_draft.hour12 = row;
        settings_preview_clock();
    } else if (settings_popup == POP_DATEFORMAT) {
        settings_draft.dateformat = row;
        settings_preview_clock();
    } else if (settings_popup == POP_TIMEZONE) {
        settings_draft.timezone = row;
    } else if (settings_popup == POP_FOLDERVIEW) {
        settings_draft.folderview = row;
    } else {
        settings_screen_pop_choose(settings_popup, row);
    }
    pop_close(w);
}

static void
open_pop(UiWindow *w, int which, int opening_press)
{
    UiState *ui;
    UiBox box;

    settings_popup = which;
    g_pop_rows = pop_rect(w, &box);
    if (g_pop_rows < 1) {
        settings_popup = POP_NONE;
        plat_beep();
        return;
    }
    g_pop_top = 0;
    g_pop_hilite = which == POP_TIMEZONE && !opening_press ? pop_selected() : -1;
    ui_choice_popup_reveal(pop_selected(), g_pop_rows, &g_pop_top);
    g_pop_arm = g_pop_skip = opening_press;
    settings_hit = HIT_NONE;
    settings_over = 0;
    w->pop_x = box.x;
    w->pop_y = box.y;
    w->pop_w = box.w;
    w->pop_h = box.h;
    w->pop_open = 1;
    w->draw_popup = draw_pop;
    ui_popup_invalidate(w);
    if (opening_press) {
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = settings_window_index(w);
    }
    settings_invalidate(w);
}

static int
pop_key(UiWindow *w, long k)
{
    int n, row;

    g_pop_arm = 0;
    g_pop_skip = 0;
    n = pop_count();
    row = g_pop_hilite;
    if (k == UI_KEY_ESCAPE || k == 27) {
        pop_close(w);
    } else if (k == UI_KEY_RETURN || k == '\n' || k == '\r') {
        if (row >= 0) {
            pop_choose(w, row);
        }
    } else {
        if (k == UI_KEY_PAGE_UP || k == UI_KEY_PAGE_DOWN) {
            if (row < 0) {
                row = g_pop_top;
            }
            row += k == UI_KEY_PAGE_UP ? 1 - g_pop_rows : g_pop_rows - 1;
            if (row < 0) {
                row = 0;
            } else if (row >= n) {
                row = n - 1;
            }

        } else {
            ui_choice_navigate(k, n, &row);
        }
        if (row != g_pop_hilite) {
            g_pop_hilite = row;
            ui_choice_popup_reveal(row, g_pop_rows, &g_pop_top);
            ui_popup_invalidate(w);
        }
    }
    return 1;
}

static void
settings_pop_dismiss(UiWindow *w)
{
    pop_close(w);
}

static void
select_page(UiWindow *w, int page)
{
    int previous;

    previous = g_page;
    if (page != PAGE_NETWORK) {
        settings_network_release();
    }
    g_page = page;
    if (page == PAGE_APPLICATIONS && previous != page) {
        settings_applications_refresh();
    }
    page_reveal(w);
    settings_keyboard_preview(w, g_page == PAGE_KEYBOARD && g_focus == HIT_KEYTEST);
    if (page == PAGE_NETWORK && previous != page) {
        settings_network_refresh(w);
    } else {
        settings_invalidate(w);
    }
}

static void
on_press(UiWindow *w, int mx, int my, long t, int shift)
{
    UiState *ui;
    SetLay L;
    int idx, hit, row, pop;

    if (settings_popup == POP_NONE && g_page == PAGE_APPLICATIONS
        && settings_applications_scroll_press(w, mx, my))
        return;
    if (settings_popup == POP_NONE && scroll_press(w, mx, my)) return;
    hit = hit_test(w, mx, my, &idx);
    if (hit == HIT_PAGES && settings_popup == POP_NONE) {
        if (g_focus == HIT_SAVERMIN) {
            settings_minutes_edit(settings_draft.savermin, 0);
        }
        pop_close(w);
        g_focus = HIT_PAGES;
        settings_hit = HIT_NONE;
        select_page(w, idx);
        return;
    }
    if (settings_popup != POP_NONE) {
        row = pop_row_at(w, mx, my);
        if (ui_choice_popup_scroll(row, pop_count(), g_pop_rows, &g_pop_top)) {
            g_pop_hilite = -1;
            ui_popup_invalidate(w);
            return;
        }
        if (row >= 0) {
            g_pop_hilite = row;
            g_pop_arm = 1;
            g_pop_skip = 0;
            settings_hit = HIT_NONE;
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = settings_window_index(w);
            ui_popup_invalidate(w);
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
        settings_minutes_edit(settings_draft.savermin, 0);
    }
    if (hit != HIT_SAMPLE) {
        g_focus = hit;
    }
    settings_keyboard_preview(w, g_page == PAGE_KEYBOARD && g_focus == HIT_KEYTEST);
    if (hit == HIT_KEYTEST) {
        settings_layout(w, &L);
        settings_keyboard_press(&L, mx, my, t, shift);
    }
    pop = pop_for_hit(hit);
    if (pop != POP_NONE) {
        open_pop(w, pop, 1);
        return;
    }

    settings_hit = hit;
    settings_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = settings_window_index(w);

    if (hit == HIT_COLOR) {
        settings_draft.color = idx;
    } else if (hit == HIT_PAT) {
        settings_draft.pattern = idx;
    } else if (hit == HIT_SAVERMIN) {
        settings_layout(w, &L);
        settings_minutes_press(&L, idx, mx, my, t, shift);
    } else if (hit == HIT_SPEED || hit == HIT_DBL) {
        settings_layout(w, &L);
        settings_mouse_slider(&L, hit, mx);
    } else if ((hit >= HIT_DELAY && hit <= HIT_BLINK) || hit == HIT_MENUBLINK) {
        settings_layout(w, &L);
        key_slider_mouse(&L, hit, mx);
        settings_keyboard_preview(w, g_page == PAGE_KEYBOARD && g_focus == HIT_KEYTEST);
    } else if (hit == HIT_SAMPLE) {
        settings_mouse_sample(mx, my, t);
    }
    if (settings_applications_row_press(w, hit, idx, t)) return;
    settings_invalidate(w);
}

static void
on_move(UiWindow *w, int mx, int my)
{
    SetLay L;
    int idx, hit, row;

    if (settings_applications_scroll_active()) {
        settings_applications_scroll_move(w, mx, my);
        return;
    }
    if (settings_hit == HIT_BAR) {
        scroll_move(w, mx, my);
        return;
    }
    if (settings_popup != POP_NONE) {
        settings_layout(w, &L);
        row = pop_row_at(w, mx, my);
        if (g_pop_skip
            && (row == g_pop_top || settings_hit_popup(&L, mx, my, settings_popup))) {
            row = -1;
        }
        if (row < 0) {
            row = -1;
        }
        if (row != g_pop_hilite) {
            g_pop_hilite = row;
            ui_popup_invalidate(w);
        }
        return;
    }
    if ((settings_hit >= HIT_DELAY && settings_hit <= HIT_BLINK)
        || settings_hit == HIT_MENUBLINK) {
        settings_layout(w, &L);
        key_slider_mouse(&L, settings_hit, mx);
        settings_keyboard_preview(w, g_page == PAGE_KEYBOARD && g_focus == HIT_KEYTEST);
        return;
    }
    if (settings_hit == HIT_SAVERMIN) {
        settings_layout(w, &L);
        if (settings_minutes_move(w, &L, mx)) return;
    }
    if (settings_hit == HIT_KEYTEST) {
        settings_layout(w, &L);
        settings_keyboard_move(w, &L, mx);
        return;
    }
    if (settings_hit == HIT_SPEED || settings_hit == HIT_DBL) {
        settings_layout(w, &L);
        settings_mouse_slider(&L, settings_hit, mx);
        settings_invalidate(w);
        return;
    }
    if (settings_hit == HIT_REFRESH || settings_hit == HIT_CLEAR_VIEWS
        || settings_hit == HIT_PIN_UP || settings_hit == HIT_PIN_DOWN
        || settings_hit == HIT_PIN_ADD || settings_hit == HIT_PIN_REMOVE
        || settings_hit == HIT_OPEN_APPS || settings_hit == HIT_DEFAULTS
        || settings_hit == HIT_CANCEL || settings_hit == HIT_APPLY
        || settings_hit == HIT_OK || settings_hit == HIT_SAVER
        || settings_hit == HIT_SECONDS || settings_hit == HIT_DRAG
        || settings_hit == HIT_REMEMBER || settings_hit == HIT_SCROLL
        || settings_hit == HIT_SWAP_BUTTONS || settings_hit == HIT_WHEEL
        || settings_hit == HIT_DARK) {
        hit = hit_test(w, mx, my, &idx);
        settings_over = (hit == settings_hit);
        settings_invalidate(w);
    }
}

static void
on_release(UiWindow *w, int mx, int my)
{
    SetLay L;
    int idx, hit, which, row, on_btn;

    if (settings_applications_scroll_active()) {
        settings_applications_scroll_release(w);
        return;
    }
    if (settings_hit == HIT_BAR) {
        if (g_scroll_part == 3) {
            scroll_active_to(w, g_scroll_pending);
        }
        settings_hit = HIT_NONE;
        g_scroll_part = settings_over = 0;
        settings_invalidate(w);
        return;
    }
    if (settings_popup != POP_NONE && g_pop_arm) {
        settings_layout(w, &L);
        row = pop_row_at(w, mx, my);
        on_btn = settings_hit_popup(&L, mx, my, settings_popup);
        g_pop_arm = 0;
        row = ui_choice_release(row < 0 ? row : row - g_pop_top, g_pop_skip, on_btn);
        g_pop_skip = 0;
        if (row >= 0) {
            pop_choose(w, row + g_pop_top);
        } else if (row != UI_CHOICE_KEEP) {
            pop_close(w);
        }
        settings_hit = HIT_NONE;
        settings_over = 0;
        settings_invalidate(w);
        return;
    }

    which = settings_hit;
    settings_hit = HIT_NONE;
    settings_over = 0;
    hit = hit_test(w, mx, my, &idx);
    settings_invalidate(w);
    if (hit != which || which == HIT_PIN_LIST || which == HIT_ASSOC) {
        return;
    }
    if (which == g_focus) {
        focus_activate(w);
    }
}

static void
focus_move(int dir)
{
    const int *chain;
    int n;

    chain = pages[g_page]->focus_chain;
    n = pages[g_page]->focus_count;
    if (g_focus == HIT_SAVERMIN) {
        settings_minutes_edit(settings_draft.savermin, 0);
    }
    g_focus = ui_focus_next(chain, n, g_focus, dir);
    if (g_focus == HIT_SAVERMIN) {
        settings_minutes_edit(settings_draft.savermin, 1);
    }
    ui_keyboard_activity();
    settings_invalidate(NULL);
}

static void
focus_activate(UiWindow *w)
{
    int pop;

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
    pop = pop_for_hit(g_focus);
    if (pop != POP_NONE) {
        open_pop(w, pop, 0);
        return;
    }
    if (pages[g_page]->activate != NULL) {
        pages[g_page]->activate(w, g_focus);
    }
}

static int
key_is_tab(long k)
{
    return k == '\t' || k == UI_KEY_TAB;
}

/* The test field owns editing shortcuts while it has the ring. */
static const UiTextField *
settings_edit_field(const UiWindow *w)
{
    (void)w;
    if (settings_popup != POP_NONE) return NULL;
    if (g_page == PAGE_SCREEN && g_focus == HIT_SAVERMIN)
        return settings_minutes_field();
    if (g_page == PAGE_KEYBOARD && g_focus == HIT_KEYTEST)
        return settings_keyboard_field();
    return NULL;
}

static int
settings_capture_key(UiWindow *w, const UiInputEvent *ev)
{
    long k;

    (void)w;
    k = ev->key;
    if (settings_popup != POP_NONE) return pop_key(w, k);
    if (k == UI_KEY_ESCAPE || k == 27 || key_is_tab(k) || k == UI_KEY_BACK_TAB
        || k == UI_KEY_PAGE_UP || k == UI_KEY_PAGE_DOWN
        || (ev->modifiers & UI_MOD_ALT) != 0) {
        return 0;
    }
    if (g_page == PAGE_SCREEN && g_focus == HIT_SAVERMIN) {
        return settings_minutes_key(w, ev);
    }
    return g_page == PAGE_KEYBOARD && g_focus == HIT_KEYTEST
           && settings_keyboard_test_key(w, ev);
}

static void
settings_key(UiWindow *w, const UiInputEvent *ev)
{
    long k;
    int v;

    k = ev->key;
    if (settings_popup != POP_NONE) {
        pop_key(w, k);
        return;
    }
    if (k == UI_KEY_ESCAPE || k == 27) {
        close_settings(w);
        return;
    }
    if (k == UI_KEY_PAGE_UP || k == UI_KEY_PAGE_DOWN) {
        SetLay L;
        settings_layout(w, &L);
        if (g_focus == HIT_PAGES) {
            page_scroll_to(w, g_page_scroll
                                  + (k == UI_KEY_PAGE_UP ? -1 : 1) * SET_PAGE_ROW * 3);
        } else {
            scroll_to(w,
                      g_scroll[g_page] + (k == UI_KEY_PAGE_UP ? -1 : 1) * (L.vh - 16));
        }
        return;
    }
    if (settings_capture_key(w, ev)) {
        return;
    }
    if (g_focus == HIT_PAGES && (k == UI_KEY_UP || k == UI_KEY_DOWN)) {
        select_page(w, (g_page + (k == UI_KEY_UP ? PAGE_COUNT - 1 : 1)) % PAGE_COUNT);
        return;
    }
    if ((g_focus >= HIT_DELAY && g_focus <= HIT_BLINK) || g_focus == HIT_MENUBLINK) {
        if (settings_key_slider_key(g_focus, k)) return;
    }
    if (settings_applications_key(w, g_focus, k)) return;
    if (k == UI_KEY_RETURN || k == '\n' || k == '\r' || k == ' ') {
        focus_activate(w);
        return;
    }
    v = ui_input_tab_direction(ev);
    if (v != 0) {
        focus_move(v);
        return;
    }
    /* Sliders and swatch rows own Left and Right. Up and Down leave. */
    if (settings_mouse_key(g_focus, k) || settings_general_key(w, g_focus, k)) return;
    if (k == UI_KEY_RIGHT || k == UI_KEY_DOWN) {
        focus_move(1);
        return;
    }
    if (k == UI_KEY_LEFT || k == UI_KEY_UP) {
        focus_move(-1);
    }
}

/* The shared handler calls this. A second path here would move the pane twice. */
static int
settings_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    SetLay L;

    (void)dx;
    if (dy == 0) return 1;
    if (settings_popup != POP_NONE) {
        if (ui_in_rect(mx, my, w->pop_x, w->pop_y, w->pop_w, w->pop_h)) {
            g_pop_top = ui_wheel_rows(g_pop_top, pop_count(), g_pop_rows, dy, 1);
            g_pop_hilite = pop_row_at(w, mx, my);
            if (g_pop_hilite < 0) g_pop_hilite = -1;
            ui_popup_invalidate(w);
        }
        return 1;
    }
    settings_layout(w, &L);
    if (g_page == PAGE_APPLICATIONS && settings_applications_wheel(&L, mx, my, dy)) {
        return 1;
    }
    if (ui_in_rect(mx, my, L.icon_x, L.icon_y, SET_ICON_W, L.icon_h)) {
        page_scroll_to(w, g_page_scroll + dy * SET_PAGE_ROW);
    } else if (ui_in_rect(mx, my, L.gx, L.vy, L.gw + 8 + UI_SCROLL_W, L.vh)) {
        scroll_to(w, g_scroll[g_page] + dy * 48);
    }
    return 1;
}

static int
settings_event(UiWindow *w, const UiInputEvent *ev)
{
    if (ev->type == UI_INPUT_KEY) {
        settings_key(w, ev);
        if (w->in_use && ev->key != UI_KEY_PAGE_UP && ev->key != UI_KEY_PAGE_DOWN) {
            reveal_focus(w);
        }
        if (w->in_use) {
            settings_keyboard_preview(w, g_page == PAGE_KEYBOARD
                                             && g_focus == HIT_KEYTEST);
        }
        ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
        return 1;
    }
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
        on_press(w, (int)ev->x, (int)ev->y, ev->time,
                 (ev->modifiers & UI_MOD_SHIFT) != 0);
        return 1;
    }
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
        on_release(w, (int)ev->x, (int)ev->y);
        return 1;
    }
    if (ev->type == UI_INPUT_MOTION) {
        on_move(w, (int)ev->x, (int)ev->y);
        return 1;
    }
    return 0;
}

static int
settings_close(UiWindow *w)
{
    settings_network_release();
    settings_remember = session_enabled();
    settings_hit = HIT_NONE;
    settings_over = 0;
    settings_applications_cancel_scroll();
    pop_close(w);
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
    settings_restore_clock();
    settings_restore_drag();
    settings_restore_scroll();
    settings_restore_wheel();
    settings_restore_dark();
    return 1;
}

static void
close_settings(UiWindow *w)
{
    ui_close_window(settings_window_index(w));
}

static int
find_settings(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].close_query == settings_close) {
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
    idx =
        app_window_create(UI_WK_DIALOG, "Settings", x, y, UI_SETTINGS_W, UI_SETTINGS_H);
    if (idx < 0) {
        return;
    }
    APP_ALLOC_BIND(0);
    APP_ALLOC_PREPARE_RESIDENT();
    APP_ALLOC_BIND_RESIDENT(idx, "Settings");
    finder_modes_scan();
    load_draft_from_live();
    w = &ui_get()->windows[idx];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = UI_SETTINGS_W;
    w->min_h = UI_SETTINGS_H;
    w->context_tag = HELP_SETTINGS;
    w->draw_content = draw_settings;
    ui_window_set_input(w, settings_event);
    w->on_wheel = settings_wheel;
    ui_window_set_key_input(w, settings_capture_key);
    w->edit_field = settings_edit_field;
    w->ibeam_at = settings_ibeam;
    w->close_query = settings_close;
    w->pop_open = 0;
    w->pop_dismiss = settings_pop_dismiss;
    settings_invalidate(w);
}
