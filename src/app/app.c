#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <mgrx.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "app/menus.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "editor/editor.h"

static int g_quit;

static int
hook_pump(void *ctx)
{
    (void)ctx;
    return ui_progress_cancelled();
}

static void
hook_begin(void *ctx, const char *title, unsigned long total)
{
    (void)ctx;
    ui_progress_begin(title, total);
}

static void
hook_update(void *ctx, const char *name, unsigned long done, unsigned long total,
            unsigned long n_done, unsigned long n_total)
{
    (void)ctx;
    ui_progress_update(name, done, total, n_done, n_total);
}

static void
hook_end(void *ctx)
{
    (void)ctx;
    ui_progress_end();
}

static int
hook_overwrite(void *ctx, const char *name)
{
    char msg[200], base[64];
    (void)ctx;
    fs_basename(name, base, (int)sizeof(base));
    sprintf(msg, "An item named \"%s\" already exists. Replace it?", base);
    return ui_confirm(msg, "Cancel", "OK") == 2;
}

static FsHooks
hooks(void)
{
    FsHooks h;
    memset(&h, 0, sizeof(h));
    h.pump = hook_pump;
    h.begin = hook_begin;
    h.update = hook_update;
    h.end = hook_end;
    h.overwrite = hook_overwrite;
    return h;
}

static FolderModel *
front_folder(void)
{
    UiState *ui;
    int f;
    ui = ui_get();
    f = ui_window_front();
    if (f < 0 || ui->windows[f].kind != UI_WK_FOLDER) {
        return NULL;
    }
    return (FolderModel *)ui->windows[f].model;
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
    m = front_folder();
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
        if (ui->desk[i].selected && ui->desk[i].path[0] && !ui->desk[i].is_trash) {
            strncpy(paths[n], ui->desk[i].path, FS_PATH_N - 1);
            buf[n] = paths[n];
            n++;
        }
    }
    return n;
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
        if (ui->desk[i].selected && (ui->desk[i].is_folder || ui->desk[i].volume)) {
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
    char created[16], path[FS_PATH_N];
    int e, i;
    m = front_folder();
    if (m == NULL) {
        ui_alert("Open a folder to create a new folder.");
        return;
    }
    e = fs_mkdir_newfolder(m->path, created, (int)sizeof(created));
    if (e != 0) {
        ui_alert(fs_err_text(e));
        return;
    }
    fs_model_reload(m);
    for (i = 0; i < m->n; i++) {
        if (plat_pathcasecmp(m->ents[i].label, created) == 0) {
            fs_model_clear_sel(m);
            m->ents[i].selected = 1;
            m->primary = i;
            m->anchor = i;
            break;
        }
    }
    app_refresh_folders();
    (void)path;
}

void
app_duplicate(void)
{
    FolderModel *m;
    char destname[16], dest[FS_PATH_N], src[FS_PATH_N];
    char *srcs[1];
    FsHooks h;
    int e;
    FolderEntry *pe;
    m = front_folder();
    if (m == NULL || (pe = fs_model_primary(m)) == NULL) {
        ui_alert("Select an item to duplicate.");
        return;
    }
    e = fs_duplicate_name(m->path, pe->label, destname, (int)sizeof(destname));
    if (e != 0) {
        ui_alert(fs_err_text(e));
        return;
    }
    fs_join(src, (int)sizeof(src), m->path, pe->label);
    fs_join(dest, (int)sizeof(dest), m->path, destname);
    srcs[0] = src;
    /* copy into same dir under new name: dest_dir is parent, but dest name is destname.
       fs_copy uses basename of src. So copy then rename? Easier: copy to parent
       would collide. Implement by copying to dest_dir after temporarily...
       Use fs_copy to parent then we need custom dest name.
       Workaround: copy_tree via dest_dir + destname: change fs_copy to use basename.
       Duplicate: copy src to dest_dir with new name = destname.
    */
    {
        /* copy into dest_dir, then rename C:/NAME to C:/NAME.001 if needed.
           If source is A.TXT, copy creates dest_dir/A.TXT which exists.
           So pass dest_dir as a unique temp... simpler path: dest_dir is parent,
           but first rename isn't right.
           Call fs_copy with dest_dir and then rename the copy.
        */
        char tmpdir[FS_PATH_N], tmpname[16];
        e = fs_mkdir_newfolder(m->path, tmpname, (int)sizeof(tmpname));
        if (e != 0) {
            ui_alert(fs_err_text(e));
            return;
        }
        fs_join(tmpdir, (int)sizeof(tmpdir), m->path, tmpname);
        srcs[0] = src;
        h = hooks();
        e = fs_copy(srcs, 1, tmpdir, 0, &h);
        if (e == 0) {
            char copied[FS_PATH_N], finalp[FS_PATH_N];
            char hosts[PLAT_PATH_N], hostd[PLAT_PATH_N];
            fs_join(copied, (int)sizeof(copied), tmpdir, pe->label);
            fs_join(finalp, (int)sizeof(finalp), m->path, destname);
            if (plat_host_path(copied, hosts, (int)sizeof(hosts)) == 0
                && plat_host_path(finalp, hostd, (int)sizeof(hostd)) == 0) {
                rename(hosts, hostd);
            }
            {
                char *del[1];
                del[0] = tmpdir;
                fs_delete(del, 1, NULL);
            }
        }
        if (e != 0 && e != FS_ERR_CANCEL) {
            ui_alert(fs_err_text(e));
        }
    }
    app_refresh_folders();
}

void
app_delete_sel(void)
{
    char *srcs[64];
    int n, e;
    FsHooks h;
    n = collect_sel(srcs, 64);
    if (n <= 0) {
        ui_alert("Select items to delete.");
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
        ui_alert(move ? "Select items to move." : "Select items to copy.");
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

void
app_get_info(void)
{
    FolderModel *m;
    FolderEntry *e;
    char path[FS_PATH_N], msg[240];
    m = front_folder();
    if (m && (e = fs_model_primary(m))) {
        fs_join(path, (int)sizeof(path), m->path, e->label);
        sprintf(msg, "%s\n%lu bytes\n%s", path, e->size,
                (e->attr & FS_ATTR_DIR) ? "Folder" : "File");
        ui_alert(msg);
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
    FolderModel *m;
    int i, j;
    UiMenu *vm;
    ui = ui_get();
    m = front_folder();
    for (i = 0; i < ui->nmenus; i++) {
        if (strcmp(ui->menus[i].title, "View") != 0) {
            continue;
        }
        vm = &ui->menus[i];
        for (j = 0; j < vm->nitems; j++) {
            if (vm->items[j].command == CMD_VIEW_ICON) {
                vm->items[j].disabled = 0;
            } else if (vm->items[j].command >= CMD_VIEW_NAME
                       && vm->items[j].command <= CMD_VIEW_DATE) {
                vm->items[j].disabled = (m == NULL);
            }
        }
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
    int k, shift, idx, i;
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
    if (k == GrKey_Delete || k == GrKey_BackSpace) {
        app_delete_sel();
        return;
    }
    m = front_folder();
    ui = ui_get();
    if (m) {
        idx = m->primary;
        if (idx < 0 && m->n > 0 && (k == GrKey_Left || k == GrKey_Right
            || k == GrKey_Up || k == GrKey_Down)) {
            idx = 0;
            fs_model_clear_sel(m);
            m->ents[0].selected = 1;
            m->primary = 0;
            m->anchor = 0;
            ui_mark_dirty();
            return;
        }
        if (m->view == 1) {
            if (k == GrKey_Left) {
                k = GrKey_Up;
            }
            if (k == GrKey_Right) {
                k = GrKey_Down;
            }
            if (k == GrKey_Up && idx > 0) {
                idx--;
            } else if (k == GrKey_Down && idx + 1 < m->n) {
                idx++;
            } else {
                return;
            }
            if (shift) {
                int a = m->anchor >= 0 ? m->anchor : idx;
                int b = idx, t, j;
                if (a > b) {
                    t = a; a = b; b = t;
                }
                for (j = 0; j < m->n; j++) {
                    m->ents[j].selected = (j >= a && j <= b);
                }
                m->primary = idx;
            } else {
                fs_model_clear_sel(m);
                m->ents[idx].selected = 1;
                m->primary = idx;
                m->anchor = idx;
            }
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
            if (!shift) {
                fs_model_clear_sel(m);
                m->anchor = nidx;
            }
            m->ents[nidx].selected = 1;
            m->primary = nidx;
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
        ui->desk[idx - 1].selected = 1;
        ui_mark_dirty();
    } else if (k == GrKey_Down && idx >= 0 && idx + 1 < ui->ndesk) {
        if (!shift) {
            for (i = 0; i < ui->ndesk; i++) {
                ui->desk[i].selected = 0;
            }
        }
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
        return;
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
    h = hooks();
    e = fs_copy(srcs, n, ui->drop_path, move, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert(move ? "Move was cancelled." : "Copy was cancelled.");
    } else if (e != 0) {
        ui_alert(fs_err_text(e));
    }
    ui->tracking = UI_TRACK_NONE;
    ui->drag_from = -2;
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
