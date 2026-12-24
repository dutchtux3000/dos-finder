#include <assert.h>
#include <unistd.h>
#include "apps/help/markdown.h"
#include "ui/font_backend.h"

/* Exercise the real page events without starting graphics or copying files. */
#define main installer_program_main
#define install_copy wizard_copy
#define install_has_finder wizard_has_finder
#define ui_alert wizard_alert
#define ui_error wizard_error
#define ui_confirm wizard_confirm
#define plat_beep wizard_beep
int installer_program_main(int argc, char **argv);
#include "ui/finderui.h"
#include "fileui/fileui.h"
#include "shell/window.h"

/* The installer always uses VGA; no video mode is opened in this test. */
#undef UI_SCREEN_W
#undef UI_SCREEN_H
#define UI_SCREEN_W 640
#define UI_SCREEN_H 480

#include "../src/install/install.c"
#undef main

static int copies, copy_result, alerts, errors, confirms, replace, existing;
static int copied_letter;
static char copied_folder[UI_FIELD_N];

int
wizard_copy(const char *src, int letter, const char *folder, FsHooks *hk, char *missing,
            int missing_n)
{
    (void)src;
    (void)hk;
    (void)missing;
    (void)missing_n;
    copies++;
    copied_letter = letter;
    strcpy(copied_folder, folder);
    return copy_result;
}

int
wizard_has_finder(int letter, const char *folder)
{
    (void)letter;
    (void)folder;
    return existing;
}
void
wizard_alert(const char *msg)
{
    (void)msg;
    alerts++;
}
void
wizard_error(const char *msg)
{
    (void)msg;
    errors++;
}
void
wizard_beep(void)
{
}
int
wizard_confirm(const char *msg, const char *a, const char *b)
{
    if (strcmp(b, "Yes") == 0) {
        assert(strcmp(msg, "Cancel installation and quit?") == 0);
        assert(strcmp(a, "No") == 0);
    }
    confirms++;
    return replace < 0 ? 0 : replace ? 2 : 1;
}

static UiWindow *
reset(void)
{
    UiState *ui;
    UiWindow *w;

    ui = ui_get();
    memset(ui, 0, sizeof(*ui));
    ui_mark_dirty();
    ui->active_win = -1;
    w = &ui->windows[0];
    w->in_use = 1;
    w->has_close = 1;
    w->close_query = install_close;
    w->kind = UI_WK_DIALOG;
    w->x = (640 - INST_W) / 2;
    w->y = (480 - INST_H) / 2;
    w->w = INST_W;
    w->h = INST_H;
    g_quit = g_busy = g_installed = g_license_top = 0;
    g_inst_path[0] = '\0';
    g_n = 2;
    g_sel = g_top = 0;
    strcpy(g_letters, "CD");
    memset(&g_field, 0, sizeof(g_field));
    fileui_field_short_set(g_name, &g_field, INSTALL_FOLDER, 1);
    copies = copy_result = alerts = errors = confirms = existing = replace = 0;
    set_page(w, PAGE_LICENSE);
    return w;
}

static void
key(UiWindow *w, long k)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = k;
    ev.p2 = GRKEY_KEYCODE;
    assert(install_event(w, &ev));
}

static void
click(UiWindow *w, int x, int y)
{
    on_press(w, x, y, 1000, 0);
    /* ui_core clears tracking before delivering the release. */
    ui_get()->tracking = UI_TRACK_NONE;
    on_release(w, x, y);
}

static void
hint_is(const char *expected)
{
    FILE *fp;
    int saved;
    char buf[256];
    size_t n;

    fflush(stdout);
    saved = dup(STDOUT_FILENO);
    fp = tmpfile();
    assert(saved >= 0 && fp != NULL);
    assert(dup2(fileno(fp), STDOUT_FILENO) >= 0);
    print_run_hint();
    fflush(stdout);
    rewind(fp);
    n = fread(buf, 1, sizeof(buf) - 1, fp);
    buf[n] = '\0';
    assert(dup2(saved, STDOUT_FILENO) >= 0);
    close(saved);
    fclose(fp);
    if (expected == NULL) {
        assert(n == 0);
    } else {
        assert(strstr(buf, expected) != NULL);
    }
}

static void
test_pages(void)
{
    UiWindow *w;
    Lay L, first;
    int page, before;

    w = reset();
    lay_of(w, &first);
    assert(w->x >= 0 && w->y >= UI_MENUBAR_H);
    assert(w->x + w->w <= 640 && w->y + w->h <= 480);
    do_install(w);
    assert(copies == 0);
    assert(g_page == PAGE_LICENSE && copies == 0);
    lay_of(w, &L);
    assert(L.lic_vis >= 10 && license_rows(&L) > L.lic_vis);
    assert(L.lic_cols > 0 && L.lic_cols < 128);
    key(w, GrKey_PageDown);
    assert(g_license_top == L.lic_vis);
    key(w, GrKey_End);
    assert(g_license_top == license_rows(&L) - L.lic_vis);
    key(w, GrKey_Down);
    assert(g_license_top == license_rows(&L) - L.lic_vis);
    key(w, GrKey_Home);
    key(w, GrKey_Up);
    assert(g_license_top == 0);
    click(w, L.lic_x + L.lic_w - 2, L.lic_y + L.lic_h - 2);
    assert(g_license_top == 1);
    /* Drag the thumb to the bottom of its track. */
    on_press(w, L.lic_x + L.lic_w - 2, L.lic_y + UI_ARROW + 2, 2000, 0);
    assert(g_hit == HIT_SCROLL && g_scroll_drag);
    on_move(w, L.lic_x + L.lic_w - 2, L.lic_y + L.lic_h - UI_ARROW);
    on_release(w, L.lic_x + L.lic_w - 2, L.lic_y + L.lic_h - UI_ARROW);
    assert(g_license_top == license_rows(&L) - L.lic_vis);
    click(w, L.back_x + 2, L.inst_y + 2);
    assert(g_page == PAGE_LICENSE && copies == 0);
    assert(hit_test(w, L.back_x + 2, L.inst_y + 2) == HIT_NONE);
    key(w, '\r');
    assert(g_page == PAGE_LOCATION && copies == 0);
    strcpy(g_name, "MYFIND");
    g_sel = 1;
    lay_of(w, &L);
    click(w, L.back_x + 2, L.inst_y + 2);
    assert(g_page == PAGE_LICENSE && copies == 0);
    do_install(w);
    assert(copies == 0);
    key(w, '\r');
    assert(strcmp(g_name, "MYFIND") == 0 && g_sel == 1);
    strcpy(g_name, "BAD NAME");
    focus_field(w);
    key(w, '\r');
    assert(copies == 0 && g_page == PAGE_LOCATION);
    strcpy(g_name, "MYFIND");
    copy_result = FS_ERR_CANCEL;
    key(w, '\r');
    assert(copies == 1 && g_page == PAGE_LOCATION && !g_installed);
    hint_is(NULL);
    copy_result = EACCES;
    key(w, '\r');
    assert(copies == 2 && errors == 1 && g_page == PAGE_LOCATION);
    hint_is(NULL);
    existing = 1;
    copy_result = 0;
    key(w, '\r');
    assert(confirms == 1 && copies == 2 && g_page == PAGE_LOCATION);
    replace = 1;
    before = alerts;
    key(w, '\r');
    assert(copies == 3 && confirms == 2 && g_page == PAGE_FINISHED);
    assert(g_installed && !g_quit && alerts == before);
    assert(copied_letter == 'D' && strcmp(copied_folder, "MYFIND") == 0);
    assert(strcmp(g_inst_path, "D:/MYFIND") == 0);
    hint_is("D:\\MYFIND\\FINDER");
    lay_of(w, &L);
    assert(hit_test(w, L.cancel_x + 2, L.cancel_y + 2) == HIT_NONE);
    assert(hit_test(w, L.back_x + 2, L.inst_y + 2) == HIT_NONE);
    key(w, '\r');
    assert(g_quit && copies == 3);
    for (page = PAGE_LICENSE; page <= PAGE_FINISHED; page++) {
        w = reset();
        set_page(w, page);
        lay_of(w, &L);
        assert(L.cx == first.cx && L.cw == first.cw);
        if (page == PAGE_FINISHED) {
            assert(w->h == INST_FINISHED_H && w->h <= INST_H / 2);
            assert(w->y == (480 - w->h) / 2);
            assert(L.label_x >= L.icon_x + ICON_SIZE + 8);
            assert(L.icon_y + ICON_SIZE < L.footer_y);
            assert(L.cy + INST_PAD + 66 + ui_text_height() < L.footer_y);
            assert(L.label_x + ui_text_width("DOS Finder is installed on D:")
                   < L.cx + L.cw - INST_PAD);
        } else {
            assert(L.cy == first.cy && L.ch == first.ch);
        }
        assert(L.cancel_x + L.cancel_w < L.back_x);
        assert(L.back_x + L.back_w < L.inst_x);
        g_installed = page == PAGE_FINISHED;
        replace = 1;
        key(w, GrKey_Escape);
        assert(g_quit && copies == 0);
        assert(confirms == (page != PAGE_FINISHED));
        hint_is(NULL);
        w = reset();
        set_page(w, page);
        g_installed = page == PAGE_FINISHED;
        replace = 1;
        assert(install_close(w) && g_quit && copies == 0);
        assert(confirms == (page != PAGE_FINISHED));
        hint_is(NULL);
        w = reset();
        set_page(w, page);
        lay_of(w, &L);
        if (page != PAGE_FINISHED) {
            strcpy(g_name, "MYFIND");
            g_sel = 1;
            g_license_top = 2;
            click(w, L.cancel_x + 2, L.cancel_y + 2);
            assert(confirms == 1 && !g_quit && copies == 0);
            assert(g_page == page && strcmp(g_name, "MYFIND") == 0);
            assert(g_sel == 1 && g_license_top == 2);
            assert(g_hit == HIT_NONE && ui_get()->tracking == UI_TRACK_NONE);
            hint_is(NULL);
            replace = 1;
            click(w, L.cancel_x + 2, L.cancel_y + 2);
            assert(confirms == 2);
        } else {
            g_installed = 1;
            click(w, L.inst_x + 2, L.inst_y + 2);
        }
        assert(g_quit && copies == 0);
        hint_is(NULL);
    }
}

static void
test_field_cursor(void)
{
    UiWindow *w;
    Lay L;
    int page;

    w = reset();
    lay_of(w, &L);
    for (page = PAGE_LICENSE; page <= PAGE_FINISHED; page++) {
        set_page(w, page);
        lay_of(w, &L);
        assert(install_ibeam(w, L.field_x + 4, L.field_y + 4)
               == (page == PAGE_LOCATION));
    }
    w = reset();
    set_page(w, PAGE_LOCATION);
    lay_of(w, &L);
    g_field.focused = 0;
    assert(install_ibeam(w, L.field_x, L.field_y));
    assert(install_ibeam(w, L.field_x + L.field_w - 1, L.field_y + L.field_h - 1));
    assert(!install_ibeam(w, L.field_x - 1, L.field_y));
    assert(!install_ibeam(w, L.field_x + L.field_w, L.field_y));
    assert(!install_ibeam(w, L.field_x, L.field_y - 1));
    assert(!install_ibeam(w, L.field_x, L.field_y + L.field_h));
    assert(!install_ibeam(w, L.label_x, L.label_y));
    assert(!install_ibeam(w, L.list_x + 4, L.list_y + 4));
    assert(!install_ibeam(w, L.inst_x + 4, L.inst_y + 4));
    on_press(w, L.field_x + 4, L.field_y + 4, 1000, 0);
    assert(install_ibeam(w, L.field_x - 8, L.field_y + 4));
    ui_get()->tracking = UI_TRACK_NONE;
    on_release(w, L.field_x - 8, L.field_y + 4);
    assert(!install_ibeam(w, L.field_x - 8, L.field_y + 4));
}

static void
test_license(void)
{
    const char *s, *next;
    char line[128];
    Lay L;
    UiWindow *w;
    int rows;

    w = reset();
    lay_of(w, &L);
    rows = 0;
    for (s = g_license_text; *s; s = next) {
        next = license_line(s, L.lic_cols, line);
        assert(next > s && (int)strlen(line) <= L.lic_cols);
        assert(strncmp(s, line, strlen(line)) == 0);
        if (next - s > (int)strlen(line)) {
            assert(next - s == (int)strlen(line) + 1);
            assert(next[-1] == ' ' || next[-1] == '\n');
        }
        rows++;
    }
    assert(rows == license_rows(&L));
    s = license_line("abcdefghij", 4, line);
    assert(strcmp(line, "abcd") == 0 && strcmp(s, "efghij") == 0);
}

static void
test_help_pages(void)
{
    UiState *ui;
    UiWindow *installer, *help;
    GrEvent ev;
    int page, idx, i, cx, cy, cw, ch, anchor;

    installer = reset();
    ui = ui_get();
    installer->in_use = 1;
    ui->active_win = 0;
    ui->menu_open = ui->overlay_win = -1;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_F1;
    idx = -1;
    for (page = PAGE_LICENSE; page <= PAGE_FINISHED; page++) {
        set_page(installer, page);
        assert(install_help_event(&ev));
        assert(g_page == page && !g_quit);
        if (idx < 0) {
            for (i = 0; i < UI_MAX_WINDOWS; i++) {
                if (ui->windows[i].in_use
                    && strcmp(ui->windows[i].title, "Help") == 0) {
                    idx = i;
                }
            }
        }
        assert(idx > 0 && ui->active_win == idx);
        help = &ui->windows[idx];
        ui_window_scroll_rect(help, &cx, &cy, &cw, &ch);
        anchor = help_markdown_section(help_topic_text(HELP_INSTALL), cw - 24, page);
        assert(help->scroll_y == anchor && help->content_h >= anchor + ch);
        assert(!help->pop_open);
        help->scroll_y = 0;
        install_command(INSTALL_CMD_HELP);
        assert(help->scroll_y == anchor && ui->active_win == idx);
        assert(g_page == page && !g_quit);
    }
    assert(ui->windows[idx].close_query(&ui->windows[idx]));
    ui_window_destroy(idx);
    assert(installer->in_use && !g_quit);
    ui->dialog_open = 1;
    assert(install_help_event(&ev));
    assert(!ui->windows[idx].in_use);
    ui->dialog_open = 0;
    ui->progress_open = 1;
    assert(install_help_event(&ev));
    assert(!ui->windows[idx].in_use);
    ui->progress_open = 0;
}

static void
test_menus(void)
{
    UiState *ui;
    UiMenu *m;

    reset();
    ui = ui_get();
    install_ui_handlers();
    assert(ui->nmenus == 2);
    m = &ui->menus[0];
    assert(strcmp(m->title, "File") == 0 && !m->glyph.draw);
    assert(m->nitems == 1 && strcmp(m->items[0].label, "Exit") == 0);
    assert(m->items[0].command == INSTALL_CMD_QUIT && !m->items[0].disabled);
    assert(m->items[0].shortcut == GrKey_Control_Q);
    m = &ui->menus[1];
    assert(strcmp(m->title, "Help") == 0 && !m->glyph.draw);
    assert(m->nitems == 1 && strcmp(m->items[0].label, "Help") == 0);
    assert(m->items[0].command == INSTALL_CMD_HELP && !m->items[0].disabled);
    assert(m->items[0].shortcut == GrKey_F1);
    assert(install_shortcut(GrKey_Control_Q) == INSTALL_CMD_QUIT);
    assert(install_shortcut(GrKey_F1) == INSTALL_CMD_HELP);
    ui->handlers.command(ui->menus[0].items[0].command);
    assert(!g_quit && confirms == 1 && copies == 0);
    replace = 1;
    ui->handlers.command(ui->menus[0].items[0].command);
    assert(g_quit && copies == 0);
}

static void
test_quit_confirmation(void)
{
    UiWindow *w;
    Lay L;
    int page, path, answer, accepted;

    for (page = PAGE_LICENSE; page <= PAGE_FINISHED; page++) {
        for (path = 0; path < 5; path++) {
            for (answer = -1; answer <= 1; answer++) {
                w = reset();
                w->in_use = 1;
                set_page(w, page);
                g_installed = page == PAGE_FINISHED;
                strcpy(g_name, "MYFIND");
                g_sel = 1;
                g_license_top = 2;
                replace = answer;
                accepted = g_installed || answer == 1;
                if (path == 0) {
                    key(w, GrKey_Escape);
                } else if (path == 1) {
                    assert(install_close(w) == accepted);
                } else if (path == 2) {
                    install_request_quit();
                } else if (path == 3) {
                    install_command(install_shortcut(GrKey_Control_Q));
                } else {
                    lay_of(w, &L);
                    if (g_installed) {
                        click(w, L.inst_x + 2, L.inst_y + 2);
                    } else {
                        click(w, L.cancel_x + 2, L.cancel_y + 2);
                    }
                }
                assert(g_quit == accepted && copies == 0);
                assert(confirms == !g_installed);
                if (!accepted) {
                    assert(w->in_use && g_page == page);
                    assert(strcmp(g_name, "MYFIND") == 0);
                    assert(g_sel == 1 && g_license_top == 2);
                }
            }
        }
    }
}

static void
test_options(void)
{
    InstallOptions opts;
    char *help[] = {"INSTALL", "/log", "/HeLp"};
    char *short_help[] = {"INSTALL", "/?"};
    char *diagnostics[] = {"INSTALL", "/DeBuG-ReDrAw", "/perf", "--mem", "--log"};
    char *direct[] = {"INSTALL", "/D", "c:\\finder"};
    char *console[] = {"INSTALL", "/NoUi", "/Y", "/d", "c:\\finder"};
    char *no_dest[] = {"INSTALL", "/noui", "/y"};
    char *no_replace[] = {"INSTALL", "/noui", "/d", "c:\\finder"};
    char *no_value[] = {"INSTALL", "/d", "/y", "/noui"};

    assert(wants_help(3, help) && wants_help(2, short_help));
    assert(!wants_help(5, diagnostics));
    assert(parse_options(5, diagnostics, &opts) == NULL);
    assert(opts.redraw && opts.perf && opts.mem && opts.log);
    assert(!opts.dest && !opts.noui && !opts.replace);
    assert(parse_options(3, direct, &opts) == NULL);
    assert(strcmp(opts.dest, direct[2]) == 0 && !opts.noui && !opts.replace);
    assert(parse_options(5, console, &opts) == NULL);
    assert(strcmp(opts.dest, console[4]) == 0 && opts.noui && opts.replace);
    assert(parse_options(3, no_dest, &opts) != NULL);
    assert(parse_options(4, no_replace, &opts) != NULL);
    assert(parse_options(4, no_value, &opts) != NULL);
}

static void
test_drive_scroll(void)
{
    UiWindow *w;
    Lay L;
    int sel, bar_x, track, thumb, range, maxs, top_before;

    w = reset();
    key(w, '\r');
    assert(g_page == PAGE_LOCATION);
    lay_of(w, &L);
    bar_x = L.list_x + L.list_w - UI_SCROLL_W;
    assert(bar_x + UI_SCROLL_W == L.list_x + L.list_w);
    g_n = 1;
    g_top = 0;
    g_sel = 0;
    click(w, bar_x + 4, L.list_y + 4);
    assert(g_top == 0 && g_sel == 0 && g_list_part == 0);
    click(w, bar_x + 4, L.list_y + L.list_h / 2);
    assert(g_top == 0 && g_sel == 0);

    g_n = L.vis + 4;
    assert(g_n <= FS_MAX_VOLS);
    g_top = 0;
    g_sel = 0;
    g_focus = HIT_ROW;
    sel = g_sel;
    on_press(w, bar_x + 4, L.list_y + L.list_h - 4, 3000, 0);
    assert(g_top == 1 && g_sel == sel && g_list_part == LIST_BAR_DOWN);
    list_bar_tick();
    assert(g_top == 1);
    on_release(w, bar_x + 4, L.list_y + L.list_h - 4);
    assert(g_list_part == 0 && g_top == 1 && g_sel == sel);
    click(w, L.list_x + 8, L.list_y + 1 + 2 * INST_ROW);
    assert(g_sel == g_top + 2);

    g_top = 0;
    g_sel = 0;
    maxs = g_n - L.vis;
    click(w, bar_x + 4, L.list_y + L.list_h - UI_ARROW - 2);
    assert(g_top == maxs && g_sel == 0 && g_list_part == 0);

    ui_set_live_scroll(0);
    g_top = 0;
    track = L.list_h - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, L.vis, g_n);
    range = track - thumb;
    assert(thumb > 0 && range > 0);
    on_press(w, bar_x + 4, L.list_y + UI_ARROW, 4000, 0);
    assert(g_list_part == LIST_BAR_THUMB && g_list_hold);
    on_move(w, bar_x + 4, L.list_y + UI_ARROW + range);
    assert(g_top == 0 && g_list_hold_top == maxs);
    on_release(w, bar_x + 4, L.list_y + UI_ARROW + range);
    assert(g_top == maxs && g_list_part == 0);

    ui_set_live_scroll(1);
    g_top = 0;
    on_press(w, bar_x + 4, L.list_y + UI_ARROW, 5000, 0);
    on_move(w, bar_x + 4, L.list_y + UI_ARROW + range);
    assert(g_top == maxs);
    on_release(w, bar_x + 4, L.list_y + UI_ARROW + range);
    assert(g_list_part == 0);

    g_top = 0;
    assert(install_wheel(w, L.list_x + 4, L.list_y + 4, 0, 1));
    top_before = g_top;
    assert(g_top == 3);
    assert(install_wheel(w, L.list_x + 4, L.list_y + L.list_h, 0, 1));
    assert(g_top == top_before);
    ui_set_live_scroll(1);
}

int
main(void)
{
    UiTextField field = {0};

    ui_field_set_face(&field, UI_FONT_PC8X14T);
    assert(field.face == &GrFont_PC8x14t);
    test_options();
    test_pages();
    test_license();
    test_field_cursor();
    test_help_pages();
    test_menus();
    test_quit_confirmation();
    test_drive_scroll();
    puts("install wizard tests passed");
    return 0;
}
