#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgrxkeys.h>
#include "apps/editor/editor.h"
#include "host/app_module.h"
#include "host/document.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/session.h"
#include "shell/types.h"

static FILE *report;
static int checks, failures, close_answer, prompts;
static const char *save_to;

int __wrap_fileui_pick_save(char *, int, const char *);
int __wrap_ui_confirm(const char *, const char *, const char *);
int __wrap_ui_confirm3(const char *, const char *, const char *, const char *);

int
__wrap_fileui_pick_save(char *path, int n, const char *name)
{
    (void)name;
    if (!save_to || strlen(save_to) >= (size_t)n) return 0;
    strcpy(path, save_to);
    return 1;
}

int
__wrap_ui_confirm(const char *msg, const char *cancel, const char *accept)
{
    (void)msg;
    (void)cancel;
    (void)accept;
    return 2;
}

int
__wrap_ui_confirm3(const char *msg, const char *discard, const char *cancel,
                   const char *save)
{
    (void)msg;
    (void)discard;
    (void)cancel;
    (void)save;
    prompts++;
    return close_answer;
}

static void
check(int ok, const char *label)
{
    checks++;
    if (!ok) {
        failures++;
    }
    fprintf(report, "%s %s\n", ok ? "OK" : "FAIL", label);
    fflush(report);
}

static void
dismiss_alert(void)
{
    ui_get()->dialog_open = 0;
}

static long
wake_now(long until)
{
    (void)until;
    return GrMsecTime();
}

static void
type_key(int key)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = key;
    ev.p2 = GRKEY_KEYCODE;
    ui_dispatch(&ev);
}

static int
file_equals(const char *path, const char *expected)
{
    FILE *f;
    char buf[64];
    size_t n;

    f = fopen(path, "rb");
    if (!f) return 0;
    n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return n == strlen(expected) && memcmp(buf, expected, n) == 0;
}

static int
source_is(int slot, const char *expected, unsigned *caret)
{
    char path[FS_PATH_N];

    return slot >= 0 && slot < UI_MAX_WINDOWS
           && editor_window_state(&ui_get()->windows[slot], path, sizeof(path), caret)
           && plat_pathcasecmp(path, expected) == 0;
}

static int
fetch_text(const char *folder, const char *remote, unsigned long size,
           const char *logical, FILE *file, FsHooks *hooks)
{
    (void)folder;
    (void)remote;
    (void)size;
    (void)logical;
    (void)hooks;
    return fwrite("remote", 1, 6, file) == 6 ? 0 : EIO;
}

int
main(int argc, char **argv)
{
    UiState *ui;
    unsigned long long baseline, loaded;
    unsigned caret, saved_caret;
    uint32_t doc;
    char temp[FS_PATH_N], member[FS_PATH_N];
    int local, zip, remote, untitled;

    (void)argc;
    report = fopen("EDAPP.OUT", "w");
    if (!report) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("EDAPP.LOG");
    if (plat_init() != 0 || !finder_set_mode(640, 480)) return 1;
    prefs_load();
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) return 1;
    app_init();
    menus_init();
    ui = ui_get();
    ui->handlers.idle_tick = dismiss_alert;
    ui->handlers.idle_wake = wake_now;
    baseline = plat_block_direct_bytes();
    check(app_catalog_cached("EDITOR.APP", NULL, 0),
          "Text Editor is discovered at startup");
    check(app_launch_file("C:/APPS/EDITOR.APP") == 1,
          "direct bundle launch creates an untitled document");
    untitled = ui->active_win;
    check(untitled >= 0 && !source_is(untitled, "", &caret), "new window is untitled");
    loaded = plat_block_direct_bytes();
    fprintf(report, "Text Editor DPMI bytes: %llu\n", loaded - baseline);
    check(loaded > baseline, "first editor window loads the native image");
    if (untitled >= 0) {
        ui_close_window(untitled);
    }
    app_module_collect();
    check(plat_block_direct_bytes() == baseline,
          "closing the only untitled window unloads the editor");

    local = editor_open_path("C:/LOCAL.LOG");
    check(source_is(local, "C:/LOCAL.LOG", &caret),
          "LOG opens in Text Editor by association");
    loaded = plat_block_direct_bytes();
    check(editor_open_path("C:/LOCAL.LOG") == local
              && plat_block_direct_bytes() == loaded,
          "opening the same file raises its existing window");
    if (local >= 0) {
        type_key('a');
        type_key(GrKey_Return);
        menus_handle_command(CMD_SAVE);
        check(file_equals("LOCAL.LOG", "a\r\nlocal"),
              "Save publishes CRLF text from the module");
        check(fs_rename("C:/LOCAL.LOG", "RENAMED.LOG") == 0,
              "renamed open document on disk");
        editor_retarget_window(&ui->windows[local], "C:/LOCAL.LOG", "C:/RENAMED.LOG");
        check(source_is(local, "C:/RENAMED.LOG", &caret),
              "rename retargets the editor window");
        type_key('b');
        close_answer = 3;
        check(!ui_close_window(local) && prompts == 1,
              "cancel keeps a dirty window open");
        app_request_quit();
        check(!app_should_quit() && prompts == 2, "cancel vetoes Finder quit");
        setenv("FINDER_LAUNCH_DIR", "C:/", 1);
        app_run_shell();
        check(!app_run_pending() && prompts == 3 && !fs_exists("C:/RUN.REQ"),
              "cancel vetoes DOS Shell handoff");
        menus_handle_command(CMD_SAVE);
        check(file_equals("RENAMED.LOG", "a\r\nblocal"),
              "Save after rename writes the new path");
    }
    zip = editor_open_path("C:/TEXTS.ZIP/MEMBER.DOC");
    check(zip != local && source_is(zip, "C:/TEXTS.ZIP/MEMBER.DOC", &caret),
          "plain-text DOC opens from a ZIP");
    if (zip >= 0) {
        ui_window_raise(zip);
        type_key('z');
        menus_handle_command(CMD_SAVE);
        member[0] = '\0';
        check(fs_zip_extract_temp("C:/TEXTS.ZIP/MEMBER.DOC", member, sizeof(member))
                      == 0
                  && file_equals(member, "zzip"),
              "Save replaces the ZIP member");
        if (member[0]) {
            remove(member);
        }
        check(ui_close_window(zip), "saved ZIP document closes");
    }
    check(finder_open_app("C:/BINARY.DOC", "EDITOR.APP", 0) < 0,
          "binary Word document is rejected by Text Editor");

    finder_document_set_fetch(fetch_text);
    doc = finder_document_open_remote("@1:/REMOTE.LOG", "@1:/", "/REMOTE.LOG",
                                      "REMOTE.LOG", 6, 0);
    remote = app_open_bundle_document("EDITOR.APP", doc);
    temp[0] = '\0';
    check(remote >= 0 && remote != local && !source_is(remote, "", &caret)
              && finder_document_read_path(doc, temp, sizeof(temp)) == 0,
          "remote document opens as an editable copy using its snapshot");
    finder_document_release(doc);
    if (remote >= 0 && remote != local) {
        ui_window_raise(remote);
        type_key('r');
        save_to = "C:/SAVED.LOG";
        menus_handle_command(CMD_SAVE);
        check(source_is(remote, save_to, &caret) && file_equals("SAVED.LOG", "rremote"),
              "first remote save uses Save As and rebinds the window");
        check(temp[0] && !fs_exists(temp), "Save As releases the replaced snapshot");
        ui_close_window(remote);
    }
    saved_caret = 0;
    check(source_is(local, "C:/RENAMED.LOG", &saved_caret) && saved_caret > 0,
          "renamed document has a caret position to restore");
    check(session_save_enabled(1) == 0 && session_save_windows() == 0
              && session_save_run("C:/") == 0,
          "save regular session and DOS handoff snapshot");
    if (local >= 0) {
        ui_close_window(local);
    }
    app_module_collect();
    check(plat_block_direct_bytes() == baseline,
          "final close releases the Text Editor image");
    session_load();
    session_restore();
    check(source_is(ui->active_win, "C:/RENAMED.LOG", &caret),
          "regular session restores the renamed document after reload");
    if (ui->active_win >= 0) {
        ui_close_window(ui->active_win);
    }
    app_module_collect();
    session_load_run("C:/");
    session_restore();
    check(source_is(ui->active_win, "C:/RENAMED.LOG", &caret) && caret == saved_caret,
          "DOS handoff snapshot also restores the document caret");
    app_module_shutdown();
    editor_shutdown();
    check(plat_block_direct_bytes() == baseline,
          "shutdown unloads a restored editor window");
    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    plat_log_close();
    fprintf(report, "%d checks, %d failures\nRESULT %s\n", checks, failures,
            failures ? "FAIL" : "OK");
    fclose(report);
    return failures != 0;
}
