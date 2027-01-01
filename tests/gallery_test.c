#include "shell/window.h"
#include <assert.h>
#include "ui/finderui.h"

#undef UI_SCREEN_W
#undef UI_SCREEN_H
#define UI_SCREEN_W 640
#define UI_SCREEN_H 480

/* Exercise gallery geometry and event handlers without opening graphics. */
#define main gallery_main
int gallery_main(int argc, char **argv);
#include "../src/uitest/gallery.c"
#undef main

void __wrap_ui_cursor_update(int x, int y);
void
__wrap_ui_cursor_update(int x, int y)
{
    assert(x == ui_get()->mouse_x && y == ui_get()->mouse_y);
}

static int
glyph_span(GrFont *f, unsigned int ch, unsigned char **bits, int *nbytes)
{
    unsigned int idx, width;

    if (ch < f->h.minchar) {
        return 0;
    }
    idx = ch - f->h.minchar;
    if (idx >= f->h.numchars || f->chrinfo[idx].width == 0) {
        return 0;
    }
    width = f->chrinfo[idx].width;
    *bits = (unsigned char *)f->bitmap + f->chrinfo[idx].offset;
    *nbytes = (int)(((width + 7) >> 3) * f->h.height);
    return 1;
}

static int
glyphs_differ(GrFont *a, GrFont *b, unsigned int ch)
{
    int i, na, nb;
    unsigned char *pa, *pb;

    if (!glyph_span(a, ch, &pa, &na) || !glyph_span(b, ch, &pb, &nb)) {
        return 0;
    }
    if (na != nb) {
        return 1;
    }
    for (i = 0; i < na; i++) {
        if (pa[i] != pb[i]) {
            return 1;
        }
    }
    return 0;
}

static void
click_control(UiWindow *w, int x, int y)
{
    ctl_press(w, x, y, 1000, 0);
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
    ctl_press(w, L.media_x + 90, L.media_y + 2, 1000, 0);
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

    ctl_press(w, L.volume_x + 10, L.volume_y + 60, 1000, 0);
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
    ctl_press(w, L.link_x + 2, L.link_y + 2, 1000, 0);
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

    /* The long list hangs above a short window and scrolls from the arrow rows. */
    old_y = w->y;
    old_h = w->h;
    w->y = 280;
    w->h = 200;
    ctl_lay(w, &L);
    ctl_press(w, L.pop_x + 2, L.pop_y + 2, 1000, 0);
    ctl_release(w, L.pop_x + 2, L.pop_y + 2);
    assert(w->pop_open && w->draw_popup == ctl_popup_draw);
    assert(w->pop_y + w->pop_h + UI_SHADOW <= UI_SCREEN_H);
    assert(w->pop_y >= UI_MENUBAR_H);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    assert(w->pop_y < w->y);
    assert(ctl_pop_row(&L, w->pop_x + 4, w->pop_y + 1 + UI_POPUP_SCROLL_H) == 0);
    click_control(w, w->pop_x + 4, w->pop_y + w->pop_h - 2);
    assert(w->pop_open && g_ctl_pop_top == 1 && g_ctl_choice == 0);
    assert(ctl_pop_row(&L, w->pop_x + 4, w->pop_y + 1 + UI_POPUP_SCROLL_H) == 1);
    click_control(w, w->pop_x + 4, w->pop_y + 2);
    assert(w->pop_open && g_ctl_pop_top == 0 && g_ctl_choice == 0);
    ctl_pop_key(w, GrKey_Escape);
    assert(!w->pop_open && w->pop_w == 0);
    w->y = old_y;
    w->h = old_h;
    w->scroll_y = 600;
    ctl_lay(w, &L);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    assert(w->content_h >= L.mute_y - cy + w->scroll_y + CTL_BOX + 12);
}

static void
test_power_panel(void)
{
    int x, y, ink;

    assert(GrSetDriver("memory gw 640 gh 480 nc 64K"));
    assert(GrSetMode(GR_width_height_bpp_graphics, 640, 480, 16));
    finder_restore_gfx();
    boot_power_result("It is now safe to turn off your computer.", 1);
    assert(GrPixel(0, 0) == GrBlack());
    assert(GrPixel(110, 231) == GrBlack() && GrPixel(111, 231) == GrWhite()
           && GrPixel(113, 231) == GrBlack() && GrPixel(115, 231) == GrWhite());
    ink = 0;
    for (y = 262; y < 270; y++) {
        for (x = 115; x < 525; x++) {
            if (GrPixel(x, y) != GrWhite()) {
                assert(x >= 266 && x < 374);
                ink++;
            }
        }
    }
    assert(ink > 0);
    boot_power_result("Rebooting...", 0);
    assert(GrPixel(320, 266) == GrWhite());
}

static void
test_multiline(UiWindow *w)
{
    UiTextArea *a = &g_areas[0];
    GrEvent ev = {0};
    UiBox box;
    int x, y, width, height;

    ui_window_content_rect(w, &x, &y, &width, &height);
    w->scroll_x = 0;
    w->scroll_y = w->content_h - height;
    box = ctl_area_box(w, 0);
    assert(controls_cursor(w, box.x + 5, box.y + 5) == UI_CUR_IBEAM);
    ev.type = GREV_MOUSE;
    ev.time = 10000;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = box.x + 2;
    ev.p3 = box.y + 3;
    assert(controls_event(w, &ev) && g_ctl_focus == CTL_AREA);
    ev.type = GREV_MMOVE;
    ev.p2 += 24;
    assert(controls_event(w, &ev) && a->field.sel_b == 4);
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_RELEASED;
    assert(controls_event(w, &ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Return;
    ev.p2 = GRKEY_KEYCODE;
    assert(controls_capture(w, &ev) && !strncmp(a->text, "\n this", 6));
    ev.p1 = GrKey_Control_Z;
    ev.kbstat = GRKBS_CTRL;
    assert(controls_capture(w, &ev) && !strncmp(a->text, "Edit", 4));
    ev.kbstat = 0;
    ev.p1 = GrKey_Tab;
    assert(controls_capture(w, &ev) && g_ctl_focus == CTL_READONLY);
    box = ctl_area_box(w, 1);
    assert(controls_cursor(w, box.x + 3, box.y + 3) == UI_CUR_NORMAL);
    ev.p1 = 'x';
    assert(controls_capture(w, &ev) && g_areas[1].text[0] == 'R');
    ev.p1 = GrKey_PageDown;
    assert(controls_capture(w, &ev) && g_areas[1].top == 1);
    ev.p1 = GrKey_Tab;
    ev.kbstat = GRKBS_SHIFT;
    assert(controls_capture(w, &ev) && g_ctl_focus == CTL_AREA);
}

int
main(void)
{
    UiState *ui;
    UiWindow *w;
    CtlLay L;
    GrEvent ev;
    int idx, cx, cy, cw, ch, i, height;
    int saw_light, saw_bold, saw_italic, saw_850, saw_36, saw_6x14;

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui->active_win = -1;
    ui->menu_open = -1;
    build_menus();
    assert(!strcmp(ui->menus[1].title, "Dialogs"));
    for (i = 0; i < ui->menus[1].nitems; i++) {
        if (ui->menus[1].items[i].command == G_OPTIONAL_PROMPT) break;
    }
    assert(i < ui->menus[1].nitems && !ui->menus[1].items[i].disabled);
    open_controls();
    idx = find_title("Controls");
    assert(idx >= 0);
    w = &ui->windows[idx];
    assert(ui_window_has_scroll(w));
    w->scroll_x = 24;
    w->scroll_y = 380;
    ctl_lay(w, &L);
    {
        UiTabs tabs = ctl_tabs(&L);
        UiTab items[10] = {{0}};
        UiTabHit hit;

        assert(!ui_tabs_hit(&tabs, tabs.x + 3, tabs.y + 17).part);
        assert(!ui_tabs_hit(&tabs, tabs.x + 124, tabs.y + 17).part);
        assert(!ui_tabs_hit(&tabs, tabs.x + 125, tabs.y + 17).part);
        assert(ui_tabs_hit(&tabs, tabs.x + 126, tabs.y + 17).id == 2);
        ctl_press(w, tabs.x + 140, tabs.y + 10, 1, 0);
        ctl_release(w, tabs.x + 140, tabs.y + 10);
        assert(g_tab_selected == 2);
        hit = ui_tabs_hit(&tabs, tabs.x + 112, tabs.y + 10);
        assert(hit.part == UI_TAB_CLOSE && hit.id == 1);
        assert(!ui_tabs_release(&tabs, &hit, tabs.x + 232, tabs.y + 10).part);
        assert(!ui_tabs_hit(&tabs, tabs.x + 378, tabs.y + 10).part);
        assert(ui_tabs_hit(&tabs, tabs.x + tabs.width - 12, tabs.y + 10).part
               == UI_TAB_ADD);
        assert(!ui_tabs_hit(&tabs, tabs.x + tabs.width - 4, tabs.y + 10).part);
        tabs.allow_add = 0;
        assert(!ui_tabs_hit(&tabs, tabs.x + tabs.width - 12, tabs.y + 10).part);
        tabs.allow_add = 1;
        tabs.items = items;
        tabs.count = 10;
        tabs.width = 314;
        assert(ui_tabs_hit(&tabs, tabs.x + tabs.width - 12, tabs.y + 10).part
               == UI_TAB_ADD);
        for (i = 0; i < 10; i++) {
            items[i].id = 100 + i;
            hit = ui_tabs_hit(&tabs, tabs.x + 4 + i * 28 + 6, tabs.y + 10);
            assert(hit.part == UI_TAB_SELECT && hit.id == 100 + i);
            hit = ui_tabs_hit(&tabs, tabs.x + 4 + i * 28 + 18, tabs.y + 10);
            assert(hit.part == UI_TAB_CLOSE && hit.id == 100 + i);
        }
    }
    assert(ctl_hit(&L, L.buttons_x + 2, L.buttons_y + 2, &i) == CTL_BUTTON);
    assert(ctl_hit(&L, L.step_x + 82, L.step_y + 2, &i) == CTL_PLUS);
    ctl_press(w, L.step_x + 82, L.step_y + 2, 1, 0);
    ctl_release(w, L.step_x + 82, L.step_y + 2);
    assert(g_ctl_number == 6);
    ctl_press(w, L.step_x + 82, L.step_y + 2, 2, 0);
    ctl_release(w, L.step_x + 150, L.step_y + 2);
    assert(g_ctl_number == 6);
    ctl_press(w, L.rows_x + 4, L.rows_y + 2 * 16 + 2, 3, 0);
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
    test_multiline(w);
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
        assert(ui_cursor_at(ui->mouse_x, ui->mouse_y) == g_cursor_kinds[i]);
    }
    assert(ui_cursor_at(ui->mouse_x, cy + 20) == UI_CUR_NORMAL);
    ui->dialog_open = 1;
    assert(ui_cursor_at(ui->mouse_x, ui->mouse_y) == UI_CUR_NORMAL);
    ui->dialog_open = 0;
    ui->active_win = -1;
    assert(ui_cursor_at(ui->mouse_x, ui->mouse_y) == UI_CUR_NORMAL);

    open_fonts();
    idx = find_title("Fonts");
    assert(idx >= 0);
    height = 24;
    saw_light = saw_bold = saw_italic = saw_850 = saw_36 = saw_6x14 = 0;
    for (i = 0; i < G_FONT_N; i++) {
        height += font_section_height(g_fonts[i]);
        assert(g_fonts[i] != NULL);
        assert(GrFontCharPresent(g_fonts[i], 'A'));
        assert(GrFontCharPresent(g_fonts[i], '0'));
        if (strstr(g_font_spec[i].name, "light") != NULL) {
            saw_light = 1;
            assert(g_fonts[i] == g_font_spec[i].base);
            assert(g_fonts[i]->h.height == g_font_spec[i].base->h.height);
        }
        if (strstr(g_font_spec[i].name, "bold") != NULL) {
            saw_bold = 1;
            if (g_font_spec[i].cvt != GR_FONTCVT_NONE) {
                assert(glyphs_differ(g_fonts[i], g_font_spec[i].base, 'H'));
            }
        }
        if (strstr(g_font_spec[i].name, "italic") != NULL) {
            saw_italic = 1;
            assert(glyphs_differ(g_fonts[i], g_font_spec[i].base, 'H'));
        }
        if (strstr(g_font_spec[i].name, "PC850") != NULL) {
            saw_850 = 1;
        }
        if (strstr(g_font_spec[i].name, "PC6x14 regular") != NULL) {
            saw_6x14 = 1;
            assert(g_fonts[i]->h.height == 14);
            assert(g_fonts[i]->h.width == 6);
        }
        if (g_fonts[i]->h.height == 36) {
            saw_36 = 1;
        }
        if (g_fonts[i]->h.numchars > 256) {
            assert(GrFontCharPresent(g_fonts[i], 300));
        }
    }
    assert(saw_light && saw_bold && saw_italic && saw_850 && saw_36 && saw_6x14);
    assert(ui->windows[idx].content_w > 660);
    assert(glyphs_differ(&g_embed_pc8x8t.font, &GrFont_PC8x8, 'H'));
    assert(glyphs_differ(&g_embed_px16x36b.font, &g_embed_px16x36.font, 'H'));
    assert(g_embed_pc850_19.font.h.height == 19);
    assert(g_embed_px16x36.font.h.numchars == 322);
    assert(g_embed_px16x36b.font.h.width == 16);
    assert(ui->windows[idx].content_h == height);
    open_fonts();
    assert(find_title("Fonts") == idx && ui_count_kind(UI_WK_FOLDER) == 3);
    test_power_panel();
    puts("gallery_test: passed");
    return 0;
}
