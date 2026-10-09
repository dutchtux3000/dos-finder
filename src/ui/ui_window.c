#include <string.h>
#include "ui/finderui.h"
#include "platform/plat.h"

int
ui_window_has_scroll(const UiWindow *w)
{
    return w != NULL && w->kind != UI_WK_DIALOG;
}

void
ui_window_content_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch)
{
    int info, scroll;
    info = w->has_info ? UI_INFOSTRIP_H : 0;
    scroll = ui_window_has_scroll(w) ? UI_SCROLL_W : 0;
    *cx = w->x + UI_FRAME;
    *cy = w->y + UI_FRAME + UI_TITLEBAR_H + info;
    *cw = w->w - 2 * UI_FRAME - scroll;
    *ch = w->h - 2 * UI_FRAME - UI_TITLEBAR_H - info - scroll;
    if (*cw < 1) {
        *cw = 1;
    }
    if (*ch < 1) {
        *ch = 1;
    }
}

int
ui_hit_closebox(const UiWindow *w, int x, int y)
{
    int bx, by;
    bx = w->x + UI_FRAME + UI_CLOSEBOX_INSET;
    by = w->y + UI_FRAME + 3;
    return ui_in_rect(x, y, bx, by, UI_CLOSEBOX, UI_CLOSEBOX);
}

int
ui_hit_zoombox(const UiWindow *w, int x, int y)
{
    int bx, by;
    if (w == NULL || !w->has_zoom) {
        return 0;
    }
    bx = w->x + w->w - UI_FRAME - UI_ZOOMBOX_INSET - UI_ZOOMBOX;
    by = w->y + UI_FRAME + 3;
    return ui_in_rect(x, y, bx, by, UI_ZOOMBOX, UI_ZOOMBOX);
}

int
ui_hit_growbox(const UiWindow *w, int x, int y)
{
    int gx, gy;
    if (!w->has_grow) {
        return 0;
    }
    gx = w->x + w->w - UI_FRAME - UI_GROWBOX;
    gy = w->y + w->h - UI_FRAME - UI_GROWBOX;
    return ui_in_rect(x, y, gx, gy, UI_GROWBOX, UI_GROWBOX);
}

int
ui_hit_title(const UiWindow *w, int x, int y)
{
    return ui_in_rect(x, y, w->x, w->y, w->w, UI_FRAME + UI_TITLEBAR_H)
           && !ui_hit_closebox(w, x, y)
           && !ui_hit_zoombox(w, x, y);
}

static void
apply_zoomed_rect(UiWindow *w)
{
    w->x = UI_ZOOM_MARGIN;
    w->y = UI_MENUBAR_H + UI_ZOOM_MARGIN;
    w->w = UI_SCREEN_W - 2 * UI_ZOOM_MARGIN;
    w->h = UI_SCREEN_H - UI_MENUBAR_H - 2 * UI_ZOOM_MARGIN;
}

static void
clamp_window_scroll(UiWindow *w)
{
    int cx, cy, cw, ch, maxs;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    maxs = w->content_h - ch;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_y > maxs) {
        w->scroll_y = maxs;
    }
    if (w->scroll_y < 0) {
        w->scroll_y = 0;
    }
    maxs = w->content_w - cw;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_x > maxs) {
        w->scroll_x = maxs;
    }
    if (w->scroll_x < 0) {
        w->scroll_x = 0;
    }
}

void
ui_window_zoom_toggle(UiWindow *w)
{
    if (w == NULL || !w->in_use || !w->has_zoom) {
        return;
    }
    if (w->zoomed) {
        w->x = w->rest_x;
        w->y = w->rest_y;
        w->w = w->rest_w;
        w->h = w->rest_h;
        w->zoomed = 0;
    } else {
        w->rest_x = w->x;
        w->rest_y = w->y;
        w->rest_w = w->w;
        w->rest_h = w->h;
        apply_zoomed_rect(w);
        w->zoomed = 1;
    }
    clamp_window_scroll(w);
    ui_clamp_windows();
    ui_mark_dirty();
}

void
ui_window_unzoom_for_drag(UiWindow *w, int mx, int my)
{
    int old_w, rel, nx, ny;

    if (w == NULL || !w->in_use || !w->zoomed || !w->has_zoom) {
        return;
    }
    old_w = w->w;
    rel = mx - w->x;
    if (rel < 0) {
        rel = 0;
    }
    if (rel > old_w) {
        rel = old_w;
    }
    if (old_w < 1) {
        old_w = 1;
    }
    w->w = w->rest_w;
    w->h = w->rest_h;
    w->zoomed = 0;
    nx = mx - (rel * w->w) / old_w;
    ny = my - (UI_FRAME + UI_TITLEBAR_H / 2);
    if (ny < UI_MENUBAR_H) {
        ny = UI_MENUBAR_H;
    }
    w->x = nx;
    w->y = ny;
    clamp_window_scroll(w);
    ui_clamp_windows();
    ui_mark_dirty();
}

int
ui_count_kind(UiWindowKind kind)
{
    UiState *ui;
    int i, n;
    ui = ui_get();
    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == kind) {
            n++;
        }
    }
    return n;
}

int
ui_window_front(void)
{
    UiState *ui;
    int i, best, z;
    ui = ui_get();
    best = -1;
    z = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].z >= z) {
            z = ui->windows[i].z;
            best = i;
        }
    }
    ui->active_win = best;
    return best;
}

void
ui_window_raise(int idx)
{
    UiState *ui;
    ui = ui_get();
    if (idx < 0 || idx >= UI_MAX_WINDOWS || !ui->windows[idx].in_use) {
        return;
    }
    ui->zseq++;
    ui->windows[idx].z = ui->zseq;
    ui->active_win = idx;
    ui_mark_dirty();
}

int
ui_window_at(int x, int y)
{
    UiState *ui;
    int i, best, z;
    ui = ui_get();
    best = -1;
    z = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) {
            continue;
        }
        if (ui_in_rect(x, y, ui->windows[i].x, ui->windows[i].y,
                       ui->windows[i].w, ui->windows[i].h)
            && ui->windows[i].z >= z) {
            z = ui->windows[i].z;
            best = i;
        }
    }
    return best;
}

int
ui_window_create(UiWindowKind kind, const char *title,
                 int x, int y, int w, int h)
{
    UiState *ui;
    int i, slot;
    ui = ui_get();

    if (kind == UI_WK_FOLDER && ui_count_kind(UI_WK_FOLDER) >= UI_MAX_FOLDER_WINDOWS) {
        ui_alert("Too many windows to open.");
        return -1;
    }

    slot = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        ui_alert("Too many windows to open.");
        return -1;
    }

    memset(&ui->windows[slot], 0, sizeof(ui->windows[slot]));
    ui->windows[slot].in_use = 1;
    ui->windows[slot].kind = kind;
    if (title) {
        strncpy(ui->windows[slot].title, title, UI_TITLE_N - 1);
        ui->windows[slot].title[UI_TITLE_N - 1] = '\0';
    }
    ui->windows[slot].x = x;
    ui->windows[slot].y = y;
    ui->windows[slot].w = w;
    ui->windows[slot].h = h;
    ui->windows[slot].min_w = UI_WINDOW_MIN_W;
    ui->windows[slot].min_h = UI_WINDOW_MIN_H;
    ui->windows[slot].has_close = 1;
    ui->windows[slot].has_grow = (kind != UI_WK_DIALOG);
    ui->windows[slot].has_zoom = (kind != UI_WK_DIALOG);
    ui->windows[slot].has_info = (kind == UI_WK_FOLDER);
    ui->zseq++;
    ui->windows[slot].z = ui->zseq;
    ui->active_win = slot;
    ui_mark_dirty();
    return slot;
}

void
ui_clamp_windows(void)
{
    UiState *ui;
    UiWindow *w;
    int i, maxw, maxh;

    ui = ui_get();
    maxw = UI_SCREEN_W;
    maxh = UI_SCREEN_H;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use) {
            continue;
        }
        if (w->zoomed && w->has_zoom) {
            apply_zoomed_rect(w);
            clamp_window_scroll(w);
            continue;
        }
        if (w->w > maxw) {
            w->w = maxw;
        }
        if (w->h > maxh - UI_MENUBAR_H) {
            w->h = maxh - UI_MENUBAR_H;
        }
        if (w->w < w->min_w) {
            w->w = w->min_w;
        }
        if (w->h < w->min_h) {
            w->h = w->min_h;
        }
        if (w->x + w->w > maxw) {
            w->x = maxw - w->w;
        }
        if (w->y + w->h > maxh) {
            w->y = maxh - w->h;
        }
        if (w->x < 0) {
            w->x = 0;
        }
        if (w->y < UI_MENUBAR_H) {
            w->y = UI_MENUBAR_H;
        }
    }
}

void
ui_window_destroy(int idx)
{
    UiState *ui;
    ui = ui_get();
    if (idx < 0 || idx >= UI_MAX_WINDOWS) {
        return;
    }
    ui->windows[idx].in_use = 0;
    if (ui->active_win == idx) {
        ui_window_front();
    }
    ui_mark_dirty();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
}

static void
draw_title_truncated(UiWindow *w, int loz_x, int loz_y, int loz_w, int active)
{
    char buf[UI_TITLE_N];
    int n, tw, maxw;
    GrColor fg, bg;

    fg = GrBlack();
    bg = GrWhite();
    strncpy(buf, w->title, UI_TITLE_N - 1);
    buf[UI_TITLE_N - 1] = '\0';
    maxw = loz_w - 8;
    if (maxw < 16) {
        maxw = 16;
    }
    n = (int)strlen(buf);
    tw = ui_text_width(buf);
    while (n > 1 && tw > maxw) {
        n--;
        buf[n] = '\0';
        if (n > 3) {
            buf[n - 3] = '.';
            buf[n - 2] = '.';
            buf[n - 1] = '.';
        }
        tw = ui_text_width(buf);
    }
    (void)active;
    ui_text_center(loz_x + loz_w / 2, loz_y + 2, buf, fg, bg);
}

static void
title_hline(int x1, int x2, int y)
{
    if (x1 <= x2) {
        GrLine(x1, y, x2, y, GrBlack());
    }
}

/*
 * Active title pinstripes from Multiple Files Window.png.
 * Six 1 px lines, one white pixel apart, the first on the close-box top
 * and the last on its bottom. A 6 px ear sits beside each box, with a
 * 1 px gap on both sides of the box. Lines are window-aligned: a
 * screen-aligned pattern shifts when the window moves and merges with
 * the frame. The title lozenge is painted later and covers the center.
 */
static void
draw_title_lines(int x1, int x2, int box_y, int has_zoom)
{
    int i, y, left, right, box_l, box_r;

    box_l = x1 + UI_FRAME + UI_CLOSEBOX_INSET;
    left = box_l + UI_CLOSEBOX + 1;
    box_r = 0;
    right = x2 - UI_FRAME - 1;
    if (has_zoom) {
        box_r = x2 - UI_FRAME - UI_ZOOMBOX_INSET;
        right = box_r - UI_ZOOMBOX - 1;
    }
    for (i = 0; i < 6; i++) {
        y = box_y + 2 * i;
        title_hline(x1 + UI_FRAME + 1, box_l - 2, y);
        title_hline(left, right, y);
        if (has_zoom) {
            title_hline(box_r + 2, x2 - UI_FRAME - 1, y);
        }
    }
}

void
ui_draw_window_chrome(UiWindow *w, int active)
{
    int bx, by, zx, zy, tx1, ty1, tx2, ty2;
    int loz_w, loz_x, tw, loz_pad;
    int cx, cy, cw, ch;
    int info_y;

    tx1 = w->x;
    ty1 = w->y;
    tx2 = w->x + w->w - 1;
    ty2 = w->y + w->h - 1;
    ui_drop_shadow(w->x, w->y, w->w, w->h);
    GrBox(tx1, ty1, tx2, ty2, GrBlack());
    ui_fill_white(tx1 + 1, ty1 + 1, tx2 - 1, ty2 - 1);

    /* title bar: white band, then six pinstripes when this window is front */
    GrBox(tx1, ty1, tx2, ty1 + UI_TITLEBAR_H, GrBlack());

    /* Close and zoom are only drawn on the front window. */
    bx = tx1 + UI_FRAME + UI_CLOSEBOX_INSET;
    by = ty1 + UI_FRAME + 3;
    if (active) {
        draw_title_lines(tx1, tx2, by, w->has_zoom);
        ui_fill_white(bx, by, bx + UI_CLOSEBOX - 1, by + UI_CLOSEBOX - 1);
        GrBox(bx, by, bx + UI_CLOSEBOX - 1, by + UI_CLOSEBOX - 1, GrBlack());
        /* zoom box (Files Window.png): 11×11 outer, 7×7 inner sharing top-left */
        if (w->has_zoom) {
            zx = tx2 - UI_FRAME - UI_ZOOMBOX_INSET - UI_ZOOMBOX + 1;
            zy = ty1 + UI_FRAME + 3;
            ui_fill_white(zx, zy, zx + UI_ZOOMBOX - 1, zy + UI_ZOOMBOX - 1);
            GrBox(zx, zy, zx + UI_ZOOMBOX - 1, zy + UI_ZOOMBOX - 1, GrBlack());
            GrBox(zx, zy,
                  zx + UI_ZOOMBOX_INNER_W - 1,
                  zy + UI_ZOOMBOX_INNER_H - 1, GrBlack());
        }
    }

    tw = ui_text_width(w->title) + 12;
    loz_w = tw;
    if (loz_w < 40) {
        loz_w = 40;
    }
    /* Boxes sit 4 px further in than a 4 px inset, so the title stays clear. */
    loz_pad = w->has_zoom ? 64 : 48;
    if (loz_w > w->w - loz_pad) {
        loz_w = w->w - loz_pad;
    }
    loz_x = tx1 + (w->w - loz_w) / 2;
    ui_fill_white(loz_x, ty1 + 2, loz_x + loz_w - 1, ty1 + UI_TITLEBAR_H - 2);
    draw_title_truncated(w, loz_x, ty1 + 2, loz_w, active);

    if (w->has_info) {
        info_y = ty1 + UI_FRAME + UI_TITLEBAR_H;
        ui_fill_white(tx1 + 1, info_y, tx2 - 1, info_y + UI_INFOSTRIP_H - 1);
        GrBox(tx1, info_y, tx2, info_y + UI_INFOSTRIP_H, GrBlack());
        if (w->info_text[0]) {
            ui_text_font(&GrFont_PC8x8, tx1 + 8, info_y + 4, w->info_text,
                         GrBlack(), GrWhite());
        }
    }

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_fill_white(cx, cy, cx + cw - 1, cy + ch - 1);
    GrSetClipBox(cx, cy, cx + cw - 1, cy + ch - 1);
    if (w->draw_content) {
        w->draw_content(w);
    }
    GrResetClipBox();

    if (ui_window_has_scroll(w)) {
        ui_draw_scrollbars(w);
    }
}

void
ui_draw_windows(void)
{
    UiState *ui;
    int order[UI_MAX_WINDOWS];
    int n, i, j, tmp, front;

    ui = ui_get();
    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use) {
            order[n++] = i;
        }
    }
    /* sort by z ascending (back to front) */
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            if (ui->windows[order[j]].z < ui->windows[order[i]].z) {
                tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }
    front = (n > 0) ? order[n - 1] : -1;
    ui->active_win = front;
    for (i = 0; i < n; i++) {
        ui_draw_window_chrome(&ui->windows[order[i]], order[i] == front);
    }
}
