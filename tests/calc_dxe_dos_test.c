#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgrxkeys.h>
#include <dlfcn.h>
#include <sys/dxe.h>
#include "apps/help/topics.h"
#include "finder_app.h"
#include "fs/fs.h"
#include "host/activity.h"
#include "host/app_module.h"
#include "host/document.h"
#include "platform/memmeter.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "platform/plat_memory.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/session.h"
#include "shell/types.h"

static FILE *report;
static int failures, assertions;

static void
check(int condition, const char *message)
{
    assertions++;
    if (!condition) {
        failures++;
    }
    fprintf(report, "%s %s\n", condition ? "OK" : "FAIL", message);
    fflush(report);
}

static void
send_key(int key)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = key;
    ev.p2 = GRKEY_KEYCODE;
    ui_dispatch(&ev);
}

static void
check_readout(const char *expected)
{
    char text[32] = {0};

    menus_handle_command(menus_shortcut_command(GrKey_Control_C));
    plat_clip_get(text, sizeof(text) - 1);
    check(strcmp(text, expected) == 0, "Calculator readout via its Edit menu");
}

static void
dismiss_error(void)
{
    UiState *ui = ui_get();

    if (ui->dialog_open) {
        ui->dialog_open = 0;
    }
}

static long
wake_now(long until)
{
    (void)until;
    return GrMsecTime();
}

static int
check_saved_value(const char *file, const char *expected)
{
    FILE *in;
    char line[64];
    int found;

    in = fopen(file, "r");
    if (!in) return 0;
    found = 0;
    while (fgets(line, sizeof(line), in)) {
        if (strncmp(line, expected, strlen(expected)) == 0) {
            found = 1;
        }
    }
    fclose(in);
    return found;
}

static int
log_count(const char *text)
{
    char line[512];
    FILE *log;
    int count;

    log = fopen("CALCDXE.LOG", "r");
    if (!log) return -1;
    count = 0;
    while (fgets(line, sizeof(line), log)) {
        if (strstr(line, text)) {
            count++;
        }
    }
    fclose(log);
    return count;
}

static int
catalog_scans(void)
{
    return log_count(": Read installed apps ");
}

static void
check_catalog(void)
{
    char template[] = "C:/APPS/CHECK.APP";
    char added[] = "C:/APPS/ADD.APP";
    char renamed[] = "C:/APPS/NEW.APP";
    char name[] = "ADD.APP";
    char *source, *dest_name;

    source = template;
    dest_name = name;
    check(catalog_scans() == 1, "startup reads the app catalog once");
    app_menu_prepare(0);
    check(app_catalog_cached("CALC.APP", NULL, 0)
              && app_catalog_cached("CHECK.APP", NULL, 0),
          "startup catalog lists installed bundles");
    check(!app_catalog_cached("CDPLAYER.APP", NULL, 0),
          "startup catalog omits CD Player when its bundle is missing");
    check(fs_mkdir("C:/", "APPS2") == 0, "created unrelated folder");
    app_menu_prepare(0);
    check(catalog_scans() == 1,
          "opening DF after an unrelated change reuses the catalog");
    check(fs_copy_as(&source, 1, "C:/APPS", &dest_name, 0, NULL) == 0,
          "copied an app into APPS");
    check(fs_rename(added, "NEW.APP") == 0, "renamed the new app before opening DF");
    check(catalog_scans() == 1, "file operations defer catalog work");
    app_menu_prepare(0);
    check(catalog_scans() == 2 && app_catalog_cached("NEW.APP", NULL, 0)
              && !app_catalog_cached("ADD.APP", NULL, 0),
          "DF refreshes once after copy and rename");
    source = renamed;
    check(fs_delete(&source, 1, NULL) == 0, "removed the app from APPS");
    app_menu_prepare(0);
    check(catalog_scans() == 3 && !app_catalog_cached("NEW.APP", NULL, 0),
          "DF removes the deleted app on the next opening");
    app_menu_prepare(0);
    check(catalog_scans() == 3, "reopening DF skips another scan");
}

static int
menu_command(UiMenu *menu, const char *label)
{
    int i;

    for (i = 0; i < menu->nitems; i++) {
        UiMenuItem *row = ui_menu_row(menu, i);

        if (strcmp(row->label, label) == 0) return row->command;
    }
    return CMD_NONE;
}

static void
check_context_help(UiState *ui, int slot, const char *topic)
{
    char log[64];
    int before, help_slot;

    snprintf(log, sizeof(log), "Reading Help topic %s", topic);
    before = log_count(log);
    menus_handle_command(menus_shortcut_command(GrKey_F1));
    help_slot = ui_window_front();
    check(help_slot >= 0 && help_slot != slot
              && ui->windows[help_slot].context_tag == HELP_HELP
              && log_count(log) == before + 1,
          "F1 opens the Help topic registered by the front app");
    if (help_slot >= 0 && help_slot != slot) ui_close_window(help_slot);
    check(ui_window_front() == slot, "closing Help returns to the app");
}

static void
check_mixer_catalog(UiState *ui)
{
    char source_path[] = "C:/MIXER.APP";
    char *source = source_path;
    const char *main_path = "C:/APPS/MIXER.APP/MAIN.APP";
    FinderPrefs prefs;
    unsigned long long baseline;
    int cmd, slot, saved_title;

    check(!app_catalog_cached("MIXER.APP", NULL, 0)
              && menu_command(&ui->menus[0], "Sound mixer") == CMD_NONE
              && menu_command(&ui->alternate_submenu, "Sound mixer") == CMD_NONE,
          "missing Mixer is absent from the catalog, DF pins and Applications");
    check(fs_copy(&source, 1, "C:/APPS", 0, NULL) == 0, "installed real Mixer bundle");
    app_menu_prepare(0);
    cmd = menu_command(&ui->menus[0], "Sound mixer");
    check(cmd >= CMD_APP_ENTRY_BASE
              && menu_command(&ui->alternate_submenu, "Sound mixer") == cmd,
          "installed Mixer appears in DF pins and Applications");
    if (cmd >= CMD_APP_ENTRY_BASE) {
        baseline = plat_block_direct_bytes();
        menus_handle_command(cmd);
        slot = ui->active_win;
        check(slot >= 0 && plat_block_direct_bytes() > baseline,
              "DF pin launches the Mixer DXE");
        if (slot >= 0) {
            check(ui->windows[slot].context_tag == HELP_MIXER,
                  "Mixer registers its own context Help topic");
            check_context_help(ui, slot, "mixer.md");
            fprintf(report, "Sound Mixer DPMI bytes: %llu\n",
                    plat_block_direct_bytes() - baseline);
            prefs_get(&prefs);
            saved_title = prefs.menutitle;
            prefs.menutitle = 1;
            prefs_set(&prefs);
            menus_apply_front();
            check(app_menu_owner() == 0 && strcmp(ui->menu_context, "DOS-Finder") == 0,
                  "Mixer keeps the Finder bar and title");
            prefs.menutitle = saved_title;
            prefs_set(&prefs);
            check(ui_close_window(slot), "Mixer closes through the toolkit");
            app_module_collect();
            check(plat_block_direct_bytes() == baseline,
                  "Mixer close releases its image pages");
        }
    }
    check(fs_rename(main_path, "MAIN.BAK") == 0, "made Mixer bundle incomplete");
    app_menu_prepare(0);
    check(!app_catalog_cached("MIXER.APP", NULL, 0)
              && menu_command(&ui->menus[0], "Sound mixer") == CMD_NONE
              && menu_command(&ui->alternate_submenu, "Sound mixer") == CMD_NONE,
          "incomplete Mixer disappears from DF pins and Applications");
    check(fs_rename("C:/APPS/MIXER.APP/MAIN.BAK", "MAIN.APP") == 0,
          "restored Mixer image");
    app_menu_prepare(0);
    cmd = menu_command(&ui->menus[0], "Sound mixer");
    check(cmd >= CMD_APP_ENTRY_BASE
              && menu_command(&ui->alternate_submenu, "Sound mixer") == cmd,
          "restored Mixer reuses its saved pin");
}

static int
meter_shows(int expected, const char *first, const char *second)
{
    char rows[4][PERF_ROW];
    int n, i;

    n = mem_format(rows, 4);
    for (i = 1; i < n; i++) {
        fprintf(report, "%s\n", rows[i]);
    }
    return n == expected && strstr(rows[1], "Finder and shared") == rows[1]
           && (!first || (n >= 3 && strstr(rows[2], first) && strstr(rows[2], "KiB")))
           && (!second
               || (n >= 4 && strstr(rows[3], second) && strstr(rows[3], "KiB")));
}

static int
meter_row_restored(int rows)
{
    int x, y;

    y = UI_SCREEN_H - 2 - rows * 10;
    for (x = 0; x < 16; x++) {
        if (GrPixelC(GrScreenContext(), x, y) != GrPixelC(ui_get()->back, x, y)) {
            return 0;
        }
    }
    return 1;
}

static void
check_memory_meter(void)
{
    MemAppUsage usage[2];
    GrEvent ev;
    int calc, mixer;
    unsigned long long baseline;

    baseline = plat_block_direct_bytes();
    ui_meters_configure(0, 1);
    ui_redraw_debug_show();
    check(meter_shows(2, NULL, NULL),
          "memory meter starts with total and Finder and shared");
    calc = app_open_bundle("CALC.APP") == 0 ? ui_window_front() : -1;
    ui_frame();
    check(calc >= 0 && meter_shows(3, "Calculator", NULL),
          "opening Calculator adds a named memory reading");
    check(app_module_memory(usage, 2) == 1 && usage[0].bytes > 0
              && usage[0].bytes >= plat_block_direct_bytes() - baseline,
          "the Calculator reading includes its allocated image pages");
    mixer = app_open_bundle("MIXER.APP") == 0 ? ui_window_front() : -1;
    ui_frame();
    check(mixer >= 0 && meter_shows(4, "Sound mixer", "Calculator"),
          "the memory meter lists both loaded apps");
    check(!meter_row_restored(4), "the expanded panel draws on the screen");
    if (mixer >= 0) {
        ui_close_window(mixer);
    }
    app_module_collect();
    check(meter_shows(3, "Calculator", NULL) && meter_row_restored(4),
          "unloading Mixer removes its row and restores the covered pixels");
    if (calc >= 0) {
        ui_close_window(calc);
    }
    app_module_collect();
    check(meter_shows(2, NULL, NULL) && plat_block_direct_bytes() == baseline
              && meter_row_restored(3),
          "unloading Calculator restores the meter and releases both images");
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_F10;
    ev.time = GrMsecTime() + 1000;
    ui_dispatch(&ev);
    check(!mem_on() && meter_row_restored(2), "F10 hides the memory panel");
    ui_meters_configure(0, 0);
}

static void
check_rejection(UiState *ui, const char *id, const char *label,
                unsigned long long baseline)
{
    char path[40], diagnostic[72];
    int slot, before, rejected;
    long until;

    slot = ui->active_win;
    snprintf(path, sizeof(path), "C:/APPS/%s", id);
    snprintf(diagnostic, sizeof(diagnostic), "App %s load: error 4", id);
    before = log_count(diagnostic);
    rejected = app_launch_file(path) == -1;
    check(rejected && before >= 0 && log_count(diagnostic) == before + 1, label);
    app_module_collect();
    until = GrMsecTime() + 1000;
    check(ui->active_win == slot && plat_block_direct_bytes() == baseline
              && app_module_wake(DF_APP_WORK_NORMAL, until) == until,
          "rejection leaves focus, DPMI memory and scheduled work intact");
}

static int
probe_activity_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)activity;
    (void)token;
    (void)reason;
    return DF_APP_HANDLED;
}

static int
free_activity_slots(void)
{
    uint32_t ids[16];
    int n, count;

    for (n = 0; n < (int)(sizeof(ids) / sizeof(ids[0])); n++) {
        ids[n] = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, probe_activity_hold,
                                     NULL, NULL);
        if (!ids[n]) break;
    }
    count = n;
    while (n > 0) {
        app_activity_silence(ids[--n]);
    }
    return count;
}

static void
check_failed_init_activities(UiState *ui, unsigned long long baseline)
{
    const char *registered = "Fixture registered stream and device in init";
    uint32_t unrelated;
    int before, capacity, i;

    unrelated =
        app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, probe_activity_hold, NULL, NULL);
    check(unrelated != 0,
          "an unrelated activity is registered before app initialization");
    capacity = free_activity_slots();
    check(capacity >= 2,
          "activity registry has room for the fixture's two registrations");
    before = log_count(registered);
    /* With two registrations per attempt, five retries exceed the registry capacity. */
    for (i = 0; i < 5; i++) {
        check_rejection(ui, "FAILINIT.APP",
                        "app init fails after registering activities", baseline);
        check(
            free_activity_slots() == capacity,
            "failed init frees both activity slots and preserves the unrelated activity");
    }
    check(before >= 0 && log_count(registered) == before + 5,
          "stream and device registrations succeed on every retry");
    app_activity_silence(unrelated);
}

static void
check_picker_result(int app_slot, const char *path, int key, const char *message)
{
    int folder, before;

    folder = app_open_folder(path, -1, -1);
    check(folder >= 0, "picker test opens its fixture folder");
    if (folder < 0) return;
    before = log_count(message);
    ui_window_raise(app_slot);
    send_key('o');
    /* Seed the real picker from the folder while returning the result to
     * the requesting app window. The fixture folder has exactly one file. */
    ui_window_raise(folder);
    GrEventParEnqueue(GREV_KEY, key, GRKEY_KEYCODE, 0, 0);
    app_module_collect();
    if (key == GrKey_Return) {
        check(log_count(message) == before,
              "the app reads after the picker callback returns");
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime());
    }
    check(before >= 0 && log_count(message) == before + 1, message);
    ui_close_window(folder);
}

static void
check_sdk_picker(UiState *ui, unsigned long long baseline)
{
    int app_slot;

    if (app_launch_file("C:/APPS/CHECK.APP") != 1) {
        check(0, "picker fixture launches");
        return;
    }
    app_slot = ui->active_win;
    check_picker_result(app_slot, "C:/PICKLOC", GrKey_Escape,
                        "Fixture picker cancelled without a document");
    check_picker_result(app_slot, "C:/PICKLOC", GrKey_Return,
                        "Fixture read local picker document");
    check_picker_result(app_slot, "C:/PICKER.ZIP", GrKey_Return,
                        "Fixture read ZIP picker document");
    check(ui_close_window(app_slot), "picker fixture window closes");
    app_module_collect();
    check(plat_block_direct_bytes() == baseline, "picker fixture unloads");
}

static void
check_sdk_session(UiState *ui, unsigned long long baseline)
{
    const char *id = "CHECK.APP";
    const char *path = "C:/RENAMED.TXT";
    char app_id[APP_ID_N], saved_path[FS_PATH_N], state[APP_SESSION_STATE_N];
    DfAppDocument doc;
    FILE *file;
    int slot, x, y, cmd;

    file = fopen("C:/SDK.TXT", "w");
    check(file != NULL, "create a local document for the standalone SDK app");
    if (!file) return;
    fputs("SDK session", file);
    fclose(file);
    doc = finder_document_open("C:/SDK.TXT");
    slot = doc ? app_open_bundle_document(id, doc) : -1;
    if (doc) finder_document_release(doc);
    check(slot >= 0, "standalone SDK app opens a local document");
    if (slot < 0) return;
    menus_apply_front();
    cmd = menu_command(&ui->menus[2], "Change view");
    check(ui->menus[0].glyph.draw && ui->menus[0].items[0].command == CMD_ABOUT
              && cmd != CMD_NONE,
          "Finder supplies DF beside the standalone app's View menu");
    check(app_module_capture_document(slot, app_id, saved_path, state)
              && strcmp(state, "view 2") == 0,
          "invalid session state leaves the last registered state intact");
    menus_handle_command(cmd);
    check(fs_rename("C:/SDK.TXT", "RENAMED.TXT") == 0, "rename the SDK document");
    app_module_document_moved("C:/SDK.TXT", path);
    check(log_count("Fixture received document rename") == 1
              && app_module_capture_document(slot, app_id, saved_path, state)
              && strcmp(app_id, id) == 0 && strcmp(saved_path, path) == 0
              && strcmp(state, "view 3") == 0,
          "SDK app receives the rename and saves its own view with the new path");
    x = ui->windows[slot].x;
    y = ui->windows[slot].y;
    check(session_save_enabled(1) == 0 && session_save_windows() == 0,
          "Finder saves the independent SDK app's session");
    ui_close_window(slot);
    app_module_collect();
    check(app_module_open_saved_document(id, "C:/SDK.TXT", "view 3") < 0,
          "restore skips a missing document");
    check(app_module_open_saved_document(id, path, "unrecognized") < 0
              && plat_block_direct_bytes() == baseline,
          "the SDK app rejects unknown state and releases its image");
    session_load();
    session_restore();
    slot = ui_window_front();
    check(slot >= 0 && app_module_front_is(id)
              && log_count("Fixture received restored view") == 1
              && ui->windows[slot].x == x && ui->windows[slot].y == y
              && app_module_capture_document(slot, app_id, saved_path, state)
              && strcmp(saved_path, path) == 0 && strcmp(state, "view 3") == 0,
          "session restore reopens the original SDK app, view and placement");
    if (slot >= 0 && app_module_front_is(id)) {
        menus_apply_front();
        check_context_help(ui, slot, "calc.md");
        ui_close_window(slot);
    }
    app_module_collect();
    check(plat_block_direct_bytes() == baseline, "restored SDK app unloads on close");
}

static void
confirm_exit(void)
{
    UiState *ui = ui_get();

    if (ui->dialog_open) {
        if (strcmp(ui->dialog.btn_right, "Quit") == 0
            || strcmp(ui->dialog.btn_right, "Run") == 0) {
            ui->dialog.result = 2;
        }
        ui->dialog_open = 0;
    }
}

static void
check_sdk_exit(UiState *ui, int handoff)
{
    int slot, snapshots;
    unsigned long long loaded;

    if (app_launch_file("C:/APPS/CHECK.APP") != 1) {
        check(0, "shutdown fixture launches");
        return;
    }
    slot = ui->active_win;
    loaded = plat_block_direct_bytes();
    check(setenv("FINDER_LAUNCH_DIR", "C:/", 1) == 0, "set DOS launcher directory");
    check(session_save_enabled(1) == 0, "enable session snapshots");
    snapshots = log_count("windows save begin ");
    ui->handlers.idle_tick = confirm_exit;
    ui->handlers.idle_wake = wake_now;
    send_key('v');

    if (!handoff) {
        app_request_quit();
        check(!app_should_quit() && log_count("Fixture vetoed shutdown") == 1
                  && log_count("windows save begin ") == snapshots,
              "SDK veto cancels Quit before writing a session snapshot");
        app_run_program("C:/CALCTEST.EXE");
        check(!app_run_pending() && !fs_exists("C:/RUN.REQ")
                  && log_count("Fixture vetoed shutdown") == 2
                  && log_count("windows save begin ") == snapshots,
              "SDK veto cancels DOS program handoff before writing any request");
    }
    app_run_shell();
    check(!app_run_pending() && !fs_exists("C:/RUN.REQ")
              && log_count("Fixture vetoed shutdown") == (handoff ? 1 : 3)
              && log_count("windows save begin ") == snapshots,
          "SDK veto cancels DOS Command Shell before writing any request");
    app_module_collect();
    check(slot >= 0 && ui->windows[slot].in_use && plat_block_direct_bytes() == loaded
              && log_count("Fixture closed for shutdown") == 0,
          "veto leaves the SDK window and module open");

    ui_window_raise(slot);
    send_key('a');
    if (handoff) {
        app_run_shell();
        check(app_run_pending() && check_saved_value("C:/RUN.REQ", "SHELL")
                  && log_count("windows save begin ") == snapshots + 1,
              "approved DOS Shell handoff writes the request and session snapshot");
    } else {
        app_request_quit();
        check(app_should_quit() && log_count("windows save begin ") == snapshots + 1,
              "approved Quit saves the session");
    }
    check(log_count("Fixture approved shutdown") == 1 && ui->windows[slot].in_use,
          "the app is asked once and stays open until committed shutdown");
}

int
main(int argc, char **argv)
{
    unsigned long long baseline, loaded;
    FinderPrefs prefs;
    MemAppUsage usage[2];
    UiState *ui;
    int i, slot, cmd, menu_x, menu_y, menu_w, menu_h, handoff;
    static dxe_symbol_table registered[] = {{"_puts", (void *)(size_t)&puts},
                                            {NULL, NULL}};
    long now, deadline;

    handoff = argc > 1 && strcmp(argv[1], "handoff") == 0;
    report = fopen("CALCDXE.OUT", "w");
    if (!report) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("CALCDXE.LOG");
    if (plat_init() != 0 || !finder_set_mode(640, 480)) {
        fputs("FAIL graphics or platform initialization\n", report);
        fclose(report);
        return 1;
    }
    prefs_load();
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) {
        fputs("FAIL UI initialization\n", report);
        fclose(report);
        return 1;
    }
    app_init();
    menus_init();
    ui = ui_get();
    menus_apply_front();
    check(ui->menu_context[0] == '\0', "default config hides the desktop title");
    baseline = plat_block_direct_bytes();
    if (handoff) {
        check_sdk_exit(ui, 1);
        goto shutdown;
    }
    check_catalog();
    check(plat_block_direct_bytes() == baseline,
          "discovering apps does not load an image");
    check_mixer_catalog(ui);
    check_memory_meter();
    cmd = menu_command(&ui->menus[0], "Calculator");
    check(cmd >= CMD_APP_ENTRY_BASE, "Calculator is a default DF pin");
    for (i = 0; i < 10; i++) {
        menus_handle_command(cmd);
        slot = ui->active_win;
        loaded = plat_block_direct_bytes();
        check(slot >= 0 && loaded > baseline,
              "opening Calculator allocates DPMI image bytes");
        if (slot < 0) break;
        menus_apply_front();
        if (i == 0) {
            check(ui->windows[slot].context_tag == HELP_CALC,
                  "Calculator registers its own context Help topic");
            check_context_help(ui, slot, "calc.md");
            fprintf(report, "Calculator DPMI bytes: %llu\n", loaded - baseline);
            check(ui->menu_context[0] == '\0',
                  "default config hides the Calculator title");
            prefs_get(&prefs);
            prefs.menutitle = 1;
            prefs_set(&prefs);
            menus_apply_front();
        }
        check(strcmp(ui->menu_context, "Calculator") == 0
                  && strcmp(ui->menus[2].title, "Edit") == 0,
              "app menu and Calculator label");
        check_readout("0");
        send_key('2');
        send_key('+');
        send_key('3');
        send_key('=');
        check_readout("5");
        now = GrMsecTime();
        deadline = app_module_wake(DF_APP_WORK_NORMAL, now + 1000);
        /* Allow one DOS timer tick of skew between the scheduling and test reads. */
        check(deadline <= now + 160, "pressed-key flash requests an early wake");
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)deadline);
        check(app_module_wake(DF_APP_WORK_NORMAL, now + 1000) == now + 1000,
              "one-shot work expires");
        ui_focus_desktop();
        menus_apply_front();
        check(strcmp(ui->menu_context, "DOS-Finder") == 0,
              "desktop restores Finder label");
        check(app_launch_file("C:/APPS/CALC.APP") == 1 && ui->active_win == slot
                  && plat_block_direct_bytes() == loaded,
              "path launch raises existing app");
        check_readout("5");
        send_key('1');
        check(ui_close_window(slot), "Calculator closes through the toolkit");
        check(plat_block_direct_bytes() == loaded, "close defers unloading");
        app_module_collect();
        check(plat_block_direct_bytes() == baseline,
              "outer checkpoint releases image pages");
        check(app_module_wake(DF_APP_WORK_NORMAL, now + 1000) == now + 1000,
              "close clears pending work");
    }
    for (i = 0; i < 2; i++) {
        check(app_launch_file("C:/APPS/CHECK.APP") == 1,
              "SDK fixture opens with an extended descriptor, resource and settings");
        check(app_module_memory(usage, 2) == 1
                  && usage[0].bytes
                         >= plat_block_direct_bytes() - baseline + 20 * 1024ul,
              "an SDK app row includes its private 20 KiB allocation");
        menus_apply_front();
        check(strcmp(ui->menu_context, "SDK Fixture") == 0,
              "manifest opts into active app label");
        ui_menu_pulldown_rect(1, &menu_x, &menu_y, &menu_w, &menu_h);
        check(ui_menu_hit_title(menu_x + 2, 8) == 1
                  && ui_menu_hit_title(menu_x - 8, 8) < 0,
              "app title is not a menu and regular menu remains clickable");
        ui_frame();
        now = GrMsecTime();
        check(app_module_wake(DF_APP_WORK_MODAL, now + 1000) == now + 1000,
              "normal-only work leaves modal wait unchanged");
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)now);
        check(app_module_wake(DF_APP_WORK_NORMAL, now + 1000) < now + 1000,
              "zero-delay rearm leaves work for the next scheduler pass");
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime());
        check(app_module_wake(DF_APP_WORK_NORMAL, now + 1000) == now + 1000,
              "rearmed fixture work completes");
        check(ui_close_window(ui->active_win), "SDK fixture closes");
        app_module_collect();
        check(plat_block_direct_bytes() == baseline, "SDK fixture unloads");
        check(app_launch_file("C:/APPS/PEER.APP") == 1,
              "ABI 1.0 bundle opens with separate settings");
        check(ui_close_window(ui->active_win), "second bundle closes");
        app_module_collect();
    }
    check(check_saved_value("C:/APPDATA/CHECK.APP/SETTINGS.INI", "value=A")
              && check_saved_value("C:/APPDATA/PEER.APP/SETTINGS.INI", "value=B"),
          "settings survive reload and remain isolated by bundle");
    ui->handlers.idle_tick = dismiss_error;
    ui->handlers.idle_wake = wake_now;
    check_rejection(ui, "WRONG.APP", "unsupported ABI major is rejected", baseline);
    check_rejection(ui, "SHORT.APP", "short descriptor is rejected", baseline);
    check_rejection(ui, "NEWABI.APP", "newer required host minor is rejected",
                    baseline);
    check_rejection(ui, "INIT.APP", "image initializer is rejected", baseline);
    check_rejection(ui, "FINI.APP", "image finalizer is rejected", baseline);
    dlregsym(registered);
    check(dlsym(RTLD_DEFAULT, "_puts") != NULL,
          "test import is in the global DXE registry");
    check_rejection(ui, "IMPORT.APP",
                    "globally registered forbidden import is rejected", baseline);
    dlunregsym(registered);
    check_failed_init_activities(ui, baseline);
    check_sdk_picker(ui, baseline);
    check_sdk_session(ui, baseline);
    app_launch_id("CALC.APP");
    check(plat_block_direct_bytes() > baseline,
          "Calculator can reopen before shutdown");
    check_sdk_exit(ui, 0);

shutdown:
    app_module_shutdown();
    check(log_count("Fixture closed for shutdown") == 1,
          "shutdown closes the SDK fixture with the shutdown reason");
    check(plat_block_direct_bytes() == baseline,
          "host shutdown releases the loaded app images");
    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    plat_log_close();
    fprintf(report, "%d checks, %d failures\nRESULT %s\n", assertions, failures,
            failures ? "FAIL" : "OK");
    fclose(report);
    return failures != 0;
}
