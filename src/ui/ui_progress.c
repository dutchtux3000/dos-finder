#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include <mgrxcolr.h>
#include "ui/finderui.h"
#include "ui/progress_fill.h"

#define PROG_PAD_X      12
#define PROG_PAD_TOP    8
#define PROG_LINE_H     18
#define PROG_DETAIL_DX  1
#define PROG_DETAIL_DY  3
#define PROG_DETAIL_H   12
#define PROG_GAP        8
#define PROG_PAD_BOT    10
#define PROG_ANIM_MS   100
#define PROG_REFRESH_MS 500
#define PROG_STRIPE_W  8

/* Last paint of this progress window. A full paint costs several
 * milliseconds, so counts stay in the model and the screen follows
 * at PROG_REFRESH_MS. g_progress_pending means the model is newer. */
static unsigned long g_progress_paint_ms;
static int g_progress_pending;

/* Headline uses the 18 px slot. Each later line is a PC6x8 row. */
static int
line_top(int i)
{
    if (i <= 0) {
        return PROG_PAD_TOP;
    }
    return PROG_PAD_TOP + PROG_LINE_H + PROG_DETAIL_DY
        + (i - 1) * PROG_DETAIL_H;
}

static int
progress_height(const UiProgress *p)
{
    int text;

    if (p->nlines <= 1) {
        text = PROG_PAD_TOP + PROG_LINE_H;
    } else {
        text = line_top(p->nlines - 1) + PROG_LINE_H - PROG_DETAIL_DY;
    }
    return text + PROG_GAP + UI_BTN_H + PROG_PAD_BOT;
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
    UiProgress *p;
    int hit;

    p = &ui->progress;
    if (p->cancel_off) return;
    if (ev->type == GREV_WMEND
        || (ev->type == GREV_KEY && (ev->p1 == GrKey_Escape || ev->p1 == 27
                                  || ev->p1 == GrKey_Return || ev->p1 == ' '))) {
        p->cancelled = 1;
    } else if (ev->type == GREV_MOUSE || ev->type == GREV_MMOVE) {
        hit = hit_cancel(p, (int)ev->p2, (int)ev->p3);
        if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
            p->cancel_pressed = hit;
        } else if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
            if (p->cancel_pressed && hit) p->cancelled = 1;
            p->cancel_pressed = 0;
        }
        hit = p->cancel_pressed && hit;
        if (p->cancel_over != hit) {
            p->cancel_over = hit;
            progress_inval_now();
        }
    }
}

/* NULL is the PC8x14 headline. Detail lines pass PC6x8. */
static int
line_px(const GrFont *font, const char *s)
{
    if (font == NULL) {
        return ui_text_width(s);
    }
    return GrFontStringWidth(font, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
fit_end(char *s, int max_px, const GrFont *font)
{
    int n;

    n = (int)strlen(s);
    while (n > 1 && line_px(font, s) > max_px) {
        n--;
        s[n] = '\0';
        if (n > 3) {
            s[n - 3] = '.';
            s[n - 2] = '.';
            s[n - 1] = '.';
        }
    }
}

void
ui_draw_progress(void)
{
    UiState *ui;
    UiProgress *p;
    int ox, oy, barx, bary, barw, fill, btnx, btny, text_x, line_w;
    int i, px, py;
    char line[UI_PATH_N];
    unsigned long tot;
    GrColor background;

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
    for (i = 0; i < p->nlines; i++) {
        strcpy(line, p->lines[i]);
        if (i > 0) {
            /* PC6x8 ink starts on the cell edge. PC8x14 leaves the
             * first column blank, so the path lines move in by 1 px. */
            fit_end(line, line_w - PROG_DETAIL_DX, &GrFont_PC6x8);
            ui_text_font(&GrFont_PC6x8, text_x + PROG_DETAIL_DX,
                         p->y + line_top(i),
                         line, GrBlack(), GrWhite());
        } else {
            fit_end(line, line_w, NULL);
            ui_text(text_x, p->y + line_top(i),
                      line, GrBlack(), GrWhite());
        }
    }

    progress_bar_row(p, &barx, &bary, &barw, &btnx, &btny);
    fill = 0;
    if (!p->indeterminate) {
        tot = p->total ? p->total : 1;
        fill = progress_bar_fill(p->done, tot, barw);
    }
    GrBox(barx, bary, barx + barw - 1, bary + UI_PROGRESS_BAR_H - 1, GrBlack());
    if (p->indeterminate) {
        background = GrAllocColor2(EGAR_LIGHTGRAY);
        GrFilledBox(barx + 1, bary + 1, barx + barw - 2,
                    bary + UI_PROGRESS_BAR_H - 2, background);
        for (py = 1; py < UI_PROGRESS_BAR_H - 1; py++) {
            for (px = 1; px < barw - 1; px++) {
                if ((px + py + PROG_STRIPE_W - p->animation_phase)
                    % PROG_STRIPE_W == 0) {
                    GrPlot(barx + px, bary + py, GrBlack());
                }
            }
        }
    }
    if (fill > 0) {
        ui_fill_black(barx, bary, barx + fill - 1, bary + UI_PROGRESS_BAR_H - 1);
    }
    if (p->cancel_off) {
        ui_draw_button_disabled(btnx, btny, UI_BTN_W, UI_BTN_H, "Cancel");
    } else {
        ui_draw_button(btnx, btny, UI_BTN_W, UI_BTN_H, "Cancel", p->cancel_over, 1);
    }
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

/* Advance by elapsed time, so discovery speed does not set stripe speed. */
static int
progress_animate(unsigned long now)
{
    UiProgress *p;
    unsigned long steps;
    int barx, bary, barw, btnx, btny;

    p = &ui_get()->progress;
    if (!ui_get()->progress_open || !p->indeterminate) return 0;
    steps = (now - p->animation_ms) / PROG_ANIM_MS;
    if (!steps) return 0;
    p->animation_ms += steps * PROG_ANIM_MS;
    p->animation_phase = (p->animation_phase + steps % PROG_STRIPE_W)
        % PROG_STRIPE_W;
    progress_bar_row(p, &barx, &bary, &barw, &btnx, &btny);
    ui_invalidate(barx, bary, barw, UI_PROGRESS_BAR_H);
    return 1;
}

static void
progress_take(UiState *ui, GrEvent *ev, int allow_cancel)
{
    if (ui_filter_event(ev)) {
        return;
    }
    if (ui->fullscreen != NULL
        && (ev->type == GREV_MOUSE || ev->type == GREV_MMOVE)) {
        ui_pointer_position((int)ev->p2, (int)ev->p3);
    }
    if (ui_perf_key(ev) || ui_mem_key(ev)) {
        return;
    }
    if (!ui_wheel_dispatch(ev) && allow_cancel) {
        progress_event(ui, ev);
    }
}

/* Read queued input. allow_cancel is 0 while a step cannot
 * stop: the events are still taken so they do not fall through, and
 * Cancel, Esc, and WMEND do not set cancelled. F11 still toggles the
 * performance meter, and F10 still toggles the memory meter. */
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
        progress_take(ui, &ev, allow_cancel);
        redraw = 1;
    }
    GrEventRead(&ev);
    if (ev.type != GREV_NULL) {
        progress_take(ui, &ev, allow_cancel);
        redraw = 1;
    }
    /* Stripe motion is applied on a paint. A fast scan must not redraw
     * the dialog on the 100 ms stripe step. */
    if (redraw) {
        (void)progress_animate(GrMsecTime());
        ui_frame();
    }
    ui_clock_refresh();
}

/* Paint the current model. moved is the first open: the cursor changes
 * and there is no previous rectangle. A later paint invalidates the
 * previous outer rectangle when it is known. */
static void
progress_paint(int moved, int oldx, int oldy, int oldw, int oldh)
{
    unsigned long now;

    now = (unsigned long)GrMsecTime();
    g_progress_pending = 0;
    g_progress_paint_ms = now;
    if (moved) {
        ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
    } else if (oldw > 0 && oldh > 0) {
        ui_invalidate(oldx, oldy, oldw, oldh);
    }
    (void)progress_animate(now);
    progress_inval_now();
    ui_frame();
}

int
ui_progress_cancelled(void)
{
    progress_pump(1);
    return ui_get()->progress.cancelled;
}

int
ui_progress_input(const void *owner, int cancelable)
{
    UiState *ui;
    int off;

    ui = ui_get();
    if (!ui->progress_open || ui->progress.owner != owner) {
        return 0;
    }
    off = cancelable ? 0 : 1;
    if (ui->progress.cancel_off != off) {
        ui->progress.cancel_off = off;
        ui->progress.cancel_pressed = ui->progress.cancel_over = 0;
        progress_inval_now();
        ui_frame();
    }
    progress_pump(cancelable ? 1 : 0);
    return 1;
}

int
ui_progress_show(const void *owner, const char *const *lines, int nlines,
                  unsigned long done, unsigned long total,
                  int indeterminate, int cancelable)
{
    UiState *ui;
    int i, first, paint, lines_n, x, y, w, h;
    unsigned long now;

    ui = ui_get();
    if (ui->progress_open && ui->progress.owner != owner) return 0;
    first = !ui->progress_open;
    lines_n = nlines;
    if (lines_n < 1) lines_n = 1;
    if (lines_n > 3) lines_n = 3;
    /* Open, a taller or shorter window, the stripe bar, and Cancel
     * are a new action. Those paint even inside the refresh interval. */
    paint = first
        || lines_n != ui->progress.nlines
        || indeterminate != ui->progress.indeterminate
        || ui->progress.cancel_off != !cancelable;
    x = y = w = h = 0;
    if (!first) progress_outer(&ui->progress, &x, &y, &w, &h);
    else memset(&ui->progress, 0, sizeof(ui->progress));
    ui->progress.owner = owner;
    ui->progress.nlines = lines_n;
    for (i = 0; i < lines_n; i++) {
        copy_text(ui->progress.lines[i], UI_PATH_N, lines ? lines[i] : NULL);
    }
    ui->progress.done = done;
    ui->progress.total = total ? total : 1;
    if (first || (indeterminate && !ui->progress.indeterminate)) {
        ui->progress.animation_ms = GrMsecTime();
        ui->progress.animation_phase = 0;
    }
    ui->progress.indeterminate = indeterminate;
    if (ui->progress.cancel_off != !cancelable)
        ui->progress.cancel_pressed = ui->progress.cancel_over = 0;
    ui->progress.cancel_off = !cancelable;
    if (first) progress_place(&ui->progress);
    else ui->progress.h = progress_height(&ui->progress);
    ui->progress_open = 1;
    now = (unsigned long)GrMsecTime();
    if (!paint && now - g_progress_paint_ms < (unsigned long)PROG_REFRESH_MS) {
        g_progress_pending = 1;
        return 1;
    }
    progress_paint(first, x, y, w, h);
    return 1;
}

int
ui_progress_message(const void *owner, const char *headline, const char *detail,
                     unsigned long done, unsigned long total, int cancelable)
{
    const char *lines[2];

    lines[0] = headline;
    lines[1] = detail;
    if (!ui_progress_show(owner, lines, 2, done, total, 0, cancelable)) return 0;
    return ui_progress_input(owner, cancelable);
}

void
ui_progress_end(void)
{
    UiState *ui;
    int x, y, w, h;

    ui = ui_get();
    if (ui->progress_open && g_progress_pending) {
        progress_paint(0, 0, 0, 0, 0);
    }
    g_progress_pending = 0;
    progress_outer(&ui->progress, &x, &y, &w, &h);
    ui->progress_open = 0;
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    ui_invalidate(x, y, w, h);
    ui_frame();
}
