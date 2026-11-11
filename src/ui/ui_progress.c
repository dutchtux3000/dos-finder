#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "ui/progress_fill.h"
#include "fs/fs.h"

#define PROG_PAD_X     12
#define PROG_PAD_TOP   8
#define PROG_LINE_H    18
#define PROG_GAP       8
#define PROG_PAD_BOT   10

static void
copy_path(char *dst, const char *src)
{
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, UI_PATH_N - 1);
    dst[UI_PATH_N - 1] = '\0';
}

static void
copy_title(char *dst, const char *title)
{
    if (title == NULL) {
        return;
    }
    strncpy(dst, title, 15);
    dst[15] = '\0';
}

/* Copy and Move keep a From line and a To line. Delete, Discovering,
 * and a picture open have one second line, so the window is one row
 * shorter. */
static int
progress_lines(const UiProgress *p)
{
    if (p->loading || p->discovering || strcmp(p->title, "Delete") == 0) {
        return 2;
    }
    return 3;
}

static int
progress_height(const UiProgress *p)
{
    return PROG_PAD_TOP + progress_lines(p) * PROG_LINE_H
        + PROG_GAP + UI_BTN_H + PROG_PAD_BOT;
}

static void
progress_place(UiProgress *p)
{
    p->w = UI_PROGRESS_W;
    p->h = progress_height(p);
    p->x = (UI_SCREEN_W - UI_PROGRESS_W) / 2;
    p->y = UI_PROGRESS_Y;
}

static void
progress_outer(const UiProgress *p, int *x, int *y, int *w, int *h)
{
    *x = p->x - UI_DIALOG_FRAME;
    *y = p->y - UI_DIALOG_FRAME;
    *w = p->w + 2 * UI_DIALOG_FRAME + UI_SHADOW;
    *h = p->h + 2 * UI_DIALOG_FRAME + UI_SHADOW;
}

static void
progress_inval_now(void)
{
    int x, y, w, h;

    progress_outer(&ui_get()->progress, &x, &y, &w, &h);
    ui_invalidate(x, y, w, h);
}

static void
progress_bar_row(const UiProgress *p, int *barx, int *bary, int *barw,
                 int *btnx, int *btny)
{
    int row;

    row = p->y + p->h - PROG_PAD_BOT - UI_BTN_H;
    *btnx = p->x + p->w - PROG_PAD_X - UI_BTN_W;
    *btny = row;
    *barx = p->x + PROG_PAD_X;
    *bary = row + (UI_BTN_H - UI_PROGRESS_BAR_H) / 2;
    *barw = *btnx - PROG_GAP - *barx;
    if (*barw < 4) {
        *barw = 4;
    }
}

static int
hit_cancel(UiProgress *p, int mx, int my)
{
    int barx, bary, barw, btnx, btny;

    progress_bar_row(p, &barx, &bary, &barw, &btnx, &btny);
    return ui_in_rect(mx, my, btnx, btny, UI_BTN_W, UI_BTN_H);
}

static void
progress_event(UiState *ui, const GrEvent *ev)
{
    if (ui->progress.cancel_off) {
        return;
    }
    if (ev->type == GREV_KEY && (ev->p1 == GrKey_Escape || ev->p1 == 27)) {
        ui->progress.cancelled = 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        if (hit_cancel(&ui->progress, (int)ev->p2, (int)ev->p3)) {
            ui->progress.cancelled = 1;
        }
    }
    if (ev->type == GREV_WMEND) {
        ui->progress.cancelled = 1;
    }
}

static const char *
progress_verb(const UiProgress *p)
{
    if (p->discovering) {
        return "Discovering";
    }
    if (strcmp(p->title, "Move") == 0) {
        return "Moving";
    }
    if (strcmp(p->title, "Delete") == 0) {
        return "Deleting";
    }
    if (strcmp(p->title, "Extract") == 0) {
        return "Extracting";
    }
    if (strcmp(p->title, "Compress") == 0) {
        return "Compressing";
    }
    return "Copying";
}

static void
fit_end(char *s, int max_px)
{
    int n;

    n = (int)strlen(s);
    while (n > 1 && ui_text_width(s) > max_px) {
        n--;
        s[n] = '\0';
        if (n > 3) {
            s[n - 3] = '.';
            s[n - 2] = '.';
            s[n - 1] = '.';
        }
    }
}

/* Picture-load Cancel while this step cannot stop. The face is dotted
 * the same way as disabled text, without changing ui_draw_button. */
static void
draw_disabled_cancel(int x, int y)
{
    int i, j;

    ui_draw_button(x, y, UI_BTN_W, UI_BTN_H, "Cancel", 0, 0);
    for (j = 2; j < UI_BTN_H - 2; j++) {
        for (i = 2; i < UI_BTN_W - 2; i++) {
            if (((i + j) & 1) == 0) {
                GrPlot(x + i, y + j, GrWhite());
            }
        }
    }
}

static void
draw_path_line(int x, int y, const char *label, const char *path, int line_w)
{
    char shown[UI_PATH_N];
    int lw, cell, budget;

    ui_text(x, y, label, GrBlack(), GrWhite());
    lw = ui_text_width(label);
    cell = ui_text_width("M");
    if (cell < 1) {
        cell = 8;
    }
    budget = (line_w - lw) / cell;
    if (budget < 1) {
        budget = 1;
    }
    fs_fit_path(shown, (int)sizeof(shown), path, budget);
    if (shown[0] != '\0') {
        ui_text(x + lw, y, shown, GrBlack(), GrWhite());
    }
}

void
ui_draw_progress(void)
{
    UiState *ui;
    UiProgress *p;
    int ox, oy, barx, bary, barw, fill, btnx, btny, text_x, line_w;
    int y0, y1, y2;
    char line[96];
    unsigned long n, m, tot;
    const char *verb;

    ui = ui_get();
    if (!ui->progress_open) {
        return;
    }
    p = &ui->progress;
    ox = p->x - UI_DIALOG_FRAME;
    oy = p->y - UI_DIALOG_FRAME;
    ui_drop_shadow(ox, oy,
                   p->w + 2 * UI_DIALOG_FRAME,
                   p->h + 2 * UI_DIALOG_FRAME);
    ui_fill_black(ox, oy, ox + p->w + 2 * UI_DIALOG_FRAME - 1,
                  oy + p->h + 2 * UI_DIALOG_FRAME - 1);
    ui_fill_white(ox + 1, oy + 1, ox + p->w + 2 * UI_DIALOG_FRAME - 2,
                  oy + p->h + 2 * UI_DIALOG_FRAME - 2);
    /* Same 1/2/2 px frame as Alert and Confirm. */
    ui_fill_black(ox + 3, oy + 3, ox + p->w + 2 * UI_DIALOG_FRAME - 4,
                  oy + p->h + 2 * UI_DIALOG_FRAME - 4);
    ui_fill_white(p->x, p->y, p->x + p->w - 1, p->y + p->h - 1);

    text_x = p->x + PROG_PAD_X;
    line_w = p->w - 2 * PROG_PAD_X;
    y0 = p->y + PROG_PAD_TOP;
    y1 = y0 + PROG_LINE_H;
    y2 = y1 + PROG_LINE_H;
    /* A picture open names the file, then the step. Copy, move, and
     * delete share one sentence. A scan has no separate total, so both
     * numbers are the items found so far. Search reports hits in nfiles
     * and entries examined in ndirs. */
    if (p->loading) {
        strncpy(line, p->headline, sizeof(line) - 1);
        line[sizeof(line) - 1] = '\0';
        fit_end(line, line_w);
        ui_text(text_x, y0, line, GrBlack(), GrWhite());
        strncpy(line, p->detail, sizeof(line) - 1);
        line[sizeof(line) - 1] = '\0';
        fit_end(line, line_w);
        ui_text(text_x, y1, line, GrBlack(), GrWhite());
    } else if (p->discovering && strcmp(p->title, "Search") == 0) {
        sprintf(line, "Found in %lu of the %lu files.", p->nfiles, p->ndirs);
        fit_end(line, line_w);
        ui_text(text_x, y0, line, GrBlack(), GrWhite());
    } else {
        verb = progress_verb(p);
        if (p->discovering) {
            n = p->nfiles + p->ndirs;
            m = n;
        } else {
            n = p->n_done;
            m = p->n_total;
        }
        sprintf(line, "%s %lu of the %lu files", verb, n, m);
        fit_end(line, line_w);
        ui_text(text_x, y0, line, GrBlack(), GrWhite());
    }
    if (!p->loading) {
        if (p->discovering || strcmp(p->title, "Delete") == 0) {
            draw_path_line(text_x, y1, "File : ", p->filename, line_w);
        } else {
            /* "To" is padded so its colon shares a column with "From:". */
            draw_path_line(text_x, y1, "From: ", p->from, line_w);
            draw_path_line(text_x, y2, "To  : ", p->filename, line_w);
        }
    }

    progress_bar_row(p, &barx, &bary, &barw, &btnx, &btny);
    fill = 0;
    if (!p->discovering) {
        tot = p->total ? p->total : 1;
        fill = progress_bar_fill(p->done, tot, barw);
    }
    GrBox(barx, bary, barx + barw - 1, bary + UI_PROGRESS_BAR_H - 1, GrBlack());
    if (fill > 0) {
        ui_fill_black(barx, bary, barx + fill - 1, bary + UI_PROGRESS_BAR_H - 1);
    }
    if (p->cancel_off) {
        draw_disabled_cancel(btnx, btny);
    } else {
        ui_draw_button(btnx, btny, UI_BTN_W, UI_BTN_H, "Cancel", 0, 0);
    }
}

void
ui_progress_begin(const char *title, unsigned long total)
{
    UiState *ui;
    int was_open, had, ox, oy, ow, oh;
    unsigned long items;

    ui = ui_get();
    was_open = ui->progress_open;
    /* A second begin in the same operation used to zero done. Discover
     * still switches to the determinate bar. Callers must not begin again
     * in the middle of a copy, move, extract, or compress. */
    if (was_open && !ui->progress.discovering) {
        return;
    }
    had = 0;
    ox = oy = ow = oh = 0;
    if (was_open && ui->progress.w > 0) {
        progress_outer(&ui->progress, &ox, &oy, &ow, &oh);
        had = 1;
    }
    items = 0;
    if (was_open && ui->progress.discovering) {
        items = ui->progress.nfiles + ui->progress.ndirs;
    }
    if (!was_open) {
        memset(&ui->progress, 0, sizeof(ui->progress));
    } else {
        ui->progress.filename[0] = '\0';
        ui->progress.from[0] = '\0';
        ui->progress.done = 0;
        ui->progress.nfiles = 0;
        ui->progress.ndirs = 0;
    }
    copy_title(ui->progress.title, title);
    ui->progress.discovering = 0;
    ui->progress.n_done = 0;
    ui->progress.n_total = items;
    ui->progress.total = total ? total : 1;
    if (!was_open) {
        progress_place(&ui->progress);
    } else {
        ui->progress.h = progress_height(&ui->progress);
    }
    ui->progress_open = 1;
    if (!was_open) {
        ui_cursor_update(ui->mouse_x, ui->mouse_y);
    }
    if (had) {
        ui_invalidate(ox, oy, ow, oh);
    }
    progress_inval_now();
    ui_frame();
}

void
ui_progress_discover(const char *title, const char *path,
                     unsigned long nfiles, unsigned long ndirs)
{
    UiState *ui;
    int had, ox, oy, ow, oh;

    ui = ui_get();
    had = 0;
    ox = oy = ow = oh = 0;
    if (ui->progress_open && ui->progress.w > 0) {
        progress_outer(&ui->progress, &ox, &oy, &ow, &oh);
        had = 1;
    }
    if (!ui->progress_open) {
        memset(&ui->progress, 0, sizeof(ui->progress));
        ui->progress_open = 1;
        ui_cursor_update(ui->mouse_x, ui->mouse_y);
    }
    ui->progress.discovering = 1;
    ui->progress.nfiles = nfiles;
    ui->progress.ndirs = ndirs;
    ui->progress.from[0] = '\0';
    copy_title(ui->progress.title, title);
    copy_path(ui->progress.filename, path);
    if (ui->progress.w == 0) {
        progress_place(&ui->progress);
    } else {
        ui->progress.h = progress_height(&ui->progress);
    }
    if (had) {
        ui_invalidate(ox, oy, ow, oh);
    }
    progress_inval_now();
    ui_frame();
}

void
ui_progress_update(const char *src, const char *dest, unsigned long done,
                   unsigned long total, unsigned long n_done,
                   unsigned long n_total)
{
    UiState *ui;

    ui = ui_get();
    if (dest != NULL) {
        copy_path(ui->progress.from, src);
        copy_path(ui->progress.filename, dest);
    } else {
        ui->progress.from[0] = '\0';
        copy_path(ui->progress.filename, src);
    }
    ui->progress.done = done;
    if (total) {
        ui->progress.total = total;
    }
    ui->progress.n_done = n_done;
    ui->progress.n_total = n_total;
    progress_inval_now();
    ui_frame();
}

static void
copy_text(char *dst, int n, const char *src)
{
    int i;

    if (n < 1) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

/* Read queued input. allow_cancel is 0 while a picture step cannot
 * stop: the events are still taken so they do not fall through, and
 * Cancel, Esc, and WMEND do not set cancelled. */
static void
progress_pump(int allow_cancel)
{
    UiState *ui;
    GrEvent ev;
    int redraw;

    ui_idle_tick();
    ui = ui_get();
    redraw = 0;
    while (GrEventCheck()) {
        GrEventRead(&ev);
        if (!ui_help_event(&ev) && !ui_wheel_dispatch(&ev) && allow_cancel) {
            progress_event(ui, &ev);
        }
        redraw = 1;
    }
    GrEventRead(&ev);
    if (ev.type != GREV_NULL) {
        if (!ui_help_event(&ev) && !ui_wheel_dispatch(&ev) && allow_cancel) {
            progress_event(ui, &ev);
        }
        redraw = 1;
    }
    if (redraw) {
        ui_frame();
    }
    ui_clock_refresh();
}

int
ui_progress_cancelled(void)
{
    progress_pump(1);
    return ui_get()->progress.cancelled;
}

int
ui_progress_load_input(int cancelable)
{
    UiState *ui;
    int off;

    ui = ui_get();
    if (!ui->progress_open || !ui->progress.loading) {
        return 0;
    }
    off = cancelable ? 0 : 1;
    if (ui->progress.cancel_off != off) {
        ui->progress.cancel_off = off;
        progress_inval_now();
        ui_frame();
    }
    progress_pump(cancelable ? 1 : 0);
    return 1;
}

int
ui_progress_load(const char *headline, const char *detail,
                 unsigned long done, unsigned long total, int cancelable)
{
    UiState *ui;
    int first;

    ui = ui_get();
    /* A copy, move, or scan already owns the window. */
    if (ui->progress_open && !ui->progress.loading) {
        return 0;
    }
    first = !ui->progress_open;
    if (first) {
        memset(&ui->progress, 0, sizeof(ui->progress));
        ui->progress.loading = 1;
        ui->progress.cancel_off = cancelable ? 0 : 1;
        progress_place(&ui->progress);
        ui->progress_open = 1;
        ui_cursor_update(ui->mouse_x, ui->mouse_y);
    }
    copy_text(ui->progress.headline, (int)sizeof(ui->progress.headline),
              headline);
    copy_text(ui->progress.detail, (int)sizeof(ui->progress.detail), detail);
    ui->progress.done = done;
    ui->progress.total = total ? total : 1;
    ui->progress.discovering = 0;
    /* Do not clear cancelled. A click during a live step stays taken
     * after that step ends. */
    ui->progress.cancel_off = cancelable ? 0 : 1;
    progress_inval_now();
    ui_frame();
    progress_pump(cancelable ? 1 : 0);
    return 1;
}

void
ui_progress_end(void)
{
    UiState *ui;
    int x, y, w, h;

    ui = ui_get();
    progress_outer(&ui->progress, &x, &y, &w, &h);
    ui->progress_open = 0;
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    ui_invalidate(x, y, w, h);
    ui_frame();
}
