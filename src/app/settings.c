#include <stdio.h>
#include <string.h>

#include <mgrx.h>
#include <mgrxkeys.h>

#include "app/app.h"
#include "app/prefs.h"
#include "platform/plat.h"
#include "ui/finderui.h"

/* Four framed groups, titles on the top edge like File attributes.
 * Screen: resolution and color pulldowns (the Open/Save folder button).
 * Mouse: sliders, with a square double-click test beside them.
 * Desktop: swatches, a square preview with a menu-bar strip, Show seconds.
 * Performance: Show window while dragging, and Show contents while scrolling.
 * Tab walks those controls. The Test square is mouse only.
 * The ring starts on OK.
 */
#define SET_MARGIN   8
#define SET_GAP      8
#define SET_IN       12
#define SET_SCREEN_H 48
#define SET_MOUSE_H  88
#define SET_DESK_H   128
#define SET_PERF_H   64
#define SET_LBL      104
#define SET_POP_W    144
#define SET_POP_ROW  16
#define SET_TRACK_W  120
#define SET_TEST     44
#define SET_PREV     64
#define SET_BAR      7
#define SET_SW       16
#define SET_SW_GAP   3
#define SET_PW       28
#define SET_PH       16
#define SET_PG       4
#define SET_BOX      12
#define SET_SLIDER_N 8
#define SET_SWATCH   68
#define SET_DRAG_LBL   "Show window while dragging"
#define SET_SCROLL_LBL "Show contents while scrolling"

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
    HIT_DRAG,
    HIT_SCROLL,
    HIT_CANCEL,
    HIT_APPLY,
    HIT_OK
};

enum {
    POP_NONE = 0,
    POP_RES = 1,
    POP_BPP = 2
};

static FinderPrefs g_draft;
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
/* On-screen order. The buttons run OK, Cancel, Apply from the left. */
static const int k_chain[] = {
    HIT_RES, HIT_BPP, HIT_SPEED, HIT_DBL,
    HIT_COLOR, HIT_PAT, HIT_SECONDS, HIT_DRAG, HIT_SCROLL,
    HIT_OK, HIT_CANCEL, HIT_APPLY
};
#define CHAIN_N ((int)(sizeof(k_chain) / sizeof(k_chain[0])))

typedef struct {
    int cx, cy, cw, ch;
    int gx, gw;
    int screen_y, mouse_y, desk_y, perf_y;
    int res_x, res_y, bpp_x, bpp_y;
    int slow_x, speed_x, speed_y, dbl_y;
    int fast_x, ms_x, test_x, test_y;
    int color_x, color_y, pat_x, pat_y;
    int prev_x, prev_y;
    int sec_x, sec_y;
    int drag_x, drag_y;
    int live_x, live_y;
} SetLay;

static void close_settings(UiWindow *w);
static int commit_draft(void);
static void pop_close(UiWindow *w);
static void apply_size(int row);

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

static int
font8_w(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC8x8, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
set_lay(const UiWindow *w, SetLay *L)
{
    ui_window_content_rect(w, &L->cx, &L->cy, &L->cw, &L->ch);
    L->gx = L->cx + SET_MARGIN;
    L->gw = L->cw - 2 * SET_MARGIN;
    if (L->gw < 80) {
        L->gw = 80;
    }
    L->screen_y = L->cy + SET_MARGIN;
    L->mouse_y = L->screen_y + SET_SCREEN_H + SET_GAP;
    L->desk_y = L->mouse_y + SET_MOUSE_H + SET_GAP;

    /* Resolution and Colors share one row. */
    L->res_y = L->screen_y + 14;
    L->bpp_y = L->res_y;
    L->res_x = L->gx + SET_IN + font8_w("Resolution") + 8;
    L->bpp_x = L->res_x + SET_POP_W + 16 + font8_w("Colors") + 8;
    if (L->bpp_x + SET_POP_W > L->gx + L->gw - SET_IN) {
        L->bpp_x = L->gx + L->gw - SET_IN - SET_POP_W;
    }

    L->slow_x = L->gx + SET_IN + SET_LBL;
    L->speed_x = L->slow_x + 40;
    L->speed_y = L->mouse_y + 16;
    L->dbl_y = L->mouse_y + 40;
    L->fast_x = L->speed_x + SET_TRACK_W + 8;
    L->ms_x = L->fast_x + 40;
    L->test_x = L->ms_x + 64;
    L->test_y = L->mouse_y + 14;
    if (L->test_x + SET_TEST > L->gx + L->gw - SET_IN) {
        L->test_x = L->gx + L->gw - SET_IN - SET_TEST;
    }

    L->color_x = L->gx + SET_IN + SET_SWATCH;
    L->color_y = L->desk_y + 18;
    L->pat_x = L->color_x;
    L->pat_y = L->desk_y + 44;
    L->prev_x = L->gx + L->gw - SET_IN - SET_PREV;
    L->prev_y = L->desk_y + 28;
    L->sec_x = L->gx + SET_IN;
    L->sec_y = L->desk_y + SET_DESK_H - 26;
    if (L->sec_y < L->prev_y + SET_PREV + 6) {
        L->sec_y = L->prev_y + SET_PREV + 6;
    }
    L->perf_y = L->desk_y + SET_DESK_H + SET_GAP;
    L->drag_x = L->gx + SET_IN;
    L->drag_y = L->perf_y + 16;
    L->live_x = L->drag_x;
    L->live_y = L->drag_y + 22;
}

static void
btn_rect(const UiWindow *w, int which, int *x, int *y)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    *y = cy + ch - SET_IN - UI_DEFAULT_RING - UI_BTN_H;
    *x = cx + cw - SET_IN - UI_BTN_W
        - (2 - which) * (UI_BTN_W + 12);
}

static int
hit_pop_btn(const SetLay *L, int mx, int my, int which)
{
    int x, y;

    if (which == POP_BPP) {
        x = L->bpp_x;
        y = L->bpp_y;
    } else {
        x = L->res_x;
        y = L->res_y;
    }
    return ui_in_rect(mx, my, x, y, SET_POP_W, UI_BTN_H);
}

static int
pop_count(void)
{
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
    if (g_pop == POP_BPP) {
        *x = L.bpp_x;
        *y = L.bpp_y;
    } else {
        *x = L.res_x;
        *y = L.res_y;
    }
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
    int x, y, pw, ph, row, n;

    n = pop_count();
    if (n < 1) {
        return -1;
    }
    pop_rect(w, &x, &y, &pw, &ph);
    if (!ui_in_rect(mx, my, x, y, pw, ph)) {
        return -1;
    }
    row = (my - (y + 1)) / SET_POP_ROW;
    if (row < 0 || row >= n) {
        return -1;
    }
    return row;
}

static int
hit_test(const UiWindow *w, int mx, int my, int *idx)
{
    SetLay L;
    int i, x, y, bw, bh, lw;

    *idx = 0;
    set_lay(w, &L);
    if (hit_pop_btn(&L, mx, my, POP_RES)) {
        return HIT_RES;
    }
    if (hit_pop_btn(&L, mx, my, POP_BPP)) {
        return HIT_BPP;
    }
    if (ui_in_rect(mx, my, L.speed_x, L.speed_y, SET_TRACK_W, 20)) {
        return HIT_SPEED;
    }
    if (ui_in_rect(mx, my, L.speed_x, L.dbl_y, SET_TRACK_W, 20)) {
        return HIT_DBL;
    }
    if (ui_in_rect(mx, my, L.test_x, L.test_y, SET_TEST, SET_TEST)) {
        return HIT_SAMPLE;
    }
    for (i = 0; i < 16; i++) {
        x = L.color_x + i * (SET_SW + SET_SW_GAP);
        if (ui_in_rect(mx, my, x, L.color_y, SET_SW, SET_SW)) {
            *idx = i;
            return HIT_COLOR;
        }
    }
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        x = L.pat_x + i * (SET_PW + SET_PG);
        if (ui_in_rect(mx, my, x, L.pat_y, SET_PW, SET_PH)) {
            *idx = i;
            return HIT_PAT;
        }
    }
    lw = ui_text_width("Show seconds");
    if (ui_in_rect(mx, my, L.sec_x, L.sec_y, SET_BOX + 8 + lw, 16)) {
        return HIT_SECONDS;
    }
    lw = ui_text_width(SET_DRAG_LBL);
    if (ui_in_rect(mx, my, L.drag_x, L.drag_y, SET_BOX + 8 + lw, 16)) {
        return HIT_DRAG;
    }
    lw = ui_text_width(SET_SCROLL_LBL);
    if (ui_in_rect(mx, my, L.live_x, L.live_y, SET_BOX + 8 + lw, 16)) {
        return HIT_SCROLL;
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
draw_group(int x, int y, int w, int h, const char *title)
{
    int tw, tx;

    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    tw = ui_text_width(title);
    tx = x + 10;
    ui_fill_white(tx - 4, y, tx + tw + 3, y);
    ui_text(tx, y - 7, title, GrBlack(), GrWhite());
}

static void
draw_focus_ring(int x, int y, int w, int h)
{
    GrBox(x - UI_DEFAULT_RING, y - UI_DEFAULT_RING,
          x + w - 1 + UI_DEFAULT_RING, y + h - 1 + UI_DEFAULT_RING, GrBlack());
    GrBox(x - UI_DEFAULT_RING + 1, y - UI_DEFAULT_RING + 1,
          x + w - 1 + UI_DEFAULT_RING - 1, y + h - 1 + UI_DEFAULT_RING - 1,
          GrBlack());
}

/* One pixel outside the selection box. A swatch gap is only 3 px. */
static void
draw_swatch_focus(int x, int y, int w, int h)
{
    GrBox(x - 3, y - 3, x + w + 2, y + h + 2, GrBlack());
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
    tw = font8_w(result);
    ui_text_font(&GrFont_PC8x8,
                 L->test_x + SET_TEST - tw,
                 L->test_y + SET_TEST + 4,
                 result, GrBlack(), GrWhite());
}

/* The row that matches the draft. Custom sizes have no row. */
static int
pop_selected(void)
{
    if (g_pop == POP_RES) {
        return res_index(g_draft.width, g_draft.height);
    }
    if (g_pop == POP_BPP) {
        return bpp_row();
    }
    return -1;
}

static void
draw_pop(const UiWindow *w)
{
    int x, y, pw, ph, i, iy, n, gh, lx, sel;
    GrColor fg, bg;

    n = pop_count();
    if (n < 1) {
        return;
    }
    pop_rect(w, &x, &y, &pw, &ph);
    ui_drop_shadow(x, y, pw, ph);
    ui_fill_white(x, y, x + pw - 1, y + ph - 1);
    GrBox(x, y, x + pw - 1, y + ph - 1, GrBlack());
    /* Same check column as a menu, so the mark does not shift the label. */
    sel = pop_selected();
    gh = ui_check_glyph_h();
    lx = x + 2 + ui_check_glyph_w() + 2;
    for (i = 0; i < n; i++) {
        iy = y + 1 + i * SET_POP_ROW;
        if (i == g_pop_hilite) {
            ui_fill_black(x + 1, iy, x + pw - 2, iy + SET_POP_ROW - 1);
            fg = GrWhite();
            bg = GrBlack();
        } else {
            fg = GrBlack();
            bg = GrWhite();
        }
        ui_text(lx, iy + 1, pop_label(i), fg, bg);
        if (i == sel) {
            ui_draw_check_glyph(x + 2, iy + (SET_POP_ROW - gh) / 2,
                                i == g_pop_hilite);
        }
    }
}

static void
draw_settings(UiWindow *w)
{
    SetLay L;
    int i, sx, bx, by, tw;
    char ms[16];

    set_lay(w, &L);
    draw_group(L.gx, L.screen_y, L.gw, SET_SCREEN_H, "Screen");
    draw_group(L.gx, L.mouse_y, L.gw, SET_MOUSE_H, "Mouse");
    draw_group(L.gx, L.desk_y, L.gw, SET_DESK_H, "Desktop");
    draw_group(L.gx, L.perf_y, L.gw, SET_PERF_H, "Performance");

    ui_text_font(&GrFont_PC8x8, L.gx + SET_IN, L.res_y + 6,
                 "Resolution", GrBlack(), GrWhite());
    if (g_pop != POP_RES) {
        ui_draw_popup(L.res_x, L.res_y, SET_POP_W, UI_BTN_H,
                      res_caption(), 0, g_focus == HIT_RES);
    }
    ui_text_font(&GrFont_PC8x8, L.bpp_x - 8 - font8_w("Colors"), L.bpp_y + 6,
                 "Colors", GrBlack(), GrWhite());
    if (g_pop != POP_BPP) {
        ui_draw_popup(L.bpp_x, L.bpp_y, SET_POP_W, UI_BTN_H,
                      bpp_caption(), 0, g_focus == HIT_BPP);
    }

    ui_text_font(&GrFont_PC8x8, L.gx + SET_IN, L.speed_y + 4,
                 "Speed", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, L.slow_x, L.speed_y + 4,
                 "Slow", GrBlack(), GrWhite());
    draw_slider(L.speed_x, L.speed_y, g_draft.mouse);
    if (g_focus == HIT_SPEED) {
        draw_focus_ring(L.speed_x, L.speed_y, SET_TRACK_W, 20);
    }
    ui_text_font(&GrFont_PC8x8, L.fast_x, L.speed_y + 4,
                 "Fast", GrBlack(), GrWhite());

    ui_text_font(&GrFont_PC8x8, L.gx + SET_IN, L.dbl_y + 4,
                 "Double-click", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, L.slow_x, L.dbl_y + 4,
                 "Slow", GrBlack(), GrWhite());
    draw_slider(L.speed_x, L.dbl_y, dbl_index(g_draft.dblclick_ms));
    if (g_focus == HIT_DBL) {
        draw_focus_ring(L.speed_x, L.dbl_y, SET_TRACK_W, 20);
    }
    ui_text_font(&GrFont_PC8x8, L.fast_x, L.dbl_y + 4,
                 "Fast", GrBlack(), GrWhite());
    sprintf(ms, "%d ms", g_draft.dblclick_ms);
    ui_text_font(&GrFont_PC8x8, L.ms_x, L.dbl_y + 4, ms, GrBlack(), GrWhite());
    draw_test(&L);

    ui_text_font(&GrFont_PC8x8, L.gx + SET_IN, L.color_y + 4,
                 "Color", GrBlack(), GrWhite());
    for (i = 0; i < 16; i++) {
        sx = L.color_x + i * (SET_SW + SET_SW_GAP);
        draw_swatch(sx, L.color_y, SET_SW, SET_SW, i, -1, i == g_draft.color);
        if (g_focus == HIT_COLOR && i == g_draft.color) {
            draw_swatch_focus(sx, L.color_y, SET_SW, SET_SW);
        }
    }
    ui_text_font(&GrFont_PC8x8, L.gx + SET_IN, L.pat_y + 4,
                 "Pattern", GrBlack(), GrWhite());
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        sx = L.pat_x + i * (SET_PW + SET_PG);
        draw_swatch(sx, L.pat_y, SET_PW, SET_PH, g_draft.color, i,
                    i == g_draft.pattern);
        if (g_focus == HIT_PAT && i == g_draft.pattern) {
            draw_swatch_focus(sx, L.pat_y, SET_PW, SET_PH);
        }
    }
    tw = font8_w("Preview");
    ui_text_font(&GrFont_PC8x8, L.prev_x + (SET_PREV - tw) / 2, L.prev_y - 12,
                 "Preview", GrBlack(), GrWhite());
    draw_preview(L.prev_x, L.prev_y);

    draw_check(L.sec_x, L.sec_y + 1, g_draft.seconds);
    if (g_focus == HIT_SECONDS) {
        draw_focus_ring(L.sec_x, L.sec_y + 1, SET_BOX, SET_BOX);
    }
    ui_text(L.sec_x + SET_BOX + 8, L.sec_y, "Show seconds", GrBlack(), GrWhite());
    draw_check(L.drag_x, L.drag_y + 1, g_draft.livedrag);
    if (g_focus == HIT_DRAG) {
        draw_focus_ring(L.drag_x, L.drag_y + 1, SET_BOX, SET_BOX);
    }
    ui_text(L.drag_x + SET_BOX + 8, L.drag_y, SET_DRAG_LBL, GrBlack(), GrWhite());
    draw_check(L.live_x, L.live_y + 1, g_draft.livescroll);
    if (g_focus == HIT_SCROLL) {
        draw_focus_ring(L.live_x, L.live_y + 1, SET_BOX, SET_BOX);
    }
    ui_text(L.live_x + SET_BOX + 8, L.live_y, SET_SCROLL_LBL, GrBlack(), GrWhite());

    btn_rect(w, 0, &bx, &by);
    GrLine(L.cx, by - 8, L.cx + L.cw - 1, by - 8, GrBlack());
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "OK",
                   g_hit == HIT_OK && g_over, g_focus == HIT_OK);
    btn_rect(w, 1, &bx, &by);
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "Cancel",
                   g_hit == HIT_CANCEL && g_over, g_focus == HIT_CANCEL);
    btn_rect(w, 2, &bx, &by);
    ui_draw_button(bx, by, UI_BTN_W, UI_BTN_H, "Apply",
                   g_hit == HIT_APPLY && g_over, g_focus == HIT_APPLY);

    if (g_pop != POP_NONE) {
        draw_pop(w);
    }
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
load_draft_from_live(void)
{
    int bpp;

    prefs_get(&g_draft);
    g_draft.width = GrScreenX();
    g_draft.height = GrScreenY();
    bpp = finder_bpp_label(finder_screen_bpp());
    if (bpp != 0) {
        g_draft.bpp = bpp;
    }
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
    int want, ok, bpp;

    prefs_get(&cur);
    next = g_draft;
    prefs_sanitize(&next);
    cur.mouse = next.mouse;
    cur.dblclick_ms = next.dblclick_ms;
    cur.color = next.color;
    cur.pattern = next.pattern;
    cur.seconds = next.seconds;
    cur.livedrag = next.livedrag;
    cur.livescroll = next.livescroll;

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
    prefs_get(&g_draft);
    ui_mark_dirty();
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
    ui_mark_dirty();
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
    if (g_pop == POP_RES) {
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
open_pop(UiWindow *w, int which)
{
    UiState *ui;

    g_pop = which;
    if (pop_count() < 1) {
        g_pop = POP_NONE;
        plat_beep();
        return;
    }
    g_pop_hilite = -1;
    g_pop_arm = 1;
    g_pop_skip = 1;
    g_hit = HIT_NONE;
    g_over = 0;
    if (w != NULL) {
        w->pop_open = 1;
    }
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);
    ui_mark_dirty();
}

static int
pop_key(UiWindow *w, long k)
{
    int n, next;

    g_pop_arm = 0;
    g_pop_skip = 0;
    n = pop_count();
    if (k == GrKey_Escape || k == 27) {
        pop_close(w);
        return 1;
    }
    if (k == GrKey_Up || k == GrKey_Down || k == GrKey_Home || k == GrKey_End) {
        if (n < 1) {
            return 1;
        }
        if (k == GrKey_Home) {
            next = 0;
        } else if (k == GrKey_End) {
            next = n - 1;
        } else if (k == GrKey_Up) {
            next = (g_pop_hilite < 0) ? n - 1 : g_pop_hilite - 1;
        } else {
            next = (g_pop_hilite < 0) ? 0 : g_pop_hilite + 1;
        }
        if (next < 0) {
            next = 0;
        }
        if (next >= n) {
            next = n - 1;
        }
        if (next != g_pop_hilite) {
            g_pop_hilite = next;
            ui_mark_dirty();
        }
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
on_press(UiWindow *w, int mx, int my, long t)
{
    UiState *ui;
    SetLay L;
    int idx, hit, v, row;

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
            ui_mark_dirty();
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
    if (hit != HIT_SAMPLE) {
        g_focus = hit;
    }
    if (hit == HIT_RES) {
        open_pop(w, POP_RES);
        return;
    }
    if (hit == HIT_BPP) {
        open_pop(w, POP_BPP);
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
    } else if (hit == HIT_SECONDS) {
        g_draft.seconds = g_draft.seconds ? 0 : 1;
        clock_from_draft();
    } else if (hit == HIT_DRAG) {
        g_draft.livedrag = g_draft.livedrag ? 0 : 1;
        drag_from_draft();
    } else if (hit == HIT_SCROLL) {
        g_draft.livescroll = g_draft.livescroll ? 0 : 1;
        scroll_from_draft();
    } else if (hit == HIT_SPEED || hit == HIT_DBL) {
        set_lay(w, &L);
        v = slider_value(mx, L.speed_x);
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
    SetLay L;
    int idx, hit, v, row;

    if (g_pop != POP_NONE) {
        set_lay(w, &L);
        row = pop_row_at(w, mx, my);
        if (g_pop_skip
            && (row == 0 || hit_pop_btn(&L, mx, my, g_pop))) {
            row = -1;
        }
        if (row != g_pop_hilite) {
            g_pop_hilite = row;
            ui_mark_dirty();
        }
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
    SetLay L;
    int idx, hit, which, row, on_btn;

    if (g_pop != POP_NONE && g_pop_arm) {
        set_lay(w, &L);
        row = pop_row_at(w, mx, my);
        on_btn = hit_pop_btn(&L, mx, my, g_pop);
        g_pop_arm = 0;
        if (g_pop_skip) {
            g_pop_skip = 0;
            if (!on_btn && row > 0) {
                pop_choose(w, row);
            } else if (!on_btn && row < 0) {
                pop_close(w);
            }
        } else if (row >= 0) {
            pop_choose(w, row);
        } else {
            pop_close(w);
        }
        g_hit = HIT_NONE;
        g_over = 0;
        ui_mark_dirty();
        return;
    }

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
chain_pos(int hit)
{
    int i;

    for (i = 0; i < CHAIN_N; i++) {
        if (k_chain[i] == hit) {
            return i;
        }
    }
    return 0;
}

static void
focus_move(int dir)
{
    int i;

    i = chain_pos(g_focus) + dir;
    if (i < 0) {
        i = CHAIN_N - 1;
    }
    if (i >= CHAIN_N) {
        i = 0;
    }
    g_focus = k_chain[i];
    ui_mark_dirty();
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
    ui_mark_dirty();
}

static void
nudge_swatch(int hit, int dir)
{
    int n, v;

    if (hit == HIT_COLOR) {
        n = 16;
        v = g_draft.color;
    } else {
        n = UI_DESK_PATTERNS;
        v = g_draft.pattern;
    }
    v += dir;
    if (v < 0) {
        v = n - 1;
    }
    if (v >= n) {
        v = 0;
    }
    if (hit == HIT_COLOR) {
        g_draft.color = v;
    } else {
        g_draft.pattern = v;
    }
    ui_mark_dirty();
}

static void
set_swatch_end(int hit, int last)
{
    if (hit == HIT_COLOR) {
        g_draft.color = last ? 15 : 0;
    } else {
        g_draft.pattern = last ? UI_DESK_PATTERNS - 1 : 0;
    }
    ui_mark_dirty();
}

static void
focus_activate(UiWindow *w)
{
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
    if (g_focus == HIT_RES) {
        open_pop(w, POP_RES);
        return;
    }
    if (g_focus == HIT_BPP) {
        open_pop(w, POP_BPP);
        return;
    }
    if (g_focus == HIT_SECONDS) {
        g_draft.seconds = g_draft.seconds ? 0 : 1;
        clock_from_draft();
        ui_mark_dirty();
        return;
    }
    if (g_focus == HIT_DRAG) {
        g_draft.livedrag = g_draft.livedrag ? 0 : 1;
        drag_from_draft();
        ui_mark_dirty();
        return;
    }
    if (g_focus == HIT_SCROLL) {
        g_draft.livescroll = g_draft.livescroll ? 0 : 1;
        scroll_from_draft();
        ui_mark_dirty();
    }
}

static int
key_is_tab(long k)
{
    return k == '\t' || k == GrKey_Tab;
}

static void
settings_key(UiWindow *w, GrEvent *ev)
{
    long k;
    int v;

    k = ev->p1;
    if (g_pop != POP_NONE) {
        pop_key(w, k);
        return;
    }
    if (k == GrKey_Escape || k == 27) {
        close_settings(w);
        return;
    }
    if (k == GrKey_Return || k == '\n' || k == '\r' || k == ' ') {
        focus_activate(w);
        return;
    }
    if (key_is_tab(k)) {
        focus_move(1);
        return;
    }
    if (k == GrKey_BackTab) {
        focus_move(-1);
        return;
    }
    /* Sliders and swatch rows own Left and Right. Up and Down leave. */
    if (g_focus == HIT_SPEED || g_focus == HIT_DBL) {
        if (g_focus == HIT_SPEED) {
            v = g_draft.mouse;
        } else {
            v = dbl_index(g_draft.dblclick_ms);
        }
        if (k == GrKey_Left) {
            set_slider(g_focus, v - 1);
        } else if (k == GrKey_Right) {
            set_slider(g_focus, v + 1);
        } else if (k == GrKey_Home) {
            set_slider(g_focus, 0);
        } else if (k == GrKey_End) {
            set_slider(g_focus, SET_SLIDER_N);
        } else if (k == GrKey_Up) {
            focus_move(-1);
        } else if (k == GrKey_Down) {
            focus_move(1);
        }
        return;
    }
    if (g_focus == HIT_COLOR || g_focus == HIT_PAT) {
        if (k == GrKey_Left) {
            nudge_swatch(g_focus, -1);
        } else if (k == GrKey_Right) {
            nudge_swatch(g_focus, 1);
        } else if (k == GrKey_Home) {
            set_swatch_end(g_focus, 0);
        } else if (k == GrKey_End) {
            set_swatch_end(g_focus, 1);
        } else if (k == GrKey_Up) {
            focus_move(-1);
        } else if (k == GrKey_Down) {
            focus_move(1);
        }
        return;
    }
    if (k == GrKey_Right || k == GrKey_Down) {
        focus_move(1);
        return;
    }
    if (k == GrKey_Left || k == GrKey_Up) {
        focus_move(-1);
    }
}

static int
settings_event(UiWindow *w, GrEvent *ev)
{
    if (ev->type == GREV_KEY) {
        settings_key(w, ev);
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
    g_hit = HIT_NONE;
    g_over = 0;
    pop_close(w);
    clock_from_saved();
    drag_from_saved();
    scroll_from_saved();
    return 1;
}

static void
close_settings(UiWindow *w)
{
    g_hit = HIT_NONE;
    g_over = 0;
    pop_close(w);
    clock_from_saved();
    drag_from_saved();
    scroll_from_saved();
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
    finder_modes_scan();
    load_draft_from_live();
    w = &ui_get()->windows[idx];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = UI_SETTINGS_W;
    w->min_h = UI_SETTINGS_H;
    w->draw_content = draw_settings;
    w->event_content = settings_event;
    w->close_query = settings_close;
    w->pop_open = 0;
    w->pop_dismiss = settings_pop_dismiss;
    ui_mark_dirty();
}
