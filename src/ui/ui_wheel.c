#include "ui/finderui.h"

/* 1 until FINDER.INI says otherwise. The gallery and the installer
 * never load that file, so a notch scrolls for them. */
static int g_wheel = 1;

void
ui_set_wheel(int on)
{
    g_wheel = on ? 1 : 0;
}

int
ui_wheel_on(void)
{
    return g_wheel;
}

int
ui_wheel_dir(int count)
{
    if (count < 0) {
        return -1;
    }
    if (count > 0) {
        return 1;
    }
    return 0;
}

int
ui_wheel_rows(int top, int n, int vis, int dir, int enabled)
{
    int maxs;

    if (!enabled || dir == 0) {
        return top;
    }
    if (vis < 1) {
        vis = 1;
    }
    top += dir * 3;
    if (top < 0) {
        top = 0;
    }
    maxs = n - vis;
    if (maxs < 0) {
        maxs = 0;
    }
    if (top > maxs) {
        top = maxs;
    }
    return top;
}

/* 1 is a press with dx/dy set. 2 is a release. 0 is not a wheel button. */
static int
wheel_motion(long code, int *dx, int *dy)
{
    *dx = 0;
    *dy = 0;
    if (code == GRMOUSE_B4_PRESSED) {
        *dy = -1;
        return 1;
    }
    if (code == GRMOUSE_B5_PRESSED) {
        *dy = 1;
        return 1;
    }
    if (code == GRMOUSE_B6_PRESSED) {
        *dx = -1;
        return 1;
    }
    if (code == GRMOUSE_B7_PRESSED) {
        *dx = 1;
        return 1;
    }
    if (code == GRMOUSE_B4_RELEASED || code == GRMOUSE_B5_RELEASED
        || code == GRMOUSE_B6_RELEASED || code == GRMOUSE_B7_RELEASED) {
        return 2;
    }
    return 0;
}

static int
wheel_eaten(const UiState *ui)
{
    if (ui->menu_open >= 0) {
        return 1;
    }
    switch (ui->tracking) {
    case UI_TRACK_TITLE:
    case UI_TRACK_GROW:
    case UI_TRACK_SCROLL_V:
    case UI_TRACK_SCROLL_H:
    case UI_TRACK_MENU:
    case UI_TRACK_MARQUEE:
    case UI_TRACK_DRAG_ICON:
    case UI_TRACK_CARET:
    case UI_TRACK_CLOSEBOX:
    case UI_TRACK_ZOOMBOX:
        return 1;
    default:
        return 0;
    }
}

/* A list that hangs past the frame belongs to that window, unless a
 * window in front covers those pixels. The notch does not raise. */
static UiWindow *
wheel_window(UiState *ui, int mx, int my)
{
    UiWindow *pop;
    int i, cover;

    pop = NULL;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || !ui->windows[i].pop_open
            || !ui_window_input_allowed(i)) {
            continue;
        }
        if (ui->windows[i].pop_w < 1 || ui->windows[i].pop_h < 1) {
            continue;
        }
        if (ui_in_rect(mx, my, ui->windows[i].pop_x, ui->windows[i].pop_y,
                       ui->windows[i].pop_w, ui->windows[i].pop_h)) {
            pop = &ui->windows[i];
            break;
        }
    }
    cover = ui_window_at(mx, my);
    if (pop != NULL) {
        if (cover < 0 || &ui->windows[cover] == pop || ui->windows[cover].z < pop->z) {
            return pop;
        }
    }
    if (cover < 0 || !ui_window_input_allowed(cover)) {
        return NULL;
    }
    return &ui->windows[cover];
}

static void
wheel_nudge(UiWindow *w, int dx, int dy, int stepx, int stepy)
{
    int cx, cy, cw, ch, oldx, oldy, maxs;

    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    oldx = w->scroll_x;
    oldy = w->scroll_y;
    if (dy != 0 && w->content_h > ch) {
        w->scroll_y += dy * stepy;
    }
    if (dx != 0 && !w->scroll_vertical_only && w->content_w > cw) {
        w->scroll_x += dx * stepx;
    }
    maxs = w->content_h - ch;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_y < 0) {
        w->scroll_y = 0;
    } else if (w->scroll_y > maxs) {
        w->scroll_y = maxs;
    }
    maxs = w->content_w - cw;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_x < 0) {
        w->scroll_x = 0;
    } else if (w->scroll_x > maxs) {
        w->scroll_x = maxs;
    }
    if (w->scroll_x != oldx || w->scroll_y != oldy) {
        ui_invalidate_window(w);
    }
}

int
ui_wheel_dispatch(GrEvent *ev)
{
    UiState *ui;
    UiWindow *w;
    int mx, my, dx, dy, kind;

    if (ev == NULL || ev->type != GREV_MOUSE) {
        return 0;
    }
    kind = wheel_motion(ev->p1, &dx, &dy);
    if (kind == 0) {
        return 0;
    }
    /* A release is the other half of the notch. It does not scroll. */
    if (kind == 2) {
        return 1;
    }
    ui = ui_get();
    if (ui->menu_open >= 0) {
        if (g_wheel) {
            ui_menu_wheel((int)ev->p2, (int)ev->p3, dy);
        }
        return 1;
    }
    if (wheel_eaten(ui) || !g_wheel || ui->dialog_open || ui->progress_open) {
        return 1;
    }
    if (ui->modal.open && !ui->modal_input_suspended) {
        if (ui->modal.wheel) {
            ui->modal.wheel((int)ev->p2, (int)ev->p3, dy);
        }
        return 1;
    }
    if (ui->fullscreen != NULL) {
        return 1;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    w = wheel_window(ui, mx, my);
    if (w == NULL) {
        return 1;
    }
    if (w->on_wheel != NULL) {
        w->on_wheel(w, mx, my, dx, dy);
        return 1;
    }
    if (ui_window_has_scroll(w)) {
        wheel_nudge(w, dx, dy, w->wheel_step_x, w->wheel_step_y);
    }
    return 1;
}
