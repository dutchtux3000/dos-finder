#include "shell/desktop_model.h"
#include "shell/connections.h"
#include "fileui/fileui.h"
#include "shell/window.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "shell/app.h"
#include "apps/search/search.h"
#include "shell/selection.h"
#include "shell/operation_ui.h"
#include "platform/plat.h"
#include "apps/editor/editor.h"
#include "apps/picture/picture.h"
#include "apps/cd/cdplay.h"
#include "apps/help/topics.h"

void
app_eject_sel(void)
{
    int letter, err;
    unsigned long id;

    id = app_connection_eject_target();
    if (id) {
        app_connection_eject(id);
        return;
    }
    letter = app_selection_cdrom();
    if (!letter) return;
    if (cdplay_drive() == letter) {
        plat_log("eject %c: blocked while CD player is playing", letter);
        ui_error("Stop CD playback before ejecting this drive.");
        return;
    }
    ui_cursor_begin_wait();
    err = plat_eject(letter);
    ui_cursor_end_wait();
    if (err != 0) {
        ui_error("Cannot open the CD-ROM tray.");
    }
}

void
app_open_desk_icon(int idx)
{
    UiState *ui;
    UiDeskIcon *d;
    ui = ui_get();
    if (idx < 0 || idx >= ui->ndesk) {
        return;
    }
    d = &ui->desk[idx];
    ui_zoom_from(d->x, d->y, UI_ICON, UI_ICON);
    if (app_desktop_data(d)->connection) {
        if (app_connection_open(app_desktop_data(d)->connection, 0) < 0)
            ui_zoom_cancel();
        return;
    }
    if (app_desktop_data(d)->is_trash) {
        char trash[FS_PATH_N];

        if (fs_trash_path(trash, (int)sizeof(trash)) != 0) {
            ui_zoom_cancel();
            ui_error("This disk has no Trash.");
            return;
        }
        if (!fs_is_dir(trash)) {
            ui_zoom_cancel();
            ui_alert("The Trash is empty.");
            return;
        }
        app_open_folder(trash, -1, -1);
        return;
    }
    if (app_desktop_data(d)->path[0] && fs_is_dir(app_desktop_data(d)->path)) {
        app_open_folder(app_desktop_data(d)->path, -1, -1);
        return;
    }
    if (fs_is_app_name(app_desktop_data(d)->path)) {
        app_run_program(app_desktop_data(d)->path);
        return;
    }
    editor_open_path(app_desktop_data(d)->path);
}

void
app_open_selection(void)
{
    FolderView *m;
    FolderItem *e;
    UiState *ui;
    int i, opened;

    if (app_search_front_is()) {
        app_search_open_selection();
        return;
    }
    m = app_selection_front_folder();
    if (m) {
        e = folder_state_primary(m);
        if (e == NULL) {
            ui_alert("Select a folder to open.");
            return;
        }
        app_open_entry(m, m->primary);
        return;
    }
    ui = ui_get();
    opened = 0;
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected) {
            app_open_desk_icon(i);
            opened = 1;
        }
    }
    if (!opened) {
        char dest[FS_PATH_N];
        if (fileui_pick_file(dest, (int)sizeof(dest))) {
            if (fs_is_dir(dest)) {
                app_open_folder(dest, -1, -1);
            } else {
                editor_open_path(dest);
            }
        }
    }
}

void
app_new_folder(void)
{
    FolderView *m;
    char name[UI_FIELD_N], path[FS_PATH_N], dir[FS_PATH_N];
    int e, i;

    m = app_selection_front_folder();
    if (m) {
        strncpy(dir, m->path, FS_PATH_N - 1);
        dir[FS_PATH_N - 1] = '\0';
    } else if (fs_desktop_path(dir, (int)sizeof(dir)) != 0) {
        ui_alert("Open a folder to create a new folder.");
        return;
    }
    if (!fileui_prompt_name("Name for the new folder:", "Create", "NEWFOLDR", name,
                   (int)sizeof(name), dir)) {
        return;
    }
    if (name[0] == '\0') {
        return;
    }
    e = fs_mkdir(dir, name);
    if (e != 0) {
        ui_error(fs_err_text(e));
        return;
    }
    app_refresh_folders();
    if (m) {
        for (i = 0; i < m->n; i++) {
            if (plat_pathcasecmp(m->ents[i].file->label, name) == 0) {
                folder_state_clear_sel(m);
                m->ents[i].selected = 1;
                m->primary = i;
                m->anchor = i;
                break;
            }
        }
    } else if (fs_join(path, (int)sizeof(path), dir, name) == 0) {
        app_selection_select_desktop_path(path);
    }
}

static int
duplicate_in_dir(const char *dir, const char *src, const char *src_name,
                 char *out_path, int out_n)
{
    char destname[FS_NAME_N];
    char *srcs[1], *names[1];
    FsHooks h;
    int e;

    e = fs_duplicate_name(dir, src_name, destname, sizeof(destname));
    if (e != 0) {
        return e;
    }
    srcs[0] = (char *)src;
    names[0] = destname;
    h = app_operation_hooks();
    e = fs_copy_as(srcs, 1, dir, names, 0, &h);
    if (e == 0 && fs_join(out_path, out_n, dir, destname) != 0) {
        return ENAMETOOLONG;
    }
    return e;
}

void
app_duplicate(void)
{
    FolderView *m;
    char src[FS_PATH_N], dir[FS_PATH_N], base[FS_PATH_N], created[FS_PATH_N];
    int e, i, on_desk;
    FolderItem *pe;
    UiState *ui;

    created[0] = '\0';
    on_desk = 0;
    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    m = app_selection_front_folder();
    if (m) {
        pe = folder_state_primary(m);
        if (pe == NULL) {
            ui_alert("Select an item to duplicate.");
            return;
        }
        fs_join(src, (int)sizeof(src), m->path, pe->file->label);
        e = duplicate_in_dir(m->path, src, pe->file->label, created, (int)sizeof(created));
    } else {
        ui = ui_get();
        src[0] = '\0';
        for (i = 0; i < ui->ndesk; i++) {
            if (ui->desk[i].selected && app_desktop_item(i)->path[0]
                && !app_desktop_item(i)->is_trash && !app_desktop_item(i)->volume) {
                strncpy(src, app_desktop_item(i)->path, FS_PATH_N - 1);
                src[FS_PATH_N - 1] = '\0';
                break;
            }
        }
        if (src[0] == '\0') {
            ui_alert("Select an item to duplicate.");
            return;
        }
        if (fs_desktop_path(dir, (int)sizeof(dir)) != 0) {
            ui_alert("Select an item to duplicate.");
            return;
        }
        fs_basename(src, base, (int)sizeof(base));
        e = duplicate_in_dir(dir, src, base, created, (int)sizeof(created));
        on_desk = 1;
    }
    if (e != 0 && e != FS_ERR_CANCEL) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
    if (e == 0 && on_desk && created[0]) {
        app_selection_select_desktop_path(created);
    }
}

static void
rewrite_if_under(char *path, int n, const char *oldp, const char *newp)
{
    char tmp[FS_PATH_N], rest[FS_PATH_N];
    int lo, lp;

    if (path == NULL || path[0] == '\0' || oldp == NULL || newp == NULL || n < 2) {
        return;
    }
    lo = (int)strlen(oldp);
    lp = (int)strlen(path);
    if (plat_pathcasecmp(path, oldp) == 0) {
        strncpy(path, newp, (size_t)n - 1);
        path[n - 1] = '\0';
        return;
    }
    if (lp <= lo || lo >= FS_PATH_N) {
        return;
    }
    memcpy(tmp, path, (size_t)lo);
    tmp[lo] = '\0';
    if (plat_pathcasecmp(tmp, oldp) != 0) {
        return;
    }
    if (path[lo] != '/' && path[lo] != '\\') {
        return;
    }
    strncpy(rest, path + lo, FS_PATH_N - 1);
    rest[FS_PATH_N - 1] = '\0';
    if ((int)strlen(newp) + (int)strlen(rest) >= n) {
        return;
    }
    strcpy(path, newp);
    strcat(path, rest);
}

void
app_folder_help_tag(UiWindow *w)
{
    FolderView *m;

    if (w == NULL || w->kind != UI_WK_FOLDER) {
        return;
    }
    m = (FolderView *)w->model;
    if (m != NULL && fs_trash_is(m->path)) {
        w->context_tag = HELP_TRASH;
    } else if (w->context_tag == HELP_TRASH) {
        w->context_tag = -1;
    }
}

static void
retarget_open_items(const char *oldp, const char *newp)
{
    UiState *ui;
    UiWindow *w;
    FolderView *m;
    EditorDoc *d;
    int i, n;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->model == NULL) {
            continue;
        }
        if (w->kind == UI_WK_FOLDER) {
            m = (FolderView *)w->model;
            rewrite_if_under(m->path, FS_PATH_N, oldp, newp);
            app_folder_title(m->path, m->title, (int)sizeof(m->title));
            n = (int)strlen(m->title);
            if (n > UI_TITLE_N - 1) {
                n = UI_TITLE_N - 1;
            }
            memcpy(w->title, m->title, (size_t)n);
            w->title[n] = '\0';
            app_folder_help_tag(w);
        } else if (w->kind == UI_WK_DOCUMENT) {
            d = (EditorDoc *)w->model;
            rewrite_if_under(d->path, (int)sizeof(d->path), oldp, newp);
            if (d->path[0]) {
                fs_basename(d->path, d->title, (int)sizeof(d->title));
                n = (int)strlen(d->title);
                if (d->text.dirty) {
                    if (n > UI_TITLE_N - 2) {
                        n = UI_TITLE_N - 2;
                    }
                    w->title[0] = '*';
                    memcpy(w->title + 1, d->title, (size_t)n);
                    w->title[n + 1] = '\0';
                } else {
                    if (n > UI_TITLE_N - 1) {
                        n = UI_TITLE_N - 1;
                    }
                    memcpy(w->title, d->title, (size_t)n);
                    w->title[n] = '\0';
                }
            }
        }
    }
    picture_retarget(oldp, newp);
}

static void
select_renamed(FolderView *m, int on_desk, const char *dest)
{
    char base[FS_PATH_N];
    int i;

    if (on_desk) {
        app_selection_select_desktop_path(dest);
        return;
    }
    if (m == NULL) {
        return;
    }
    fs_basename(dest, base, (int)sizeof(base));
    folder_state_clear_sel(m);
    for (i = 0; i < m->n; i++) {
        if (plat_pathcasecmp(m->ents[i].file->label, base) == 0) {
            m->ents[i].selected = 1;
            m->primary = i;
            m->anchor = i;
            break;
        }
    }
}

/* Disk icons share Rename, but the label is separate from their root path. */
static int
rename_volume_selection(void)
{
    UiState *ui;
    const Volume *v;
    char name[UI_FIELD_N];
    unsigned long started;
    int i, count, letter, err;

    if (!app_selection_desktop_front() || !app_selection_has_volumes()) return 0;
    ui = ui_get();
    count = letter = 0;
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected) {
            count++;
            if (app_desktop_item(i)->volume) letter = app_desktop_item(i)->volume;
        }
    }
    if (count != 1) {
        ui_alert("Select only one item to rename.");
        return 1;
    }
    v = fs_volume_letter(letter);
    if (v == NULL) return 1;
    if (v->drive == PLAT_DRIVE_CDROM) {
        ui_error("Cannot rename a CD-ROM disk.");
        return 1;
    }
    if (fs_volume_is_removable(letter)) {
        ui_cursor_begin_wait();
        started = plat_msec();
        plat_log("volume rename %c: loading current media", letter);
        err = fs_volume_mount(letter);
        plat_log_step(started, "volume rename %c: media error %d (%s)",
                      letter, err, err == 0 ? "ok" : fs_err_text(err));
        ui_cursor_end_wait();
        if (err != 0) {
            ui_error(fs_err_text(err));
            return 1;
        }
    }
    if (!fileui_prompt_volume(v->label, name, sizeof(name))) return 1;
    if (strcmp(v->label, name) == 0) return 1;
    ui_cursor_begin_wait();
    err = fs_volume_rename(letter, name);
    if (err == 0) {
        app_refresh_folders();
        app_info_refresh_volume(letter);
    }
    ui_cursor_end_wait();
    if (err != 0) {
        ui_error(fs_err_text(err));
    }
    return 1;
}

void
app_rename_sel(void)
{
    FolderView *m;
    char *srcs[APP_SEL_MAX];
    char src[FS_PATH_N], dest[FS_PATH_N], dir[FS_PATH_N];
    char base[FS_PATH_N], newname[UI_FIELD_N], desk[FS_PATH_N];
    int n, e, on_desk;

    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    if (rename_volume_selection()) return;
    n = app_selection_take(srcs, APP_SEL_MAX);
    if (n < 0) {
        return;
    }
    if (n <= 0) {
        ui_alert("Select an item to rename.");
        return;
    }
    if (n > 1) {
        ui_alert("Select only one item to rename.");
        return;
    }
    strncpy(src, srcs[0], FS_PATH_N - 1);
    src[FS_PATH_N - 1] = '\0';
    if (fs_desktop_path(desk, (int)sizeof(desk)) == 0
        && plat_pathcasecmp(src, desk) == 0) {
        ui_error("Cannot rename the Desktop folder.");
        return;
    }
    fs_parent(src, desk, (int)sizeof(desk));
    fs_basename(src, base, (int)sizeof(base));
    if (!fileui_prompt_name("Rename this item:", "Rename", base, newname,
                   (int)sizeof(newname), desk)) {
        return;
    }
    if (strcmp(base, newname) == 0) {
        return;
    }
    e = fs_rename(src, newname);
    if (e != 0) {
        ui_error(fs_err_text(e));
        return;
    }
    if (fs_parent(src, dir, (int)sizeof(dir)) != 0
        || fs_join(dest, (int)sizeof(dest), dir, newname) != 0) {
        app_refresh_folders();
        return;
    }
    retarget_open_items(src, dest);
    m = app_selection_front_folder();
    on_desk = (m == NULL);
    app_refresh_folders();
    select_renamed(m, on_desk, dest);
}

/* 1 when child is parent, or a path inside parent. */
static int
path_under(const char *parent, const char *child)
{
    int lp;
    char tmp[FS_PATH_N];

    if (parent == NULL || child == NULL || parent[0] == '\0') {
        return 0;
    }
    lp = (int)strlen(parent);
    if (plat_pathcasecmp(parent, child) == 0) {
        return 1;
    }
    if ((int)strlen(child) <= lp || lp >= FS_PATH_N) {
        return 0;
    }
    memcpy(tmp, child, (size_t)lp);
    tmp[lp] = '\0';
    if (plat_pathcasecmp(tmp, parent) != 0) {
        return 0;
    }
    return child[lp] == '/' || child[lp] == '\\';
}

/* A deleted folder's window goes away without the close zoom. The icon
 * is already gone. File → Close uses ui_close_window instead. */
static void
close_window(int idx)
{
    UiState *ui;
    UiWindow *w;

    ui = ui_get();
    if (idx < 0 || idx >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui->windows[idx];
    if (!w->in_use) {
        return;
    }
    if (w->close_query == NULL || w->close_query(w)) {
        ui_window_destroy(idx);
    }
}

/* Close folder windows whose folder this delete removed, and any folder
 * window inside that path. A directory that is still there was not
 * removed, so Cancel leaves it open. Windows outside the selection stay. */
static void
close_deleted_folders(char *const *srcs, int nsrc)
{
    UiState *ui;
    UiWindow *w;
    FolderView *m;
    int i, s, under;

    if (srcs == NULL || nsrc <= 0) {
        return;
    }
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->kind != UI_WK_FOLDER || w->model == NULL) {
            continue;
        }
        m = (FolderView *)w->model;
        under = 0;
        for (s = 0; s < nsrc; s++) {
            if (srcs[s] != NULL && path_under(srcs[s], m->path)) {
                under = 1;
                break;
            }
        }
        if (under && !fs_is_dir(m->path)) {
            close_window(i);
        }
    }
}

static int volume_root_path(const char *path);

/* A hard-disk file or folder can be set aside. A volume root, a zip
 * entry, a floppy, and a CD-ROM cannot. */
static int
hard_disk_item(const char *path)
{
    const Volume *v;

    if (path == NULL || volume_root_path(path) || fs_zip_is_inside(path)) {
        return 0;
    }
    v = fs_volume_letter(fs_volume_of(path));
    return v != NULL && v->present && v->drive == PLAT_DRIVE_HARD;
}

/* Ask, then remove these items. This does not move them to the Trash. */
static void
delete_permanent(char **srcs, int n)
{
    int e;
    FsHooks h;

    if (ui_confirm("Delete the selected items?", "Cancel", "Delete") != 2) {
        return;
    }
    h = app_operation_hooks();
    e = fs_delete(srcs, n, &h);
    close_deleted_folders(srcs, n);
    if (e == FS_ERR_CANCEL) {
        ui_alert("Delete was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}

static int
collect_delete(char **srcs, int max)
{
    int n;

    if (app_selection_has_track()) {
        plat_beep();
        return -1;
    }
    n = app_selection_take(srcs, max);
    if (n < 0) {
        return -1;
    }
    if (n <= 0) {
        if (app_selection_front_folder() == NULL && app_selection_has_volumes()) {
            ui_error("Cannot delete a disk.");
        } else {
            ui_alert("Select items to delete.");
        }
        return -1;
    }
    return n;
}

void
app_delete_now(void)
{
    char *srcs[APP_SEL_MAX];
    int n;

    n = collect_delete(srcs, APP_SEL_MAX);
    if (n < 0) {
        return;
    }
    delete_permanent(srcs, n);
}

void
app_delete_sel(void)
{
    char *srcs[APP_SEL_MAX];
    int n, i, on_disk;

    n = collect_delete(srcs, APP_SEL_MAX);
    if (n < 0) {
        return;
    }
    /* File → Delete and the Delete key set a hard-disk item aside.
     * A zip entry, a floppy, and a CD-ROM have no Trash, so they are
     * removed. A mix that includes a hard disk uses the Trash rules.
     * Shift+Delete calls app_delete_now and skips this. */
    on_disk = 0;
    for (i = 0; i < n; i++) {
        if (hard_disk_item(srcs[i])) {
            on_disk = 1;
            break;
        }
    }
    if (on_disk) {
        app_trash_sel();
        return;
    }
    delete_permanent(srcs, n);
}

/* Close folder windows under a Trash that this Empty removed. A Trash
 * window itself stays, because that folder is still there. */
static void
close_removed_trash_windows(void)
{
    const Volume *v;
    char trash[FS_PATH_N];
    UiState *ui;
    UiWindow *w;
    FolderView *m;
    int i, vi;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->kind != UI_WK_FOLDER || w->model == NULL) {
            continue;
        }
        m = (FolderView *)w->model;
        if (fs_trash_is(m->path)) {
            continue;
        }
        for (vi = 0; vi < fs_volume_count(); vi++) {
            v = fs_volume_at(vi);
            if (v == NULL || v->drive != PLAT_DRIVE_HARD) {
                continue;
            }
            if (fs_trash_for(v->letter, trash, (int)sizeof(trash)) != 0) {
                continue;
            }
            if (path_under(trash, m->path) && !fs_is_dir(m->path)) {
                close_window(i);
                break;
            }
        }
    }
}

static int
volume_root_path(const char *path)
{
    int n;

    if (path == NULL || path[0] == '\0' || path[1] != ':') {
        return 0;
    }
    n = (int)strlen(path);
    if (n == 2) {
        return 1;
    }
    return n == 3 && (path[2] == '/' || path[2] == '\\');
}

void
app_trash_sel(void)
{
    char *srcs[APP_SEL_MAX];
    const Volume *v;
    int n, e, i, zip_n, disk_n, bad;
    FsHooks h;

    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    n = app_selection_take(srcs, APP_SEL_MAX);
    if (n < 0) {
        return;
    }
    if (n <= 0) {
        if (app_selection_front_folder() == NULL && app_selection_has_volumes()) {
            ui_error("Cannot throw away a disk.");
        } else {
            ui_alert("Select items to throw away.");
        }
        return;
    }
    zip_n = 0;
    disk_n = 0;
    bad = 0;
    for (i = 0; i < n; i++) {
        if (srcs[i] == NULL || volume_root_path(srcs[i])) {
            bad++;
        } else if (fs_zip_is_inside(srcs[i])) {
            zip_n++;
        } else {
            v = fs_volume_letter(fs_volume_of(srcs[i]));
            if (v == NULL || !v->present || v->drive != PLAT_DRIVE_HARD) {
                bad++;
            } else {
                disk_n++;
            }
        }
    }
    if (bad > 0 && zip_n == 0 && disk_n == 0) {
        ui_error(volume_root_path(srcs[0])
                 ? "Cannot throw away a disk."
                 : "This disk has no Trash.");
        return;
    }
    if (zip_n > 0 && (disk_n > 0 || bad > 0)) {
        ui_error("A file in a zip is not moved to the Trash.");
        return;
    }
    if (zip_n > 0) {
        app_delete_now();
        return;
    }
    if (bad > 0) {
        ui_error("This disk has no Trash.");
        return;
    }
    if (ui_confirm("Move the selected items to the Trash?", "Cancel", "Trash") != 2) {
        return;
    }
    h = app_operation_hooks();
    e = fs_trash_move(srcs, n, &h);
    close_deleted_folders(srcs, n);
    if (e == FS_ERR_CANCEL) {
        ui_alert("Trash was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}

void
app_put_away(void)
{
    char *srcs[APP_SEL_MAX];
    FolderView *m;
    int n, e;
    FsHooks h;

    m = app_selection_front_folder();
    if (m == NULL || !fs_trash_is(m->path)) {
        plat_beep();
        return;
    }
    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    n = app_selection_take(srcs, APP_SEL_MAX);
    if (n < 0) {
        return;
    }
    if (n <= 0) {
        plat_beep();
        return;
    }
    h = app_operation_hooks();
    e = fs_trash_put_away(srcs, n, &h);
    close_deleted_folders(srcs, n);
    if (e == FS_ERR_CANCEL) {
        ui_alert("Put Away was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}

void
app_empty_trash(void)
{
    int n, e;
    FsHooks h;

    n = fs_trash_count();
    if (n < 0) {
        ui_error("The Trash could not be read.");
        return;
    }
    if (n == 0) {
        ui_alert("The Trash is empty.");
        return;
    }
    if (ui_confirm("Empty the Trash? This cannot be undone.", "Cancel", "Empty") != 2) {
        return;
    }
    h = app_operation_hooks();
    e = fs_trash_empty(&h);
    close_removed_trash_windows();
    if (e == FS_ERR_CANCEL) {
        ui_alert("Empty Trash was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}

void
app_copy_to(int move)
{
    char dest[FS_PATH_N];
    char *srcs[APP_SEL_MAX];
    int n, e;
    FsHooks h;
    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    n = app_selection_take(srcs, APP_SEL_MAX);
    if (n < 0) {
        return;
    }
    if (n <= 0) {
        if (app_selection_front_folder() == NULL && app_selection_has_volumes()) {
            ui_error(move ? "Cannot move a disk." : "Cannot copy a disk.");
        } else {
            ui_alert(move ? "Select items to move." : "Select items to copy.");
        }
        return;
    }
    if (!fileui_pick_folder(dest, (int)sizeof(dest))) {
        return;
    }
    h = app_operation_hooks();
    e = fs_copy(srcs, n, dest, move, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert(move ? "Move was cancelled." : "Copy was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}

void
app_get_info(void)
{
    FolderView *m;
    FolderItem *e;
    UiState *ui;
    UiDeskIcon *d;
    char path[FS_PATH_N];
    int i;

    if (app_search_front_is()) {
        app_search_get_info();
        return;
    }
    m = app_selection_front_folder();
    if (m && (e = folder_state_primary(m))) {
        if (connection_path_id(m->path)) {
            app_zoom_from_entry(m, m->primary);
            app_info_show_remote(m->path, e->file);
            return;
        }
        if (fs_join(path, (int)sizeof(path), m->path, e->file->label) != 0) {
            ui_error("The item could not be found.");
            return;
        }
        app_zoom_from_entry(m, m->primary);
        app_info_show(path);
        return;
    }
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        d = &ui->desk[i];
        if (!d->selected || app_desktop_data(d)->is_trash || app_desktop_data(d)->path[0] == '\0') {
            continue;
        }
        ui_zoom_from(d->x, d->y, UI_ICON, UI_ICON);
        app_info_show(app_desktop_data(d)->path);
        return;
    }
    ui_alert("Select an item.");
}
