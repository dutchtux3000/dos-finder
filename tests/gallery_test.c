#include <assert.h>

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
    ui->tracking = UI_TRACK_NONE;

    open_cursors();
    idx = find_title("Cursors");
    assert(idx >= 0);
    w = &ui->windows[idx];
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    for (i = 0; i < 4; i++) {
        ev.type = GREV_MOUSE;
        ev.p1 = GRMOUSE_LB_PRESSED;
        ev.p2 = cx + 14 + i * 108;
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
    assert(cursor_calls == 4 && cursor_restores == 1);
    ui->mouse_y = cy + 100;
    gallery_cursor_update();
    assert(cursor_calls == 5);
    ui->dialog_open = 1;
    gallery_cursor_update();
    assert(cursor_calls == 5 && cursor_restores == 2);
    ui->dialog_open = 0;
    ui->active_win = -1;
    gallery_cursor_update();
    assert(cursor_calls == 5 && cursor_restores == 2);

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
