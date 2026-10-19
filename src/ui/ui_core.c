#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/plat.h"
#include "app/app.h"
#include "app/menus.h"
#include "editor/editor.h"

static UiState g_ui;
static int g_dblclick_ms = 500;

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

UiState *
ui_get(void)
{
    return &g_ui;
}

void
ui_mark_dirty(void)
{
    g_ui.dirty = 1;
}

int
ui_is_tracking(void)
{
    return g_ui.tracking != UI_TRACK_NONE;
}

int
ui_init(void)
{
    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.menu_open = -1;
    g_ui.menu_hilite = -1;
    g_ui.active_win = -1;
    g_ui.last_click_icon = -1;
    g_ui.track_win = -1;
    g_ui.drag_from = -2;
    g_ui.mouse_x = GrScreenX() / 2;
    g_ui.mouse_y = GrScreenY() / 2;
    patterns_init();
    icons_init();
    g_ui.back = GrCreateContext(GrScreenX(), GrScreenY(), NULL, NULL);
    if (g_ui.back == NULL) {
        return 0;
    }
    ui_mark_dirty();
    return 1;
}

int
ui_recreate_backbuffer(void)
{
    if (g_ui.back) {
        GrDestroyContext(g_ui.back);
        g_ui.back = NULL;
    }
    g_ui.back = GrCreateContext(GrScreenX(), GrScreenY(), NULL, NULL);
    if (g_ui.back == NULL) {
        return 0;
    }
    ui_mark_dirty();
    return 1;
}

void
ui_shutdown(void)
{
    ui_cursors_shutdown();
    if (g_ui.back) {
        GrDestroyContext(g_ui.back);
        g_ui.back = NULL;
    }
}

void
ui_frame(void)
{
    GrContext saved;
    int mb;

    if (g_ui.back == NULL) {
        return;
    }
    menus_apply_front();
    GrSaveContext(&saved);
    GrSetContext(g_ui.back);

    ui_draw_desktop_layer();
    ui_draw_windows();
    ui_draw_menubar();
    if (g_ui.menu_open >= 0) {
        ui_draw_pulldown();
    }
    /* Progress stays behind overwrite/error dialogs so Confirm remains readable. */
    if (g_ui.progress_open) {
        ui_draw_progress();
    }
    if (g_ui.dialog_open) {
        ui_draw_dialog();
    }
    if (g_ui.picker_open) {
        ui_draw_picker();
    }
    if (g_ui.tracking == UI_TRACK_MARQUEE) {
        int x0, y0, x1, y1;
        x0 = g_ui.track_orig_x;
        y0 = g_ui.track_orig_y;
        x1 = g_ui.mouse_x;
        y1 = g_ui.mouse_y;
        GrBox(x0, y0, x1, y1, GrBlack());
    }
    if (g_ui.tracking == UI_TRACK_DRAG_ICON && g_ui.drag_moved) {
        GrBox(g_ui.mouse_x - 16, g_ui.mouse_y - 16,
              g_ui.mouse_x + 16, g_ui.mouse_y + 16, GrBlack());
    }

    GrSetContext(&saved);
    mb = GrMouseBlock(NULL, 0, 0, GrMaxX(), GrMaxY());
    GrBitBlt(GrScreenContext(), 0, 0,
             g_ui.back, 0, 0, g_ui.back->gc_xmax, g_ui.back->gc_ymax, GrWRITE);
    GrMouseUnBlock(mb);
    g_ui.dirty = 0;
}

static int
desk_hit(int mx, int my)
{
    int i;
    for (i = 0; i < g_ui.ndesk; i++) {
        if (ui_in_rect(mx, my, g_ui.desk[i].x, g_ui.desk[i].y,
                       UI_ICON, UI_ICON + UI_ICON_LABEL_H)) {
            return i;
        }
    }
    return -1;
}

static void
desk_select(int idx, int extend)
{
    int i;
    if (!extend) {
        for (i = 0; i < g_ui.ndesk; i++) {
            g_ui.desk[i].selected = 0;
        }
    }
    if (idx >= 0 && idx < g_ui.ndesk) {
        g_ui.desk[idx].selected = 1;
        app_deselect_folders();
    }
    ui_mark_dirty();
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
    hy = w->y + w->h - UI_FRAME - UI_SCROLL_W;
    if (ui_in_rect(mx, my, vx, vy, UI_SCROLL_W, vh + UI_SCROLL_W)) {
        return 1;
    }
    if (ui_in_rect(mx, my, cx, hy, cw + UI_SCROLL_W, UI_SCROLL_W)) {
        return 1;
    }
    return 0;
}

static UiWindow *
open_popup(void)
{
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (g_ui.windows[i].in_use && g_ui.windows[i].pop_open) {
            return &g_ui.windows[i];
        }
    }
    return NULL;
}

static void
handle_mouse_down(int mx, int my, long t, int shift)
{
    int idx, dhit, front;
    UiWindow *w;
    UiWindow *pop;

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

    /* A settings list consumes a click outside its window, the same
     * way the folder menu consumes a click outside itself. */
    pop = open_popup();
    if (pop != NULL && !ui_in_rect(mx, my, pop->x, pop->y, pop->w, pop->h)) {
        ui_dismiss_popups();
        return;
    }

    idx = ui_window_at(mx, my);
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
        if (w->kind == UI_WK_FOLDER) {
            app_deselect_desktop();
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
            ui_mark_dirty();
            return;
        }
        if (front == idx && ui_hit_zoombox(w, mx, my)) {
            g_ui.tracking = UI_TRACK_ZOOMBOX;
            g_ui.track_win = idx;
            ui_mark_dirty();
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
            g_ui.track_orig_w = w->w;
            g_ui.track_orig_h = w->h;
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
            w->event_content(w, &ev);
        }
        return;
    }

    dhit = desk_hit(mx, my);
    if (dhit >= 0) {
        if (t - g_ui.last_click_time < (long)ui_dblclick_ms()
            && g_ui.last_click_icon == dhit
            && mx - g_ui.last_click_x < 6 && mx - g_ui.last_click_x > -6) {
            desk_select(dhit, 0);
            app_open_desk_icon(dhit);
        } else {
            if (!g_ui.desk[dhit].selected) {
                desk_select(dhit, shift);
            } else {
                app_deselect_folders();
            }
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
        g_ui.active_win = -1;
        return;
    }

    g_ui.active_win = -1;
    if (!shift) {
        desk_select(-1, 0);
    } else {
        ui_mark_dirty();
    }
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
        w = &g_ui.windows[g_ui.track_win];
        if (w->in_use && ui_hit_closebox(w, mx, my)) {
            if (w->close_query == NULL || w->close_query(w)) {
                ui_window_destroy(g_ui.track_win);
            }
        }
        g_ui.tracking = UI_TRACK_NONE;
        ui_mark_dirty();
        return;
    }
    if (g_ui.tracking == UI_TRACK_ZOOMBOX) {
        w = &g_ui.windows[g_ui.track_win];
        if (w->in_use && ui_hit_zoombox(w, mx, my)) {
            ui_window_zoom_toggle(w);
        }
        g_ui.tracking = UI_TRACK_NONE;
        ui_mark_dirty();
        return;
    }
    if (g_ui.tracking == UI_TRACK_TITLE || g_ui.tracking == UI_TRACK_GROW
        || g_ui.tracking == UI_TRACK_SCROLL_V || g_ui.tracking == UI_TRACK_SCROLL_H) {
        g_ui.tracking = UI_TRACK_NONE;
        ui_mark_dirty();
        return;
    }
    if (g_ui.tracking == UI_TRACK_DRAG_ICON) {
        app_drag_drop(mx, my, g_ui.kb_ctrl);
        return;
    }
    if (g_ui.tracking == UI_TRACK_MARQUEE) {
        app_marquee_end(mx, my);
        return;
    }
    if (g_ui.tracking == UI_TRACK_CARET) {
        g_ui.tracking = UI_TRACK_NONE;
        ui_mark_dirty();
        return;
    }
    /* Modeless windows (Settings) track buttons themselves. Clear tracking
     * before the callback so a modal alert opened from the click does not
     * inherit the press. */
    if (!g_ui.dialog_open && g_ui.tracking == UI_TRACK_BTN) {
        idx = g_ui.track_win;
        g_ui.tracking = UI_TRACK_NONE;
        if (idx >= 0 && idx < UI_MAX_WINDOWS && g_ui.windows[idx].in_use) {
            forward_content(&g_ui.windows[idx], GREV_MOUSE,
                            GRMOUSE_LB_RELEASED, mx, my);
        }
        ui_mark_dirty();
        return;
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
        app_drag_update(mx, my);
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
    if (g_ui.track_win < 0 || g_ui.track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &g_ui.windows[g_ui.track_win];
    if (!w->in_use) {
        return;
    }
    g_ui.mouse_x = mx;
    g_ui.mouse_y = my;
    if (g_ui.tracking == UI_TRACK_CLOSEBOX
        || g_ui.tracking == UI_TRACK_ZOOMBOX) {
        ui_mark_dirty();
        return;
    }
    if (g_ui.tracking == UI_TRACK_CARET) {
        editor_mouse_drag(mx, my);
        return;
    }
    if (g_ui.tracking == UI_TRACK_MARQUEE) {
        app_marquee_update(mx, my);
        return;
    }
    if (g_ui.tracking == UI_TRACK_TITLE) {
        nx = mx - g_ui.track_wx;
        ny = my - g_ui.track_wy;
        if (ny < UI_MENUBAR_H) {
            ny = UI_MENUBAR_H;
        }
        w->x = nx;
        w->y = ny;
        ui_mark_dirty();
    } else if (g_ui.tracking == UI_TRACK_GROW) {
        nw = g_ui.track_orig_w + (mx - g_ui.track_wx);
        nh = g_ui.track_orig_h + (my - g_ui.track_wy);
        nw = plat_clamp_int(nw, w->min_w, UI_SCREEN_W - w->x);
        nh = plat_clamp_int(nh, w->min_h, UI_SCREEN_H - w->y);
        w->w = nw;
        w->h = nh;
        ui_mark_dirty();
    } else if (g_ui.tracking == UI_TRACK_SCROLL_V
               || g_ui.tracking == UI_TRACK_SCROLL_H) {
        ui_scroll_move(mx, my);
    }
}

void
ui_dispatch(GrEvent *ev)
{
    int mx, my, shift, front;

    if (ev->type == GREV_WMEND) {
        app_request_quit();
        return;
    }
    if (ev->type == GREV_EXPOSE) {
        if (ev->kbstat == 0) {
            ui_mark_dirty();
        }
        return;
    }
    if (ev->type == GREV_KEY) {
        g_ui.kb_ctrl = (ev->kbstat & GRKBS_CTRL) ? 1 : 0;
        if (g_ui.dialog_open) {
            ui_dialog_handle_key(ev);
            return;
        }
        if (ui_menu_handle_key(ev)) {
            return;
        }
        if (editor_front_is_doc()) {
            editor_key(editor_front(), &g_ui.windows[ui_window_front()], ev);
            return;
        }
        front = g_ui.active_win;
        if (front >= 0 && front < UI_MAX_WINDOWS
            && g_ui.windows[front].in_use
            && g_ui.windows[front].event_content
            && g_ui.windows[front].event_content(&g_ui.windows[front], ev)) {
            return;
        }
        app_handle_key(ev);
        return;
    }
    if (ev->type == GREV_MOUSE) {
        mx = (int)ev->p2;
        my = (int)ev->p3;
        shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
        g_ui.kb_ctrl = (ev->kbstat & GRKBS_CTRL) ? 1 : 0;
        g_ui.mouse_x = mx;
        g_ui.mouse_y = my;
        if (ev->p1 == GRMOUSE_LB_PRESSED) {
            handle_mouse_down(mx, my, ev->time, shift);
        } else if (ev->p1 == GRMOUSE_LB_RELEASED) {
            handle_mouse_up(mx, my);
        }
        ui_cursor_update(mx, my);
        return;
    }
    if (ev->type == GREV_MMOVE) {
        mx = (int)ev->p2;
        my = (int)ev->p3;
        g_ui.mouse_x = mx;
        g_ui.mouse_y = my;
        handle_mouse_move(mx, my);
        ui_cursor_update(mx, my);
        return;
    }
}
