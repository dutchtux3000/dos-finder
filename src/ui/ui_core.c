#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "ui/damage.h"
#include "platform/plat.h"
#include "app/app.h"
#include "app/menus.h"
#include "editor/editor.h"

static UiState g_ui;
static int g_dblclick_ms = 500;
static UiDamageList g_dmg;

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
    g_dmg.all = 1;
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

void
ui_invalidate_window(const UiWindow *w)
{
    if (w == NULL || !w->in_use) {
        return;
    }
    ui_invalidate(w->x, w->y, w->w + UI_SHADOW, w->h + UI_SHADOW);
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
static void
paint_region(int x, int y, int w, int h)
{
    int x2, y2;
    int mx, my, mw, mh;

    x2 = x + w - 1;
    y2 = y + h - 1;
    ui_clip_push(x, y, x2, y2);

    if (y2 >= UI_MENUBAR_H) {
        ui_draw_desktop_in(x, y, w, h);
    }
    ui_draw_windows_in(x, y, w, h);
    if (y < UI_MENUBAR_H) {
        ui_draw_menubar();
    }
    if (g_ui.menu_open >= 0) {
        ui_menu_pulldown_rect(g_ui.menu_open, &mx, &my, &mw, &mh);
        if (overlay_hits(mx, my, mw + UI_SHADOW, mh + UI_SHADOW, x, y, w, h)) {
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
    if (g_ui.dialog_open) {
        mx = g_ui.dialog.x - UI_DIALOG_FRAME;
        my = g_ui.dialog.y - UI_DIALOG_FRAME;
        mw = g_ui.dialog.w + 2 * UI_DIALOG_FRAME + UI_SHADOW;
        mh = g_ui.dialog.h + 2 * UI_DIALOG_FRAME + UI_SHADOW;
        if (overlay_hits(mx, my, mw, mh, x, y, w, h)) {
            ui_draw_dialog();
        }
    }
    if (g_ui.picker_open && ui_picker_hits(x, y, w, h)) {
        ui_draw_picker();
    }
    if (g_ui.tracking == UI_TRACK_MARQUEE) {
        norm_box(g_ui.track_orig_x, g_ui.track_orig_y,
                 g_ui.mouse_x, g_ui.mouse_y, &mx, &my, &mw, &mh);
        if (overlay_hits(mx, my, mw, mh, x, y, w, h)) {
            GrBox(g_ui.track_orig_x, g_ui.track_orig_y,
                  g_ui.mouse_x, g_ui.mouse_y, GrBlack());
        }
    }
    if (g_ui.tracking == UI_TRACK_DRAG_ICON && g_ui.drag_moved) {
        mx = g_ui.mouse_x - 16;
        my = g_ui.mouse_y - 16;
        if (overlay_hits(mx, my, 33, 33, x, y, w, h)) {
            GrBox(mx, my, g_ui.mouse_x + 16, g_ui.mouse_y + 16, GrBlack());
        }
    }
    ui_clip_pop();
}

static void
blit_region(GrContext *saved, int x, int y, int w, int h)
{
    int mb, x2, y2;

    x2 = x + w - 1;
    y2 = y + h - 1;
    GrSetContext(saved);
    mb = GrMouseBlock(NULL, x, y, x2, y2);
    GrBitBlt(GrScreenContext(), x, y, g_ui.back, x, y, x2, y2, GrWRITE);
    GrMouseUnBlock(mb);
    GrSetContext(g_ui.back);
}

void
ui_frame(void)
{
    GrContext saved;
    UiDamage local[UI_DAMAGE_MAX];
    int n, i, all;

    if (g_ui.back == NULL || !g_ui.dirty) {
        return;
    }
    menus_apply_front();
    all = g_dmg.all;
    n = g_dmg.n;
    if (!all && n == 0) {
        all = 1;
    }
    if (!all) {
        for (i = 0; i < n; i++) {
            local[i] = g_dmg.r[i];
        }
    }
    ui_damage_reset(&g_dmg);
    g_ui.dirty = 0;

    GrSaveContext(&saved);
    GrSetContext(g_ui.back);
    ui_clip_reset();
    if (all) {
        paint_region(0, 0, GrScreenX(), GrScreenY());
        blit_region(&saved, 0, 0, GrScreenX(), GrScreenY());
    } else {
        for (i = 0; i < n; i++) {
            paint_region(local[i].x, local[i].y, local[i].w, local[i].h);
            blit_region(&saved, local[i].x, local[i].y, local[i].w, local[i].h);
        }
    }
    ui_clip_reset();
    GrSetContext(&saved);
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
inval_closebox(const UiWindow *w)
{
    ui_invalidate(w->x + UI_FRAME + UI_CLOSEBOX_INSET,
                  w->y + UI_FRAME + 3, UI_CLOSEBOX, UI_CLOSEBOX);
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
static void
focus_desktop(void)
{
    int prev;

    prev = g_ui.active_win;
    if (prev < 0) {
        return;
    }
    g_ui.active_win = -1;
    if (prev < UI_MAX_WINDOWS && g_ui.windows[prev].in_use) {
        ui_invalidate_window(&g_ui.windows[prev]);
    }
    ui_invalidate(0, 0, UI_SCREEN_W, UI_MENUBAR_H);
}

static void
desk_select(int idx, int extend)
{
    int i;
    unsigned char was[UI_MAX_DESK_ICONS];

    for (i = 0; i < g_ui.ndesk && i < UI_MAX_DESK_ICONS; i++) {
        was[i] = (unsigned char)g_ui.desk[i].selected;
    }
    if (!extend) {
        for (i = 0; i < g_ui.ndesk; i++) {
            g_ui.desk[i].selected = 0;
        }
    }
    if (idx >= 0 && idx < g_ui.ndesk) {
        g_ui.desk[idx].selected = 1;
        app_deselect_folders();
    }
    for (i = 0; i < g_ui.ndesk && i < UI_MAX_DESK_ICONS; i++) {
        if (was[i] != (unsigned char)g_ui.desk[i].selected) {
            ui_invalidate_icon_at(g_ui.desk[i].x, g_ui.desk[i].y);
        }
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
        focus_desktop();
        return;
    }

    focus_desktop();
    if (!shift) {
        desk_select(-1, 0);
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
        int destroyed;
        destroyed = 0;
        w = &g_ui.windows[g_ui.track_win];
        if (w->in_use && ui_hit_closebox(w, mx, my)) {
            if (w->close_query == NULL || w->close_query(w)) {
                ui_window_destroy(g_ui.track_win);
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
    if (g_ui.tracking == UI_TRACK_TITLE || g_ui.tracking == UI_TRACK_GROW
        || g_ui.tracking == UI_TRACK_SCROLL_V || g_ui.tracking == UI_TRACK_SCROLL_H) {
        g_ui.tracking = UI_TRACK_NONE;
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
    if (g_ui.tracking == UI_TRACK_CLOSEBOX) {
        inval_closebox(w);
        return;
    }
    if (g_ui.tracking == UI_TRACK_ZOOMBOX) {
        inval_zoombox(w);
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
        int ox, oy;
        ox = w->x;
        oy = w->y;
        nx = mx - g_ui.track_wx;
        ny = my - g_ui.track_wy;
        if (ny < UI_MENUBAR_H) {
            ny = UI_MENUBAR_H;
        }
        w->x = nx;
        w->y = ny;
        if (ox != nx || oy != ny) {
            ui_invalidate(ox, oy, w->w + UI_SHADOW, w->h + UI_SHADOW);
            ui_invalidate_window(w);
        }
    } else if (g_ui.tracking == UI_TRACK_GROW) {
        int ow, oh, uw, uh;
        ow = w->w;
        oh = w->h;
        nw = g_ui.track_orig_w + (mx - g_ui.track_wx);
        nh = g_ui.track_orig_h + (my - g_ui.track_wy);
        nw = plat_clamp_int(nw, w->min_w, UI_SCREEN_W - w->x);
        nh = plat_clamp_int(nh, w->min_h, UI_SCREEN_H - w->y);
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
