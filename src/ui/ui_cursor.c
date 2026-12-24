#include <string.h>
#include "ui/finderui.h"
#include "cursors_data.h"
#include "platform/plat_input.h"

#define UI_CUR_N  5
static GrCursor *g_cur[UI_CUR_N];
static int g_ready;
static int g_kind = -1;
static int g_blank;
static int g_wait;
static int g_idle_hidden;
static int g_idle_x, g_idle_y;
static unsigned long g_idle_since;
/* 1 while begin_io is holding a busy cursor. */
static int g_io;
static void cursor_draw(UiCursorKind k);
static UiCursorKind busy_cursor(void);

static void
fallback_arrow(void)
{
    GrMouseEraseCursor();
    /* Hardware colors. Dark mode must not invert the pointer. */
    GrMouseSetInternalCursor(GR_MCUR_TYPE_ARROW, ui_hw_black(), ui_hw_white());
    GrMouseDisplayCursor();
}

int
ui_cursors_init(void)
{
    GrColor cols[3];

    if (g_ready) {
        return 1;
    }
    cols[0] = 2;
    /* Pixel 1 is the fill and pixel 2 is the ink. Both stay the
     * colors captured before a dark-mode swap. */
    cols[1] = ui_hw_white();
    cols[2] = ui_hw_black();
    g_cur[UI_CUR_NORMAL] = GrBuildCursor(
        finder_cur_normal, FINDER_CUR_NORMAL_W, FINDER_CUR_NORMAL_W,
        FINDER_CUR_NORMAL_H, FINDER_CUR_NORMAL_HOTX, FINDER_CUR_NORMAL_HOTY, cols);
    g_cur[UI_CUR_WAIT] = GrBuildCursor(
        finder_cur_wait, FINDER_CUR_WAIT_W, FINDER_CUR_WAIT_W, FINDER_CUR_WAIT_H,
        FINDER_CUR_WAIT_HOTX, FINDER_CUR_WAIT_HOTY, cols);
    g_cur[UI_CUR_IBEAM] = GrBuildCursor(
        finder_cur_ibeam, FINDER_CUR_IBEAM_W, FINDER_CUR_IBEAM_W, FINDER_CUR_IBEAM_H,
        FINDER_CUR_IBEAM_HOTX, FINDER_CUR_IBEAM_HOTY, cols);
    g_cur[UI_CUR_PROGRESS] =
        GrBuildCursor(finder_cur_progress, FINDER_CUR_PROGRESS_W, FINDER_CUR_PROGRESS_W,
                      FINDER_CUR_PROGRESS_H, FINDER_CUR_PROGRESS_HOTX,
                      FINDER_CUR_PROGRESS_HOTY, cols);
    g_cur[UI_CUR_HAND] = GrBuildCursor(
        finder_cur_hand, FINDER_CUR_HAND_W, FINDER_CUR_HAND_W, FINDER_CUR_HAND_H,
        FINDER_CUR_HAND_HOTX, FINDER_CUR_HAND_HOTY, cols);
    if (g_cur[UI_CUR_NORMAL] == NULL || g_cur[UI_CUR_WAIT] == NULL
        || g_cur[UI_CUR_IBEAM] == NULL || g_cur[UI_CUR_PROGRESS] == NULL
        || g_cur[UI_CUR_HAND] == NULL) {
        ui_cursors_shutdown();
        return 0;
    }
    g_ready = 1;
    return 1;
}

void
ui_cursors_shutdown(void)
{
    int i;

    GrMouseEraseCursor();
    GrMouseSetInternalCursor(GR_MCUR_TYPE_ARROW, ui_hw_black(), ui_hw_white());
    for (i = 0; i < UI_CUR_N; i++) {
        if (g_cur[i] != NULL) {
            GrDestroyCursor(g_cur[i]);
            g_cur[i] = NULL;
        }
    }
    plat_mouse_driver_show();
    g_ready = 0;
    g_kind = -1;
    g_blank = 0;
    g_wait = 0;
    g_idle_hidden = 0;
    g_io = 0;
}

void
ui_cursors_rebuild(void)
{
    ui_cursors_shutdown();
    if (!ui_cursors_init()) {
        fallback_arrow();
        return;
    }
    ui_cursor_set(UI_CUR_NORMAL);
}

void
ui_cursor_blank(int blank)
{
    g_blank = blank;
    if (blank) {
        plat_mouse_driver_hide();
        GrMouseEraseCursor();
    } else {
        plat_mouse_driver_show();
        g_idle_hidden = 0;
        cursor_draw(UI_CUR_NORMAL);
    }
    plat_cursor_present();
}

/* A visible progress panel uses the combined arrow/busy cursor. */
static UiCursorKind
busy_cursor(void)
{
    if (ui_get()->progress_open) {
        return UI_CUR_PROGRESS;
    }
    return UI_CUR_WAIT;
}

static void
cursor_draw(UiCursorKind k)
{
    if (!g_ready || k < 0 || k >= UI_CUR_N || g_cur[k] == NULL) {
        fallback_arrow();
        g_kind = (int)k;
        return;
    }
    GrMouseEraseCursor();
    GrMouseSetCursor(g_cur[k]);
    GrMouseDisplayCursor();
    g_kind = (int)k;
}

void
ui_cursor_set(UiCursorKind k)
{
    if ((int)k == g_kind) {
        return;
    }
    cursor_draw(k);
}

void
ui_cursor_begin_wait(void)
{
    int first;

    first = (g_wait == 0);
    g_wait++;
    if (first) {
        plat_mouse_driver_hide();
    }
    /* Draw even when the kind is already this cursor. A full-screen
     * blit can have restored the arrow pixels without changing g_kind. */
    cursor_draw(busy_cursor());
    if (first) {
        plat_cursor_present();
    }
}

void
ui_cursor_end_wait(void)
{
    UiState *ui;

    if (g_wait > 0) {
        g_wait--;
    }
    if (g_wait > 0) {
        return;
    }
    ui = ui_get();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    /* Showing a driver cursor can paint its arrow. Put ours back. */
    if (!g_blank && !g_idle_hidden && plat_mouse_driver_show() && g_kind >= 0) {
        cursor_draw((UiCursorKind)g_kind);
    }
}

void
ui_cursor_begin_io(unsigned long nbytes)
{
    if (nbytes < UI_IO_WAIT_BYTES || g_io) {
        return;
    }
    g_io = 1;
    ui_cursor_begin_wait();
}

void
ui_cursor_end_io(void)
{
    if (!g_io) {
        return;
    }
    g_io = 0;
    ui_cursor_end_wait();
}

UiCursorKind
ui_cursor_at(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    int idx, i, cx, cy, cw, ch;

    ui = ui_get();
    if (ui->dialog_open) {
        return ui_dialog_ibeam(mx, my) ? UI_CUR_IBEAM : UI_CUR_NORMAL;
    }
    if (ui->progress_open || g_wait > 0) {
        return busy_cursor();
    }
    if (ui->fullscreen != NULL) {
        return ui->modal.open && !ui->modal_input_suspended && ui->modal.cursor
                   ? ui->modal.cursor(mx, my)
                   : UI_CUR_NORMAL;
    }
    idx = ui_window_at(mx, my);
    /* Hanging lists cover the window beneath them, including document
     * text. Respect a later window that covers the list. */
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (w->in_use && w->pop_open && w->pop_w > 0 && w->pop_h > 0
            && ui_window_input_allowed(i)
            && ui_in_rect(mx, my, w->pop_x, w->pop_y, w->pop_w, w->pop_h)
            && (idx < 0 || ui->windows[idx].z <= w->z)) {
            return UI_CUR_NORMAL;
        }
    }
    if (ui->modal.open && !ui->modal_input_suspended
        && !(idx >= 0 && idx == ui->overlay_win && idx == ui->active_win)) {
        return ui->modal.cursor ? ui->modal.cursor(mx, my) : UI_CUR_NORMAL;
    }
    if (ui->tracking == UI_TRACK_CARET) {
        return UI_CUR_IBEAM;
    }
    if (ui->menu_open >= 0 || my < UI_MENUBAR_H) {
        return UI_CUR_NORMAL;
    }
    if (idx >= 0 && ui_window_input_allowed(idx)) {
        w = &ui->windows[idx];
        if (w->in_use && w->cursor_at) return w->cursor_at(w, mx, my);
        if (w->in_use && w->ibeam_at) {
            return w->ibeam_at(w, mx, my) ? UI_CUR_IBEAM : UI_CUR_NORMAL;
        }
        if (w->in_use && w->content_cursor != UI_CUR_NORMAL) {
            ui_window_content_rect(w, &cx, &cy, &cw, &ch);
            if (ui_in_rect(mx, my, cx, cy, cw, ch)) {
                return w->content_cursor;
            }
        }
    }
    return UI_CUR_NORMAL;
}

void
ui_cursor_fullscreen_idle(unsigned long ms)
{
    UiState *ui;

    ui = ui_get();
    ui->fullscreen_pointer_idle_ms = ui->fullscreen != NULL ? ms : 0;
    g_idle_x = ui->mouse_x;
    g_idle_y = ui->mouse_y;
    g_idle_since = (unsigned long)ui_now_ms();
    ui_cursor_update(g_idle_x, g_idle_y);
}

long
ui_cursor_idle_wake(long until_ms)
{
    unsigned long ms, deadline;

    ms = ui_get()->fullscreen_pointer_idle_ms;
    if (ms == 0 || g_blank || g_wait > 0 || g_kind != UI_CUR_NORMAL || g_idle_hidden) {
        return until_ms;
    }
    deadline = g_idle_since + ms;
    return (long)(deadline - (unsigned long)until_ms) < 0 ? (long)deadline : until_ms;
}

void
ui_cursor_update(int mx, int my)
{
    UiCursorKind kind;
    unsigned long ms, now;

    if (g_blank) {
        return;
    }
    ms = ui_get()->fullscreen_pointer_idle_ms;
    kind = ui_cursor_at(mx, my);
    if (ms != 0) {
        now = (unsigned long)ui_now_ms();
        if (mx != g_idle_x || my != g_idle_y) {
            g_idle_x = mx;
            g_idle_y = my;
            g_idle_since = now;
        }
        if (kind == UI_CUR_NORMAL && g_wait == 0 && now - g_idle_since >= ms) {
            if (!g_idle_hidden || GrMouseCursorIsDisplayed()) {
                plat_mouse_driver_hide();
                GrMouseEraseCursor();
                g_idle_hidden = 1;
                plat_cursor_present();
            }
            return;
        }
    }
    if (g_idle_hidden) {
        g_idle_hidden = 0;
        if (g_wait == 0) {
            plat_mouse_driver_show();
        }
        cursor_draw(kind);
    } else {
        ui_cursor_set(kind);
    }
}
