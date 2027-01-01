#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/font_backend.h"
#include "res/resources.h"

/* Exercise routing without a graphics mode. Include the core so mouse
 * gestures can be tested without invoking the hardware cursor update. */
#include "../src/ui/ui_core.c"

static int keys, content_keys, captures, commands, quits, moves, releases;
static int consume_content, consume_capture;
static int presses, press_x, press_y, dismisses;
/* Filled 32 px icon with one clear pixel at (5, 4). The neighbor (4, 4)
 * is then an edge, and (4 + 4) is even so that neighbor is ink. */
static unsigned char g_shape_px[ICON_SIZE * ICON_SIZE];
static const UiIcon g_shape_icon = {"shape", g_shape_px, NULL};

static void
key(GrEvent *ev)
{
    assert(ev->type == GREV_KEY);
    keys++;
}

static int
content(UiWindow *w, GrEvent *ev)
{
    assert(w == &ui_get()->windows[0]);
    if (ev->type == GREV_KEY) {
        content_keys++;
        return consume_content;
    }
    if (ev->type == GREV_MOUSE) {
        presses++;
        press_x = (int)ev->p2;
        press_y = (int)ev->p3;
        return 1;
    }
    assert(ev->type == GREV_MMOVE && ev->p2 == 30 && ev->p3 == 40);
    moves++;
    return 1;
}

static void
pop_gone(UiWindow *w)
{
    dismisses++;
    w->pop_open = 0;
    w->pop_w = 0;
    w->pop_h = 0;
}

static int
capture(UiWindow *w, GrEvent *ev)
{
    assert(w == &ui_get()->windows[0] && ev->type == GREV_KEY);
    captures++;
    return consume_capture;
}

static int
shortcut(int code)
{
    return code == GrKey_Control_Q ? 77 : 0;
}

static void
command(int code)
{
    assert(code == 77 && ui_get()->menu_open == -1);
    commands++;
}

static void
quit(void)
{
    quits++;
}
static void
drag(int x, int y)
{
    assert(x == 30 && y == 40);
    moves++;
}
static void
drop(int x, int y, int ctrl)
{
    assert(x == 30 && y == 40 && ctrl == 1);
    releases++;
    ui_get()->tracking = UI_TRACK_NONE;
}
static void
marquee_end(int x, int y)
{
    assert(x == 30 && y == 40);
    releases++;
    ui_get()->tracking = UI_TRACK_NONE;
}

static int modal_notches;
static void
modal_wheel(int x, int y, int dy)
{
    assert(ui_get()->modal.open && x == 40 && y == 90 && dy == 1);
    modal_notches++;
}

static int desktop_open_mode, desktop_opens, desktop_keys;
static int desktop_nav_keys;

static void
desktop_nav(GrEvent *ev)
{
    assert(ui_get()->active_win == -1 && ev->p1 == GrKey_Down);
    desktop_nav_keys++;
}

static int
desktop_content(UiWindow *w, GrEvent *ev)
{
    assert(w == &ui_get()->windows[ui_get()->active_win]);
    if (ev->type == GREV_KEY) {
        desktop_keys++;
        return 1;
    }
    return 0;
}

static void
desktop_open(int index)
{
    int idx;

    assert(index == 0 && ui_get()->active_win == -1);
    desktop_opens++;
    if (desktop_open_mode == 0) {
        idx = ui_window_create(12345, "Opened", 200, 100, 300, 200);
        assert(idx == 1);
        ui_get()->windows[idx].event_content = desktop_content;
    } else if (desktop_open_mode == 1) {
        ui_window_raise(0);
    }
}

static void
test_desktop_open_focus(void)
{
    UiState *ui;
    UiHandlers handlers;
    GrEvent ev;
    int mode, before;

    ui = ui_get();
    for (mode = 0; mode < 3; mode++) {
        memset(ui, 0, sizeof(*ui));
        ui->active_win = ui->menu_open = ui->overlay_win = -1;
        ui->last_click_icon = -1;
        assert(ui_window_create(12345, "Existing", 200, 100, 300, 200) == 0);
        ui->windows[0].event_content = desktop_content;
        ui->ndesk = 1;
        ui->desk[0].x = 10;
        ui->desk[0].y = 100;
        memset(&handlers, 0, sizeof(handlers));
        handlers.desktop_open = desktop_open;
        ui_set_handlers(&handlers);
        desktop_open_mode = mode;
        before = desktop_opens;

        handle_mouse_down(15, 105, 10000, 0);
        handle_mouse_up(15, 105);
        assert(ui->active_win == -1 && desktop_opens == before);
        handle_mouse_down(15, 105, 10001, 0);
        handle_mouse_up(15, 105);
        assert(desktop_opens == before + 1);
        assert(ui->active_win == (mode == 0 ? 1 : mode == 1 ? 0 : -1));
        if (mode < 2) {
            before = desktop_keys;
            memset(&ev, 0, sizeof(ev));
            ev.type = GREV_KEY;
            ev.p1 = 'a';
            ev.time = 11000 + mode * 1000;
            ui_dispatch(&ev);
            assert(desktop_keys == before + 1);
        }
        handle_mouse_down(10, 400, 12000, 0);
        handle_mouse_up(10, 400);
        assert(ui->active_win == -1);
    }
    ui_set_handlers(NULL);
}

static void
test_desktop_command_focus(void)
{
    UiState *ui;
    UiWindow *w;
    UiHandlers handlers;
    GrEvent ev;
    int z, before;

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->active_win = ui->menu_open = ui->overlay_win = -1;
    assert(ui_window_create(12345, "Existing", 200, 100, 300, 200) == 0);
    w = &ui->windows[0];
    w->event_content = desktop_content;
    z = w->z;
    ui->ndesk = 1;
    ui->desk[0].selected = 1;
    memset(&handlers, 0, sizeof(handlers));
    handlers.key = desktop_nav;
    ui_set_handlers(&handlers);

    ui_window_set_frame(w, 140, 100, 290, 200);
    ui_focus_desktop();
    assert(ui_window_front() == -1 && w->in_use && w->z == z);
    assert(w->x == 140 && w->w == 290 && ui->desk[0].selected);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Down;
    ev.time = 22001;
    ui_dispatch(&ev);
    assert(desktop_nav_keys == 1);

    ui_window_raise(0);
    before = desktop_keys;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(desktop_keys == before + 1 && desktop_nav_keys == 1);
    ui_set_handlers(NULL);
}

static void
test_generic_windows(void)
{
    UiState *ui;
    UiWindow *w;
    GrEvent ev;
    int i, owner, other;
    const char *lines[3];

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->active_win = ui->menu_open = ui->overlay_win = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        assert(ui_window_create(12345, "Custom", 20, 50, 300, 200) == i);
        w = &ui->windows[i];
        assert(!w->has_scroll && !w->has_info && !w->has_zoom && !w->has_grow);
    }
    assert(ui_window_create(12345, "Full", 20, 50, 300, 200) == -1);
    for (i = 1; i < UI_MAX_WINDOWS; i++) {
        ui->windows[i].in_use = 0;
    }
    ui->active_win = 0;
    w = &ui->windows[0];
    w->has_scroll = 1;
    w->wheel_step_x = 11;
    w->wheel_step_y = 17;
    w->content_h = 1000;
    w->content_cursor = UI_CUR_HAND;
    assert(ui_window_has_scroll(w) && ui_cursor_at(40, 90) == UI_CUR_HAND);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_B5_PRESSED;
    ev.p2 = 40;
    ev.p3 = 90;
    assert(ui_wheel_dispatch(&ev) && w->scroll_y == 17);
    ui->modal.open = 1;
    ui->modal.wheel = modal_wheel;
    assert(ui_wheel_dispatch(&ev) && modal_notches == 1 && w->scroll_y == 17);
    ui_dispatch_overlay(&ev);
    assert(ui->modal.open && !ui->modal_input_suspended);
    assert(modal_notches == 1 && w->scroll_y == 34);
    ui->modal.open = 0;
    lines[0] = "Arbitrary job";
    lines[1] = "Stage";
    lines[2] = "Details";
    assert(ui_progress_show(&owner, lines, 3, 7, 20, 0, 1));
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = w->x + 50;
    ev.p3 = w->y + 8;
    ev.time = 2000;
    ui_dispatch(&ev);
    assert(ui->tracking == UI_TRACK_NONE && !ui->progress.cancelled);
    ev.p1 = GRMOUSE_LB_RELEASED;
    ui_dispatch(&ev);
    ev.p2 = ui->progress.x + ui->progress.w - 30;
    ev.p3 = ui->progress.y + ui->progress.h - 17;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ui_dispatch(&ev);
    assert(ui->progress.cancel_pressed && !ui->progress.cancelled);
    ev.p1 = GRMOUSE_LB_RELEASED;
    ui_dispatch(&ev);
    assert(ui->progress.cancelled);
    ui->progress.cancelled = 0;
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Escape;
    ui_dispatch(&ev);
    assert(ui->progress.cancelled);
    assert(!ui_progress_show(&other, lines, 2, 0, 1, 0, 1));
    assert(ui->progress.done == 7 && ui->progress.nlines == 3);
    assert(ui_progress_show(&owner, lines, 2, 10, 20, 1, 0));
    assert(ui->progress.cancelled && ui->progress.nlines == 2);
    assert(ui->progress.indeterminate && ui->progress.cancel_off);
    ui->progress.cancelled = 0;
    ui_dispatch(&ev);
    assert(!ui->progress.cancelled);
    ui_progress_end();
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_B5_PRESSED;
    ev.p2 = 40;
    ev.p3 = 90;
    ui_dispatch(&ev);
    assert(w->scroll_y == 51);
}

static void
test_window_switching(void)
{
    UiState *ui;
    GrEvent ev;
    int before;

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->active_win = ui->menu_open = ui->overlay_win = -1;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Control_Tab;
    ev.kbstat = GRKBS_CTRL;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == -1); /* No windows. */
    ui->windows[0].in_use = 1;
    ui->windows[0].capture_key = capture;
    ui->windows[0].event_content = content;
    consume_capture = consume_content = 1;
    before = captures;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 0 && captures == before);
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 0); /* One window. */
    ui->windows[2].in_use = ui->windows[5].in_use = 1;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 2);
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 5);
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 0); /* Stable cycle despite raising. */
    ev.p1 = GrKey_Alt_Tab;
    ev.kbstat = GRKBS_ALT | GRKBS_SHIFT;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 5);
    ev.p1 = GrKey_Control_Tab;
    ev.kbstat = GRKBS_CTRL | GRKBS_SHIFT;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 2);
    ui->windows[2].in_use = 0;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 0); /* Closed slots are skipped. */
    ev.p1 = GrKey_BackTab;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 5);
    ev.p1 = GrKey_Alt_Tab;
    ev.kbstat = GRKBS_ALT;
    ui->active_win = -1;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 0); /* Desktop enters the cycle. */
    ui->menu_open = 0;
    ui->windows[0].pop_open = 1;
    ui->windows[0].pop_dismiss = pop_gone;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 5 && ui->menu_open == -1);
    assert(!ui->windows[0].pop_open);
    ui->dialog_open = 1;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 5);
    ui->dialog_open = 0;
    ui->modal.open = 1;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 5);
    ev.time += 1000;
    ui_dispatch_overlay(&ev);
    assert(ui->active_win == 5); /* Overlay retains modal ownership. */
    ui->modal.open = 0;
    ui->progress_open = 1;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 5);
    ui->progress_open = 0;
    ui->tracking = UI_TRACK_DRAG_ICON;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 5);
    ui->tracking = UI_TRACK_NONE;
    ui->active_win = 0;
    ev.p1 = GrKey_Tab;
    ev.kbstat = 0;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 0 && captures == before + 1);
    ev.kbstat = GRKBS_CTRL; /* Ctrl+I must not become task switching. */
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 0 && captures == before + 2);
    consume_capture = consume_content = 0;
}

static void
modal_damage(void)
{
    ui_invalidate(180, 110, 200, 150);
}

static int other_window_notches;

static int
owner_wheel(UiWindow *w, int x, int y, int dx, int dy)
{
    (void)w;
    (void)x;
    (void)y;
    (void)dx;
    (void)dy;
    assert(0);
    return 0;
}

static int
other_window_wheel(UiWindow *w, int x, int y, int dx, int dy)
{
    assert(w == &ui_get()->windows[2]);
    assert(x == 370 && y == 90 && dx == 0 && dy == 1);
    other_window_notches++;
    return 1;
}

static void
test_modal_window(void)
{
    UiState *ui;
    UiHandlers handlers;
    GrEvent ev;
    int old_commands, old_presses;

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->menu_open = ui->overlay_win = -1;
    ui->windows[1].in_use = ui->windows[2].in_use = 1;
    ui->windows[1].x = 30;
    ui->windows[1].y = 60;
    ui->windows[1].w = 280;
    ui->windows[1].h = 200;
    ui->windows[1].on_wheel = owner_wheel;
    ui->windows[2].x = 350;
    ui->windows[2].y = 60;
    ui->windows[2].w = ui->windows[2].h = 100;
    ui->windows[2].on_wheel = other_window_wheel;
    ui->windows[0].in_use = 1;
    ui->windows[0].modal_owner = &ui->windows[1];
    ui->windows[0].x = ui->windows[0].y = 120;
    ui->windows[0].w = ui->windows[0].h = 100;
    ui->windows[0].event_content = content;
    ui_window_raise(0);
    assert(ui->active_win == 0 && !ui_window_input_allowed(1));
    assert(!ui_close_window(1));
    memset(&handlers, 0, sizeof(handlers));
    handlers.shortcut_command = shortcut;
    handlers.command = command;
    ui_set_handlers(&handlers);

    old_presses = presses;
    handle_mouse_down(40, 90, 100, 0);
    assert(ui->active_win == 0 && presses == old_presses);
    handle_mouse_down(150, 170, 200, 0);
    assert(presses == old_presses + 1);
    handle_mouse_down(370, 90, 300, 0);
    assert(ui->active_win == 2);
    handle_mouse_down(40, 90, 400, 0);
    assert(ui->active_win == 2);
    handle_mouse_down(510, 400, 500, 0);
    assert(ui->active_win == -1);

    ui->nmenus = 1;
    strcpy(ui->menus[0].title, "File");
    handle_mouse_down(10, 10, 600, 0);
    assert(ui->menu_open == 0);
    handle_mouse_up(10, 10);
    ui_menu_close();

    old_commands = commands;
    ui_window_raise(1);
    assert(ui->active_win == 0);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Control_Q;
    ev.kbstat = GRKBS_CTRL;
    ev.time = 18000;
    ui_dispatch(&ev);
    assert(commands == old_commands + 1);
    ev.p1 = GrKey_Control_Tab;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(ui->active_win == 2);

    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_B5_PRESSED;
    ev.p2 = 40;
    ev.p3 = 90;
    assert(ui_wheel_dispatch(&ev));
    ui->modal.open = 1;
    ui->modal.wheel = modal_wheel;
    modal_notches = 0;
    assert(ui_wheel_dispatch(&ev) && modal_notches == 1);
    ui->modal.open = 0;
    modal_notches = 0;
    ev.p2 = 370;
    other_window_notches = 0;
    assert(ui_wheel_dispatch(&ev) && other_window_notches == 1);

    ui_window_raise(0);
    assert(ui_close_window(0));
    assert(ui_window_input_allowed(1) && ui->active_win == 1);
    ui_set_handlers(NULL);
}

static void
draw_fullscreen_test(UiWindow *w)
{
    assert(w == g_ui.fullscreen);
    GrFilledBox(0, 0, UI_SCREEN_W - 1, UI_SCREEN_H - 1, GrBlack());
}

/* A positive max stops grow and zoom. Zero still uses the whole screen. */
static void
test_grow_maximum(void)
{
    UiWindow *w;
    int nw, nh, aw, ah;

    w = &g_ui.windows[0];
    memset(w, 0, sizeof(*w));
    w->in_use = 1;
    w->has_grow = 1;
    w->has_zoom = 1;
    w->min_w = UI_WINDOW_MIN_W;
    w->min_h = UI_WINDOW_MIN_H;
    w->x = 40;
    w->y = 50;
    w->w = 200;
    w->h = 150;
    w->max_w = 220;
    w->max_h = 180;
    g_ui.track_orig_w = w->w;
    g_ui.track_orig_h = w->h;
    g_ui.track_wx = 100;
    g_ui.track_wy = 100;
    grow_size(w, 900, 800, &nw, &nh);
    assert(nw == 220 && nh == 180);
    grow_size(w, 0, 0, &nw, &nh);
    assert(nw == UI_WINDOW_MIN_W && nh == UI_WINDOW_MIN_H);

    w->max_w = 0;
    w->max_h = 0;
    grow_size(w, 900, 800, &nw, &nh);
    assert(nw == UI_SCREEN_W - w->x && nh == UI_SCREEN_H - w->y);

    w->x = 500;
    w->max_w = 220;
    w->max_h = 180;
    grow_size(w, 900, 800, &nw, &nh);
    assert(nw == UI_SCREEN_W - 500 && nh == 180);

    w->x = 40;
    w->max_w = 40;
    w->max_h = 40;
    grow_size(w, 900, 800, &nw, &nh);
    assert(nw == UI_WINDOW_MIN_W && nh == UI_WINDOW_MIN_H);

    w->max_w = 220;
    w->max_h = 180;
    w->w = 400;
    w->h = 300;
    ui_window_clamp_frame(w);
    assert(w->x == 40 && w->y == 50 && w->w == 220 && w->h == 180);

    w->w = 200;
    w->h = 150;
    ui_window_zoom_toggle(w);
    assert(w->zoomed && w->x == 40 && w->y == 50);
    assert(w->w == 220 && w->h == 180);
    assert(w->rest_w == 200 && w->rest_h == 150);
    ui_window_zoom_toggle(w);
    assert(!w->zoomed && w->x == 40 && w->y == 50);
    assert(w->w == 200 && w->h == 150);

    w->max_w = 0;
    w->max_h = 0;
    ui_window_zoom_toggle(w);
    assert(w->zoomed);
    assert(w->x == UI_ZOOM_MARGIN && w->y == UI_MENUBAR_H + UI_ZOOM_MARGIN);
    assert(w->w == UI_SCREEN_W - 2 * UI_ZOOM_MARGIN);
    assert(w->h == UI_SCREEN_H - UI_MENUBAR_H - 2 * UI_ZOOM_MARGIN);
    ui_window_zoom_toggle(w);
    assert(!w->zoomed && w->w == 200 && w->h == 150);

    w->max_w = 220;
    w->max_h = 180;
    w->w = 636;
    w->h = 456;
    grow_anchor(w, &aw, &ah);
    assert(aw == 220 && ah == 180);
    g_ui.track_orig_w = aw;
    g_ui.track_orig_h = ah;
    grow_size(w, 90, 100, &nw, &nh);
    assert(nw == 210 && nh == 180);

    /* Fit shrinks a wide frame to the picture. The shape stays put. */
    w->has_scroll = 1;
    w->aspect_w = 200;
    w->aspect_h = 400;
    w->max_w = 0;
    w->max_h = 0;
    w->x = 40;
    w->y = 50;
    w->w = 500;
    w->h = 280;
    ui_window_fit_aspect(w, &w->w, &w->h);
    assert(w->w == 140 && w->h == 280);
    ui_window_fit_aspect(w, &w->w, &w->h);
    assert(w->w == 140 && w->h == 280);
    w->w = 500;
    w->h = 280;
    ui_window_clamp_frame(w);
    assert(w->x == 40 && w->y == 50 && w->w == 140 && w->h == 280);
    w->w = 500;
    w->h = 280;
    grow_anchor(w, &aw, &ah);
    assert(aw == 140 && ah == 280);
    g_ui.track_orig_w = 500;
    g_ui.track_orig_h = 280;
    grow_size(w, 900, 800, &nw, &nh);
    assert(nw == 215 && nh == 430);
    g_ui.track_orig_w = 200;
    g_ui.track_orig_h = 80;
    grow_size(w, 100, 100, &nw, &nh);
    assert(nw == UI_WINDOW_MIN_W && nh == UI_WINDOW_MIN_H);
    w->aspect_w = 400;
    w->aspect_h = 200;
    nw = 300;
    nh = 400;
    ui_window_fit_aspect(w, &nw, &nh);
    assert(nw == 300 && nh == 178);
    ui_window_set_frame(w, 40, 50, 300, 400);
    assert(w->x == 40 && w->y == 50 && w->w == 300 && w->h == 178);

    memset(w, 0, sizeof(*w));
    g_ui.tracking = UI_TRACK_NONE;
}

static void
test_list_scrollbar(GrContext *back)
{
    int x = 30, y = 60, h = 132;
    int right = x + UI_SCROLL_W - 1;
    int track = h - 2 * UI_ARROW;
    int thumb = ui_thumb_len(track, 10, 50);
    int scroll, top, bottom;

    GrSetContext(back);
    for (scroll = 0; scroll <= 40; scroll += 20) {
        ui_draw_vscroll(x, y, h, scroll, 10, 50, 0);
        top = y + UI_ARROW + ui_thumb_pos(track, thumb, scroll, 10, 50);
        bottom = top + thumb - 1;
        if (scroll == 0) {
            top--;
        }
        if (scroll == 40) {
            bottom++;
        }
        assert(GrPixelC(back, x, top + 2) == GrBlack());
        assert(GrPixelC(back, right, top + 2) == GrBlack());
        assert(GrPixelC(back, x + 1, top + 2) == GrWhite());
        assert(GrPixelC(back, right - 1, top + 2) == GrWhite());
        assert(GrPixelC(back, x + 4, top) == GrBlack());
        assert(GrPixelC(back, x + 4, top + 1) == GrWhite());
        assert(GrPixelC(back, x + 4, bottom) == GrBlack());
        assert(GrPixelC(back, x + 4, bottom - 1) == GrWhite());
    }
    GrSetContext(GrScreenContext());
}

static void
test_vertical_scrollbar(GrContext *back)
{
    UiWindow *w;
    GrEvent ev;
    int x, y, width, height, vx, vy, vh, track, thumb, live, mode;

    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.back = back;
    g_ui.active_win = g_ui.menu_open = g_ui.track_win = -1;
    assert(ui_window_create(12345, "Vertical", 20, 50, 300, 240) == 0);
    w = &g_ui.windows[0];
    w->has_scroll = w->has_grow = w->scroll_vertical_only = 1;
    w->min_w = w->max_w = w->w;
    w->fixed_top = 100;
    w->content_h = 400;
    w->content_w = 500;
    w->wheel_step_x = 48;
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    ui_vscroll_rect(w, &vx, &vy, &vh);
    assert(vx == x + width && vy == y - 1);
    assert(y + height == w->y + w->h - UI_FRAME);
    assert(vy + vh == y + height - UI_GROWBOX);
    w->fixed_bottom = UI_SCROLL_W;
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    ui_vscroll_rect(w, &vx, &vy, &vh);
    assert(y + height == w->y + w->h - UI_FRAME - UI_SCROLL_W);
    assert(vy + vh == y + height);
    w->fixed_bottom = 0;
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    ui_vscroll_rect(w, &vx, &vy, &vh);
    assert(y + height == w->y + w->h - UI_FRAME);
    assert(!is_scroll_hit(w, vx, vy - 1));
    assert(!is_scroll_hit(w, x + 1, y + height - 1));
    assert(!is_scroll_hit(w, vx + 1, vy + vh));
    assert(ui_hit_growbox(w, vx + 1, vy + vh));

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_B7_PRESSED;
    ev.p2 = x;
    ev.p3 = y;
    assert(ui_wheel_dispatch(&ev) && w->scroll_x == 0);
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Right;
    assert(!ui_scroll_key(w, &ev) && w->scroll_x == 0);
    ev.p1 = GrKey_Down;
    assert(ui_scroll_key(w, &ev) && w->scroll_y == UI_LIST_ROW_H);
    ui_scroll_press(w, vx, vy + vh - 1);
    assert(w->scroll_y == 2 * UI_LIST_ROW_H && ui_scroll_repeat_ms() >= 0);
    ui_scroll_arrow_up();

    track = vh - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, height, w->content_h);
    for (live = 0; live <= 1; live++) {
        w->scroll_y = 0;
        ui_set_live_scroll(live);
        ui_scroll_press(w, vx, vy + UI_ARROW + thumb + 1);
        assert(w->scroll_y == height - UI_LIST_ROW_H);
        w->scroll_y = 0;
        ui_scroll_press(w, vx, vy + UI_ARROW + 1);
        assert(g_ui.tracking == UI_TRACK_SCROLL_V);
        ui_scroll_move(vx, vy + vh - UI_ARROW);
        assert(w->scroll_y == (live ? w->content_h - height : 0));
        ui_scroll_release();
        assert(w->scroll_y == w->content_h - height);
    }

    w->content_h = height;
    w->scroll_y = 0;
    ui_scroll_press(w, vx, vy + vh - 1);
    assert(w->scroll_y == 0 && ui_scroll_repeat_ms() < 0);
    ui_scroll_arrow_up();
    GrSetContext(back);
    ui_fill_white(x, y, vx + UI_SCROLL_W - 1, y + height - 1);
    ui_draw_scrollbars(w);
    assert(GrPixelC(back, x + 1, y + height - 1) == GrWhite());
    assert(GrPixelC(back, vx, vy + UI_ARROW) == GrBlack());
    assert(GrPixelC(back, vx + 3, vy + UI_ARROW + 4) == GrWhite());
    w->content_h = 400;
    /* Both, vertical, horizontal, neither, then a footer with and without
     * the horizontal bar. */
    for (mode = 0; mode < 6; mode++) {
        int gx = vx, gy = vy + vh;
        int i;

        w->fixed_bottom = mode >= 4 ? UI_SCROLL_W : 0;
        w->footer_scroll_left = mode >= 4 ? 136 : 0;
        w->scroll_vertical_only = mode == 1 || mode == 5;
        w->scroll_horizontal_only = mode == 2;
        w->has_scroll = mode != 3;
        ui_draw_window_chrome(w, 1);
        for (i = 0; i <= UI_GROWBOX; i++) {
            assert(GrPixelC(back, gx + i, gy) == GrBlack());
            assert(GrPixelC(back, gx, gy + i) == GrBlack());
            assert(GrPixelC(back, gx + i, gy + UI_GROWBOX) == GrBlack());
            assert(GrPixelC(back, gx + UI_GROWBOX, gy + i) == GrBlack());
        }
        for (i = 1; i < UI_GROWBOX; i++) {
            assert(GrPixelC(back, gx + i, gy - 1) == GrWhite());
            assert(GrPixelC(back, gx - 1, gy + i) == GrWhite());
            assert(GrPixelC(back, gx + i, gy + UI_GROWBOX - 1) == GrWhite());
            assert(GrPixelC(back, gx + UI_GROWBOX - 1, gy + i) == GrWhite());
        }
        if (w->has_scroll && !w->scroll_horizontal_only) {
            assert(GrPixelC(back, gx + 1, vy + UI_ARROW) == GrWhite());
            assert(GrPixelC(back, gx + UI_SCROLL_W - 1, vy + UI_ARROW + 4)
                   == GrWhite());
            assert(GrPixelC(back, gx + UI_SCROLL_W - 1, gy - UI_ARROW - 2)
                   != GrBlack());
            assert(GrPixelC(back, gx + UI_SCROLL_W, gy - 6) == GrBlack());
            assert(GrPixelC(back, gx + UI_SCROLL_W - 1, gy - 6) == GrWhite());
        }
        if (w->has_scroll && !w->scroll_vertical_only) {
            int left = w->footer_scroll_left ? x + w->footer_scroll_left : w->x;
            int start = x + w->footer_scroll_left + UI_ARROW;

            assert(GrPixelC(back, start, gy + 1) == GrWhite());
            assert(GrPixelC(back, start + 4, gy + UI_SCROLL_W - 1) == GrWhite());
            assert(GrPixelC(back, gx - UI_ARROW - 2, gy + UI_SCROLL_W - 1)
                   != GrBlack());
            assert(GrPixelC(back, left, gy + 6) == GrBlack());
            assert(GrPixelC(back, left + 1, gy + 6) == GrWhite());
            assert(GrPixelC(back, gx - 6, gy + UI_SCROLL_W) == GrBlack());
            assert(GrPixelC(back, gx - 6, gy + UI_SCROLL_W - 1) == GrWhite());
        }
    }
    ui_draw_progress_bar(x + 4, y + 4, 100, 25);
    assert(GrPixelC(back, x + 28, y + 8) == GrBlack());
    assert(GrPixelC(back, x + 29, y + 8) == GrWhite());
    GrSetContext(GrScreenContext());
}

static void
test_fullscreen(GrContext *back)
{
    UiWindow *w;
    GrEvent ev;

    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.back = back;
    g_ui.active_win = g_ui.menu_open = g_ui.track_win = -1;
    g_ui.mouse_y = 100;
    g_ui.nmenus = 1;
    strcpy(g_ui.menus[0].title, "Image");
    assert(ui_window_create(12345, "Behind", 20, 50, 300, 200) == 0);
    assert(ui_window_create(12345, "Picture", 40, 70, 320, 240) == 1);
    w = &g_ui.windows[1];
    w->draw_fullscreen = draw_fullscreen_test;
    ui_window_toggle_fullscreen(w);
    ui_frame();
    assert(g_ui.fullscreen == w && !ui_menubar_visible(&g_ui));
    assert(GrPixelC(back, 400, 1) == GrBlack());
    assert(GrPixelC(back, 60, 100) == GrBlack());
    ui_clock_refresh();
    assert(GrPixelC(back, 400, 1) == GrBlack());

    handle_mouse_down(21, 52, 0, 0);
    assert(g_ui.active_win == 1 && g_ui.tracking == UI_TRACK_NONE);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MMOVE;
    ev.p2 = 400;
    ev.p3 = UI_MENUBAR_H - 1;
    ui_dispatch(&ev);
    assert(!g_dmg.all && g_dmg.n == 1 && g_dmg.r[0].h == UI_MENUBAR_H);
    ui_frame();
    assert(GrPixelC(back, 400, 1) == GrWhite());
    ui_menu_open(0);
    ui_pointer_position(400, UI_MENUBAR_H);
    ui_frame();
    assert(ui_menubar_visible(&g_ui) && GrPixelC(back, 400, 1) == GrWhite());
    ui_menu_close();
    ui_frame();
    assert(!ui_menubar_visible(&g_ui) && GrPixelC(back, 400, 1) == GrBlack());

    ui_menu_open(0);
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Escape;
    ui_dispatch(&ev);
    assert(g_ui.fullscreen == NULL && g_ui.menu_open == -1);
    assert(w->x == 40 && w->y == 70 && w->w == 320 && w->h == 240);
    ui_window_toggle_fullscreen(w);
    ui_window_raise(0);
    assert(g_ui.fullscreen == NULL && g_ui.active_win == 0);
    ui_window_raise(1);
    ui_window_toggle_fullscreen(w);
    ui_window_destroy(1);
    assert(g_ui.fullscreen == NULL && g_ui.active_win == 0);
}

static void
test_meter_keys(void)
{
    GrEvent ev;
    int i;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    g_ui.dialog_open = 1;
    for (i = 0; i < 2; i++) {
        ev.p1 = i == 0 ? GrKey_F10 : GrKey_F11;
        ev.time += 1000;
        ui_dispatch(&ev);
        assert(!mem_on() && !perf_on() && !g_debug_drawn);
    }

    ui_meters_configure(0, 1);
    ui_redraw_debug_show();
    assert(mem_on() && !perf_on() && g_debug_drawn);
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(mem_on() && !perf_on());
    ev.p1 = GrKey_F10;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(!mem_on() && !perf_on() && !g_debug_drawn);
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(mem_on() && !perf_on() && g_debug_drawn);

    ui_redraw_debug_hide();
    ui_meters_configure(1, 0);
    assert(perf_on() && !mem_on());
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(perf_on() && !mem_on());
    ev.p1 = GrKey_F11;
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(!perf_on() && !mem_on());
    ev.time += 1000;
    ui_dispatch(&ev);
    assert(perf_on() && !mem_on());

    ui_redraw_debug_hide();
    ui_meters_configure(0, 0);
    g_ui.dialog_open = 0;
}

static int
folder_drag_boxes(int mx, int my, UiBox *out, int max)
{
    int i;

    assert(max == 4096);
    for (i = 0; i < max - 1; i++) {
        out[i] = (UiBox){-20, my, 16, 16, NULL};
    }
    out[max - 1] = (UiBox){mx + 600, my, 16, 16, NULL};
    return max;
}

static void
test_theme_colors(void)
{
    GrColor black, white;

    ui_colors_reset();
    black = ui_hw_black();
    white = ui_hw_white();
    assert(black != white && ui_color_black() == black && ui_color_white() == white);
    ui_set_dark(1);
    assert(ui_color_black() == white && ui_color_white() == black);
    assert(ui_hw_black() == black && ui_hw_white() == white);
    ui_set_dark(0);
    assert(ui_color_black() == black && ui_color_white() == white);
}

static void
test_drawing_primitives(void)
{
    GrColor ink, bg;
    int x1, y1, x2, y2;

    ink = ui_color_black();
    bg = ui_color_white();
    GrClearScreen(bg);
    GrSetClipBox(2, 3, 7, 8);
    ui_clip_get(&x1, &y1, &x2, &y2);
    assert(x1 == 2 && y1 == 3 && x2 == 7 && y2 == 8);
    ui_clip_reset();

    ui_clip_push(10, 10, 20, 20);
    ui_fill_rect(8, 8, 11, 11, ink);
    ui_line(8, 14, 22, 14, ink);
    ui_hline(13, 15, 12, ink);
    ui_vline(17, 12, 15, ink);
    ui_rect(12, 16, 16, 20, ink);

    ui_clip_push(12, 18, 18, 22);
    ui_clip_get(&x1, &y1, &x2, &y2);
    assert(x1 == 12 && y1 == 18 && x2 == 18 && y2 == 20);
    ui_fill_rect(18, 18, 22, 22, ink);
    ui_clip_push(0, 0, 1, 1);
    ui_clip_get(&x1, &y1, &x2, &y2);
    assert(x1 > x2 && y1 > y2);
    ui_fill_rect(18, 19, 18, 19, bg);
    ui_clip_pop();
    ui_clip_pop();
    ui_clip_get(&x1, &y1, &x2, &y2);
    assert(x1 == 10 && y1 == 10 && x2 == 20 && y2 == 20);
    ui_clip_pop();

    assert(GrPixel(9, 10) == bg && GrPixel(10, 10) == ink && GrPixel(11, 11) == ink);
    assert(GrPixel(9, 14) == bg && GrPixel(10, 14) == ink && GrPixel(20, 14) == ink
           && GrPixel(21, 14) == bg);
    assert(GrPixel(12, 12) == bg && GrPixel(13, 12) == ink && GrPixel(15, 12) == ink
           && GrPixel(16, 12) == bg);
    assert(GrPixel(17, 11) == bg && GrPixel(17, 12) == ink && GrPixel(17, 15) == ink
           && GrPixel(17, 16) == bg);
    assert(GrPixel(12, 16) == ink && GrPixel(16, 20) == ink && GrPixel(13, 17) == bg);
    assert(GrPixel(18, 19) == ink && GrPixel(19, 19) == bg && GrPixel(18, 21) == bg);
}

static UiInputEvent input_seen;

static int
record_input(UiWindow *w, const UiInputEvent *event)
{
    assert(w->in_use);
    input_seen = *event;
    return 1;
}

static void
test_input_callbacks(void)
{
    UiState *ui;
    UiWindow *w;
    GrEvent raw = {0};
    int slot;

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->active_win = ui->menu_open = -1;
    slot = ui_window_create(0, "Input", 40, 40, 160, 100);
    assert(slot >= 0);
    w = &ui->windows[slot];
    ui_window_set_key_input(w, record_input);
    ui_window_set_input(w, record_input);
    raw.type = GREV_KEY;
    raw.p1 = GrKey_Shift_Left;
    raw.p2 = GRKEY_KEYCODE;
    raw.kbstat = GRKBS_LEFTSHIFT | GRKBS_CTRL;
    raw.time = 1234;
    assert(ui_window_capture_key(&raw));
    assert(input_seen.type == UI_INPUT_KEY && input_seen.key == UI_KEY_SHIFT_LEFT
           && input_seen.key_bytes == 0 && input_seen.time == 1234
           && input_seen.modifiers == (UI_MOD_LEFT_SHIFT | UI_MOD_CTRL));

    raw.p2 = 2;
    assert(ui_window_capture_key(&raw) && input_seen.key_bytes == 2);
    deliver_press(w, 60, 70, 1250, GRKBS_ALT);
    assert(input_seen.type == UI_INPUT_BUTTON
           && input_seen.button == UI_BUTTON_LEFT_DOWN && input_seen.x == 60
           && input_seen.y == 70 && input_seen.time == 1250
           && input_seen.modifiers == UI_MOD_ALT);
    forward_content(w, GREV_MMOVE, GRMOUSE_LB_STATUS, 80, 90);
    assert(input_seen.type == UI_INPUT_MOTION && input_seen.x == 80
           && input_seen.y == 90);
    forward_content(w, GREV_MOUSE, GRMOUSE_B5_PRESSED, 80, 90);
    assert(input_seen.type == UI_INPUT_BUTTON
           && input_seen.button == UI_BUTTON_WHEEL_DOWN);
    ui_window_set_pointer_input(w, record_input);
    raw.type = GREV_MOUSE;
    raw.p1 = GRMOUSE_MB_PRESSED;
    raw.p2 = 80;
    raw.p3 = 90;
    ui_dispatch(&raw);
    assert(input_seen.button == UI_BUTTON_MIDDLE_DOWN);
    raw.p1 = GRMOUSE_RB_RELEASED;
    ui_dispatch(&raw);
    assert(input_seen.button == UI_BUTTON_RIGHT_UP);
    raw.type = GREV_MMOVE;
    ui_dispatch(&raw);
    assert(input_seen.type == UI_INPUT_MOTION && input_seen.time == 1234);
    ui->menu_open = 0;
    assert(!ui_window_pointer_event(&raw));
    ui->menu_open = -1;
    ui_window_destroy(slot);
    assert(!ui_window_pointer_event(&raw));
    raw.type = GREV_KEY;
    assert(ui_window_create(0, "Reused", 40, 40, 160, 100) == slot);
    assert(!ui_window_capture_key(&raw) && w->event_content == NULL);
    ui_window_destroy(slot);
}

static void
test_palette_cells(void)
{
    UiColorMode mode;
    GrColor shared, duplicate, cells[2];
    unsigned available;
    int r, g, b;

    assert(ui_get_color_mode(&mode) && mode.indexed && mode.colors == 256);
    available = GrNumFreeColors();
    assert(ui_color_acquire(198, 102, 47, &shared));
    assert(ui_color_acquire(198, 102, 47, &duplicate) && shared == duplicate);
    assert(GrNumFreeColors() == available - 1);
    ui_color_release(shared);
    assert(GrNumFreeColors() == available - 1);
    assert(ui_palette_reserve(cells, 2) == 2 && cells[0] != shared);
    ui_palette_set(cells[0], 91, 143, 225);
    GrQueryColor(cells[0], &r, &g, &b);
    assert(r == 91 && g == 143 && b == 225);
    ui_palette_release(cells, 2);
    ui_color_release(duplicate);
    assert(GrNumFreeColors() == available);
}

static void
test_color_rows(int packed16)
{
    const unsigned char rgba[] = {248, 4, 17, 0, 3, 252, 5, 127, 2, 1, 255, 255};
    GrContext *ram, *sub;
    GrColor colors[3], packed[3], bg;
    unsigned short pixels16[3];
    UiColorMode mode;
    int i;

    assert(ui_get_color_mode(&mode) && !mode.indexed);
    assert(packed16 ? mode.colors == 65536u : mode.colors > 65536u);
    ui_color_map_rgba(colors, rgba, 3);
    ui_color_pack_rgba(packed, rgba, 3);
    if (packed16) {
        ui_color_pack_rgba16(pixels16, rgba, 3);
    }
    for (i = 0; i < 3; i++) {
        const unsigned char *pixel = rgba + i * 4;

        assert(colors[i] == GrAllocColor(pixel[0], pixel[1], pixel[2]));
        assert(packed[i] == GrAllocColorID(pixel[0], pixel[1], pixel[2]));
        assert(!packed16 || pixels16[i] == packed[i]);
    }
    bg = ui_hw_white();
    GrClearScreen(bg);
    ui_clip_reset();
    ui_clip_push(40, 40, 41, 40);
    ui_draw_scanline(39, 40, packed, 3);
    ui_draw_scanline(40, 40, &bg, 0);
    ui_clip_pop();
    assert(GrPixel(39, 40) == bg && GrPixel(40, 40) == packed[1]
           && GrPixel(41, 40) == packed[2] && GrPixel(42, 40) == bg);

    ram = GrCreateFrameContext(packed16 ? GR_frameRAM16 : GR_frameRAM32L, 13, 7, NULL,
                               NULL);
    assert(ram);
    sub = GrCreateSubContext(3, 2, 10, 5, ram, NULL);
    assert(sub);
    GrSetContext(ram);
    GrFilledBox(0, 0, 12, 6, bg);
    GrSetContext(sub);
    ui_clip_reset();
    ui_clip_push(1, 1, 3, 1);
    ui_draw_rgba_row(0, 0, rgba, 3);
    ui_draw_rgba_row(0, 1, rgba, 3);
    ui_draw_rgba_row(3, 1, rgba, 3);
    ui_draw_rgba_row(2, 1, rgba, 0);
    ui_clip_push(6, 1, 7, 1);
    ui_draw_rgba_row(2, 1, rgba, 3);
    ui_clip_pop();
    ui_clip_pop();
    GrSetContext(ram);
    assert(GrPixel(4, 2) == bg && GrPixel(3, 3) == bg && GrPixel(4, 3) == packed[1]
           && GrPixel(5, 3) == packed[2] && GrPixel(6, 3) == packed[0]
           && GrPixel(7, 3) == bg && GrPixel(5, 4) == bg);
    GrSetContext(NULL);
    GrDestroyContext(sub);
    GrDestroyContext(ram);
}

static void
test_font_faces(void)
{
    UiTextField field = {0};
    UiColor bg, ink;
    int x, y, ink_seen, background_seen;

    ui_field_set_face(&field, UI_FONT_PC6X8);
    assert(field.face == &GrFont_PC6x8 && field.cell_w == 0 && field.cell_h == 0);
    ui_field_set_face(&field, UI_FONT_PC8X14T);
    assert(field.face == &GrFont_PC8x14t);
    assert(ui_text_measure(UI_FONT_PC8X14T, "Wide", 4)
           == GrFontStringWidth(&GrFont_PC8x14t, "Wide", 4, GR_BYTE_TEXT));

    ink = ui_color_black();
    bg = GrAllocColor(100, 50, 175);
    GrClearScreen(bg);
    ui_clip_reset();
    ui_clip_push(50, 51, 63, 64);
    ui_text_face(UI_FONT_PC8X14T, 50, 50, "Wide", ink, UI_COLOR_TRANSPARENT);
    ui_clip_pop();
    ui_clip_push(170, 51, 183, 64);
    ui_text_font(&GrFont_PC8x14t, 170, 50, "Wide", ink, GrNOCOLOR);
    ui_clip_pop();
    ui_draw_group_face(50, 80, 100, 30, "Group", UI_FONT_PC8X8);
    ui_draw_group_font(170, 80, 100, 30, "Group", &GrFont_PC8x8);
    ui_draw_button_face(50, 115, 100, 20, "OK", 0, 1, UI_FONT_PC6X8);
    ui_draw_button_font(170, 115, 100, 20, "OK", 0, 1, &GrFont_PC6x8);
    ui_draw_button_face_disabled(50, 140, 100, 20, "OK", UI_FONT_PC6X8);
    ui_draw_button_font_disabled(170, 140, 100, 20, "OK", &GrFont_PC6x8);

    ink_seen = 0;
    background_seen = 0;
    for (y = 50; y < 65; y++) {
        for (x = 50; x < 82; x++) {
            UiColor pixel = GrPixel(x, y);

            ink_seen |= pixel == ink;
            background_seen |= pixel == bg;
            if (x > 63 || y == 50) {
                assert(pixel == bg);
            }
        }
    }
    assert(ink_seen && background_seen);
    for (y = 50; y < 162; y++) {
        for (x = 48; x < 152; x++) {
            assert(GrPixel(x, y) == GrPixel(x + 120, y));
        }
    }
}

static void
test_display_metrics(void)
{
    const char prefix[] = {'W', 'i', 'd', 'e'};

    assert(GrSetDriver("memory gw 640 gh 480 nc 64K"));
    assert(GrSetMode(GR_width_height_bpp_graphics, 640, 480, 8));
    assert(!GrColorInfo->RGBmode);
    test_theme_colors();
    test_palette_cells();
    assert(GrSetMode(GR_width_height_bpp_graphics, 640, 480, 16));
    assert(GrColorInfo->RGBmode);
    test_theme_colors();
    test_font_faces();
    test_color_rows(1);
    test_drawing_primitives();
    assert(UI_SCREEN_W == 640 && UI_SCREEN_H == 480);
    assert(GrSetMode(GR_width_height_bpp_graphics, 800, 600, 32));
    assert(UI_SCREEN_W == 800 && UI_SCREEN_H == 600);
    ui_colors_reset();
    test_color_rows(0);
    assert(ui_text_measure(UI_FONT_PC6X8, prefix, 2) == 12);
    assert(ui_text_measure(UI_FONT_PC8X8, prefix, sizeof(prefix)) == 32);
    assert(ui_text_measure(UI_FONT_PC8X14, prefix, 1) == 8);
    assert(ui_text_measure(UI_FONT_PC6X8, prefix, 0) == 0);
    assert(ui_text_width("Wide") == 32);
    assert(GrSetMode(GR_default_text));
}

typedef struct {
    const char *initial, *shown, *result;
    int replace, cancel;
} AuthCase;

static int
auth_probe(void *ctx)
{
    UiDialog *d = &g_ui.dialog;
    GrEvent ev = {0};
    int x = d->x + UI_DIALOG_TEXT_X + 85, y = d->y + d->h - 90;
    const AuthCase *test = ctx;

    assert(g_ui.dialog_open && d->icon == icon_key() && d->has_field == 2
           && d->edit.focused == !*test->shown);
    assert(!d->edit.masked && !strcmp(d->field, test->shown)
           && strstr(d->message, "Demo login\nRealm: "));
    assert(d->edit.sel_a == 0 && d->edit.sel_b == (int)strlen(test->shown));
    assert(d->y >= 0 && d->y + d->h <= 480 && ui_dialog_ibeam(x, y)
           && ui_dialog_ibeam(x, y + 26));
    ev.type = GREV_KEY;
    ev.p2 = GRKEY_KEYCODE;
    ev.p1 = GrKey_BackTab;
    if (*test->shown) {
        ui_dialog_handle_key(&ev);
        assert(d->edit.focused);
    }
    ui_dialog_handle_key(&ev);
    assert(d->focus_btn == 2);
    ev.p1 = GrKey_Tab;
    ui_dialog_handle_key(&ev);
    assert(d->edit.focused);
    if (test->replace) {
        ev.p1 = 'a';
        ui_dialog_handle_key(&ev);
    }
    ui_dialog_press(x, y + 26, 10, 0);
    ui_dialog_release(x, y + 26);
    assert(!d->edit.focused);
    ev.p1 = 'b';
    ui_dialog_handle_key(&ev);
    ev.p1 = ' ';
    ui_dialog_handle_key(&ev);
    ev.p1 = ':';
    ui_dialog_handle_key(&ev);
    {
        int col, row, left = d->x + UI_DIALOG_TEXT_X + 80;
        int top = d->y + d->h - 70;

        ui_draw_dialog();
        ui_field_draw(0, 0, 60, UI_FIELD_H, "***", NULL);
        for (row = 1; row < UI_FIELD_H - 1; row++) {
            for (col = 0; col < 24; col++) {
                assert(GrPixel(ui_field_text_x(left) + col, top + row)
                       == GrPixel(ui_field_text_x(0) + col, row));
            }
        }
    }
    ev.p1 = test->cancel ? GrKey_Escape : GrKey_Return;
    ui_dialog_handle_key(&ev);
    return 0;
}

static int
question_probe(void *ctx)
{
    UiDialog *d = &g_ui.dialog;
    GrEvent ev = {0};
    int x = d->x + UI_DIALOG_TEXT_X + 4, y = d->y + d->h - 106;
    int action = *(int *)ctx;

    assert(g_ui.dialog_open && d->has_field == 1 && d->edit.focused);
    assert(d->h > UI_DIALOG_H_PROMPT - 2 * UI_DIALOG_FRAME && d->y > 0
           && d->y + d->h < 480 && !strcmp(d->field, "Demo"));
    while (y < d->y + d->h && !ui_dialog_ibeam(x, y)) {
        y++;
    }
    assert(y < d->y + d->h - UI_DIALOG_BTN_Y_OFF - UI_FIELD_H);
    if (!action) return 0;
    ev.type = GREV_KEY;
    ev.p2 = GRKEY_KEYCODE;
    ev.p1 = GrKey_Tab;
    ui_dialog_handle_key(&ev);
    assert(d->focus_btn == 1);
    ev.p1 = GrKey_BackTab;
    ui_dialog_handle_key(&ev);
    assert(d->edit.focused);
    ev.p1 = GrKey_BackSpace;
    ui_dialog_handle_key(&ev);
    assert(!*d->field);
    ev.p1 = action == 1 ? GrKey_Return : GrKey_Escape;
    ui_dialog_handle_key(&ev);
    return 0;
}

static void
test_question(void)
{
    int action;

    for (action = 0; action < 3; action++) {
        char value[8] = "Demo";

        assert(ui_question_checked("Example\n\nLine one\nLine two", 1, value,
                                   sizeof(value), question_probe, &action)
               == (action == 1));
        assert(!strcmp(value, action == 1 ? "" : "Demo"));
        assert(!g_ui.dialog_open && !*g_ui.dialog.field);
    }
}

static void
test_authenticate(void)
{
    AuthCase cases[] = {{NULL, "", "a", 1, 0},
                        {"demo", "demo", "", 0, 1},
                        {"alice", "alice", "a", 1, 0},
                        {"longname", "longnam", "longnam", 0, 0},
                        {"", "", "a", 1, 0}};
    char user[8], pass[8], description[220];
    size_t i;

    memset(description, 'w', sizeof(description));
    memcpy(description, "Realm: ", 7);
    description[sizeof(description) - 1] = 0;
    for (i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        AuthCase *test = &cases[i];

        assert(ui_authenticate("Demo login", description, test->initial, user,
                               sizeof(user), pass, sizeof(pass), auth_probe, test)
               == !test->cancel);
        assert(!g_ui.dialog_open && !*g_ui.dialog.field && !*g_ui.dialog.message);
        assert(!strcmp(user, test->result) && !strcmp(pass, test->cancel ? "" : "b :"));
    }
}

static void
test_redraw_debug(void)
{
    GrContext *back;
    GrColor bg, mark, outline;
    GrEvent ev;
    UiBox *drag_boxes;
    int x, y;
    long deadline;

    /* MGRX's memory driver opens no display and needs no input device. */
    GrSetDriver("memory gw 640 gh 480 nc 64K");
    assert(GrSetMode(GR_width_height_bpp_graphics, 640, 480, 16));
    back = GrCreateFrameContext(GrScreenFrameMode(), 640, 480, NULL, NULL);
    assert(back != NULL);
    /* Memory screens use a copied RAM driver; match it for RAM blits. */
    back->gc_driver = GrScreenContext()->gc_driver;
    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.back = back;
    bg = GrAllocColor(20, 40, 60);
    mark = GrAllocColor(255, 0, 255);
    GrClearContextC(back, bg);
    GrClearScreen(bg);
    ui_damage_reset(&g_dmg);
    test_meter_keys();
    ui_redraw_debug_set(1);
    g_debug_frame = 1;
    strcpy(g_debug_line[0], "Debug test");
    g_debug_n = 1;
    g_debug_rect[0].x = 20;
    g_debug_rect[0].y = 30;
    g_debug_rect[0].w = 40;
    g_debug_rect[0].h = 50;
    deadline = GrMsecTime() + 200;
    g_debug_until = deadline;
    assert(ui_redraw_debug_wake(deadline + 100) == deadline);
    assert(ui_redraw_debug_wake(deadline - 10) == deadline - 10);
    GrSetContext(back);
    GrSetClipBox(100, 100, 110, 110);
    ui_redraw_debug_show();
    assert(GrPixelC(GrScreenContext(), 20, 30) == mark);
    assert(GrPixelC(back, 20, 30) == bg);
    assert(!g_ui.dirty && !g_dmg.all && !g_dmg.n);
    assert(GrCurrentContext()->gc_xcliplo == 100);
    ui_redraw_debug_hide();
    /* Both border and statistics pixels must be restored exactly. */
    for (y = 0; y < 480; y++) {
        for (x = 0; x < 640; x++) {
            assert(GrPixelC(GrScreenContext(), x, y) == bg);
        }
    }
    ui_redraw_debug_show();
    g_debug_until = GrMsecTime() - 1;
    ui_redraw_debug_tick();
    assert(g_debug_n == 0 && GrPixelC(GrScreenContext(), 20, 30) == bg);
    assert(ui_redraw_debug_wake(deadline + 100) == deadline + 100);
    ui_redraw_debug_set(0);
    assert(GrPixelC(GrScreenContext(), 1, 459) == bg);
    assert(!g_ui.dirty);
    /* Full redraw border and the independent XOR drag outline coexist. */
    ui_redraw_debug_set(1);
    g_debug_full = g_debug_n = 1;
    g_debug_rect[0].x = g_debug_rect[0].y = 0;
    g_debug_rect[0].w = 640;
    g_debug_rect[0].h = 480;
    ui_outline_set(0, 0, 640, 100);
    assert(g_ol_box == &g_ol_rect);
    outline = GrPixelC(GrScreenContext(), 0, 0);
    /* 1 on, 1 off. Horizontals own the corners. (0 + 0) is even. */
    assert(outline != bg);
    assert(GrPixelC(GrScreenContext(), 1, 0) == bg);
    assert(GrPixelC(GrScreenContext(), 2, 0) == outline);
    assert(GrPixelC(GrScreenContext(), 0, 1) == bg);
    assert(GrPixelC(GrScreenContext(), 0, 2) == outline);
    ui_redraw_debug_show();
    ui_redraw_debug_hide();
    assert(g_ol_drawn && GrPixelC(GrScreenContext(), 0, 0) == outline);
    assert(GrPixelC(GrScreenContext(), 1, 0) == bg);
    ui_outline_clear();
    assert(GrPixelC(GrScreenContext(), 0, 0) == bg);
    assert(GrPixelC(GrScreenContext(), 2, 0) == bg);
    assert(GrPixelC(GrScreenContext(), 0, 2) == bg);

    /* Two desktop icons keep their spacing as the pointer moves.
     * menu_open 0 is an open menu, so the move would never reach the drag. */
    g_ui.menu_open = -1;
    g_ui.tracking = UI_TRACK_DRAG_ICON;
    g_ui.drag_from = -1;
    g_ui.track_wx = 10;
    g_ui.track_wy = 20;
    g_ui.ndesk = 2;
    g_ui.desk[0].x = 10;
    g_ui.desk[0].y = 20;
    g_ui.desk[0].selected = 1;
    strcpy(g_ui.desk[0].label, "A.TXT");
    g_ui.desk[1].x = 90;
    g_ui.desk[1].y = 84;
    g_ui.desk[1].selected = 1;
    strcpy(g_ui.desk[1].label, "B.TXT");
    memset(g_shape_px, 1, sizeof(g_shape_px));
    g_shape_px[(4 * ICON_SIZE) + 5] = 0;
    g_ui.desk[0].icon = &g_shape_icon;
    g_ui.desk[1].icon = &g_shape_icon;
    handle_mouse_move(10, 20);
    assert(g_ol_box == &g_ol_rect && g_ol_n == 0);
    g_ui.drag_moved = 1;
    handle_mouse_move(10, 20);
    drag_boxes = g_ol_box;
    assert(drag_boxes != &g_ol_rect && g_ol_n == 4);
    outline = GrPixelC(GrScreenContext(), 10, 20);
    assert(outline != bg);
    assert(GrPixelC(GrScreenContext(), 11, 20) == bg);
    assert(GrPixelC(GrScreenContext(), 90, 84) == outline);
    /* Past the bitmap. A 33 px rectangle would ink this corner. */
    assert(GrPixelC(GrScreenContext(), 10 + ICON_SIZE, 20) == bg);
    /* Interior stays clear. The hole makes (4, 4) an edge. */
    assert(GrPixelC(GrScreenContext(), 18, 28) == bg);
    assert(GrPixelC(GrScreenContext(), 14, 24) == outline);
    assert(ui_outline_covers(10, 20, 1, 1));
    assert(ui_outline_covers(90, 84, 1, 1));
    assert(!ui_outline_covers(400, 400, 8, 8));
    {
        UiBox plate;
        int px, py;
        assert(ui_label_box(10 + UI_ICON / 2, 20 + UI_ICON + UI_ICON_LABEL_GAP, "A.TXT",
                            &plate)
               == 1);
        px = plate.x;
        py = plate.y;
        if (((px + py) & 1) != 0) {
            px++;
        }
        assert(GrPixelC(GrScreenContext(), px, py) == outline);
        assert(ui_outline_covers(plate.x, plate.y, plate.w, plate.h));
        assert(ui_label_box(90 + UI_ICON / 2, 84 + UI_ICON + UI_ICON_LABEL_GAP, "B.TXT",
                            &plate)
               == 1);
        px = plate.x;
        py = plate.y;
        if (((px + py) & 1) != 0) {
            px++;
        }
        assert(GrPixelC(GrScreenContext(), px, py) == outline);
    }
    {
        UiBox plate;
        int px, py;
        assert(ui_label_box(10 + UI_ICON / 2, 20 + UI_ICON + UI_ICON_LABEL_GAP, "A.TXT",
                            &plate)
               == 1);
        px = plate.x;
        py = plate.y;
        if (((px + py) & 1) != 0) {
            px++;
        }
        ui_outline_suspend();
        assert(GrPixelC(GrScreenContext(), 10, 20) == bg);
        assert(GrPixelC(GrScreenContext(), 90, 84) == bg);
        assert(GrPixelC(GrScreenContext(), 14, 24) == bg);
        assert(GrPixelC(GrScreenContext(), px, py) == bg);
        ui_outline_resume();
        assert(GrPixelC(GrScreenContext(), 10, 20) == outline);
        assert(GrPixelC(GrScreenContext(), 90, 84) == outline);
        assert(GrPixelC(GrScreenContext(), 14, 24) == outline);
        assert(GrPixelC(GrScreenContext(), px, py) == outline);
        handle_mouse_move(30, 40);
        assert(g_ol_box == drag_boxes && g_ol_n == 4);
        assert(GrPixelC(GrScreenContext(), 10, 20) == bg);
        assert(GrPixelC(GrScreenContext(), 90, 84) == bg);
        assert(GrPixelC(GrScreenContext(), 14, 24) == bg);
        assert(GrPixelC(GrScreenContext(), px, py) == bg);
        assert(GrPixelC(GrScreenContext(), 30, 40) == outline);
        assert(GrPixelC(GrScreenContext(), 110, 104) == outline);
        assert(GrPixelC(GrScreenContext(), 34, 44) == outline);
        assert(GrPixelC(GrScreenContext(), 30 + ICON_SIZE, 40) == bg);
        assert(GrPixelC(GrScreenContext(), px + 20, py + 20) == outline);
        g_ui.desk[1].selected = 0;
        handle_mouse_move(100, 80);
        assert(GrPixelC(GrScreenContext(), 30, 40) == bg);
        assert(GrPixelC(GrScreenContext(), 110, 104) == bg);
        assert(GrPixelC(GrScreenContext(), px + 20, py + 20) == bg);
        assert(GrPixelC(GrScreenContext(), 100 - UI_ICON / 2, 80 - UI_ICON / 2)
               == outline);
        assert(GrPixelC(GrScreenContext(), 100 - UI_ICON / 2 + 4, 80 - UI_ICON / 2 + 4)
               == outline);
        assert(
            GrPixelC(GrScreenContext(), 100 - UI_ICON / 2 + ICON_SIZE, 80 - UI_ICON / 2)
            == bg);
        assert(ui_label_box(100, 80 - UI_ICON / 2 + UI_ICON + UI_ICON_LABEL_GAP,
                            "A.TXT", &plate)
               == 1);
        px = plate.x;
        py = plate.y;
        if (((px + py) & 1) != 0) {
            px++;
        }
        assert(GrPixelC(GrScreenContext(), px, py) == outline);
        assert(ui_outline_covers(plate.x, plate.y, plate.w, plate.h));
    }
    handle_mouse_up(100, 80);
    assert(g_ol_box == &g_ol_rect && g_ol_n == 0);
    assert(GrPixelC(GrScreenContext(), 100 - UI_ICON / 2, 80 - UI_ICON / 2) == bg);
    assert(GrPixelC(GrScreenContext(), 100 - UI_ICON / 2 + 4, 80 - UI_ICON / 2 + 4)
           == bg);
    assert(g_ui.tracking == UI_TRACK_NONE);
    g_ui.ndesk = 0;
    g_ui.desk[0].selected = 0;

    /* A full folder selection only retains boxes that reach the screen. */
    g_ui.tracking = UI_TRACK_DRAG_ICON;
    g_ui.drag_from = 0;
    g_ui.handlers.drag_ghosts = folder_drag_boxes;
    handle_mouse_move(38, 40);
    drag_boxes = g_ol_box;
    assert(drag_boxes != &g_ol_rect && g_ol_n == 1);
    assert(!ui_outline_covers(-20, 40, 16, 16));
    assert(GrPixelC(GrScreenContext(), 638, 40) == outline);
    handle_mouse_move(40, 40);
    assert(g_ol_box == drag_boxes && g_ol_n == 0);
    assert(GrPixelC(GrScreenContext(), 638, 40) == bg);
    handle_mouse_move(38, 40);
    assert(g_ol_box == drag_boxes && g_ol_n == 1);
    handle_mouse_up(38, 40);
    assert(g_ol_box == &g_ol_rect && g_ol_n == 0);
    assert(GrPixelC(GrScreenContext(), 638, 40) == bg);
    g_ui.handlers.drag_ghosts = NULL;
    g_ui.drag_moved = 0;

    /* F12 reaches the debugger even while a dialog owns keyboard input. */
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_F12;
    ev.time = GrMsecTime();
    g_ui.dialog_open = 1;
    ui_dispatch(&ev);
    assert(g_ui.dirty && g_dmg.all && g_dmg.reason == UI_DAMAGE_EXPLICIT);
    g_ui.dialog_open = g_ui.dirty = 0;
    ui_damage_reset(&g_dmg);
    ui_redraw_debug_set(0);
    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.back = back;
    g_ui.menu_open = g_ui.overlay_win = -1;
    g_ui.windows[0].in_use = 1;
    g_ui.windows[0].x = 180;
    g_ui.windows[0].y = 110;
    g_ui.windows[0].w = 200;
    g_ui.windows[0].h = 150;
    g_ui.tracking = UI_TRACK_BTN;
    g_ui.track_win = 0;
    ui_damage_reset(&g_dmg);
    handle_mouse_up(190, 120);
    assert(!g_dmg.all && g_dmg.n == 1);
    assert(g_dmg.r[0].x == 180 && g_dmg.r[0].y == 110);
    assert(g_dmg.r[0].w == 200 + UI_SHADOW && g_dmg.r[0].h == 150 + UI_SHADOW);
    {
        UiTextField field;
        char text[16];
        memset(&field, 0, sizeof(field));
        strcpy(text, "test");
        g_ui.modal.open = 1;
        g_ui.modal.invalidate = modal_damage;
        ui_damage_reset(&g_dmg);
        ui_field_press(text, &field, 210, 130, 200, 10000, 0);
        ui_field_drag(text, &field, 220, 200);
        assert(!g_dmg.all && g_dmg.n == 1);
        assert(g_dmg.r[0].x == 180 && g_dmg.r[0].w == 200);
    }
    test_grow_maximum();
    test_list_scrollbar(back);
    test_vertical_scrollbar(back);
    test_fullscreen(back);
    test_authenticate();
    test_question();
    GrSetContext(GrScreenContext());
    GrDestroyContext(back);
    g_ui.back = NULL;
    GrFreeColor(mark);
    GrFreeColor(bg);
    GrSetMode(GR_default_text);
}

static long
read_mouse_event(int type, long code)
{
    GrEvent ev;

    assert(GrEventParEnqueue(type, code, 30, 40, 0) == 0);
    GrEventRead(&ev);
    assert(ev.type == type && ev.p2 == 30 && ev.p3 == 40);
    return ev.p1;
}

static void
test_swap_buttons(void)
{
    ui_mouse_init();
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_LB_PRESSED) == GRMOUSE_LB_PRESSED);
    ui_set_swap_buttons(1);
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_LB_RELEASED) == GRMOUSE_LB_RELEASED);
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_RB_PRESSED) == GRMOUSE_LB_PRESSED);
    assert(read_mouse_event(GREV_MMOVE, GRMOUSE_RB_STATUS | GRMOUSE_MB_STATUS)
           == (GRMOUSE_LB_STATUS | GRMOUSE_MB_STATUS));
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_RB_RELEASED) == GRMOUSE_LB_RELEASED);
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_LB_PRESSED) == GRMOUSE_RB_PRESSED);
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_LB_RELEASED) == GRMOUSE_RB_RELEASED);
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_MB_PRESSED) == GRMOUSE_MB_PRESSED);
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_B5_PRESSED) == GRMOUSE_B5_PRESSED);
    ui_set_swap_buttons(0);
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_RB_PRESSED) == GRMOUSE_RB_PRESSED);
    assert(read_mouse_event(GREV_MOUSE, GRMOUSE_RB_RELEASED) == GRMOUSE_RB_RELEASED);
    assert(GrEventDeleteHook(mouse_event_hook));
}

static void
test_menu_scroll_arrows(void)
{
    static UiMenuItem rows[40];
    UiState *ui;
    int i, x, y, w, h, point;

    ui = ui_get();
    ui_menu_close();
    memset(&ui->menus[0], 0, sizeof(ui->menus[0]));
    memset(&ui->submenu, 0, sizeof(ui->submenu));
    ui->nmenus = 1;
    strcpy(ui->menus[0].title, "File");
    memset(rows, 0, sizeof(rows));
    for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++) {
        snprintf(rows[i].label, sizeof(rows[i].label), "Item %d", i + 1);
        rows[i].command = 1;
    }
    ui->menus[0].more = rows;
    ui->menus[0].nitems = sizeof(rows) / sizeof(rows[0]);
    ui_menu_open(0);
    ui_menu_pulldown_rect(0, &x, &y, &w, &h);
    point = x + w / 2;

    ui_menu_press(point, y + 2);
    ui_menu_release(point, y + 2);
    ui_menu_move(point, y + UI_POPUP_SCROLL_H + 3);
    assert(ui->menu_open == 0 && ui->menu_hilite == 0);

    ui_menu_press(point, y + h - 2);
    ui_menu_release(point, y + UI_POPUP_SCROLL_H + 3);
    assert(ui->menu_open == 0);
    ui_menu_move(point, y + UI_POPUP_SCROLL_H + 3);
    assert(ui->menu_hilite == 1);

    ui_menu_close();
    ui->menus[0].more = NULL;
    ui->menus[0].nitems = 1;
    strcpy(ui->menus[0].items[0].label, "More");
    ui->menus[0].items[0].submenu = UI_SUBMENU_DEFAULT;
    ui->submenu.more = rows;
    ui->submenu.nitems = sizeof(rows) / sizeof(rows[0]);
    ui_menu_open(0);
    ui_menu_pulldown_rect(0, &x, &y, &w, &h);
    ui_menu_move(x + w / 2, y + 3);
    assert(ui->menu_sub);
    ui_menu_submenu_rect(&x, &y, &w, &h);
    point = x + w / 2;
    ui_menu_move(point, y + h - 2);
    assert(ui->menu_sub);
    ui_menu_press(point, y + h - 2);
    ui_menu_release(point, y + h - 2);
    ui_menu_move(point, y + UI_POPUP_SCROLL_H + 3);
    assert(ui->menu_sub && ui->menu_sub_hilite == 1);
    ui_menu_close();
    ui->submenu.more = NULL;
    ui->submenu.nitems = 0;
}

int
main(void)
{
    UiHandlers handlers;
    UiState *ui;
    GrEvent ev;

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->active_win = -1;
    ui->menu_open = -1;
    ui->track_win = -1;
    memset(&handlers, 0, sizeof(handlers));
    handlers.key = key;
    handlers.request_quit = quit;
    handlers.shortcut_command = shortcut;
    handlers.command = command;
    handlers.drag_update = drag;
    handlers.drag_drop = drop;
    handlers.marquee_update = drag;
    handlers.marquee_end = marquee_end;
    ui_set_handlers(&handlers);
    memset(&handlers, 0, sizeof(handlers)); /* Registration owns its copy. */

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_WMEND;
    ui_dispatch(&ev);
    assert(quits == 1);
    ev.type = GREV_KEY;
    ev.p1 = 'a';
    ev.time = 1000;
    ui_dispatch(&ev);
    assert(keys == 1 && content_keys == 0);

    ui->windows[0].in_use = 1;
    ui->windows[0].event_content = content;
    ui->windows[0].capture_key = capture;
    ui->active_win = 0;
    consume_content = 1;
    ev.p1 = 'b';
    ui_dispatch(&ev);
    assert(captures == 1 && content_keys == 1 && keys == 1);
    consume_content = 0;
    ev.p1 = 'c';
    ui_dispatch(&ev);
    assert(content_keys == 2 && keys == 2);
    consume_capture = 1;
    ev.p1 = 'd';
    ui_dispatch(&ev);
    assert(captures == 3 && content_keys == 2 && keys == 2);
    consume_capture = 0;
    ev.p1 = GrKey_Control_Q;
    ev.kbstat = GRKBS_CTRL;
    ui_dispatch(&ev);
    assert(commands == 1 && content_keys == 2 && keys == 2);

    /* Desktop focus must bypass a window still present in the z-order. */
    ui->active_win = -1;
    ev.p1 = 'e';
    ev.kbstat = 0;
    ui_dispatch(&ev);
    assert(keys == 3 && content_keys == 2);

    ui->track_win = 0;
    ui->tracking = UI_TRACK_CARET;
    handle_mouse_move(30, 40);
    assert(moves == 1);
    handle_mouse_up(30, 40);
    assert(ui->tracking == UI_TRACK_NONE);
    ui->tracking = UI_TRACK_DRAG_ICON;
    ui->kb_ctrl = 1;
    handle_mouse_move(30, 40);
    handle_mouse_up(30, 40);
    assert(moves == 2 && releases == 1);
    ui->tracking = UI_TRACK_MARQUEE;
    handle_mouse_move(30, 40);
    handle_mouse_up(30, 40);
    assert(moves == 3 && releases == 2);

    /* A list that hangs below its window still receives the click.
     * A lower window under that list does not. */
    ui->active_win = 0;
    ui->menu_open = -1;
    ui->tracking = UI_TRACK_NONE;
    ui->windows[0].x = 100;
    ui->windows[0].y = 100;
    ui->windows[0].w = 320;
    ui->windows[0].h = 137;
    ui->windows[0].z = 2;
    ui->windows[0].pop_open = 1;
    ui->windows[0].pop_dismiss = pop_gone;
    ui->windows[0].pop_x = 200;
    ui->windows[0].pop_y = 120;
    ui->windows[0].pop_w = 160;
    ui->windows[0].pop_h = 260;
    ui->windows[1].in_use = 1;
    ui->windows[1].x = 180;
    ui->windows[1].y = 250;
    ui->windows[1].w = 200;
    ui->windows[1].h = 120;
    ui->windows[1].z = 1;
    handle_mouse_down(220, 300, 5000, 0);
    assert(presses == 1 && press_x == 220 && press_y == 300);
    assert(dismisses == 0 && ui->windows[0].pop_open == 1);
    handle_mouse_down(220, 150, 5001, 0);
    assert(presses == 2 && press_x == 220 && press_y == 150);
    assert(dismisses == 0 && ui->windows[0].pop_open == 1);
    handle_mouse_down(10, 400, 5002, 0);
    assert(presses == 2 && dismisses == 1 && ui->windows[0].pop_open == 0);

    /* A list with no hanging rectangle still closes on an outside click. */
    ui->windows[0].pop_open = 1;
    ui->windows[0].pop_w = 0;
    ui->windows[0].pop_h = 0;
    ui->windows[0].pop_dismiss = pop_gone;
    handle_mouse_down(10, 400, 5003, 0);
    assert(presses == 2 && dismisses == 2 && ui->windows[0].pop_open == 0);

    ui_set_handlers(NULL);
    ev.type = GREV_WMEND;
    ui_dispatch(&ev);
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Control_Q;
    ui_dispatch(&ev);
    assert(quits == 1 && commands == 1 && keys == 3);
    ui->tracking = UI_TRACK_DRAG_ICON;
    handle_mouse_up(30, 40);
    assert(ui->tracking == UI_TRACK_NONE && ui->drag_from == -2);
    ui->tracking = UI_TRACK_MARQUEE;
    handle_mouse_up(30, 40);
    assert(ui->tracking == UI_TRACK_NONE);
    test_window_switching();
    test_menu_scroll_arrows();
    test_modal_window();
    test_generic_windows();
    test_desktop_open_focus();
    test_desktop_command_focus();
    test_display_metrics();
    test_redraw_debug();
    test_swap_buttons();
    test_input_callbacks();
    puts("UI handler routing and generic window/modal/progress tests passed");
    return 0;
}
