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
#include "shell/app.h"
#include "shell/connections.h"
#include "shell/menus.h"
#include "shell/operation_ui.h"
#include "shell/selection.h"
#include "shell/window.h"
#include "apps/editor/editor.h"
#include "fileui/fileui.h"
#include "apps/picture/picture.h"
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
    struct DownloadGroup *children;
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
plan_folder(DownloadPlan *plan, const char *remote, const char *local,
            DownloadItem *parent)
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
    parent->children = group;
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
plan_download(DownloadPlan *plan)
{
    DownloadGroup *group;
    DownloadItem *item;
    char remote[FTP_FILE_PATH_N], local[FS_PATH_N];
    int i, err;

    for (group = plan->head; group; group = group->next) {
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
                err = plan_folder(plan, remote, local, item);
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

static const FolderRecord *remote_record(const FolderListing *listing, const char *name);
static void close_remote_subtree(unsigned long id, const char *remote);

static int
remove_download_item(DownloadPlan *plan, const char *dir, const DownloadItem *item)
{
    const DownloadGroup *children;
    char path[FTP_FILE_PATH_N];
    int i, err;

    children = item->children;
    err = ftp_child_path(path, sizeof(path), dir, item->record->label);
    for (i = 0; !err && children && i < children->count; i++)
        err = remove_download_item(plan, path, &children->items[i]);
    if (err) return err;
    plan->hooks.update(plan->hooks.ctx, path, NULL, 0, 0, 0, 0);
    if (download_pump(plan)) return FS_ERR_CANCEL;
    return ftp_delete(plan->session, path, children != NULL);
}

static void
download_selection(const char *source, const FolderView *view, char **names,
                   int count, const char *dest, int cut)
{
    DownloadPlan plan;
    DownloadGroup *root;
    char remote[FTP_FILE_PATH_N];
    unsigned long id, started;
    int i, n, err;

    if (!fs_is_dir(dest) || app_path_is_locked(dest) || fs_zip_contains(dest)) {
        ui_error("Choose a writable local folder.");
        return;
    }
    memset(&plan, 0, sizeof(plan));
    id = connection_path_id(source);
    plan.session = app_connection_session(id);
    if (!plan.session) {
        report(FTP_ERR_CLOSED);
        return;
    }

    started = plat_msec();
    plat_log("ftp download begin %s -> %s, %d selected, move=%d", source, dest, count, cut);
    plan.hooks = app_operation_hooks();
    plan.hooks.discover(plan.hooks.ctx, "Copy", NULL, 0, 0);
    plan.lfn = plat_name_limits(dest, &plan.component, &plan.path_limit);
    if (plan.path_limit > FS_PATH_N) plan.path_limit = FS_PATH_N;
    root = append_group(&plan, connection_path_remote(source), dest, count);
    err = root ? 0 : ENOMEM;
    if (root && view) {
        n = 0;
        for (i = 0; i < view->n; i++) {
            if (view->ents[i].selected) root->items[n++].record = view->ents[i].file;
        }
    } else if (root) {
        err = ftp_list(plan.session, root->remote, &root->listing, &plan.hooks, NULL);
        for (i = 0; !err && i < count; i++) {
            root->items[i].record = remote_record(&root->listing, names[i]);
            if (!root->items[i].record) err = ENOENT;
        }
    }
    if (!err) err = plan_download(&plan);
    if (!err && plan.names_changed
        && ui_confirm("Some files or folders need new names at this destination. Continue?",
                      "Cancel", "Copy") != 2)
        err = FS_ERR_CANCEL;
    plat_log_step(started, "ftp download plan %s -> %s: %lu files, %lu folders, error %d (%s)",
                  source, dest, plan.files, plan.dirs, err, ftp_error(err));
    if (!err) err = run_download(&plan);
    plan.hooks.end(plan.hooks.ctx);
    if (!err && cut) {
        plan.hooks.begin(plan.hooks.ctx, "Delete", 0);
        for (i = 0; !err && i < count; i++) {
            err = remove_download_item(&plan, root->remote, &root->items[i]);
            if (!err) {
                names[i] = NULL;
                if (root->items[i].children
                    && !ftp_child_path(remote, sizeof(remote), root->remote,
                                       root->items[i].record->label))
                    close_remote_subtree(id, remote);
            }
        }
        plan.hooks.end(plan.hooks.ctx);
        app_connection_refresh_folder(source);
    }
    plat_log_step(started, "ftp download end %s -> %s: %lu files, %lu folders, error %d (%s)",
                  source, dest, plan.files_done, plan.dirs_done, err, ftp_error(err));
    clear_download(&plan);
    if (plan.files_done || plan.dirs_done) app_refresh_folders();
    if (names && err == FS_ERR_CANCEL)
        ui_alert(cut ? "Move was cancelled." : "Copy was cancelled.");
    else
        report(err);
}

void
app_connection_download(FolderView *m, const char *dest)
{
    char chosen[FS_PATH_N];
    int count;

    count = folder_state_sel_count(m);
    if (!count) {
        plat_beep();
        return;
    }
    if (!dest) {
        if (!fileui_pick_folder(chosen, sizeof(chosen))) return;
        dest = chosen;
    }
    download_selection(m->path, m, NULL, count, dest, 0);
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

typedef struct UploadItem {
    struct UploadItem *next, *children;
    unsigned long size;
    int directory;
    char name[];
} UploadItem;

static void
free_upload(UploadItem *item)
{
    UploadItem *next;

    while (item) {
        next = item->next;
        free_upload(item->children);
        free(item);
        item = next;
    }
}

static int
source_child(FtpSession *session, const char *dir, const char *name, char *path)
{
    if (session) return ftp_child_path(path, FTP_FILE_PATH_N, dir, name);
    return fs_join(path, FS_PATH_N, dir, name) ? ENAMETOOLONG : 0;
}

static int
plan_upload(FtpSession *session, const char *path, const char *name,
            unsigned long size, int directory, UploadItem **out, FsHooks *hooks)
{
    FolderListing listing;
    UploadItem *item, **child;
    const FolderRecord *record;
    char next[FTP_FILE_PATH_N];
    int i, err;

    if (hooks->pump(hooks->ctx)) return FS_ERR_CANCEL;
    item = calloc(1, sizeof(*item) + strlen(name) + 1);
    if (!item) return ENOMEM;
    strcpy(item->name, name);
    item->directory = directory;
    item->size = size;
    *out = item;
    if (!directory) return 0;

    memset(&listing, 0, sizeof(listing));
    err = session ? ftp_list(session, path, &listing, hooks, NULL)
                  : fs_listing_read(&listing, path);
    if (!err && listing.truncated) err = FS_ERR_TOOMANY;
    child = &item->children;
    for (i = 0; !err && i < listing.n; i++) {
        record = &listing.ents[i];
        err = source_child(session, path, record->label, next);
        if (!err)
            err = plan_upload(session, next, record->label, record->size,
                              (record->attr & FS_ATTR_DIR) != 0, child, hooks);
        if (!err) child = &(*child)->next;
    }
    fs_listing_clear(&listing);
    return err;
}

static int
send_file(FtpSession *session, const char *dir, const char *remote,
          const FolderListing *listing, const char *local, unsigned long size,
          FsHooks *hooks)
{
    static unsigned long serial;
    char host[PLAT_PATH_N], tmp[FTP_FILE_PATH_N], temp_name[13];
    FILE *file;
    int err;

    do {
        snprintf(temp_name, sizeof(temp_name), "F%07lX.TMP",
                 (plat_msec() + ++serial) & 0xfffffffUL);
    } while (strcasecmp(strrchr(remote, '/') + 1, temp_name) == 0
             || remote_record(listing, temp_name));
    err = ftp_child_path(tmp, sizeof(tmp), dir, temp_name);
    if (err) return err;
    if (plat_host_path(local, host, sizeof(host)) != 0) return EINVAL;
    file = fopen(host, "rb");
    if (!file) return errno ? errno : EIO;

    if (hooks->pump(hooks->ctx)) {
        fclose(file);
        return FS_ERR_CANCEL;
    }
    err = ftp_transfer(session, tmp, file, 1, size, local, hooks);
    if (!err && ferror(file)) err = EIO;
    if (fclose(file) != 0 && !err) err = errno ? errno : EIO;
    if (!err) err = ftp_rename(session, tmp, remote);
    if (err) ftp_delete(session, tmp, 0);
    return err;
}

static int
upload_file(FtpSession *from, FtpSession *to, const char *source,
            const char *dir, const char *remote, const FolderListing *listing,
            unsigned long size, FsHooks *hooks)
{
    char host[PLAT_PATH_N], scratch[FS_PATH_N], tempdir[FS_PATH_N];
    struct stat info;
    const char *local;
    unsigned long started;
    int fd, err;

    started = plat_msec();
    plat_log("ftp upload begin %s -> %s", source, remote);
    hooks->discover(hooks->ctx, "Copy", source, 1, 0);
    local = source;
    fd = -1;
    err = 0;
    if (from) {
        fs_temp_directory(tempdir, sizeof(tempdir));
        fd = local_temp(tempdir, ".TMP", scratch, host);
        if (fd < 0) err = errno ? errno : EIO;
        else {
            hooks->begin(hooks->ctx, "Copy", size);
            err = receive_file(from, source, fd, size, scratch, hooks);
            local = scratch;
        }
    } else if (plat_host_path(source, host, sizeof(host)) != 0) {
        err = EINVAL;
    }
    if (!err && stat(host, &info) != 0) err = errno ? errno : EIO;
    if (!err && (!S_ISREG(info.st_mode) || info.st_size < 0)) err = EINVAL;
    if (!err) {
        size = (unsigned long)info.st_size;
        hooks->begin(hooks->ctx, "Copy", size);
        err = send_file(to, dir, remote, listing, local, size, hooks);
    }
    if (fd >= 0) remove(host);
    plat_log_step(started, "ftp upload %s -> %s: %d (%s)", source, remote, err, ftp_error(err));
    return err;
}

static int
upload_tree(FtpSession *from, FtpSession *to, const char *source, const char *dir,
            const char *remote, const UploadItem *item, const FolderListing *listing,
            FsHooks *hooks, int *changed)
{
    const UploadItem *child;
    FolderListing empty;
    char next_src[FTP_FILE_PATH_N], next_dest[FTP_FILE_PATH_N];
    int err;

    if (hooks->pump(hooks->ctx)) return FS_ERR_CANCEL;
    if (!item->directory) {
        err = upload_file(from, to, source, dir, remote, listing, item->size, hooks);
        if (!err) *changed = 1;
        return err;
    }

    if (!connection_remote_path_valid(remote)) return ENAMETOOLONG;
    err = ftp_mkdir(to, remote);
    if (!err) *changed = 1;
    memset(&empty, 0, sizeof(empty));
    for (child = item->children; !err && child; child = child->next) {
        err = source_child(from, source, child->name, next_src);
        if (!err) err = ftp_child_path(next_dest, sizeof(next_dest), remote, child->name);
        if (!err)
            err = upload_tree(from, to, next_src, remote, next_dest, child, &empty,
                              hooks, changed);
    }
    return err;
}

static int
remove_local_upload(const char *path, int directory)
{
    char host[PLAT_PATH_N];
    int err;

    err = plat_host_path(path, host, sizeof(host));
    if (err) return err > 0 ? err : EINVAL;
    err = directory ? rmdir(host) : unlink(host);
    return err ? (errno ? errno : EIO) : 0;
}

static int
remove_upload(FtpSession *session, const char *path, const UploadItem *item,
              FsHooks *hooks)
{
    const UploadItem *child;
    char next[FTP_FILE_PATH_N];
    int err;

    err = 0;
    for (child = item->children; !err && child; child = child->next) {
        err = source_child(session, path, child->name, next);
        if (!err) err = remove_upload(session, next, child, hooks);
    }
    if (err) return err;
    hooks->update(hooks->ctx, path, NULL, 0, 0, 0, 0);
    if (hooks->pump(hooks->ctx)) return FS_ERR_CANCEL;
    if (session) return ftp_delete(session, path, item->directory);
    return remove_local_upload(path, item->directory);
}

static int
remote_duplicate(const FolderListing *listing, const char *name, int directory, char *out)
{
    const char *ext;
    int i, stem, max_stem;

    ext = directory ? NULL : strrchr(name, '.');
    if (!ext || ext == name || strlen(ext) > FS_NAME_N - 9) ext = name + strlen(name);
    stem = (int)(ext - name);
    max_stem = FS_NAME_N - 7 - (int)strlen(ext);
    if (stem > max_stem) stem = max_stem;
    for (i = 1; i <= 999; i++) {
        snprintf(out, FS_NAME_N, "%.*s (%d)%s", stem, name, i, ext);
        if (!remote_record(listing, out)) return 0;
    }
    return EEXIST;
}

static void
upload_selection(const char *source, const char *dest, char *const *items,
                 int count, char **moved)
{
    FtpSession *from, *to;
    const FolderRecord *record, *existing;
    const char *src_dir, *dir;
    FolderListing src_listing, dest_listing;
    UploadItem *tree;
    FsHooks hooks;
    char local_name[FS_NAME_N], name[FS_NAME_N];
    char src[FTP_FILE_PATH_N], target[FTP_FILE_PATH_N];
    unsigned long id, started;
    int i, err, directory, changed, removing, same_folder;
    size_t len;

    id = connection_path_id(source);
    from = app_connection_session(id);
    to = app_connection_session(connection_path_id(dest));
    if ((id && !from) || !to) {
        report(FTP_ERR_CLOSED);
        return;
    }
    src_dir = connection_path_remote(source);
    dir = connection_path_remote(dest);
    same_folder = source && strcmp(source, dest) == 0;
    if (moved && same_folder) {
        for (i = 0; i < count; i++) moved[i] = NULL;
        return;
    }
    started = plat_msec();
    plat_log("ftp upload batch begin %s -> %s: %d items, move=%d",
             from ? source : "local", dest, count, moved != NULL);
    memset(&src_listing, 0, sizeof(src_listing));
    memset(&dest_listing, 0, sizeof(dest_listing));
    hooks = app_operation_hooks();
    err = 0;
    changed = removing = 0;
    if (from) err = app_connection_list(source, &src_listing);
    if (!err) err = app_connection_list(dest, &dest_listing);
    if (!err && dest_listing.truncated) err = FS_ERR_TOOMANY;
    for (i = 0; !err && i < count; i++) {
        record = from ? remote_record(&src_listing, items[i]) : NULL;
        if (from) {
            if (!record) {
                err = ENOENT;
                break;
            }
            strcpy(local_name, record->label);
            directory = (record->attr & FS_ATTR_DIR) != 0;
            err = source_child(from, src_dir, local_name, src);
            if (err) break;
            len = strlen(src);
            if (from == to && directory && strncmp(dir, src, len) == 0
                && (!dir[len] || dir[len] == '/')) {
                err = FS_ERR_SELF;
                break;
            }
        } else {
            if (!fs_volume_of(items[i]) || fs_zip_is_inside(items[i])
                || (moved && app_path_is_locked(items[i]))) {
                err = EACCES;
                break;
            }
            strcpy(src, items[i]);
            fs_basename(src, local_name, sizeof(local_name));
            directory = fs_is_dir(src);
        }
        strcpy(name, local_name);
        if (same_folder) {
            err = remote_duplicate(&dest_listing, local_name, directory, name);
            if (err) break;
        }
        err = ftp_child_path(target, sizeof(target), dir, name);
        if (err) break;
        existing = remote_record(&dest_listing, name);
        if (existing) {
            /* Two profiles can point to the same server directory. A
             * cross-connection move must never replace its own source. */
            if (directory || (existing->attr & FS_ATTR_DIR)
                || (from && from != to && moved)) {
                err = EEXIST;
                break;
            }
            if (hooks.overwrite(hooks.ctx, name, 0) != FS_OW_REPLACE) {
                err = FS_ERR_CANCEL;
                break;
            }
        }

        if (from && from == to && moved) {
            ui_cursor_begin_wait();
            err = ftp_rename(to, src, target);
            ui_cursor_end_wait();
            if (!err) changed = removing = 1;
        } else {
            hooks.discover(hooks.ctx, "Copy", src, 0, 0);
            tree = NULL;
            err = plan_upload(from, src, local_name, record ? record->size : 0,
                              directory, &tree, &hooks);
            if (!err)
                err = upload_tree(from, to, src, dir, target, tree, &dest_listing,
                                  &hooks, &changed);
            hooks.end(hooks.ctx);
            if (!err && moved) {
                removing = 1;
                hooks.begin(hooks.ctx, "Delete", 0);
                err = remove_upload(from, src, tree, &hooks);
                hooks.end(hooks.ctx);
            }
            free_upload(tree);
        }
        if (!err && moved) {
            if (from && directory) close_remote_subtree(id, src);
            moved[i] = NULL;
        }
        if (!err && i + 1 < count) {
            fs_listing_clear(&dest_listing);
            err = app_connection_list(dest, &dest_listing);
        }
    }
    fs_listing_clear(&dest_listing);
    fs_listing_clear(&src_listing);
    plat_log_step(started, "ftp upload batch %s -> %s: error %d (%s)",
                  from ? source : "local", dest, err, ftp_error(err));
    if (changed) app_connection_refresh_folder(dest);
    if (removing) {
        if (from) app_connection_refresh_folder(source);
        else app_refresh_folders();
    }
    if (source && err == FS_ERR_CANCEL)
        ui_alert(moved ? "Move was cancelled." : "Copy was cancelled.");
    else
        report(err);
}

void
app_connection_upload(const char *dest, char *const *sources, int count)
{
    unsigned long started;
    int i;

    started = plat_msec();
    for (i = 0; i < count; i++) {
        if (!fs_volume_of(sources[i]) || fs_zip_is_inside(sources[i]) || fs_is_dir(sources[i])) {
            plat_log_step(started, "ftp upload source %s -> %s: %d (%s)",
                          sources[i], dest, EINVAL, ftp_error(EINVAL));
            ui_error("Select local files to upload.");
            return;
        }
    }
    upload_selection(NULL, dest, sources, count, NULL);
}

void
app_connection_paste(const char *source, char **items, int count, const char *dest, int cut)
{
    if (connection_path_id(dest))
        upload_selection(source, dest, items, count, cut ? items : NULL);
    else
        download_selection(source, NULL, items, count, dest, cut);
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
    case CMD_CUT: case CMD_COPY: case CMD_COPY_TO: case CMD_DELETE: case CMD_DELETE_NOW:
        return folder_state_sel_count(view) > 0;
    case CMD_RENAME:
        return folder_state_sel_count(view) == 1;
    case CMD_GET_INFO:
        return folder_state_primary(view) != NULL;
    case CMD_OPEN:
        return folder_state_sel_count(view) > 0;
    case CMD_NEW_FOLDER: case CMD_MOVE_TO:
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
    case CMD_RENAME: change_selection(view, 0); return 1;
    case CMD_DELETE: case CMD_DELETE_NOW: change_selection(view, 1); return 1;
    case CMD_NEW_FOLDER: case CMD_MOVE_TO:
    case CMD_DUPLICATE: case CMD_EXTRACT: case CMD_COMPRESS:
    case CMD_PUT_AWAY:
        plat_beep();
        return 1;
    default:
        return 0;
    }
}
