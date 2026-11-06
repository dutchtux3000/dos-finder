#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <mgrx.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "app/session.h"
#include "app/prefs.h"
#include "app/menus.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "editor/editor.h"
#include "picture/picture.h"

static int g_quit;

/* Edit → Cut / Copy / Paste for files. Not the text clipboard (plat_clip). */
#define FILE_CLIP_MAX 64
static char g_file_clip[FILE_CLIP_MAX][FS_PATH_N];
static int g_file_clip_n;
static int g_file_clip_cut;

/* Last rubber-band rects. They are not window state, so the next
 * paint has to be told to erase them. */
static int g_drag_box;
static int g_drag_box_x, g_drag_box_y;
static int g_marq_on;
static int g_marq_x, g_marq_y, g_marq_w, g_marq_h;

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

static void
hook_blocking(void *ctx, int phase, unsigned long nbytes)
{
    (void)ctx;
    if (phase) {
        ui_cursor_begin_io(nbytes);
    } else {
        ui_cursor_end_io();
    }
}

static int
hook_overwrite(void *ctx, const char *name, int many)
{
    char msg[200], base[FS_PATH_N];
    int r;
    (void)ctx;
    fs_basename(name, base, (int)sizeof(base));
    snprintf(msg, sizeof(msg), "An item named \"%s\" already exists. Replace it?", base);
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
    h.blocking = hook_blocking;
    return h;
}

static int desk_has_file_sel(void);

static FolderView *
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
    return (FolderView *)ui->windows[idx].model;
}

static FolderView *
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
    FolderView *m;
    int i, e;
    unsigned char was[FS_MAX_ENTRIES];
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_FOLDER
            && ui->windows[i].model) {
            m = (FolderView *)ui->windows[i].model;
            for (e = 0; e < m->n && e < FS_MAX_ENTRIES; e++) {
                was[e] = (unsigned char)m->ents[e].selected;
            }
            folder_state_clear_sel(m);
            for (e = 0; e < m->n && e < FS_MAX_ENTRIES; e++) {
                if (was[e]) {
                    app_inval_folder_entry(m, e);
                }
            }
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
        if (!ui->desk[i].selected) {
            continue;
        }
        ui->desk[i].selected = 0;
        ui_invalidate_icon_at(ui->desk[i].x, ui->desk[i].y);
    }
}

static void
window_pressed(UiWindow *w)
{
    if (w->kind == UI_WK_FOLDER) {
        app_deselect_desktop();
    }
}

static void
media_changed(int volume)
{
    desktop_rebuild();
    app_info_refresh_volume(volume);
}

void
app_init(void)
{
    UiHandlers handlers;

    memset(&handlers, 0, sizeof(handlers));
    handlers.prepare_frame = menus_apply_front;
    handlers.shortcut_command = menus_shortcut_command;
    handlers.command = menus_handle_command;
    handlers.command_checked = app_view_checked;
    handlers.request_quit = app_request_quit;
    handlers.window_pressed = window_pressed;
    handlers.desktop_selected = app_deselect_folders;
    handlers.desktop_open = app_open_desk_icon;
    handlers.drag_update = app_drag_update;
    handlers.drag_drop = app_drag_drop;
    handlers.marquee_update = app_marquee_update;
    handlers.marquee_end = app_marquee_end;
    handlers.key = app_handle_key;
    handlers.media_changed = media_changed;
    ui_set_handlers(&handlers);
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
            if (!editor_confirm_close(&ui->windows[i])) {
                return;
            }
        }
    }
    if (session_save_windows() != 0) {
        if (ui_confirm("Cannot save open windows. Quit anyway?",
                       "Cancel", "Quit") != 2) {
            return;
        }
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_DOCUMENT) {
            editor_dispose(&ui->windows[i]);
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
    FolderView *m;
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
                fs_join(paths[n], FS_PATH_N, m->path, m->ents[i].file->label);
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
    FolderView *m;
    FolderItem *e;
    UiState *ui;
    int i, opened;
    m = front_folder();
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
    FolderView *m;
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
    if (!ui_prompt_name("Name for the new folder:", "Create", "NEWFOLDR", name,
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
        desk_select_path(path);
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
    h = hooks();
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
    m = front_folder();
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
        ui_error(fs_err_text(e));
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
        desk_select_path(dest);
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

void
app_rename_sel(void)
{
    FolderView *m;
    char *srcs[64];
    char src[FS_PATH_N], dest[FS_PATH_N], dir[FS_PATH_N];
    char base[FS_PATH_N], newname[UI_FIELD_N], desk[FS_PATH_N];
    int n, e, on_desk;

    n = collect_sel(srcs, 64);
    if (n <= 0) {
        if (front_folder() == NULL && desk_has_volume_sel()) {
            ui_error("Cannot rename a disk.");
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
        ui_error("Cannot rename the Desktop folder.");
        return;
    }
    fs_parent(src, desk, (int)sizeof(desk));
    fs_basename(src, base, (int)sizeof(base));
    if (!ui_prompt_name("Rename this item:", "Rename", base, newname,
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
    m = front_folder();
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

/* File → Close: close_query releases the folder model, then destroy. */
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

void
app_delete_sel(void)
{
    char *srcs[64];
    int n, e;
    FsHooks h;
    n = collect_sel(srcs, 64);
    if (n <= 0) {
        if (front_folder() == NULL && desk_has_volume_sel()) {
            ui_error("Cannot delete a disk.");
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
    close_deleted_folders(srcs, n);
    if (e == FS_ERR_CANCEL) {
        ui_alert("Delete was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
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
            ui_error(move ? "Cannot move a disk." : "Cannot copy a disk.");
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
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}

/* A CD-ROM, or a folder with the read-only attribute, cannot take the
 * new file. Ask until the chosen folder can be written. Cancel returns
 * 0 and the caller writes nothing. */
static int
ask_writable_parent(char *parent, int n)
{
    char picked[FS_PATH_N];

    if (parent == NULL || n < 4 || parent[0] == '\0') {
        return 0;
    }
    while (app_path_is_locked(parent)) {
        if (!ui_pick_folder(picked, (int)sizeof(picked)) || picked[0] == '\0') {
            return 0;
        }
        if ((int)strlen(picked) >= n) {
            ui_error("That name is too long.");
            return 0;
        }
        strncpy(parent, picked, (size_t)n - 1);
        parent[n - 1] = '\0';
    }
    return 1;
}

static int
confirm_extract_names(void *ctx)
{
    (void)ctx;
    return ui_confirm("Some filenames are too long or cannot be used on this disk. "
                      "They will be renamed during extraction. "
                      "Do you want to continue?", "Cancel", "Extract") == 2;
}

void
app_extract_zips(void)
{
    char *srcs[64];
    char parent[FS_PATH_N];
    int n, i, nz, e, got;
    FsHooks h;

    n = collect_sel(srcs, 64);
    nz = 0;
    got = 0;
    parent[0] = '\0';
    for (i = 0; i < n; i++) {
        if (srcs[i] == NULL || !fs_zip_is_file(srcs[i])) {
            continue;
        }
        nz++;
        if (got) {
            continue;
        }
        if (fs_parent(srcs[i], parent, (int)sizeof(parent)) != 0) {
            ui_error("That name is too long.");
            return;
        }
        got = 1;
    }
    if (nz <= 0) {
        if (front_folder() == NULL && desk_has_volume_sel()) {
            ui_error("Cannot extract a disk.");
        } else {
            ui_alert("Select a zip file.");
        }
        return;
    }
    if (!ask_writable_parent(parent, (int)sizeof(parent))) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (srcs[i] == NULL || !fs_zip_is_file(srcs[i])) {
            continue;
        }
        if (app_zip_prepare(srcs[i]) != 0) {
            app_refresh_folders();
            return;
        }
        h = hooks();
        h.rename_names = confirm_extract_names;
        e = fs_zip_extract(srcs[i], parent, &h);
        if (e == FS_ERR_CANCEL) {
            ui_alert("Extract was cancelled.");
            app_refresh_folders();
            return;
        }
        if (e != 0) {
            ui_error(fs_err_text(e));
            app_refresh_folders();
            return;
        }
    }
    app_refresh_folders();
}

void
app_compress_sel(void)
{
    char *srcs[64];
    char dest[FS_PATH_N];
    char parent[FS_PATH_N];
    char base[FS_PATH_N];
    char msg[200];
    int n, i, keep, e, replace, choice;
    FsHooks h;

    n = collect_sel(srcs, 64);
    if (n <= 0) {
        if (front_folder() == NULL && desk_has_volume_sel()) {
            ui_error("Cannot compress a disk.");
        } else {
            ui_alert("Select items to compress.");
        }
        return;
    }
    if (front_folder() == NULL && desk_has_volume_sel()) {
        ui_error("Cannot compress a disk.");
        return;
    }
    e = fs_zip_compress_dest(srcs[0], dest, (int)sizeof(dest));
    if (e != 0) {
        ui_error(fs_err_text(e));
        return;
    }
    if (fs_parent(srcs[0], parent, (int)sizeof(parent)) != 0) {
        ui_error("That name is too long.");
        return;
    }
    if (!ask_writable_parent(parent, (int)sizeof(parent))) {
        return;
    }
    /* The stem stays. Only the folder from the picker replaces the parent. */
    if (fs_basename(dest, base, (int)sizeof(base)) != 0
        || fs_join(dest, (int)sizeof(dest), parent, base) != 0) {
        ui_error("That name is too long.");
        return;
    }
    keep = 0;
    for (i = 0; i < n; i++) {
        if (srcs[i] != NULL && plat_pathcasecmp(srcs[i], dest) != 0) {
            keep++;
        }
    }
    if (keep == 0) {
        ui_error("Cannot compress an item into itself.");
        return;
    }
    replace = 0;
    if (fs_exists(dest) && !fs_is_dir(dest)) {
        fs_basename(dest, base, (int)sizeof(base));
        snprintf(msg, sizeof(msg),
                "A zip file named \"%s\" already exists. "
                "Merge the selected items into it, or replace the zip file?",
                base);
        choice = ui_confirm3(msg, "Merge", "Cancel", "Replace");
        if (choice == 1) {
            replace = 0;
        } else if (choice == 2) {
            replace = 1;
        } else {
            ui_alert("Compress was cancelled.");
            return;
        }
    }
    if (!replace && fs_exists(dest) && !fs_is_dir(dest)) {
        if (app_zip_prepare(dest) != 0) {
            app_refresh_folders();
            return;
        }
    } else if (fs_zip_is_inside(dest)) {
        if (app_zip_prepare(dest) != 0) {
            app_refresh_folders();
            return;
        }
    }
    h = hooks();
    e = fs_zip_compress_at(srcs, n, dest, replace, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert("Compress was cancelled.");
    } else if (e == FS_ERR_SELF) {
        ui_error("Cannot compress an item into itself.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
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
    FolderView *m;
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

/* A selected host file whose name ends .ZIP. A folder of that name,
 * and a .ZIP entry inside an open archive, do not count. */
static int
front_has_zip_sel(void)
{
    FolderView *m;
    UiState *ui;
    int i, saw;

    ui = ui_get();
    /* Same selection Extract acts on. */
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
        saw = 0;
        for (i = 0; i < m->n; i++) {
            if (!m->ents[i].selected) {
                continue;
            }
            if (m->ents[i].file->attr & FS_ATTR_DIR) {
                continue;
            }
            if (fs_is_zip_name(m->ents[i].file->label)) {
                saw = 1;
                break;
            }
        }
        if (!saw) {
            return 0;
        }
        /* The window is the archive, so those names are entries. */
        if (fs_zip_contains(m->path)) {
            return 0;
        }
        return 1;
    }
    for (i = 0; i < ui->ndesk; i++) {
        if (!ui->desk[i].selected || ui->desk[i].is_folder
            || ui->desk[i].volume || ui->desk[i].is_trash
            || ui->desk[i].path[0] == '\0') {
            continue;
        }
        if (fs_is_zip_name(ui->desk[i].path)) {
            return 1;
        }
    }
    return 0;
}

static void
file_clip_store(int cut)
{
    FolderView *m;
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
                        m->ents[i].file->label) != 0) {
                continue;
            }
            n++;
        }
    } else if (desk_is_front()) {
        /* A disk is not a file. Refuse the whole selection so a mixed
         * selection does not quietly drop the disk. */
        if (desk_has_volume_sel()) {
            ui_error(cut ? "Cannot cut a disk." : "Cannot copy a disk.");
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
    FolderView *m;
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

/* Next free duplicate name, skipping names already reserved in taken. */
static int
pick_dup_name(const char *dir, const char *name, char taken[][FS_NAME_N], int ntaken,
              char *out, int n)
{
    char cand[FS_NAME_N];
    int i, k, sl, used, e;

    for (i = 1; i <= 999; i++) {
        e = fs_duplicate_candidate(dir, name, i, cand, sizeof(cand));
        if (e != 0) {
            return e;
        }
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
        e = fs_name_taken(dir, cand, &used);
        if (e != 0) {
            return e;
        }
        if (!used) {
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
    static char names[FILE_CLIP_MAX][FS_NAME_N];
    char *namep[FILE_CLIP_MAX];
    char base[FS_PATH_N];
    FsHooks h;
    int i, e;

    if (n > FILE_CLIP_MAX) {
        n = FILE_CLIP_MAX;
    }
    for (i = 0; i < n; i++) {
        fs_basename(srcs[i], base, (int)sizeof(base));
        e = pick_dup_name(dir, base, names, i, names[i], FS_NAME_N);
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
        ui_error(fs_err_text(e));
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
    /* Items already in this folder: a copy gets a numbered name. A cut is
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
    FolderView *m;
    FolderItem *e;
    UiState *ui;
    UiDeskIcon *d;
    char path[FS_PATH_N];
    int i;

    m = front_folder();
    if (m && (e = folder_state_primary(m))) {
        if (fs_join(path, (int)sizeof(path), m->path, e->file->label) != 0) {
            ui_error("The item could not be found.");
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
    FolderView *m;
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
            m->anchor = 0;
        }
        ui_mark_dirty();
        return;
    }
    ui = ui_get();
    app_deselect_folders();
    for (i = 0; i < ui->ndesk; i++) {
        ui->desk[i].selected = 1;
    }
    ui->desk_anchor = ui->ndesk > 0 ? 0 : -1;
    ui_mark_dirty();
}

void
app_clear_sel(void)
{
    FolderView *m;
    UiState *ui;
    int i;
    if (editor_front()) {
        editor_clear(editor_front());
        return;
    }
    m = front_folder();
    if (m) {
        folder_state_clear_sel(m);
        ui_mark_dirty();
        return;
    }
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        ui->desk[i].selected = 0;
    }
    ui->desk_anchor = -1;
    ui_mark_dirty();
}

void
app_set_view(int view, int sort)
{
    FolderView *m;
    m = front_folder();
    if (m == NULL) {
        plat_beep();
        return;
    }
    if (view == 0) {
        m->view = 0;
    } else {
        folder_state_choose_column(m, sort, m->view == 1);
    }
    app_sync_menus();
    ui_mark_dirty();
}

int
app_view_checked(int cmd)
{
    FolderView *m;
    FinderPrefs pref;
    if (cmd >= CMD_WINDOW_BASE && cmd < CMD_WINDOW_BASE + UI_MAX_WINDOWS) {
        return ui_window_front() == (cmd - CMD_WINDOW_BASE);
    }
    if (cmd == CMD_WORD_WRAP) {
        prefs_get(&pref);
        return pref.wrap ? 1 : 0;
    }
    if (cmd == CMD_PIC_HALF) {
        return picture_zoom_matches(PIC_ZOOM_HALF);
    }
    if (cmd == CMD_PIC_FULL) {
        return picture_zoom_matches(PIC_ZOOM_FULL);
    }
    if (cmd == CMD_PIC_DOUBLE) {
        return picture_zoom_matches(PIC_ZOOM_DOUBLE);
    }
    if (cmd == CMD_PIC_FILL) {
        return picture_zoom_matches(PIC_ZOOM_FILL);
    }
    if (cmd == CMD_PIC_FIT) {
        return picture_zoom_matches(PIC_ZOOM_FIT);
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

void
app_sync_menus(void)
{
    UiState *ui;
    FolderView *m;
    int i, j, files, vols, paste_on, zip_on, compress_on;
    UiMenu *vm;
    ui = ui_get();
    m = front_folder();
    files = front_copyable(&vols);
    paste_on = (g_file_clip_n > 0 && (m != NULL || desk_is_front()));
    zip_on = front_has_zip_sel();
    compress_on = files > 0;
    for (i = 0; i < ui->nmenus; i++) {
        vm = &ui->menus[i];
        if (strcmp(vm->title, "File") == 0) {
            for (j = 0; j < vm->nitems; j++) {
                if (vm->items[j].command == CMD_EXTRACT) {
                    vm->items[j].disabled = !zip_on;
                } else if (vm->items[j].command == CMD_COMPRESS) {
                    vm->items[j].disabled = !compress_on;
                }
            }
        } else if (strcmp(vm->title, "View") == 0) {
            for (j = 0; j < vm->nitems; j++) {
                if (vm->items[j].command == CMD_VIEW_ICON) {
                    vm->items[j].disabled = 0;
                } else if (vm->items[j].command >= CMD_VIEW_NAME
                           && vm->items[j].command <= CMD_VIEW_DATE) {
                    vm->items[j].disabled = (m == NULL);
                } else if (vm->items[j].command == CMD_REFRESH) {
                    vm->items[j].disabled = (m == NULL && !desk_is_front());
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

static void
folder_key_damage(FolderView *m, const unsigned char *was, int sx, int sy)
{
    UiState *ui;
    UiWindow *w;
    int i;

    ui = ui_get();
    w = NULL;
    if (ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS
        && ui->windows[ui->active_win].model == (void *)m) {
        w = &ui->windows[ui->active_win];
    }
    if (w == NULL) {
        ui_mark_dirty();
        return;
    }
    if (w->scroll_x != sx || w->scroll_y != sy) {
        ui_invalidate_window(w);
        return;
    }
    for (i = 0; i < m->n && i < FS_MAX_ENTRIES; i++) {
        if (was[i] != (unsigned char)m->ents[i].selected) {
            app_inval_folder_entry(m, i);
        }
    }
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
folder_select(FolderView *m, int idx, int shift, int list_range)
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
        folder_state_clear_sel(m);
        m->ents[idx].selected = 1;
        m->primary = idx;
        m->anchor = idx;
    }
    app_deselect_desktop();
}

static void
reveal_folder(FolderView *m)
{
    if (m->view == 1) {
        app_list_reveal();
    } else {
        app_icon_reveal();
    }
}

static int
neighbor_icon(FolderView *m, int idx, int dx, int dy)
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
    FolderView *m;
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
        unsigned char was[FS_MAX_ENTRIES];
        int sx, sy, fi;
        UiWindow *fw;
        fw = NULL;
        if (ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS) {
            fw = &ui->windows[ui->active_win];
        }
        sx = fw ? fw->scroll_x : 0;
        sy = fw ? fw->scroll_y : 0;
        for (fi = 0; fi < m->n && fi < FS_MAX_ENTRIES; fi++) {
            was[fi] = (unsigned char)m->ents[fi].selected;
        }
        k = map_nav_key(k, &shift);
        idx = m->primary;
        if (idx < 0 && m->n > 0 && folder_nav_key(k)) {
            idx = (k == GrKey_End) ? m->n - 1 : 0;
            folder_state_clear_sel(m);
            app_deselect_desktop();
            m->ents[idx].selected = 1;
            m->primary = idx;
            m->anchor = idx;
            reveal_folder(m);
            folder_key_damage(m, was, sx, sy);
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
                    folder_key_damage(m, was, sx, sy);
                    return;
                }
                idx = 0;
            } else if (k == GrKey_End) {
                if (idx + 1 >= m->n) {
                    app_list_reveal();
                    folder_key_damage(m, was, sx, sy);
                    return;
                }
                idx = m->n - 1;
            } else if (k == GrKey_PageUp || k == GrKey_PageDown) {
                page = app_list_page_rows();
                if (k == GrKey_PageUp) {
                    if (idx == 0) {
                        app_list_reveal();
                        folder_key_damage(m, was, sx, sy);
                        return;
                    }
                    idx -= page;
                    if (idx < 0) {
                        idx = 0;
                    }
                } else if (idx + 1 >= m->n) {
                    app_list_reveal();
                    folder_key_damage(m, was, sx, sy);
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
                folder_key_damage(m, was, sx, sy);
                return;
            }
            folder_select(m, idx, shift, 1);
            if (k == GrKey_PageUp || k == GrKey_PageDown) {
                app_list_scroll_rows(idx - prev);
            }
            app_list_reveal();
            folder_key_damage(m, was, sx, sy);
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
                    folder_key_damage(m, was, sx, sy);
                    return;
                }
                idx = 0;
            } else if (k == GrKey_End) {
                if (idx + 1 >= m->n) {
                    app_icon_reveal();
                    folder_key_damage(m, was, sx, sy);
                    return;
                }
                idx = m->n - 1;
            } else if (k == GrKey_PageUp) {
                if (idx == 0) {
                    app_icon_reveal();
                    folder_key_damage(m, was, sx, sy);
                    return;
                }
                page = app_icon_page_items();
                idx -= page;
                if (idx < 0) {
                    idx = 0;
                }
            } else if (idx + 1 >= m->n) {
                app_icon_reveal();
                folder_key_damage(m, was, sx, sy);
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
            folder_key_damage(m, was, sx, sy);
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
            folder_key_damage(m, was, sx, sy);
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
        ui_invalidate_icon_at(ui->desk[0].x, ui->desk[0].y);
        return;
    }
    if (k == GrKey_Up && idx > 0) {
        if (!shift) {
            for (i = 0; i < ui->ndesk; i++) {
                if (ui->desk[i].selected) {
                    ui->desk[i].selected = 0;
                    ui_invalidate_icon_at(ui->desk[i].x, ui->desk[i].y);
                }
            }
        }
        app_deselect_folders();
        ui->desk[idx - 1].selected = 1;
        ui_invalidate_icon_at(ui->desk[idx - 1].x, ui->desk[idx - 1].y);
    } else if (k == GrKey_Down && idx >= 0 && idx + 1 < ui->ndesk) {
        if (!shift) {
            for (i = 0; i < ui->ndesk; i++) {
                if (ui->desk[i].selected) {
                    ui->desk[i].selected = 0;
                    ui_invalidate_icon_at(ui->desk[i].x, ui->desk[i].y);
                }
            }
        }
        app_deselect_folders();
        ui->desk[idx + 1].selected = 1;
        ui_invalidate_icon_at(ui->desk[idx + 1].x, ui->desk[idx + 1].y);
    }
}

static void
drag_box_move(int x, int y)
{
    if (g_drag_box && g_drag_box_x == x && g_drag_box_y == y) {
        return;
    }
    if (g_drag_box) {
        ui_invalidate(g_drag_box_x, g_drag_box_y, 33, 33);
    }
    ui_invalidate(x, y, 33, 33);
    g_drag_box = 1;
    g_drag_box_x = x;
    g_drag_box_y = y;
}

static void
drag_drop_icon(UiState *ui, int idx)
{
    if (idx < 0 || idx >= ui->ndesk) {
        return;
    }
    ui_invalidate_icon_at(ui->desk[idx].x, ui->desk[idx].y);
}

void
app_drag_update(int mx, int my)
{
    UiState *ui;
    int dhit, widx, prev_drop;
    UiWindow *w;
    FolderView *m;
    int cx, cy, cw, ch, hit;
    ui = ui_get();
    prev_drop = ui->drop_index;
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
        drag_box_move(mx - 16, my - 16);
        if (prev_drop != ui->drop_index) {
            drag_drop_icon(ui, prev_drop);
            drag_drop_icon(ui, ui->drop_index);
        }
        return;
    }
    widx = ui_window_at(mx, my);
    if (widx >= 0 && ui->windows[widx].kind == UI_WK_FOLDER) {
        w = &ui->windows[widx];
        m = (FolderView *)w->model;
        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        if (m && m->view == 0) {
            folder_state_layout_xy(m, 16, UI_ICON_GRID_W, UI_ICON_GRID_H, cw);
            hit = -1;
            {
                int i, ix, iy;
                for (i = 0; i < m->n; i++) {
                    ix = cx + m->ents[i].x - w->scroll_x;
                    iy = cy + m->ents[i].y - w->scroll_y;
                    if (ui_in_rect(mx, my, ix, iy, UI_ICON, UI_ICON)
                        && (m->ents[i].file->attr & FS_ATTR_DIR)) {
                        hit = i;
                        break;
                    }
                }
            }
            if (hit >= 0) {
                char p[FS_PATH_N];
                fs_join(p, (int)sizeof(p), m->path, m->ents[hit].file->label);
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
    drag_box_move(mx - 16, my - 16);
    if (prev_drop != ui->drop_index) {
        drag_drop_icon(ui, prev_drop);
        drag_drop_icon(ui, ui->drop_index);
    }
}

void
app_drag_drop(int mx, int my, int ctrl)
{
    UiState *ui;
    char *srcs[64];
    int n, e, move, di;
    FsHooks h;
    ui = ui_get();
    app_drag_update(mx, my);
    app_folder_click_release(ui->drag_moved);
    /* The outline is not window state. Clear it before the next paint. */
    ui->tracking = UI_TRACK_NONE;
    if (g_drag_box) {
        ui_invalidate(g_drag_box_x, g_drag_box_y, 33, 33);
        g_drag_box = 0;
    }
    di = ui->drop_index;
    ui->drop_index = -1;
    drag_drop_icon(ui, di);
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
    /* Dragging an entry out of its zip copies it. Move To and Cut still move. */
    if (move && fs_zip_drag_leaves(srcs, n, ui->drop_path)) {
        move = 0;
    }
    /* Drop outline would paint over the progress window once it opens. */
    ui->tracking = UI_TRACK_NONE;
    ui->drag_from = -2;
    h = hooks();
    h.rename_names = confirm_extract_names;
    e = fs_copy(srcs, n, ui->drop_path, move, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert(move ? "Move was cancelled." : "Copy was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}

static void
marq_norm(int x0, int y0, int x1, int y1, int *x, int *y, int *w, int *h)
{
    int t;
    if (x0 > x1) {
        t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y0 > y1) {
        t = y0;
        y0 = y1;
        y1 = t;
    }
    *x = x0;
    *y = y0;
    *w = x1 - x0 + 1;
    *h = y1 - y0 + 1;
}

void
app_marquee_update(int mx, int my)
{
    UiState *ui;
    int x, y, w, h;
    ui = ui_get();
    ui->mouse_x = mx;
    ui->mouse_y = my;
    marq_norm(ui->track_orig_x, ui->track_orig_y, mx, my, &x, &y, &w, &h);
    if (g_marq_on && x == g_marq_x && y == g_marq_y
        && w == g_marq_w && h == g_marq_h) {
        return;
    }
    if (g_marq_on) {
        ui_invalidate(g_marq_x, g_marq_y, g_marq_w, g_marq_h);
    }
    ui_invalidate(x, y, w, h);
    g_marq_on = 1;
    g_marq_x = x;
    g_marq_y = y;
    g_marq_w = w;
    g_marq_h = h;
}

/* Icons the desktop box touches. The rectangle matches a click:
 * the bitmap and the caption under it. */
static void
desk_marquee_select(UiState *ui, int mx, int my)
{
    int i, x0, y0, x1, y1, t, ix, iy, first;
    unsigned char was[UI_MAX_DESK_ICONS];

    x0 = ui->track_orig_x;
    y0 = ui->track_orig_y;
    x1 = mx;
    y1 = my;
    if (x0 > x1) {
        t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y0 > y1) {
        t = y0;
        y0 = y1;
        y1 = t;
    }
    for (i = 0; i < ui->ndesk && i < UI_MAX_DESK_ICONS; i++) {
        was[i] = (unsigned char)ui->desk[i].selected;
    }
    first = -1;
    for (i = 0; i < ui->ndesk; i++) {
        ix = ui->desk[i].x;
        iy = ui->desk[i].y;
        if (ix < x1 && ix + UI_ICON > x0
            && iy < y1 && iy + UI_ICON + UI_ICON_LABEL_H > y0) {
            ui->desk[i].selected = 1;
            if (first < 0) {
                first = i;
            }
        }
    }
    if (first >= 0) {
        app_deselect_folders();
        if (ui->desk_anchor < 0 || ui->desk_anchor >= ui->ndesk) {
            ui->desk_anchor = first;
        }
    }
    for (i = 0; i < ui->ndesk && i < UI_MAX_DESK_ICONS; i++) {
        if (was[i] != (unsigned char)ui->desk[i].selected) {
            ui_invalidate_icon_at(ui->desk[i].x, ui->desk[i].y);
        }
    }
}

void
app_marquee_end(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    FolderView *m;
    int cx, cy, cw, ch, i, x0, y0, x1, y1, ix, iy;
    unsigned char was[FS_MAX_ENTRIES];
    ui = ui_get();
    ui->tracking = UI_TRACK_NONE;
    if (g_marq_on) {
        ui_invalidate(g_marq_x, g_marq_y, g_marq_w, g_marq_h);
        g_marq_on = 0;
    }
    if (ui->track_win < 0) {
        desk_marquee_select(ui, mx, my);
        return;
    }
    if (ui->track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui->windows[ui->track_win];
    m = (FolderView *)w->model;
    if (m == NULL) {
        return;
    }
    for (i = 0; i < m->n && i < FS_MAX_ENTRIES; i++) {
        was[i] = (unsigned char)m->ents[i].selected;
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
    folder_state_layout_xy(m, 16, UI_ICON_GRID_W, UI_ICON_GRID_H, cw);
    {
        int first;
        first = -1;
        for (i = 0; i < m->n; i++) {
            ix = cx + m->ents[i].x - w->scroll_x;
            iy = cy + m->ents[i].y - w->scroll_y;
            if (ix < x1 && ix + UI_ICON > x0 && iy < y1 && iy + UI_ICON > y0) {
                m->ents[i].selected = 1;
                if (first < 0) {
                    first = i;
                }
                m->primary = i;
            }
        }
        if (first >= 0 && (m->anchor < 0 || m->anchor >= m->n)) {
            m->anchor = first;
        }
    }
    for (i = 0; i < m->n && i < FS_MAX_ENTRIES; i++) {
        if (was[i] != (unsigned char)m->ents[i].selected) {
            app_inval_folder_entry(m, i);
        }
    }
}

static int
app_set_video_impl(int width, int height, int bpp)
{
    int oldw, oldh, oldbpp, changed, now;

    oldw = GrScreenX();
    oldh = GrScreenY();
    /* 15-bit is the 16-bit label. 24-bit is the 32-bit label. */
    oldbpp = finder_bpp_label(finder_screen_bpp());
    if (oldbpp == 0) {
        oldbpp = finder_screen_bpp();
    }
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
        now = finder_bpp_label(finder_screen_bpp());
        if (now == 0) {
            now = finder_screen_bpp();
        }
        changed = (GrScreenX() != oldw || GrScreenY() != oldh || now != oldbpp);
        if (changed) {
            /* Screen size or depth changed, so rebuild the backbuffer. */
            if (!ui_recreate_backbuffer()) {
                picture_rebind();
                return -1;
            }
            ui_clamp_windows();
            desktop_rebuild();
        }
        picture_rebind();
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
        picture_rebind();
        return -1;
    }
    finder_init_input();
    finder_restore_gfx();
    prefs_apply();
    ui_clamp_windows();
    desktop_rebuild();
    picture_rebind();
    ui_mark_dirty();
    return FINDER_TRUE;
}

int
app_set_video(int width, int height, int bpp)
{
    unsigned long started;
    int result, oldw, oldh, oldbpp;

    oldw = GrScreenX();
    oldh = GrScreenY();
    oldbpp = finder_screen_bpp();
    started = plat_msec();
    result = app_set_video_impl(width, height, bpp);
    plat_log_step(started,
                  "Settings mode %dx%d %d-bit: result %d, previous mode restored: %s",
                  width, height, bpp, result,
                  result == 1 ? "not needed" :
                  (GrScreenX() == oldw && GrScreenY() == oldh
                   && finder_screen_bpp() == oldbpp ? "yes" : "no"));
    return result;
}
