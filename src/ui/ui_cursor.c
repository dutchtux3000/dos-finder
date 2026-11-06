#include <string.h>
#include "ui/finderui.h"
#include "cursors_data.h"
#ifdef __DJGPP__
#include <dpmi.h>
#endif

#define UI_CUR_N  4
/* delay(0) returns before the busy sprite is scanned out. One frame
 * lets it reach the glass before a blocking read or write. */
#define CURSOR_PRESENT_MS 20

static GrCursor *g_cur[UI_CUR_N];
static int g_ready;
static int g_kind = -1;
static int g_wait;
/* 1 while begin_io is holding a busy cursor. */
static int g_io;
#ifdef __DJGPP__
static int g_mouse_hidden;
#endif

static void dos_mouse_hide(void);
static void dos_mouse_show(void);
static void cursor_present(void);
static void cursor_draw(UiCursorKind k);
static UiCursorKind busy_cursor(void);

static void
fallback_arrow(void)
{
    GrMouseEraseCursor();
    GrMouseSetInternalCursor(GR_MCUR_TYPE_ARROW, GrBlack(), GrWhite());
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
    cols[1] = GrWhite();
    cols[2] = GrBlack();
    g_cur[UI_CUR_NORMAL] = GrBuildCursor(
        finder_cur_normal,
        FINDER_CUR_NORMAL_W,
        FINDER_CUR_NORMAL_W,
        FINDER_CUR_NORMAL_H,
        FINDER_CUR_NORMAL_HOTX,
        FINDER_CUR_NORMAL_HOTY,
        cols);
    g_cur[UI_CUR_WAIT] = GrBuildCursor(
        finder_cur_wait,
        FINDER_CUR_WAIT_W,
        FINDER_CUR_WAIT_W,
        FINDER_CUR_WAIT_H,
        FINDER_CUR_WAIT_HOTX,
        FINDER_CUR_WAIT_HOTY,
        cols);
    g_cur[UI_CUR_IBEAM] = GrBuildCursor(
        finder_cur_ibeam,
        FINDER_CUR_IBEAM_W,
        FINDER_CUR_IBEAM_W,
        FINDER_CUR_IBEAM_H,
        FINDER_CUR_IBEAM_HOTX,
        FINDER_CUR_IBEAM_HOTY,
        cols);
    g_cur[UI_CUR_PROGRESS] = GrBuildCursor(
        finder_cur_progress,
        FINDER_CUR_PROGRESS_W,
        FINDER_CUR_PROGRESS_W,
        FINDER_CUR_PROGRESS_H,
        FINDER_CUR_PROGRESS_HOTX,
        FINDER_CUR_PROGRESS_HOTY,
        cols);
    if (g_cur[UI_CUR_NORMAL] == NULL
        || g_cur[UI_CUR_WAIT] == NULL
        || g_cur[UI_CUR_IBEAM] == NULL
        || g_cur[UI_CUR_PROGRESS] == NULL) {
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
    GrMouseSetInternalCursor(GR_MCUR_TYPE_ARROW, GrBlack(), GrWhite());
    for (i = 0; i < UI_CUR_N; i++) {
        if (g_cur[i] != NULL) {
            GrDestroyCursor(g_cur[i]);
            g_cur[i] = NULL;
        }
    }
    dos_mouse_show();
    g_ready = 0;
    g_kind = -1;
    g_wait = 0;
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

static void
dos_mouse_hide(void)
{
#ifdef __DJGPP__
    __dpmi_regs r;

    /* The DOS mouse driver redraws its arrow from the mouse interrupt.
     * Hide it for the wait so that sprite cannot cover ours during a
     * blocking read. GrMouseDetect does not reset the driver once
     * GrEventInit has run. */
    if (g_mouse_hidden || !GrMouseDetect()) {
        return;
    }
    memset(&r, 0, sizeof(r));
    r.x.ax = 2;
    __dpmi_int(0x33, &r);
    g_mouse_hidden = 1;
#endif
}

static void
dos_mouse_show(void)
{
#ifdef __DJGPP__
    __dpmi_regs r;

    if (!g_mouse_hidden || !GrMouseDetect()) {
        return;
    }
    memset(&r, 0, sizeof(r));
    r.x.ax = 1;
    __dpmi_int(0x33, &r);
    g_mouse_hidden = 0;
#endif
}

static void
cursor_present(void)
{
#ifdef __DJGPP__
    /* GrSleep(0) is delay(0): the while loop never runs, so the
     * sprite stays in video memory and the previous arrow is what
     * the display still shows when read() blocks. */
    GrSleep(CURSOR_PRESENT_MS);
#else
    /* X11 GrSleep calls XFlush, including for 0. */
    GrSleep(0);
#endif
}

void
ui_cursor_blank(int blank)
{
    if (blank) {
        dos_mouse_hide();
        GrMouseEraseCursor();
    } else {
        dos_mouse_show();
        cursor_draw(UI_CUR_NORMAL);
    }
    cursor_present();
}

/* Copy, move, delete, extract, and compress keep the arrow with a
 * small hourglass so Cancel stays obvious. Other busy work uses the
 * hourglass alone. */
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
        dos_mouse_hide();
    }
    /* Draw even when the kind is already this cursor. A full-screen
     * blit can have restored the arrow pixels without changing g_kind. */
    cursor_draw(busy_cursor());
    if (first) {
        cursor_present();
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
#ifdef __DJGPP__
    /* Showing the driver cursor paints its arrow. Put ours back. */
    {
        int kind;
        kind = g_kind;
        dos_mouse_show();
        if (kind >= 0) {
            cursor_draw((UiCursorKind)kind);
        }
    }
#endif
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

void
ui_cursor_update(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    int idx, cx, cy, cw, ch;

    ui = ui_get();
    if (ui->dialog_open) {
        if (ui_dialog_ibeam(mx, my)) {
            ui_cursor_set(UI_CUR_IBEAM);
        } else {
            ui_cursor_set(UI_CUR_NORMAL);
        }
        return;
    }
    if (ui->progress_open || g_wait > 0) {
        ui_cursor_set(busy_cursor());
        return;
    }
#ifndef FINDER_INSTALL
    if (ui->picker_open) {
        if (ui_picker_ibeam(mx, my)) {
            ui_cursor_set(UI_CUR_IBEAM);
        } else {
            ui_cursor_set(UI_CUR_NORMAL);
        }
        return;
    }
#endif
    if (ui->tracking == UI_TRACK_CARET) {
        ui_cursor_set(UI_CUR_IBEAM);
        return;
    }
    if (ui->menu_open >= 0 || my < UI_MENUBAR_H) {
        ui_cursor_set(UI_CUR_NORMAL);
        return;
    }
    idx = ui_window_at(mx, my);
    if (idx >= 0) {
        w = &ui->windows[idx];
        if (w->in_use && w->ibeam_at && w->ibeam_at(w, mx, my)) {
            ui_cursor_set(UI_CUR_IBEAM);
            return;
        }
        if (w->in_use && (w->kind == UI_WK_DOCUMENT || w->kind == UI_WK_TEXT)) {
            ui_window_content_rect(w, &cx, &cy, &cw, &ch);
            if (ui_in_rect(mx, my, cx, cy, cw, ch)) {
                ui_cursor_set(UI_CUR_IBEAM);
                return;
            }
        }
    }
    ui_cursor_set(UI_CUR_NORMAL);
}
