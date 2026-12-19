#include "fileui/fileui.h"
#include "host/document.h"
#include "shell/window.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include "../src/shell/app.c"

static UiState test_ui;
static int quit_answer, answers[4], nanswers, queried, saves, snapshots, fail_snapshot;
static int failure_answer, failure_prompts;
static int folder_closes, mixer_saves, sdk_allows_exit = 1;
static int dos, pending, reboot_request, boot_panels, ended_panels;

static int
close_folder(UiWindow *window)
{
    assert(window->in_use && window->kind == UI_WK_FOLDER);
    folder_closes++;
    return 1;
}

UiState *
ui_get(void)
{
    return &test_ui;
}
int
app_module_confirm_shutdown(void)
{
    int i;

    if (!sdk_allows_exit) return 0;
    for (i = 0; i < 2; i++) {
        if (!editor_confirm_close(&test_ui.windows[i])) return 0;
    }
    return 1;
}
int
ui_confirm(const char *msg, const char *a, const char *b)
{
    assert(strcmp(a, "Cancel") == 0);
    assert(strcmp(b, "Quit") == 0 || strcmp(b, "Reboot") == 0
           || strcmp(b, "Shut Down") == 0);
    if (strstr(msg, "Cannot save open windows")) {
        assert(snapshots > 0 && !app_should_quit());
        assert(test_ui.windows[0].in_use && test_ui.windows[1].in_use);
        failure_prompts++;
        return failure_answer;
    }
    return quit_answer;
}
int
plat_is_dos(void)
{
    return dos;
}

int
app_run_pending(void)
{
    return pending;
}

int
app_queue_power(int reboot)
{
    pending = 1;
    reboot_request = reboot;
    return 1;
}

void
boot_power_begin(int reboot)
{
    (void)reboot;
    boot_panels++;
}

void
boot_step(const char *status, int done, int total)
{
    (void)status;
    assert(done > 0 && done <= total);
}

void
boot_end(void)
{
    ended_panels++;
}

void
ui_frame(void)
{
}

int
ui_confirm3(const char *msg, const char *a, const char *b, const char *c)
{
    (void)msg;
    (void)a;
    (void)b;
    (void)c;
    assert(queried < nanswers);
    return answers[queried++];
}
void
ui_error(const char *message)
{
    (void)message;
    assert(0);
}
void
mixer_save_on_quit(void)
{
    mixer_saves++;
}
int finder_document_release(uint32_t doc);
int
finder_document_release(uint32_t doc)
{
    (void)doc;
    return 0;
}
int
finder_document_info(uint32_t doc, DfAppDocumentInfo *info)
{
    (void)doc;
    (void)info;
    return -1;
}
int
editor_write_path(EditorDoc *d, const char *path)
{
    saves++;
    strcpy(d->path, path);
    d->text.dirty = d->untitled = 0;
    return 1;
}
int
fileui_pick_save(char *out, int n, const char *name)
{
    (void)name;
    snprintf(out, (size_t)n, "C:/SAVED.TXT");
    return 1;
}
int
fs_exists(const char *path)
{
    (void)path;
    return 0;
}
int
fs_basename(const char *path, char *out, int n)
{
    (void)path;
    snprintf(out, (size_t)n, "SAVED.TXT");
    return 0;
}
void
app_refresh_folders(void)
{
}
void
ui_mark_dirty(void)
{
}
void
ui_window_destroy(int idx)
{
    assert(test_ui.windows[idx].model == NULL);
    test_ui.windows[idx].in_use = 0;
}
int
session_save_windows(void)
{
    EditorDoc *d;
    assert(test_ui.windows[0].in_use && test_ui.windows[1].in_use);
    d = (EditorDoc *)test_ui.windows[0].model;
    assert(d != NULL && strcmp(d->path, "C:/SAVED.TXT") == 0);
    assert(test_ui.windows[1].model != NULL);
    snapshots++;
    return fail_snapshot ? -1 : 0;
}
int
main(void)
{
    int i;
    EditorDoc *d;
    for (i = 0; i < 2; i++) {
        d = (EditorDoc *)calloc(1, sizeof(*d));
        assert(d);
        d->text.dirty = 1;
        d->untitled = i == 0;
        strcpy(d->title, "note");
        test_ui.windows[i].in_use = 1;
        test_ui.windows[i].kind = UI_WK_DOCUMENT;
        test_ui.windows[i].model = d;
    }
    test_ui.windows[2].in_use = 1;
    test_ui.windows[2].kind = UI_WK_FOLDER;
    test_ui.windows[2].close_query = close_folder;
    quit_answer = 1;
    app_request_quit();
    assert(!app_should_quit() && queried == 0 && snapshots == 0 && mixer_saves == 0);
    quit_answer = 2;
    sdk_allows_exit = 0;
    app_request_quit();
    assert(!app_should_quit() && queried == 0 && snapshots == 0 && mixer_saves == 0);
    sdk_allows_exit = 1;
    answers[0] = 1;
    answers[1] = 3;
    nanswers = 2;
    app_request_quit();
    assert(!app_should_quit() && queried == 2 && snapshots == 0 && mixer_saves == 0);
    assert(test_ui.windows[0].in_use && test_ui.windows[0].model);
    queried = 0;
    answers[0] = 2;
    answers[1] = 1;
    fail_snapshot = 1;
    failure_answer = 1;
    app_request_quit();
    assert(!app_should_quit() && saves == 1 && snapshots == 1 && failure_prompts == 1);
    assert(mixer_saves == 0);
    assert(test_ui.windows[0].in_use && test_ui.windows[1].in_use);
    assert(test_ui.windows[2].in_use && folder_closes == 0);
    queried = 0;
    nanswers = 1;
    answers[0] = 1;
    failure_answer = 2;
    app_request_quit();
    assert(app_should_quit() && saves == 1 && snapshots == 2 && queried == 1);
    assert(mixer_saves == 1);
    assert(failure_prompts == 2);
    assert(test_ui.windows[0].in_use && test_ui.windows[1].in_use);
    assert(!test_ui.windows[2].in_use && folder_closes == 1);
    g_quit = 0;
    for (i = 0; i < 2; i++) {
        editor_dispose(&test_ui.windows[i]);
        d = (EditorDoc *)calloc(1, sizeof(*d));
        assert(d);
        strcpy(d->path, "C:/SAVED.TXT");
        test_ui.windows[i].in_use = 1;
        test_ui.windows[i].model = d;
    }
    fail_snapshot = 0;
    app_request_quit();
    assert(app_should_quit() && snapshots == 3 && failure_prompts == 2
           && mixer_saves == 2);
    assert(test_ui.windows[0].in_use && test_ui.windows[1].in_use);

    g_quit = 0;
    app_request_power(0);
    assert(!pending && snapshots == 3 && boot_panels == 0);
    dos = 1;
    quit_answer = 1;
    app_request_power(1);
    assert(!pending && snapshots == 3 && boot_panels == 0);
    quit_answer = 2;
    sdk_allows_exit = 0;
    app_request_power(0);
    assert(!pending && snapshots == 3 && boot_panels == 0);
    sdk_allows_exit = 1;
    fail_snapshot = 1;
    failure_answer = 1;
    app_request_power(0);
    assert(!pending && snapshots == 4 && boot_panels == 1 && ended_panels == 1);
    fail_snapshot = 0;
    app_request_power(1);
    assert(pending && reboot_request && snapshots == 5 && boot_panels == 2);
    app_request_power(0);
    assert(reboot_request && snapshots == 5);
    for (i = 0; i < 2; i++) {
        editor_dispose(&test_ui.windows[i]);
    }
    puts("session_quit_test ok");
    return 0;
}
