#include "ui/finderui.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "app/app.h"
#include "app/connections.h"
#include "app/file_clipboard.h"
#include "app/menus.h"
#include "app/operation_ui.h"
#include "app/selection.h"
#include "app/window.h"
#include "editor/editor.h"
#include "fileui/fileui.h"
#include "platform/plat.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

typedef struct {
    char path[FS_PATH_N];
    char title[UI_TITLE_N];
    int archive;
    int window;
} OpenCopy;

static OpenCopy *g_copies[UI_MAX_WINDOWS + 1];

static int
copy_contains(const OpenCopy *copy, const char *path)
{
    size_t len;

    if (path == NULL) return 0;
    len = strlen(copy->path);
    return strncasecmp(copy->path, path, len) == 0
        && (path[len] == '\0' || (copy->archive && path[len] == '/'));
}

int
app_connection_copy_path(const char *path)
{
    int i;

    for (i = 0; i < UI_MAX_WINDOWS + 1; i++) {
        if (g_copies[i] && copy_contains(g_copies[i], path)) return 1;
    }
    return 0;
}

static void
remove_open_copy(const char *path, const char *host, int archive)
{
    unsigned long started;
    int err;

    started = plat_msec();
    if (archive) plat_set_readonly(host, 0);
    err = remove(host) == 0 ? 0 : errno;
    plat_log_step(started, "ftp open cleanup %s: %d (%s)", path, err,
                  err ? strerror(err) : "ok");
}

static void
release_copy(int index)
{
    OpenCopy *copy;
    char host[PLAT_PATH_N];

    copy = g_copies[index];
    if (plat_host_path(copy->path, host, sizeof(host)) == 0)
        remove_open_copy(copy->path, host, copy->archive);
    free(copy);
    g_copies[index] = NULL;
}

void
app_connection_files_update(void)
{
    UiState *ui;
    UiWindow *w;
    OpenCopy *copy;
    const char *path;
    int i, j, used;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS + 1; i++) {
        copy = g_copies[i];
        if (!copy) continue;
        used = 0;
        for (j = 0; j < UI_MAX_WINDOWS; j++) {
            w = &ui->windows[j];
            if (!w->in_use || !w->location) continue;
            path = w->location(w);
            if (!copy_contains(copy, path)) continue;
            used = 1;
            if (j == copy->window && plat_pathcasecmp(copy->path, path) == 0
                && strcmp(w->title, copy->title) != 0) {
                strcpy(w->title, copy->title);
                ui_invalidate_window(w);
            }
        }
        if (!used) release_copy(i);
    }
}

void
app_connection_files_close(void)
{
    int i;

    for (i = 0; i < UI_MAX_WINDOWS + 1; i++) {
        if (g_copies[i]) release_copy(i);
    }
}

static FolderView *
front_remote(void)
{
    FolderView *view;

    view = app_selection_front_folder();
    return view && connection_path_id(view->path) ? view : NULL;
}

int
app_connection_front(void)
{
    return front_remote() != NULL;
}

static void
report(int err)
{
    if (err && err != FS_ERR_CANCEL)
        ui_error(ftp_error(err));
}

static int open_copy(FtpSession *session, const char *remote, const FolderRecord *record);

void
app_connection_open_entry(FolderView *m, int idx)
{
    const FolderRecord *record;
    const char *dir;
    char path[FS_PATH_N], remote[FTP_FILE_PATH_N];
    FtpSession *session;
    unsigned long id;
    int err;

    record = m->ents[idx].file;
    id = connection_path_id(m->path);
    dir = connection_path_remote(m->path);
    err = ftp_child_path(remote, sizeof(remote), dir, record->label);
    if (!err && (record->attr & FS_ATTR_DIR)) {
        err = connection_path_make(path, sizeof(path), id, remote);
        if (!err) app_open_folder(path, -1, -1);
    } else if (!err) {
        session = app_connection_session(id);
        err = session ? open_copy(session, remote, record) : FTP_ERR_CLOSED;
    }
    if (err) {
        ui_zoom_cancel();
        report(err);
    }
}

static int
local_temp(const char *dir, const char *ext, char *logical, char *out)
{
    static unsigned long serial;
    char name[13];
    int tries, fd, err;

    for (tries = 0; tries < 256; tries++) {
        snprintf(name, sizeof(name), "~F%05lX%s", (++serial) & 0xfffffUL, ext);
        err = fs_join(logical, FS_PATH_N, dir, name);
        if (!err) err = plat_host_path(logical, out, PLAT_PATH_N);
        if (err) {
            errno = err > 0 ? err : EINVAL;
            return -1;
        }
        fd = open(out, O_CREAT | O_EXCL | O_WRONLY | O_BINARY, 0600);
        if (fd >= 0 || errno != EEXIST)
            return fd;
    }
    errno = EEXIST;
    return -1;
}

static int
receive_file(FtpSession *session, const char *remote, int fd,
             unsigned long size, const char *local, FsHooks *hooks)
{
    FILE *file;
    int err;

    file = fdopen(fd, "wb");
    if (!file) {
        err = errno ? errno : EIO;
        close(fd);
        return err;
    }
    err = ftp_transfer(session, remote, file, 0, size, local, hooks);
    if (fclose(file) != 0 && !err) err = errno ? errno : EIO;
    return err;
}

static int
open_copy(FtpSession *session, const char *remote, const FolderRecord *record)
{
    char dir[FS_PATH_N], path[FS_PATH_N], host[PLAT_PATH_N], ext[5];
    unsigned long started;
    FsHooks hooks;
    OpenCopy *copy;
    int archive, viewer, slot, fd, err, idx;

    if (fs_is_app_name(record->label)
        && plat_pathcasecmp(strrchr(record->label, '.'), ".BAT") != 0) {
        ui_zoom_cancel();
        ui_alert("Use File > Copy To before running this program.");
        return 0;
    }
    archive = fs_is_zip_name(record->label);
    viewer = archive || fs_is_image_name(record->label) || fs_is_sound_name(record->label);
    copy = NULL;
    slot = 0;
    if (viewer) {
        app_connection_files_update();
        while (slot < UI_MAX_WINDOWS + 1 && g_copies[slot]) slot++;
        if (slot == UI_MAX_WINDOWS + 1) return ENOMEM;
        copy = (OpenCopy *)malloc(sizeof(*copy));
        if (!copy) return ENOMEM;
    }

    started = plat_msec();
    plat_log("ftp open start %s", remote);
    fs_temp_directory(dir, sizeof(dir));
    strcpy(ext, ".TMP");
    if (viewer) fs_temp_extension(record->label, ext, sizeof(ext));
    fd = local_temp(dir, ext, path, host);
    if (fd < 0) {
        err = errno ? errno : EIO;
        free(copy);
        plat_log_step(started, "ftp open download %s: %d (%s)", remote, err, ftp_error(err));
        return err;
    }
    hooks = app_operation_hooks();
    hooks.discover(hooks.ctx, "Copy", remote, 1, 0);
    hooks.begin(hooks.ctx, "Copy", record->size);
    err = receive_file(session, remote, fd, record->size, path, &hooks);
    if (!err && archive) err = plat_set_readonly(host, 1);
    hooks.end(hooks.ctx);
    plat_log_step(started, "ftp open download %s to %s: %d (%s)", remote, path,
                  err, err ? ftp_error(err) : "ok");
    if (!err) {
        if (archive) idx = app_open_folder(path, -1, -1);
        else if (viewer) idx = editor_open_path(path);
        else idx = editor_open_copy(path, record->label);
        if (idx >= 0 && copy) {
            strcpy(copy->path, path);
            snprintf(copy->title, sizeof(copy->title), "%s", record->label);
            copy->archive = archive;
            copy->window = idx;
            g_copies[slot] = copy;
            app_connection_files_update();
            return 0;
        }
        if (idx < 0) ui_zoom_cancel();
    }
    remove_open_copy(path, host, archive);
    free(copy);
    return err;
}

static int
commit_download(const char *dir, const char *tmp, const char *dest, int replace)
{
#ifdef __DJGPP__
    char backup[PLAT_PATH_N], scratch[FS_PATH_N];
    int fd, saved;

    if (replace) {
        fd = local_temp(dir, ".TMP", scratch, backup);
        if (fd < 0) return errno ? errno : EIO;
        close(fd);
        if (remove(backup) != 0 || rename(dest, backup) != 0)
            return errno ? errno : EIO;
        if (rename(tmp, dest) == 0) {
            remove(backup);
            return 0;
        }
        saved = errno ? errno : EIO;
        rename(backup, dest);
        return saved;
    }
#else
    (void)dir;
    if (!replace) {
        if (link(tmp, dest) != 0) return errno ? errno : EIO;
        remove(tmp);
        return 0;
    }
#endif
    return rename(tmp, dest) == 0 ? 0 : (errno ? errno : EIO);
}

static int
download_file(FtpSession *session, const char *remote, const char *dir,
              const FolderRecord *record, const char *name)
{
    char tmp[PLAT_PATH_N], host[PLAT_PATH_N], local[FS_PATH_N], scratch[FS_PATH_N];
    FsHooks hooks;
    int fd, err, replace;

    if (!fs_valid_name(dir, name)) return FS_ERR_BADNAME;
    err = fs_join(local, sizeof(local), dir, name);
    if (!err) err = plat_host_path(local, host, sizeof(host));
    if (err) return err < 0 ? EINVAL : err;

    replace = fs_exists(local);
    if (replace && strcmp(name, record->label) != 0) return EEXIST;
    if (replace && fs_is_dir(local)) return EISDIR;
    hooks = app_operation_hooks();
    if (replace) {
        err = hooks.overwrite(hooks.ctx, name, 0);
        if (err == FS_OW_CANCEL) return FS_ERR_CANCEL;
        if (err == FS_OW_NO_ALL) return 0;
    }
    fd = local_temp(dir, ".TMP", scratch, tmp);
    if (fd < 0) return errno ? errno : EIO;
    hooks.discover(hooks.ctx, "Copy", remote, 1, 0);
    hooks.begin(hooks.ctx, "Copy", record->size);
    err = receive_file(session, remote, fd, record->size, local, &hooks);
    if (!err && !replace && fs_exists(local)) err = EEXIST;
    if (!err) err = commit_download(dir, tmp, host, replace);
    if (err) remove(tmp);
    hooks.end(hooks.ctx);
    return err;
}

typedef struct {
    const FolderRecord *record;
    char name[FS_NAME_N];
} DownloadItem;

static int
name_reserved(const DownloadItem *items, int n, const char *name)
{
    int i;

    for (i = 0; i < n; i++) {
        if (items[i].name[0] && plat_pathcasecmp(items[i].name, name) == 0)
            return 1;
    }
    return 0;
}

static int
plan_download(const FolderView *m, const char *dest, DownloadItem *items, int count,
              int *changed)
{
    char candidate[FS_NAME_N], remote[FTP_FILE_PATH_N];
    const FolderRecord *record;
    const char *dir;
    int component, path_limit, lfn, left, limit, len, i, n, number, used, err;

    dir = connection_path_remote(m->path);
    lfn = plat_name_limits(dest, &component, &path_limit);
    if (path_limit > FS_PATH_N) path_limit = FS_PATH_N;
    len = (int)strlen(dest);
    left = path_limit - 1 - len;
    if (len > 0 && dest[len - 1] != '/' && dest[len - 1] != '\\') left--;
    limit = component < left ? component : left;
    if (limit < 1) return ENAMETOOLONG;

    /* Reserve valid original names first, so a shortened name cannot take
     * another selected file's name. A DOS destination compares ignoring case. */
    n = 0;
    for (i = 0; i < m->n; i++) {
        if (!m->ents[i].selected) continue;
        record = m->ents[i].file;
        err = ftp_child_path(remote, sizeof(remote), dir, record->label);
        if (err) return err;
        items[n].record = record;
        if ((int)strlen(record->label) <= limit && fs_valid_component(record->label)
            && (lfn || fs_valid_83(record->label))
            && !name_reserved(items, n, record->label))
            strcpy(items[n].name, record->label);
        n++;
    }

    for (n = 0; n < count; n++) {
        if (items[n].name[0]) continue;
        for (number = 0; number <= 999; number++) {
            err = fs_fit_copy_name(items[n].record->label, 0, lfn, limit, number, candidate);
            if (err) return err;
            if (name_reserved(items, count, candidate)) continue;
            err = fs_name_taken(dest, candidate, &used);
            if (err) return err;
            if (!used) break;
        }
        if (number > 999) return EEXIST;
        strcpy(items[n].name, candidate);
        *changed = 1;
    }
    return 0;
}

void
app_connection_download(FolderView *m, const char *dest)
{
    FtpSession *session;
    DownloadItem *items;
    const char *dir;
    char remote[FTP_FILE_PATH_N], chosen[FS_PATH_N];
    unsigned long started;
    int i, count, err, changed;

    count = folder_state_sel_count(m);
    if (!count) {
        plat_beep();
        return;
    }
    for (i = 0; i < m->n; i++) {
        if (m->ents[i].selected && (m->ents[i].file->attr & FS_ATTR_DIR)) {
            ui_error("Select files to download.");
            return;
        }
    }
    if (!dest) {
        if (!fileui_pick_folder(chosen, sizeof(chosen))) return;
        dest = chosen;
    }
    if (!fs_is_dir(dest) || app_path_is_locked(dest) || fs_zip_contains(dest)) {
        ui_error("Choose a writable local folder.");
        return;
    }
    session = app_connection_session(connection_path_id(m->path));
    if (!session) {
        report(FTP_ERR_CLOSED);
        return;
    }
    items = calloc((size_t)count, sizeof(*items));
    if (!items) {
        report(ENOMEM);
        return;
    }

    started = plat_msec();
    changed = 0;
    err = plan_download(m, dest, items, count, &changed);
    if (!err && changed
        && ui_confirm("Some filenames need to be renamed for this folder. Continue?",
                      "Cancel", "Copy") != 2)
        err = FS_ERR_CANCEL;
    plat_log_step(started, "ftp download plan %s -> %s: %d files, error %d (%s)",
                  m->path, dest, count, err, ftp_error(err));
    if (!err) {
        dir = connection_path_remote(m->path);
        for (i = 0; i < count && !err; i++) {
            err = ftp_child_path(remote, sizeof(remote), dir, items[i].record->label);
            if (!err)
                err = download_file(session, remote, dest, items[i].record, items[i].name);
        }
        app_refresh_folders();
    }
    free(items);
    report(err);
}

static const FolderRecord *
remote_record(const FolderListing *listing, const char *name)
{
    int i;

    for (i = 0; i < listing->n; i++) {
        if (strcmp(listing->ents[i].label, name) == 0)
            return &listing->ents[i];
    }
    return NULL;
}

static int
upload_file(FtpSession *session, const char *dir, const FolderListing *listing,
            const char *local)
{
    static unsigned long serial;
    const FolderRecord *existing;
    char host[PLAT_PATH_N], remote[CONNECTION_PATH_N], tmp[CONNECTION_PATH_N];
    char name[FS_NAME_N], temp_name[28];
    struct stat info;
    FsHooks hooks;
    FILE *file;
    int err;

    if (plat_host_path(local, host, sizeof(host)) != 0 || fs_zip_is_inside(local))
        return EINVAL;
    if (stat(host, &info) != 0) return errno ? errno : EIO;
    if (!S_ISREG(info.st_mode) || info.st_size < 0) return EINVAL;
    fs_basename(local, name, sizeof(name));
    err = ftp_child_path(remote, sizeof(remote), dir, name);
    if (err) return err;
    hooks = app_operation_hooks();
    existing = remote_record(listing, name);
    if (existing) {
        if (existing->attr & FS_ATTR_DIR) return EISDIR;
        err = hooks.overwrite(hooks.ctx, name, 0);
        if (err == FS_OW_CANCEL) return FS_ERR_CANCEL;
        if (err == FS_OW_NO_ALL) return 0;
    }
    do {
        snprintf(temp_name, sizeof(temp_name), "F%07lX.TMP",
                 (plat_msec() + ++serial) & 0xfffffffUL);
    } while (remote_record(listing, temp_name));
    err = ftp_child_path(tmp, sizeof(tmp), dir, temp_name);
    if (err) return err;
    file = fopen(host, "rb");
    if (!file) return errno ? errno : EIO;

    hooks.discover(hooks.ctx, "Copy", local, 1, 0);
    hooks.begin(hooks.ctx, "Copy", (unsigned long)info.st_size);
    err = ftp_transfer(session, tmp, file, 1, (unsigned long)info.st_size, local, &hooks);
    if (fclose(file) != 0 && !err) err = errno ? errno : EIO;
    if (!err) err = ftp_rename(session, tmp, remote);
    if (err) ftp_delete(session, tmp, 0);
    hooks.end(hooks.ctx);
    return err;
}

static void
upload_selection(FolderView *m)
{
    FtpSession *session;
    const char *source, *dir;
    FolderListing listing;
    int i, count, err;

    count = app_file_clipboard_copy_count();
    if (!count) {
        ui_alert("Use Edit > Copy on local files before pasting here.");
        return;
    }
    for (i = 0; i < count; i++) {
        source = app_file_clipboard_copy_path(i);
        if (fs_is_dir(source) || fs_zip_is_inside(source)) {
            ui_error("Copy files from a local disk to upload.");
            return;
        }
    }
    dir = connection_path_remote(m->path);
    session = app_connection_session(connection_path_id(m->path));
    memset(&listing, 0, sizeof(listing));
    err = app_connection_list(m->path, &listing);
    for (i = 0; !err && i < count; i++)
        err = upload_file(session, dir, &listing, app_file_clipboard_copy_path(i));
    fs_listing_clear(&listing);
    report(err);
    app_refresh_front();
}

static void
close_remote_subtree(unsigned long id, const char *remote)
{
    UiState *ui;
    FolderView *view;
    const char *path;
    size_t len;
    int i;

    ui = ui_get();
    len = strlen(remote);
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_FOLDER)
            continue;
        view = ui->windows[i].model;
        if (view == NULL || connection_path_id(view->path) != id)
            continue;
        path = connection_path_remote(view->path);
        if (strncmp(path, remote, len) == 0 && (!path[len] || path[len] == '/'))
            ui_close_window(i);
    }
}

static void
change_selection(FolderView *m, int deleting)
{
    FtpSession *session;
    FolderItem *item;
    const char *dir;
    char remote[CONNECTION_PATH_N], dest[CONNECTION_PATH_N], name[FS_NAME_N];
    unsigned long id;
    int i, err, count, directory;
    FsHooks hooks;

    count = folder_state_sel_count(m);
    if (count == 0 || (!deleting && count != 1)) {
        plat_beep();
        return;
    }
    id = connection_path_id(m->path);
    dir = connection_path_remote(m->path);
    session = app_connection_session(id);
    if (deleting && ui_confirm("Delete the selected items from the server?",
                              "Cancel", "Delete") != 2)
        return;
    ui_cursor_begin_wait();
    hooks = app_operation_hooks();
    if (deleting)
        hooks.begin(hooks.ctx, "Delete", 0);
    err = 0;
    for (i = 0; i < m->n; i++) {
        item = &m->ents[i];
        if (!item->selected) continue;
        err = ftp_child_path(remote, sizeof(remote), dir, item->file->label);
        directory = (item->file->attr & FS_ATTR_DIR) != 0;
        if (!err && deleting) {
            hooks.update(hooks.ctx, remote, NULL, 0, 0, 0, count);
            if (hooks.pump(hooks.ctx))
                err = FS_ERR_CANCEL;
            else
                err = ftp_delete(session, remote, directory);
        }
        else if (!err) {
            ui_cursor_end_wait();
            if (!ui_prompt("New name:", "Rename", item->file->label, name, sizeof(name)))
                return;
            err = ftp_child_path(dest, sizeof(dest), dir, name);
            if (!err && strcmp(remote, dest) == 0)
                return;
            ui_cursor_begin_wait();
            if (!err && remote_record(&m->data->listing, name)) err = EEXIST;
            if (!err) err = ftp_rename(session, remote, dest);
        }
        if (err) break;
        if (directory) close_remote_subtree(id, remote);
    }
    if (deleting)
        hooks.end(hooks.ctx);
    ui_cursor_end_wait();
    report(err);
    app_refresh_front();
}

int
app_connection_menu_enabled(int command, int enabled)
{
    FolderView *view;

    view = front_remote();
    if (!view) return enabled;
    switch (command) {
    case CMD_COPY_TO: case CMD_DELETE: case CMD_DELETE_NOW:
        return folder_state_sel_count(view) > 0;
    case CMD_RENAME:
        return folder_state_sel_count(view) == 1;
    case CMD_GET_INFO:
        return folder_state_primary(view) != NULL;
    case CMD_OPEN:
        return folder_state_sel_count(view) > 0;
    case CMD_PASTE:
        return app_file_clipboard_copy_count() > 0;
    case CMD_NEW_FOLDER: case CMD_CUT: case CMD_COPY: case CMD_MOVE_TO:
    case CMD_DUPLICATE: case CMD_EXTRACT: case CMD_COMPRESS:
    case CMD_PUT_AWAY:
        return 0;
    default:
        return enabled;
    }
}

int
app_connection_command(int command)
{
    FolderView *view;

    if (command == CMD_MANAGE_CONNECTIONS) {
        app_connections_show();
        return 1;
    }
    view = front_remote();
    if (!view) return 0;
    switch (command) {
    case CMD_COPY_TO: app_connection_download(view, NULL); return 1;
    case CMD_PASTE: upload_selection(view); return 1;
    case CMD_RENAME: change_selection(view, 0); return 1;
    case CMD_DELETE: case CMD_DELETE_NOW: change_selection(view, 1); return 1;
    case CMD_NEW_FOLDER: case CMD_CUT: case CMD_COPY: case CMD_MOVE_TO:
    case CMD_DUPLICATE: case CMD_EXTRACT: case CMD_COMPRESS:
    case CMD_PUT_AWAY:
        plat_beep();
        return 1;
    default:
        return 0;
    }
}
