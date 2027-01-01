#include "fileui/fileui.h"
#include "shell/window.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "zip/zipio.h"

/* Use the real toolkit and Help routing with a fixed screen size.
 * Only the redraw regression needs a memory framebuffer. */
#undef UI_SCREEN_W
#undef UI_SCREEN_H
#define UI_SCREEN_W 640
#define UI_SCREEN_H 480
#undef GrScreenX
#undef GrScreenY
#define GrScreenX() UI_SCREEN_W
#define GrScreenY() UI_SCREEN_H
#include "../src/ui/ui_core.c"
#include "../src/apps/help/window.c"
#include "ui/input_backend.h"

static int
raw_help_route(GrEvent *raw)
{
    UiInputEvent event = ui_input_from_event(raw);

    return help_route(&event);
}

static long event_time = 1000;

static const char *test_zip;
static const char *expected_help_error;
static int help_errors;

int __real_plat_sibling_path(const char *name, char *out, int n);
int __wrap_plat_sibling_path(const char *name, char *out, int n);
void __wrap_ui_error(const char *message);
void __wrap_GrSleep(int milliseconds);

int
__wrap_plat_sibling_path(const char *name, char *out, int n)
{
    if (test_zip == NULL) return __real_plat_sibling_path(name, out, n);
    assert(strcmp(name, "HELP.ZIP") == 0);
    assert(snprintf(out, n, "%s", test_zip) < n);
    return 0;
}

void
__wrap_ui_error(const char *message)
{
    assert(expected_help_error != NULL && strcmp(message, expected_help_error) == 0);
    help_errors++;
}

void
__wrap_GrSleep(int milliseconds)
{
    /* The X11 sleep calls XFlush even with the memory driver. */
    (void)milliseconds;
}

static int
key_event(int key)
{
    GrEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = key;
    ev.time = event_time += 1000;
    return raw_help_route(&ev);
}

static void
click_at(int x, int y, int pressed)
{
    GrEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = pressed ? GRMOUSE_LB_PRESSED : GRMOUSE_LB_RELEASED;
    ev.p2 = x;
    ev.p3 = y;
    ev.time = event_time += 1000;
    ui_dispatch(&ev);
}

static void
assert_damaged(int x, int y)
{
    int i;

    if (g_dmg.all) return;
    for (i = 0; i < g_dmg.n; i++) {
        if (ui_in_rect(x, y, g_dmg.r[i].x, g_dmg.r[i].y, g_dmg.r[i].w, g_dmg.r[i].h)) {
            return;
        }
    }
    assert(0 && "expected repaint at this point");
}

static void
select_topic(UiWindow *w, int row)
{
    int cx, cy, cw, ch, x, y, sx, sy, sw, shadow_y;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    selector_rect(w, &sx, &sy, &sw);
    click_at(sx + 10, sy + 5, 1);
    click_at(sx + 10, sy + 5, 0);
    assert(w->pop_open && !g_skip_release);
    assert(w->pop_y <= cy + 4);
    assert(w->pop_y >= UI_MENUBAR_H);
    assert(w->pop_y + w->pop_h + UI_SHADOW <= UI_SCREEN_H);
    assert(ui_cursor_at(cx + PAD + 10, cy + 10) == UI_CUR_NORMAL);
    assert(ui_get()->tracking == UI_TRACK_NONE);
    x = w->pop_x + 30;
    assert(help_topic_row(row) >= 0);
    while (help_topic_row(row) < g_popup_top
           || help_topic_row(row) >= g_popup_top + g_popup_rows) {
        int before = g_popup_top;

        y = w->pop_y + (help_topic_row(row) < g_popup_top ? 5 : w->pop_h - 5);
        click_at(x, y, 1);
        click_at(x, y, 0);
        assert(w->pop_open && before != g_popup_top);
    }
    y = w->pop_y + 1 + (help_topic_count() > g_popup_rows ? UI_POPUP_SCROLL_H : 0)
        + (help_topic_row(row) - g_popup_top) * ROW + ROW / 2;
    assert(ui_cursor_at(x, y) == UI_CUR_NORMAL);
    click_at(x, y, 1);
    assert(ui_get()->tracking == UI_TRACK_BTN);
    /* Paint the open popup before the release starts the selection blink. */
    shadow_y = w->pop_y + w->pop_h + UI_SHADOW - 1;
    ui_frame();
    click_at(x, y, 0);
    assert(g_topic == row && !w->pop_open);
    assert(w->scroll_x == 0 && w->scroll_y == 0);
    assert(ui_get()->tracking == UI_TRACK_NONE);
    assert(cx + PAD < sx);
    assert_damaged(cx + PAD, cy + HEADER + PAD);
    assert_damaged(cx + cw + UI_SCROLL_W / 2, cy + ch - 1);
    assert_damaged(x, shadow_y);
}

static void
draw_test_picker(void)
{
    ui_fill_black(240, 160, 400, 320);
}

static void
test_picker_alert_layer(void)
{
    UiState *ui;

    ui = ui_get();
    ui->modal.open = 1;
    ui->modal.draw = draw_test_picker;
    ui->dialog_open = 1;
    ui->dialog.x = 280;
    ui->dialog.y = 200;
    ui->dialog.w = 80;
    ui->dialog.h = 80;
    paint_region(0, 0, 640, 480);
    assert(GrPixel(320, 240) == GrWhite());
    assert(GrPixel(260, 180) == GrBlack());
    ui->dialog_open = ui->modal.open = 0;
    ui->modal.draw = NULL;
}

static void
test_table_pixels(UiWindow *w, int width)
{
    int old_width, cx, cy, cw, ch, x, y, right, divider, i;

    old_width = w->w;
    w->w = width;
    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    /* Scroll the first shortcuts table to the top of the article. */
    w->scroll_y = help_markdown_section(current_text(), cw - 2 * PAD, 0) + 32;
    ui_fill_white(cx, cy, cx + cw - 1, cy + ch - 1);
    draw_help(w);
    x = cx + PAD;
    y = cy + PAD;
    right = x + (cw - 2 * PAD) / 8 * 8 - 1;
    divider = x + (width == 224 ? 10 : 26) * 8;
    for (i = x; i <= right; i++) {
        assert(GrPixel(i, y) == GrBlack());
        assert(GrPixel(i, y + 21) == GrBlack());
        assert(GrPixel(i, y + 22) == GrBlack());
    }
    for (i = y; i <= y + 59; i++) {
        assert(GrPixel(x, i) == GrBlack());
        assert(GrPixel(divider, i) == GrBlack());
        assert(GrPixel(right, i) == GrBlack());
    }
    assert(GrPixel(x + 1, y + 1) == GrWhite());
    assert(GrPixel(divider - 1, y + 23) == GrWhite());
    assert(GrPixel(right + 1, y) == GrWhite());
    if (width == 560) {
        /* The first action wraps to two lines. */
        assert(GrPixel(x + 1, y + 43) == GrWhite());
        assert(GrPixel(x + 1, y + 59) == GrBlack());
    }
    w->w = old_width;
    w->scroll_y = 0;
    measure(w);
}

static void
test_selection_redraw(UiWindow *w)
{
    UiState *ui;

    ui = ui_get();
    GrSetDriver("memory gw 640 gh 480 nc 64K");
    assert(GrSetMode(GR_width_height_bpp_graphics, 640, 480, 16));
    ui->back = GrCreateFrameContext(GrScreenFrameMode(), 640, 480, NULL, NULL);
    assert(ui->back != NULL);
    ui->back->gc_driver = GrScreenContext()->gc_driver;
    patterns_init();
    icons_init();
    ui_menu_set_screen(640, 480);
    GrSetContext(ui->back);
    test_picker_alert_layer();
    GrSetContext(GrScreenContext());
    ui_mark_dirty();
    ui_frame();
    ui_menu_set_blink(1);
    select_topic(w, HELP_FOLDER);
    ui_menu_set_blink(0);
    ui_frame();
    GrSetContext(GrScreenContext());
    select_topic(w, HELP_POWER);
    assert(g_topic == HELP_POWER);
    select_topic(w, HELP_SHORTCUTS);
    test_table_pixels(w, 560);
    test_table_pixels(w, 224);
    GrDestroyContext(ui->back);
    ui->back = NULL;
    GrSetMode(GR_default_text);
}

static void
test_popup_position_and_cursor(UiWindow *w)
{
    UiState *ui;
    UiWindow saved;
    int cx, cy, cw, ch, old_y, old_h, x, y;

    ui = ui_get();
    old_y = w->y;
    old_h = w->h;
    /* The full topic list can now reach the screen edge at 640x480. */
    w->y = UI_MENUBAR_H;
    w->h = help_topic_count() * ROW + 64;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    popup_rect(w);
    assert(w->pop_y
           == plat_clamp_int(cy + 4, UI_MENUBAR_H, UI_SCREEN_H - w->pop_h - UI_SHADOW));
    assert(w->pop_x == cx + PAD + SELECTOR_OFFSET);
    assert(ui_cursor_at(cx + PAD + 10, cy + 10) == UI_CUR_NORMAL);
    assert(ui_cursor_at(cx + PAD + 10, cy + HEADER + PAD) == UI_CUR_NORMAL);

    w->h = old_h;
    w->y = 200;
    popup_rect(w);
    assert(w->pop_y == UI_SCREEN_H - w->pop_h - UI_SHADOW);
    assert(w->pop_y >= UI_MENUBAR_H);
    w->y = old_y;
    popup_rect(w);
    w->pop_open = 1;
    saved = ui->windows[0];
    ui->windows[0].kind = UI_WK_DOCUMENT;
    ui->windows[0].content_cursor = UI_CUR_IBEAM;
    ui->windows[0].has_info = 0;
    ui->windows[0].x = w->pop_x;
    ui->windows[0].y = w->y + w->h;
    ui->windows[0].w = w->pop_w;
    ui->windows[0].h = 100;
    ui->windows[0].ibeam_at = NULL;
    x = w->pop_x + 30;
    y = w->pop_y + w->pop_h - 8;
    assert(y >= w->y + w->h);
    assert(ui_cursor_at(x, y) == UI_CUR_NORMAL);
    /* The document and license defaults still use the I-beam. */
    w->pop_open = 0;
    ui->windows[0].y = y - UI_FRAME - UI_TITLEBAR_H - 10;
    assert(ui_cursor_at(x, y) == UI_CUR_IBEAM);
    ui->windows[0].kind = UI_WK_TEXT;
    assert(ui_cursor_at(x, y) == UI_CUR_IBEAM);
    ui->windows[0] = saved;
}

static void
test_header_scrollbar(UiWindow *w)
{
    UiWindow folder;
    GrEvent ev;
    int cx, cy, cw, ch, bx, by, bw, bh, vx, vy, vh;
    int sx, sy, sw, track, thumb, maxs, old_live;

    help_show(HELP_DESKTOP, -1);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_window_scroll_rect(w, &bx, &by, &bw, &bh);
    ui_vscroll_rect(w, &vx, &vy, &vh);
    assert(w->draw_header == draw_help_header && w->fixed_top == HEADER);
    assert(bx == cx && bw == cw && by == cy + HEADER && bh == ch - HEADER);
    assert(vy == by - 1 && vh == bh + 1 && vy + vh == cy + ch);
    assert(!is_scroll_hit(w, vx + 4, cy + 8));
    assert(is_scroll_hit(w, vx + 4, vy + 4));
    selector_rect(w, &sx, &sy, &sw);
    assert(sx + sw == cx + cw + UI_SCROLL_W - PAD);
    /* The reclaimed strip above the scrollbar belongs to the selector. */
    click_at(sx + sw - 6, sy + 5, 1);
    click_at(sx + sw - 6, sy + 5, 0);
    assert(w->pop_open && ui_get()->tracking == UI_TRACK_NONE);
    popup_close(w);

    measure(w);
    maxs = w->content_h - bh;
    assert(maxs > 48);
    click_at(vx + 7, vy + vh - 5, 1);
    click_at(vx + 7, vy + vh - 5, 0);
    assert(w->scroll_y == 16);
    w->scroll_y = 0;
    track = vh - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, bh, w->content_h);
    old_live = ui_live_scroll();
    ui_set_live_scroll(1);
    ui_scroll_press(w, vx + 7, vy + UI_ARROW + thumb / 2);
    assert(ui_get()->tracking == UI_TRACK_SCROLL_V);
    ui_scroll_move(vx + 7, vy + vh + 1000);
    ui_scroll_release();
    assert(w->scroll_y == maxs);
    w->scroll_y = 0;
    ui_set_live_scroll(0);
    ui_scroll_press(w, vx + 7, vy + UI_ARROW + thumb / 2);
    ui_scroll_move(vx + 7, vy + vh + 1000);
    assert(w->scroll_y == 0);
    ui_scroll_release();
    assert(w->scroll_y == maxs);
    ui_set_live_scroll(old_live);

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_B5_PRESSED;
    ev.p2 = bx + 4;
    ev.p3 = by + 4;
    assert(ui_wheel_dispatch(&ev) && w->scroll_y == maxs);
    w->scroll_y = 0;
    assert(ui_wheel_dispatch(&ev) && w->scroll_y == 48);
    memset(&folder, 0, sizeof(folder));
    folder.kind = UI_WK_FOLDER;
    folder.has_info = 1;
    folder.w = w->w;
    folder.h = w->h;
    ui_window_content_rect(&folder, &cx, &cy, &cw, &ch);
    ui_vscroll_rect(&folder, &vx, &vy, &vh);
    assert(vy == cy - 1 && vh == ch + 1);
    help_show(HELP_DESKTOP, -1);
}

typedef struct {
    int link, x, y, last_x, last_y;
} LinkPoint;

static void
find_link_point(void *ctx, int x, int y, char c, int bold, int kind, int link)
{
    LinkPoint *point;
    (void)c;
    (void)bold;
    (void)kind;
    point = (LinkPoint *)ctx;
    if (link == point->link) {
        if (point->y < 0) {
            point->x = x;
            point->y = y;
        }
        point->last_x = x;
        point->last_y = y;
    }
}

static void
test_links(UiWindow *w)
{
    GrEvent ev;
    LinkPoint point;
    const char *text, *start;
    int cx, cy, cw, ch, link, x, y, old_y, old_width, old_history, target;

    help_show(HELP_DESKTOP, -1);
    /* Narrow wrapping plus scrolling must use the exact drawn link cells. */
    old_width = w->w;
    w->w = 240;
    measure(w);
    text = current_text();
    start = strstr(text, "[folder windows]");
    assert(start != NULL);
    link = (int)(start - text);
    point.link = link;
    point.x = point.y = -1;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    help_markdown_linked(text, cw - 2 * PAD, find_link_point, &point, help_topic_link);
    assert(point.y >= 0 && point.last_y > point.y);
    w->scroll_y = point.y;
    measure(w);
    old_y = w->scroll_y;
    x = cx + PAD + point.last_x + 3;
    y = cy + HEADER + PAD + point.last_y - w->scroll_y + 3;
    assert(link_at(w, x, y) == link);
    assert(ui_cursor_at(x, y) == UI_CUR_HAND);
    w->pop_open = 1;
    popup_rect(w);
    assert(ui_cursor_at(x, y) == UI_CUR_NORMAL);
    w->pop_open = 0;
    ui_get()->progress_open = 1;
    assert(ui_cursor_at(x, y) == UI_CUR_PROGRESS);
    ui_get()->progress_open = 0;
    assert(ui_cursor_at(x, y) == UI_CUR_HAND);
    assert(link_at(w, x, cy + 5) == -1);
    assert(link_at(w, cx - 1, y) == -1);
    click_at(x, y, 1);
    click_at(cx + cw - 1, cy + ch - 1, 0);
    assert(g_topic == HELP_DESKTOP && ui_get()->tracking == UI_TRACK_NONE);
    click_at(x, y, 1);
    click_at(x, y, 0);
    assert(g_topic == HELP_FOLDER && w->scroll_y == 0);
    assert(find_help() == (int)(w - ui_get()->windows));
    assert(g_history_n == 1);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_BackSpace;
    w->event_content(w, &ev);
    assert(g_topic == HELP_DESKTOP && w->scroll_y == old_y);
    assert(g_history_n == 0);
    ev.p1 = '\t';
    w->event_content(w, &ev);
    assert(g_focus_link >= 0);
    link = g_focus_link;
    old_y = w->scroll_y;
    target = help_markdown_target(current_text(), link, help_topic_link);
    ev.p1 = GrKey_Return;
    w->event_content(w, &ev);
    assert(g_topic == target);
    ev.p1 = GrKey_Alt_Left;
    ev.kbstat = GRKBS_ALT;
    ev.time = event_time += 1000;
    ui_dispatch(&ev);
    ev.kbstat = 0;
    assert(g_topic == HELP_DESKTOP && w->scroll_y == old_y);
    ev.p1 = GrKey_BackTab;
    w->event_content(w, &ev);
    assert(g_focus_link > link && w->scroll_y > 0);
    assert(g_history_n == 0);
    choose(w, help_topic_row(HELP_SETTINGS));
    assert(g_history_n == 1);
    back(w);
    assert(g_topic == HELP_DESKTOP);
    old_history = g_history_n;
    back(w);
    assert(g_history_n == old_history && g_topic == HELP_DESKTOP);
    for (x = 0; x < HISTORY_N + 5; x++) {
        navigate(w, x % 2 ? HELP_FOLDER : HELP_EDITOR);
    }
    assert(g_history_n == HISTORY_N);
    for (x = 0; x < HISTORY_N + 5; x++) {
        back(w);
    }
    assert(g_history_n == 0);
    w->w = old_width;
    help_show(HELP_DESKTOP, -1);
}

static void
click_navigation(UiWindow *w, int which)
{
    int x, y, width;
    nav_rect(w, which, &x, &y, &width);
    click_at(x + width / 2, y + UI_BTN_H / 2, 1);
    click_at(x + width / 2, y + UI_BTN_H / 2, 0);
    assert(ui_get()->tracking == UI_TRACK_NONE && g_nav_press == 0);
}

static void
test_navigation(UiWindow *w)
{
    GrEvent ev;
    int x, y, width, sx, sy, sw, x2, y2, width2;

    help_show(HELP_DESKTOP, -1);
    selector_rect(w, &sx, &sy, &sw);
    nav_rect(w, 1, &x, &y, &width);
    nav_rect(w, 2, &x2, &y2, &width2);
    assert(y == sy && y2 == sy && header_height() == 30);
    assert(width == NAV_W && width2 == NAV_W);
    assert(x + width + NAV_GAP == x2);
    assert(x2 + width2 + SELECTOR_GAP == sx && sw > 0);
    assert(!nav_enabled(1) && !nav_enabled(2));
    click_navigation(w, 1);
    click_navigation(w, 2);
    assert(g_topic == HELP_DESKTOP && g_history_n == 0 && g_forward_n == 0);
    w->scroll_y = 96;
    measure(w);
    navigate(w, HELP_EDITOR);
    w->scroll_y = 64;
    measure(w);
    navigate(w, HELP_PICTURE);
    w->scroll_y = 32;
    measure(w);
    assert(nav_enabled(1) && !nav_enabled(2));
    click_navigation(w, 1);
    assert(g_topic == HELP_EDITOR && w->scroll_y == 64 && g_forward_n == 1);
    click_navigation(w, 1);
    assert(g_topic == HELP_DESKTOP && w->scroll_y == 96 && !nav_enabled(1));
    click_navigation(w, 1);
    assert(g_topic == HELP_DESKTOP && w->scroll_y == 96);
    click_navigation(w, 2);
    assert(g_topic == HELP_EDITOR && w->scroll_y == 64);
    click_navigation(w, 2);
    assert(g_topic == HELP_PICTURE && w->scroll_y == 32 && !nav_enabled(2));
    click_navigation(w, 2);
    assert(g_topic == HELP_PICTURE && w->scroll_y == 32);
    nav_rect(w, 1, &x, &y, &width);
    click_at(x + 5, y + 5, 1);
    click_at(x + 5, y + UI_BTN_H + 5, 0);
    assert(g_topic == HELP_PICTURE && g_nav_press == 0);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.kbstat = GRKBS_ALT;
    ev.p1 = GrKey_Alt_Left;
    ev.time = event_time += 1000;
    ui_dispatch(&ev);
    assert(g_topic == HELP_EDITOR && w->scroll_y == 64);
    ev.p1 = GrKey_Alt_Right;
    ev.time = event_time += 1000;
    ui_dispatch(&ev);
    assert(g_topic == HELP_PICTURE && w->scroll_y == 32);
    click_navigation(w, 1);
    choose(w, help_topic_row(HELP_SETTINGS));
    assert(!nav_enabled(2) && g_forward_n == 0);
    click_navigation(w, 2);
    assert(g_topic == HELP_SETTINGS);
    help_show(HELP_DESKTOP, -1);
}

static void
no_dialog_help(int dialog, int picker, int progress)
{
    UiState *ui;
    ui = ui_get();
    ui->active_win = 0;
    ui->dialog_open = dialog;
    fileui_picker_prepare(0);
    ui->modal.open = picker;
    ui->progress_open = progress;
    assert(key_event(GrKey_F1));
    assert(find_help() == -1 && ui->active_win == 0);
    assert(!key_event(GrKey_Down));
    assert(!key_event(GrKey_Escape));
    assert(ui->dialog_open == dialog && ui->modal.open == picker);
    assert(ui->progress_open == progress);
}

static void
test_picker_overlap(UiWindow *w)
{
    UiState *ui;
    GrEvent ev;
    int x, y, idx, z;

    ui = ui_get();
    idx = (int)(w - ui->windows);
    /* Use the real picker geometry in each Open/Save/folder mode. */
    for (y = w->y; y < w->y + w->h; y++) {
        for (x = w->x; x < w->x + w->w; x++) {
            if (fileui_picker_hits(x, y, 1, 1)) break;
        }
        if (x < w->x + w->w) break;
    }
    assert(y < w->y + w->h);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = 1;
    ev.p3 = UI_SCREEN_H - 1;
    assert(raw_help_route(&ev));
    assert(ui->active_win != idx && ui->tracking == UI_TRACK_NONE);
    z = w->z;
    ev.p2 = x;
    ev.p3 = y;
    assert(!raw_help_route(&ev));
    assert(ui->active_win != idx && w->z == z);
    ev.p1 = GRMOUSE_LB_RELEASED;
    assert(!raw_help_route(&ev));
    ev.p1 = GRMOUSE_B5_PRESSED;
    assert(!raw_help_route(&ev));
    ev.type = GREV_MMOVE;
    assert(!raw_help_route(&ev));
    assert(!key_event(GrKey_Down));
    /* An uncovered title can still raise Help and complete its gesture. */
    y = w->y + UI_FRAME + UI_TITLEBAR_H / 2;
    for (x = w->x + 40; x < w->x + w->w - 40; x++) {
        if (!fileui_picker_hits(x, y, 1, 1)) break;
    }
    assert(x < w->x + w->w - 40);
    assert(!fileui_picker_hits(x, y, 1, 1));
    click_at(x, y, 1);
    assert(ui->active_win == idx);
    click_at(x, y, 0);
    assert(ui->tracking == UI_TRACK_NONE);
    assert(key_event(GrKey_F1) && g_topic == HELP_HELP);
}

static void
modal_topic(int dialog, int picker, int mode, int progress, int topic)
{
    UiState *ui;
    ui = ui_get();
    ui->active_win = 0;
    ui->dialog_open = dialog;
    fileui_picker_prepare(mode);
    ui->modal.open = picker;
    ui->progress_open = progress;
    assert(key_event(GrKey_F1));
    assert(g_topic == topic);
    assert(ui->dialog_open == dialog && ui->modal.open == picker);
    assert(ui->progress_open == progress);
    test_picker_overlap(&ui->windows[find_help()]);
    test_links(&ui->windows[find_help()]);
    test_navigation(&ui->windows[find_help()]);
    assert(ui->modal.open == picker);
    select_topic(&ui->windows[find_help()], HELP_EDITOR);
    assert(key_event(GrKey_Down));
    assert(ui->dialog_open == dialog && ui->modal.open == picker);
    assert(ui->progress_open == progress);
    assert(key_event(GrKey_Escape));
    assert(find_help() == -1);
    assert(ui->dialog_open == dialog && ui->modal.open == picker);
    assert(ui->progress_open == progress);
}

static void
test_popup_damage(UiWindow *w)
{
    GrEvent ev;
    int x, y, i, restored;

    w->pop_open = 1;
    popup_rect(w);
    x = w->pop_x + 2;
    y = w->pop_y + w->pop_h + UI_SHADOW - 1;
    ui_damage_reset(&g_dmg);
    ui_get()->dirty = 0;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MMOVE;
    ev.p2 = w->pop_x + 5;
    ev.p3 = w->pop_y + 5 + (help_topic_count() > g_popup_rows ? UI_POPUP_SCROLL_H : 0);
    w->event_content(w, &ev);
    assert(!g_dmg.all && g_dmg.n > 0);
    ui_damage_reset(&g_dmg);
    popup_close(w);
    assert(!g_dmg.all && g_dmg.n > 0);
    restored = 0;
    for (i = 0; i < g_dmg.n; i++) {
        if (ui_damage_overlap(x, y, 1, 1, g_dmg.r[i].x, g_dmg.r[i].y, g_dmg.r[i].w,
                              g_dmg.r[i].h)) {
            restored = 1;
        }
    }
    assert(restored);
}

static void
test_no_app_help(void)
{
    UiState *ui;
    UiWindow *w;
    int app, idx, errors;

    ui = ui_get();
    app = app_window_create(UI_WK_DIALOG, "Sample app", 60, 60, 240, 160);
    assert(app >= 0);
    assert(ui->windows[app].context_tag == -1);
    ui_window_raise(app);
    errors = help_errors;
    assert(key_event(GrKey_F1));
    idx = find_help();
    assert(idx >= 0 && ui->active_win == idx);
    assert(g_topic == HELP_NO_PAGE && help_topic_row(g_topic) == -1);
    assert(strcmp(current_text(), "This app has no help page.") == 0);
    assert(help_errors == errors && !ui->dialog_open);

    ui_window_raise(app);
    help_front();
    assert(find_help() == idx && ui->active_win == idx);
    w = &ui->windows[idx];
    ui_menu_set_blink(0);
    choose(w, help_topic_row(HELP_SHORTCUTS));
    assert(g_topic == HELP_SHORTCUTS && nav_enabled(1));
    back(w);
    assert(g_topic == HELP_NO_PAGE && nav_enabled(2));
    assert(strcmp(current_text(), "This app has no help page.") == 0);
    forward(w);
    assert(g_topic == HELP_SHORTCUTS);
    ui_close_window(idx);
    assert(find_help() == -1 && ui->active_win == app);
    ui_window_destroy(app);
}

static void
test_book_errors(void)
{
    char path[] = "/tmp/finder-help-XXXXXX";
    UiWindow *w;
    int fd, idx;

    fd = mkstemp(path);
    assert(fd >= 0);
    assert(write(fd, "bad zip", 7) == 7);
    assert(close(fd) == 0);
    test_zip = path;
    expected_help_error = "Cannot read HELP.ZIP.";
    assert(help_show(HELP_FIRST_USE, -1) == -1);
    assert(help_errors == 1 && find_help() == -1);
    assert(unlink(path) == 0);
    expected_help_error = "HELP.ZIP is missing.";
    assert(help_show(HELP_FIRST_USE, -1) == -1);
    assert(help_errors == 2 && find_help() == -1);

    fileui_picker_prepare(0);
    ui_get()->modal.open = 1;
    assert(key_event(GrKey_F1));
    assert(help_errors == 3 && find_help() == -1 && ui_get()->modal.open);
    ui_get()->modal.open = 0;

    test_zip = NULL;
    idx = help_show(HELP_HELP, -1);
    assert(idx >= 0);
    w = &ui_get()->windows[idx];
    navigate(w, HELP_FOLDER);
    assert(g_topic == HELP_FOLDER && g_history_n == 1);
    assert(zipio_create(path, NULL) == ZIPIO_OK);
    assert(zipio_write(path, NULL, "folder.md", "# Folders\n", 10) == ZIPIO_OK);
    test_zip = path;
    expected_help_error = "help.md is missing from HELP.ZIP.";
    back(w);
    assert(help_errors == 4 && g_topic == HELP_FOLDER);
    assert(g_history_n == 1 && g_forward_n == 0);
    assert(strstr(current_text(), "# Folders") != NULL);

    assert(unlink(path) == 0);
    expected_help_error = NULL;
    test_zip = NULL;
    back(w);
    assert(g_topic == HELP_HELP && g_history_n == 0 && g_forward_n == 1);
    assert(close_help(w));
    ui_window_destroy(idx);
    assert(g_text == NULL);
}

int
main(void)
{
    UiState *ui;
    UiHandlers handlers;
    UiWindow *w;
    GrEvent ev;
    int idx, i;
    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->active_win = ui->menu_open = ui->overlay_win = -1;
    memset(&handlers, 0, sizeof(handlers));
    handlers.event_filter = raw_help_route;
    ui_set_handlers(&handlers);
    app_window_create(UI_WK_FOLDER, "Files", 100, 100, 300, 200);
    ui->active_win = -1;
    test_book_errors();
    test_no_app_help();
    ui->active_win = -1;
    assert(key_event(GrKey_F1));
    assert(g_topic == HELP_DESKTOP);
    idx = find_help();
    assert(idx >= 0 && ui->windows[idx].kind == UI_WK_TEXT);
    w = &ui->windows[idx];
    assert(w->w == 560 && w->h == 320 && w->x == 40 && w->y == 80);
    assert(w->has_close && w->has_grow && w->has_zoom);
    assert(help_show(HELP_FIRST_USE, -1) == idx && g_topic == HELP_FIRST_USE);
    assert(w->scroll_y == 0);
    assert(key_event(GrKey_F1) && g_topic == HELP_HELP);
    assert(find_help() == idx);
    ui->active_win = 0;
    assert(key_event(GrKey_F1) && g_topic == HELP_FOLDER);
    /* Player identity survives any file-name title. Every explicit
     * application topic is used without consulting the title. */
    for (i = HELP_EDITOR; i <= HELP_MIXER; i++) {
        ui->windows[0].context_tag = i;
        strcpy(ui->windows[0].title, "ANOTHER.MP3");
        ui->active_win = 0;
        help_front();
        assert(g_topic == i && find_help() == idx);
    }
    ui->windows[0].context_tag = HELP_TRASH;
    strcpy(ui->windows[0].title, "Trash");
    ui->active_win = 0;
    assert(key_event(GrKey_F1) && g_topic == HELP_TRASH);
    ui->windows[0].context_tag = -1;
    w->scroll_y = 100;
    ui_menu_set_blink(0);
    choose(w, help_topic_row(HELP_DESKTOP));
    assert(g_topic == HELP_DESKTOP && w->scroll_y == 0 && !w->pop_open);
    test_header_scrollbar(w);
    test_links(w);
    test_navigation(w);
    test_popup_position_and_cursor(w);
    test_popup_damage(w);
    test_selection_redraw(w);
    select_topic(w, HELP_EDITOR);
    select_topic(w, HELP_MIXER);
    select_topic(w, HELP_SHORTCUTS);
    select_topic(w, HELP_DESKTOP);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Return;
    assert(w->event_content(w, &ev) && w->pop_open);
    assert(ui->tracking == UI_TRACK_NONE);
    ev.p1 = GrKey_Escape;
    assert(w->event_content(w, &ev) && !w->pop_open);
    close_help(w);
    ui_window_destroy(idx);
    no_dialog_help(1, 0, 0);
    modal_topic(0, 1, 0, 0, HELP_OPEN);
    modal_topic(0, 1, 1, 0, HELP_SAVE);
    modal_topic(0, 1, 2, 0, HELP_PICKDIR);
    no_dialog_help(0, 0, 1);
    no_dialog_help(1, 0, 1);
    no_dialog_help(1, 1, 0);
    ui->dialog_open = ui->modal.open = ui->progress_open = 0;
    puts(
        "Help window: topics, reuse, desktop focus, popup, modal input, and Esc passed");
    return 0;
}
