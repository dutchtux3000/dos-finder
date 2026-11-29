#include "ui/finderui.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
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
#include "picture/picture.h"
#include "platform/plat.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

typedef struct {
    char path[FS_PATH_N];
    char folder[FS_PATH_N];
    char name[FS_NAME_N];
    int archive;
    int window;
    int opening;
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
        if (!copy || copy->opening) continue;
        used = 0;
        for (j = 0; j < UI_MAX_WINDOWS; j++) {
            w = &ui->windows[j];
            if (!w->in_use || !w->location) continue;
            path = w->location(w);
            if (!copy_contains(copy, path)) continue;
            used = 1;
            if (j == copy->window && plat_pathcasecmp(copy->path, path) == 0
                && strcmp(w->title, copy->name) != 0) {
                strcpy(w->title, copy->name);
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

static int open_copy(const char *folder, const char *remote,
                     const FolderRecord *record, UiWindow *replace);

void
app_connection_open_entry(FolderView *m, int idx)
{
    const FolderRecord *record;
    const char *dir;
    char path[FS_PATH_N], remote[FTP_FILE_PATH_N];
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
        err = open_copy(m->path, remote, record, NULL);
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
open_copy(const char *folder, const char *remote, const FolderRecord *record,
          UiWindow *replace)
{
    char dir[FS_PATH_N], path[FS_PATH_N], host[PLAT_PATH_N], ext[5];
    unsigned long started;
    FtpSession *session;
    FsHooks hooks;
    OpenCopy *copy;
    int archive, image, viewer, slot, fd, err, idx;

    session = app_connection_session(connection_path_id(folder));
    if (!session) return FTP_ERR_CLOSED;
    if (fs_is_app_name(record->label)
        && plat_pathcasecmp(strrchr(record->label, '.'), ".BAT") != 0) {
        ui_zoom_cancel();
        ui_alert("Use File > Copy To before running this program.");
        return 0;
    }
    archive = fs_is_zip_name(record->label);
    image = fs_is_image_name(record->label);
    viewer = archive || image || fs_is_sound_name(record->label);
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
        if (copy) {
            strcpy(copy->path, path);
            strcpy(copy->folder, image ? folder : "");
            strcpy(copy->name, record->label);
            copy->archive = archive;
            copy->window = -1;
            /* Opening can redraw before the viewer has published its location. */
            copy->opening = 1;
            g_copies[slot] = copy;
        }
        if (replace) {
            idx = -1;
            if (picture_replace_path(replace, path))
                idx = (int)(replace - ui_get()->windows);
        } else if (archive) idx = app_open_folder(path, -1, -1);
        else if (viewer) idx = editor_open_path(path);
        else idx = editor_open_copy(path, record->label);
        if (idx >= 0 && copy) {
            copy->window = idx;
            copy->opening = 0;
            app_connection_files_update();
            return 0;
        }
        if (copy) g_copies[slot] = NULL;
        if (idx < 0) ui_zoom_cancel();
    }
    remove_open_copy(path, host, archive);
    free(copy);
    return err;
}

/* Select by name so changes in the server's listing order do not change
 * the direction of a step. FTP filenames can differ only by case. */
static int
picture_name_order(const char *a, const char *b, int dir)
{
    int order;

    order = dir < 0 ? plat_pathcasecmp(b, a) : plat_pathcasecmp(a, b);
    if (order != 0) return order;
    return dir < 0 ? strcmp(b, a) : strcmp(a, b);
}

static const FolderRecord *
picture_neighbor(const FolderListing *listing, const char *name, int dir)
{
    const FolderRecord *edge, *near, *entry;
    int i, order;

    edge = near = NULL;
    for (i = 0; i < listing->n; i++) {
        entry = &listing->ents[i];
        if ((entry->attr & FS_ATTR_DIR) || !fs_is_image_name(entry->label)) continue;
        order = picture_name_order(entry->label, name, dir);
        if (order == 0) continue;
        if (!edge || picture_name_order(entry->label, edge->label, dir) < 0) edge = entry;
        if (order > 0 && (!near || picture_name_order(entry->label, near->label, dir) < 0))
            near = entry;
    }
    return near ? near : edge;
}

int
app_connection_picture_step(UiWindow *window, const char *path, int dir)
{
    OpenCopy *copy;
    FolderListing listing;
    const FolderRecord *neighbor;
    char remote[FTP_FILE_PATH_N];
    int i, err;

    for (i = 0; i < UI_MAX_WINDOWS + 1; i++) {
        copy = g_copies[i];
        if (copy && copy->folder[0] && copy_contains(copy, path)) break;
    }
    if (i == UI_MAX_WINDOWS + 1) return 0;
    if (copy->opening) return 1;

    /* The decoder may temporarily clear the old model while retrying
     * under memory pressure. Keep its download available for recovery. */
    copy->opening = 1;
    memset(&listing, 0, sizeof(listing));
    err = app_connection_list(copy->folder, &listing);
    if (!err) {
        neighbor = picture_neighbor(&listing, copy->name, dir);
        if (!neighbor) {
            plat_beep();
        } else {
            err = ftp_child_path(remote, sizeof(remote), connection_path_remote(copy->folder),
                                 neighbor->label);
            if (!err) err = open_copy(copy->folder, remote, neighbor, window);
        }
    }
    fs_listing_clear(&listing);
    copy->opening = 0;
    app_connection_files_update();
    report(err);
    return 1;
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

typedef struct {
    const FolderRecord *record;
    const char *name;
    char *renamed;
} DownloadItem;

/* One group per remote directory. Children are appended after their parent,
 * so the same list can discover the tree and then create it without recursion. */
typedef struct DownloadGroup {
    struct DownloadGroup *next;
    FolderListing listing;
    char remote[CONNECTION_PATH_N], dest[FS_PATH_N];
    int count;
    DownloadItem items[];
} DownloadGroup;

typedef struct {
    FtpSession *session;
    FsHooks hooks;
    DownloadGroup *head, *tail;
    unsigned long files, dirs, files_done, dirs_done, file_size;
    unsigned long long bytes, bytes_done;
    int component, path_limit, lfn, names_changed, subfolders_confirmed;
} DownloadPlan;

static int
download_pump(void *ctx)
{
    DownloadPlan *plan;

    plan = ctx;
    return plan->hooks.pump(plan->hooks.ctx);
}

static void
download_progress(DownloadPlan *plan, const char *remote, const char *local,
                  unsigned long current)
{
    unsigned long long done, total;
    unsigned long items, items_done;

    items = plan->files ? plan->files : plan->dirs;
    items_done = plan->files ? plan->files_done : plan->dirs_done;
    total = plan->bytes ? plan->bytes : items;
    done = plan->bytes ? plan->bytes_done + current : items_done;
    while (total > ULONG_MAX) {
        total >>= 1;
        done >>= 1;
    }
    plan->hooks.update(plan->hooks.ctx, remote, local, (unsigned long)done,
                       (unsigned long)total, items_done, items);
}

static void
download_update(void *ctx, const char *remote, const char *local, unsigned long done,
                unsigned long total, unsigned long n_done, unsigned long n_total)
{
    DownloadPlan *plan;

    (void)total;
    (void)n_done;
    (void)n_total;
    plan = ctx;
    if (done > plan->file_size) done = plan->file_size;
    download_progress(plan, remote, local, done);
}

static int
download_file(DownloadPlan *plan, const char *remote, const char *dir,
              const char *local, const DownloadItem *item)
{
    char tmp[PLAT_PATH_N], host[PLAT_PATH_N], scratch[FS_PATH_N];
    FsHooks transfer;
    int fd, err, replace;

    err = plat_host_path(local, host, sizeof(host));
    if (err) return err < 0 ? EINVAL : err;

    replace = fs_exists(local);
    if (replace && strcmp(item->name, item->record->label) != 0) return EEXIST;
    if (replace && fs_is_dir(local)) return EISDIR;
    if (replace) {
        err = plan->hooks.overwrite(plan->hooks.ctx, item->name, 0);
        if (err == FS_OW_CANCEL) return FS_ERR_CANCEL;
    }
    fd = local_temp(dir, ".TMP", scratch, tmp);
    if (fd < 0) return errno ? errno : EIO;
    memset(&transfer, 0, sizeof(transfer));
    transfer.ctx = plan;
    transfer.pump = download_pump;
    transfer.update = download_update;
    plan->file_size = item->record->size;
    err = receive_file(plan->session, remote, fd, plan->file_size, local, &transfer);
    if (!err && !replace && fs_exists(local)) err = EEXIST;
    if (!err) err = commit_download(dir, tmp, host, replace);
    if (err) remove(tmp);
    return err;
}

static int
name_reserved(const DownloadItem *items, int n, const char *name)
{
    int i;

    for (i = 0; i < n; i++) {
        if (items[i].name && plat_pathcasecmp(items[i].name, name) == 0)
            return 1;
    }
    return 0;
}

static int
plan_names(DownloadPlan *plan, DownloadGroup *group)
{
    char candidate[FS_NAME_N];
    DownloadItem *item;
    const char *name;
    int left, limit, len, i, number, used, directory, err;

    len = (int)strlen(group->dest);
    left = plan->path_limit - 1 - len;
    if (len > 0 && group->dest[len - 1] != '/' && group->dest[len - 1] != '\\') left--;
    limit = plan->component < left ? plan->component : left;
    if (group->count && limit < 1) return ENAMETOOLONG;

    /* Reserve valid originals first. Renaming colliding directories keeps
     * each downloaded tree in its own local folder. */
    for (i = 0; i < group->count; i++) {
        item = &group->items[i];
        name = item->record->label;
        if ((int)strlen(name) > limit || !fs_valid_component(name)
            || (!plan->lfn && !fs_valid_83(name))
            || name_reserved(group->items, i, name))
            continue;
        if (group == plan->head && (item->record->attr & FS_ATTR_DIR)) {
            err = fs_name_taken(group->dest, name, &used);
            if (err) return err;
            if (used) continue;
        }
        item->name = name;
    }

    for (i = 0; i < group->count; i++) {
        item = &group->items[i];
        if (item->name) continue;
        directory = (item->record->attr & FS_ATTR_DIR) != 0;
        for (number = 0; number <= 999; number++) {
            err = fs_fit_copy_name(item->record->label, directory, plan->lfn,
                                   limit, number, candidate);
            if (err) return err;
            if (name_reserved(group->items, group->count, candidate)) continue;
            if (group == plan->head) {
                err = fs_name_taken(group->dest, candidate, &used);
                if (err) return err;
                if (used) continue;
            }
            break;
        }
        if (number > 999) return EEXIST;
        item->renamed = strdup(candidate);
        if (!item->renamed) return ENOMEM;
        item->name = item->renamed;
        plan->names_changed = 1;
    }
    return 0;
}

static DownloadGroup *
append_group(DownloadPlan *plan, const char *remote, const char *local, int count)
{
    DownloadGroup *group;

    group = calloc(1, sizeof(*group) + (size_t)count * sizeof(*group->items));
    if (!group) return NULL;
    strcpy(group->remote, remote);
    strcpy(group->dest, local);
    group->count = count;
    if (plan->tail) plan->tail->next = group;
    else plan->head = group;
    plan->tail = group;
    return group;
}

static void
clear_download(DownloadPlan *plan)
{
    DownloadGroup *group;
    int i;

    while (plan->head) {
        group = plan->head;
        plan->head = group->next;
        for (i = 0; i < group->count; i++) free(group->items[i].renamed);
        fs_listing_clear(&group->listing);
        free(group);
    }
}

static int
plan_folder(DownloadPlan *plan, const char *remote, const char *local)
{
    FolderListing listing;
    DownloadGroup *group;
    int i, err;

    if (download_pump(plan)) return FS_ERR_CANCEL;
    if (strlen(remote) >= CONNECTION_PATH_N) return ENAMETOOLONG;
    memset(&listing, 0, sizeof(listing));
    err = ftp_list(plan->session, remote, &listing, &plan->hooks, NULL);
    if (!err && listing.truncated) err = FS_ERR_TOOMANY;
    group = err ? NULL : append_group(plan, remote, local, listing.n);
    if (!group) {
        fs_listing_clear(&listing);
        return err ? err : ENOMEM;
    }
    group->listing = listing;
    for (i = 0; i < listing.n; i++) {
        group->items[i].record = &listing.ents[i];
        if ((listing.ents[i].attr & FS_ATTR_DIR) && !plan->subfolders_confirmed) {
            if (ui_confirm("The selection contains subfolders. "
                           "Download all selected items and their contents?",
                           "Cancel", "Download") != 2)
                return FS_ERR_CANCEL;
            plan->subfolders_confirmed = 1;
        }
    }
    return 0;
}

static int
plan_download(DownloadPlan *plan, const FolderView *m, const char *dest, int count)
{
    DownloadGroup *group;
    DownloadItem *item;
    char remote[FTP_FILE_PATH_N], local[FS_PATH_N];
    int i, n, err;

    group = append_group(plan, connection_path_remote(m->path), dest, count);
    if (!group) return ENOMEM;
    n = 0;
    for (i = 0; i < m->n; i++) {
        if (m->ents[i].selected) group->items[n++].record = m->ents[i].file;
    }

    for (; group; group = group->next) {
        err = plan_names(plan, group);
        if (err) return err;
        for (i = 0; i < group->count; i++) {
            item = &group->items[i];
            err = ftp_child_path(remote, sizeof(remote), group->remote, item->record->label);
            if (err) return err;
            if (item->record->attr & FS_ATTR_DIR) plan->dirs++;
            else {
                plan->files++;
                if (ULLONG_MAX - plan->bytes < item->record->size) return EFBIG;
                plan->bytes += item->record->size;
            }
            plan->hooks.discover(plan->hooks.ctx, "Copy", remote, plan->files, plan->dirs);
            if (download_pump(plan)) return FS_ERR_CANCEL;
            if (item->record->attr & FS_ATTR_DIR) {
                if (fs_join(local, sizeof(local), group->dest, item->name) != 0)
                    return ENAMETOOLONG;
                err = plan_folder(plan, remote, local);
                if (err) return err;
            }
        }
    }
    return 0;
}

static int
run_download(DownloadPlan *plan)
{
    DownloadGroup *group;
    DownloadItem *item;
    char remote[FTP_FILE_PATH_N], local[FS_PATH_N];
    unsigned long started;
    unsigned long long total;
    int i, err;

    total = plan->bytes ? plan->bytes : (plan->files ? plan->files : plan->dirs);
    while (total > ULONG_MAX) total >>= 1;
    plan->hooks.discover(plan->hooks.ctx, "Copy", NULL,
                         plan->files ? plan->files : plan->dirs, 0);
    plan->hooks.begin(plan->hooks.ctx, "Copy", (unsigned long)total);
    for (group = plan->head; group; group = group->next) {
        for (i = 0; i < group->count; i++) {
            item = &group->items[i];
            err = ftp_child_path(remote, sizeof(remote), group->remote, item->record->label);
            if (err) return err;
            if (fs_join(local, sizeof(local), group->dest, item->name) != 0)
                return ENAMETOOLONG;
            download_progress(plan, remote, local, 0);
            if (download_pump(plan)) return FS_ERR_CANCEL;
            if (item->record->attr & FS_ATTR_DIR) {
                err = fs_mkdir(group->dest, item->name);
                if (err) return err;
                plan->dirs_done++;
            } else {
                started = plat_msec();
                err = download_file(plan, remote, group->dest, local, item);
                if (err) {
                    plat_log_step(started, "ftp copy %s -> %s: %d (%s)",
                                  remote, local, err, ftp_error(err));
                    return err;
                }
                plan->bytes_done += item->record->size;
                plan->files_done++;
            }
            download_progress(plan, remote, local, 0);
        }
    }
    return 0;
}

void
app_connection_download(FolderView *m, const char *dest)
{
    DownloadPlan plan;
    char chosen[FS_PATH_N];
    unsigned long started;
    int count, err;

    count = folder_state_sel_count(m);
    if (!count) {
        plat_beep();
        return;
    }
    if (!dest) {
        if (!fileui_pick_folder(chosen, sizeof(chosen))) return;
        dest = chosen;
    }
    if (!fs_is_dir(dest) || app_path_is_locked(dest) || fs_zip_contains(dest)) {
        ui_error("Choose a writable local folder.");
        return;
    }
    memset(&plan, 0, sizeof(plan));
    plan.session = app_connection_session(connection_path_id(m->path));
    if (!plan.session) {
        report(FTP_ERR_CLOSED);
        return;
    }

    started = plat_msec();
    plat_log("ftp download begin %s -> %s, %d selected", m->path, dest, count);
    plan.hooks = app_operation_hooks();
    plan.hooks.discover(plan.hooks.ctx, "Copy", NULL, 0, 0);
    plan.lfn = plat_name_limits(dest, &plan.component, &plan.path_limit);
    if (plan.path_limit > FS_PATH_N) plan.path_limit = FS_PATH_N;
    err = plan_download(&plan, m, dest, count);
    if (!err && plan.names_changed
        && ui_confirm("Some files or folders need new names at this destination. Continue?",
                      "Cancel", "Copy") != 2)
        err = FS_ERR_CANCEL;
    plat_log_step(started, "ftp download plan %s -> %s: %lu files, %lu folders, error %d (%s)",
                  m->path, dest, plan.files, plan.dirs, err, ftp_error(err));
    if (!err) err = run_download(&plan);
    plan.hooks.end(plan.hooks.ctx);
    plat_log_step(started, "ftp download end %s -> %s: %lu files, %lu folders, error %d (%s)",
                  m->path, dest, plan.files_done, plan.dirs_done, err, ftp_error(err));
    clear_download(&plan);
    if (plan.files_done || plan.dirs_done) app_refresh_folders();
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
            const char *local, int *uploaded)
{
    static unsigned long serial;
    const FolderRecord *existing;
    char host[PLAT_PATH_N], remote[FTP_FILE_PATH_N], tmp[FTP_FILE_PATH_N];
    char name[FS_NAME_N], temp_name[28];
    struct stat info;
    FsHooks hooks;
    FILE *file;
    unsigned long started;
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
    } while (strcasecmp(name, temp_name) == 0 || remote_record(listing, temp_name));
    err = ftp_child_path(tmp, sizeof(tmp), dir, temp_name);
    if (err) return err;
    started = plat_msec();
    plat_log("ftp upload begin %s -> %s", local, remote);
    file = fopen(host, "rb");
    if (!file) {
        err = errno ? errno : EIO;
        plat_log_step(started, "ftp upload open %s: %d (%s)", local, err, ftp_error(err));
        return err;
    }

    hooks.discover(hooks.ctx, "Copy", local, 1, 0);
    hooks.begin(hooks.ctx, "Copy", (unsigned long)info.st_size);
    if (hooks.pump(hooks.ctx)) {
        fclose(file);
        err = FS_ERR_CANCEL;
    } else {
        err = ftp_transfer(session, tmp, file, 1, (unsigned long)info.st_size, local, &hooks);
        if (!err && ferror(file)) err = EIO;
        if (fclose(file) != 0 && !err) err = errno ? errno : EIO;
        if (!err) err = ftp_rename(session, tmp, remote);
        if (err) ftp_delete(session, tmp, 0);
        else (*uploaded)++;
    }
    hooks.end(hooks.ctx);
    plat_log_step(started, "ftp upload %s -> %s: %d (%s)", local, remote, err, ftp_error(err));
    return err;
}

void
app_connection_upload(const char *dest, char *const *sources, int count)
{
    FtpSession *session;
    const char *dir;
    FolderListing listing;
    unsigned long started;
    int i, err, uploaded;

    dir = connection_path_remote(dest);
    session = app_connection_session(connection_path_id(dest));
    if (!session || !dir) {
        report(FTP_ERR_CLOSED);
        return;
    }
    started = plat_msec();
    plat_log("ftp upload batch begin %s: %d files", dest, count);
    for (i = 0; i < count; i++) {
        if (!fs_volume_of(sources[i]) || fs_zip_is_inside(sources[i]) || fs_is_dir(sources[i])) {
            plat_log_step(started, "ftp upload source %s: %d (%s)",
                          sources[i], EINVAL, ftp_error(EINVAL));
            ui_error("Select local files to upload.");
            return;
        }
    }
    uploaded = 0;
    memset(&listing, 0, sizeof(listing));
    err = app_connection_list(dest, &listing);
    for (i = 0; !err && i < count; i++)
        err = upload_file(session, dir, &listing, sources[i], &uploaded);
    fs_listing_clear(&listing);
    plat_log_step(started, "ftp upload batch %s: %d of %d files, error %d (%s)",
                  dest, uploaded, count, err, ftp_error(err));
    report(err);
    if (uploaded) app_connection_refresh_folder(dest);
}

static void
upload_selection(FolderView *m)
{
    char *sources[APP_SEL_MAX];
    int count;

    count = app_file_clipboard_copy_paths(sources, APP_SEL_MAX);
    if (count)
        app_connection_upload(m->path, sources, count);
    else
        ui_alert("Use Edit > Copy on local files before pasting here.");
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
