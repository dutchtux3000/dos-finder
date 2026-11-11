#include "app/window.h"
#include <assert.h>
#include "ui/finderui.h"

#undef GrScreenX
#undef GrScreenY
#define GrScreenX() 640
#define GrScreenY() 480

/* Exercise gallery geometry and event handlers without opening graphics. */
#define main gallery_main
int gallery_main(int argc, char **argv);
#include "../src/uitest/gallery.c"
#undef main

static int cursor_calls;
static int cursor_restores;
static UiCursorKind last_cursor;
void __wrap_ui_cursor_set(UiCursorKind kind);
void
__wrap_ui_cursor_set(UiCursorKind kind)
{
    cursor_calls++;
    last_cursor = kind;
}

void __wrap_ui_cursor_update(int x, int y);
void
__wrap_ui_cursor_update(int x, int y)
{
    assert(x == ui_get()->mouse_x && y == ui_get()->mouse_y);
    cursor_restores++;
}

static void
click_control(UiWindow *w, int x, int y)
{
    ctl_press(w, x, y, 1000);
    ctl_release(w, x, y);
}

static void
test_new_controls(UiWindow *w)
{
    CtlLay L;
    int cx, cy, cw, ch, old_y, old_h, idx;

    w->scroll_x = 0;
    w->scroll_y = 600;
    ctl_lay(w, &L);
    assert(!ctl_enabled(CTL_PREVIOUS));
    click_control(w, L.media_x + 2, L.media_y + 2);
    assert(g_ctl_track == 0);
    click_control(w, L.media_x + 46, L.media_y + 2);
    assert(g_ctl_playing == 1);
    click_control(w, L.media_x + 46, L.media_y + 2);
    assert(g_ctl_playing == 2);
    ctl_press(w, L.media_x + 90, L.media_y + 2, 1000);
    ctl_move(w, L.media_x + 220, L.media_y + 2);
    assert(!g_ctl_over);
    ctl_release(w, L.media_x + 220, L.media_y + 2);
    assert(g_ctl_playing == 2);
    click_control(w, L.media_x + 90, L.media_y + 2);
    assert(g_ctl_playing == 0);
    click_control(w, L.media_x + 134, L.media_y + 2);
    click_control(w, L.media_x + 134, L.media_y + 2);
    assert(g_ctl_track == 2 && !ctl_enabled(CTL_NEXT));
    click_control(w, L.media_x + 134, L.media_y + 2);
    assert(g_ctl_track == 2);
    click_control(w, L.media_x + 2, L.media_y + 38);
    assert(!g_ctl_media_on && !ctl_enabled(CTL_PLAY));
    click_control(w, L.media_x + 46, L.media_y + 2);
    assert(g_ctl_playing == 0 && g_ctl_hit == CTL_NONE);
    click_control(w, L.media_x + 2, L.media_y + 38);
    assert(g_ctl_media_on);

    click_control(w, L.nav_x + 2, L.nav_y + 2);
    assert(g_ctl_history == 0);
    click_control(w, L.nav_x + 46, L.nav_y + 2);
    click_control(w, L.nav_x + 46, L.nav_y + 2);
    assert(g_ctl_history == 2 && !ctl_enabled(CTL_FORWARD));
    click_control(w, L.nav_x + 2, L.nav_y + 2);
    assert(g_ctl_history == 1);

    ctl_press(w, L.volume_x + 10, L.volume_y + 60, 1000);
    ctl_move(w, L.volume_x + 100, L.volume_y - 100);
    assert(g_ctl_volume == 31);
    ctl_move(w, L.volume_x + 100, L.volume_y + CTL_MIX_H + 100);
    assert(g_ctl_volume == 0);
    ctl_release(w, L.volume_x + 100, L.volume_y + CTL_MIX_H + 100);
    click_control(w, L.mute_x + 22, L.mute_y + 2);
    assert(g_ctl_mute && g_ctl_volume == 0);
    click_control(w, L.mute_x + 22, L.mute_y + 2);
    assert(!g_ctl_mute);
    assert(controls_cursor(w, L.link_x + 2, L.link_y + 2) == UI_CUR_HAND);
    assert(controls_cursor(w, L.link_x + 2, L.link_y + 30) == UI_CUR_NORMAL);
    ctl_press(w, L.link_x + 2, L.link_y + 2, 1000);
    ctl_release(w, L.link_x + 2, L.link_y + 30);
    assert(find_title(GUIDE_TITLE) < 0);
    click_control(w, L.link_x + 2, L.link_y + 2);
    idx = find_title(GUIDE_TITLE);
    assert(idx >= 0);
    ui_window_destroy(idx);
    ui_window_raise((int)(w - ui_get()->windows));
    w->scroll_y = 0;
    ctl_lay(w, &L);
    assert(controls_cursor(w, L.field_x + 2, L.field_y + 2) == UI_CUR_IBEAM);

    /* A short window leaves the open list hanging below its frame. */
    old_y = w->y;
    old_h = w->h;
    w->y = 280;
    w->h = 200;
    ctl_lay(w, &L);
    ctl_press(w, L.pop_x + 2, L.pop_y + 2, 1000);
    ctl_release(w, L.pop_x + 2, L.pop_y + 2);
    assert(w->pop_open && w->draw_popup == ctl_popup_draw);
    assert(w->pop_y + w->pop_h + UI_SHADOW <= UI_SCREEN_H);
    assert(w->pop_y >= UI_MENUBAR_H);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    assert(w->pop_y + w->pop_h > cy + ch);
    assert(ctl_pop_row(&L, w->pop_x + 4, w->pop_y + 18) == 1);
    ctl_pop_key(w, GrKey_Escape);
    assert(!w->pop_open && w->pop_w == 0);
    w->y = old_y;
    w->h = old_h;
    w->scroll_y = 600;
    ctl_lay(w, &L);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    assert(w->content_h >= L.mute_y - cy + w->scroll_y + CTL_BOX + 12);
}

int
main(void)
{
    UiState *ui;
    UiWindow *w;
    CtlLay L;
    GrEvent ev;
    int idx, cx, cy, cw, ch, i, height;

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->active_win = -1;
    ui->menu_open = -1;
    open_controls();
    idx = find_title("Controls");
    assert(idx >= 0);
    w = &ui->windows[idx];
    assert(ui_window_has_scroll(w));
    w->scroll_x = 24;
    w->scroll_y = 380;
    ctl_lay(w, &L);
    assert(ctl_hit(&L, L.buttons_x + 2, L.buttons_y + 2, &i) == CTL_BUTTON);
    assert(ctl_hit(&L, L.step_x + 82, L.step_y + 2, &i) == CTL_PLUS);
    ctl_press(w, L.step_x + 82, L.step_y + 2, 1);
    ctl_release(w, L.step_x + 82, L.step_y + 2);
    assert(g_ctl_number == 6);
    ctl_press(w, L.step_x + 82, L.step_y + 2, 2);
    ctl_release(w, L.step_x + 150, L.step_y + 2);
    assert(g_ctl_number == 6);
    ctl_press(w, L.rows_x + 4, L.rows_y + 2 * 16 + 2, 3);
    ctl_release(w, L.rows_x + 4, L.rows_y + 2 * 16 + 2);
    assert(g_ctl_row == 2);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Control_Q;
    ev.kbstat = GRKBS_CTRL;
    g_ctl_field.focused = 1;
    assert(!controls_capture(w, &ev));
    assert(controls_ibeam(w, L.field_x + 2, L.field_y + 2));
    assert(!controls_ibeam(w, L.buttons_x, L.buttons_y));
    test_new_controls(w);
    cursor_calls = 0;
    cursor_restores = 0;
    ui->tracking = UI_TRACK_NONE;

    open_cursors();
    idx = find_title("Cursors");
    assert(idx >= 0);
    w = &ui->windows[idx];
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    for (i = 0; i < G_CURSOR_N; i++) {
        ev.type = GREV_MOUSE;
        ev.p1 = GRMOUSE_LB_PRESSED;
        ev.p2 = cx + 14 + i * 80;
        ev.p3 = cy + 14;
        assert(cursors_event(w, &ev));
        assert(g_cursor_choice == i);
        ui->mouse_x = cx + 20;
        ui->mouse_y = cy + 100;
        gallery_cursor_update();
        assert(cursor_calls == i + 1 && last_cursor == g_cursor_kinds[i]);
    }
    ui->mouse_y = cy + 20;
    gallery_cursor_update();
    assert(cursor_calls == G_CURSOR_N && cursor_restores == 1);
    ui->mouse_y = cy + 100;
    gallery_cursor_update();
    assert(cursor_calls == G_CURSOR_N + 1);
    ui->dialog_open = 1;
    gallery_cursor_update();
    assert(cursor_calls == G_CURSOR_N + 1 && cursor_restores == 2);
    ui->dialog_open = 0;
    ui->active_win = -1;
    gallery_cursor_update();
    assert(cursor_calls == G_CURSOR_N + 1 && cursor_restores == 2);

    open_fonts();
    idx = find_title("Fonts");
    assert(idx >= 0);
    height = 24;
    for (i = 0; i < G_FONT_N; i++) {
        height += font_section_height(g_fonts[i]);
        assert(GrFontCharPresent(g_fonts[i], 'A'));
        assert(GrFontCharPresent(g_fonts[i], '0'));
    }
    assert(ui->windows[idx].content_h == height);
    open_fonts();
    assert(find_title("Fonts") == idx && ui_count_kind(UI_WK_FOLDER) == 3);
    puts("gallery_test: passed");
    return 0;
}
