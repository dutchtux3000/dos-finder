#include "app/desktop_model.h"
#include "fileui/fileui.h"
#include "app/window.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "app/selection.h"
#include "app/file_clipboard.h"
#include "app/menus.h"
#include "app/operation_ui.h"
#include "sound/sound.h"
#include "cd/cdplay.h"
#include "editor/editor.h"
#include "picture/picture.h"
#include "platform/plat.h"

/* Link the actual application modules and filesystem. Only UI interaction
 * and unrelated viewer notifications are replaced; no graphics mode opens. */
static UiState state;
static int cancel_io, confirm_answer = 2, refreshes, destroyed, retargets;
static int errors, alerts, prompt_cancel, eject_calls;
static int expect_overwrite;
static int pick_allow, pick_calls, pick_cancel, menu_invals, lock_reads;
static char pick_path[FS_PATH_N];
static char pick_next[FS_PATH_N];
static char pick_zip[FS_PATH_N];
static char pick_zip_next[FS_PATH_N];
static char pick_pass[16];

int __wrap_plat_eject(int letter);
int __real_plat_eject(int letter);
int
__wrap_plat_eject(int letter)
{
    eject_calls++;
    return __real_plat_eject(letter);
}
static char prompt_name[FS_NAME_N];
static char last_message[UI_MSG_N];
static unsigned long progress_n_total;

UiState *ui_get(void) { return &state; }
void ui_mark_dirty(void) { }
void ui_invalidate(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void ui_invalidate_icon_at(int x, int y) { (void)x; (void)y; }
void app_inval_folder_entry(FolderView *v, int i) { assert(i >= 0 && i < v->n); }
void ui_error(const char *s) { errors++; snprintf(last_message, sizeof(last_message), "%s", s); }
void ui_alert(const char *s) { alerts++; snprintf(last_message, sizeof(last_message), "%s", s); }
int ui_confirm(const char *s, const char *a, const char *b)
{
    (void)s;
    if (expect_overwrite) {
        assert(strcmp(a, "No") == 0 && strcmp(b, "Yes") == 0);
    }
    return confirm_answer;
}
int ui_confirm3(const char *s, const char *a, const char *b, const char *c)
{ (void)s; (void)a; (void)b; (void)c; return 1; }
int fileui_pick_folder(char *out, int n)
{
    const char *use;

    pick_calls++;
    assert(pick_allow);
    if (pick_cancel) {
        return 0;
    }
    use = pick_calls > 1 ? pick_next : pick_path;
    if (use[0] == '\0') {
        return 0;
    }
    assert((int)strlen(use) < n);
    snprintf(out, (size_t)n, "%s", use);
    return 1;
}
int
fileui_compress_is_open(void)
{
    return 0;
}

int
fileui_compress_show(const char *defpath, FileuiCompressFn fn, void *ctx)
{
    char path[FS_PATH_N];
    char pass[16];
    const char *use;

    (void)defpath;
    pick_calls++;
    assert(pick_allow);
    assert(fn != NULL);
    pass[0] = '\0';
    if (!pick_cancel && pick_pass[0] != '\0') {
        assert((int)strlen(pick_pass) < (int)sizeof(pass));
        snprintf(pass, sizeof(pass), "%s", pick_pass);
    }
    if (pick_cancel) {
        return 1;
    }
    use = pick_calls > 1 ? pick_zip_next : pick_zip;
    if (use[0] == '\0') {
        return 1;
    }
    assert((int)strlen(use) < (int)sizeof(path));
    snprintf(path, sizeof(path), "%s", use);
    fn(ctx, path, pass);
    memset(pass, 0, sizeof(pass));
    return 1;
}
int app_path_is_locked(const char *path)
{
    if (!lock_reads || path == NULL) {
        return 0;
    }
    return strcmp(path, "C:/SRC") == 0 || strcmp(path, "C:/LOCKED") == 0;
}
void ui_menu_invalidate_open(void) { menu_invals++; }
int app_zip_prepare(const char *path)
{
    int encrypted;
    assert(fs_zip_probe(path, &encrypted) == 0 && !encrypted);
    return 0;
}
int app_run_program(const char *path) { (void)path; return -1; }
int app_search_front_is(void) { return 0; }
void app_search_open_selection(void) { }
int app_search_can_locate(void) { return 0; }
void app_search_get_info(void) { }
int ui_confirm4(const char *s, const char *a, const char *b, const char *c, const char *d)
{
    (void)s;
    if (expect_overwrite) {
        assert(strcmp(a, "No") == 0 && strcmp(d, "Yes") == 0);
        assert(strcmp(b, "No to all") == 0 && strcmp(c, "Yes to all") == 0);
    }
    return confirm_answer;
}
int fileui_prompt_name(const char *s, const char *ok, const char *def,
                   char *out, int n, const char *dir)
{
    (void)s; (void)ok; (void)def; (void)dir;
    snprintf(out, (size_t)n, "%s", prompt_name);
    return 1;
}
int fileui_prompt_volume(const char *def, char *out, int n)
{
    (void)def;
    assert(n >= 12);
    if (prompt_cancel) return 0;
    snprintf(out, (size_t)n, "%s", prompt_name);
    return 1;
}
void app_info_refresh_volume(int letter) { assert(letter >= 'A' && letter <= 'Z'); }
void fileui_progress_discover(const char *title, const char *path, unsigned long files, unsigned long dirs)
{ (void)title; (void)path; (void)files; (void)dirs; }
void fileui_progress_begin(const char *title, unsigned long total) { (void)title; (void)total; }
void fileui_progress_update(const char *src, const char *dest, unsigned long done,
                        unsigned long total, unsigned long n_done, unsigned long n_total)
{
    (void)src; (void)dest; (void)done; (void)total; (void)n_done;
    progress_n_total = n_total;
}
void ui_progress_end(void) { }
int ui_progress_cancelled(void) { return cancel_io; }
void ui_cursor_begin_io(unsigned long n) { (void)n; }
void ui_cursor_end_io(void) { }
void ui_cursor_begin_wait(void) { }
void ui_cursor_end_wait(void) { }
static int sound_pauses, sound_resumes, cd_pauses, cd_resumes, cd_drive;
void sound_pause(void) { sound_pauses++; }
void sound_resume(void) { sound_resumes++; }
void cdplay_pause(void) { cd_pauses++; }
void cdplay_resume(void) { cd_resumes++; }
int cdplay_drive(void) { return cd_drive; }
int cdplay_drive_selected(void) { return -1; }
int cdplay_track_selected(void) { return -1; }
void app_folder_click_release(int moved) { (void)moved; }
void ui_window_destroy(int i)
{
    assert(state.windows[i].model == NULL);
    state.windows[i].in_use = 0;
    destroyed++;
}
void app_folder_title(const char *path, char *out, int n) { fs_basename(path, out, n); }
void picture_retarget(const char *oldp, const char *newp)
{ assert(oldp[0] && newp[0]); retargets++; }
void ui_window_content_rect(const UiWindow *w, int *x, int *y, int *width, int *height)
{ *x = w->x; *y = w->y; *width = w->w; *height = w->h; }
int ui_window_at(int x, int y)
{
    int i;
    for (i = UI_MAX_WINDOWS - 1; i >= 0; i--) {
        if (state.windows[i].in_use && ui_in_rect(x, y, state.windows[i].x,
            state.windows[i].y, state.windows[i].w, state.windows[i].h)) return i;
    }
    return -1;
}
void
app_refresh_folders(void)
{
    int i;
    refreshes++;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (state.windows[i].in_use && state.windows[i].kind == UI_WK_FOLDER
            && state.windows[i].model) folder_state_reload((FolderView *)state.windows[i].model);
    }
}

static int
close_folder(UiWindow *w)
{
    folder_state_release((FolderView *)w->model);
    w->model = NULL;
    return 1;
}

static FolderView *
open_folder(int slot, const char *path, int x)
{
    UiWindow *w;
    FolderView *v;

    v = folder_state_acquire(path);
    assert(v != NULL && v->data->load_err == 0);
    w = &state.windows[slot];
    memset(w, 0, sizeof(*w));
    w->in_use = 1; w->kind = UI_WK_FOLDER; w->model = v;
    w->x = x; w->y = 100; w->w = 200; w->h = 200;
    w->close_query = close_folder;
    return v;
}

static void
select_file(FolderView *v, const char *name)
{
    int i;
    folder_state_clear_sel(v);
    for (i = 0; i < v->n; i++) {
        if (strcmp(v->ents[i].file->label, name) == 0) {
            folder_state_click_sel(v, i, 0, 0);
            return;
        }
    }
    assert(0);
}

static void
write_file(const char *logical)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    assert(plat_host_path(logical, host, sizeof(host)) == 0);
    fp = fopen(host, "wb"); assert(fp != NULL);
    assert(fputs("test\r\n", fp) >= 0);
    assert(fclose(fp) == 0);
}

static void
test_selection(FolderView *src)
{
    char *paths[4];
    int volumes;

    state.active_win = 0;
    select_file(src, "A.TXT");
    state.ndesk = 3;
    strcpy(app_desktop_item(0)->path, "C:/DESKTOP/OTHER.TXT");
    state.desk[0].selected = 1;
    app_desktop_item(1)->volume = 1; state.desk[1].selected = 1;
    app_desktop_item(2)->is_trash = 1; state.desk[2].selected = 1;
    assert(app_selection_collect(paths, 4) == 1 && strstr(paths[0], "OTHER.TXT"));
    state.tracking = UI_TRACK_DRAG_ICON; state.drag_from = 0;
    assert(app_selection_collect(paths, 4) == 1 && strcmp(paths[0], "C:/SRC/A.TXT") == 0);
    state.drag_from = -1;
    assert(app_selection_collect(paths, 4) == 1 && strstr(paths[0], "OTHER.TXT"));
    state.tracking = UI_TRACK_NONE;
    state.active_win = -1;
    assert(app_selection_front_folder() == NULL && app_selection_desktop_front());
    assert(app_selection_copyable(&volumes) == 1 && volumes == 1);
    assert(app_selection_collect(paths, 0) == 0);
    app_deselect_desktop();
    assert(app_selection_collect(paths, 4) == 0);
    state.active_win = 0;
    assert(app_selection_front_folder() == src);
}

static void
test_clipboard(FolderView *src)
{
    char duplicate[FS_NAME_N], path[FS_PATH_N];

    state.active_win = 0;
    select_file(src, "A.TXT");
    assert(!app_file_can_paste());
    app_file_copy();
    assert(app_file_can_paste());
    state.nmenus = 1;
    strcpy(state.menus[0].title, "Edit");
    state.menus[0].nitems = 1;
    state.menus[0].items[0].command = CMD_PASTE;
    app_sync_menus();
    assert(!state.menus[0].items[0].disabled);
    state.active_win = 2; state.windows[2].in_use = 1; state.windows[2].kind = UI_WK_DOCUMENT;
    app_sync_menus();
    assert(!app_file_can_paste() && state.menus[0].items[0].disabled);
    state.windows[2].in_use = 0; state.active_win = 0;
    assert(fs_duplicate_candidate("C:/SRC", "A.TXT", 1, duplicate, sizeof(duplicate)) == 0);
    assert(fs_join(path, sizeof(path), "C:/SRC", duplicate) == 0);
    app_file_paste();
    assert(fs_exists(path) && fs_exists("C:/SRC/A.TXT"));
    state.active_win = 1;
    app_file_paste();
    assert(fs_exists("C:/DEST/A.TXT"));
    state.active_win = 0;
    select_file(src, "B.TXT");
    app_file_cut();
    state.active_win = 1; cancel_io = 1;
    app_file_paste();
    assert(app_file_can_paste() && fs_exists("C:/SRC/B.TXT") && !fs_exists("C:/DEST/B.TXT"));
    assert(strstr(last_message, "cancelled") != NULL);
    cancel_io = 0;
    app_file_paste();
    assert(!app_file_can_paste() && !fs_exists("C:/SRC/B.TXT") && fs_exists("C:/DEST/B.TXT"));
}

static void
test_rename_delete(FolderView *src)
{
    EditorDoc document;
    FolderView *child;
    int before;

    memset(&document, 0, sizeof(document));
    strcpy(document.path, "C:/SRC/A.TXT"); document.text.dirty = 1;
    state.windows[2].in_use = 1; state.windows[2].kind = UI_WK_DOCUMENT;
    state.windows[2].model = &document;
    state.active_win = 0; select_file(src, "A.TXT");
    strcpy(prompt_name, "Renamed.TXT");
    app_rename_sel();
    assert(!fs_exists("C:/SRC/A.TXT") && fs_exists("C:/SRC/Renamed.TXT"));
    assert(strcmp(document.path, "C:/SRC/Renamed.TXT") == 0 && retargets == 1);
    assert(strcmp(state.windows[2].title, "*Renamed.TXT") == 0);
    state.windows[2].in_use = 0; state.windows[2].model = NULL;
    write_file("C:/SRC/CHILD/INSIDE.TXT");
    child = open_folder(3, "C:/SRC/CHILD", 700);
    assert(child != NULL);
    select_file(src, "CHILD");
    before = destroyed; confirm_answer = 1;
    app_delete_sel();
    assert(fs_is_dir("C:/SRC/CHILD") && fs_exists("C:/SRC/CHILD/INSIDE.TXT")
           && !fs_is_dir("C:/TRASH") && destroyed == before);
    confirm_answer = 2;
    app_delete_sel();
    assert(!fs_is_dir("C:/SRC/CHILD") && fs_exists("C:/TRASH/CHILD/INSIDE.TXT")
           && destroyed == before + 1 && !state.windows[3].in_use);
    {
        char *gone[1];
        char host[PLAT_PATH_N];
        gone[0] = "C:/TRASH/CHILD";
        assert(fs_delete(gone, 1, NULL) == 0);
        assert(plat_host_path("C:/TRASH/TRASH.MAP", host, sizeof(host)) == 0);
        unlink(host);
        assert(plat_host_path("C:/TRASH/TRASH.TMP", host, sizeof(host)) == 0);
        unlink(host);
        assert(plat_host_path("C:/TRASH", host, sizeof(host)) == 0 && rmdir(host) == 0);
    }
    write_file("C:/SRC/GONE.TXT");
    app_refresh_folders();
    select_file(src, "GONE.TXT");
    confirm_answer = 1;
    app_delete_now();
    assert(fs_exists("C:/SRC/GONE.TXT") && !fs_is_dir("C:/TRASH"));
    confirm_answer = 2;
    app_delete_now();
    assert(!fs_exists("C:/SRC/GONE.TXT") && !fs_is_dir("C:/TRASH"));
    assert(fs_mkdir("C:/SRC", "BOX") == 0);
    write_file("C:/SRC/BOX/IN.TXT");
    app_refresh_folders();
    select_file(src, "BOX");
    app_delete_now();
    assert(!fs_is_dir("C:/SRC/BOX") && !fs_is_dir("C:/TRASH"));
}

static void
test_drag(FolderView *src)
{
    state.active_win = 0;
    select_file(src, "Renamed.TXT");
    state.tracking = UI_TRACK_DRAG_ICON; state.drag_from = 0;
    state.track_wx = 10; state.track_wy = 10; state.drag_moved = 0;
    app_drag_drop(450, 150, 1);
    assert(fs_exists("C:/SRC/Renamed.TXT") && fs_exists("C:/DEST/Renamed.TXT"));
    assert(state.tracking == UI_TRACK_NONE && state.drag_from == -2);
    select_file(src, "Renamed.TXT");
    state.tracking = UI_TRACK_DRAG_ICON; state.drag_from = 0;
    state.drag_moved = 0;
    app_drag_drop(450, 150, 0);
    assert(!fs_exists("C:/SRC/Renamed.TXT") && fs_exists("C:/DEST/Renamed.TXT"));
}

static void
test_archives(FolderView *src)
{
    FsHooks hooks;

    write_file("C:/SRC/ZIPME.TXT");
    app_refresh_folders();
    state.active_win = 0;
    select_file(src, "ZIPME.TXT");
    app_compress_sel();
    assert(fs_exists("C:/SRC/ZIPME.ZIP") && fs_exists("C:/SRC/ZIPME.TXT"));
    select_file(src, "ZIPME.ZIP");
    assert(app_selection_has_zip());
    app_extract_zips();
    assert(fs_exists("C:/SRC/ZIPME/ZIPME.TXT"));
    hooks = app_operation_hooks();
    expect_overwrite = 1;
    confirm_answer = 3;
    assert(hooks.overwrite(hooks.ctx, "C:/EXISTING.TXT", 1) == FS_OW_YES_ALL);
    confirm_answer = 4;
    assert(hooks.overwrite(hooks.ctx, "C:/EXISTING.TXT", 1) == FS_OW_NO_ALL);
    confirm_answer = 1;
    assert(hooks.overwrite(hooks.ctx, "C:/EXISTING.TXT", 0) == FS_OW_CANCEL);
    assert(hooks.overwrite(hooks.ctx, "C:/EXISTING.TXT", 1) == FS_OW_CANCEL);
    confirm_answer = 2;
    assert(hooks.overwrite(hooks.ctx, "C:/EXISTING.TXT", 0) == FS_OW_REPLACE);
    assert(hooks.overwrite(hooks.ctx, "C:/EXISTING.TXT", 1) == FS_OW_REPLACE);
    expect_overwrite = 0;
    confirm_answer = 1;
    assert(!app_operation_rename_names(NULL));
    confirm_answer = 2;
    assert(app_operation_rename_names(NULL));
    assert(pick_calls == 0);
}

static void
test_shift_archive(FolderView *src)
{
    int before, calls, enc;

    memset(state.menus, 0, sizeof(state.menus));
    state.nmenus = 1;
    state.menu_open = -1;
    strcpy(state.menus[0].title, "File");
    state.menus[0].nitems = 2;
    state.menus[0].items[0].command = CMD_EXTRACT;
    strcpy(state.menus[0].items[0].label, "Extract");
    state.menus[0].items[1].command = CMD_COMPRESS;
    strcpy(state.menus[0].items[1].label, "Compress");
    state.kb_shift = 0;
    before = menu_invals;
    app_sync_menus();
    assert(menu_invals == before);
    assert(strcmp(state.menus[0].items[0].label, "Extract") == 0);
    assert(strcmp(state.menus[0].items[1].label, "Compress") == 0);
    state.kb_shift = 1;
    app_sync_menus();
    assert(menu_invals == before + 2);
    assert(strcmp(state.menus[0].items[0].label, "Extract to") == 0);
    assert(strcmp(state.menus[0].items[1].label, "Compress to") == 0);
    state.kb_shift = 0;
    app_sync_menus();
    assert(strcmp(state.menus[0].items[0].label, "Extract") == 0);
    assert(strcmp(state.menus[0].items[1].label, "Compress") == 0);

    state.active_win = 0;
    write_file("C:/SRC/SHIFTME.TXT");
    app_refresh_folders();
    select_file(src, "SHIFTME.TXT");
    pick_allow = 1;
    pick_cancel = 1;
    pick_calls = 0;
    state.kb_shift = 1;
    app_compress_sel();
    assert(pick_calls == 1 && !fs_exists("C:/SRC/SHIFTME.ZIP")
           && !fs_exists("C:/DEST/SHIFTME.ZIP"));
    pick_cancel = 0;
    strcpy(pick_zip, "C:/DEST/SHIFTME.ZIP");
    pick_zip_next[0] = '\0';
    pick_pass[0] = '\0';
    pick_calls = 0;
    app_compress_sel();
    assert(pick_calls == 1 && fs_exists("C:/DEST/SHIFTME.ZIP")
           && !fs_exists("C:/SRC/SHIFTME.ZIP") && fs_exists("C:/SRC/SHIFTME.TXT"));
    enc = 1;
    assert(fs_zip_probe("C:/DEST/SHIFTME.ZIP", &enc) == 0 && enc == 0);

    write_file("C:/SRC/PACK.TXT");
    app_refresh_folders();
    select_file(src, "PACK.TXT");
    state.kb_shift = 0;
    pick_allow = 0;
    calls = pick_calls;
    app_compress_sel();
    assert(pick_calls == calls && fs_exists("C:/SRC/PACK.ZIP"));
    select_file(src, "PACK.ZIP");
    pick_allow = 1;
    pick_calls = 0;
    state.kb_shift = 1;
    strcpy(pick_path, "C:/DEST");
    app_extract_zips();
    assert(pick_calls == 1 && fs_exists("C:/DEST/PACK/PACK.TXT")
           && !fs_exists("C:/SRC/PACK/PACK.TXT"));

    state.kb_shift = 0;
    lock_reads = 1;
    write_file("C:/SRC/AGAIN.TXT");
    app_refresh_folders();
    select_file(src, "AGAIN.TXT");
    strcpy(pick_zip, "C:/LOCKED/AGAIN.ZIP");
    strcpy(pick_zip_next, "C:/DEST/AGAIN.ZIP");
    pick_pass[0] = '\0';
    pick_calls = 0;
    app_compress_sel();
    assert(pick_calls == 2 && fs_exists("C:/DEST/AGAIN.ZIP")
           && !fs_exists("C:/SRC/AGAIN.ZIP"));

    write_file("C:/SRC/SECRET.TXT");
    app_refresh_folders();
    select_file(src, "SECRET.TXT");
    strcpy(pick_zip, "C:/DEST/SECRET.ZIP");
    pick_zip_next[0] = '\0';
    strcpy(pick_pass, "secret");
    state.kb_shift = 1;
    lock_reads = 0;
    pick_calls = 0;
    pick_cancel = 0;
    app_compress_sel();
    assert(pick_calls == 1 && fs_exists("C:/DEST/SECRET.ZIP"));
    enc = 0;
    assert(fs_zip_probe("C:/DEST/SECRET.ZIP", &enc) == 0 && enc == 1);
    assert(fs_zip_password_ok("C:/DEST/SECRET.ZIP", "secret"));
    assert(!fs_zip_password_ok("C:/DEST/SECRET.ZIP", "wrong"));
    assert(!fs_zip_have_password("C:/DEST/SECRET.ZIP"));
    pick_pass[0] = '\0';
    pick_allow = 0;
    lock_reads = 0;
    state.kb_shift = 0;
    pick_cancel = 0;
}

static void
reset_holds(void)
{
    sound_pauses = 0;
    sound_resumes = 0;
    cd_pauses = 0;
    cd_resumes = 0;
}

static void
test_sound_hold(void)
{
    FsHooks h;
    char *src[1];
    char *name[1];
    char *del[1];
    int saved;

    confirm_answer = 2;
    write_file("C:/SRC/HOLD.TXT");
    src[0] = "C:/SRC/HOLD.TXT";
    name[0] = "HOLD.TXT";
    h = app_operation_hooks();
    reset_holds();
    assert(fs_copy_as(src, 1, "C:/SRC", name, 0, &h) == FS_ERR_SELF);
    assert(sound_pauses == 0 && sound_resumes == 0);
    assert(cd_pauses == 0 && cd_resumes == 0);

    saved = cancel_io;
    cancel_io = 1;
    reset_holds();
    h = app_operation_hooks();
    assert(fs_copy(src, 1, "C:/DEST", 0, &h) == FS_ERR_CANCEL);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);
    assert(!fs_exists("C:/DEST/HOLD.TXT"));
    cancel_io = saved;

    reset_holds();
    h = app_operation_hooks();
    assert(fs_copy(src, 1, "C:/DEST", 0, &h) == 0);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);
    assert(fs_exists("C:/DEST/HOLD.TXT"));

    reset_holds();
    h = app_operation_hooks();
    assert(fs_copy(src, 1, "C:/DEST", 1, &h) == 0);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);
    assert(!fs_exists("C:/SRC/HOLD.TXT") && fs_exists("C:/DEST/HOLD.TXT"));

    reset_holds();
    h = app_operation_hooks();
    del[0] = "C:/DEST/HOLD.TXT";
    assert(fs_delete(del, 1, &h) == 0);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);

    write_file("C:/SRC/HOLD.TXT");
    reset_holds();
    h = app_operation_hooks();
    src[0] = "C:/SRC/HOLD.TXT";
    assert(fs_zip_compress_at(src, 1, "C:/SRC/HOLD.ZIP", 1, &h) == 0);
    assert(sound_pauses == 0 && sound_resumes == 0);
    assert(cd_pauses == 0 && cd_resumes == 0);
    assert(fs_exists("C:/SRC/HOLD.ZIP") && fs_exists("C:/SRC/HOLD.TXT"));

    reset_holds();
    h = app_operation_hooks();
    assert(fs_zip_extract("C:/SRC/HOLD.ZIP", "C:/SRC", &h) == 0);
    assert(sound_pauses == 0 && sound_resumes == 0);
    assert(cd_pauses == 0 && cd_resumes == 0);
    assert(fs_exists("C:/SRC/HOLD/HOLD.TXT"));

    /* A playing disc stays up through a copy that does not read it.
     * The file player still pauses. */
    cd_drive = 'E';
    reset_holds();
    h = app_operation_hooks();
    h.discover(h.ctx, "Copy", NULL, 0, 0);
    h.discover(h.ctx, "Copy", "C:/SRC/HOLD.TXT", 1, 0);
    h.begin(h.ctx, "Copy", 1);
    h.end(h.ctx);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);

    reset_holds();
    h = app_operation_hooks();
    h.discover(h.ctx, "Copy", "E:/SONG.TXT", 1, 0);
    h.end(h.ctx);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 1 && cd_resumes == 1);

    reset_holds();
    h = app_operation_hooks();
    h.discover(h.ctx, "Copy", NULL, 0, 0);
    h.discover(h.ctx, "Copy", "C:/SRC/HOLD.TXT", 1, 0);
    h.discover(h.ctx, "Copy", "E:/SONG.TXT", 2, 0);
    h.begin(h.ctx, "Copy", 2);
    h.end(h.ctx);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 1 && cd_resumes == 1);

    /* A paused disc reports no playing drive and is left paused. */
    cd_drive = 0;
    reset_holds();
    h = app_operation_hooks();
    h.discover(h.ctx, "Copy", "E:/SONG.TXT", 1, 0);
    h.begin(h.ctx, "Copy", 1);
    h.end(h.ctx);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);

    cd_drive = 'E';
    reset_holds();
    h = app_operation_hooks();
    h.discover(h.ctx, "Move", "E:/SONG.TXT", 1, 0);
    h.end(h.ctx);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);

    reset_holds();
    h = app_operation_hooks();
    h.discover(h.ctx, "Delete", "E:/SONG.TXT", 1, 0);
    h.end(h.ctx);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);
    cd_drive = 0;
}

static void
test_eject(void)
{
    int before, old_errors, old_ejects;

    state.nmenus = 1;
    strcpy(state.menus[0].title, "Special");
    state.menus[0].nitems = 1;
    state.menus[0].items[0].command = CMD_EJECT;
    app_sync_menus();
    assert(state.menus[0].items[0].disabled);
    state.desk[0].selected = 0;
    app_sync_menus();
    assert(state.menus[0].items[0].disabled);
    state.desk[0].selected = 1;
    app_desktop_item(0)->volume = 0;
    app_sync_menus();
    assert(state.menus[0].items[0].disabled);
    app_desktop_item(0)->volume = 'A';
    app_sync_menus();
    assert(state.menus[0].items[0].disabled);
    app_desktop_item(0)->volume = 'D';
    app_sync_menus();
    assert(!state.menus[0].items[0].disabled);
    state.active_win = 0;
    app_sync_menus();
    assert(state.menus[0].items[0].disabled);
    assert(app_selection_cdrom() == 0);
    app_eject_sel();
    state.active_win = -1;
    state.desk[1].selected = 1;
    app_sync_menus();
    assert(state.menus[0].items[0].disabled);
    state.desk[1].selected = 0;
    old_errors = errors;
    old_ejects = eject_calls;
    cd_drive = 'D';
    app_sync_menus();
    assert(!state.menus[0].items[0].disabled);
    app_eject_sel();
    assert(errors == old_errors + 1 && eject_calls == old_ejects);
    assert(strcmp(last_message, "Stop CD playback before ejecting this drive.") == 0);
    assert(cd_drive == 'D' && state.desk[0].selected);
    errors = old_errors;
    cd_drive = 'E';
    app_eject_sel();
    assert(errors == old_errors && eject_calls == old_ejects + 1);
    cd_drive = 0;
    before = refreshes;
    app_eject_sel();
    app_eject_sel();
    assert(errors == old_errors && eject_calls == old_ejects + 3);
    assert(refreshes == before && state.desk[0].selected);
    assert(app_desktop_item(0)->volume == 'D' && fs_volume_letter('D') != NULL);
    fs_refresh_volumes();
    assert(fs_volume_letter('D') != NULL);
    app_desktop_item(0)->volume = 'C';
}

static void
test_volume_rename(void)
{
    char label[12], saved[12], path[PLAT_PATH_N], line[256];
    FILE *log;
    int saw_result, saw_failure, saw_time;
    const Volume *v;
    int before;

    plat_log_open("rename.log");
    state.active_win = -1;
    memset(state.desk, 0, sizeof(state.desk));
    app_desktop_clear();
    state.ndesk = 2;
    app_desktop_item(0)->volume = 'C';
    state.desk[0].selected = 1;
    strcpy(app_desktop_item(0)->path, "C:/");
    strcpy(app_desktop_item(1)->path, "C:/OTHER");
    v = fs_volume_letter('C');
    strcpy(saved, v->label);
    strcpy(prompt_name, "my disk 123");
    prompt_cancel = 1;
    app_rename_sel();
    assert(strcmp(v->label, saved) == 0);
    prompt_cancel = 0;
    app_rename_sel();
    assert(strcmp(v->label, "MY DISK 123") == 0);
    assert(plat_volume_label('C', label, sizeof(label)) == 0);
    assert(strcmp(label, "MY DISK 123") == 0);
    assert(strcmp(app_desktop_item(0)->path, "C:/") == 0 && state.desk[0].selected);
    before = alerts;
    state.desk[1].selected = 1;
    app_rename_sel();
    assert(alerts == before + 1);
    alerts = before;
    state.desk[1].selected = 0;
    strcpy(prompt_name, "bad/name");
    before = errors;
    app_rename_sel();
    assert(errors == before + 1 && strcmp(v->label, "MY DISK 123") == 0);
    errors = before;
    assert(!fs_valid_volume_label("") && !fs_valid_volume_label("123456789012"));
    assert(!fs_valid_volume_label(" BAD") && !fs_valid_volume_label("BAD "));
    assert(!fs_valid_volume_label("BAD.NAME") && fs_valid_volume_label("GOOD LABEL"));
    assert(fs_volume_rename('Z', "ABSENT") != 0);
    snprintf(path, sizeof(path), "%s/A", plat_sandbox());
    assert(mkdir(path, 0700) == 0);
    snprintf(path, sizeof(path), "%s/D", plat_sandbox());
    assert(mkdir(path, 0700) == 0);
    snprintf(path, sizeof(path), "%s/D.CD", plat_sandbox());
    { FILE *fp = fopen(path, "wb"); assert(fp != NULL && fclose(fp) == 0); }
    fs_refresh_volumes();
    test_eject();
    assert(fs_volume_rename('D', "READONLY") != 0);
    assert(fs_volume_rename('A', "floppy one") == 0);
    assert(plat_media_label('A', label, sizeof(label)) == 0);
    assert(strcmp(label, "FLOPPY ONE") == 0);
    fs_refresh_volumes();
    assert(strcmp(fs_volume_letter('A')->label, "FLOPPY ONE") == 0);
    snprintf(path, sizeof(path), "%s/A.VOL", plat_sandbox()); assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/A", plat_sandbox()); assert(rmdir(path) == 0);
    assert(fs_volume_rename('A', "FAILURE") != 0);
    assert(strcmp(fs_volume_letter('A')->label, "FLOPPY ONE") == 0);
    plat_log_close();
    assert(plat_host_path("C:/rename.log", path, sizeof(path)) == 0);
    log = fopen(path, "rb"); assert(log != NULL);
    saw_result = saw_failure = saw_time = 0;
    while (fgets(line, sizeof(line), log) != NULL) {
        if (strstr(line, "volume rename C: error 0 (ok)")) saw_result = 1;
        if (strstr(line, "volume rename A: error 2")) saw_failure = 1;
        if (strstr(line, "volume rename") && strstr(line, " ms)")) saw_time = 1;
    }
    assert(fclose(log) == 0 && saw_result && saw_failure && saw_time);
    assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/D.CD", plat_sandbox()); assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/D", plat_sandbox()); assert(rmdir(path) == 0);
    state.desk[0].selected = 0;
    state.active_win = 0;
}

static void
test_trash(FolderView *src)
{
    FolderView *trash;
    int before_alerts, before_errors, i;

    for (i = 0; i < state.ndesk; i++) {
        state.desk[i].selected = 0;
    }
    state.tracking = UI_TRACK_NONE;
    state.drag_from = -2;
    state.active_win = 0;
    expect_overwrite = 0;
    memset(state.menus, 0, sizeof(state.menus));
    state.nmenus = 2;
    strcpy(state.menus[0].title, "File");
    state.menus[0].nitems = 1;
    state.menus[0].items[0].command = CMD_PUT_AWAY;
    strcpy(state.menus[1].title, "Special");
    state.menus[1].nitems = 1;
    state.menus[1].items[0].command = CMD_EMPTY_TRASH;

    app_refresh_folders();
    select_file(src, "ZIPME.TXT");
    app_sync_menus();
    assert(state.menus[0].items[0].disabled);
    assert(state.menus[1].items[0].disabled);

    write_file("C:/SRC/TRASHME.TXT");
    app_refresh_folders();
    select_file(src, "TRASHME.TXT");
    before_alerts = alerts;
    before_errors = errors;
    confirm_answer = 1;
    app_trash_sel();
    assert(fs_exists("C:/SRC/TRASHME.TXT") && !fs_is_dir("C:/TRASH")
           && !fs_exists("C:/TRASH/TRASHME.TXT"));
    assert(alerts == before_alerts && errors == before_errors);
    confirm_answer = 2;
    app_trash_sel();
    assert(!fs_exists("C:/SRC/TRASHME.TXT") && fs_exists("C:/TRASH/TRASHME.TXT"));
    assert(alerts == before_alerts && errors == before_errors);
    app_sync_menus();
    assert(state.menus[0].items[0].disabled);
    assert(!state.menus[1].items[0].disabled);

    trash = open_folder(4, "C:/TRASH", 500);
    assert(trash != NULL);
    state.active_win = 4;
    select_file(trash, "TRASHME.TXT");
    app_sync_menus();
    assert(!state.menus[0].items[0].disabled);
    assert(!state.menus[1].items[0].disabled);
    before_alerts = alerts;
    before_errors = errors;
    app_put_away();
    assert(fs_exists("C:/SRC/TRASHME.TXT") && !fs_exists("C:/TRASH/TRASHME.TXT"));
    assert(alerts == before_alerts && errors == before_errors);

    state.active_win = 0;
    app_refresh_folders();
    select_file(src, "TRASHME.TXT");
    app_trash_sel();
    assert(!fs_exists("C:/SRC/TRASHME.TXT") && fs_exists("C:/TRASH/TRASHME.TXT"));
    confirm_answer = 2;
    before_alerts = alerts;
    before_errors = errors;
    app_empty_trash();
    assert(!fs_exists("C:/TRASH/TRASHME.TXT") && fs_is_dir("C:/TRASH"));
    assert(alerts == before_alerts && errors == before_errors);
    app_sync_menus();
    assert(state.menus[1].items[0].disabled);
    close_folder(&state.windows[4]);
    state.active_win = 0;

    trash = open_folder(5, "C:/SRC/ZIPME.ZIP", 640);
    assert(trash != NULL);
    state.active_win = 5;
    select_file(trash, "ZIPME.TXT");
    confirm_answer = 1;
    app_trash_sel();
    assert(fs_exists("C:/SRC/ZIPME.ZIP/ZIPME.TXT") && !fs_exists("C:/TRASH/ZIPME.TXT"));
    confirm_answer = 2;
    before_alerts = alerts;
    before_errors = errors;
    app_trash_sel();
    assert(!fs_exists("C:/SRC/ZIPME.ZIP/ZIPME.TXT") && !fs_exists("C:/TRASH/ZIPME.TXT"));
    assert(alerts == before_alerts && errors == before_errors);
    close_folder(&state.windows[5]);
    state.active_win = 0;
}

static void
select_all_files(FolderView *v)
{
    int i;

    for (i = 0; i < v->n; i++) {
        v->ents[i].selected = 1;
    }
    v->primary = v->n > 0 ? 0 : -1;
    v->anchor = v->primary;
}

static void
test_copy_many(void)
{
    FolderView *many;
    char **paths;
    char name[16], logical[FS_PATH_N], zip[FS_PATH_N];
    int i, n, before_errors, before_alerts;

    assert(fs_mkdir("C:/SRC", "MANY") == 0);
    assert(fs_mkdir("C:/DEST", "BULK") == 0);
    for (i = 0; i < 106; i++) {
        snprintf(name, sizeof(name), "F%03d.TXT", i);
        assert(fs_join(logical, (int)sizeof(logical), "C:/SRC/MANY", name) == 0);
        write_file(logical);
    }
    many = open_folder(6, "C:/SRC/MANY", 800);
    assert(many != NULL && many->n == 106);
    app_deselect_desktop();
    state.active_win = 6;
    state.tracking = UI_TRACK_NONE;
    state.drag_from = -2;
    state.kb_shift = 0;
    select_all_files(many);
    paths = (char **)malloc((size_t)APP_SEL_MAX * sizeof(*paths));
    assert(paths != NULL);
    assert(app_selection_collect(paths, 4) == 4);
    n = app_selection_collect(paths, APP_SEL_MAX);
    assert(n == 106);
    free(paths);

    before_errors = errors;
    before_alerts = alerts;
    progress_n_total = 0;
    app_file_copy();
    assert(app_file_can_paste());
    state.active_win = 1;
    app_file_paste();
    assert(errors == before_errors && alerts == before_alerts);
    assert(progress_n_total == 106);
    for (i = 0; i < 106; i++) {
        snprintf(name, sizeof(name), "F%03d.TXT", i);
        assert(fs_join(logical, (int)sizeof(logical), "C:/DEST", name) == 0);
        assert(fs_exists(logical));
        assert(fs_join(logical, (int)sizeof(logical), "C:/SRC/MANY", name) == 0);
        assert(fs_exists(logical));
    }

    state.active_win = 6;
    app_refresh_folders();
    assert(many->n == 106);
    select_all_files(many);
    progress_n_total = 0;
    pick_calls = 0;
    pick_cancel = 0;
    pick_allow = 1;
    strcpy(pick_path, "C:/DEST/BULK");
    pick_next[0] = '\0';
    app_copy_to(0);
    pick_allow = 0;
    assert(errors == before_errors && alerts == before_alerts);
    assert(progress_n_total == 106);
    for (i = 0; i < 106; i++) {
        snprintf(name, sizeof(name), "F%03d.TXT", i);
        assert(fs_join(logical, (int)sizeof(logical), "C:/DEST/BULK", name) == 0);
        assert(fs_exists(logical));
    }

    state.active_win = 6;
    app_refresh_folders();
    assert(many->n == 106);
    select_all_files(many);
    paths = (char **)malloc((size_t)APP_SEL_MAX * sizeof(*paths));
    assert(paths != NULL);
    n = app_selection_collect(paths, APP_SEL_MAX);
    assert(n == 106);
    assert(fs_zip_compress_dest(paths[0], zip, (int)sizeof(zip)) == 0);
    free(paths);
    app_compress_sel();
    assert(errors == before_errors && alerts == before_alerts);
    assert(fs_exists(zip));
    close_folder(&state.windows[6]);
    state.active_win = 0;
}

static void
test_drag_ghosts(FolderView *src)
{
    UiBox box[4];
    UiWindow *w;
    int a, b, n, dx, dy;
    int saved_view, saved_sx, saved_sy;
    const UiIcon *doc;

    w = &state.windows[0];
    saved_view = src->view;
    saved_sx = w->scroll_x;
    saved_sy = w->scroll_y;
    a = -1;
    b = -1;
    for (n = 0; n < src->n; n++) {
        if (strcmp(src->ents[n].file->label, "A.TXT") == 0) {
            a = n;
        }
        if (strcmp(src->ents[n].file->label, "B.TXT") == 0) {
            b = n;
        }
    }
    assert(a >= 0 && b > a);
    doc = icon_for_name(0, "A.TXT");
    assert(doc != NULL && doc->px != NULL && doc->px16 != NULL);
    src->view = 0;
    w->scroll_x = 8;
    w->scroll_y = 4;
    folder_state_clear_sel(src);
    src->ents[a].selected = 1;
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.drag_moved = 1;
    state.track_wx = 120;
    state.track_wy = 130;
    n = app_drag_ghosts(150, 160, box, 4);
    assert(n == 2);
    assert(box[0].x == 150 - UI_ICON / 2);
    assert(box[0].y == 160 - UI_ICON / 2);
    assert(box[0].mask == doc->px);
    assert(box[0].w == ICON_SIZE && box[0].h == ICON_SIZE);
    assert(box[1].mask == NULL);
    assert(box[1].w == 5 * 6 + 2 * UI_ICON_LABEL_PAD_X);
    assert(box[1].h == 8 + 2 * UI_ICON_LABEL_PAD_Y);
    assert(box[1].x == box[0].x + UI_ICON / 2 - box[1].w / 2);
    assert(box[1].y == box[0].y + UI_ICON + UI_ICON_LABEL_GAP
           - UI_ICON_LABEL_PAD_Y);
    src->ents[b].selected = 1;
    state.drag_moved = 0;
    assert(app_drag_ghosts(150, 160, box, 4) == 0);
    state.drag_moved = 1;
    state.drag_from = -1;
    assert(app_drag_ghosts(150, 160, box, 4) == 0);
    state.drag_from = 0;
    dx = 150 - 120;
    dy = 160 - 130;
    n = app_drag_ghosts(150, 160, box, 4);
    assert(n == 4);
    assert(box[0].mask == doc->px && box[2].mask == doc->px);
    assert(box[0].w == ICON_SIZE && box[0].h == ICON_SIZE);
    assert(box[2].w == ICON_SIZE && box[2].h == ICON_SIZE);
    assert(box[1].mask == NULL && box[3].mask == NULL);
    assert(box[0].x == w->x + src->ents[a].x - w->scroll_x + dx);
    assert(box[0].y == w->y + src->ents[a].y - w->scroll_y + dy);
    assert(box[2].x == w->x + src->ents[b].x - w->scroll_x + dx);
    assert(box[2].y == w->y + src->ents[b].y - w->scroll_y + dy);
    assert(box[2].x - box[0].x == src->ents[b].x - src->ents[a].x);
    assert(box[2].y - box[0].y == src->ents[b].y - src->ents[a].y);
    assert(box[1].w == 5 * 6 + 2 * UI_ICON_LABEL_PAD_X);
    assert(box[1].h == 8 + 2 * UI_ICON_LABEL_PAD_Y);
    assert(box[1].x == box[0].x + UI_ICON / 2
           - box[1].w / 2);
    assert(box[1].y == box[0].y + UI_ICON + UI_ICON_LABEL_GAP
           - UI_ICON_LABEL_PAD_Y);
    assert(box[3].x - box[1].x == box[2].x - box[0].x);
    assert(box[3].y - box[1].y == box[2].y - box[0].y);
    assert(app_drag_ghosts(150, 160, box, 1) == 1);
    assert(box[0].x == w->x + src->ents[a].x - w->scroll_x + dx);
    assert(box[0].mask == doc->px);
    assert(box[0].w == ICON_SIZE);

    src->view = 1;
    w->scroll_y = 16;
    n = app_drag_ghosts(150, 160, box, 4);
    assert(n == 2);
    assert(box[0].mask == doc->px16 && box[1].mask == doc->px16);
    assert(box[0].w == ICON_SMALL && box[0].h == ICON_SMALL);
    assert(box[1].w == ICON_SMALL && box[1].h == ICON_SMALL);
    assert(box[0].x == w->x + 2 + dx);
    assert(box[0].y == w->y + UI_LIST_HEADER_H + a * UI_LIST_ROW_H
           - w->scroll_y + dy);
    assert(box[1].x == box[0].x);
    assert(box[1].y == w->y + UI_LIST_HEADER_H + b * UI_LIST_ROW_H
           - w->scroll_y + dy);
    assert(box[1].y - box[0].y == (b - a) * UI_LIST_ROW_H);
    src->ents[b].selected = 0;
    n = app_drag_ghosts(150, 160, box, 4);
    assert(n == 2);
    assert(box[0].x == 150 - UI_ICON / 2);
    assert(box[0].y == 160 - UI_ICON / 2);
    assert(box[0].mask == doc->px);
    assert(box[0].w == ICON_SIZE && box[0].h == ICON_SIZE);
    assert(box[1].mask == NULL);
    assert(box[1].y == box[0].y + UI_ICON + UI_ICON_LABEL_GAP
           - UI_ICON_LABEL_PAD_Y);

    {
        UiBox plate;
        assert(ui_label_box(80, 40, NULL, &plate) == 0);
        assert(ui_label_box(80, 40, "A.TXT", &plate) == 1);
        assert(plate.w == 5 * 6 + 2 * UI_ICON_LABEL_PAD_X);
        assert(plate.h == 8 + 2 * UI_ICON_LABEL_PAD_Y);
        assert(plate.x == 80 - plate.w / 2);
        assert(plate.y == 40 - UI_ICON_LABEL_PAD_Y);
        /* Wider than one cell, so the name takes two rows. */
        assert(ui_label_box(80, 40, "ABCDEFGHIJKLMN", &plate) == 1);
        assert(plate.w == 13 * 6 + 2 * UI_ICON_LABEL_PAD_X);
        assert(plate.h == 16 + 2 * UI_ICON_LABEL_PAD_Y);
        assert(plate.mask == NULL);
        assert(ui_icon_ghost_boxes(box, 4, 10, 20, NULL, 0, "A.TXT") == 2);
        assert(box[0].mask == NULL);
        assert(box[0].w == UI_ICON + 1 && box[0].h == UI_ICON + 1);
        assert(box[1].mask == NULL);
        assert(ui_icon_ghost_boxes(box, 4, 10, 20, NULL, 1, "A.TXT") == 1);
        assert(box[0].mask == NULL);
        assert(box[0].w == UI_LIST_ICON + 1 && box[0].h == UI_LIST_ROW_H);
        assert(ui_icon_ghost_boxes(box, 4, 10, 20, doc, 1, "A.TXT") == 1);
        assert(box[0].mask == doc->px16);
        assert(box[0].w == ICON_SMALL && box[0].h == ICON_SMALL);
    }

    src->view = saved_view;
    w->scroll_x = saved_sx;
    w->scroll_y = saved_sy;
    folder_state_clear_sel(src);
    state.tracking = UI_TRACK_NONE;
    state.drag_from = -2;
    state.drag_moved = 0;
}

int
main(void)
{
    char root[] = "/tmp/finder-app-test-XXXXXX";
    FolderView *src;
    char *remove[2];
    char host[PLAT_PATH_N];

    assert(mkdtemp(root) != NULL && plat_init_ex(root) == 0);
    assert(fs_refresh_volumes() > 0);
    assert(fs_mkdir("C:/", "SRC") == 0 && fs_mkdir("C:/", "DEST") == 0);
    assert(fs_mkdir("C:/SRC", "CHILD") == 0);
    write_file("C:/SRC/A.TXT"); write_file("C:/SRC/B.TXT");
    src = open_folder(0, "C:/SRC", 100);
    open_folder(1, "C:/DEST", 400);
    test_drag_ghosts(src);
    test_selection(src);
    test_clipboard(src);
    test_rename_delete(src);
    test_drag(src);
    test_archives(src);
    test_shift_archive(src);
    test_sound_hold();
    test_volume_rename();
    test_trash(src);
    test_copy_many();
    assert(errors == 0 && alerts == 1 && refreshes >= 6);
    close_folder(&state.windows[0]); close_folder(&state.windows[1]);
    remove[0] = "C:/SRC"; remove[1] = "C:/DEST";
    assert(fs_delete(remove, 2, NULL) == 0);
    assert(plat_host_path("C:/TRASH/TRASH.MAP", host, sizeof(host)) == 0);
    unlink(host);
    assert(plat_host_path("C:/TRASH/TRASH.TMP", host, sizeof(host)) == 0);
    unlink(host);
    assert(plat_host_path("C:/TRASH", host, sizeof(host)) == 0 && rmdir(host) == 0);
    assert(plat_host_path("C:/SYSTOOLS", host, sizeof(host)) == 0 && rmdir(host) == 0);
    assert(plat_host_path("C:/", host, sizeof(host)) == 0 && rmdir(host) == 0);
    snprintf(host, sizeof(host), "%s/C.VOL", root); assert(unlink(host) == 0);
    assert(rmdir(root) == 0);
    plat_shutdown();
    puts("Application modules: selection routing, clipboard/menu state, duplicate paste, cancelled cut retry, rename, delete, tray eject, drag copy/move, archives, sound pause, Trash, large selections, and operation policies passed");
    return 0;
}
