#include "res/resources.h"
#include "shell/window.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"

#undef GrScreenX
#undef GrScreenY
#define GrScreenX() 640
#define GrScreenY() 480
static void test_draw_button(int x, int y, int w, int h, const char *label,
                             int pressed, int is_default);
#define ui_draw_button test_draw_button
#include "../src/apps/calc/calc.c"
#include "../src/shell/desktop.c"
#include "../src/host/menuutil.c"
#include "../src/host/menubar.c"
#include "../src/shell/finder_menu.c"
#include "../src/apps/editor/menu.c"
#include "../src/apps/picture/menu.c"
#include "../src/apps/sound/menu.c"
#include "../src/apps/cd/menu.c"
#include "../src/apps/calc/menu.c"
#undef ui_draw_button

int editor_can_undo(void) { return 0; }
int editor_can_redo(void) { return 0; }
void editor_undo(EditorDoc *d) { (void)d; }
void editor_redo(EditorDoc *d) { (void)d; }

static UiState test_ui;
static UiTextField menu_field;
static long menu_field_key;

static const UiTextField *
fake_edit_field(const UiWindow *w)
{
    (void)w;
    return &menu_field;
}

static int
capture_edit_menu(UiWindow *w, GrEvent *ev)
{
    assert(w == &test_ui.windows[test_ui.active_win]);
    assert(ev->type == GREV_KEY && (ev->kbstat & GRKBS_CTRL));
    menu_field_key = ev->p1;
    return 1;
}
static int beeps, raised, drawn_buttons, pressed_key, invalidations;
static long test_now;
static char clipboard[256];
static int test_editor_front, test_picture_front;
static int test_picture_direction;
static int test_sound_front, test_sound_playing;
static int test_cd_front, test_cd_playing;
static int test_cd_can_play, test_cd_can_prev, test_cd_can_next;
static int test_cd_drives, test_cd_tracks;
static int test_cd_chose_drive, test_cd_chose_track;
static int test_cd_refreshes;
static int test_dos, shell_calls;
int plat_is_dos(void) { return test_dos; }
void app_run_shell(void) { shell_calls++; }
int editor_front_is_doc(void) { return test_editor_front; }
int picture_front_is(void) { return test_picture_front; }
int sound_front_is(void) { return test_sound_front; }
int sound_is_playing(void) { return test_sound_playing; }
int cdplay_front_is(void) { return test_cd_front; }
int cdplay_is_playing(void) { return test_cd_playing; }
int cdplay_can_play(void) { return test_cd_can_play; }
int cdplay_can_prev(void) { return test_cd_can_prev; }
int cdplay_can_next(void) { return test_cd_can_next; }
int cdplay_drive_count(void) { return test_cd_drives; }
void cdplay_refresh_drives(void) { test_cd_refreshes++; }
const char *cdplay_drive_label(int index)
{
    static char buf[8];
    if (index < 0 || index >= test_cd_drives) {
        return "";
    }
    sprintf(buf, "%c:", 'D' + index);
    return buf;
}
int cdplay_track_count(void) { return test_cd_tracks; }
const char *cdplay_track_label(int index)
{
    static char buf[24];
    if (index < 0 || index >= test_cd_tracks) {
        return "";
    }
    sprintf(buf, "Track %02d", index + 1);
    return buf;
}
void cdplay_choose_drive(int index) { test_cd_chose_drive = index; }
void cdplay_choose_track(int index) { test_cd_chose_track = index; }
void cdplay_press_play(void) { }
void cdplay_press_stop(void) { }
void cdplay_press_prev(void) { }
void cdplay_press_next(void) { }
void cdplay_show_info(void) { }
int help_show(int topic, int section)
{
    (void)topic;
    (void)section;
    return 0;
}
void help_front(void) { }
void app_about(void) { }
void app_settings(void) { }
int editor_new_untitled(void) { return 0; }
EditorDoc *editor_front(void) { return NULL; }
int editor_save(EditorDoc *d) { (void)d; return 0; }
int editor_save_as(EditorDoc *d) { (void)d; return 0; }
int editor_revert(EditorDoc *d) { (void)d; return 0; }
void editor_cut(EditorDoc *d) { (void)d; }
void editor_copy(EditorDoc *d) { (void)d; }
void editor_paste(EditorDoc *d) { (void)d; }
void editor_toggle_wrap(void) { }
void editor_find_open(void) { }
void editor_find_replace_open(void) { }
void app_file_cut(void) { }
void app_file_copy(void) { }
void app_file_paste(void) { }
void app_new_folder(void) { }
void picture_open_another(void) { }
void sound_open_another(void) { }
void app_open_selection(void) { }
void sound_show_info(void) { }
void sound_press_play(void) { }
void sound_press_stop(void) { }
void picture_show_info(void) { }
void picture_set_zoom(int mode) { (void)mode; }
void picture_step(int dir) { test_picture_direction = dir; }
void picture_rotate(int clockwise) { (void)clockwise; }
static int slideshow_seconds;
void picture_slideshow_set(int seconds) { slideshow_seconds = seconds; }
int picture_slideshow_running(void) { return slideshow_seconds > 0; }
void ui_window_end_fullscreen(void) { test_ui.fullscreen = NULL; }
void ui_window_toggle_fullscreen(UiWindow *w)
{
    test_ui.fullscreen = test_ui.fullscreen == w ? NULL : w;
}
int ui_close_window(int idx) { (void)idx; return 0; }
void app_get_info(void) { }
void app_duplicate(void) { }
void app_copy_to(int move) { (void)move; }
void app_extract_zips(void) { }
void app_compress_sel(void) { }
void app_delete_sel(void) { }
void app_delete_now(void) { }
void app_put_away(void) { }
void app_empty_trash(void) { }
void app_rename_sel(void) { }
void app_eject_sel(void) { }
void app_refresh_front(void) { }
void app_request_quit(void) { }
void app_select_all(void) { }
void ui_window_set_frame(UiWindow *w, int x, int y, int width, int height)
{
    w->x = x;
    w->y = y;
    w->w = width;
    w->h = height;
}
void ui_window_zoom_toggle(UiWindow *w)
{
    assert(w->has_zoom && w->zoomed);
    w->zoomed = 0;
    ui_window_set_frame(w, w->rest_x, w->rest_y, w->rest_w, w->rest_h);
}
void ui_dismiss_popups(void) { test_ui.windows[0].pop_open = 0; }
void ui_focus_desktop(void) { test_ui.active_win = -1; }
void app_clear_sel(void) { }
void app_set_view(int view, int sort) { (void)view; (void)sort; }
void picture_sync_palette(void) { }
void app_cd_player(void) { }
void mixer_show(void) { }
void app_search(void) { }
void app_search_locate(void) { }
void ui_menu_close(void) { test_ui.menu_open = -1; }
void app_sync_menus(void) { }
int app_connection_front(void) { return 0; }
int app_connection_command(int cmd) { (void)cmd; return 0; }
int app_connection_menu_enabled(int cmd, int enabled) { (void)cmd; return enabled; }
void ui_invalidate(int x, int y, int w, int h)
{
    (void)x; (void)y; (void)w; (void)h;
}
int plat_clip_put(const char *text, int n)
{
    memcpy(clipboard, text, (size_t)n);
    clipboard[n] = '\0';
    return n;
}
int plat_clip_get(char *out, int maxlen)
{
    int n;
    n = (int)strlen(clipboard);
    if (n > maxlen) { n = maxlen; }
    memcpy(out, clipboard, (size_t)n);
    return n;
}
long GrMsecTime(void) { return test_now; }

UiState *ui_get(void) { return &test_ui; }
int ui_window_front(void) { return test_ui.active_win; }
void ui_menu_invalidate_open(void) { }
void plat_beep(void) { beeps++; }
void ui_invalidate_window(const UiWindow *w) { (void)w; invalidations++; }
void ui_window_raise(int i) { raised++; test_ui.active_win = i; }
int app_window_create(UiWindowKind kind, const char *title,
                     int x, int y, int width, int height)
{
    UiWindow *w;
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!test_ui.windows[i].in_use) {
            w = &test_ui.windows[i];
            memset(w, 0, sizeof(*w));
            w->in_use = 1;
            w->kind = kind;
            strcpy(w->title, title);
            w->x = x; w->y = y; w->w = width; w->h = height;
            test_ui.active_win = i;
            return i;
        }
    }
    return -1;
}
void ui_window_content_rect(const UiWindow *w, int *x, int *y, int *cw, int *ch)
{
    *x = w->x + UI_FRAME;
    *y = w->y + UI_FRAME + UI_TITLEBAR_H;
    *cw = w->w - 2 * UI_FRAME;
    *ch = w->h - 2 * UI_FRAME - UI_TITLEBAR_H;
}
void ui_field_draw(int x, int y, int w, int h, const char *text,
                   UiTextField *f)
{
    (void)x; (void)y; (void)w; (void)h;
    assert(f->caret == (int)strlen(text));
    assert(f->sel_a == (g_selected ? 0 : f->caret));
    assert(f->sel_b == f->caret);
}
static void test_draw_button(int x, int y, int w, int h, const char *label,
                             int pressed, int is_default)
{
    (void)x; (void)y;
    assert(w == (label[0] == '0' ? 2 * CALC_BTN_W + CALC_GAP : CALC_BTN_W));
    assert(h == (label[0] == '=' || label[0] == '+'
                 ? 2 * CALC_BTN_H + CALC_GAP : CALC_BTN_H));
    if (pressed) {
        pressed_key = label[0];
    }
    assert(is_default == (test_ui.active_win >= 0
                          && label[0] == g_keys[g_key_focus].label[0]));
    drawn_buttons++;
}

static void
check_menus(void)
{
    UiMenu *m;
    int i, found;

    m = &test_ui.menus[0];
    assert(m->items[0].command == CMD_ABOUT);
    assert(strcmp(m->items[0].label, "About DOS Finder") == 0);
    assert(m->items[1].separator);
    assert(m->items[2].command == CMD_SEARCH);
    assert(strcmp(m->items[2].label, "Search") == 0);
    assert(m->items[2].shortcut == GrKey_Alt_F7);
    assert(m->items[3].command == CMD_CALC);
    assert(strcmp(m->items[3].label, "Calculator") == 0);
    assert(m->items[4].command == CMD_CD);
    assert(strcmp(m->items[4].label, "CD-Player") == 0);
    assert(m->items[5].command == CMD_MIXER);
    assert(strcmp(m->items[5].label, "Sound mixer") == 0);
    assert(m->items[5].shortcut == 0);
    assert(m->items[6].command == CMD_DOS_SHELL);
    assert(strcmp(m->items[6].label, "DOS Command Shell") == 0);
    assert(m->items[6].disabled && m->items[6].shortcut == 0);
    assert(m->items[7].command == CMD_SETTINGS);
    assert(strcmp(m->items[7].label, "Settings") == 0);
    assert(m->items[8].separator);
    assert(m->items[9].command == CMD_QUIT);
    assert(strcmp(m->items[9].label, "Quit to DOS") == 0);
    assert(m->items[9].shortcut == GrKey_Control_Q);
    test_dos = 1;
    menu_build_df(m);
    assert(!m->items[6].disabled);
    shell_calls = 0;
    menus_handle_command(CMD_DOS_SHELL);
    assert(shell_calls == 1);
    test_dos = 0;
    menu_build_df(m);
    for (i = 0; i < m->nitems; i++) assert(m->items[i].command != CMD_HELP);
    m = &test_ui.menus[test_ui.nmenus - 1];
    assert(strcmp(m->title, "Help") == 0);
    assert(m->nitems == 2);
    assert(m->items[1].command == CMD_FIRST_USE && !m->items[1].disabled);
    assert(strcmp(m->items[1].label, "First time use") == 0);
    assert(m->items[1].shortcut == 0);
    assert(strcmp(m->items[0].label, "Help") == 0);
    assert(m->items[0].command == CMD_HELP);
    assert(m->items[0].shortcut == GrKey_F1);
    assert(!m->items[0].disabled);
    found = 0;
    for (i = 0; i < test_ui.nmenus; i++) {
        m = &test_ui.menus[i];
        if (strcmp(m->title, "Window") == 0) {
            assert(m->items[0].command == CMD_MAXIMIZE && m->items[0].disabled);
            assert(m->items[1].command == CMD_DESKTOP && !m->items[1].disabled);
            assert(strcmp(m->items[1].label, "Desktop") == 0);
            assert(m->items[2].separator);
            assert(m->items[3].command == CMD_WINDOW_BASE);
            assert(strcmp(m->items[3].label, "Calculator") == 0);
            found = 1;
        }
    }
    assert(found);
}

static void
check_desktop_command(void)
{
    UiWindow *zoomed, *covering, *clear, *wide;
    UiMenu *m;
    UiBox label;

    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = test_ui.menu_open = -1;
    menu_add_window_menu();
    m = &test_ui.menus[0];
    assert(m->nitems == 4 && m->items[3].disabled);
    assert(strcmp(m->items[3].label, "Empty") == 0);
    assert(m->items[1].command == CMD_DESKTOP && !m->items[1].disabled);

    assert(app_window_create(UI_WK_FOLDER, "Zoomed", 2, 22, 636, 456) == 0);
    zoomed = &test_ui.windows[0];
    zoomed->z = 2;
    zoomed->has_zoom = zoomed->zoomed = zoomed->pop_open = 1;
    zoomed->rest_x = 45;
    zoomed->rest_y = 60;
    zoomed->rest_w = 400;
    zoomed->rest_h = 280;
    assert(app_window_create(UI_WK_DIALOG, "Covering", 350, 24, 130, 170) == 1);
    covering = &test_ui.windows[1];
    covering->z = 4;
    assert(app_window_create(UI_WK_DIALOG, "Clear", 380, 100, 230, 140) == 2);
    clear = &test_ui.windows[2];
    clear->z = 1;
    assert(app_window_create(UI_WK_DIALOG, "Wide", 10, 20, 620, 400) == 3);
    wide = &test_ui.windows[3];
    wide->has_grow = 1;
    wide->min_w = 360;
    wide->z = 3;
    test_ui.active_win = 0;
    test_ui.ndesk = 2;
    test_ui.desk[0].x = 584;
    test_ui.desk[0].y = 28;
    test_ui.desk[0].selected = 1;
    test_ui.desk[1].x = 504;
    test_ui.desk[1].y = 28;
    strcpy(test_ui.desk[1].label, "A long desktop item");
    ui_screen_label_box(520, 64, test_ui.desk[1].label, 640, &label);
    menus_sync_windows();
    assert(strcmp(m->items[0].label, "Restore") == 0);
    assert(m->items[3].command == CMD_WINDOW_BASE + 1);

    test_ui.modal.open = 1;
    menus_handle_command(m->items[1].command);
    assert(test_ui.active_win == 0 && zoomed->zoomed && zoomed->pop_open);
    test_ui.modal.open = 0;
    menus_handle_command(m->items[1].command);
    assert(test_ui.active_win == -1 && test_ui.desk[0].selected);
    assert(!zoomed->zoomed && !zoomed->pop_open);
    assert(zoomed->x == 45 && zoomed->y == 60 && zoomed->w == 400);
    assert(covering->x + covering->w + UI_SHADOW == label.x && covering->y == 24);
    assert(clear->x == 380 && clear->w == 230);
    assert(wide->x == 0 && wide->w + UI_SHADOW == label.x);
    assert(zoomed->z == 2 && covering->z == 4 && clear->z == 1 && wide->z == 3);
    menus_sync_windows();
    assert(m->items[0].disabled && strcmp(m->items[0].label, "Maximize") == 0);
    test_ui.desk[1].x = 304;
    menus_handle_command(m->items[1].command);
    assert(wide->x == 0 && wide->w == wide->min_w);
    menus_handle_command(m->items[3].command);
    assert(test_ui.active_win == 1);
}

static void
sequence(const char *keys, const char *expect)
{
    while (*keys) {
        calc_input((unsigned char)*keys++);
    }
    assert(strcmp(g_readout, expect) == 0);
}

static int
key(UiWindow *w, int code, int mods)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = code;
    ev.kbstat = mods;
    return calc_capture_key(w, &ev);
}

static void
mouse(UiWindow *w, int type, int button, int x, int y)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.p1 = button;
    ev.p2 = x;
    ev.p3 = y;
    calc_event(w, &ev);
}

int
main(void)
{
    UiWindow *w;
    int i, x, y, cx, cy, cw, ch, width, height, before;

    calc_clear();
    sequence("2+3*4=", "20");
    sequence("C8-3=", "5");
    sequence("C8/4=", "2");
    sequence("C2+*3=", "6");
    sequence("C2+3+4=", "9");
    sequence("C2-3=", "-1");
    sequence("C1/3=", "0.3333333333");
    sequence("C.5+.25=", "0.75");
    sequence("C1..2", "1.2");
    sequence("C0003", "3");
    sequence("C1234567890123", "123456789012");
    sequence("\b\b", "1234567890");
    sequence("C8+\b2=", "10");
    sequence("C12\b\b\b", "0");
    sequence("C1/0=", "Error");
    assert(beeps == 1);
    sequence("+", "Error");
    sequence("4", "4");
    sequence("C999999999999+1=", "Error");
    assert(beeps == 2);
    sequence("C1/0=C", "0");
    assert(!g_op && !g_error);
    sequence("9=2", "2");
    sequence("C0.1+0.2=", "0.3");
    sequence("C1-2*999999999999=", "Error");

    app_calc();
    w = &test_ui.windows[0];
    assert(w->in_use && w->kind == UI_WK_DIALOG);
    assert(!w->has_grow && !w->has_zoom);
    assert(w->x >= 0 && w->y >= UI_MENUBAR_H);
    assert(w->x + w->w <= 640 && w->y + w->h <= 480);
    test_ui.menu_open = -1;
    menus_build_finder();
    check_menus();
    menus_build_editor();
    check_menus();
    menus_build_picture();
    check_menus();
    menus_apply_front();
    check_menus();
    assert(test_ui.nmenus == 5);
    assert(strcmp(test_ui.menus[1].title, "File") == 0);
    assert(test_ui.menus[1].nitems == 1);
    assert(test_ui.menus[1].items[0].command == CMD_CLOSE);
    assert(strcmp(test_ui.menus[2].title, "Edit") == 0);
    assert(test_ui.menus[2].nitems == 5);
    assert(test_ui.menus[2].items[0].command == CMD_CUT);
    assert(test_ui.menus[2].items[0].disabled);
    assert(test_ui.menus[2].items[1].command == CMD_COPY);
    assert(test_ui.menus[2].items[2].command == CMD_PASTE);
    assert(test_ui.menus[2].items[3].command == CMD_CLEAR);
    assert(test_ui.menus[2].items[4].command == CMD_SELECT_ALL);
    menus_apply_front();
    assert(test_ui.menus[2].items[0].disabled);
    assert(menus_shortcut_command(GrKey_Control_W) == CMD_CLOSE);
    assert(menus_shortcut_command(GrKey_Control_Q) == CMD_QUIT);
    assert(menus_shortcut_command(GrKey_Control_C) == CMD_COPY);
    assert(menus_shortcut_command(GrKey_Control_V) == CMD_PASTE);
    assert(menus_shortcut_command(GrKey_Control_A) == CMD_SELECT_ALL);
    assert(menus_shortcut_command(GrKey_Control_X) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Control_N) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Alt_F7) == CMD_SEARCH);
    test_ui.kb_shift = 1;
    assert(menus_shortcut_command(GrKey_Delete) == CMD_NONE);
    test_ui.kb_shift = 0;
    test_ui.active_win = -1;
    menus_apply_front();
    assert(strcmp(test_ui.menus[3].title, "View") == 0);
    assert(menus_shortcut_command(GrKey_Delete) == CMD_DELETE);
    assert(menus_shortcut_command(GrKey_Control_Backspace) == CMD_DELETE);
    test_ui.kb_shift = 1;
    assert(menus_shortcut_command(GrKey_Delete) == CMD_DELETE_NOW);
    assert(menus_shortcut_command(GrKey_Control_Backspace) == CMD_DELETE);
    test_ui.kb_shift = 0;
    test_sound_front = 1;
    menus_apply_front();
    assert(test_ui.nmenus == 5);
    assert(strcmp(test_ui.menus[1].title, "File") == 0);
    assert(test_ui.menus[1].nitems == 4);
    assert(test_ui.menus[1].items[0].command == CMD_OPEN);
    assert(test_ui.menus[1].items[1].command == CMD_CLOSE);
    assert(test_ui.menus[1].items[2].separator);
    assert(test_ui.menus[1].items[3].command == CMD_SND_INFO);
    assert(strcmp(test_ui.menus[1].items[3].label, "Sound information") == 0);
    assert(strcmp(test_ui.menus[2].title, "Controls") == 0);
    assert(test_ui.menus[2].nitems == 2);
    assert(test_ui.menus[2].items[0].command == CMD_SND_PLAY);
    assert(strcmp(test_ui.menus[2].items[0].label, "Play") == 0);
    assert(test_ui.menus[2].items[0].shortcut == GrKey_Space);
    assert(test_ui.menus[2].items[0].shortcut_letter == 0);
    assert(test_ui.menus[2].items[1].command == CMD_SND_STOP);
    assert(strcmp(test_ui.menus[2].items[1].label, "Stop") == 0);
    assert(test_ui.menus[2].items[1].shortcut == GrKey_Control_S);
    assert(test_ui.menus[2].items[1].shortcut_letter == 'S');
    assert(menus_shortcut_command(GrKey_Space) == CMD_SND_PLAY);
    assert(menus_shortcut_command(GrKey_Control_S) == CMD_SND_STOP);
    assert(menus_shortcut_command(GrKey_Control_O) == CMD_OPEN);
    assert(menus_shortcut_command(GrKey_Control_I) == CMD_SND_INFO);
    assert(menus_shortcut_command(GrKey_Control_W) == CMD_CLOSE);
    assert(menus_shortcut_command(GrKey_Control_Q) == CMD_QUIT);
    assert(menus_shortcut_command(GrKey_Control_N) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Delete) == CMD_NONE);
    test_sound_playing = 1;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Pause") == 0);
    test_sound_playing = 0;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Play") == 0);
    check_menus();
    test_sound_front = 0;
    menus_apply_front();
    test_cd_front = 1;
    test_cd_playing = 0;
    test_cd_can_play = 1;
    test_cd_can_prev = 0;
    test_cd_can_next = 1;
    test_cd_drives = 2;
    test_cd_tracks = 3;
    test_cd_chose_drive = -1;
    test_cd_chose_track = -1;
    menus_apply_front();
    assert(test_ui.nmenus == 6);
    assert(strcmp(test_ui.menus[1].title, "File") == 0);
    assert(test_ui.menus[1].nitems == 4);
    assert(test_ui.menus[1].items[0].command == CMD_NONE);
    assert(test_ui.menus[1].items[0].submenu);
    assert(strcmp(test_ui.menus[1].items[0].label, "Open") == 0);
    assert(test_ui.menus[1].items[0].shortcut == 0);
    assert(test_ui.menus[1].items[1].command == CMD_CLOSE);
    assert(test_ui.menus[1].items[2].separator);
    assert(test_ui.menus[1].items[3].command == CMD_CD_INFO);
    assert(strcmp(test_ui.menus[1].items[3].label, "Track information") == 0);
    assert(strcmp(test_ui.menus[2].title, "Controls") == 0);
    assert(test_ui.menus[2].nitems == 5);
    assert(test_ui.menus[2].items[0].command == CMD_CD_PLAY);
    assert(strcmp(test_ui.menus[2].items[0].label, "Play") == 0);
    assert(test_ui.menus[2].items[0].shortcut == GrKey_Space);
    assert(!test_ui.menus[2].items[0].disabled);
    assert(test_ui.menus[2].items[1].command == CMD_CD_STOP);
    assert(test_ui.menus[2].items[1].shortcut == GrKey_Control_S);
    assert(test_ui.menus[2].items[1].shortcut_letter == 'S');
    assert(!test_ui.menus[2].items[1].disabled);
    assert(test_ui.menus[2].items[2].separator);
    assert(test_ui.menus[2].items[3].command == CMD_CD_PREV);
    assert(test_ui.menus[2].items[3].shortcut == GrKey_Control_Left);
    assert(test_ui.menus[2].items[3].disabled);
    assert(test_ui.menus[2].items[4].command == CMD_CD_NEXT);
    assert(test_ui.menus[2].items[4].shortcut == GrKey_Control_Right);
    assert(!test_ui.menus[2].items[4].disabled);
    assert(strcmp(test_ui.menus[3].title, "Tracks") == 0);
    assert(test_ui.menus[3].more != NULL);
    assert(test_ui.menus[3].nitems == 3);
    assert(strcmp(ui_menu_row(&test_ui.menus[3], 0)->label, "Track 01") == 0);
    assert(ui_menu_row(&test_ui.menus[3], 2)->command == CMD_CD_TRACK_BASE + 2);
    assert(test_ui.submenu.nitems == 2);
    assert(strcmp(ui_menu_row(&test_ui.submenu, 0)->label, "D:") == 0);
    assert(strcmp(ui_menu_row(&test_ui.submenu, 1)->label, "E:") == 0);
    assert(ui_menu_row(&test_ui.submenu, 1)->command == CMD_CD_DRIVE_BASE + 1);
    assert(menus_shortcut_command(GrKey_Space) == CMD_CD_PLAY);
    assert(menus_shortcut_command(GrKey_Control_S) == CMD_CD_STOP);
    assert(menus_shortcut_command(GrKey_Control_Left) == CMD_CD_PREV);
    assert(menus_shortcut_command(GrKey_Control_Right) == CMD_CD_NEXT);
    test_ui.kb_ctrl = 1;
    assert(menus_shortcut_command(GrKey_Left) == CMD_CD_PREV);
    assert(menus_shortcut_command(GrKey_Right) == CMD_CD_NEXT);
    test_ui.kb_ctrl = 0;
    assert(menus_shortcut_command(GrKey_Control_W) == CMD_CLOSE);
    assert(menus_shortcut_command(GrKey_Control_I) == CMD_CD_INFO);
    assert(menus_shortcut_command(GrKey_Control_Q) == CMD_QUIT);
    assert(menus_shortcut_command(GrKey_Control_O) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Control_N) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Delete) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Escape) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_F1) == CMD_HELP);
    assert(menus_shortcut_command(GrKey_Alt_F7) == CMD_SEARCH);
    test_cd_playing = 1;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Pause") == 0);
    test_cd_playing = 0;
    test_cd_can_play = 0;
    test_cd_can_next = 0;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Play") == 0);
    assert(test_ui.menus[2].items[0].disabled);
    assert(test_ui.menus[2].items[1].disabled);
    assert(test_ui.menus[2].items[4].disabled);
    check_menus();
    menus_handle_command(CMD_CD_DRIVE_BASE + 1);
    menus_handle_command(CMD_CD_TRACK_BASE + 2);
    assert(test_cd_chose_drive == 1);
    assert(test_cd_chose_track == 2);
    test_cd_front = 0;
    test_ui.active_win = 0;
    menus_apply_front();
    assert(test_ui.menus[2].nitems == 5);
    sequence("C12.5", "12.5");
    assert(app_calc_command(CMD_COPY));
    assert(strcmp(clipboard, "12.5") == 0);
    assert(app_calc_command(CMD_CUT));
    assert(strcmp(g_readout, "12.5") == 0);
    assert(app_calc_command(CMD_SELECT_ALL));
    draw_calc(w);
    assert(g_field.sel_a == 0 && g_field.sel_b == 4);
    sequence("3", "3");
    assert(!g_selected);
    assert(app_calc_command(CMD_SELECT_ALL));
    sequence("\b", "0");
    sequence("C2+", "2");
    strcpy(clipboard, " -3.5\r\n");
    assert(app_calc_command(CMD_PASTE));
    sequence("=", "-1.5");
    before = beeps;
    strcpy(clipboard, "1+2");
    app_calc_command(CMD_PASTE);
    assert(beeps == before + 1 && strcmp(g_readout, "-1.5") == 0);
    strcpy(clipboard, "1234567890123");
    app_calc_command(CMD_PASTE);
    assert(beeps == before + 2 && strcmp(g_readout, "-1.5") == 0);
    strcpy(clipboard, "1.2.3");
    app_calc_command(CMD_PASTE);
    assert(beeps == before + 3);
    strcpy(clipboard, "");
    app_calc_command(CMD_PASTE);
    assert(beeps == before + 4);
    sequence("C1/0=", "Error");
    strcpy(clipboard, "42");
    app_calc_command(CMD_PASTE);
    assert(!g_error && strcmp(g_readout, "42") == 0);
    assert(app_calc_command(CMD_SELECT_ALL));
    assert(app_calc_command(CMD_CLEAR));
    assert(!g_selected && !g_op && !g_error);
    assert(strcmp(g_readout, "0") == 0);
    assert(!app_calc_command(CMD_CLOSE));
    test_ui.active_win = -1;
    assert(!app_calc_command(CMD_PASTE));
    test_ui.active_win = 0;
    drawn_buttons = 0;
    sequence("6*7=", "42");
    app_calc();
    assert(raised == 1 && !test_ui.windows[1].in_use);
    assert(strcmp(g_readout, "42") == 0);
    assert(!key(w, GrKey_Control_Q, GRKBS_CTRL));
    assert(!key(w, GrKey_Control_W, GRKBS_CTRL));
    assert(!key(w, GrKey_Control_V, GRKBS_CTRL));
    assert(!key(w, '1', GRKBS_CTRL));
    assert(!key(w, 'x', 0));
    assert(key(w, GrKey_Escape, 0));
    assert(key(w, '7', 0));
    assert(key(w, '+', 0));
    assert(key(w, '5', 0));
    assert(key(w, GrKey_Return, 0));
    assert(strcmp(g_readout, "12") == 0);
    assert(key(w, 'c', 0));
    assert(key(w, '8', 0));
    assert(key(w, GrKey_BackSpace, 0));
    assert(strcmp(g_readout, "0") == 0);
    draw_calc(w);
    assert(g_field.focused && drawn_buttons == CALC_NKEYS);
    test_ui.active_win = -1;
    draw_calc(w);
    assert(!g_field.focused);
    test_ui.active_win = 0;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    for (i = 0; i < CALC_NKEYS; i++) {
        calc_key_rect(w, i, &x, &y, &width, &height);
        assert(x >= cx && x + width <= cx + cw);
        assert(y >= cy && y + height <= cy + ch);
        assert(calc_hit(w, x + 1, y + 1) == i);
        assert(calc_hit(w, x + width - 1, y + height - 1) == i);
    }
    calc_key_rect(w, 4, &x, &y, &width, &height); /* 7 */
    mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 1, y + 1);
    assert(test_ui.tracking == UI_TRACK_BTN && g_down == 4 && g_over);
    mouse(w, GREV_MMOVE, 0, 0, 0);
    assert(!g_over);
    mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, 0, 0);
    assert(strcmp(g_readout, "0") == 0 && g_down == -1);
    mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 1, y + 1);
    mouse(w, GREV_MMOVE, 0, 0, 0);
    mouse(w, GREV_MMOVE, 0, x + 1, y + 1);
    assert(g_over);
    mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, x + 1, y + 1);
    assert(strcmp(g_readout, "7") == 0 && g_down == -1);
    assert(g_key_focus == 4);
    assert(key(w, GrKey_Tab, GRKBS_SHIFT) && g_key_focus == 3);
    assert(key(w, GrKey_BackTab, 0) && g_key_focus == 2);
    test_now = 1000;
    assert(key(w, '=', 0));
    assert(app_calc_wake_ms(2000) == 1100);
    assert(app_calc_wake_ms(1050) == 1050);
    pressed_key = 0;
    draw_calc(w);
    assert(pressed_key == '=');
    before = invalidations;
    test_now = 1099;
    app_calc_tick();
    assert(invalidations == before && g_key_down >= 0);
    test_now = 1100;
    app_calc_tick();
    assert(invalidations == before + 1 && g_key_down == -1);
    assert(app_calc_wake_ms(2000) == 2000);
    pressed_key = 0;
    draw_calc(w);
    assert(pressed_key == 0);
    assert(key(w, '0', 0));
    test_now = 1150;
    assert(key(w, '3', 0));
    pressed_key = 0;
    draw_calc(w);
    assert(pressed_key == '3' && app_calc_wake_ms(2000) == 1250);
    assert(key(w, GrKey_Escape, 0));
    pressed_key = 0;
    draw_calc(w);
    assert(pressed_key == 'C');
    mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 1, y + 1);
    assert(g_key_down == -1);
    mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, 0, 0);
    assert(key(w, '1', 0));
    assert(w->close_query(w));
    assert(app_calc_wake_ms(2000) == 2000);
    w->in_use = 0;
    app_calc();
    assert(strcmp(g_readout, "0") == 0);
    w = &test_ui.windows[test_ui.active_win];
    w->edit_field = fake_edit_field;
    w->capture_key = capture_edit_menu;
    menus_handle_command(CMD_COPY);
    assert(menu_field_key == GrKey_Control_C);
    menus_handle_command(CMD_PASTE);
    assert(menu_field_key == GrKey_Control_V);
    menus_handle_command(CMD_UNDO);
    assert(menu_field_key == GrKey_Control_Z);
    menus_handle_command(CMD_REDO);
    assert(menu_field_key == GrKey_Control_Y);
    assert(menus_shortcut_command(GrKey_Control_Y) == CMD_REDO);
    menus_handle_command(CMD_CLEAR);
    assert(menu_field_key == GrKey_Control_Y);
    menu_field.sel_b = 1;
    menus_handle_command(CMD_CLEAR);
    assert(menu_field_key == GrKey_Delete);
    w->kind = UI_WK_PICTURE;
    w->draw_content = NULL;
    w->edit_field = NULL;
    w->capture_key = NULL;
    test_picture_front = 1;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].title, "Image") == 0);
    assert(!test_ui.menus[2].items[0].disabled && !test_ui.menus[2].items[1].disabled);
    assert(test_ui.menus[2].items[3].command == CMD_PIC_FULLSCREEN);
    assert(strcmp(test_ui.menus[2].items[3].label, "Fullscreen") == 0);
    assert(strcmp(test_ui.menus[2].items[4].label, "Slideshow") == 0);
    assert(test_ui.menus[2].items[4].submenu && test_ui.submenu.nitems == 6);
    assert(strcmp(test_ui.submenu.items[0].label, "5 sec") == 0);
    assert(strcmp(test_ui.submenu.items[1].label, "10 sec") == 0);
    assert(strcmp(test_ui.submenu.items[2].label, "30 sec") == 0);
    assert(strcmp(test_ui.submenu.items[3].label, "1 min") == 0);
    assert(test_ui.submenu.items[5].disabled);
    menus_handle_command(test_ui.submenu.items[0].command);
    assert(slideshow_seconds == 5);
    menus_handle_command(test_ui.submenu.items[1].command);
    assert(slideshow_seconds == 10);
    menus_handle_command(test_ui.submenu.items[2].command);
    assert(slideshow_seconds == 30);
    menus_handle_command(test_ui.submenu.items[3].command);
    assert(slideshow_seconds == 60);
    menus_apply_front();
    assert(!test_ui.submenu.items[5].disabled);
    menus_handle_command(test_ui.submenu.items[5].command);
    assert(slideshow_seconds == 0);
    menus_apply_front();
    assert(test_ui.submenu.items[5].disabled);
    assert(menus_shortcut_command(GrKey_F4) == CMD_PIC_FULLSCREEN);
    menus_handle_command(CMD_PIC_FULLSCREEN);
    assert(test_ui.fullscreen == w);
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[3].label, "Exit fullscreen") == 0);
    assert(menus_shortcut_command(GrKey_Control_Left) == CMD_PIC_PREV);
    assert(menus_shortcut_command(GrKey_Control_Right) == CMD_PIC_NEXT);
    menus_handle_command(CMD_PIC_PREV);
    assert(test_picture_direction == -1);
    menus_handle_command(CMD_PIC_NEXT);
    assert(test_picture_direction == 1);
    assert(menus_shortcut_command(GrKey_Control_RBracket) == CMD_PIC_ROT_CW);
    test_ui.kb_ctrl = 1;
    assert(menus_shortcut_command(GrKey_Control_LBracket) == CMD_PIC_ROT_CCW);
    test_ui.kb_ctrl = 0;
    menus_handle_command(CMD_PIC_FULLSCREEN);
    assert(test_ui.fullscreen == NULL);
    test_picture_front = 0;
    check_desktop_command();
    assert(test_ui.submenu.nitems == 0);
    puts("Calculator and Finder menu tests passed");
    return 0;
}

void ui_draw_df_glyph(int x, int y, int invert) { (void)x; (void)y; (void)invert; }
int ui_df_glyph_w(void) { return 12; }
int ui_df_glyph_h(void) { return 12; }
