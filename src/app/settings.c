#include <stdio.h>
#include <string.h>

#include <mgrx.h>
#include <mgrxkeys.h>

#include "app/app.h"
#include "app/prefs.h"
#include "ui/finderui.h"

/* Content layout, y relative to the content origin. */
#define SET_PAD        12
#define SET_RES_Y      26
#define SET_BPP_Y      48
#define SET_SPEED_Y    92
#define SET_DBL_Y      116
#define SET_TEST_Y     140
#define SET_COLOR_Y    192
#define SET_PAT_Y      214
#define SET_PREVIEW_Y  238
#define SET_RES_W      156
#define SET_BPP_W      118
#define SET_ROW_H      18
#define SET_TRACK_X    156
#define SET_TRACK_W    160
#define SET_TEST_W     88
#define SET_TEST_H     22
#define SET_SW         16
#define SET_SW_GAP     4
#define SET_PW         32
#define SET_PH         18
#define SET_PG         6
#define SET_SWATCH_X   72
#define SET_PREVIEW_W  220
#define SET_PREVIEW_H  36
#define SET_SEC_Y      288
#define SET_BOX        12
#define SET_SLIDER_N   8

enum {
    HIT_NONE = 0,
    HIT_RES,
    HIT_BPP,
    HIT_SPEED,
    HIT_DBL,
    HIT_SAMPLE,
    HIT_COLOR,
    HIT_PAT,
    HIT_SECONDS,
    HIT_CANCEL,
    HIT_APPLY,
    HIT_OK
};

static const int k_res_w[3] = {
    FINDER_RES_VGA_W, FINDER_RES_SVGA_W, FINDER_RES_XGA_W
};
static const int k_res_h[3] = {
    FINDER_RES_VGA_H, FINDER_RES_SVGA_H, FINDER_RES_XGA_H
};
static const char *k_res_name[3] = {
    "640 x 480", "800 x 600", "1024 x 768"
};
static const int k_bpp[4] = { 4, 8, 16, 32 };
static const char *k_bpp_name[4] = {
    "16 colors", "256 colors", "16-bit", "32-bit"
};

static FinderPrefs g_draft;
static int g_hit;
static int g_over;
static int g_sample;
static long g_sample_t;
static int g_sample_x;
static int g_sample_y;

static void close_settings(UiWindow *w);
static int commit_draft(void);

static int
win_index(const UiWindow *w)
{
    return (int)(w - ui_get()->windows);
}

static int
bpp_index(int bpp)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (k_bpp[i] == bpp) {
            return i;
        }
    }
    return -1;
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
slider_x(int track_x, int value)
{
    int span;

    if (value < 0) {
        value = 0;
    }
    if (value > SET_SLIDER_N) {
        value = SET_SLIDER_N;
    }
    span = SET_TRACK_W - 11;
    if (span < 1) {
        return track_x;
    }
    return track_x + (value * span) / SET_SLIDER_N;
}

static int
slider_value(int mx, int track_x)
{
    int span, v;

    span = SET_TRACK_W - 11;
    if (span < 1) {
        return 0;
    }
    v = ((mx - track_x - 5) * SET_SLIDER_N + span / 2) / span;
    if (v < 0) {
        v = 0;
    }
    if (v > SET_SLIDER_N) {
        v = SET_SLIDER_N;
    }
    return v;
}

static void
btn_rect(const UiWindow *w, int which, int *x, int *y)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    *y = cy + ch - SET_PAD - UI_DEFAULT_RING - UI_BTN_H;
    *x = cx + cw - SET_PAD - UI_BTN_W
        - (2 - which) * (UI_BTN_W + 12);
}

static void
track_rect(const UiWindow *w, int row_y, int *x, int *y)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cw;
    *x = cx + SET_TRACK_X;
    *y = cy + row_y;
}

static int
hit_test(const UiWindow *w, int mx, int my, int *idx)
{
    int cx, cy, cw, ch, i, x, y, bw, bh;

    *idx = 0;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cw;
    for (i = 0; i < 3; i++) {
        if (ui_in_rect(mx, my, cx + SET_PAD + i * SET_RES_W,
                       cy + SET_RES_Y, SET_RES_W, SET_ROW_H)) {
            *idx = i;
            return HIT_RES;
        }
    }
    for (i = 0; i < 4; i++) {
        if (ui_in_rect(mx, my, cx + SET_PAD + i * SET_BPP_W,
                       cy + SET_BPP_Y, SET_BPP_W, SET_ROW_H)) {
            *idx = i;
            return HIT_BPP;
        }
    }
    track_rect(w, SET_SPEED_Y, &x, &y);
    if (ui_in_rect(mx, my, x, y, SET_TRACK_W, 20)) {
        return HIT_SPEED;
    }
    track_rect(w, SET_DBL_Y, &x, &y);
    if (ui_in_rect(mx, my, x, y, SET_TRACK_W, 20)) {
        return HIT_DBL;
    }
    if (ui_in_rect(mx, my, cx + SET_PAD, cy + SET_TEST_Y, SET_TEST_W, SET_TEST_H)) {
        return HIT_SAMPLE;
    }
    for (i = 0; i < 16; i++) {
        x = cx + SET_SWATCH_X + i * (SET_SW + SET_SW_GAP);
        y = cy + SET_COLOR_Y;
        if (ui_in_rect(mx, my, x, y, SET_SW, SET_SW)) {
            *idx = i;
            return HIT_COLOR;
        }
    }
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        x = cx + SET_SWATCH_X + i * (SET_PW + SET_PG);
        y = cy + SET_PAT_Y;
        if (ui_in_rect(mx, my, x, y, SET_PW, SET_PH)) {
            *idx = i;
            return HIT_PAT;
        }
    }
    {
        int lw;
        lw = ui_text_width("Show seconds");
        if (ui_in_rect(mx, my, cx + SET_PAD, cy + SET_SEC_Y,
                       SET_BOX + 8 + lw, 16)) {
            return HIT_SECONDS;
        }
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

static void
draw_radio(int x, int y, const char *label, int on)
{
    int cy;

    cy = y + 8;
    GrCircle(x + 7, cy, 6, GrBlack());
    if (on) {
        GrFilledCircle(x + 7, cy, 3, GrBlack());
    }
    ui_text_font(&GrFont_PC8x8, x + 18, y + 4, label, GrBlack(), GrWhite());
}

static void
draw_check(int x, int y, int on)
{
    ui_fill_white(x, y, x + SET_BOX - 1, y + SET_BOX - 1);
    GrBox(x, y, x + SET_BOX - 1, y + SET_BOX - 1, GrBlack());
    if (on) {
        GrLine(x + 2, y + 2, x + SET_BOX - 3, y + SET_BOX - 3, GrBlack());
        GrLine(x + SET_BOX - 3, y + 2, x + 2, y + SET_BOX - 3, GrBlack());
    }
}

static void
draw_slider(int x, int y, int value)
{
    int tx;

    GrLine(x, y + 10, x + SET_TRACK_W - 1, y + 10, GrBlack());
    tx = slider_x(x, value);
    ui_fill_white(tx, y + 2, tx + 10, y + 17);
    GrBox(tx, y + 2, tx + 10, y + 17, GrBlack());
}

static void
draw_swatch(int x, int y, int w, int h, int color, int pat, int selected)
{
    if (selected) {
        GrBox(x - 2, y - 2, x + w + 1, y + h + 1, GrBlack());
    }
    if (pat < 0) {
        GrFilledBox(x + 1, y + 1, x + w - 2, y + h - 2, icons_ega(color));
    } else {
        patterns_preview(x + 1, y + 1, x + w - 2, y + h - 2, color, pat);
    }
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
}

static void
draw_settings(UiWindow *w)
{
    int cx, cy, cw, ch, i, x, y, on, bx, by;
    char ms[16];
    const char *result;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_text(cx + SET_PAD, cy + 6, "Screen", GrBlack(), GrWhite());
    for (i = 0; i < 3; i++) {
        on = (g_draft.width == k_res_w[i] && g_draft.height == k_res_h[i]);
        draw_radio(cx + SET_PAD + i * SET_RES_W, cy + SET_RES_Y,
                   k_res_name[i], on);
    }
    for (i = 0; i < 4; i++) {
        on = (g_draft.bpp == k_bpp[i]);
        draw_radio(cx + SET_PAD + i * SET_BPP_W, cy + SET_BPP_Y,
                   k_bpp_name[i], on);
    }

    ui_text(cx + SET_PAD, cy + 72, "Mouse", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, cx + SET_PAD, cy + SET_SPEED_Y + 4,
                 "Speed", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, cx + 112, cy + SET_SPEED_Y + 4,
                 "Slow", GrBlack(), GrWhite());
    draw_slider(cx + SET_TRACK_X, cy + SET_SPEED_Y, g_draft.mouse);
    ui_text_font(&GrFont_PC8x8, cx + SET_TRACK_X + SET_TRACK_W + 8,
                 cy + SET_SPEED_Y + 4, "Fast", GrBlack(), GrWhite());

    ui_text_font(&GrFont_PC8x8, cx + SET_PAD, cy + SET_DBL_Y + 4,
                 "Double-click", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, cx + 112, cy + SET_DBL_Y + 4,
                 "Slow", GrBlack(), GrWhite());
    draw_slider(cx + SET_TRACK_X, cy + SET_DBL_Y, dbl_index(g_draft.dblclick_ms));
    ui_text_font(&GrFont_PC8x8, cx + SET_TRACK_X + SET_TRACK_W + 8,
                 cy + SET_DBL_Y + 4, "Fast", GrBlack(), GrWhite());
    sprintf(ms, "%d ms", g_draft.dblclick_ms);
    ui_text_font(&GrFont_PC8x8, cx + SET_TRACK_X + SET_TRACK_W + 44,
                 cy + SET_DBL_Y + 4, ms, GrBlack(), GrWhite());

    x = cx + SET_PAD;
    y = cy + SET_TEST_Y;
    if (g_sample == 2) {
        ui_fill_black(x, y, x + SET_TEST_W - 1, y + SET_TEST_H - 1);
        ui_text_font(&GrFont_PC8x8, x + 28, y + 7, "Test", GrWhite(), GrBlack());
        result = "Double-click";
    } else {
        ui_fill_white(x, y, x + SET_TEST_W - 1, y + SET_TEST_H - 1);
        GrBox(x, y, x + SET_TEST_W - 1, y + SET_TEST_H - 1, GrBlack());
        ui_text_font(&GrFont_PC8x8, x + 28, y + 7, "Test", GrBlack(), GrWhite());
        result = (g_sample == 1) ? "Click" : "Click twice";
    }
    ui_text_font(&GrFont_PC8x8, x + SET_TEST_W + 10, y + 7, result,
                 GrBlack(), GrWhite());

    ui_text(cx + SET_PAD, cy + 172, "Desktop", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, cx + SET_PAD, cy + SET_COLOR_Y + 4,
                 "Color", GrBlack(), GrWhite());
    for (i = 0; i < 16; i++) {
        draw_swatch(cx + SET_SWATCH_X + i * (SET_SW + SET_SW_GAP),
                    cy + SET_COLOR_Y, SET_SW, SET_SW,
                    i, -1, i == g_draft.color);
    }
    ui_text_font(&GrFont_PC8x8, cx + SET_PAD, cy + SET_PAT_Y + 4,
                 "Pattern", GrBlack(), GrWhite());
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        draw_swatch(cx + SET_SWATCH_X + i * (SET_PW + SET_PG),
                    cy + SET_PAT_Y, SET_PW, SET_PH,
                    g_draft.color, i, i == g_draft.pattern);
    }
    ui_text_font(&GrFont_PC8x8, cx + SET_PAD, cy + SET_PREVIEW_Y + 14,
                 "Preview", GrBlack(), GrWhite());
    x = cx + SET_SWATCH_X;
    y = cy + SET_PREVIEW_Y;
    patterns_preview(x, y, x + SET_PREVIEW_W - 1, y + SET_PREVIEW_H - 1,
                     g_draft.color, g_draft.pattern);
    GrBox(x, y, x + SET_PREVIEW_W - 1, y + SET_PREVIEW_H - 1, GrBlack());

    draw_check(cx + SET_PAD, cy + SET_SEC_Y + 1, g_draft.seconds);
    ui_text(cx + SET_PAD + SET_BOX + 8, cy + SET_SEC_Y,
            "Show seconds", GrBlack(), GrWhite());

    btn_rect(w, 0, &bx, &by);
    GrLine(cx, by - 8, cx + cw - 1, by - 8, GrBlack());
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "OK",
                   g_hit == HIT_OK && g_over, 1);
    btn_rect(w, 1, &bx, &by);
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "Cancel",
                   g_hit == HIT_CANCEL && g_over, 0);
    btn_rect(w, 2, &bx, &by);
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "Apply",
                   g_hit == HIT_APPLY && g_over, 0);
}

static void
clock_from_draft(void)
{
    ui_clock_set_seconds(g_draft.seconds);
}

static void
clock_from_saved(void)
{
    FinderPrefs live;

    prefs_get(&live);
    ui_clock_set_seconds(live.seconds);
}

static void
load_draft_from_live(void)
{
    int bpp;

    prefs_get(&g_draft);
    g_draft.width = GrScreenX();
    g_draft.height = GrScreenY();
    bpp = finder_screen_bpp();
    if (bpp_index(bpp) >= 0) {
        g_draft.bpp = bpp;
    }
    g_sample = 0;
    g_sample_t = 0;
    g_hit = HIT_NONE;
    g_over = 0;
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
    int want, ok, bpp;

    prefs_get(&cur);
    next = g_draft;
    prefs_sanitize(&next);
    cur.mouse = next.mouse;
    cur.dblclick_ms = next.dblclick_ms;
    cur.color = next.color;
    cur.pattern = next.pattern;
    cur.seconds = next.seconds;

    want = (GrScreenX() != next.width || GrScreenY() != next.height
            || finder_screen_bpp() != next.bpp);
    ok = 1;
    if (want) {
        /* Keep the new mouse and desktop if the mode switch fails. */
        prefs_set(&cur);
        prefs_apply();
        ok = app_set_video(next.width, next.height, next.bpp);
    }
    if (ok == 1) {
        cur.width = next.width;
        cur.height = next.height;
        cur.bpp = next.bpp;
    } else {
        cur.width = GrScreenX();
        cur.height = GrScreenY();
        bpp = finder_screen_bpp();
        if (bpp_index(bpp) >= 0) {
            cur.bpp = bpp;
        }
    }
    prefs_set(&cur);
    prefs_apply();
    if (ok != 1) {
        prefs_get(&g_draft);
        ui_mark_dirty();
        if (ok < 0) {
            ui_alert("Not enough memory for that screen mode.");
        } else {
            ui_alert("Cannot set that screen mode.");
        }
    }
    if (prefs_save() != 0) {
        ui_alert("Cannot save Finder settings.");
    }
    prefs_get(&g_draft);
    ui_mark_dirty();
    return ok == 1;
}

static void
on_press(UiWindow *w, int mx, int my, long t)
{
    UiState *ui;
    int idx, hit, v, tx, ty;

    hit = hit_test(w, mx, my, &idx);
    if (hit == HIT_NONE) {
        return;
    }
    g_hit = hit;
    g_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);

    if (hit == HIT_RES && idx >= 0 && idx < 3) {
        g_draft.width = k_res_w[idx];
        g_draft.height = k_res_h[idx];
    } else if (hit == HIT_BPP && idx >= 0 && idx < 4) {
        g_draft.bpp = k_bpp[idx];
    } else if (hit == HIT_COLOR) {
        g_draft.color = idx;
    } else if (hit == HIT_PAT) {
        g_draft.pattern = idx;
    } else if (hit == HIT_SECONDS) {
        g_draft.seconds = g_draft.seconds ? 0 : 1;
        clock_from_draft();
    } else if (hit == HIT_SPEED || hit == HIT_DBL) {
        track_rect(w, hit == HIT_SPEED ? SET_SPEED_Y : SET_DBL_Y, &tx, &ty);
        (void)ty;
        v = slider_value(mx, tx);
        if (hit == HIT_SPEED) {
            g_draft.mouse = v;
        } else {
            g_draft.dblclick_ms = dbl_ms(v);
        }
    } else if (hit == HIT_SAMPLE) {
        sample_click(mx, my, t);
    }
    ui_mark_dirty();
}

static void
on_move(UiWindow *w, int mx, int my)
{
    int idx, hit, v, tx, ty;

    if (g_hit == HIT_SPEED || g_hit == HIT_DBL) {
        track_rect(w, g_hit == HIT_SPEED ? SET_SPEED_Y : SET_DBL_Y, &tx, &ty);
        (void)ty;
        v = slider_value(mx, tx);
        if (g_hit == HIT_SPEED) {
            g_draft.mouse = v;
        } else {
            g_draft.dblclick_ms = dbl_ms(v);
        }
        ui_mark_dirty();
        return;
    }
    if (g_hit == HIT_CANCEL || g_hit == HIT_APPLY || g_hit == HIT_OK) {
        hit = hit_test(w, mx, my, &idx);
        g_over = (hit == g_hit);
        ui_mark_dirty();
    }
}

static void
on_release(UiWindow *w, int mx, int my)
{
    int idx, hit, which;

    which = g_hit;
    g_hit = HIT_NONE;
    g_over = 0;
    hit = hit_test(w, mx, my, &idx);
    ui_mark_dirty();
    if (hit != which) {
        return;
    }
    if (which == HIT_OK) {
        if (commit_draft()) {
            close_settings(w);
        }
    } else if (which == HIT_APPLY) {
        commit_draft();
    } else if (which == HIT_CANCEL) {
        close_settings(w);
    }
}

static int
settings_event(UiWindow *w, GrEvent *ev)
{
    if (ev->type == GREV_KEY) {
        if (ev->p1 == GrKey_Escape || ev->p1 == 27) {
            close_settings(w);
            return 1;
        }
        if (ev->p1 == GrKey_Return) {
            if (commit_draft()) {
                close_settings(w);
            }
            return 1;
        }
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        on_press(w, (int)ev->p2, (int)ev->p3, ev->time);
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
    (void)w;
    g_hit = HIT_NONE;
    g_over = 0;
    clock_from_saved();
    return 1;
}

static void
close_settings(UiWindow *w)
{
    g_hit = HIT_NONE;
    g_over = 0;
    clock_from_saved();
    ui_window_destroy(win_index(w));
}

static int
find_settings(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use
            && strcmp(ui->windows[i].title, "Finder Settings") == 0) {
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
    idx = ui_window_create(UI_WK_DIALOG, "Finder Settings",
                           x, y, UI_SETTINGS_W, UI_SETTINGS_H);
    if (idx < 0) {
        return;
    }
    load_draft_from_live();
    w = &ui_get()->windows[idx];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = UI_SETTINGS_W;
    w->min_h = UI_SETTINGS_H;
    w->draw_content = draw_settings;
    w->event_content = settings_event;
    w->close_query = settings_close;
    ui_mark_dirty();
}
