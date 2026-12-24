#include "host/app_module.h"
#include "host/document.h"
#include "shell/connections.h"
#include "shell/desktop_model.h"
#include "fileui/fileui.h"
#include "res/resources.h"
#include "shell/window.h"
#include <assert.h>
#include <errno.h>
#include <mgrxkeys.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ui/finderui.h"
#include "shell/app.h"
#include "apps/search/search.h"
#include "shell/selection.h"
#include "shell/file_clipboard.h"
#include "shell/menus.h"
#include "shell/operation_ui.h"
#include "apps/sound/sound.h"
#include "apps/cd/cdplay.h"
#include "host/activity.h"
#include "apps/editor/editor.h"
#include "fs/listing.h"
#include "apps/picture/picture.h"
#include "platform/plat.h"
#include "host/assoc.h"

/* Link the actual application modules and filesystem. Only UI interaction
 * and unrelated viewer notifications are replaced; no graphics mode opens. */
int
app_connection_open(unsigned long id, int raise_existing)
{
    (void)id;
    (void)raise_existing;
    return -1;
}

static struct _GR_videoMode app_mode = {.width = 640, .height = 480};
static struct _GR_driverInfo app_driver = {.curmode = &app_mode};
const struct _GR_driverInfo *const GrDriverInfo = &app_driver;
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
static int ftp_copies, short_dest, name_confirmations, subfolder_confirmations;
static int ftp_lists, ftp_cancel_at;
static int ftp_uploads, ftp_upload_deletes, ftp_upload_renames, ftp_upload_cancel;
static int ftp_upload_exists;
static unsigned long progress_n_total, progress_total, progress_done, progress_n_done;
static unsigned long progress_mid_total, progress_mid_done;
static int progress_begins, progress_ends;
static int ftp_clipboard_test, ftp_clip_deletes, ftp_clip_mkdirs, ftp_clip_renames;
static int ftp_user_mkdirs, ftp_mkdir_err, ftp_session_down, ftp_reload_refresh;
static char uploaded_to[FTP_FILE_PATH_N], refreshed_ftp[FS_PATH_N];
static char ftp_made[FTP_FILE_PATH_N], ftp_created[FS_NAME_N];
static int ftp_open_error, viewer_calls, viewer_fail, text_calls;
static int picture_list_error, picture_list_single;
static const FolderRecord *ftp_info_record;
static char transfer_path[FS_PATH_N], archive_child[FS_PATH_N];
static char viewer_path[FS_PATH_N], transfer_remote[FTP_FILE_PATH_N];
static unsigned long eject_connection, ejected_connection;

unsigned long
app_connection_eject_target(void)
{
    return eject_connection;
}

void
app_connection_eject(unsigned long id)
{
    ejected_connection = id;
}

int __wrap_plat_name_limits(const char *path, int *component, int *limit);
int __real_plat_name_limits(const char *path, int *component, int *limit);

int
__wrap_plat_name_limits(const char *path, int *component, int *limit)
{
    if (short_dest && strcmp(path, "C:/DEST") == 0) {
        *component = 12;
        *limit = FS_PATH_N;
        return 0;
    }
    return __real_plat_name_limits(path, component, limit);
}

struct FtpSession {
    int unused;
};

FtpSession *
app_connection_session(unsigned long id)
{
    static FtpSession sessions[2];

    if (ftp_session_down) return NULL;
    if (id == 1 || (ftp_clipboard_test && id == 2)) return &sessions[id - 1];
    return NULL;
}

const char *
ftp_error(int err)
{
    return err ? fs_err_text(err) : "ok";
}

int
ftp_child_path(char *out, size_t capacity, const char *dir, const char *name)
{
    assert(strncmp(dir, "/ftp-test", 9) == 0);
    return snprintf(out, capacity, "%s/%s", dir, name) >= (int)capacity ? ENAMETOOLONG
                                                                        : 0;
}

static int ftp_test_listing(const char *path, FolderListing *listing);

int
ftp_list(FtpSession *session, const char *path, FolderListing *listing, FsHooks *hooks,
         FtpCommandHook command)
{
    static const char *const parents[] = {"/ftp-test/TREE",
                                          "/ftp-test/TREE/SECOND",
                                          "/ftp-test/TREE/SECOND/THIRD",
                                          "/ftp-test/TREE/SECOND/THIRD/FOURTH",
                                          "/ftp-test/SHALLOW",
                                          "/ftp-test/SHALLOW/EMPTY",
                                          "/ftp-test/FLAT"};
    static const char *const names[] = {"SECOND", "THIRD", "FOURTH", "DEEP.TXT",
                                        "EMPTY",  "",      ""};
    FolderEntry entry;
    size_t i;

    assert(session && hooks && command == NULL);
    assert(!hooks->pump(hooks->ctx));
    ftp_lists++;
    if (ftp_clipboard_test && strcmp(path, "/ftp-test") == 0) {
        return ftp_test_listing("@1:/ftp-test", listing);
    }
    if (ftp_clipboard_test && strcmp(path, "/ftp-test/SUB") == 0) return 0;
    for (i = 0; i < sizeof(parents) / sizeof(parents[0]); i++) {
        if (strcmp(path, parents[i]) == 0) {
            memset(&entry, 0, sizeof(entry));
            strcpy(entry.label, names[i]);
            entry.attr = i == 3 ? 0 : FS_ATTR_DIR;
            entry.size = i == 3 ? 5 : 0;
            return entry.label[0] ? fs_listing_append(listing, &entry) : 0;
        }
    }
    assert(0);
    return EINVAL;
}

int
app_connection_list(const char *logical, FolderListing *listing)
{
    static const char *const names[] = {
        "b.jpg", "C.jpg", "ab.jpg", "B.jpg", "A long image name.jpeg", "aa.txt"};
    FolderEntry entry;
    int i;

    if (strcmp(logical, "@1:/ftp-test/SUB") == 0) return 0;
    if (ftp_clipboard_test) return ftp_test_listing(logical, listing);
    assert(strcmp(logical, "@1:/ftp-test") == 0);
    if (picture_list_error) return picture_list_error;
    if (ftp_upload_exists) {
        memset(&entry, 0, sizeof(entry));
        strcpy(entry.label, "B.TXT");
        assert(fs_listing_append(listing, &entry) == 0);
    }
    for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++) {
        if (picture_list_single && i != 4) continue;
        memset(&entry, 0, sizeof(entry));
        strcpy(entry.label, names[i]);
        entry.size = 5;
        if (i == 2) {
            entry.attr = FS_ATTR_DIR;
        }
        assert(fs_listing_append(listing, &entry) == 0);
    }
    return 0;
}

int
ftp_transfer(FtpSession *session, const char *path, FILE *file, int upload,
             unsigned long size, const char *local, FsHooks *hooks)
{
    char bytes[6];

    if (upload && ftp_clipboard_test) {
        assert(session && hooks && size <= sizeof(bytes));
        assert(fread(bytes, 1, size, file) == size);
        if (size == 5) {
            assert(memcmp(bytes, "FTP\0\032", size) == 0);
        } else {
            assert(size == 6 && memcmp(bytes, "test\r\n", size) == 0);
        }
        strcpy(transfer_remote, path);
        ftp_uploads++;
        hooks->update(hooks->ctx, local, path, 1, size, 0, 1);
        progress_mid_done = progress_n_done;
        progress_mid_total = progress_n_total;
        return hooks->pump(hooks->ctx) ? FS_ERR_CANCEL : 0;
    }
    if (upload) {
        assert(session && hooks && size == sizeof(bytes));
        assert(strncmp(path, "/ftp-test/", 10) == 0);
        assert(strncmp(local, "C:/", 3) == 0);
        assert(fread(bytes, 1, sizeof(bytes), file) == sizeof(bytes));
        assert(memcmp(bytes, "test\r\n", sizeof(bytes)) == 0);
        strcpy(transfer_remote, path);
        ftp_uploads++;
        hooks->update(hooks->ctx, local, path, 1, size, 0, 1);
        progress_mid_done = progress_n_done;
        progress_mid_total = progress_n_total;
        if (ftp_upload_cancel) {
            cancel_io = 1;
        }
        return hooks->pump(hooks->ctx) ? FS_ERR_CANCEL : 0;
    }
    assert(session && !upload && size == 5 && hooks);
    assert(strncmp(path, "/ftp-test/", 10) == 0);
    assert(strncmp(local, "C:/DEST/", 8) == 0 || strncmp(local, "C:/TEMP/", 8) == 0);
    strcpy(transfer_path, local);
    strcpy(transfer_remote, path);
    hooks->update(hooks->ctx, path, local, 2, size, 0, 1);
    assert(fwrite("FTP\0\032", 1, 5, file) == 5);
    ftp_copies++;
    if (ftp_copies == ftp_cancel_at) {
        cancel_io = 1;
    }
    if (hooks->pump(hooks->ctx)) return FS_ERR_CANCEL;
    return ftp_open_error;
}

int
ftp_rename(FtpSession *session, const char *path, const char *dest)
{
    if (ftp_clipboard_test && strcmp(path, "/ftp-test/KEEP.TXT") == 0) {
        assert(session && strcmp(dest, "/ftp-test/SUB/KEEP.TXT") == 0);
        ftp_clip_renames++;
        return 0;
    }
    assert(session && strcmp(path, transfer_remote) == 0);
    strcpy(uploaded_to, dest);
    ftp_upload_renames++;
    return 0;
}

int
ftp_mkdir(FtpSession *session, const char *path)
{
    const char *base;

    assert(session && strncmp(path, "/ftp-test/", 10) == 0);
    if (ftp_clipboard_test) {
        ftp_clip_mkdirs++;
        return 0;
    }
    strcpy(ftp_made, path);
    ftp_user_mkdirs++;
    if (ftp_mkdir_err) return ftp_mkdir_err;
    base = strrchr(path, '/');
    assert(base != NULL && base[1] != '\0');
    strcpy(ftp_created, base + 1);
    return 0;
}

int
ftp_delete(FtpSession *session, const char *path, int directory)
{
    if (ftp_clipboard_test) {
        assert(session
               && ((directory && strcmp(path, "/ftp-test/SUB") == 0)
                   || (!directory && strcmp(path, "/ftp-test/KEEP.TXT") == 0)));
        ftp_clip_deletes++;
        return 0;
    }
    assert(session && strcmp(path, transfer_remote) == 0 && !directory);
    ftp_upload_deletes++;
    return 0;
}

void
app_connection_refresh_folder(const char *path)
{
    FolderView *view;
    int i;

    strcpy(refreshed_ftp, path);
    if (!ftp_reload_refresh) return;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!state.windows[i].in_use || state.windows[i].kind != UI_WK_FOLDER) continue;
        view = state.windows[i].model;
        if (view != NULL && strcmp(view->path, path) == 0) {
            assert(folder_state_reload(view) == 0);
        }
    }
}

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
static int list_reveals, icon_reveals;

UiState *
ui_get(void)
{
    return &state;
}
void
app_connections_show(void)
{
    assert(0);
}
void
app_refresh_front(void)
{
    assert(0);
}
static int close_folder(UiWindow *w);

int
ui_close_window(int idx)
{
    assert(ftp_clipboard_test && state.windows[idx].in_use);
    close_folder(&state.windows[idx]);
    state.windows[idx].in_use = 0;
    return 1;
}
int
ui_prompt(const char *msg, const char *ok, const char *def, char *out, int n)
{
    (void)msg;
    (void)ok;
    (void)def;
    (void)out;
    (void)n;
    assert(0);
    return 0;
}
void
ui_mark_dirty(void)
{
}
void
ui_zoom_cancel(void)
{
}
void
ui_invalidate_window(const UiWindow *w)
{
    (void)w;
}
void
ui_invalidate(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
void
ui_invalidate_icon_at(int x, int y, const char *label, int screen_w)
{
    (void)x;
    (void)y;
    (void)label;
    (void)screen_w;
}
EditorDoc *
editor_front(void)
{
    return NULL;
}
void
editor_clear(EditorDoc *d)
{
    (void)d;
    assert(0);
}
void
app_list_reveal(void)
{
    list_reveals++;
}
void
app_icon_reveal(void)
{
    icon_reveals++;
}
int
ui_window_input_allowed(int idx)
{
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (state.windows[i].in_use
            && state.windows[i].modal_owner == &state.windows[idx]) {
            return 0;
        }
    }
    return 1;
}
int
app_list_page_rows(void)
{
    assert(0);
    return 0;
}
int
app_icon_page_items(void)
{
    assert(0);
    return 0;
}
void
app_list_scroll_rows(int delta)
{
    (void)delta;
    assert(0);
}
void
app_icon_scroll_items(int old_idx, int new_idx)
{
    (void)old_idx;
    (void)new_idx;
    assert(0);
}
void
app_open_entry(FolderView *m, int idx)
{
    (void)m;
    (void)idx;
    assert(0);
}
int
fileui_pick_file(char *out, int n)
{
    (void)out;
    (void)n;
    assert(0);
    return 0;
}
void
app_inval_folder_entry(FolderView *v, int i)
{
    assert(i >= 0 && i < v->n);
}
void
ui_error(const char *s)
{
    errors++;
    snprintf(last_message, sizeof(last_message), "%s", s);
}
void
ui_alert(const char *s)
{
    alerts++;
    snprintf(last_message, sizeof(last_message), "%s", s);
}
int
ui_confirm(const char *s, const char *a, const char *b)
{
    if (strstr(s, "need new names")) {
        name_confirmations++;
    }
    if (strstr(s, "contains subfolders")) {
        assert(strcmp(a, "Cancel") == 0 && strcmp(b, "Download") == 0);
        subfolder_confirmations++;
    }
    if (expect_overwrite) {
        assert(strcmp(a, "No") == 0 && strcmp(b, "Yes") == 0);
    }
    return confirm_answer;
}
int
ui_confirm3(const char *s, const char *a, const char *b, const char *c)
{
    (void)s;
    (void)a;
    (void)b;
    (void)c;
    return 1;
}
int
fileui_pick_folder(char *out, int n)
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
int
app_path_is_locked(const char *path)
{
    if (!lock_reads || path == NULL) {
        return 0;
    }
    return strcmp(path, "C:/SRC") == 0 || strcmp(path, "C:/LOCKED") == 0;
}
void
ui_menu_invalidate_open(void)
{
    menu_invals++;
}
int
app_zip_prepare(const char *path)
{
    int encrypted;
    assert(fs_zip_probe(path, &encrypted) == 0 && !encrypted);
    return 0;
}
int
app_run_program(const char *path)
{
    (void)path;
    return -1;
}
int
app_search_front_is(void)
{
    return 0;
}
void
app_search_open_selection(void)
{
}
int
app_search_can_locate(void)
{
    return 0;
}
void
app_search_get_info(void)
{
}
void
app_info_show(const char *path)
{
    (void)path;
    assert(0);
}
void
app_info_show_remote(const char *path, const FolderRecord *record)
{
    assert(strcmp(path, "@1:/ftp-test") == 0);
    ftp_info_record = record;
}
void
app_zoom_from_entry(FolderView *v, int idx)
{
    assert(idx >= 0 && idx < v->n);
}
void
ui_zoom_from(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
int
ui_confirm4(const char *s, const char *a, const char *b, const char *c, const char *d)
{
    (void)s;
    if (expect_overwrite) {
        assert(strcmp(a, "No") == 0 && strcmp(d, "Yes") == 0);
        assert(strcmp(b, "No to all") == 0 && strcmp(c, "Yes to all") == 0);
    }
    return confirm_answer;
}
int
fileui_prompt_name(const char *s, const char *ok, const char *def, char *out, int n,
                   const char *dir)
{
    (void)s;
    (void)ok;
    (void)def;
    (void)dir;
    snprintf(out, (size_t)n, "%s", prompt_name);
    return 1;
}
static int remote_prompt_calls;
static char remote_prompt_msg[80], remote_prompt_def[32];
int
fileui_prompt_remote_name(const char *msg, const char *ok, const char *def, char *out,
                          int n)
{
    remote_prompt_calls++;
    assert(strcmp(ok, "Create") == 0);
    snprintf(remote_prompt_msg, sizeof(remote_prompt_msg), "%s", msg);
    snprintf(remote_prompt_def, sizeof(remote_prompt_def), "%s", def);
    if (prompt_cancel) return 0;
    snprintf(out, (size_t)n, "%s", prompt_name);
    return 1;
}
int
fileui_remote_name_ok(const char *name)
{
    const unsigned char *p;

    if (name == NULL || name[0] == '\0' || strcmp(name, ".") == 0
        || strcmp(name, "..") == 0) {
        return 0;
    }
    if (strlen(name) >= FS_NAME_N) return 0;
    for (p = (const unsigned char *)name; *p; p++) {
        if (*p < 32 || *p == 127 || *p == '/' || *p == '\\') return 0;
    }
    return 1;
}
int
fileui_prompt_volume(const char *def, char *out, int n)
{
    (void)def;
    assert(n >= 12);
    if (prompt_cancel) return 0;
    snprintf(out, (size_t)n, "%s", prompt_name);
    return 1;
}
void
app_info_refresh_volume(int letter)
{
    assert(letter >= 'A' && letter <= 'Z');
}
void
fileui_progress_discover(const char *title, const char *path, unsigned long files,
                         unsigned long dirs)
{
    (void)title;
    (void)path;
    (void)files;
    (void)dirs;
}
void
fileui_progress_begin(const char *title, unsigned long total)
{
    (void)title;
    (void)total;
    progress_begins++;
}
void
fileui_progress_update(const char *src, const char *dest, unsigned long done,
                       unsigned long total, unsigned long n_done, unsigned long n_total)
{
    (void)src;
    (void)dest;
    progress_done = done;
    progress_total = total;
    progress_n_done = n_done;
    progress_n_total = n_total;
}
void
ui_progress_end(void)
{
    progress_ends++;
}
int
ui_progress_cancelled(void)
{
    return cancel_io;
}
void
ui_cursor_begin_io(unsigned long n)
{
    (void)n;
}
void
ui_cursor_end_io(void)
{
}
void
ui_cursor_begin_wait(void)
{
}
void
ui_cursor_end_wait(void)
{
}
static int sound_pauses, sound_resumes, cd_pauses, cd_resumes, cd_drive;
void
sound_pause(void)
{
    sound_pauses++;
}
void
sound_resume(void)
{
    sound_resumes++;
}
void
cdplay_pause(void)
{
    cd_pauses++;
}
void
cdplay_resume(void)
{
    cd_resumes++;
}
int
cdplay_drive(void)
{
    return cd_drive;
}
int
cdplay_drive_selected(void)
{
    return -1;
}
int
cdplay_track_selected(void)
{
    return -1;
}
void
app_folder_click_release(int moved)
{
    (void)moved;
}
void
ui_window_destroy(int i)
{
    assert(state.windows[i].model == NULL);
    state.windows[i].in_use = 0;
    destroyed++;
}
void
app_folder_title(const char *path, char *out, int n)
{
    fs_basename(path, out, n);
}
void
app_module_document_moved(const char *oldp, const char *newp)
{
    int i;

    assert(oldp[0] && newp[0]);
    retargets++;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (state.windows[i].in_use) {
            editor_retarget_window(&state.windows[i], oldp, newp);
        }
    }
}
void
ui_window_content_rect(const UiWindow *w, int *x, int *y, int *width, int *height)
{
    *x = w->x;
    *y = w->y;
    *width = w->w;
    *height = w->h;
}
int
ui_window_at(int x, int y)
{
    int i;
    for (i = UI_MAX_WINDOWS - 1; i >= 0; i--) {
        if (state.windows[i].in_use
            && ui_in_rect(x, y, state.windows[i].x, state.windows[i].y,
                          state.windows[i].w, state.windows[i].h)) {
            return i;
        }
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
            && state.windows[i].model) {
            folder_state_reload((FolderView *)state.windows[i].model);
        }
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
    w->in_use = 1;
    w->kind = UI_WK_FOLDER;
    w->model = v;
    w->x = x;
    w->y = 100;
    w->w = 200;
    w->h = 200;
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
    fp = fopen(host, "wb");
    assert(fp != NULL);
    assert(fputs("test\r\n", fp) >= 0);
    assert(fclose(fp) == 0);
}

static void
test_selection(FolderView *src)
{
    char *paths[4];
    char long_name[FS_NAME_N];
    const char *label;
    int volumes;

    state.active_win = 0;
    select_file(src, "A.TXT");
    state.ndesk = 3;
    strcpy(app_desktop_item(0)->path, "C:/DESKTOP/OTHER.TXT");
    state.desk[0].selected = 1;
    app_desktop_item(1)->volume = 1;
    state.desk[1].selected = 1;
    app_desktop_item(2)->is_trash = 1;
    state.desk[2].selected = 1;
    assert(app_selection_collect(paths, 4) == 1 && strstr(paths[0], "OTHER.TXT"));
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    assert(app_selection_collect(paths, 4) == 1
           && strcmp(paths[0], "C:/SRC/A.TXT") == 0);
    label = src->ents[src->primary].file->label;
    memset(long_name, 'L', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    src->ents[src->primary].file->label = long_name;
    assert(app_selection_collect(paths, 4) == -ENAMETOOLONG);
    src->ents[src->primary].file->label = label;
    state.drag_from = -1;
    assert(app_selection_collect(paths, 4) == 1 && strstr(paths[0], "OTHER.TXT"));
    state.tracking = UI_TRACK_NONE;
    state.active_win = -1;
    assert(app_selection_front_folder() == NULL && app_selection_desktop_front());
    assert(app_selection_copyable(&volumes) == 1 && volumes == 1);
    assert(app_selection_collect(paths, 0) == 0);
    app_deselect_desktop();
    assert(app_selection_collect(paths, 4) == 0);
    {
        GrEvent ev;

        memset(&ev, 0, sizeof(ev));
        ev.type = GREV_KEY;
        ev.p1 = GrKey_Down;
        state.windows[4].in_use = 1;
        state.windows[4].kind = UI_WK_DIALOG;
        state.active_win = 4;
        app_handle_key(&ev);
        assert(!state.desk[0].selected);
        state.desk[0].selected = 1;
        ev.p1 = GrKey_Escape;
        app_handle_key(&ev);
        assert(state.desk[0].selected);
        state.windows[4].in_use = 0;
        state.active_win = -1;
        ev.p1 = GrKey_Down;
        app_handle_key(&ev);
        assert(!state.desk[0].selected && state.desk[1].selected);
        app_deselect_desktop();
    }
    state.active_win = 0;
    assert(app_selection_front_folder() == src);
}

static void
selection_event(int type, long key, int mods, long time)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.p1 = key;
    ev.kbstat = mods;
    ev.time = time;
    app_selection_observe_event(&ev);
    if (type == GREV_KEY) {
        app_handle_key(&ev);
    }
}

static void
test_type_to_select(void)
{
    FolderView *v;
    UiDeskIcon saved_icons[2];
    int i, saved_ndesk, saved_anchor;
    char *remove[] = {"C:/MATCH"};

    memcpy(saved_icons, state.desk, sizeof(saved_icons));
    saved_ndesk = state.ndesk;
    saved_anchor = state.desk_anchor;
    assert(fs_mkdir("C:/", "MATCH") == 0);
    write_file("C:/MATCH/Read me.txt");
    write_file("C:/MATCH/Report.txt");
    v = open_folder(4, "C:/MATCH", 100);
    state.active_win = 4;
    state.menu_open = -1;
    state.ndesk = 2;
    strcpy(state.desk[0].label, "C: Disk");
    strcpy(state.desk[1].label, "Trash");
    state.desk[1].selected = 1;

    for (i = 0; i < v->n; i++) {
        v->ents[i].selected = 1;
    }
    selection_event(GREV_KEY, 'R', GRKBS_SHIFT, 100);
    assert(strcmp(v->ents[v->primary].file->label, "Read me.txt") == 0);
    assert(v->anchor == v->primary && folder_state_sel_count(v) == 1);
    assert(!state.desk[1].selected && icon_reveals == 1);
    selection_event(GREV_KEY, 'e', 0, 200);
    selection_event(GREV_KEY, 'P', GRKBS_SHIFT, 300);
    assert(strcmp(v->ents[v->primary].file->label, "Report.txt") == 0);
    selection_event(GREV_KEY, 'z', 0, 400);
    assert(strcmp(v->ents[v->primary].file->label, "Report.txt") == 0);
    assert(icon_reveals == 3);

    v->view = 1;
    selection_event(GREV_KEY, 'r', 0, 1400);
    selection_event(GREV_KEY, 'e', 0, 1450);
    selection_event(GREV_KEY, 'a', 0, 1500);
    selection_event(GREV_KEY, 'd', 0, 1550);
    selection_event(GREV_KEY, ' ', 0, 1600);
    selection_event(GREV_KEY, 'm', 0, 1650);
    assert(strcmp(v->ents[v->primary].file->label, "Read me.txt") == 0);
    assert(list_reveals == 6);

    /* A pointer press starts a new prefix without waiting for the timeout. */
    selection_event(GREV_MOUSE, GRMOUSE_LB_PRESSED, 0, 1700);
    selection_event(GREV_KEY, 'r', 0, 1750);
    selection_event(GREV_KEY, 'e', 0, 1800);
    selection_event(GREV_KEY, 'p', 0, 1850);
    assert(strcmp(v->ents[v->primary].file->label, "Report.txt") == 0);

    folder_state_choose_column(v, 0);
    selection_event(GREV_MOUSE, GRMOUSE_LB_PRESSED, 0, 1900);
    selection_event(GREV_KEY, 'r', 0, 1950);
    assert(v->primary == 0 && strcmp(v->ents[0].file->label, "Report.txt") == 0);
    state.windows[5].in_use = 1;
    state.windows[5].modal_owner = &state.windows[4];
    selection_event(GREV_KEY, 'r', 0, 2950);
    assert(list_reveals == 10);
    state.windows[5].in_use = 0;
    state.windows[5].modal_owner = NULL;

    state.active_win = -1;
    selection_event(GREV_KEY, 'c', 0, 3000);
    assert(state.desk[0].selected && !state.desk[1].selected);
    assert(state.desk_anchor == 0 && folder_state_sel_count(v) == 0);
    state.menu_open = 0;
    selection_event(GREV_KEY, 't', 0, 3050);
    assert(state.desk[0].selected && !state.desk[1].selected);
    state.menu_open = -1;
    state.modal.open = 1;
    selection_event(GREV_KEY, 't', 0, 3100);
    assert(state.desk[0].selected && !state.desk[1].selected);
    state.modal.open = 0;
    state.windows[5].in_use = 1;
    state.windows[5].kind = UI_WK_DOCUMENT;
    state.active_win = 5;
    selection_event(GREV_KEY, 't', 0, 3150);
    assert(state.desk[0].selected && !state.desk[1].selected);
    state.windows[5].in_use = 0;
    state.active_win = -1;
    selection_event(GREV_KEY, 't', GRKBS_CTRL, 3200);
    selection_event(GREV_KEY, 't', GRKBS_ALT, 3250);
    assert(state.desk[0].selected && !state.desk[1].selected);
    selection_event(GREV_KEY, 't', 0, 3300);
    assert(!state.desk[0].selected && state.desk[1].selected && state.desk_anchor == 1);
    selection_event(GREV_KEY, GrKey_Escape, 0, 3350);
    assert(!state.desk[0].selected && !state.desk[1].selected);

    close_folder(&state.windows[4]);
    state.windows[4].in_use = 0;
    state.active_win = 0;
    memcpy(state.desk, saved_icons, sizeof(saved_icons));
    state.ndesk = saved_ndesk;
    state.desk_anchor = saved_anchor;
    assert(fs_delete(remove, 1, NULL) == 0);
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
    state.active_win = 2;
    state.windows[2].in_use = 1;
    state.windows[2].kind = UI_WK_DOCUMENT;
    app_sync_menus();
    assert(!app_file_can_paste() && state.menus[0].items[0].disabled);
    state.windows[2].in_use = 0;
    state.active_win = 0;
    assert(fs_duplicate_candidate("C:/SRC", "A.TXT", 1, duplicate, sizeof(duplicate))
           == 0);
    assert(fs_join(path, sizeof(path), "C:/SRC", duplicate) == 0);
    app_file_paste();
    assert(fs_exists(path) && fs_exists("C:/SRC/A.TXT"));
    state.active_win = 1;
    app_file_paste();
    assert(fs_exists("C:/DEST/A.TXT"));
    state.active_win = 0;
    select_file(src, "B.TXT");
    app_file_cut();
    state.active_win = 1;
    cancel_io = 1;
    app_file_paste();
    assert(app_file_can_paste() && fs_exists("C:/SRC/B.TXT")
           && !fs_exists("C:/DEST/B.TXT"));
    assert(strstr(last_message, "cancelled") != NULL);
    cancel_io = 0;
    app_file_paste();
    assert(!app_file_can_paste() && !fs_exists("C:/SRC/B.TXT")
           && fs_exists("C:/DEST/B.TXT"));
}

static void
test_rename_delete(FolderView *src)
{
    int before_retargets = retargets;
    EditorDoc document;
    FolderView *child;
    int before;

    memset(&document, 0, sizeof(document));
    strcpy(document.path, "C:/SRC/A.TXT");
    document.text.dirty = 1;
    state.windows[2].in_use = 1;
    state.windows[2].kind = UI_WK_DOCUMENT;
    state.windows[2].model = &document;
    state.active_win = 0;
    select_file(src, "A.TXT");
    strcpy(prompt_name, "Renamed.TXT");
    app_rename_sel();
    assert(!fs_exists("C:/SRC/A.TXT") && fs_exists("C:/SRC/Renamed.TXT"));
    assert(strcmp(document.path, "C:/SRC/Renamed.TXT") == 0
           && retargets == before_retargets + 1);
    assert(strcmp(state.windows[2].title, "*Renamed.TXT") == 0);
    state.windows[2].in_use = 0;
    state.windows[2].model = NULL;
    write_file("C:/SRC/CHILD/INSIDE.TXT");
    child = open_folder(3, "C:/SRC/CHILD", 700);
    assert(child != NULL);
    select_file(src, "CHILD");
    before = destroyed;
    confirm_answer = 1;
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
    int begins, saved_view, i, x, y;

    state.active_win = 0;
    select_file(src, "Renamed.TXT");
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.track_wx = 10;
    state.track_wy = 10;
    state.drag_moved = 0;
    begins = progress_begins;
    /* Empty space in the source window is the same folder. */
    app_drag_drop(280, 280, 0);
    assert(fs_exists("C:/SRC/Renamed.TXT") && !fs_exists("C:/DEST/Renamed.TXT"));
    assert(progress_begins == begins && errors == 0 && alerts == 1);
    assert(state.tracking == UI_TRACK_NONE && state.drag_from == -2);
    select_file(src, "Renamed.TXT");
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.drag_moved = 0;
    app_drag_drop(280, 280, 1);
    assert(fs_exists("C:/SRC/Renamed.TXT") && progress_begins == begins);
    saved_view = src->view;
    src->view = 1;
    select_file(src, "Renamed.TXT");
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.drag_moved = 0;
    app_drag_drop(150, 150, 0);
    assert(fs_exists("C:/SRC/Renamed.TXT") && progress_begins == begins);
    src->view = saved_view;
    assert(fs_mkdir("C:/SRC", "DROP") == 0);
    write_file("C:/SRC/MOVEIN.TXT");
    app_refresh_folders();
    folder_state_layout_icons(src, 200);
    for (i = 0; i < src->n; i++) {
        if (strcmp(src->ents[i].file->label, "DROP") == 0) {
            break;
        }
    }
    assert(i < src->n && (src->ents[i].file->attr & FS_ATTR_DIR));
    x = state.windows[0].x + src->ents[i].x;
    y = state.windows[0].y + src->ents[i].y;
    select_file(src, "MOVEIN.TXT");
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.drag_moved = 0;
    app_drag_drop(x, y, 0);
    assert(!fs_exists("C:/SRC/MOVEIN.TXT") && fs_exists("C:/SRC/DROP/MOVEIN.TXT"));
    assert(progress_begins == begins + 1);
    select_file(src, "Renamed.TXT");
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.track_wx = 10;
    state.track_wy = 10;
    state.drag_moved = 0;
    app_drag_drop(450, 150, 1);
    assert(fs_exists("C:/SRC/Renamed.TXT") && fs_exists("C:/DEST/Renamed.TXT"));
    assert(state.tracking == UI_TRACK_NONE && state.drag_from == -2);
    select_file(src, "Renamed.TXT");
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.drag_moved = 0;
    app_drag_drop(450, 150, 0);
    assert(!fs_exists("C:/SRC/Renamed.TXT") && fs_exists("C:/DEST/Renamed.TXT"));
}

static int
ftp_test_path(const char *path)
{
    return strcmp(path, "@1:/ftp-test") == 0
           || (ftp_clipboard_test
               && (strcmp(path, "@1:/ftp-test/SUB") == 0
                   || strcmp(path, "@2:/ftp-test/SUB") == 0));
}

static int
ftp_test_listing(const char *path, FolderListing *listing)
{
    static const char *const labels[] = {"Long Name One.txt", "Long Name Two.txt",
                                         "KEEP.TXT", "SUB"};
    FolderEntry file;
    int i;

    fs_listing_clear(listing);
    if (ftp_clipboard_test
        && strcmp(connection_path_remote(path), "/ftp-test/SUB") == 0) {
        return 0;
    }
    assert(ftp_test_path(path));
    memset(&file, 0, sizeof(file));
    file.size = 5;
    for (i = 0; i < 4; i++) {
        strcpy(file.label, labels[i]);
        file.attr = i == 3 ? FS_ATTR_DIR : 0;
        assert(fs_listing_append(listing, &file) == 0);
    }
    if (ftp_created[0] && strcmp(connection_path_remote(path), "/ftp-test") == 0) {
        strcpy(file.label, ftp_created);
        file.attr = FS_ATTR_DIR;
        file.size = 0;
        assert(fs_listing_append(listing, &file) == 0);
    }
    return 0;
}

static void
drop_ftp_files(void)
{
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 2;
    state.track_wx = 20;
    state.track_wy = 150;
    state.drag_moved = 0;
    app_drag_drop(450, 150, 0);
    assert(state.tracking == UI_TRACK_NONE && state.drag_from == -2);
}

static void
test_ftp_drag(void)
{
    FolderView *source;
    char long_name[FS_NAME_N];
    const char *label;
    int i, begins, ends;

    fs_folder_provider(ftp_test_path, ftp_test_listing);
    source = open_folder(2, "@1:/ftp-test", 10);
    for (i = 0; i < source->n; i++) {
        source->ents[i].selected =
            !(source->ents[i].file->attr & FS_ATTR_DIR)
            && strcmp(source->ents[i].file->label, "KEEP.TXT") != 0;
    }
    state.active_win = 0;
    short_dest = 1;
    write_file("C:/DEST/LONG_NAM.TXT");
    confirm_answer = 1;
    drop_ftp_files();
    assert(ftp_copies == 0 && name_confirmations == 1
           && !fs_exists("C:/DEST/KEEP.TXT"));
    confirm_answer = 2;
    begins = progress_begins;
    ends = progress_ends;
    drop_ftp_files();
    assert(ftp_copies == 2 && name_confirmations == 2);
    assert(!fs_exists("C:/DEST/KEEP.TXT"));
    assert(progress_begins == begins + 1 && progress_ends == ends + 1);
    assert(progress_n_done == 2 && progress_n_total == 2);
    assert(progress_done == 10 && progress_total == 10);
    assert(fs_exists("C:/DEST/LONG_N~1.TXT") && fs_exists("C:/DEST/LONG_N~2.TXT"));
    assert(source->n == 4 && !fs_exists("C:/DEST/Long Name One.txt"));

    short_dest = 0;
    select_file(source, "Long Name One.txt");
    drop_ftp_files();
    assert(ftp_copies == 3 && name_confirmations == 2);
    assert(fs_exists("C:/DEST/Long Name One.txt"));

    state.active_win = 2;
    folder_state_clear_sel(source);
    assert(!app_connection_menu_enabled(CMD_GET_INFO, 1));
    select_file(source, "Long Name One.txt");
    assert(app_connection_menu_enabled(CMD_GET_INFO, 0));
    /* A full-length FTP name cannot be joined to a DOS path buffer. */
    label = source->ents[source->primary].file->label;
    memset(long_name, 'F', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    source->ents[source->primary].file->label = long_name;
    app_get_info();
    assert(ftp_info_record == source->ents[source->primary].file);
    assert(strcmp(ftp_info_record->label, long_name) == 0 && ftp_copies == 3);
    source->ents[source->primary].file->label = label;
    state.active_win = 0;
    close_folder(&state.windows[2]);
    state.windows[2].in_use = 0;
    fs_folder_provider(NULL, NULL);
}

static void
test_ftp_folder_download(void)
{
    FolderRecord records[] = {{"TOP.TXT", 5, 0, 0},
                              {"TREE", 0, 0, FS_ATTR_DIR},
                              {"FLAT", 0, 0, FS_ATTR_DIR},
                              {"SKIP.TXT", 5, 0, 0}};
    FolderView source;
    FolderItem items[4];
    FolderEntry files[1];
    int i, copies, begins, ends, listed, renamed;

    memset(&source, 0, sizeof(source));
    memset(items, 0, sizeof(items));
    source.path = "@1:/ftp-test";
    source.ents = items;
    source.n = 4;
    for (i = 0; i < 4; i++) {
        items[i].file = &records[i];
    }
    copies = ftp_copies;

    items[2].selected = 1;
    app_connection_download(&source, "C:/DEST");
    assert(ftp_lists == 1 && subfolder_confirmations == 0 && fs_is_dir("C:/DEST/FLAT"));

    records[2].label = "SHALLOW";
    app_connection_download(&source, "C:/DEST");
    assert(ftp_lists == 3 && subfolder_confirmations == 1 && ftp_copies == copies);
    assert(fs_is_dir("C:/DEST/SHALLOW/EMPTY"));
    assert(progress_done == 2 && progress_total == 2);

    items[0].selected = items[1].selected = 1;
    confirm_answer = 1;
    app_connection_download(&source, "C:/DEST");
    assert(ftp_lists == 4 && subfolder_confirmations == 2 && ftp_copies == copies);
    assert(!fs_exists("C:/DEST/TREE") && !fs_exists("C:/DEST/TOP.TXT"));
    assert(!fs_exists("C:/DEST/SHALLOW (1)"));

    items[2].selected = 0;
    confirm_answer = 2;
    begins = progress_begins;
    ends = progress_ends;
    pick_allow = 1;
    pick_calls = 0;
    strcpy(pick_path, "C:/DEST");
    app_connection_download(&source, NULL);
    pick_allow = 0;
    assert(pick_calls == 1);
    pick_calls = 0;
    pick_path[0] = '\0';
    assert(ftp_lists == 8 && subfolder_confirmations == 3 && ftp_copies == copies + 2);
    assert(fs_exists("C:/DEST/TREE/SECOND/THIRD/FOURTH/DEEP.TXT"));
    assert(fs_exists("C:/DEST/TOP.TXT") && !fs_exists("C:/DEST/SKIP.TXT"));
    assert(progress_begins == begins + 1 && progress_ends == ends + 1);
    assert(progress_n_done == 2 && progress_n_total == 2 && progress_done == 10);

    items[1].selected = 0;
    items[3].selected = 1;
    records[0].label = "FIRST.TXT";
    ftp_cancel_at = ftp_copies + 2;
    ends = progress_ends;
    assert(fs_mkdir("C:/DEST", "CANCEL") == 0);
    app_connection_download(&source, "C:/DEST/CANCEL");
    assert(ftp_copies == ftp_cancel_at && progress_ends == ends + 1);
    assert(progress_done == 7 && progress_total == 10);
    assert(progress_n_done == 1 && progress_n_total == 2);
    assert(fs_list_dir("C:/DEST/CANCEL", files, 1, &listed) == 0);
    assert(listed == 1 && strcmp(files[0].label, "FIRST.TXT") == 0);
    cancel_io = 0;
    ftp_cancel_at = 0;

    items[0].selected = items[3].selected = 0;
    items[2].selected = 1;
    records[2].label = "FLAT";
    renamed = name_confirmations;
    confirm_answer = 1;
    app_connection_download(&source, "C:/DEST");
    assert(name_confirmations == renamed + 1 && !fs_exists("C:/DEST/FLAT (1)"));
    confirm_answer = 2;
    app_connection_download(&source, "C:/DEST");
    assert(name_confirmations == renamed + 2 && subfolder_confirmations == 3);
    assert(fs_is_dir("C:/DEST/FLAT") && fs_is_dir("C:/DEST/FLAT (1)"));
}

static void
test_ftp_clipboard(FolderView *local)
{
    FolderView *source;
    char host[PLAT_PATH_N];
    int copies, uploads, before_alerts;

    ftp_clipboard_test = 1;
    fs_folder_provider(ftp_test_path, ftp_test_listing);
    source = open_folder(2, "@1:/ftp-test", 700);
    open_folder(3, "@1:/ftp-test/SUB", 700);
    assert(fs_mkdir("C:/DEST", "CLIP") == 0);
    open_folder(4, "C:/DEST/CLIP", 450);
    open_folder(5, "@2:/ftp-test/SUB", 710);

    state.active_win = 2;
    select_file(source, "KEEP.TXT");
    assert(app_connection_menu_enabled(CMD_COPY, 0));
    assert(app_connection_menu_enabled(CMD_CUT, 0));
    assert(!app_connection_command(CMD_COPY));
    app_file_copy();
    folder_state_clear_sel(source);
    state.active_win = 4;
    assert(app_file_can_paste());
    app_file_paste();
    assert(fs_exists("C:/DEST/CLIP/KEEP.TXT") && ftp_clip_deletes == 0);
    assert(app_file_can_paste());

    state.active_win = 2;
    uploads = ftp_uploads;
    app_file_paste();
    assert(ftp_uploads == uploads + 1 && ftp_clip_deletes == 0);
    assert(strcmp(uploaded_to, "/ftp-test/KEEP (1).TXT") == 0);
    state.active_win = 5;
    app_file_paste();
    assert(ftp_uploads == uploads + 2 && ftp_clip_deletes == 0);
    assert(strcmp(uploaded_to, "/ftp-test/SUB/KEEP.TXT") == 0);
    assert(strcmp(refreshed_ftp, "@2:/ftp-test/SUB") == 0);
    assert(!fs_exists(transfer_path));
    assert(plat_host_path("C:/TEMP", host, sizeof(host)) == 0 && rmdir(host) == 0);

    state.active_win = 2;
    select_file(source, "KEEP.TXT");
    app_file_cut();
    state.active_win = 3;
    app_file_paste();
    assert(ftp_clip_renames == 1 && !app_file_can_paste());

    state.active_win = 2;
    select_file(source, "SUB");
    app_file_cut();
    state.active_win = 4;
    app_file_paste();
    assert(fs_is_dir("C:/DEST/CLIP/SUB") && ftp_clip_deletes == 1);
    assert(!app_file_can_paste());

    state.active_win = 2;
    select_file(source, "KEEP.TXT");
    app_file_cut();
    copies = ftp_copies;
    before_alerts = alerts;
    ftp_cancel_at = copies + 1;
    state.active_win = 4;
    app_file_paste();
    assert(ftp_clip_deletes == 1 && app_file_can_paste());
    assert(alerts == before_alerts + 1
           && strcmp(last_message, "Move was cancelled.") == 0);
    alerts = before_alerts;
    ftp_cancel_at = cancel_io = 0;
    app_file_paste();
    assert(ftp_copies == copies + 2 && ftp_clip_deletes == 2 && !app_file_can_paste());

    assert(fs_mkdir("C:/SRC", "UPTREE") == 0);
    assert(fs_mkdir("C:/SRC/UPTREE", "EMPTY") == 0);
    write_file("C:/SRC/UPTREE/B.TXT");
    assert(folder_state_reload(local) == 0);
    state.active_win = 0;
    select_file(local, "UPTREE");
    app_file_cut();
    state.active_win = 2;
    app_file_paste();
    assert(ftp_clip_mkdirs == 2 && !fs_exists("C:/SRC/UPTREE")
           && !app_file_can_paste());
    assert(strcmp(uploaded_to, "/ftp-test/UPTREE/B.TXT") == 0);

    close_folder(&state.windows[2]);
    state.windows[2].in_use = 0;
    if (state.windows[3].in_use) {
        ui_close_window(3);
    }
    ui_close_window(4);
    ui_close_window(5);
    fs_folder_provider(NULL, NULL);
    ftp_clipboard_test = 0;
}

static void
test_ftp_upload(FolderView *src)
{
    ConnectionProfile profile;
    FolderView *remote;
    char host[PLAT_PATH_N];
    char *bad[2];
    int i, x, y, made, uploads, renames, begins, ends, before;

    write_file("C:/SRC/B.TXT");
    assert(folder_state_reload(src) == 0);
    fs_folder_provider(ftp_test_path, ftp_test_listing);
    remote = open_folder(2, "@1:/ftp-test", 700);
    state.active_win = 0;
    select_file(src, "B.TXT");
    app_file_copy();
    state.active_win = 2;
    assert(app_connection_menu_enabled(CMD_PASTE, app_file_can_paste()));
    assert(!app_connection_command(CMD_PASTE));
    app_file_paste();
    assert(ftp_uploads == 1 && ftp_upload_renames == 1);
    assert(strcmp(uploaded_to, "/ftp-test/B.TXT") == 0);
    assert(strcmp(refreshed_ftp, "@1:/ftp-test") == 0);

    ftp_upload_exists = 1;
    confirm_answer = 1;
    i = alerts;
    app_file_paste();
    assert(alerts == i + 1);
    alerts = i;
    assert(ftp_uploads == 1 && ftp_upload_renames == 1);
    confirm_answer = 2;
    ftp_upload_exists = 0;

    /* The drag source can differ from the front folder. */
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.track_wx = 100;
    state.track_wy = 150;
    state.drag_moved = 0;
    app_drag_drop(895, 295, 0);
    assert(ftp_uploads == 2 && ftp_upload_renames == 2);
    assert(strcmp(uploaded_to, "/ftp-test/B.TXT") == 0);
    assert(state.tracking == UI_TRACK_NONE && state.drag_from == -2);

    folder_state_layout_icons(remote, 200);
    for (i = 0; i < remote->n; i++) {
        if (strcmp(remote->ents[i].file->label, "SUB") == 0) break;
    }
    assert(i < remote->n);
    x = 700 + remote->ents[i].x;
    y = 100 + remote->ents[i].y;
    state.active_win = 0;
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.drag_moved = 0;
    app_drag_drop(x, y, 0);
    assert(ftp_uploads == 3 && ftp_upload_renames == 3);
    assert(strcmp(uploaded_to, "/ftp-test/SUB/B.TXT") == 0);
    assert(strcmp(refreshed_ftp, "@1:/ftp-test/SUB") == 0 && state.active_win == 0);

    refreshed_ftp[0] = '\0';
    ftp_upload_cancel = 1;
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.drag_moved = 0;
    app_drag_drop(x, y, 0);
    assert(ftp_uploads == 4 && ftp_upload_renames == 3 && ftp_upload_deletes == 1);
    assert(!refreshed_ftp[0] && fs_exists("C:/SRC/B.TXT"));
    ftp_upload_cancel = cancel_io = 0;

    memset(&profile, 0, sizeof(profile));
    strcpy(profile.name, "FTP test");
    strcpy(profile.type, CONNECTION_TYPE_FTP);
    strcpy(profile.host, "localhost");
    strcpy(profile.folder, "/ftp-test/SUB");
    profile.port = 21;
    assert(connection_profiles_load() == 0 && connection_profile_save(&profile) == 0);
    assert(connection_profile_at(0)->id == 1);
    app_desktop_item(0)->connection = 1;
    state.desk[0].x = 950;
    state.desk[0].y = 110;
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.drag_moved = 0;
    app_drag_drop(951, 111, 0);
    assert(ftp_uploads == 5 && ftp_upload_renames == 4);
    assert(strcmp(uploaded_to, "/ftp-test/SUB/B.TXT") == 0);
    app_desktop_item(0)->connection = 0;
    state.desk[0].x = state.desk[0].y = 0;
    strcpy(profile.name, "Second FTP profile");
    assert(connection_profile_save(&profile) == 0);
    assert(connection_profiles_load() == 0 && connection_profile_count() == 2);
    assert(strcmp(connection_profile_find(1)->name, "FTP test") == 0);
    assert(strcmp(connection_profile_find(2)->name, profile.name) == 0);
    assert(connection_profile_delete(1) == 0 && connection_profile_at(0)->id == 2);
    assert(connection_profile_delete(2) == 0 && connection_profile_count() == 0);
    assert(connection_profiles_load() == 0 && connection_profile_count() == 0);
    assert(plat_host_path("C:/CONNECT.INI", host, sizeof(host)) == 0
           && unlink(host) == 0);
    assert(connection_profiles_load() == 0);

    assert(fs_mkdir("C:/SRC", "SEND") == 0);
    assert(fs_mkdir("C:/SRC/SEND", "EMPTY") == 0);
    assert(fs_mkdir("C:/SRC/SEND", "NEST") == 0);
    write_file("C:/SRC/SEND/B.TXT");
    write_file("C:/SRC/SEND/NEST/C.TXT");
    assert(folder_state_reload(src) == 0);
    select_file(src, "SEND");
    made = ftp_user_mkdirs;
    uploads = ftp_uploads;
    renames = ftp_upload_renames;
    begins = progress_begins;
    ends = progress_ends;
    before = errors;
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.track_wx = 100;
    state.track_wy = 150;
    state.drag_moved = 0;
    app_drag_drop(895, 295, 0);
    assert(ftp_user_mkdirs == made + 3 && ftp_uploads == uploads + 2);
    assert(ftp_upload_renames == renames + 2);
    assert(strcmp(ftp_made, "/ftp-test/SEND/NEST") == 0);
    assert(strcmp(uploaded_to, "/ftp-test/SEND/B.TXT") == 0);
    assert(strcmp(refreshed_ftp, "@1:/ftp-test") == 0);
    assert(fs_is_dir("C:/SRC/SEND/EMPTY") && fs_exists("C:/SRC/SEND/B.TXT"));
    assert(fs_exists("C:/SRC/SEND/NEST/C.TXT"));
    assert(progress_begins == begins + 1 && progress_ends == ends + 1);
    assert(progress_n_done == 2 && progress_n_total == 2);
    assert(progress_mid_done == 1 && progress_mid_total == 2);
    assert(progress_done == 12 && progress_total == 12);
    assert(errors == before && state.drag_from == -2);

    assert(fs_mkdir("C:/SRC", "ab.jpg") == 0);
    assert(folder_state_reload(src) == 0);
    select_file(src, "ab.jpg");
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_from = 0;
    state.track_wx = 100;
    state.track_wy = 150;
    state.drag_moved = 0;
    app_drag_drop(895, 295, 0);
    assert(errors == before + 1 && ftp_uploads == uploads + 2);
    assert(ftp_user_mkdirs == made + 3);
    assert(strcmp(last_message, fs_err_text(EEXIST)) == 0);
    assert(fs_is_dir("C:/SRC/ab.jpg"));
    errors = before;

    write_file("C:/SRC/FAKE.ZIP");
    bad[0] = "C:/SRC/FAKE.ZIP/INSIDE.TXT";
    app_connection_upload("@1:/ftp-test", bad, 1);
    assert(errors == before + 1 && ftp_uploads == uploads + 2);
    assert(strcmp(last_message, "Select local files or folders to upload.") == 0);
    errors = before;
    bad[0] = "NOTADRIVE";
    app_connection_upload("@1:/ftp-test", bad, 1);
    assert(errors == before + 1 && ftp_uploads == uploads + 2);
    errors = before;
    bad[0] = "C:/SRC/SEND";
    bad[1] = "C:/SRC/FAKE.ZIP/INSIDE.TXT";
    app_connection_upload("@1:/ftp-test", bad, 2);
    assert(errors == before + 1 && ftp_uploads == uploads + 2);
    assert(ftp_user_mkdirs == made + 3);
    errors = before;
    assert(plat_host_path("C:/SRC/FAKE.ZIP", host, sizeof(host)) == 0);
    assert(unlink(host) == 0);
    ftp_created[0] = '\0';

    write_file("C:/SRC/C.TXT");
    uploads = ftp_uploads;
    renames = ftp_upload_renames;
    begins = progress_begins;
    ends = progress_ends;
    before = errors;
    bad[0] = "C:/SRC/B.TXT";
    bad[1] = "C:/SRC/C.TXT";
    app_connection_upload("@1:/ftp-test", bad, 2);
    assert(errors == before);
    assert(ftp_uploads == uploads + 2 && ftp_upload_renames == renames + 2);
    assert(strcmp(uploaded_to, "/ftp-test/C.TXT") == 0);
    assert(progress_begins == begins + 1 && progress_ends == ends + 1);
    assert(progress_n_done == 2 && progress_n_total == 2);
    assert(progress_mid_done == 1 && progress_mid_total == 2);
    assert(progress_done == 12 && progress_total == 12);

    close_folder(&state.windows[2]);
    state.windows[2].in_use = 0;
    fs_folder_provider(NULL, NULL);
}

static void
check_download(const char *path)
{
    char host[PLAT_PATH_N], bytes[5];
    FILE *file;

    assert(strcmp(path, transfer_path) == 0);
    assert(fs_valid_83(strrchr(path, '/') + 1));
    assert(plat_host_path(path, host, sizeof(host)) == 0);
    file = fopen(host, "rb");
    assert(file && fread(bytes, 1, sizeof(bytes), file) == sizeof(bytes));
    assert(memcmp(bytes, "FTP\0\032", sizeof(bytes)) == 0 && fgetc(file) == EOF);
    fclose(file);
}

static const char *
copy_location(UiWindow *w)
{
    return w->model;
}

int
assoc_viewer_available(void)
{
    return FINDER_TRUE;
}

static int movie_opens;

void
assoc_decide_live(const char *filename, AssocDecision *out)
{
    assert(strcmp(filename, "A long movie name.MPEG") == 0);
    memset(out, 0, sizeof(*out));
    out->kind = ASSOC_OPEN;
    strcpy(out->app, "VIDEO.APP");
}

int
finder_open_app_sized(const char *logical, const char *app_id, unsigned long size,
                      int remember)
{
    assert(strcmp(logical, "@1:/ftp-test/A long movie name.MPEG") == 0);
    assert(strcmp(app_id, "VIDEO.APP") == 0 && size == 5 && !remember);
    movie_opens++;
    return 3;
}

int
app_open_with_enabled(void)
{
    return 0;
}

int
finder_open_item(const char *logical, unsigned attr)
{
    (void)attr;
    return editor_open_path(logical);
}

int
editor_open_path(const char *path)
{
    viewer_calls++;
    check_download(path);
    assert(fs_is_image_name(path) && strstr(path, ".JPG"));
    if (viewer_fail) return -1;
    state.windows[3].in_use = 1;
    state.windows[3].kind = UI_WK_PICTURE;
    state.windows[3].location = copy_location;
    strcpy(viewer_path, path);
    state.windows[3].model = viewer_path;
    return 3;
}

int
picture_replace_path(UiWindow *w, const char *path)
{
    assert(w == &state.windows[3] && w->model == viewer_path);
    check_download(path);
    w->model = NULL;
    app_connection_files_update();
    assert(fs_exists(viewer_path) && app_connection_copy_path(viewer_path));
    w->model = viewer_path;
    if (viewer_fail) return 0;
    strcpy(viewer_path, path);
    return 1;
}

int
editor_open_copy(const char *path, const char *name)
{
    text_calls++;
    assert(strcmp(name, "Long Name One.txt") == 0);
    check_download(path);
    return 3;
}

int
app_open_folder(const char *path, int x, int y)
{
    char host[PLAT_PATH_N], child[FS_PATH_N];

    (void)x;
    (void)y;
    check_download(path);
    assert(fs_is_zip_name(path));
    assert(plat_host_path(path, host, sizeof(host)) == 0 && plat_readonly(host) == 1);
    assert(app_connection_copy_path(path));
    assert(fs_join(child, sizeof(child), path, "SUBDIR") == 0);
    assert(app_connection_copy_path(child));
    app_connection_files_update();
    assert(fs_exists(path) && app_connection_copy_path(path));
    if (viewer_fail) return -1;
    state.windows[3].in_use = 1;
    state.windows[3].kind = UI_WK_FOLDER;
    state.windows[3].location = copy_location;
    state.windows[3].model = transfer_path;
    return 3;
}

static void
test_ftp_open(void)
{
    FolderRecord file;
    FolderView view;
    FolderItem entry;
    char host[PLAT_PATH_N];
    char original[FS_PATH_N];
    UiWindow *viewer;
    int saved_errors, copies;
    uint32_t doc, reader;

    memset(&file, 0, sizeof(file));
    memset(&view, 0, sizeof(view));
    memset(&entry, 0, sizeof(entry));
    entry.file = &file;
    view.ents = &entry;
    view.n = 1;
    view.path = "@1:/ftp-test";
    file.size = 5;
    assert(fs_mkdir("C:/", "TEMP") == 0);
    assert(setenv("TEMP", "C:/TEMP", 1) == 0);

    file.label = "VIEW.EXE";
    assert(app_connection_document_path("@1:/ftp-test/", file.size, &doc) == EINVAL
           && doc == 0);
    assert(!app_connection_document_path("@1:/ftp-test/VIEW.EXE", file.size, &doc));
    reader = finder_document_open_read(doc);
    finder_document_release(doc);
    assert(reader && fs_exists(transfer_path));
    assert(fgetc(finder_document_reader_file(reader)) == 'F');
    finder_document_close(reader);
    assert(!fs_exists(transfer_path));

    file.label = "A long movie name.MPEG";
    copies = ftp_copies;
    app_connection_open_entry(&view, 0);
    assert(movie_opens == 1 && ftp_copies == copies);

    file.label = "Long Name One.txt";
    app_connection_open_entry(&view, 0);
    assert(text_calls == 1 && !fs_exists(transfer_path));

    file.label = "A long image name.jpeg";
    app_connection_open_entry(&view, 0);
    assert(viewer_calls == 1 && fs_exists(transfer_path));
    viewer = &state.windows[3];
    assert(strcmp(viewer->title, file.label) == 0);
    assert(app_connection_copy_path(transfer_path));

    strcpy(original, viewer_path);
    copies = ftp_copies;
    saved_errors = errors;
    picture_list_single = 1;
    assert(app_connection_picture_step(viewer, viewer_path, 1));
    picture_list_single = 0;
    picture_list_error = FS_ERR_CANCEL;
    assert(app_connection_picture_step(viewer, viewer_path, 1));
    picture_list_error = 0;
    assert(ftp_copies == copies && errors == saved_errors);
    assert(strcmp(viewer_path, original) == 0 && fs_exists(original));

    ftp_open_error = FS_ERR_CANCEL;
    assert(app_connection_picture_step(viewer, viewer_path, 1));
    ftp_open_error = EIO;
    assert(app_connection_picture_step(viewer, viewer_path, 1));
    ftp_open_error = 0;
    viewer_fail = 1;
    assert(app_connection_picture_step(viewer, viewer_path, 1));
    viewer_fail = 0;
    assert(errors == saved_errors + 1);
    errors = saved_errors;
    assert(strcmp(viewer_path, original) == 0 && fs_exists(original));
    assert(strcmp(viewer->title, file.label) == 0 && !fs_exists(transfer_path));

    assert(app_connection_picture_step(viewer, viewer_path, 1));
    assert(strcmp(transfer_remote, "/ftp-test/B.jpg") == 0);
    assert(strcmp(viewer->title, "B.jpg") == 0);
    assert(!fs_exists(original) && !app_connection_copy_path(original));
    strcpy(original, viewer_path);
    assert(app_connection_picture_step(viewer, viewer_path, 1));
    assert(strcmp(viewer->title, "b.jpg") == 0 && !fs_exists(original));
    assert(app_connection_picture_step(viewer, viewer_path, -1));
    assert(strcmp(viewer->title, "B.jpg") == 0);
    assert(app_connection_picture_step(viewer, viewer_path, -1));
    assert(strcmp(viewer->title, file.label) == 0);
    assert(app_connection_picture_step(viewer, viewer_path, -1));
    assert(strcmp(viewer->title, "C.jpg") == 0);
    assert(app_connection_picture_step(viewer, viewer_path, 1));
    assert(strcmp(viewer->title, file.label) == 0);
    assert(viewer_calls == 1 && app_connection_copy_path(viewer_path));
    memset(&state.windows[3], 0, sizeof(state.windows[3]));
    app_connection_files_update();
    assert(!app_connection_copy_path(transfer_path) && !fs_exists(transfer_path));

    viewer_fail = 1;
    app_connection_open_entry(&view, 0);
    assert(viewer_calls == 2 && !fs_exists(transfer_path));
    viewer_fail = 0;
    saved_errors = errors;
    ftp_open_error = FS_ERR_CANCEL;
    app_connection_open_entry(&view, 0);
    assert(viewer_calls == 2 && errors == saved_errors && !fs_exists(transfer_path));
    ftp_open_error = EIO;
    app_connection_open_entry(&view, 0);
    assert(viewer_calls == 2 && errors == saved_errors + 1
           && !fs_exists(transfer_path));
    errors = saved_errors;
    ftp_open_error = 0;

    file.label = "A long archive name.zip";
    viewer_fail = 1;
    app_connection_open_entry(&view, 0);
    assert(!app_connection_copy_path(transfer_path) && !fs_exists(transfer_path));
    viewer_fail = 0;
    app_connection_open_entry(&view, 0);
    assert(strcmp(state.windows[3].title, file.label) == 0);
    assert(fs_join(archive_child, sizeof(archive_child), transfer_path, "SUBDIR") == 0);
    state.windows[3].model = archive_child;
    assert(app_connection_copy_path(archive_child));
    assert(!app_connection_picture_step(&state.windows[3], archive_child, 1));
    app_connection_files_update();
    assert(fs_exists(transfer_path));
    memset(&state.windows[3], 0, sizeof(state.windows[3]));
    app_connection_files_update();
    assert(!fs_exists(transfer_path));
    unsetenv("TEMP");
    assert(plat_host_path("C:/TEMP", host, sizeof(host)) == 0 && rmdir(host) == 0);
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

static uint32_t stream_id, device_id;

static int
on_stream_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)activity;
    (void)token;
    (void)reason;
    sound_pause();
    return DF_APP_HANDLED;
}

static void
on_stream_release(void *ctx, uint32_t activity, uint32_t token)
{
    (void)ctx;
    (void)activity;
    (void)token;
    sound_resume();
}

static int
on_cd_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)activity;
    (void)token;
    (void)reason;
    cdplay_pause();
    return DF_APP_HANDLED;
}

static void
on_cd_release(void *ctx, uint32_t activity, uint32_t token)
{
    (void)ctx;
    (void)activity;
    (void)token;
    cdplay_resume();
}

static void
sync_test_cd(void)
{
    if (cd_drive != 0 && device_id == 0) {
        device_id = app_activity_listen(DF_APP_ACTIVITY_DEVICE, (uint32_t)cd_drive,
                                        on_cd_hold, on_cd_release, NULL);
        assert(device_id != 0);
    } else if (cd_drive == 0 && device_id != 0) {
        app_activity_silence(device_id);
        device_id = 0;
    }
}

static void
set_cd_drive(int letter)
{
    cd_drive = letter;
    sync_test_cd();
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
    stream_id = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, on_stream_hold,
                                    on_stream_release, NULL);
    assert(stream_id != 0);
    sync_test_cd();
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
    set_cd_drive('E');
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
    set_cd_drive(0);
    reset_holds();
    h = app_operation_hooks();
    h.discover(h.ctx, "Copy", "E:/SONG.TXT", 1, 0);
    h.begin(h.ctx, "Copy", 1);
    h.end(h.ctx);
    assert(sound_pauses == 1 && sound_resumes == 1);
    assert(cd_pauses == 0 && cd_resumes == 0);

    set_cd_drive('E');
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
    set_cd_drive(0);
    app_activity_silence(stream_id);
    stream_id = 0;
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
    app_desktop_item(0)->volume = 0;
    eject_connection = 7;
    app_sync_menus();
    assert(!state.menus[0].items[0].disabled);
    app_eject_sel();
    assert(ejected_connection == 7 && eject_calls == old_ejects);
    ejected_connection = 0;
    app_desktop_item(0)->connection = 7;
    app_desktop_item(1)->is_trash = 1;
    state.desk[1].x = 590;
    state.desk[1].y = 380;
    state.drag_from = -1;
    state.tracking = UI_TRACK_DRAG_ICON;
    state.drag_moved = 0;
    state.track_wx = state.desk[0].x;
    state.track_wy = state.desk[0].y;
    app_drag_drop(595, 385, 0);
    assert(ejected_connection == 7 && eject_calls == old_ejects);
    assert(state.tracking == UI_TRACK_NONE && state.drag_from == -2
           && state.drop_desk == -1);
    app_desktop_item(0)->connection = 0;
    app_desktop_item(1)->is_trash = 0;
    eject_connection = 0;
    app_desktop_item(0)->volume = 'D';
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
    {
        FILE *fp = fopen(path, "wb");
        assert(fp != NULL && fclose(fp) == 0);
    }
    fs_refresh_volumes();
    test_eject();
    assert(fs_volume_rename('D', "READONLY") != 0);
    assert(fs_volume_rename('A', "floppy one") == 0);
    assert(plat_media_label('A', label, sizeof(label)) == 0);
    assert(strcmp(label, "FLOPPY ONE") == 0);
    fs_refresh_volumes();
    assert(strcmp(fs_volume_letter('A')->label, "FLOPPY ONE") == 0);
    snprintf(path, sizeof(path), "%s/A.VOL", plat_sandbox());
    assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/A", plat_sandbox());
    assert(rmdir(path) == 0);
    assert(fs_volume_rename('A', "FAILURE") != 0);
    assert(strcmp(fs_volume_letter('A')->label, "FLOPPY ONE") == 0);
    plat_log_close();
    assert(plat_host_path("C:/rename.log", path, sizeof(path)) == 0);
    log = fopen(path, "rb");
    assert(log != NULL);
    saw_result = saw_failure = saw_time = 0;
    while (fgets(line, sizeof(line), log) != NULL) {
        if (strstr(line, "volume rename C: error 0 (ok)")) {
            saw_result = 1;
        }
        if (strstr(line, "volume rename A: error 2")) {
            saw_failure = 1;
        }
        if (strstr(line, "volume rename") && strstr(line, " ms)")) {
            saw_time = 1;
        }
    }
    assert(fclose(log) == 0 && saw_result && saw_failure && saw_time);
    assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/D.CD", plat_sandbox());
    assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/D", plat_sandbox());
    assert(rmdir(path) == 0);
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
    assert(!fs_exists("C:/SRC/ZIPME.ZIP/ZIPME.TXT")
           && !fs_exists("C:/TRASH/ZIPME.TXT"));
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
test_folder_icons(void)
{
    const UiIcon *ic;

    ic = icon_for_name(1, "APPS", "C:/APPS");
    assert(ic == icon_apps());
    ic = icon_for_name(1, "apps", "c:/apps");
    assert(ic == icon_apps());
    ic = icon_for_name(1, "APPS", "C:/DESKTOP/APPS");
    assert(ic == icon_folder());
    ic = icon_for_name(1, "APPS", "D:/APPS");
    assert(ic == icon_folder());
    ic = icon_for_name(1, "APPS", "C:/FOO.ZIP/APPS");
    assert(ic == icon_folder());
    ic = icon_for_name(1, "APPS", NULL);
    assert(ic == icon_folder());
    ic = icon_for_name(0, "APPS", "C:/APPS");
    assert(ic != icon_apps());
    ic = icon_for_name(1, "CALC.APP", "C:/APPS/CALC.APP");
    assert(ic == icon_app());
    ic = icon_for_name(1, "calc.app", "c:/apps/calc.app");
    assert(ic == icon_app());
    ic = icon_for_name(1, "calc.app", "D:/WORK/calc.app");
    assert(ic == icon_folder());
    ic = icon_for_name(1, "CALC.APP", "C:/DESKTOP/APPS/CALC.APP");
    assert(ic == icon_folder());
    ic = icon_for_name(1, "CALC.APP", "D:/APPS/CALC.APP");
    assert(ic == icon_folder());
    ic = icon_for_name(1, "CALC.APP", "C:/APPS/BACKUP/CALC.APP");
    assert(ic == icon_folder());
    ic = icon_for_name(1, "CALC.APP", "C:/FOO.ZIP/APPS/CALC.APP");
    assert(ic == icon_folder());
    ic = icon_for_name(1, "CALC.APP", NULL);
    assert(ic == icon_folder());
    ic = icon_for_name(0, "CALC.APP", "C:/APPS/CALC.APP");
    assert(ic != icon_app());
    ic = icon_for_name(0, "HELLO.EXE", "C:/HELLO.EXE");
    assert(ic == icon_program());
    ic = icon_for_name(1, "NOTES", "C:/APPS/NOTES");
    assert(ic == icon_folder());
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
    doc = icon_for_name(0, "A.TXT", NULL);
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
    assert(box[1].y == box[0].y + UI_ICON + UI_ICON_LABEL_GAP - UI_ICON_LABEL_PAD_Y);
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
    assert(box[1].x == box[0].x + UI_ICON / 2 - box[1].w / 2);
    assert(box[1].y == box[0].y + UI_ICON + UI_ICON_LABEL_GAP - UI_ICON_LABEL_PAD_Y);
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
    assert(box[0].y == w->y + UI_LIST_HEADER_H + a * UI_LIST_ROW_H - w->scroll_y + dy);
    assert(box[1].x == box[0].x);
    assert(box[1].y == w->y + UI_LIST_HEADER_H + b * UI_LIST_ROW_H - w->scroll_y + dy);
    assert(box[1].y - box[0].y == (b - a) * UI_LIST_ROW_H);
    src->ents[b].selected = 0;
    n = app_drag_ghosts(150, 160, box, 4);
    assert(n == 2);
    assert(box[0].x == 150 - UI_ICON / 2);
    assert(box[0].y == 160 - UI_ICON / 2);
    assert(box[0].mask == doc->px);
    assert(box[0].w == ICON_SIZE && box[0].h == ICON_SIZE);
    assert(box[1].mask == NULL);
    assert(box[1].y == box[0].y + UI_ICON + UI_ICON_LABEL_GAP - UI_ICON_LABEL_PAD_Y);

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
        /* The second row is longer than the icon cell. The dirty
         * rectangle has to cover that plate, not the cell. */
        assert(ui_label_box(26, 56, "Ab ABCDEFGHIJKLMN", &plate) == 1);
        assert(plate.w == 14 * 6 + 2 * UI_ICON_LABEL_PAD_X);
        assert(plate.h == 16 + 2 * UI_ICON_LABEL_PAD_Y);
        {
            int bx, by, bw, bh, slot_x, slot_r;
            ui_icon_bounds(10, 20, "Ab ABCDEFGHIJKLMN", 0, &bx, &by, &bw, &bh);
            assert(bx == plate.x && by == 20);
            assert(bx + bw == plate.x + plate.w);
            assert(by + bh == plate.y + plate.h);
            slot_x = 10 + UI_ICON / 2 - UI_ICON_GRID_W / 2 - UI_ICON_LABEL_PAD_X;
            slot_r = slot_x + UI_ICON_GRID_W + 2 * UI_ICON_LABEL_PAD_X;
            assert(bx < slot_x);
            assert(bx + bw > slot_r);
            /* A desktop caption slides onto the screen. The old cell
             * starts to the right of that plate. */
            assert(ui_screen_label_box(600, 56, "ABCDEFGHIJKLMNOPQRSTUVWXYZ01", 640,
                                       &plate)
                   != 0);
            ui_icon_bounds(584, 20, "ABCDEFGHIJKLMNOPQRSTUVWXYZ01", 640, &bx, &by, &bw,
                           &bh);
            assert(bx == plate.x && by == 20);
            assert(bx + bw == plate.x + plate.w);
            assert(by + bh == plate.y + plate.h);
            slot_x = 584 + UI_ICON / 2 - UI_ICON_GRID_W / 2 - UI_ICON_LABEL_PAD_X;
            assert(bx < slot_x);
            ui_icon_bounds(584, 20, "ABCDEFGHIJKLMNOPQRSTUVWXYZ01", 0, &bx, &by, &bw,
                           &bh);
            assert(ui_label_box(600, 56, "ABCDEFGHIJKLMNOPQRSTUVWXYZ01", &plate) == 1);
            assert(bx == plate.x);
            /* A 12-character name keeps the same left gap as the
             * space above the icon. A longer line stays inside. */
            ui_icon_bounds(UI_ICON_VIEW_X, UI_ICON_VIEW_PAD, "COPYTEST.EXE", 0, &bx,
                           &by, &bw, &bh);
            assert(bx == UI_ICON_VIEW_PAD);
            ui_icon_bounds(UI_ICON_VIEW_X, UI_ICON_VIEW_PAD,
                           "ABCDEFGHIJKLMNOPQRSTUVWXYZ01", 0, &bx, &by, &bw, &bh);
            assert(bx > 0 && bx < UI_ICON_VIEW_PAD);
        }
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

static void
test_ftp_new_folder(void)
{
    FolderView *remote;
    char long_name[FS_NAME_N];
    int made, prompts, revealed, before, i, selected;

    fs_folder_provider(ftp_test_path, ftp_test_listing);
    remote = open_folder(2, "@1:/ftp-test", 700);
    state.active_win = 0;
    made = ftp_user_mkdirs;
    assert(!app_connection_command(CMD_NEW_FOLDER));
    assert(ftp_user_mkdirs == made);
    assert(!app_connection_menu_enabled(CMD_NEW_FOLDER, 0));

    state.active_win = 2;
    folder_state_clear_sel(remote);
    assert(app_connection_menu_enabled(CMD_NEW_FOLDER, 0));
    assert(!app_connection_menu_enabled(CMD_MOVE_TO, 1));

    prompts = remote_prompt_calls;
    ftp_session_down = 1;
    before = errors;
    assert(app_connection_command(CMD_NEW_FOLDER));
    ftp_session_down = 0;
    assert(errors == before + 1);
    assert(strcmp(last_message, ftp_error(FTP_ERR_CLOSED)) == 0);
    assert(remote_prompt_calls == prompts && ftp_user_mkdirs == made);
    errors = before;

    prompt_cancel = 1;
    assert(app_connection_command(CMD_NEW_FOLDER));
    prompt_cancel = 0;
    assert(remote_prompt_calls == prompts + 1 && ftp_user_mkdirs == made);
    assert(strcmp(remote_prompt_msg, "Name for the new folder:") == 0);
    assert(strcmp(remote_prompt_def, "NEWFOLDR") == 0);

    prompt_name[0] = '\0';
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(ftp_user_mkdirs == made && errors == before);

    strcpy(prompt_name, "a/b");
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(errors == before + 1 && ftp_user_mkdirs == made);
    assert(strcmp(last_message, fs_err_text(FS_ERR_BADNAME)) == 0);
    errors = before;

    strcpy(prompt_name, ".");
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(errors == before + 1 && ftp_user_mkdirs == made);
    errors = before;
    strcpy(prompt_name, "..");
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(errors == before + 1 && ftp_user_mkdirs == made);
    errors = before;

    strcpy(prompt_name, "SUB");
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(errors == before + 1 && ftp_user_mkdirs == made);
    assert(strcmp(last_message, fs_err_text(EEXIST)) == 0);
    errors = before;

    memset(long_name, 'N', 238);
    long_name[238] = '\0';
    strcpy(prompt_name, long_name);
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(errors == before + 1 && ftp_user_mkdirs == made);
    assert(strcmp(last_message, fs_err_text(ENAMETOOLONG)) == 0);
    errors = before;

    strcpy(prompt_name, "My Folder");
    ftp_reload_refresh = 1;
    revealed = icon_reveals;
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(ftp_user_mkdirs == made + 1);
    assert(strcmp(ftp_made, "/ftp-test/My Folder") == 0);
    assert(strcmp(refreshed_ftp, "@1:/ftp-test") == 0);
    assert(remote->primary >= 0);
    assert(strcmp(remote->ents[remote->primary].file->label, "My Folder") == 0);
    assert(remote->ents[remote->primary].selected);
    assert((remote->ents[remote->primary].file->attr & FS_ATTR_DIR) != 0);
    selected = 0;
    for (i = 0; i < remote->n; i++) {
        if (remote->ents[i].selected) {
            selected++;
        }
    }
    assert(selected == 1 && remote->anchor == remote->primary);
    assert(icon_reveals == revealed + 1);
    assert(errors == before);

    strcpy(prompt_name, "sub");
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(ftp_user_mkdirs == made + 2);
    assert(strcmp(ftp_made, "/ftp-test/sub") == 0);
    assert(strcmp(remote->ents[remote->primary].file->label, "sub") == 0);

    ftp_mkdir_err = EACCES;
    strcpy(prompt_name, "Nope");
    assert(app_connection_command(CMD_NEW_FOLDER));
    assert(ftp_user_mkdirs == made + 3);
    assert(errors == before + 1);
    assert(strcmp(last_message, fs_err_text(EACCES)) == 0);
    assert(strcmp(remote->ents[remote->primary].file->label, "sub") == 0);
    errors = before;
    ftp_mkdir_err = 0;

    ftp_reload_refresh = 0;
    ftp_created[0] = '\0';
    prompt_name[0] = '\0';
    close_folder(&state.windows[2]);
    state.windows[2].in_use = 0;
    state.active_win = 0;
    fs_folder_provider(NULL, NULL);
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
    test_folder_icons();
    assert(fs_mkdir("C:/", "SRC") == 0 && fs_mkdir("C:/", "DEST") == 0);
    assert(fs_mkdir("C:/SRC", "CHILD") == 0);
    write_file("C:/SRC/A.TXT");
    write_file("C:/SRC/B.TXT");
    src = open_folder(0, "C:/SRC", 100);
    open_folder(1, "C:/DEST", 400);
    test_drag_ghosts(src);
    test_selection(src);
    test_type_to_select();
    test_clipboard(src);
    test_rename_delete(src);
    test_drag(src);
    test_ftp_drag();
    test_ftp_upload(src);
    test_ftp_folder_download();
    test_ftp_open();
    test_ftp_clipboard(src);
    test_ftp_new_folder();
    test_archives(src);
    test_shift_archive(src);
    test_sound_hold();
    test_volume_rename();
    test_trash(src);
    test_copy_many();
    assert(errors == 0 && alerts == 1 && refreshes >= 6);
    close_folder(&state.windows[0]);
    close_folder(&state.windows[1]);
    remove[0] = "C:/SRC";
    remove[1] = "C:/DEST";
    assert(fs_delete(remove, 2, NULL) == 0);
    assert(plat_host_path("C:/TRASH/TRASH.MAP", host, sizeof(host)) == 0);
    unlink(host);
    assert(plat_host_path("C:/TRASH/TRASH.TMP", host, sizeof(host)) == 0);
    unlink(host);
    assert(plat_host_path("C:/TRASH", host, sizeof(host)) == 0 && rmdir(host) == 0);
    assert(plat_host_path("C:/SYSTOOLS", host, sizeof(host)) == 0 && rmdir(host) == 0);
    assert(plat_host_path("C:/", host, sizeof(host)) == 0 && rmdir(host) == 0);
    snprintf(host, sizeof(host), "%s/C.VOL", root);
    assert(unlink(host) == 0);
    assert(rmdir(root) == 0);
    plat_shutdown();
    puts(
        "Application modules: selection, clipboard, menus, eject, drag, FTP transfers and open, archives, sound pause, Trash, and operation policies passed");
    return 0;
}

int
app_launch_file(const char *path)
{
    (void)path;
    return 0;
}
