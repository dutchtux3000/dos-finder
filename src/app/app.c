#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <mgrx.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "app/prefs.h"
#include "app/menus.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "editor/editor.h"

static int g_quit;

/* Edit → Cut / Copy / Paste for files. Not the text clipboard (plat_clip). */
#define FILE_CLIP_MAX 64
static char g_file_clip[FILE_CLIP_MAX][FS_PATH_N];
static int g_file_clip_n;
static int g_file_clip_cut;

static int
hook_pump(void *ctx)
{
    (void)ctx;
    return ui_progress_cancelled();
}

static void
hook_discover(void *ctx, const char *title, const char *path,
              unsigned long nfiles, unsigned long ndirs)
{
    (void)ctx;
    ui_progress_discover(title, path, nfiles, ndirs);
}

static void
hook_begin(void *ctx, const char *title, unsigned long total)
{
    (void)ctx;
    ui_progress_begin(title, total);
}

static void
hook_update(void *ctx, const char *src, const char *dest, unsigned long done,
            unsigned long total, unsigned long n_done, unsigned long n_total)
{
    (void)ctx;
    ui_progress_update(src, dest, done, total, n_done, n_total);
}

static void
hook_end(void *ctx)
{
    (void)ctx;
    ui_progress_end();
}

static int
hook_overwrite(void *ctx, const char *name, int many)
{
    char msg[200], base[64];
    int r;
    (void)ctx;
    fs_basename(name, base, (int)sizeof(base));
    sprintf(msg, "An item named \"%s\" already exists. Replace it?", base);
    if (!many) {
        return ui_confirm(msg, "Cancel", "OK") == 2 ? FS_OW_REPLACE : FS_OW_CANCEL;
    }
    r = ui_confirm4(msg, "Cancel", "No to all", "Yes to all", "OK");
    if (r == 2) {
        return FS_OW_REPLACE;
    }
    if (r == 3) {
        return FS_OW_YES_ALL;
    }
    if (r == 4) {
        return FS_OW_NO_ALL;
    }
    return FS_OW_CANCEL;
}

static FsHooks
hooks(void)
{
    FsHooks h;
    memset(&h, 0, sizeof(h));
    h.pump = hook_pump;
    h.discover = hook_discover;
    h.begin = hook_begin;
    h.update = hook_update;
    h.end = hook_end;
    h.overwrite = hook_overwrite;
    return h;
}

static int desk_has_file_sel(void);

static FolderModel *
folder_at(int idx)
{
    UiState *ui;
    ui = ui_get();
    if (idx < 0 || idx >= UI_MAX_WINDOWS) {
        return NULL;
    }
    if (!ui->windows[idx].in_use || ui->windows[idx].kind != UI_WK_FOLDER) {
        return NULL;
    }
    return (FolderModel *)ui->windows[idx].model;
}

static FolderModel *
front_folder(void)
{
    UiState *ui;
    ui = ui_get();
    /* active_win == -1 is the desktop. Do not replace it with top z-order. */
    return folder_at(ui->active_win);
}

void
app_deselect_folders(void)
{
    UiState *ui;
    FolderModel *m;
    int i;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_FOLDER
            && ui->windows[i].model) {
            m = (FolderModel *)ui->windows[i].model;
            fs_model_clear_sel(m);
        }
    }
}

void
app_deselect_desktop(void)
{
    UiState *ui;
    int i;
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        ui->desk[i].selected = 0;
    }
}

void
app_init(void)
{
    g_quit = 0;
    fs_init();
    plat_clip_init();
}

void
app_request_quit(void)
{
    UiState *ui;
    int i;
    ui = ui_get();
    if (ui->dialog_open) {
        return;
    }
    if (ui_confirm("Are you sure you want to quit?", "Cancel", "Quit") != 2) {
        return;
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_DOCUMENT) {
            if (ui->windows[i].close_query
                && !ui->windows[i].close_query(&ui->windows[i])) {
                return;
            }
            ui_window_destroy(i);
        }
    }
    g_quit = 1;
}

int
app_open_document(const char *logical)
{
    return editor_open_path(logical);
}

int
app_should_quit(void)
{
    return g_quit;
}

int
app_desk_hit(int mx, int my)
{
    UiState *ui;
    int i;
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        if (ui_in_rect(mx, my, ui->desk[i].x, ui->desk[i].y,
                       UI_ICON, UI_ICON + UI_ICON_LABEL_H)) {
            return i;
        }
    }
    return -1;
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
    if (d->is_trash) {
        ui_alert("The Trash is empty.");
        return;
    }
    if (d->path[0] && fs_is_dir(d->path)) {
        app_open_folder(d->path, 48 + (idx % 3) * 24, 36 + (idx % 3) * 20);
        return;
    }
    if (fs_is_app_name(d->path)) {
        ui_alert("DOS Finder cannot run programs yet.");
        return;
    }
    editor_open_path(d->path);
}

static int
collect_sel(char **buf, int max)
{
    FolderModel *m;
    UiState *ui;
    int n, i;
    static char paths[64][FS_PATH_N];
    ui = ui_get();
    n = 0;
    m = NULL;
    if (ui->tracking == UI_TRACK_DRAG_ICON && ui->drag_from >= 0) {
        m = folder_at(ui->drag_from);
    } else if (ui->tracking == UI_TRACK_DRAG_ICON && ui->drag_from == -1) {
        m = NULL;
    } else if (desk_has_file_sel()) {
        m = NULL;
    } else {
        m = front_folder();
    }
    if (m) {
        for (i = 0; i < m->n && n < max && n < 64; i++) {
            if (m->ents[i].selected) {
                fs_join(paths[n], FS_PATH_N, m->path, m->ents[i].label);
                buf[n] = paths[n];
                n++;
            }
        }
        return n;
    }
    for (i = 0; i < ui->ndesk && n < max && n < 64; i++) {
        if (ui->desk[i].selected && ui->desk[i].path[0]
            && !ui->desk[i].is_trash && !ui->desk[i].volume) {
            strncpy(paths[n], ui->desk[i].path, FS_PATH_N - 1);
            paths[n][FS_PATH_N - 1] = '\0';
            buf[n] = paths[n];
            n++;
        }
    }
    return n;
}

static int
desk_has_volume_sel(void)
{
    UiState *ui;
    int i;
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected && ui->desk[i].volume) {
            return 1;
        }
    }
    return 0;
}

static int
desk_has_file_sel(void)
{
    UiState *ui;
    int i;
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected && ui->desk[i].path[0]
            && !ui->desk[i].is_trash && !ui->desk[i].volume) {
            return 1;
        }
    }
    return 0;
}

static void
desk_select_path(const char *path)
{
    UiState *ui;
    int i;
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        ui->desk[i].selected = 0;
    }
    if (path == NULL || path[0] == '\0') {
        return;
    }
    for (i = 0; i < ui->ndesk; i++) {
        if (plat_pathcasecmp(ui->desk[i].path, path) == 0) {
            ui->desk[i].selected = 1;
            break;
        }
    }
    app_deselect_folders();
    ui_mark_dirty();
}

void
app_open_selection(void)
{
    FolderModel *m;
    FolderEntry *e;
    UiState *ui;
    int i, opened;
    m = front_folder();
    if (m) {
        e = fs_model_primary(m);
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
        if (ui_pick_file(dest, (int)sizeof(dest))) {
            if (fs_is_dir(dest)) {
                app_open_folder(dest, 80, 50);
            } else {
                editor_open_path(dest);
            }
        }
    }
}

void
app_new_folder(void)
{
    FolderModel *m;
    char name[UI_FIELD_N], path[FS_PATH_N], dir[FS_PATH_N];
    int e, i;

    m = front_folder();
    if (m) {
        strncpy(dir, m->path, FS_PATH_N - 1);
        dir[FS_PATH_N - 1] = '\0';
    } else if (fs_desktop_path(dir, (int)sizeof(dir)) != 0) {
        ui_alert("Open a folder to create a new folder.");
        return;
    }
    if (!ui_prompt("Name for the new folder:", "Create", "NEWFOLDR", name,
                   (int)sizeof(name))) {
        return;
    }
    if (name[0] == '\0') {
        return;
    }
    e = fs_mkdir(dir, name);
    if (e != 0) {
        ui_alert(fs_err_text(e));
        return;
    }
    app_refresh_folders();
    if (m) {
        for (i = 0; i < m->n; i++) {
            if (plat_pathcasecmp(m->ents[i].label, name) == 0) {
                fs_model_clear_sel(m);
                m->ents[i].selected = 1;
                m->primary = i;
                m->anchor = i;
                break;
            }
        }
    } else if (fs_join(path, (int)sizeof(path), dir, name) == 0) {
        desk_select_path(path);
    }
}

static int
duplicate_in_dir(const char *dir, const char *src, const char *src_name,
                 char *out_path, int out_n)
{
    char destname[16], tmpdir[FS_PATH_N], tmpname[16];
    char copied[FS_PATH_N], finalp[FS_PATH_N];
    char hosts[PLAT_PATH_N], hostd[PLAT_PATH_N];
    char *srcs[1];
    char *del[1];
    FsHooks h;
    int e;

    e = fs_duplicate_name(dir, src_name, destname, (int)sizeof(destname));
    if (e != 0) {
        return e;
    }
    e = fs_mkdir_newfolder(dir, tmpname, (int)sizeof(tmpname));
    if (e != 0) {
        return e;
    }
    fs_join(tmpdir, (int)sizeof(tmpdir), dir, tmpname);
    srcs[0] = (char *)src;
    h = hooks();
    e = fs_copy(srcs, 1, tmpdir, 0, &h);
    if (e == 0) {
        fs_join(copied, (int)sizeof(copied), tmpdir, src_name);
        fs_join(finalp, (int)sizeof(finalp), dir, destname);
        if (plat_host_path(copied, hosts, (int)sizeof(hosts)) == 0
            && plat_host_path(finalp, hostd, (int)sizeof(hostd)) == 0) {
            rename(hosts, hostd);
        }
        del[0] = tmpdir;
        fs_delete(del, 1, NULL);
        if (out_path && out_n > 0) {
            strncpy(out_path, finalp, (size_t)out_n - 1);
            out_path[out_n - 1] = '\0';
        }
    }
    return e;
}

void
app_duplicate(void)
{
    FolderModel *m;
    char src[FS_PATH_N], dir[FS_PATH_N], base[64], created[FS_PATH_N];
    int e, i, on_desk;
    FolderEntry *pe;
    UiState *ui;

    created[0] = '\0';
    on_desk = 0;
    m = front_folder();
    if (m) {
        pe = fs_model_primary(m);
        if (pe == NULL) {
            ui_alert("Select an item to duplicate.");
            return;
        }
        fs_join(src, (int)sizeof(src), m->path, pe->label);
        e = duplicate_in_dir(m->path, src, pe->label, created, (int)sizeof(created));
    } else {
        ui = ui_get();
        src[0] = '\0';
        for (i = 0; i < ui->ndesk; i++) {
            if (ui->desk[i].selected && ui->desk[i].path[0]
                && !ui->desk[i].is_trash && !ui->desk[i].volume) {
                strncpy(src, ui->desk[i].path, FS_PATH_N - 1);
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
        ui_alert(fs_err_text(e));
    }
    app_refresh_folders();
    if (e == 0 && on_desk && created[0]) {
        desk_select_path(created);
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

static void
retarget_open_items(const char *oldp, const char *newp)
{
    UiState *ui;
    UiWindow *w;
    FolderModel *m;
    EditorDoc *d;
    int i, n;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->model == NULL) {
            continue;
        }
        if (w->kind == UI_WK_FOLDER) {
            m = (FolderModel *)w->model;
            rewrite_if_under(m->path, FS_PATH_N, oldp, newp);
            fs_basename(m->path, m->title, (int)sizeof(m->title));
            n = (int)strlen(m->title);
            if (n > UI_TITLE_N - 1) {
                n = UI_TITLE_N - 1;
            }
            memcpy(w->title, m->title, (size_t)n);
            w->title[n] = '\0';
        } else if (w->kind == UI_WK_DOCUMENT) {
            d = (EditorDoc *)w->model;
            rewrite_if_under(d->path, (int)sizeof(d->path), oldp, newp);
            if (d->path[0]) {
                fs_basename(d->path, d->title, (int)sizeof(d->title));
                n = (int)strlen(d->title);
                if (d->dirty) {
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
}

static void
select_renamed(FolderModel *m, int on_desk, const char *dest)
{
    char base[64];
    int i;

    if (on_desk) {
        desk_select_path(dest);
        return;
    }
    if (m == NULL) {
        return;
    }
    fs_basename(dest, base, (int)sizeof(base));
    fs_model_clear_sel(m);
    for (i = 0; i < m->n; i++) {
        if (plat_pathcasecmp(m->ents[i].label, base) == 0) {
            m->ents[i].selected = 1;
            m->primary = i;
            m->anchor = i;
            break;
        }
    }
}

void
app_rename_sel(void)
{
    FolderModel *m;
    char *srcs[64];
    char src[FS_PATH_N], dest[FS_PATH_N], dir[FS_PATH_N];
    char base[64], newname[UI_FIELD_N], desk[FS_PATH_N];
    int n, e, on_desk;

    n = collect_sel(srcs, 64);
    if (n <= 0) {
        if (front_folder() == NULL && desk_has_volume_sel()) {
            ui_alert("Cannot rename a disk.");
        } else {
            ui_alert("Select an item to rename.");
        }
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
        ui_alert("Cannot rename the Desktop folder.");
        return;
    }
    fs_basename(src, base, (int)sizeof(base));
    if (!ui_prompt("Rename this item:", "Rename", base, newname,
                   (int)sizeof(newname))) {
        return;
    }
    if (strcmp(base, newname) == 0) {
        return;
    }
    e = fs_rename(src, newname);
    if (e != 0) {
        ui_alert(fs_err_text(e));
        return;
    }
    if (fs_parent(src, dir, (int)sizeof(dir)) != 0
        || fs_join(dest, (int)sizeof(dest), dir, newname) != 0) {
        app_refresh_folders();
        return;
    }
    retarget_open_items(src, dest);
    m = front_folder();
    on_desk = (m == NULL);
    app_refresh_folders();
    select_renamed(m, on_desk, dest);
}

void
app_delete_sel(void)
{
    char *srcs[64];
    int n, e;
    FsHooks h;
    n = collect_sel(srcs, 64);
    if (n <= 0) {
        if (front_folder() == NULL && desk_has_volume_sel()) {
            ui_alert("Cannot delete a disk.");
        } else {
            ui_alert("Select items to delete.");
        }
        return;
    }
    if (ui_confirm("Delete the selected items?", "Cancel", "Delete") != 2) {
        return;
    }
    h = hooks();
    e = fs_delete(srcs, n, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert("Delete was cancelled.");
    } else if (e != 0) {
        ui_alert(fs_err_text(e));
    }
    app_refresh_folders();
}

void
app_copy_to(int move)
{
    char dest[FS_PATH_N];
    char *srcs[64];
    int n, e;
    FsHooks h;
    n = collect_sel(srcs, 64);
    if (n <= 0) {
        if (front_folder() == NULL && desk_has_volume_sel()) {
            ui_alert(move ? "Cannot move a disk." : "Cannot copy a disk.");
        } else {
            ui_alert(move ? "Select items to move." : "Select items to copy.");
        }
        return;
    }
    if (!ui_pick_folder(dest, (int)sizeof(dest))) {
        return;
    }
    h = hooks();
    e = fs_copy(srcs, n, dest, move, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert(move ? "Move was cancelled." : "Copy was cancelled.");
    } else if (e != 0) {
        ui_alert(fs_err_text(e));
    }
    app_refresh_folders();
}

static int
desk_is_front(void)
{
    UiState *ui;
    ui = ui_get();
    return ui->active_win < 0;
}

/* Copyable files and folders in the front folder, or on the desktop.
 * *volumes is 1 when a disk icon is selected. */
static int
front_copyable(int *volumes)
{
    FolderModel *m;
    UiState *ui;
    int i, n;

    if (volumes) {
        *volumes = 0;
    }
    n = 0;
    m = front_folder();
    if (m) {
        for (i = 0; i < m->n; i++) {
            if (m->ents[i].selected) {
                n++;
            }
        }
        return n;
    }
    if (!desk_is_front()) {
        return 0;
    }
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        if (!ui->desk[i].selected) {
            continue;
        }
        if (ui->desk[i].volume) {
            if (volumes) {
                *volumes = 1;
            }
            continue;
        }
        if (ui->desk[i].is_trash || ui->desk[i].path[0] == '\0') {
            continue;
        }
        n++;
    }
    return n;
}

static void
file_clip_store(int cut)
{
    FolderModel *m;
    UiState *ui;
    int i, n;

    n = 0;
    m = front_folder();
    if (m) {
        for (i = 0; i < m->n && n < FILE_CLIP_MAX; i++) {
            if (!m->ents[i].selected) {
                continue;
            }
            if (fs_join(g_file_clip[n], FS_PATH_N, m->path,
                        m->ents[i].label) != 0) {
                continue;
            }
            n++;
        }
    } else if (desk_is_front()) {
        /* A disk is not a file. Refuse the whole selection so a mixed
         * selection does not quietly drop the disk. */
        if (desk_has_volume_sel()) {
            ui_alert(cut ? "Cannot cut a disk." : "Cannot copy a disk.");
            return;
        }
        ui = ui_get();
        for (i = 0; i < ui->ndesk && n < FILE_CLIP_MAX; i++) {
            if (!ui->desk[i].selected || ui->desk[i].is_trash
                || ui->desk[i].volume || ui->desk[i].path[0] == '\0') {
                continue;
            }
            strncpy(g_file_clip[n], ui->desk[i].path, FS_PATH_N - 1);
            g_file_clip[n][FS_PATH_N - 1] = '\0';
            n++;
        }
    }
    if (n <= 0) {
        plat_beep();
        return;
    }
    g_file_clip_n = n;
    g_file_clip_cut = cut ? 1 : 0;
}

void
app_file_cut(void)
{
    file_clip_store(1);
}

void
app_file_copy(void)
{
    file_clip_store(0);
}

/* 1 when path is a direct child of dir. */
static int
path_in_dir(const char *path, const char *dir)
{
    char parent[FS_PATH_N];
    if (path == NULL || dir == NULL) {
        return 0;
    }
    if (fs_parent(path, parent, (int)sizeof(parent)) != 0) {
        return 0;
    }
    return plat_pathcasecmp(parent, dir) == 0;
}

static int
paste_dest(char *out, int n)
{
    FolderModel *m;
    int np;
    if (out == NULL || n < 2) {
        return -1;
    }
    m = front_folder();
    if (m) {
        np = (int)strlen(m->path);
        if (np >= n) {
            return -1;
        }
        memcpy(out, m->path, (size_t)np + 1);
        return 0;
    }
    if (desk_is_front()) {
        return fs_desktop_path(out, n);
    }
    return -1;
}

/* Next free NAME.001 in dir, skipping names already reserved in taken. */
static int
pick_dup_name(const char *dir, const char *name, char taken[][16], int ntaken,
              char *out, int n)
{
    char stem[9], cand[16], path[FS_PATH_N];
    const char *dot;
    int i, k, sl, used;

    if (out == NULL || n < 2 || dir == NULL || name == NULL) {
        return -1;
    }
    memset(stem, 0, sizeof(stem));
    dot = strrchr(name, '.');
    if (dot && dot != name) {
        sl = (int)(dot - name);
        if (sl > 8) {
            sl = 8;
        }
        memcpy(stem, name, (size_t)sl);
    } else {
        sl = (int)strlen(name);
        if (sl > 8) {
            sl = 8;
        }
        memcpy(stem, name, (size_t)sl);
    }
    for (i = 1; i <= 999; i++) {
        sprintf(cand, "%s.%03d", stem, i);
        used = 0;
        for (k = 0; k < ntaken; k++) {
            if (plat_pathcasecmp(taken[k], cand) == 0) {
                used = 1;
                break;
            }
        }
        if (used) {
            continue;
        }
        if (fs_join(path, (int)sizeof(path), dir, cand) != 0) {
            return -1;
        }
        if (!fs_exists(path)) {
            sl = (int)strlen(cand);
            if (sl >= n) {
                return -1;
            }
            memcpy(out, cand, (size_t)sl + 1);
            return 0;
        }
    }
    return EEXIST;
}

/* Copy sources into dir under Duplicate names. Same-folder paste must not
 * overwrite the source with itself. */
static int
copy_with_new_names(char **srcs, int n, const char *dir)
{
    static char names[FILE_CLIP_MAX][16];
    char *namep[FILE_CLIP_MAX];
    char base[64];
    FsHooks h;
    int i, e;

    if (n > FILE_CLIP_MAX) {
        n = FILE_CLIP_MAX;
    }
    for (i = 0; i < n; i++) {
        fs_basename(srcs[i], base, (int)sizeof(base));
        e = pick_dup_name(dir, base, names, i, names[i], 16);
        if (e != 0) {
            return e;
        }
        namep[i] = names[i];
    }
    h = hooks();
    return fs_copy_as(srcs, n, dir, namep, 0, &h);
}

static void
report_transfer(int e, int move)
{
    if (e == FS_ERR_CANCEL) {
        ui_alert(move ? "Move was cancelled." : "Copy was cancelled.");
    } else if (e != 0) {
        ui_alert(fs_err_text(e));
    }
}

void
app_file_paste(void)
{
    char dest[FS_PATH_N];
    char *go[FILE_CLIP_MAX];
    char *stay[FILE_CLIP_MAX];
    int i, ngo, nstay, e, cut;
    FsHooks h;

    if (g_file_clip_n <= 0) {
        plat_beep();
        return;
    }
    if (paste_dest(dest, (int)sizeof(dest)) != 0) {
        plat_beep();
        return;
    }
    ngo = 0;
    nstay = 0;
    for (i = 0; i < g_file_clip_n; i++) {
        if (path_in_dir(g_file_clip[i], dest)) {
            stay[nstay++] = g_file_clip[i];
        } else {
            go[ngo++] = g_file_clip[i];
        }
    }
    cut = g_file_clip_cut;
    e = 0;
    if (ngo > 0) {
        h = hooks();
        e = fs_copy(go, ngo, dest, cut, &h);
    }
    /* Items already in this folder: a copy becomes NAME.001. A cut is
     * already here, so the paste spends it without moving them. */
    if (e == 0 && !cut && nstay > 0) {
        e = copy_with_new_names(stay, nstay, dest);
    }
    report_transfer(e, cut);
    if (e == 0 && cut) {
        g_file_clip_n = 0;
        g_file_clip_cut = 0;
    }
    app_refresh_folders();
}

void
app_get_info(void)
{
    FolderModel *m;
    FolderEntry *e;
    UiState *ui;
    UiDeskIcon *d;
    char path[FS_PATH_N];
    int i;

    m = front_folder();
    if (m && (e = fs_model_primary(m))) {
        if (fs_join(path, (int)sizeof(path), m->path, e->label) != 0) {
            ui_alert("The item could not be found.");
            return;
        }
        app_info_show(path);
        return;
    }
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        d = &ui->desk[i];
        if (!d->selected || d->is_trash || d->path[0] == '\0') {
            continue;
        }
        app_info_show(d->path);
        return;
    }
    ui_alert("Select an item.");
}

void
app_select_all(void)
{
    FolderModel *m;
    UiState *ui;
    int i;
    if (editor_front()) {
        editor_select_all(editor_front());
        return;
    }
    m = front_folder();
    if (m) {
        app_deselect_desktop();
        for (i = 0; i < m->n; i++) {
            m->ents[i].selected = 1;
        }
        if (m->n) {
            m->primary = 0;
        }
        ui_mark_dirty();
        return;
    }
    ui = ui_get();
    app_deselect_folders();
    for (i = 0; i < ui->ndesk; i++) {
        ui->desk[i].selected = 1;
    }
    ui_mark_dirty();
}

void
app_clear_sel(void)
{
    FolderModel *m;
    UiState *ui;
    int i;
    if (editor_front()) {
        editor_clear(editor_front());
        return;
    }
    m = front_folder();
    if (m) {
        fs_model_clear_sel(m);
        ui_mark_dirty();
        return;
    }
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        ui->desk[i].selected = 0;
    }
    ui_mark_dirty();
}

void
app_set_view(int view, int sort)
{
    FolderModel *m;
    m = front_folder();
    if (m == NULL) {
        plat_beep();
        return;
    }
    if (view == 0) {
        m->view = 0;
    } else {
        m->view = 1;
        if (m->sort == sort) {
            m->sort_dir = !m->sort_dir;
        } else {
            m->sort = sort;
            m->sort_dir = 0;
        }
        fs_model_sort(m);
    }
    app_sync_menus();
    ui_mark_dirty();
}

int
app_view_checked(int cmd)
{
    FolderModel *m;
    FinderPrefs pref;
    if (cmd == CMD_WORD_WRAP) {
        prefs_get(&pref);
        return pref.wrap ? 1 : 0;
    }
    m = front_folder();
    if (cmd == CMD_VIEW_ICON) {
        return m == NULL || m->view == 0;
    }
    if (m == NULL || m->view == 0) {
        return 0;
    }
    if (cmd == CMD_VIEW_NAME) {
        return m->sort == 0;
    }
    if (cmd == CMD_VIEW_SIZE) {
        return m->sort == 1;
    }
    if (cmd == CMD_VIEW_KIND) {
        return m->sort == 2;
    }
    if (cmd == CMD_VIEW_DATE) {
        return m->sort == 3;
    }
    return 0;
}

static const char *
win_path(const UiWindow *w)
{
    if (w == NULL || !w->in_use || w->model == NULL) {
        return NULL;
    }
    if (w->kind == UI_WK_FOLDER) {
        return ((FolderModel *)w->model)->path;
    }
    if (w->kind == UI_WK_DOCUMENT) {
        return ((EditorDoc *)w->model)->path;
    }
    return NULL;
}

static int
cd_of(const char *path)
{
    int letter;
    const Volume *v;

    letter = fs_volume_of(path);
    if (letter < 'A' || letter > 'Z') {
        return 0;
    }
    v = fs_volume_letter(letter);
    if (v != NULL && v->drive == PLAT_DRIVE_CDROM) {
        return letter;
    }
    return 0;
}

/* Desktop selection when the desktop is active, otherwise the front window. */
static int
eject_letter(void)
{
    UiState *ui;
    int i, letter;
    const char *path;

    ui = ui_get();
    if (ui->active_win < 0) {
        for (i = 0; i < ui->ndesk; i++) {
            if (!ui->desk[i].selected || ui->desk[i].volume == 0) {
                continue;
            }
            letter = cd_of(ui->desk[i].path);
            if (letter != 0) {
                return letter;
            }
        }
        return 0;
    }
    if (ui->active_win >= UI_MAX_WINDOWS) {
        return 0;
    }
    path = win_path(&ui->windows[ui->active_win]);
    if (path == NULL) {
        return 0;
    }
    return cd_of(path);
}

/* Close windows of one kind whose path is on letter. 0 if a close is cancelled. */
static int
close_kind_on(int letter, int kind)
{
    UiState *ui;
    int i;
    const char *path;
    UiWindow *w;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->kind != kind) {
            continue;
        }
        path = win_path(w);
        if (path == NULL || fs_volume_of(path) != letter) {
            continue;
        }
        if (w->close_query != NULL && !w->close_query(w)) {
            return 0;
        }
        ui_window_destroy(i);
    }
    return 1;
}

void
app_eject(void)
{
    int letter;

    letter = eject_letter();
    if (letter == 0) {
        plat_beep();
        return;
    }
    /* Save while the disc is still in. A cancel leaves the volume mounted. */
    if (!close_kind_on(letter, UI_WK_DOCUMENT)) {
        return;
    }
    if (plat_eject(letter) != 0) {
        ui_alert("Could not eject that disk.");
        return;
    }
    close_kind_on(letter, UI_WK_FOLDER);
    fs_refresh_volumes();
    desktop_rebuild();
    app_sync_menus();
}

void
app_sync_menus(void)
{
    UiState *ui;
    FolderModel *m;
    int i, j, eject_off, files, vols, paste_on;
    UiMenu *vm;
    ui = ui_get();
    m = front_folder();
    eject_off = (eject_letter() == 0);
    files = front_copyable(&vols);
    paste_on = (g_file_clip_n > 0 && (m != NULL || desk_is_front()));
    for (i = 0; i < ui->nmenus; i++) {
        vm = &ui->menus[i];
        if (strcmp(vm->title, "View") == 0) {
            for (j = 0; j < vm->nitems; j++) {
                if (vm->items[j].command == CMD_VIEW_ICON) {
                    vm->items[j].disabled = 0;
                } else if (vm->items[j].command >= CMD_VIEW_NAME
                           && vm->items[j].command <= CMD_VIEW_DATE) {
                    vm->items[j].disabled = (m == NULL);
                }
            }
        } else if (strcmp(vm->title, "Edit") == 0) {
            for (j = 0; j < vm->nitems; j++) {
                if (vm->items[j].command == CMD_CUT
                    || vm->items[j].command == CMD_COPY) {
                    vm->items[j].disabled = (files <= 0 && !vols);
                } else if (vm->items[j].command == CMD_PASTE) {
                    vm->items[j].disabled = !paste_on;
                }
            }
        } else if (strcmp(vm->title, "Special") == 0) {
            for (j = 0; j < vm->nitems; j++) {
                if (vm->items[j].command == CMD_EJECT) {
                    vm->items[j].disabled = eject_off;
                }
            }
        }
    }
}

/* Linux sends Shift+Home/End/Page as their own keys. DOS sets GRKBS_SHIFT. */
static int
map_nav_key(int k, int *shift)
{
    if (k == GrKey_Shift_PageUp) {
        *shift = 1;
        return GrKey_PageUp;
    }
    if (k == GrKey_Shift_PageDown) {
        *shift = 1;
        return GrKey_PageDown;
    }
    if (k == GrKey_Shift_Home) {
        *shift = 1;
        return GrKey_Home;
    }
    if (k == GrKey_Shift_End) {
        *shift = 1;
        return GrKey_End;
    }
    return k;
}

static int
folder_nav_key(int k)
{
    return k == GrKey_Left || k == GrKey_Right
        || k == GrKey_Up || k == GrKey_Down
        || k == GrKey_PageUp || k == GrKey_PageDown
        || k == GrKey_Home || k == GrKey_End;
}

static void
folder_select(FolderModel *m, int idx, int shift, int list_range)
{
    int i, a, b, t;

    if (idx < 0 || idx >= m->n) {
        return;
    }
    if (shift && list_range) {
        a = m->anchor >= 0 ? m->anchor : idx;
        b = idx;
        if (a > b) {
            t = a;
            a = b;
            b = t;
        }
        for (i = 0; i < m->n; i++) {
            m->ents[i].selected = (i >= a && i <= b);
        }
        m->primary = idx;
    } else if (shift) {
        m->ents[idx].selected = 1;
        m->primary = idx;
    } else {
        fs_model_clear_sel(m);
        m->ents[idx].selected = 1;
        m->primary = idx;
        m->anchor = idx;
    }
    app_deselect_desktop();
}

static void
reveal_folder(FolderModel *m)
{
    if (m->view == 1) {
        app_list_reveal();
    } else {
        app_icon_reveal();
    }
}

static int
neighbor_icon(FolderModel *m, int idx, int dx, int dy)
{
    int i, best, bd, d, ax, ay, bx, by;
    if (idx < 0 || idx >= m->n) {
        return 0;
    }
    ax = m->ents[idx].x;
    ay = m->ents[idx].y;
    best = idx;
    bd = 1 << 30;
    for (i = 0; i < m->n; i++) {
        if (i == idx) {
            continue;
        }
        bx = m->ents[i].x - ax;
        by = m->ents[i].y - ay;
        if (dx < 0 && bx >= 0) {
            continue;
        }
        if (dx > 0 && bx <= 0) {
            continue;
        }
        if (dy < 0 && by >= 0) {
            continue;
        }
        if (dy > 0 && by <= 0) {
            continue;
        }
        d = bx * bx + by * by;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

void
app_handle_key(GrEvent *ev)
{
    FolderModel *m;
    UiState *ui;
    int k, shift, idx, i, page, prev;
    k = (int)ev->p1;
    shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    if (k == GrKey_Escape || k == 27) {
        app_clear_sel();
        return;
    }
    if (k == GrKey_Return) {
        app_open_selection();
        return;
    }
    m = front_folder();
    ui = ui_get();
    if (m) {
        k = map_nav_key(k, &shift);
        idx = m->primary;
        if (idx < 0 && m->n > 0 && folder_nav_key(k)) {
            idx = (k == GrKey_End) ? m->n - 1 : 0;
            fs_model_clear_sel(m);
            app_deselect_desktop();
            m->ents[idx].selected = 1;
            m->primary = idx;
            m->anchor = idx;
            reveal_folder(m);
            ui_mark_dirty();
            return;
        }
        if (m->view == 1) {
            if (idx < 0) {
                return;
            }
            if (k == GrKey_Left) {
                k = GrKey_Up;
            }
            if (k == GrKey_Right) {
                k = GrKey_Down;
            }
            prev = idx;
            if (k == GrKey_Home) {
                if (idx == 0) {
                    app_list_reveal();
                    ui_mark_dirty();
                    return;
                }
                idx = 0;
            } else if (k == GrKey_End) {
                if (idx + 1 >= m->n) {
                    app_list_reveal();
                    ui_mark_dirty();
                    return;
                }
                idx = m->n - 1;
            } else if (k == GrKey_PageUp || k == GrKey_PageDown) {
                page = app_list_page_rows();
                if (k == GrKey_PageUp) {
                    if (idx == 0) {
                        app_list_reveal();
                        ui_mark_dirty();
                        return;
                    }
                    idx -= page;
                    if (idx < 0) {
                        idx = 0;
                    }
                } else if (idx + 1 >= m->n) {
                    app_list_reveal();
                    ui_mark_dirty();
                    return;
                } else {
                    idx += page;
                    if (idx >= m->n) {
                        idx = m->n - 1;
                    }
                }
            } else if (k == GrKey_Up && idx > 0) {
                idx--;
            } else if (k == GrKey_Down && idx + 1 < m->n) {
                idx++;
            } else if (k != GrKey_Up && k != GrKey_Down) {
                return;
            } else {
                /* Already at the end. Bring that row back into the body. */
                app_list_reveal();
                ui_mark_dirty();
                return;
            }
            folder_select(m, idx, shift, 1);
            if (k == GrKey_PageUp || k == GrKey_PageDown) {
                app_list_scroll_rows(idx - prev);
            }
            app_list_reveal();
            ui_mark_dirty();
            return;
        }
        if (idx < 0 || m->n <= 0) {
            return;
        }
        prev = idx;
        if (k == GrKey_Home || k == GrKey_End
            || k == GrKey_PageUp || k == GrKey_PageDown) {
            if (k == GrKey_Home) {
                if (idx == 0) {
                    app_icon_reveal();
                    ui_mark_dirty();
                    return;
                }
                idx = 0;
            } else if (k == GrKey_End) {
                if (idx + 1 >= m->n) {
                    app_icon_reveal();
                    ui_mark_dirty();
                    return;
                }
                idx = m->n - 1;
            } else if (k == GrKey_PageUp) {
                if (idx == 0) {
                    app_icon_reveal();
                    ui_mark_dirty();
                    return;
                }
                page = app_icon_page_items();
                idx -= page;
                if (idx < 0) {
                    idx = 0;
                }
            } else if (idx + 1 >= m->n) {
                app_icon_reveal();
                ui_mark_dirty();
                return;
            } else {
                page = app_icon_page_items();
                idx += page;
                if (idx >= m->n) {
                    idx = m->n - 1;
                }
            }
            folder_select(m, idx, shift, 0);
            if (k == GrKey_PageUp || k == GrKey_PageDown) {
                app_icon_scroll_items(prev, idx);
            }
            app_icon_reveal();
            ui_mark_dirty();
            return;
        }
        {
            int dx = 0, dy = 0, nidx;
            if (k == GrKey_Left) {
                dx = -1;
            } else if (k == GrKey_Right) {
                dx = 1;
            } else if (k == GrKey_Up) {
                dy = -1;
            } else if (k == GrKey_Down) {
                dy = 1;
            } else {
                return;
            }
            nidx = neighbor_icon(m, idx, dx, dy);
            folder_select(m, nidx, shift, 0);
            app_icon_reveal();
            ui_mark_dirty();
        }
        return;
    }
    /* desktop */
    idx = -1;
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected) {
            idx = i;
        }
    }
    if (idx < 0 && ui->ndesk > 0 && (k == GrKey_Up || k == GrKey_Down
        || k == GrKey_Left || k == GrKey_Right)) {
        app_deselect_folders();
        ui->desk[0].selected = 1;
        ui_mark_dirty();
        return;
    }
    if (k == GrKey_Up && idx > 0) {
        if (!shift) {
            for (i = 0; i < ui->ndesk; i++) {
                ui->desk[i].selected = 0;
            }
        }
        app_deselect_folders();
        ui->desk[idx - 1].selected = 1;
        ui_mark_dirty();
    } else if (k == GrKey_Down && idx >= 0 && idx + 1 < ui->ndesk) {
        if (!shift) {
            for (i = 0; i < ui->ndesk; i++) {
                ui->desk[i].selected = 0;
            }
        }
        app_deselect_folders();
        ui->desk[idx + 1].selected = 1;
        ui_mark_dirty();
    }
}

void
app_drag_update(int mx, int my)
{
    UiState *ui;
    int dhit, widx;
    UiWindow *w;
    FolderModel *m;
    int cx, cy, cw, ch, hit;
    ui = ui_get();
    ui->mouse_x = mx;
    ui->mouse_y = my;
    if (mx - ui->track_wx > 4 || ui->track_wx - mx > 4
        || my - ui->track_wy > 4 || ui->track_wy - my > 4) {
        ui->drag_moved = 1;
    }
    ui->drop_kind = UI_DROP_NONE;
    ui->drop_path[0] = '\0';
    ui->drop_index = -1;
    if (!ui->drag_moved) {
        ui_mark_dirty();
        return;
    }
    dhit = app_desk_hit(mx, my);
    if (dhit >= 0) {
        if (ui->desk[dhit].is_trash) {
            ui->drop_kind = UI_DROP_TRASH;
            ui->drop_index = dhit;
        } else if (ui->desk[dhit].volume) {
            ui->drop_kind = UI_DROP_VOLUME;
            ui->drop_index = dhit;
            strncpy(ui->drop_path, ui->desk[dhit].path, UI_PATH_N - 1);
        } else if (ui->desk[dhit].is_folder) {
            ui->drop_kind = UI_DROP_DESK_FOLDER;
            ui->drop_index = dhit;
            strncpy(ui->drop_path, ui->desk[dhit].path, UI_PATH_N - 1);
        }
        ui_mark_dirty();
        return;
    }
    widx = ui_window_at(mx, my);
    if (widx >= 0 && ui->windows[widx].kind == UI_WK_FOLDER) {
        w = &ui->windows[widx];
        m = (FolderModel *)w->model;
        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        if (m && m->view == 0) {
            fs_model_layout_xy(m, 16, UI_ICON_GRID_W, UI_ICON_GRID_H, cw);
            hit = -1;
            {
                int i, ix, iy;
                for (i = 0; i < m->n; i++) {
                    ix = cx + m->ents[i].x - w->scroll_x;
                    iy = cy + m->ents[i].y - w->scroll_y;
                    if (ui_in_rect(mx, my, ix, iy, UI_ICON, UI_ICON)
                        && (m->ents[i].attr & FS_ATTR_DIR)) {
                        hit = i;
                        break;
                    }
                }
            }
            if (hit >= 0) {
                char p[FS_PATH_N];
                fs_join(p, (int)sizeof(p), m->path, m->ents[hit].label);
                ui->drop_kind = UI_DROP_FOLDER_ICON;
                strncpy(ui->drop_path, p, UI_PATH_N - 1);
            } else if (ui_in_rect(mx, my, cx, cy, cw, ch)) {
                ui->drop_kind = UI_DROP_FOLDER_WIN;
                strncpy(ui->drop_path, m->path, UI_PATH_N - 1);
            }
        } else if (m && ui_in_rect(mx, my, cx, cy, cw, ch)) {
            ui->drop_kind = UI_DROP_FOLDER_WIN;
            strncpy(ui->drop_path, m->path, UI_PATH_N - 1);
        }
    }
    if (ui->drop_kind == UI_DROP_NONE && my >= UI_MENUBAR_H
        && ui_window_at(mx, my) < 0) {
        ui->drop_kind = UI_DROP_DESKTOP;
        if (fs_desktop_path(ui->drop_path, UI_PATH_N) != 0) {
            ui->drop_kind = UI_DROP_NONE;
            ui->drop_path[0] = '\0';
        }
    }
    ui_mark_dirty();
}

void
app_drag_drop(int mx, int my, int ctrl)
{
    UiState *ui;
    char *srcs[64];
    int n, e, move;
    FsHooks h;
    ui = ui_get();
    app_drag_update(mx, my);
    if (!ui->drag_moved || ui->drop_kind == UI_DROP_NONE) {
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        return;
    }
    n = collect_sel(srcs, 64);
    if (n <= 0) {
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        return;
    }
    if (ui->drop_kind == UI_DROP_DESKTOP) {
        char parent[FS_PATH_N];
        int i, all_here;
        all_here = 1;
        for (i = 0; i < n; i++) {
            if (fs_parent(srcs[i], parent, (int)sizeof(parent)) != 0
                || plat_pathcasecmp(parent, ui->drop_path) != 0) {
                all_here = 0;
                break;
            }
        }
        if (all_here) {
            ui->tracking = UI_TRACK_NONE;
            ui->drag_from = -2;
            return;
        }
    }
    if (ui->drop_kind == UI_DROP_TRASH) {
        ui->tracking = UI_TRACK_NONE;
        app_delete_sel();
        return;
    }
    if (ui->drop_path[0] == '\0') {
        ui->tracking = UI_TRACK_NONE;
        return;
    }
    move = 0;
    if (!ctrl && n > 0) {
        move = (fs_volume_of(srcs[0]) == fs_volume_of(ui->drop_path));
    }
    /* Drop outline would paint over the progress window once it opens. */
    ui->tracking = UI_TRACK_NONE;
    ui->drag_from = -2;
    h = hooks();
    e = fs_copy(srcs, n, ui->drop_path, move, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert(move ? "Move was cancelled." : "Copy was cancelled.");
    } else if (e != 0) {
        ui_alert(fs_err_text(e));
    }
    app_refresh_folders();
}

void
app_marquee_update(int mx, int my)
{
    UiState *ui;
    ui = ui_get();
    ui->mouse_x = mx;
    ui->mouse_y = my;
    ui_mark_dirty();
}

void
app_marquee_end(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    FolderModel *m;
    int cx, cy, cw, ch, i, x0, y0, x1, y1, ix, iy;
    ui = ui_get();
    if (ui->track_win < 0 || ui->track_win >= UI_MAX_WINDOWS) {
        ui->tracking = UI_TRACK_NONE;
        return;
    }
    w = &ui->windows[ui->track_win];
    m = (FolderModel *)w->model;
    if (m == NULL) {
        ui->tracking = UI_TRACK_NONE;
        return;
    }
    app_deselect_desktop();
    x0 = ui->track_orig_x;
    y0 = ui->track_orig_y;
    x1 = mx;
    y1 = my;
    if (x0 > x1) {
        int t = x0; x0 = x1; x1 = t;
    }
    if (y0 > y1) {
        int t = y0; y0 = y1; y1 = t;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    fs_model_layout_xy(m, 16, UI_ICON_GRID_W, UI_ICON_GRID_H, cw);
    for (i = 0; i < m->n; i++) {
        ix = cx + m->ents[i].x - w->scroll_x;
        iy = cy + m->ents[i].y - w->scroll_y;
        if (ix < x1 && ix + UI_ICON > x0 && iy < y1 && iy + UI_ICON > y0) {
            m->ents[i].selected = 1;
            m->primary = i;
        }
    }
    ui->tracking = UI_TRACK_NONE;
    ui_mark_dirty();
}

int
app_set_video(int width, int height, int bpp)
{
    int oldw, oldh, oldbpp, changed;

    oldw = GrScreenX();
    oldh = GrScreenY();
    oldbpp = finder_screen_bpp();
    if (oldw == width && oldh == height && oldbpp == bpp) {
        return FINDER_TRUE;
    }

    GrMouseEraseCursor();
    ui_cursors_shutdown();
    GrEventUnInit();
#ifdef __DJGPP__
    GrSetMode(GR_default_text);
#endif
    if (!finder_try_mode_bpp(width, height, bpp)) {
        if (!finder_try_mode_bpp(oldw, oldh, oldbpp)) {
            finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H);
        }
        finder_init_input();
        finder_restore_gfx();
        prefs_apply();
        changed = (GrScreenX() != oldw || GrScreenY() != oldh
                   || finder_screen_bpp() != oldbpp);
        if (changed) {
            /* Screen size or depth changed, so rebuild the backbuffer. */
            if (!ui_recreate_backbuffer()) {
                return -1;
            }
            ui_clamp_windows();
            desktop_rebuild();
        }
        ui_mark_dirty();
        return FINDER_FALSE;
    }
    if (!ui_recreate_backbuffer()) {
        GrMouseEraseCursor();
        GrEventUnInit();
#ifdef __DJGPP__
        GrSetMode(GR_default_text);
#endif
        if (!finder_try_mode_bpp(oldw, oldh, oldbpp)
            || !ui_recreate_backbuffer()) {
            finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H);
            ui_recreate_backbuffer();
        }
        finder_init_input();
        finder_restore_gfx();
        prefs_apply();
        return -1;
    }
    finder_init_input();
    finder_restore_gfx();
    prefs_apply();
    ui_clamp_windows();
    desktop_rebuild();
    ui_mark_dirty();
    return FINDER_TRUE;
}
