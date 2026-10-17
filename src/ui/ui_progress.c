#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/plat.h"

static int
hit_cancel(UiProgress *p, int mx, int my)
{
    int bx, by;
    bx = p->x + (p->w - UI_BTN_W) / 2;
    by = p->y + p->h - UI_DIALOG_BTN_Y_OFF;
    return ui_in_rect(mx, my, bx, by, UI_BTN_W, UI_BTN_H);
}

static void
progress_place(UiProgress *p)
{
    p->w = UI_PROGRESS_W;
    p->h = UI_PROGRESS_H;
    p->x = (UI_SCREEN_W - UI_PROGRESS_W) / 2;
    p->y = UI_PROGRESS_Y;
}

static void
progress_event(UiState *ui, const GrEvent *ev)
{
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

void
ui_draw_progress(void)
{
    UiState *ui;
    UiProgress *p;
    int ox, oy, barx, bary, barw, fill;
    char line[80];
    unsigned long tot;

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
    GrBox(ox + 2, oy + 2, ox + p->w + 2 * UI_DIALOG_FRAME - 3,
          oy + p->h + 2 * UI_DIALOG_FRAME - 3, GrBlack());
    ui_fill_white(p->x, p->y, p->x + p->w - 1, p->y + p->h - 1);

    barx = p->x + UI_PROGRESS_BAR_X;
    bary = p->y + 50;
    barw = p->w - 2 * UI_PROGRESS_BAR_X;
    if (p->discovering) {
        ui_text(p->x + 12, p->y + 8,
                p->title[0] ? p->title : "Discovering...",
                GrBlack(), GrWhite());
        sprintf(line, "Discovering: %lu files, %lu folders",
                p->nfiles, p->ndirs);
        if (ui_text_width(line) > p->w - 24) {
            sprintf(line, "%lu files, %lu folders", p->nfiles, p->ndirs);
        }
        ui_text(p->x + 12, p->y + 28, line, GrBlack(), GrWhite());
        fill = 0;
    } else {
        ui_text(p->x + 12, p->y + 8, p->filename[0] ? p->filename : "Working...",
                GrBlack(), GrWhite());
        sprintf(line, "%lu of %lu items", p->n_done, p->n_total);
        ui_text(p->x + 12, p->y + 28, line, GrBlack(), GrWhite());
        tot = p->total ? p->total : 1;
        fill = (int)((p->done * (unsigned long)barw) / tot);
        if (fill > barw) {
            fill = barw;
        }
    }
    GrBox(barx, bary, barx + barw - 1, bary + UI_PROGRESS_BAR_H - 1, GrBlack());
    if (fill > 0) {
        ui_fill_black(barx, bary, barx + fill - 1, bary + UI_PROGRESS_BAR_H - 1);
    }
    ui_draw_button(p->x + (p->w - UI_BTN_W) / 2, p->y + p->h - UI_DIALOG_BTN_Y_OFF,
                   UI_BTN_W, UI_BTN_H, "Cancel", 0, 0);
}

void
ui_progress_begin(const char *title, unsigned long total)
{
    UiState *ui;
    int was_open;
    unsigned long items;

    ui = ui_get();
    was_open = ui->progress_open;
    items = 0;
    if (was_open && ui->progress.discovering) {
        items = ui->progress.nfiles + ui->progress.ndirs;
    }
    if (!was_open) {
        memset(&ui->progress, 0, sizeof(ui->progress));
        progress_place(&ui->progress);
    } else {
        ui->progress.filename[0] = '\0';
        ui->progress.done = 0;
        ui->progress.nfiles = 0;
        ui->progress.ndirs = 0;
        ui->progress.title[0] = '\0';
    }
    (void)title;
    ui->progress.discovering = 0;
    ui->progress.n_done = 0;
    ui->progress.n_total = items;
    ui->progress.total = total ? total : 1;
    ui->progress_open = 1;
    if (!was_open) {
        ui_cursor_update(ui->mouse_x, ui->mouse_y);
    }
    ui_mark_dirty();
    ui_frame();
}

void
ui_progress_discover(const char *title, unsigned long nfiles, unsigned long ndirs)
{
    UiState *ui;

    ui = ui_get();
    if (!ui->progress_open) {
        memset(&ui->progress, 0, sizeof(ui->progress));
        progress_place(&ui->progress);
        ui->progress_open = 1;
        ui_cursor_update(ui->mouse_x, ui->mouse_y);
    }
    ui->progress.discovering = 1;
    ui->progress.nfiles = nfiles;
    ui->progress.ndirs = ndirs;
    if (title) {
        strncpy(ui->progress.title, title, sizeof(ui->progress.title) - 1);
        ui->progress.title[sizeof(ui->progress.title) - 1] = '\0';
    }
    ui_mark_dirty();
    ui_frame();
}

void
ui_progress_update(const char *name, unsigned long done, unsigned long total,
                   unsigned long n_done, unsigned long n_total)
{
    UiState *ui;
    ui = ui_get();
    if (name) {
        strncpy(ui->progress.filename, name, UI_PATH_N - 1);
        ui->progress.filename[UI_PATH_N - 1] = '\0';
    }
    ui->progress.done = done;
    if (total) {
        ui->progress.total = total;
    }
    ui->progress.n_done = n_done;
    ui->progress.n_total = n_total;
    ui_mark_dirty();
    ui_frame();
}

int
ui_progress_cancelled(void)
{
    UiState *ui;
    GrEvent ev;
    int redraw;

    ui = ui_get();
    redraw = 0;
    while (GrEventCheck()) {
        GrEventRead(&ev);
        progress_event(ui, &ev);
        redraw = 1;
    }
    GrEventRead(&ev);
    if (ev.type != GREV_NULL) {
        progress_event(ui, &ev);
        redraw = 1;
    }
    if (redraw) {
        ui_frame();
    } else {
        ui_clock_refresh();
    }
    return ui->progress.cancelled;
}

void
ui_progress_end(void)
{
    UiState *ui;
    ui = ui_get();
    ui->progress_open = 0;
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    ui_mark_dirty();
    ui_frame();
}
