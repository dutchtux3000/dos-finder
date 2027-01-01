#include "res/resources.h"
#include <string.h>
#include <stdio.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "ui/input_backend.h"
#include "ui/damage.h"
#include "platform/plat.h"
#include "platform/plat_input.h"
#include "platform/plat_memory.h"
#include "platform/perf.h"
#include "platform/memmeter.h"

static UiState g_ui;
static int g_dblclick_ms = 500;
static int g_swap_buttons, g_mouse_swapped;
static long g_mouse_buttons;
static int g_live_drag;
/* On until prefs load, so a program that never reads FINDER.INI keeps
 * the content moving with the thumb. */
static int g_live_scroll = 1;
/* Twelve frames, three outlines kept, one frame each 1/60 s.
 * Opening multiplies (5/7)^12 by 7/5 until the outline nears the
 * window. Closing starts at the window and multiplies by 5/7 until
 * the outline nears the icon. Either zoom lasts 1/5 second. */
#define ZOOM_STEPS 12
static int g_zoom_suppress;
static int g_zoom_busy;
static int g_zoom_from;
static int g_zx, g_zy, g_zw, g_zh;
static int g_zoom_src_pending;
static int g_srcx, g_srcy, g_srcw, g_srch;
/* 1 pixel on, 1 pixel off. A 0-length gap is skipped and draws solid.
 * The window zoom, title drag, grow, file marquee, and drag ghost share it. */
static unsigned char g_zoom_dash[2] = {1, 1};
static UiDamageList g_dmg;
static int g_debug_redraw, g_debug_drawn, g_debug_n, g_debug_full;
static UiDamage g_debug_rect[UI_DAMAGE_MAX];
static long g_debug_until;
static unsigned long g_debug_frame;
static char g_debug_line[2][96];
static int g_panel_h;
static int g_perf_enabled, g_mem_enabled;

#define PERF_PANEL_W 420
/* Redraw lines, performance rows, memory totals, and loaded app rows. */
#define METER_LINES (13 + MEM_APP_MAX)

/* Restore only the diagnostic pixels, never repaint application layers. */
static void
debug_copy(int x, int y, int w, int h)
{
    GrBitBlt(GrScreenContext(), x, y, g_ui.back, x, y, x + w - 1, y + h - 1, GrWRITE);
}

static void
copy_meter_row(char *dst, const char *src)
{
    int i;

    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (i = 0; i < PERF_ROW - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static int
overlay_lines(char lines[][PERF_ROW], int max)
{
    int n;

    n = 0;
    if (g_debug_redraw && g_debug_frame && n < max) {
        copy_meter_row(lines[n], g_debug_line[0]);
        if (lines[n][0] != '\0') {
            n++;
        }
    }
    if (g_debug_redraw && g_debug_frame && n < max) {
        copy_meter_row(lines[n], g_debug_line[1]);
        if (lines[n][0] != '\0') {
            n++;
        }
    }
    if (perf_on() && n < max) {
        n += perf_format(lines + n, max - n);
    }
    if (mem_on() && n < max) {
        mem_sample();
        n += mem_format(lines + n, max - n);
    }
    return n;
}

static void
debug_overlay(int show)
{
    GrContext saved;
    UiDamage *r;
    GrColor color;
    char lines[METER_LINES][PERF_ROW];
    int i, nlines, mb, x1, y1, x2, y2, py, ph, borders, have_color;

    nlines = 0;
    ph = 0;
    borders = 0;
    have_color = 0;
    color = 0;
    if (!g_ui.back || (!show && !g_debug_drawn)) {
        return;
    }
    if (show && g_debug_drawn) {
        return;
    }
    if (show) {
        nlines = overlay_lines(lines, METER_LINES);
        borders = g_debug_redraw && g_debug_n > 0;
        if (!borders && nlines == 0) {
            return;
        }
        if (nlines > 0) {
            ph = 2 + nlines * 10;
            if (ph > GrScreenY()) {
                ph = GrScreenY();
            }
        }
    } else {
        ph = g_panel_h;
        borders = g_debug_n > 0;
    }
    GrSaveContext(&saved);
    GrSetContext(GrScreenContext());
    GrGetClipBox(&x1, &y1, &x2, &y2);
    GrResetClipBox();
    ui_outline_suspend();
    mb = GrMouseBlock(NULL, 0, 0, GrScreenX() - 1, GrScreenY() - 1);
    if (show && borders) {
        color = GrAllocColor(255, 0, g_debug_full ? 0 : 255);
        have_color = 1;
    }
    if (borders) {
        for (i = 0; i < g_debug_n; i++) {
            r = &g_debug_rect[i];
            if (show) {
                GrBox(r->x, r->y, r->x + r->w - 1, r->y + r->h - 1, color);
            } else {
                debug_copy(r->x, r->y, r->w, 1);
                debug_copy(r->x, r->y + r->h - 1, r->w, 1);
                debug_copy(r->x, r->y, 1, r->h);
                debug_copy(r->x + r->w - 1, r->y, 1, r->h);
            }
        }
    }
    if (ph > 0) {
        py = GrScreenY() - ph;
        if (show) {
            GrSetClipBox(0, py, PERF_PANEL_W - 1, py + ph - 1);
            GrFilledBox(0, py, PERF_PANEL_W - 1, py + ph - 1, GrBlack());
            for (i = 0; i < nlines; i++) {
                ui_text_font(&GrFont_PC6x8, 3, py + 2 + i * 10, lines[i], GrWhite(),
                             GrBlack());
            }
            g_panel_h = ph;
        } else {
            debug_copy(0, py, PERF_PANEL_W, ph);
            g_panel_h = 0;
        }
    }
    if (have_color) {
        GrFreeColor(color);
    }
    GrResetClipBox();
    GrMouseUnBlock(mb);
    ui_outline_resume();
    GrSetClipBox(x1, y1, x2, y2);
    GrSetContext(&saved);
    g_debug_drawn = show;
}

void
ui_meters_configure(int perf, int mem)
{
    g_perf_enabled = perf;
    g_mem_enabled = mem;
    perf_set(perf);
    mem_set(mem);
}

int
ui_perf_key(const GrEvent *ev)
{
    if (!g_perf_enabled || ev == NULL || ev->type != GREV_KEY || ev->p1 != GrKey_F11) {
        return 0;
    }
    if ((ev->kbstat & (GRKBS_CTRL | GRKBS_ALT | GRKBS_SHIFT)) != 0) {
        return 0;
    }
    if (!ui_keyboard_accept(ev)) {
        return 1;
    }
    ui_redraw_debug_hide();
    perf_set(perf_on() ? 0 : 1);
    if (perf_on() || mem_on() || g_debug_redraw) {
        ui_redraw_debug_show();
    }
    return 1;
}

int
ui_mem_key(const GrEvent *ev)
{
    if (!g_mem_enabled || ev == NULL || ev->type != GREV_KEY || ev->p1 != GrKey_F10) {
        return 0;
    }
    if ((ev->kbstat & (GRKBS_CTRL | GRKBS_ALT | GRKBS_SHIFT)) != 0) {
        return 0;
    }
    if (!ui_keyboard_accept(ev)) {
        return 1;
    }
    ui_redraw_debug_hide();
    mem_set(mem_on() ? 0 : 1);
    if (mem_on() || perf_on() || g_debug_redraw) {
        ui_redraw_debug_show();
    }
    return 1;
}

void
ui_mem_refresh(void)
{
    if (!mem_on() || g_ui.back == NULL) {
        return;
    }
    if (!mem_sample()) {
        return;
    }
    ui_redraw_debug_hide();
    ui_redraw_debug_show();
}

void
ui_redraw_debug_hide(void)
{
    debug_overlay(0);
}
void
ui_redraw_debug_show(void)
{
    debug_overlay(1);
}

void
ui_redraw_debug_set(int on)
{
    ui_redraw_debug_hide();
    g_debug_redraw = on ? 1 : 0;
    g_debug_n = 0;
    g_debug_frame = 0;
}

long
ui_redraw_debug_wake(long until)
{
    if (g_debug_redraw && g_debug_n && g_debug_until < until) return g_debug_until;
    return until;
}

void
ui_redraw_debug_tick(void)
{
    if (g_debug_redraw && g_debug_n && GrMsecTime() >= g_debug_until) {
        ui_redraw_debug_hide();
        g_debug_n = 0;
        ui_redraw_debug_show();
    }
}

/* Dotted XOR outline on the screen. The backbuffer stays the real picture.
 * A window, the marquee, and an icon with no art are rectangles.
 * An icon drag reuses one temporary buffer for up to 2048 names and their
 * captions. Other gestures need only one rectangle. */
#define UI_OUTLINE_MAX 4096
static int g_ol_drawn;
static int g_ol_n;
static UiBox g_ol_rect;
static UiBox *g_ol_box = &g_ol_rect;
/* Title and grow. Outline mode keeps the window put until release. */
static int g_title_live;
static int g_title_nx, g_title_ny;
static int g_grow_nw, g_grow_nh;
/* Ctrl-click on a selected desktop icon turns it off at release. */
static int g_desk_rel;
static int g_desk_rel_idx;

static void outline_stroke(void);
static void outline_mask(int x, int y, int w, int h, const unsigned char *px);
static void dash_option(GrLineOption *opt);
static void zoom_frame(const GrLineOption *opt, int x, int y, int w, int h);

void
ui_set_dblclick_ms(int ms)
{
    if (ms < 50) {
        ms = 50;
    }
    if (ms > 2000) {
        ms = 2000;
    }
    g_dblclick_ms = ms;
}

int
ui_dblclick_ms(void)
{
    return g_dblclick_ms;
}

static int
mouse_event_hook(GrEvent *ev)
{
    long button;

    if (ev->type == GREV_MMOVE && g_mouse_swapped) {
        button = ev->p1 & (GRMOUSE_LB_STATUS | GRMOUSE_RB_STATUS);
        if (button == GRMOUSE_LB_STATUS || button == GRMOUSE_RB_STATUS) {
            ev->p1 ^= GRMOUSE_LB_STATUS | GRMOUSE_RB_STATUS;
        }
    } else if (ev->type == GREV_MOUSE) {
        switch (ev->p1) {
        case GRMOUSE_LB_PRESSED:
            g_mouse_buttons |= GRMOUSE_LB_STATUS;
            if (g_mouse_swapped) {
                ev->p1 = GRMOUSE_RB_PRESSED;
            }
            break;
        case GRMOUSE_RB_PRESSED:
            g_mouse_buttons |= GRMOUSE_RB_STATUS;
            if (g_mouse_swapped) {
                ev->p1 = GRMOUSE_LB_PRESSED;
            }
            break;
        case GRMOUSE_LB_RELEASED:
            g_mouse_buttons &= ~GRMOUSE_LB_STATUS;
            if (g_mouse_swapped) {
                ev->p1 = GRMOUSE_RB_RELEASED;
            }
            break;
        case GRMOUSE_RB_RELEASED:
            g_mouse_buttons &= ~GRMOUSE_RB_STATUS;
            if (g_mouse_swapped) {
                ev->p1 = GRMOUSE_LB_RELEASED;
            }
            break;
        }
        if (g_mouse_buttons == 0) {
            g_mouse_swapped = g_swap_buttons;
        }
    }
    return 0;
}

void
ui_mouse_init(void)
{
    g_mouse_buttons = 0;
    g_mouse_swapped = g_swap_buttons;
    GrEventAddHook(mouse_event_hook);
}

void
ui_set_swap_buttons(int on)
{
    g_swap_buttons = on != 0;
    /* Finish a held gesture using the same button mapping as its press. */
    if (g_mouse_buttons == 0) {
        g_mouse_swapped = g_swap_buttons;
    }
}

void
ui_set_live_drag(int on)
{
    g_live_drag = on ? 1 : 0;
}

int
ui_live_drag(void)
{
    return g_live_drag;
}

void
ui_set_live_scroll(int on)
{
    g_live_scroll = on ? 1 : 0;
}

int
ui_live_scroll(void)
{
    return g_live_scroll;
}

/* Same pen as the window zoom: XOR hardware white, 1 on, 1 off.
 * GrWhite follows dark mode, so the pen is the color from before that swap. */
static void
dash_option(GrLineOption *opt)
{
    opt->lno_color = GrXorModeColor(ui_hw_white());
    opt->lno_width = 1;
    opt->lno_pattlen = 2;
    opt->lno_dashpat = g_zoom_dash;
}

/* Opaque pixels that touch transparency. Outside the bitmap counts,
 * so a solid icon keeps its perimeter and a hole stays in the outline.
 * Ink is the even (x + y) cells, the same checker as zoom_aligned. */
static void
outline_mask(int x, int y, int w, int h, const unsigned char *px)
{
    int sx, sy, px1, py1;
    GrColor ink;

    if (px == NULL || w < 2 || h < 2) {
        return;
    }
    ink = GrXorModeColor(ui_hw_white());
    for (sy = 0; sy < h; sy++) {
        for (sx = 0; sx < w; sx++) {
            if (px[(sy * w) + sx] == 0) {
                continue;
            }
            if (sx > 0 && sy > 0 && sx + 1 < w && sy + 1 < h
                && px[(sy * w) + (sx - 1)] != 0 && px[(sy * w) + (sx + 1)] != 0
                && px[((sy - 1) * w) + sx] != 0 && px[((sy + 1) * w) + sx] != 0) {
                continue;
            }
            px1 = x + sx;
            py1 = y + sy;
            if (((px1 + py1) & 1) != 0) {
                continue;
            }
            if (px1 < 0 || py1 < 0 || px1 > GrMaxX() || py1 > GrMaxY()) {
                continue;
            }
            GrPlot(px1, py1, ink);
        }
    }
}

/* Invert every dotted rectangle. A second call restores them. */
static void
outline_stroke(void)
{
    GrContext saved;
    GrLineOption opt;
    int i, x1, y1, x2, y2;
    int ux1, uy1, ux2, uy2, any, mb;
    int cx1, cy1, cx2, cy2;
    UiBox *b;

    if (g_ui.back == NULL || g_ol_n < 1) {
        return;
    }
    any = 0;
    ux1 = 0;
    uy1 = 0;
    ux2 = 0;
    uy2 = 0;
    for (i = 0; i < g_ol_n; i++) {
        b = &g_ol_box[i];
        if (b->w < 2 || b->h < 2) {
            continue;
        }
        x1 = b->x;
        y1 = b->y;
        x2 = b->x + b->w - 1;
        y2 = b->y + b->h - 1;
        if (x2 < 0 || y2 < 0 || x1 > GrMaxX() || y1 > GrMaxY()) {
            continue;
        }
        if (x1 < 0) {
            x1 = 0;
        }
        if (y1 < 0) {
            y1 = 0;
        }
        if (x2 > GrMaxX()) {
            x2 = GrMaxX();
        }
        if (y2 > GrMaxY()) {
            y2 = GrMaxY();
        }
        if (!any) {
            ux1 = x1;
            uy1 = y1;
            ux2 = x2;
            uy2 = y2;
            any = 1;
        } else {
            if (x1 < ux1) {
                ux1 = x1;
            }
            if (y1 < uy1) {
                uy1 = y1;
            }
            if (x2 > ux2) {
                ux2 = x2;
            }
            if (y2 > uy2) {
                uy2 = y2;
            }
        }
    }
    dash_option(&opt);
    GrSaveContext(&saved);
    GrSetContext(GrScreenContext());
    GrGetClipBox(&cx1, &cy1, &cx2, &cy2);
    GrResetClipBox();
    mb = 0;
    if (any) {
        mb = GrMouseBlock(NULL, ux1, uy1, ux2, uy2);
    }
    for (i = 0; i < g_ol_n; i++) {
        b = &g_ol_box[i];
        if (b->w < 2 || b->h < 2) {
            continue;
        }
        x1 = b->x;
        y1 = b->y;
        x2 = b->x + b->w - 1;
        y2 = b->y + b->h - 1;
        if (x2 < 0 || y2 < 0 || x1 > GrMaxX() || y1 > GrMaxY()) {
            continue;
        }
        if (b->mask != NULL) {
            outline_mask(b->x, b->y, b->w, b->h, b->mask);
        } else {
            zoom_frame(&opt, b->x, b->y, b->w, b->h);
        }
    }
    if (mb) {
        GrMouseUnBlock(mb);
    }
    GrSetClipBox(cx1, cy1, cx2, cy2);
    GrSetContext(&saved);
}

void
ui_outline_set(int x, int y, int w, int h)
{
    if (w < 1 || h < 1) {
        ui_outline_clear();
        return;
    }
    if (g_ol_box == &g_ol_rect && g_ol_drawn && g_ol_rect.x == x && g_ol_rect.y == y
        && g_ol_rect.w == w && g_ol_rect.h == h) {
        return;
    }
    ui_outline_clear();
    g_ol_rect = (UiBox){x, y, w, h, NULL};
    g_ol_n = 1;
    ui_outline_resume();
}

void
ui_outline_clear(void)
{
    ui_outline_suspend();
    if (g_ol_box != &g_ol_rect) {
        plat_block_free(g_ol_box);
        g_ol_box = &g_ol_rect;
    }
    g_ol_n = 0;
}

void
ui_outline_suspend(void)
{
    if (!g_ol_drawn) {
        return;
    }
    outline_stroke();
    g_ol_drawn = 0;
}

void
ui_outline_resume(void)
{
    if (g_ol_n == 0 || g_ol_drawn) {
        return;
    }
    outline_stroke();
    g_ol_drawn = 1;
}

int
ui_outline_covers(int x, int y, int w, int h)
{
    int i;

    if (w < 1 || h < 1) {
        return 0;
    }
    for (i = 0; i < g_ol_n; i++) {
        if (ui_damage_overlap(g_ol_box[i].x, g_ol_box[i].y, g_ol_box[i].w,
                              g_ol_box[i].h, x, y, w, h)) {
            return 1;
        }
    }
    return 0;
}

typedef struct ZoomRect {
    int x, y, w, h;
    int on;
} ZoomRect;

static long
zoom_fixmul(long a, long b)
{
    long long p;

    p = (long long)a * (long long)b;
    if (p < 0) {
        p -= 0x8000LL;
    } else {
        p += 0x8000LL;
    }
    return (long)(p >> 16);
}

static int
zoom_blend(int small, int big, long fract)
{
    long r;

    r = zoom_fixmul(fract, (long)big << 16);
    r += zoom_fixmul(0x10000L - fract, (long)small << 16);
    if (r < 0) {
        return (int)((r - 0x8000L) >> 16);
    }
    return (int)((r + 0x8000L) >> 16);
}

/* Draw from the first pixel whose (x + y) is even, so the dots sit on
 * the same screen checker as a gray pen. */
static void
zoom_aligned(const GrLineOption *opt, int x1, int y1, int x2, int y2)
{
    int t;

    if (x1 == x2) {
        if (y1 > y2) {
            t = y1;
            y1 = y2;
            y2 = t;
        }
        if (((x1 + y1) & 1) != 0) {
            y1++;
        }
        if (y1 > y2) {
            return;
        }
    } else {
        if (x1 > x2) {
            t = x1;
            x1 = x2;
            x2 = t;
        }
        if (((x1 + y1) & 1) != 0) {
            x1++;
        }
        if (x1 > x2) {
            return;
        }
    }
    GrCustomLine(x1, y1, x2, y2, opt);
}

static void
zoom_frame(const GrLineOption *opt, int x, int y, int w, int h)
{
    int x2, y2;

    if (w < 2 || h < 2) {
        return;
    }
    x2 = x + w - 1;
    y2 = y + h - 1;
    /* Horizontals own the corners. Verticals stop one pixel short so
     * XOR does not erase the corner dot. */
    zoom_aligned(opt, x, y, x2, y);
    zoom_aligned(opt, x, y2, x2, y2);
    if (y + 1 <= y2 - 1) {
        zoom_aligned(opt, x, y + 1, x, y2 - 1);
        zoom_aligned(opt, x2, y + 1, x2, y2 - 1);
    }
}

/* Compare elapsed time so a wrap is harmless. A stalled or reversed
 * clock ends the animation, leaving zoom_play to erase the outlines. */
static int
zoom_wait(unsigned long base, unsigned long target)
{
    unsigned long elapsed, next;
    int slice;

    elapsed = plat_msec() - base;
    while (elapsed < target) {
        ui_idle_tick();
        slice = (int)(target - elapsed);
        perf_loop_pause();
        plat_pause_ms(slice > 10 ? 10 : slice);
        perf_loop_resume();
        next = plat_msec() - base;
        if (next <= elapsed) return 0;
        elapsed = next;
    }
    ui_idle_tick();
    return 1;
}

static void
zoom_play(int sx, int sy, int sw, int sh, int dx, int dy, int dw, int dh, long fract,
          long factor)
{
    ZoomRect q[4];
    ZoomRect cur;
    GrContext saved;
    GrLineOption opt;
    unsigned long base;
    int i, n;
    int cx1, cy1, cx2, cy2;
    int mb, advanced;

    for (i = 0; i < 4; i++) {
        q[i].x = q[i].y = q[i].w = q[i].h = 0;
        q[i].on = 0;
    }
    dash_option(&opt);
    GrSaveContext(&saved);
    GrSetContext(GrScreenContext());
    GrGetClipBox(&cx1, &cy1, &cx2, &cy2);
    GrSetClipBox(0, UI_MENUBAR_H, GrMaxX(), GrMaxY());
    GrMouseEraseCursor();
    mb = 0;
    if (GrMaxX() >= 0 && GrMaxY() >= UI_MENUBAR_H) {
        mb = GrMouseBlock(NULL, 0, UI_MENUBAR_H, GrMaxX(), GrMaxY());
    }
    base = plat_msec();
    for (n = 0; n < ZOOM_STEPS; n++) {
        cur.x = zoom_blend(sx, dx, fract);
        cur.y = zoom_blend(sy, dy, fract);
        cur.w = zoom_blend(sx + sw, dx + dw, fract) - cur.x;
        cur.h = zoom_blend(sy + sh, dy + dh, fract) - cur.y;
        cur.on = 1;
        zoom_frame(&opt, cur.x, cur.y, cur.w, cur.h);
        plat_pause_ms(0);
        advanced = zoom_wait(base, (unsigned long)(n + 1) * 50ul / 3ul);
        if (q[0].on) {
            zoom_frame(&opt, q[0].x, q[0].y, q[0].w, q[0].h);
        }
        q[0] = q[1];
        q[1] = q[2];
        q[2] = cur;
        if (!advanced) {
            plat_log("Window animation stopped: clock did not advance");
            break;
        }
        fract = zoom_fixmul(fract, factor);
    }
    for (i = 0; i < 3; i++) {
        if (q[i].on) {
            zoom_frame(&opt, q[i].x, q[i].y, q[i].w, q[i].h);
        }
    }
    if (mb) {
        GrMouseUnBlock(mb);
    }
    GrSetClipBox(cx1, cy1, cx2, cy2);
    GrSetContext(&saved);
    GrMouseDisplayCursor();
}

void
ui_zoom_from(int x, int y, int w, int h)
{
    if (w < 1 || h < 1) {
        g_zoom_from = 0;
        return;
    }
    g_zx = x;
    g_zy = y;
    g_zw = w;
    g_zh = h;
    g_zoom_from = 1;
}

void
ui_zoom_cancel(void)
{
    g_zoom_from = 0;
}

void
ui_zoom_suppress(int on)
{
    g_zoom_suppress = on ? 1 : 0;
}

void
ui_zoom_store(UiWindow *w)
{
    if (w != NULL && g_zoom_src_pending) {
        w->zoom_set = 1;
        w->zoom_sx = g_srcx;
        w->zoom_sy = g_srcy;
        w->zoom_sw = g_srcw;
        w->zoom_sh = g_srch;
    } else if (w != NULL) {
        w->zoom_set = 0;
    }
    g_zoom_src_pending = 0;
}

static void
zoom_center(int x, int y, int w, int h, int *dx, int *dy, int *dw, int *dh)
{
    *dw = 32;
    *dh = 32;
    *dx = x + w / 2 - 16;
    *dy = y + h / 2 - 16;
    if (*dx < 0) {
        *dx = 0;
    }
    if (*dy < UI_MENUBAR_H) {
        *dy = UI_MENUBAR_H;
    }
    if (*dx > UI_SCREEN_W - *dw) {
        *dx = UI_SCREEN_W - *dw;
    }
    if (*dy > UI_SCREEN_H - *dh) {
        *dy = UI_SCREEN_H - *dh;
    }
    if (*dx < 0) {
        *dx = 0;
    }
    if (*dy < 0) {
        *dy = 0;
    }
}

void
ui_zoom_open(int x, int y, int w, int h)
{
    int sx, sy, sw, sh;

    g_zoom_src_pending = 0;
    if (g_zoom_busy || g_ui.back == NULL || g_zoom_suppress || w < 2 || h < 2) {
        g_zoom_from = 0;
        return;
    }
    if (g_zoom_from && g_zw > 0 && g_zh > 0) {
        sx = g_zx;
        sy = g_zy;
        sw = g_zw;
        sh = g_zh;
    } else {
        sw = 32;
        sh = 32;
        sx = g_ui.mouse_x - 16;
        sy = g_ui.mouse_y - 16;
        if (sx < 0) {
            sx = 0;
        }
        if (sy < UI_MENUBAR_H) {
            sy = UI_MENUBAR_H;
        }
        if (sx > UI_SCREEN_W - sw) {
            sx = UI_SCREEN_W - sw;
        }
        if (sy > UI_SCREEN_H - sh) {
            sy = UI_SCREEN_H - sh;
        }
        if (sx < 0) {
            sx = 0;
        }
        if (sy < 0) {
            sy = 0;
        }
    }
    g_srcx = sx;
    g_srcy = sy;
    g_srcw = sw;
    g_srch = sh;
    g_zoom_src_pending = 1;
    g_zoom_from = 0;
    g_zoom_busy = 1;
    if (g_ui.dirty) {
        ui_frame();
    }
    ui_outline_suspend();
    zoom_play(sx, sy, sw, sh, x, y, w, h, (176L << 16) / 10000L, (7L << 16) / 5L);
    ui_outline_resume();
    g_zoom_busy = 0;
}

int
ui_close_window(int idx)
{
    UiWindow *w;
    int x, y, ww, hh;
    int dx, dy, dw, dh, has;

    if (idx < 0 || idx >= UI_MAX_WINDOWS) {
        return 0;
    }
    w = &g_ui.windows[idx];
    if (!w->in_use || !ui_window_input_allowed(idx)) {
        return 0;
    }
    has = 0;
    dx = dy = dw = dh = 0;
    ui_zoom_cancel();
    if (g_ui.handlers.zoom_close != NULL) {
        g_ui.handlers.zoom_close(w);
    }
    if (g_zoom_from && g_zw > 0 && g_zh > 0) {
        dx = g_zx;
        dy = g_zy;
        dw = g_zw;
        dh = g_zh;
        has = 1;
    } else if (w->zoom_set && w->zoom_sw > 0 && w->zoom_sh > 0) {
        dx = w->zoom_sx;
        dy = w->zoom_sy;
        dw = w->zoom_sw;
        dh = w->zoom_sh;
        has = 1;
    }
    ui_zoom_cancel();
    if (w->close_query != NULL && !w->close_query(w)) {
        return 0;
    }
    if (!w->in_use) {
        return 1;
    }
    x = w->x;
    y = w->y;
    ww = w->w;
    hh = w->h;
    ui_window_destroy(idx);
    if (!has) {
        zoom_center(x, y, ww, hh, &dx, &dy, &dw, &dh);
    }
    if (g_zoom_busy || g_ui.back == NULL || g_zoom_suppress || ww < 2 || hh < 2
        || dw < 1 || dh < 1) {
        return 1;
    }
    g_zoom_busy = 1;
    if (g_ui.dirty) {
        ui_frame();
    }
    ui_outline_suspend();
    zoom_play(dx, dy, dw, dh, x, y, ww, hh, 1L << 16, (5L << 16) / 7L);
    ui_outline_resume();
    g_zoom_busy = 0;
    return 1;
}

static void
title_drag_pos(int mx, int my, int *nx, int *ny)
{
    *nx = mx - g_ui.track_wx;
    *ny = my - g_ui.track_wy;
    if (*ny < UI_MENUBAR_H) {
        *ny = UI_MENUBAR_H;
    }
}

/* A frame that is already past its maximum starts the drag there, so
 * further movement shrinks from the picture instead of from the old size.
 * A content aspect shrinks that anchor so the picture fills the frame. */
static void
grow_anchor(const UiWindow *w, int *aw, int *ah)
{
    *aw = w->w;
    *ah = w->h;
    if (w->max_w > 0 && *aw > w->max_w) {
        *aw = w->max_w;
    }
    if (w->max_h > 0 && *ah > w->max_h) {
        *ah = w->max_h;
    }
    ui_window_fit_aspect(w, aw, ah);
    if (*aw < w->min_w) {
        *aw = w->min_w;
    }
    if (*ah < w->min_h) {
        *ah = w->min_h;
    }
}

static void
grow_size(const UiWindow *w, int mx, int my, int *nw, int *nh)
{
    int hi_w, hi_h;

    *nw = g_ui.track_orig_w + (mx - g_ui.track_wx);
    *nh = g_ui.track_orig_h + (my - g_ui.track_wy);
    hi_w = UI_SCREEN_W - w->x;
    hi_h = UI_SCREEN_H - w->y;
    if (w->max_w > 0 && w->max_w < hi_w) {
        hi_w = w->max_w;
        if (hi_w < w->min_w) {
            hi_w = w->min_w;
        }
    }
    if (w->max_h > 0 && w->max_h < hi_h) {
        hi_h = w->max_h;
        if (hi_h < w->min_h) {
            hi_h = w->min_h;
        }
    }
    *nw = plat_clamp_int(*nw, w->min_w, hi_w);
    *nh = plat_clamp_int(*nh, w->min_h, hi_h);
    ui_window_fit_aspect(w, nw, nh);
    if (*nw < w->min_w) {
        *nw = w->min_w;
    }
    if (*nh < w->min_h) {
        *nh = w->min_h;
    }
    if (*nw > hi_w && hi_w >= w->min_w) {
        *nw = hi_w;
    }
    if (*nh > hi_h && hi_h >= w->min_h) {
        *nh = hi_h;
    }
}

static void
commit_title_outline(void)
{
    UiWindow *w;
    int ox, oy;

    ui_outline_clear();
    if (g_ui.track_win < 0 || g_ui.track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &g_ui.windows[g_ui.track_win];
    if (!w->in_use) {
        return;
    }
    if (w->x == g_title_nx && w->y == g_title_ny) {
        return;
    }
    ox = w->x;
    oy = w->y;
    w->x = g_title_nx;
    w->y = g_title_ny;
    ui_invalidate(ox, oy, w->w + UI_SHADOW, w->h + UI_SHADOW);
    ui_invalidate_window(w);
}

static void
commit_grow_outline(void)
{
    UiWindow *w;
    int ow, oh, uw, uh;

    ui_outline_clear();
    if (g_ui.track_win < 0 || g_ui.track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &g_ui.windows[g_ui.track_win];
    if (!w->in_use) {
        return;
    }
    if (w->w == g_grow_nw && w->h == g_grow_nh) {
        return;
    }
    ow = w->w;
    oh = w->h;
    w->w = g_grow_nw;
    w->h = g_grow_nh;
    uw = ow > w->w ? ow : w->w;
    uh = oh > w->h ? oh : w->h;
    ui_invalidate(w->x, w->y, uw + UI_SHADOW, uh + UI_SHADOW);
}

UiState *
ui_get(void)
{
    return &g_ui;
}

void
ui_mark_dirty(void)
{
    g_dmg.all = 1;
    g_dmg.reason = UI_DAMAGE_EXPLICIT;
    g_dmg.n = 0;
    g_ui.dirty = 1;
}

void
ui_invalidate(int x, int y, int w, int h)
{
    if (g_dmg.all) {
        g_ui.dirty = 1;
        return;
    }
    ui_damage_add(&g_dmg, x, y, w, h, GrScreenX(), GrScreenY());
    if (g_dmg.all || g_dmg.n > 0) {
        g_ui.dirty = 1;
    }
}

/* Keep a fragment. A zero-area piece is skipped. A full list means the
 * caller should treat the window as visible and keep one rectangle. */
static int
push_frag(UiDamage *frag, int *n, int cap, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) {
        return 1;
    }
    if (*n >= cap) {
        return 0;
    }
    frag[*n].x = x;
    frag[*n].y = y;
    frag[*n].w = w;
    frag[*n].h = h;
    (*n)++;
    return 1;
}

/* 1 when [x, x+w) by [y, y+h) lies inside the union of the covers.
 * More than eight leftover pieces counts as visible. */
static int
rect_inside_union(int x, int y, int w, int h, const UiDamage *cover, int ncover)
{
    UiDamage frag[8], next[8];
    int nf, nn, i, c, ix, iy, iw, ih, rx, ry, rw, rh;

    if (w <= 0 || h <= 0) {
        return 1;
    }
    if (ncover <= 0) {
        return 0;
    }
    frag[0].x = x;
    frag[0].y = y;
    frag[0].w = w;
    frag[0].h = h;
    nf = 1;
    for (c = 0; c < ncover; c++) {
        nn = 0;
        for (i = 0; i < nf; i++) {
            rx = frag[i].x;
            ry = frag[i].y;
            rw = frag[i].w;
            rh = frag[i].h;
            if (!ui_damage_overlap(rx, ry, rw, rh, cover[c].x, cover[c].y, cover[c].w,
                                   cover[c].h)) {
                if (!push_frag(next, &nn, 8, rx, ry, rw, rh)) {
                    return 0;
                }
                continue;
            }
            ix = rx > cover[c].x ? rx : cover[c].x;
            iy = ry > cover[c].y ? ry : cover[c].y;
            iw = (rx + rw < cover[c].x + cover[c].w ? rx + rw : cover[c].x + cover[c].w)
                 - ix;
            ih = (ry + rh < cover[c].y + cover[c].h ? ry + rh : cover[c].y + cover[c].h)
                 - iy;
            if (!push_frag(next, &nn, 8, rx, ry, rw, iy - ry)) {
                return 0;
            }
            if (!push_frag(next, &nn, 8, rx, iy + ih, rw, (ry + rh) - (iy + ih))) {
                return 0;
            }
            if (!push_frag(next, &nn, 8, rx, iy, ix - rx, ih)) {
                return 0;
            }
            if (!push_frag(next, &nn, 8, ix + iw, iy, (rx + rw) - (ix + iw), ih)) {
                return 0;
            }
        }
        nf = nn;
        for (i = 0; i < nf; i++) {
            frag[i] = next[i];
        }
        if (nf == 0) {
            return 1;
        }
    }
    return 0;
}

/* Body and the offset shadow are opaque. The two corners of the
 * bounding box are not, so a window that only sticks out there is
 * still invalidated. */
static int
window_fully_covered(const UiWindow *w)
{
    UiDamage cover[2 * UI_MAX_WINDOWS];
    UiWindow *upper;
    int n, i;

    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        upper = &g_ui.windows[i];
        if (!upper->in_use || upper == w || upper->z <= w->z) {
            continue;
        }
        if (upper->w <= 0 || upper->h <= 0) {
            continue;
        }
        if (n + 2 > 2 * UI_MAX_WINDOWS) {
            break;
        }
        cover[n].x = upper->x;
        cover[n].y = upper->y;
        cover[n].w = upper->w;
        cover[n].h = upper->h;
        n++;
        cover[n].x = upper->x + UI_SHADOW;
        cover[n].y = upper->y + UI_SHADOW;
        cover[n].w = upper->w;
        cover[n].h = upper->h;
        n++;
    }
    return rect_inside_union(w->x, w->y, w->w + UI_SHADOW, w->h + UI_SHADOW, cover, n);
}

void
ui_invalidate_window(const UiWindow *w)
{
    if (w == NULL || !w->in_use) {
        return;
    }
    if (g_ui.fullscreen == w) {
        ui_mark_dirty();
        return;
    }
    if (window_fully_covered(w)) {
        return;
    }
    ui_invalidate(w->x, w->y, w->w + UI_SHADOW, w->h + UI_SHADOW);
}

int
ui_is_tracking(void)
{
    return g_ui.tracking != UI_TRACK_NONE;
}

void
ui_set_handlers(const UiHandlers *handlers)
{
    if (handlers != NULL) {
        g_ui.handlers = *handlers;
    } else {
        memset(&g_ui.handlers, 0, sizeof(g_ui.handlers));
    }
}

long
ui_now_ms(void)
{
    return GrMsecTime();
}

int
ui_poll_input(UiInputEvent *event)
{
    GrEvent raw;

    if (!GrEventCheck()) {
        return 0;
    }
    GrEventRead(&raw);
    *event = ui_input_from_event(&raw);
    return 1;
}

void
ui_input_dispatch_overlay(const UiInputEvent *event)
{
    GrEvent raw = {0};

    if (event->type != UI_INPUT_BUTTON && event->type != UI_INPUT_MOTION) {
        return;
    }
    raw.type = event->type == UI_INPUT_BUTTON ? GREV_MOUSE : GREV_MMOVE;
    raw.time = event->time;
    raw.kbstat = event->modifiers;
    raw.p1 = event->button;
    raw.p2 = event->x;
    raw.p3 = event->y;
    ui_dispatch_overlay(&raw);
}

void
ui_idle_tick(void)
{
    if (g_ui.handlers.idle_tick != NULL) {
        g_ui.handlers.idle_tick();
    }
}

long
ui_idle_wake(long until)
{
    if (g_ui.handlers.idle_wake != NULL) {
        return g_ui.handlers.idle_wake(until);
    }
    return until;
}

int
ui_init(void)
{
    ui_meters_configure(0, 0);
    g_debug_redraw = g_debug_drawn = g_debug_n = 0;
    g_panel_h = 0;
    g_debug_frame = 0;
    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.overlay_win = -1;
    g_ui.menu_open = -1;
    g_ui.menu_hilite = -1;
    g_ui.menu_sub_hilite = -1;
    g_ui.active_win = -1;
    g_ui.last_click_icon = -1;
    g_ui.track_win = -1;
    g_ui.drag_from = -2;
    g_ui.drop_desk = -1;
    g_ui.desk_anchor = -1;
    g_ui.mouse_x = GrScreenX() / 2;
    g_ui.mouse_y = GrScreenY() / 2;
    patterns_init();
    icons_init();
    g_ui.back = GrCreateContext(GrScreenX(), GrScreenY(), NULL, NULL);
    if (g_ui.back == NULL) {
        return 0;
    }
    ui_menu_set_screen(GrScreenX(), GrScreenY());
    ui_mark_dirty();
    return 1;
}

int
ui_recreate_backbuffer(void)
{
    /* The video mode may already have changed; old screen pixels are gone. */
    g_ol_drawn = 0;
    ui_outline_clear();
    g_debug_drawn = g_debug_n = 0;
    g_panel_h = 0;
    g_debug_frame = 0;
    if (g_ui.back) {
        GrDestroyContext(g_ui.back);
        g_ui.back = NULL;
    }
    g_ui.back = GrCreateContext(GrScreenX(), GrScreenY(), NULL, NULL);
    if (g_ui.back == NULL) {
        return 0;
    }
    ui_menu_set_screen(GrScreenX(), GrScreenY());
    ui_mark_dirty();
    return 1;
}

void
ui_shutdown(void)
{
    ui_redraw_debug_hide();
    ui_set_handlers(NULL);
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
    ui_outline_clear();
    ui_cursors_shutdown();
    patterns_cache_drop();
    if (g_ui.back) {
        GrDestroyContext(g_ui.back);
        g_ui.back = NULL;
    }
}

static int
overlay_hits(int ox, int oy, int ow, int oh, int x, int y, int w, int h)
{
    return ui_damage_overlap(ox, oy, ow, oh, x, y, w, h);
}

static void
norm_box(int x0, int y0, int x1, int y1, int *x, int *y, int *w, int *h)
{
    if (x0 > x1) {
        int t;
        t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y0 > y1) {
        int t;
        t = y0;
        y0 = y1;
        y1 = t;
    }
    *x = x0;
    *y = y0;
    *w = x1 - x0 + 1;
    *h = y1 - y0 + 1;
}

/* Composite every layer that intersects the rectangle, clipped to it.
 * The backbuffer keeps the pixels outside the clip. */
/* Window bodies are opaque. Shadows have transparent corners. */
static int
inside_window(int x, int y, int w, int h)
{
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; ++i) {
        const UiWindow *win = &g_ui.windows[i];

        if (win->in_use && x >= win->x && y >= win->y && x + w <= win->x + win->w
            && y + h <= win->y + win->h)
            return 1;
    }
    return 0;
}

static void
paint_region(int x, int y, int w, int h)
{
    int x2, y2;
    int mx, my, mw, mh;
    int sx, sy, sw, sh, menu_hit;

    x2 = x + w - 1;
    y2 = y + h - 1;
    ui_clip_push(x, y, x2, y2);
    ui_keyboard_begin_region(x, y, w, h);

    if (g_ui.fullscreen != NULL) {
        g_ui.fullscreen->draw_fullscreen(g_ui.fullscreen);
    } else {
        if (y2 >= UI_MENUBAR_H && !inside_window(x, y, w, h)) {
            ui_draw_desktop_in(x, y, w, h);
        }
        ui_draw_windows_in(x, y, w, h);
    }
    if (y < UI_MENUBAR_H && ui_menubar_visible(&g_ui)) {
        ui_draw_menubar();
    }
    if (g_ui.menu_open >= 0) {
        ui_menu_pulldown_rect(g_ui.menu_open, &mx, &my, &mw, &mh);
        menu_hit = overlay_hits(mx, my, mw + UI_SHADOW, mh + UI_SHADOW, x, y, w, h);
        if (!menu_hit && g_ui.menu_sub) {
            ui_menu_submenu_rect(&sx, &sy, &sw, &sh);
            menu_hit = overlay_hits(sx, sy, sw + UI_SHADOW, sh + UI_SHADOW, x, y, w, h);
        }
        if (menu_hit) {
            ui_draw_pulldown();
        }
    }
    /* Progress stays behind overwrite/error dialogs so Confirm remains readable. */
    if (g_ui.progress_open) {
        mx = g_ui.progress.x - UI_DIALOG_FRAME;
        my = g_ui.progress.y - UI_DIALOG_FRAME;
        mw = g_ui.progress.w + 2 * UI_DIALOG_FRAME + UI_SHADOW;
        mh = g_ui.progress.h + 2 * UI_DIALOG_FRAME + UI_SHADOW;
        if (overlay_hits(mx, my, mw, mh, x, y, w, h)) {
            ui_draw_progress();
        }
    }
    if (g_ui.modal.open && g_ui.modal.draw
        && (!g_ui.modal.hits || g_ui.modal.hits(x, y, w, h))) {
        g_ui.modal.draw();
    }
    /* Errors raised by a picker or its Help overlay cover the picker. */
    if (g_ui.dialog_open) {
        mx = g_ui.dialog.x - UI_DIALOG_FRAME;
        my = g_ui.dialog.y - UI_DIALOG_FRAME;
        mw = g_ui.dialog.w + 2 * UI_DIALOG_FRAME + UI_SHADOW;
        mh = g_ui.dialog.h + 2 * UI_DIALOG_FRAME + UI_SHADOW;
        if (overlay_hits(mx, my, mw, mh, x, y, w, h)) {
            ui_draw_dialog();
        }
    }
    ui_draw_overlay();
    ui_clip_pop();
}

static UiPaintTotals paint_totals;

void
ui_paint_totals(UiPaintTotals *totals)
{
    *totals = paint_totals;
}

static void
blit_region(GrContext *saved, int x, int y, int w, int h, int trace)
{
    unsigned long start;
    int mb, x2, y2;

    x2 = x + w - 1;
    y2 = y + h - 1;
    /* The outline is not in the backbuffer. Lift it, then put it back. */
    ui_outline_suspend();
    GrSetContext(saved);
    mb = GrMouseBlock(NULL, x, y, x2, y2);
    start = trace ? plat_msec() : 0;
    GrBitBlt(GrScreenContext(), x, y, g_ui.back, x, y, x2, y2, GrWRITE);
    if (trace) {
        paint_totals.transfer_ms += plat_msec() - start;
        paint_totals.pixels += (unsigned long)w * h;
        paint_totals.transfers++;
    }
    GrMouseUnBlock(mb);
    ui_outline_resume();
    GrSetContext(g_ui.back);
}

void
ui_frame(void)
{
    GrContext saved;
    UiDamage local[UI_DAMAGE_MAX];
    int n, i, all, reason, timing, trace;
    unsigned long started, paint_ms, blit_ms, area, stamp;

    if ((g_ui.hold_frames && !g_ui.dialog_open && !g_ui.progress_open
         && !g_ui.modal.open)
        || g_ui.back == NULL || !g_ui.dirty) {
        return;
    }
    if (g_ui.handlers.prepare_frame) {
        g_ui.handlers.prepare_frame();
    }
    /* Drawing and the meter itself stay out of the loop sample. */
    perf_loop_pause();
    ui_redraw_debug_hide();
    all = g_dmg.all;
    reason = g_dmg.reason;
    n = g_dmg.n;
    if (!all && n == 0) {
        all = 1;
        reason = UI_DAMAGE_FALLBACK;
    }
    if (!all) {
        for (i = 0; i < n; i++) {
            local[i] = g_dmg.r[i];
        }
    }
    ui_damage_reset(&g_dmg);
    g_ui.dirty = 0;

    paint_ms = blit_ms = area = 0;
    trace = plat_log_active();
    timing = trace || g_debug_redraw || perf_on();
    perf_prepare_paint();
    started = timing ? plat_msec() : 0;
    GrSaveContext(&saved);
    GrSetContext(g_ui.back);
    ui_clip_reset();
    if (all) {
        paint_region(0, 0, GrScreenX(), GrScreenY());
        stamp = timing ? plat_msec() : 0;
        paint_ms += stamp - started;
        blit_region(&saved, 0, 0, GrScreenX(), GrScreenY(), trace);
        blit_ms += timing ? plat_msec() - stamp : 0;
        area = (unsigned long)GrScreenX() * GrScreenY();
    } else {
        for (i = 0; i < n; i++) {
            started = timing ? plat_msec() : 0;
            paint_region(local[i].x, local[i].y, local[i].w, local[i].h);
            stamp = timing ? plat_msec() : 0;
            paint_ms += stamp - started;
            blit_region(&saved, local[i].x, local[i].y, local[i].w, local[i].h, trace);
            blit_ms += timing ? plat_msec() - stamp : 0;
            area += (unsigned long)local[i].w * local[i].h;
        }
    }
    ui_clip_reset();
    GrSetContext(&saved);
    ui_cursor_update(g_ui.mouse_x, g_ui.mouse_y);
    if (trace) {
        paint_totals.paint_ms += paint_ms;
    }
    if (perf_on()) {
        perf_add(PERF_PAINT, paint_ms);
        perf_add(PERF_BLIT, blit_ms);
    }
    if (g_debug_redraw) {
        static const char *reasons[] = {"partial",
                                        "explicit",
                                        "screen request",
                                        "coverage >=75%",
                                        "capacity + coverage",
                                        "dirty without regions"};
        g_debug_n = all ? 1 : n;
        g_debug_full = all;
        if (all) {
            g_debug_rect[0].x = g_debug_rect[0].y = 0;
            g_debug_rect[0].w = GrScreenX();
            g_debug_rect[0].h = GrScreenY();
        } else {
            memcpy(g_debug_rect, local, (size_t)n * sizeof(local[0]));
        }
        g_debug_frame++;
        g_debug_until = GrMsecTime() + 200;
        snprintf(g_debug_line[0], sizeof(g_debug_line[0]),
                 "Frame %lu  rects %d  area %lu%%  %s", g_debug_frame, g_debug_n,
                 area * 100 / ((unsigned long)GrScreenX() * GrScreenY()),
                 all ? "FULL" : "partial");
        snprintf(g_debug_line[1], sizeof(g_debug_line[1]),
                 "Paint %lums  copy %lums  %s", paint_ms, blit_ms,
                 reasons[all ? reason : UI_DAMAGE_NONE]);
    }
    if (g_debug_redraw || perf_on() || mem_on()) {
        ui_redraw_debug_show();
    }
    perf_loop_resume();
}

static int
desk_hit(int mx, int my)
{
    int i, x, y, w, h;

    for (i = 0; i < g_ui.ndesk; i++) {
        ui_icon_bounds(g_ui.desk[i].x, g_ui.desk[i].y, g_ui.desk[i].label, UI_SCREEN_W,
                       &x, &y, &w, &h);
        if (ui_in_rect(mx, my, x, y, w, h)) {
            return i;
        }
    }
    return -1;
}

static void
inval_closebox(const UiWindow *w)
{
    ui_invalidate(w->x + UI_FRAME + UI_CLOSEBOX_INSET, w->y + UI_FRAME + 3, UI_CLOSEBOX,
                  UI_CLOSEBOX);
}

static void
inval_zoombox(const UiWindow *w)
{
    if (w == NULL || !w->has_zoom) {
        return;
    }
    ui_invalidate(w->x + w->w - UI_FRAME - UI_ZOOMBOX_INSET - UI_ZOOMBOX,
                  w->y + UI_FRAME + 3, UI_ZOOMBOX, UI_ZOOMBOX);
}

/* Desktop becomes front. The previous window loses its title stripes. */
void
ui_focus_desktop(void)
{
    int prev;

    prev = g_ui.active_win;
    if (prev < 0) {
        return;
    }
    ui_window_end_fullscreen();
    g_ui.active_win = -1;
    if (prev < UI_MAX_WINDOWS && g_ui.windows[prev].in_use) {
        if (g_ui.windows[prev].deactivate) {
            g_ui.windows[prev].deactivate(&g_ui.windows[prev]);
        }
        ui_invalidate_window(&g_ui.windows[prev]);
    }
    ui_invalidate(0, 0, UI_SCREEN_W, UI_MENUBAR_H);
}

void
ui_window_toggle_fullscreen(UiWindow *w)
{
    if (w == NULL || !w->in_use || w->draw_fullscreen == NULL || ui_window_front() < 0
        || &g_ui.windows[g_ui.active_win] != w || g_ui.tracking != UI_TRACK_NONE) {
        return;
    }
    ui_menu_close();
    if (g_ui.fullscreen == w) {
        ui_window_end_fullscreen();
    } else {
        ui_dismiss_popups();
        g_ui.fullscreen = w;
        ui_mark_dirty();
    }
}

static void
desk_remember(unsigned char *was)
{
    int i;

    for (i = 0; i < g_ui.ndesk && i < UI_MAX_DESK_ICONS; i++) {
        was[i] = (unsigned char)g_ui.desk[i].selected;
    }
}

static void
desk_paint_delta(const unsigned char *was)
{
    int i;

    for (i = 0; i < g_ui.ndesk && i < UI_MAX_DESK_ICONS; i++) {
        if (was[i] != (unsigned char)g_ui.desk[i].selected) {
            ui_invalidate_icon_at(g_ui.desk[i].x, g_ui.desk[i].y, g_ui.desk[i].label,
                                  UI_SCREEN_W);
        }
    }
}

static void
desk_clear_flags(void)
{
    int i;

    for (i = 0; i < g_ui.ndesk; i++) {
        g_ui.desk[i].selected = 0;
    }
}

/* Shift ranges and Ctrl toggles, like folder selections. idx < 0 clears the desktop. */
static void
desk_apply(int idx, int shift, int ctrl)
{
    int i, a, b, t;
    unsigned char was[UI_MAX_DESK_ICONS];

    desk_remember(was);
    if (idx < 0 || idx >= g_ui.ndesk) {
        desk_clear_flags();
        g_ui.desk_anchor = -1;
        desk_paint_delta(was);
        return;
    }
    if (shift) {
        a = g_ui.desk_anchor;
        if (a < 0 || a >= g_ui.ndesk) {
            a = idx;
            g_ui.desk_anchor = idx;
        }
        b = idx;
        if (a > b) {
            t = a;
            a = b;
            b = t;
        }
        if (!ctrl) {
            desk_clear_flags();
        }
        for (i = a; i <= b; i++) {
            g_ui.desk[i].selected = 1;
        }
        if (g_ui.handlers.desktop_selected) {
            g_ui.handlers.desktop_selected();
        }
    } else if (ctrl) {
        g_ui.desk[idx].selected = !g_ui.desk[idx].selected;
        g_ui.desk_anchor = idx;
        if (g_ui.desk[idx].selected) {
            if (g_ui.handlers.desktop_selected) {
                g_ui.handlers.desktop_selected();
            }
        }
    } else {
        desk_clear_flags();
        g_ui.desk[idx].selected = 1;
        g_ui.desk_anchor = idx;
        if (g_ui.handlers.desktop_selected) {
            g_ui.handlers.desktop_selected();
        }
    }
    desk_paint_delta(was);
}

static void
desk_click_release(int moved)
{
    int idx;

    idx = g_desk_rel_idx;
    if (g_desk_rel == 0) {
        return;
    }
    g_desk_rel = 0;
    if (moved || idx < 0 || idx >= g_ui.ndesk) {
        return;
    }
    if (g_ui.desk[idx].selected) {
        desk_apply(idx, 0, 1);
    }
}

static int
is_scroll_hit(UiWindow *w, int mx, int my)
{
    int cx, cy, cw, ch;
    int vx, vy, vh, hy;
    if (!ui_window_has_scroll(w)) {
        return 0;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    ui_vscroll_rect(w, &vx, &vy, &vh);
    if (w->scroll_vertical_only) {
        return ui_in_rect(mx, my, vx, vy, UI_SCROLL_W, vh);
    }
    hy = w->y + w->h - UI_FRAME - UI_SCROLL_W;
    if (ui_in_rect(mx, my, vx, vy, UI_SCROLL_W, vh + UI_SCROLL_W)) {
        return 1;
    }
    if (ui_in_rect(mx, my, cx + w->footer_scroll_left, hy,
                   w->w - 2 * UI_FRAME - w->footer_scroll_left, UI_SCROLL_W)) {
        return 1;
    }
    return 0;
}

static UiWindow *
open_popup(void)
{
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (g_ui.windows[i].in_use && g_ui.windows[i].pop_open
            && ui_window_input_allowed(i)) {
            return &g_ui.windows[i];
        }
    }
    return NULL;
}

/* 1 when the point is in a list that hangs past the frame. */
static int
popup_hit(const UiWindow *w, int mx, int my)
{
    if (w == NULL || w->pop_w < 1 || w->pop_h < 1) {
        return 0;
    }
    return ui_in_rect(mx, my, w->pop_x, w->pop_y, w->pop_w, w->pop_h);
}

static void
deliver_press(UiWindow *w, int mx, int my, long t, int kbstat)
{
    GrEvent ev;

    if (w == NULL || w->event_content == NULL) {
        return;
    }
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = mx;
    ev.p3 = my;
    ev.time = t;
    ev.kbstat = kbstat;
    w->event_content(w, &ev);
}

static void
handle_mouse_down(int mx, int my, long t, int kbstat)
{
    int idx, dhit, front, shift, ctrl, cover, pidx;
    UiWindow *w;
    UiWindow *pop;

    shift = (kbstat & GRKBS_SHIFT) ? 1 : 0;
    ctrl = (kbstat & GRKBS_CTRL) ? 1 : 0;
    if (g_ui.dialog_open) {
        ui_dialog_press(mx, my, t, shift);
        return;
    }
    if (my < UI_MENUBAR_H || g_ui.menu_open >= 0) {
        ui_menu_press(mx, my);
        if (g_ui.menu_open >= 0 || my < UI_MENUBAR_H) {
            return;
        }
    }
    if (g_ui.fullscreen != NULL) {
        return;
    }

    /* A click on a list that hangs past the frame belongs to that
     * window, even when a lower window occupies the same pixels.
     * A window in front of the list still takes the click. */
    pop = open_popup();
    if (pop != NULL && popup_hit(pop, mx, my)) {
        cover = ui_window_at(mx, my);
        if (cover < 0 || &g_ui.windows[cover] == pop
            || g_ui.windows[cover].z < pop->z) {
            pidx = (int)(pop - g_ui.windows);
            ui_window_raise(pidx);
            if (g_ui.handlers.window_pressed) {
                g_ui.handlers.window_pressed(pop);
            }
            deliver_press(pop, mx, my, t, kbstat);
            return;
        }
    }
    /* A settings list consumes a click outside its window, the same
     * way the folder menu consumes a click outside itself. A hanging
     * list is not outside. */
    if (pop != NULL && !popup_hit(pop, mx, my)
        && !ui_in_rect(mx, my, pop->x, pop->y, pop->w, pop->h)) {
        ui_dismiss_popups();
        return;
    }

    idx = ui_window_at(mx, my);
    if (!ui_window_input_allowed(idx)) return;
    /* A window in front of the list takes the click. The list closes. */
    if (pop != NULL && (idx < 0 || &g_ui.windows[idx] != pop)) {
        ui_dismiss_popups();
        pop = NULL;
        if (idx < 0) {
            return;
        }
    }
    if (idx >= 0) {
        w = &g_ui.windows[idx];
        front = ui_window_front();
        ui_window_raise(idx);
        if (g_ui.handlers.window_pressed) {
            g_ui.handlers.window_pressed(w);
        }
        /* Title and close start a chrome gesture. Drop the list first. */
        if (pop != NULL && w == pop
            && (ui_hit_closebox(w, mx, my) || ui_hit_zoombox(w, mx, my)
                || ui_hit_title(w, mx, my) || ui_hit_growbox(w, mx, my))) {
            ui_dismiss_popups();
        }
        /* Hidden on a background window: the click only brings it forward. */
        if (front == idx && ui_hit_closebox(w, mx, my)) {
            g_ui.tracking = UI_TRACK_CLOSEBOX;
            g_ui.track_win = idx;
            inval_closebox(w);
            return;
        }
        if (front == idx && ui_hit_zoombox(w, mx, my)) {
            g_ui.tracking = UI_TRACK_ZOOMBOX;
            g_ui.track_win = idx;
            inval_zoombox(w);
            return;
        }
        if (ui_hit_growbox(w, mx, my)) {
            if (w->zoomed) {
                w->zoomed = 0;
            }
            g_ui.tracking = UI_TRACK_GROW;
            g_ui.track_win = idx;
            g_ui.track_wx = mx;
            g_ui.track_wy = my;
            grow_anchor(w, &g_ui.track_orig_w, &g_ui.track_orig_h);
            g_title_live = ui_live_drag();
            g_grow_nw = g_ui.track_orig_w;
            g_grow_nh = g_ui.track_orig_h;
            ui_outline_clear();
            return;
        }
        if (ui_hit_title(w, mx, my)
            || (front != idx
                && (ui_hit_closebox(w, mx, my) || ui_hit_zoombox(w, mx, my)))) {
            if (w->zoomed) {
                ui_window_unzoom_for_drag(w, mx, my);
            }
            g_ui.tracking = UI_TRACK_TITLE;
            g_ui.track_win = idx;
            g_ui.track_wx = mx - w->x;
            g_ui.track_wy = my - w->y;
            g_title_live = ui_live_drag();
            g_title_nx = w->x;
            g_title_ny = w->y;
            ui_outline_clear();
            return;
        }
        if (is_scroll_hit(w, mx, my)) {
            ui_scroll_press(w, mx, my);
            return;
        }
        if (w->event_content) {
            GrEvent ev;
            memset(&ev, 0, sizeof(ev));
            ev.type = GREV_MOUSE;
            ev.p1 = GRMOUSE_LB_PRESSED;
            ev.p2 = mx;
            ev.p3 = my;
            ev.time = t;
            ev.kbstat = kbstat;
            w->event_content(w, &ev);
        }
        return;
    }

    dhit = desk_hit(mx, my);
    if (dhit >= 0) {
        ui_focus_desktop();
        if (t - g_ui.last_click_time < (long)ui_dblclick_ms()
            && g_ui.last_click_icon == dhit && mx - g_ui.last_click_x < 6
            && mx - g_ui.last_click_x > -6) {
            g_desk_rel = 0;
            desk_apply(dhit, 0, 0);
            if (g_ui.handlers.desktop_open) {
                g_ui.handlers.desktop_open(dhit);
            }
        } else if (shift) {
            g_desk_rel = 0;
            desk_apply(dhit, 1, ctrl);
            g_ui.drag_from = -1;
            g_ui.track_wx = mx;
            g_ui.track_wy = my;
            g_ui.drag_moved = 0;
            g_ui.tracking = UI_TRACK_DRAG_ICON;
        } else if (ctrl && g_ui.desk[dhit].selected) {
            if (g_ui.handlers.desktop_selected) {
                g_ui.handlers.desktop_selected();
            }
            g_desk_rel = 1;
            g_desk_rel_idx = dhit;
            g_ui.drag_from = -1;
            g_ui.track_wx = mx;
            g_ui.track_wy = my;
            g_ui.drag_moved = 0;
            g_ui.tracking = UI_TRACK_DRAG_ICON;
        } else if (ctrl || !g_ui.desk[dhit].selected) {
            g_desk_rel = 0;
            desk_apply(dhit, 0, ctrl);
            g_ui.drag_from = -1;
            g_ui.track_wx = mx;
            g_ui.track_wy = my;
            g_ui.drag_moved = 0;
            g_ui.tracking = UI_TRACK_DRAG_ICON;
        } else {
            if (g_ui.handlers.desktop_selected) {
                g_ui.handlers.desktop_selected();
            }
            g_desk_rel = 0;
            g_ui.drag_from = -1;
            g_ui.track_wx = mx;
            g_ui.track_wy = my;
            g_ui.drag_moved = 0;
            g_ui.tracking = UI_TRACK_DRAG_ICON;
        }
        g_ui.last_click_time = t;
        g_ui.last_click_x = mx;
        g_ui.last_click_y = my;
        g_ui.last_click_icon = dhit;
        return;
    }

    ui_focus_desktop();
    g_desk_rel = 0;
    if (!shift && !ctrl) {
        desk_apply(-1, 0, 0);
    }
    /* Same rubber band as a folder icon view. track_win -1 is the desktop. */
    if (g_ui.ndesk <= 0) {
        return;
    }
    g_ui.tracking = UI_TRACK_MARQUEE;
    g_ui.track_win = -1;
    g_ui.track_orig_x = mx;
    g_ui.track_orig_y = my;
    g_ui.mouse_x = mx;
    g_ui.mouse_y = my;
    g_ui.drag_from = -1;
}

static void
forward_content(UiWindow *w, int type, int p1, int mx, int my)
{
    GrEvent ev;

    if (w == NULL || w->event_content == NULL) {
        return;
    }
    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.p1 = p1;
    ev.p2 = mx;
    ev.p3 = my;
    w->event_content(w, &ev);
}

static void
handle_mouse_up(int mx, int my)
{
    UiWindow *w;
    int idx;

    /* Remove the ghost before menus, dialogs, or the drop handle release. */
    if (g_ui.tracking == UI_TRACK_DRAG_ICON || g_ol_box != &g_ol_rect) {
        ui_outline_clear();
    }
    ui_scroll_arrow_up();
    if (g_ui.dialog_open) {
        ui_dialog_release(mx, my);
        return;
    }
    if (g_ui.tracking == UI_TRACK_MENU || g_ui.menu_open >= 0) {
        ui_menu_release(mx, my);
        return;
    }
    if (g_ui.tracking == UI_TRACK_CLOSEBOX) {
        int destroyed;
        destroyed = 0;
        w = &g_ui.windows[g_ui.track_win];
        if (w->in_use && ui_hit_closebox(w, mx, my)) {
            if (ui_close_window(g_ui.track_win)) {
                destroyed = 1;
            }
        }
        g_ui.tracking = UI_TRACK_NONE;
        if (!destroyed && w->in_use) {
            inval_closebox(w);
        }
        return;
    }
    if (g_ui.tracking == UI_TRACK_ZOOMBOX) {
        int zoomed;
        zoomed = 0;
        w = &g_ui.windows[g_ui.track_win];
        if (w->in_use && ui_hit_zoombox(w, mx, my)) {
            ui_window_zoom_toggle(w);
            zoomed = 1;
        }
        g_ui.tracking = UI_TRACK_NONE;
        if (!zoomed && w->in_use) {
            inval_zoombox(w);
        }
        return;
    }
    if (g_ui.tracking == UI_TRACK_TITLE) {
        if (!g_title_live) {
            commit_title_outline();
        }
        g_ui.tracking = UI_TRACK_NONE;
        return;
    }
    if (g_ui.tracking == UI_TRACK_GROW) {
        if (!g_title_live) {
            commit_grow_outline();
        }
        g_ui.tracking = UI_TRACK_NONE;
        return;
    }
    if (g_ui.tracking == UI_TRACK_SCROLL_V || g_ui.tracking == UI_TRACK_SCROLL_H) {
        ui_scroll_release();
        return;
    }
    if (g_ui.tracking == UI_TRACK_DRAG_ICON) {
        if (g_ui.handlers.drag_drop) {
            g_ui.handlers.drag_drop(mx, my, g_ui.kb_ctrl);
        } else {
            g_ui.tracking = UI_TRACK_NONE;
            g_ui.drag_from = -2;
            g_ui.drop_desk = -1;
        }
        desk_click_release(g_ui.drag_moved);
        return;
    }
    if (g_ui.tracking == UI_TRACK_MARQUEE) {
        ui_outline_clear();
        if (g_ui.handlers.marquee_end) {
            g_ui.handlers.marquee_end(mx, my);
        } else {
            g_ui.tracking = UI_TRACK_NONE;
        }
        return;
    }
    if (g_ui.tracking == UI_TRACK_CARET) {
        g_ui.tracking = UI_TRACK_NONE;
        return;
    }
    /* Modeless windows (Settings) track buttons themselves. Clear tracking
     * before the callback so a modal alert opened from the click does not
     * inherit the press. */
    if (!g_ui.dialog_open && g_ui.tracking == UI_TRACK_BTN) {
        idx = g_ui.track_win;
        g_ui.tracking = UI_TRACK_NONE;
        if (idx >= 0 && idx < UI_MAX_WINDOWS && g_ui.windows[idx].in_use) {
            ui_invalidate_window(&g_ui.windows[idx]);
            forward_content(&g_ui.windows[idx], GREV_MOUSE, GRMOUSE_LB_RELEASED, mx,
                            my);
        }
        return;
    }
}

/* Several desktop icons keep their spacing as the pointer moves.
 * One selected icon stays centered on the pointer, with its name under it.
 * Each icon contributes its outline. A folder window reports its own
 * outlines through drag_ghosts. */
static int
desk_drag_boxes(int mx, int my, UiBox *out, int max)
{
    int i, n, sel, dx, dy;

    if (out == NULL || max < 1) {
        return 0;
    }
    sel = 0;
    for (i = 0; i < g_ui.ndesk && i < UI_MAX_DESK_ICONS; i++) {
        if (g_ui.desk[i].selected) {
            sel++;
        }
    }
    if (sel < 1) {
        return 0;
    }
    if (sel == 1) {
        for (i = 0; i < g_ui.ndesk && i < UI_MAX_DESK_ICONS; i++) {
            if (!g_ui.desk[i].selected) {
                continue;
            }
            return ui_icon_ghost_boxes(out, max, mx - UI_ICON / 2, my - UI_ICON / 2,
                                       g_ui.desk[i].icon, 0, g_ui.desk[i].label);
        }
        return 0;
    }
    dx = mx - g_ui.track_wx;
    dy = my - g_ui.track_wy;
    n = 0;
    for (i = 0; i < g_ui.ndesk && i < UI_MAX_DESK_ICONS && n < max; i++) {
        if (!g_ui.desk[i].selected) {
            continue;
        }
        n += ui_icon_ghost_boxes(out + n, max - n, g_ui.desk[i].x + dx,
                                 g_ui.desk[i].y + dy, g_ui.desk[i].icon, 0,
                                 g_ui.desk[i].label);
    }
    return n;
}

static void
track_drag_outline(int mx, int my)
{
    UiBox *boxes;
    int i, n, sw, sh;

    ui_outline_suspend();
    if (g_ol_box == &g_ol_rect) {
        boxes = plat_block_alloc(UI_OUTLINE_MAX * sizeof(*boxes));
        if (boxes == NULL) {
            ui_outline_set(mx - UI_ICON / 2, my - UI_ICON / 2, UI_ICON + 1,
                           UI_ICON + 1);
            return;
        }
        g_ol_box = boxes;
    }

    n = 0;
    if (g_ui.handlers.drag_ghosts != NULL) {
        n = g_ui.handlers.drag_ghosts(mx, my, g_ol_box, UI_OUTLINE_MAX);
    }
    if (n < 2 && g_ui.drag_from < 0) {
        n = desk_drag_boxes(mx, my, g_ol_box, UI_OUTLINE_MAX);
    }
    if (n < 1) {
        g_ol_box[0] =
            (UiBox){mx - UI_ICON / 2, my - UI_ICON / 2, UI_ICON + 1, UI_ICON + 1, NULL};
        n = 1;
    }
    /* Compact in place, keeping partially visible shapes at their original
     * coordinates so clipping does not change the outline. */
    sw = GrScreenX();
    sh = GrScreenY();
    g_ol_n = 0;
    for (i = 0; i < n && i < UI_OUTLINE_MAX; i++) {
        boxes = &g_ol_box[i];
        if (ui_damage_overlap(0, 0, sw, sh, boxes->x, boxes->y, boxes->w, boxes->h)) {
            g_ol_box[g_ol_n++] = *boxes;
        }
    }
    ui_outline_resume();
}

/* Marquee and the drag ghost use the same screen outline as a title drag. */
static void
track_outline(void)
{
    int x, y, w, h;

    if (g_ui.back == NULL) {
        return;
    }
    if (g_ui.tracking == UI_TRACK_MARQUEE) {
        norm_box(g_ui.track_orig_x, g_ui.track_orig_y, g_ui.mouse_x, g_ui.mouse_y, &x,
                 &y, &w, &h);
        ui_outline_set(x, y, w, h);
        return;
    }
    if (g_ui.tracking == UI_TRACK_DRAG_ICON && g_ui.drag_moved) {
        track_drag_outline(g_ui.mouse_x, g_ui.mouse_y);
        return;
    }
    if (g_ui.tracking == UI_TRACK_DRAG_ICON) {
        ui_outline_clear();
    }
}

static void
handle_mouse_move(int mx, int my)
{
    UiWindow *w;
    UiWindow *pop;
    int nx, ny, nw, nh;
    if (g_ui.dialog_open) {
        ui_dialog_move(mx, my);
        return;
    }
    if (g_ui.tracking == UI_TRACK_MENU || g_ui.menu_open >= 0) {
        ui_menu_move(mx, my);
        return;
    }
    if (g_ui.tracking == UI_TRACK_DRAG_ICON) {
        g_ui.mouse_x = mx;
        g_ui.mouse_y = my;
        if (g_ui.handlers.drag_update) {
            g_ui.handlers.drag_update(mx, my);
        }
        track_outline();
        return;
    }
    if (!g_ui.dialog_open && g_ui.tracking == UI_TRACK_BTN) {
        if (g_ui.track_win >= 0 && g_ui.track_win < UI_MAX_WINDOWS) {
            w = &g_ui.windows[g_ui.track_win];
            if (w->in_use) {
                g_ui.mouse_x = mx;
                g_ui.mouse_y = my;
                forward_content(w, GREV_MMOVE, 0, mx, my);
            }
        }
        return;
    }
    /* Hover the open list after the button has been released. Tracking
     * stays clear so the idle loop can still wait. */
    if (g_ui.tracking == UI_TRACK_NONE) {
        pop = open_popup();
        if (pop != NULL && pop->event_content != NULL) {
            g_ui.mouse_x = mx;
            g_ui.mouse_y = my;
            forward_content(pop, GREV_MMOVE, 0, mx, my);
            return;
        }
    }
    /* Desktop marquee uses track_win -1, so this runs before that check. */
    if (g_ui.tracking == UI_TRACK_MARQUEE) {
        g_ui.mouse_x = mx;
        g_ui.mouse_y = my;
        if (g_ui.handlers.marquee_update) {
            g_ui.handlers.marquee_update(mx, my);
        }
        track_outline();
        return;
    }
    if (g_ui.track_win < 0 || g_ui.track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &g_ui.windows[g_ui.track_win];
    if (!w->in_use) {
        return;
    }
    g_ui.mouse_x = mx;
    g_ui.mouse_y = my;
    if (g_ui.tracking == UI_TRACK_CLOSEBOX) {
        inval_closebox(w);
        return;
    }
    if (g_ui.tracking == UI_TRACK_ZOOMBOX) {
        inval_zoombox(w);
        return;
    }
    if (g_ui.tracking == UI_TRACK_CARET) {
        forward_content(w, GREV_MMOVE, 0, mx, my);
        return;
    }
    if (g_ui.tracking == UI_TRACK_TITLE) {
        int ox, oy;
        title_drag_pos(mx, my, &nx, &ny);
        if (!g_title_live) {
            g_title_nx = nx;
            g_title_ny = ny;
            if (nx == w->x && ny == w->y) {
                ui_outline_clear();
            } else {
                ui_outline_set(nx, ny, w->w, w->h);
            }
            return;
        }
        ox = w->x;
        oy = w->y;
        w->x = nx;
        w->y = ny;
        if (ox != nx || oy != ny) {
            ui_invalidate(ox, oy, w->w + UI_SHADOW, w->h + UI_SHADOW);
            ui_invalidate_window(w);
        }
    } else if (g_ui.tracking == UI_TRACK_GROW) {
        int ow, oh, uw, uh;
        grow_size(w, mx, my, &nw, &nh);
        if (!g_title_live) {
            g_grow_nw = nw;
            g_grow_nh = nh;
            if (nw == w->w && nh == w->h) {
                ui_outline_clear();
            } else {
                ui_outline_set(w->x, w->y, nw, nh);
            }
            return;
        }
        ow = w->w;
        oh = w->h;
        w->w = nw;
        w->h = nh;
        if (ow != nw || oh != nh) {
            uw = ow > nw ? ow : nw;
            uh = oh > nh ? oh : nh;
            ui_invalidate(w->x, w->y, uw + UI_SHADOW, uh + UI_SHADOW);
        }
    } else if (g_ui.tracking == UI_TRACK_SCROLL_V
               || g_ui.tracking == UI_TRACK_SCROLL_H) {
        ui_scroll_move(mx, my);
    }
}

int
ui_filter_event(GrEvent *ev)
{
    return g_ui.handlers.event_filter ? g_ui.handlers.event_filter(ev) : 0;
}

void
ui_pointer_position(int mx, int my)
{
    int was_visible;

    was_visible = ui_menubar_visible(&g_ui);
    g_ui.mouse_x = mx;
    g_ui.mouse_y = my;
    if (was_visible != ui_menubar_visible(&g_ui)) {
        ui_invalidate(0, 0, UI_SCREEN_W, UI_MENUBAR_H);
    }
}

/* Slot order stays stable when raising a window changes its z-order. */
static int
switch_window(GrEvent *ev)
{
    int i, idx, step;
    long k;

    k = ev->p1;
    if (k != GrKey_Control_Tab && k != GrKey_Alt_Tab
        && !((k == GrKey_BackTab || k == GrKey_Tab) && (ev->kbstat & GRKBS_ALT))
        && !(k == GrKey_BackTab && (ev->kbstat & GRKBS_CTRL))) {
        return 0;
    }
    if (g_ui.dialog_open || g_ui.modal.open || g_ui.progress_open
        || g_ui.tracking != UI_TRACK_NONE) {
        return 1;
    }
    step = (ev->kbstat & GRKBS_SHIFT) || k == GrKey_BackTab ? -1 : 1;
    idx = g_ui.active_win;
    if (idx < 0 || idx >= UI_MAX_WINDOWS) {
        idx = step > 0 ? UI_MAX_WINDOWS - 1 : 0;
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        idx = (idx + step + UI_MAX_WINDOWS) % UI_MAX_WINDOWS;
        if (g_ui.windows[idx].in_use && ui_window_input_allowed(idx)) {
            ui_dismiss_popups();
            ui_menu_close();
            ui_window_raise(idx);
            break;
        }
    }
    return 1;
}

void
ui_dispatch(GrEvent *ev)
{
    int mx, my, front;

    /* Incremental jobs yield to the main loop with progress still open.
     * Keep any confirmation dialog above progress interactive. */
    if (g_ui.progress_open && !g_ui.dialog_open && ev->type != GREV_EXPOSE) {
        ui_progress_dispatch(ev);
        return;
    }
    if (ui_filter_event(ev)) return;
    if (ev->type == GREV_WMEND) {
        if (g_ui.handlers.request_quit) {
            g_ui.handlers.request_quit();
        }
        return;
    }
    if (ev->type == GREV_EXPOSE) {
        if (ev->kbstat == 0) {
            ui_mark_dirty();
        }
        return;
    }
    if (ev->type == GREV_KEY) {
        if (ui_perf_key(ev) || ui_mem_key(ev)) {
            return;
        }
        if (!ui_keyboard_accept(ev)) {
            return;
        }
        if (g_debug_redraw && ev->p1 == GrKey_F12) {
            ui_mark_dirty();
            return;
        }
        ui_keyboard_activity();
        g_ui.kb_ctrl = (ev->kbstat & GRKBS_CTRL) ? 1 : 0;
        g_ui.kb_shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
        if (switch_window(ev)) {
            return;
        }
        if (g_ui.dialog_open) {
            ui_dialog_handle_key(ev);
            return;
        }
        if (ui_window_capture_key(ev)) {
            return;
        }
        if (g_ui.fullscreen != NULL && !g_ui.kb_ctrl
            && (ev->p1 == GrKey_Escape || ev->p1 == 27)) {
            ui_menu_close();
            ui_window_end_fullscreen();
            return;
        }
        if (ui_menu_handle_key(ev)) {
            return;
        }
        front = g_ui.active_win;
        if (front >= 0 && front < UI_MAX_WINDOWS && ui_window_input_allowed(front)
            && g_ui.windows[front].in_use && g_ui.windows[front].event_content
            && g_ui.windows[front].event_content(&g_ui.windows[front], ev)) {
            return;
        }
        if (g_ui.handlers.key) {
            g_ui.handlers.key(ev);
        }
        return;
    }
    if (ev->type == GREV_MOUSE) {
        mx = (int)ev->p2;
        my = (int)ev->p3;
        g_ui.kb_ctrl = (ev->kbstat & GRKBS_CTRL) ? 1 : 0;
        g_ui.kb_shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
        ui_pointer_position(mx, my);
        if (ui_wheel_dispatch(ev)) {
            ui_cursor_update(mx, my);
            return;
        }
        if (ev->p1 >= GRMOUSE_LB_PRESSED && ev->p1 <= GRMOUSE_RB_RELEASED
            && ui_window_pointer_event(ev)) {
            ui_cursor_update(mx, my);
            return;
        }
        if (ev->p1 == GRMOUSE_LB_PRESSED) {
            ui_keyboard_activity();
            handle_mouse_down(mx, my, ev->time, ev->kbstat);
        } else if (ev->p1 == GRMOUSE_LB_RELEASED) {
            handle_mouse_up(mx, my);
        }
        ui_cursor_update(mx, my);
        return;
    }
    if (ev->type == GREV_MMOVE) {
        mx = (int)ev->p2;
        my = (int)ev->p3;
        ui_pointer_position(mx, my);
        if (!ui_window_pointer_event(ev)) {
            handle_mouse_move(mx, my);
        }
        ui_cursor_update(mx, my);
        return;
    }
}

void
ui_dispatch_overlay(GrEvent *ev)
{
    int previous;

    previous = g_ui.modal_input_suspended;
    g_ui.modal_input_suspended = 1;
    ui_dispatch(ev);
    g_ui.modal_input_suspended = previous;
}
