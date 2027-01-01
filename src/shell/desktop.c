#include "shell/desktop_model.h"
#include "shell/connections.h"
#include "fileui/fileui.h"
#include "res/resources.h"
#include <string.h>
#include "ui/damage.h"
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/prefs.h"
#include "fs/fs.h"
#include "platform/plat.h"

static int g_desktop_sort, g_desktop_descending;

static void
add_icon(int x, int y, const UiIcon *ic, const char *label, int vol, int folder,
         int trash, const char *path, int attr)
{
    UiState *ui;
    UiDeskIcon *d;
    ui = ui_get();
    if (ui->ndesk >= UI_MAX_DESK_ICONS) {
        return;
    }
    d = &ui->desk[ui->ndesk++];
    memset(d, 0, sizeof(*d));
    memset(app_desktop_data(d), 0, sizeof(AppDesktopItem));
    d->x = x;
    d->y = y;
    d->icon = ic;
    strncpy(d->label, label, sizeof(d->label) - 1);
    app_desktop_data(d)->volume = vol;
    app_desktop_data(d)->is_folder = folder;
    app_desktop_data(d)->is_trash = trash;
    if (path) {
        strncpy(app_desktop_data(d)->path, path, UI_PATH_N - 1);
    }
    d->dithered = (attr & FS_ATTR_HIDDEN) != 0;
    if (attr & FS_ATTR_RDONLY) {
        d->badge.draw = ui_draw_icon_lock;
        d->badge.w = ui_icon_lock_w();
        d->badge.h = ui_icon_lock_h();
    }
}

static void
fmt_vol_caption(const Volume *v, char *out, int n)
{
    int i;

    if (out == NULL || n < 3 || v == NULL) {
        return;
    }
    out[0] = (char)v->letter;
    out[1] = ':';
    if (v->label[0] == '\0' || n < 7) {
        out[2] = '\0';
        return;
    }
    out[2] = ' ';
    out[3] = '(';
    i = 0;
    while (v->label[i] != '\0' && 4 + i + 2 < n) {
        out[4 + i] = v->label[i];
        i++;
    }
    out[4 + i] = ')';
    out[5 + i] = '\0';
}

static const UiIcon *
vol_icon(const Volume *v)
{
    if (v != NULL && v->drive == PLAT_DRIVE_FLOPPY) {
        return icon_floppy();
    }
    if (v != NULL && v->drive == PLAT_DRIVE_CDROM) {
        return icon_cdrom();
    }
    return icon_disk();
}

static const UiIcon *
ent_icon(const FolderEntry *e, const char *path)
{
    return icon_for_name(e->attr & FS_ATTR_DIR, e->label, path);
}

static int
desk_ent_cmp(const FolderEntry *a, const FolderEntry *b)
{
    FolderRecord first = {a->label, a->size, a->mtime, a->attr};
    FolderRecord second = {b->label, b->size, b->mtime, b->attr};

    return folder_record_compare(&first, &second, g_desktop_sort, g_desktop_descending);
}

int
desktop_sort_column(void)
{
    return g_desktop_sort;
}

void
desktop_choose_sort(int sort)
{
    g_desktop_descending = g_desktop_sort == sort && !g_desktop_descending;
    g_desktop_sort = sort;
    desktop_rebuild();
}

static void
sort_desk_ents(FolderEntry *ents, int n)
{
    int i, j;
    FolderEntry tmp;
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            if (desk_ent_cmp(&ents[j], &ents[i]) < 0) {
                tmp = ents[i];
                ents[i] = ents[j];
                ents[j] = tmp;
            }
        }
    }
}

void
desktop_rebuild(void)
{
    UiState *ui;
    const Volume *v;
    static char sel_paths[UI_MAX_DESK_ICONS][UI_PATH_N];
    static unsigned long sel_connections[UI_MAX_DESK_ICONS];
    static FolderEntry files[UI_MAX_DESK_ICONS];
    int nsel, trash_sel, i, nf, slots, vkeep, fkeep;
    int desk_locked, attr;
    int x_right, y_start, trash_y, cell, col_w, col, x, y, limit_y;
    char desk[FS_PATH_N], path[FS_PATH_N], trash[FS_PATH_N], label[32];
    const UiIcon *tic;
    int nvol, nconn, nselconn;
    const ConnectionProfile *connection;

    ui = ui_get();
    nsel = 0;
    nselconn = 0;
    trash_sel = 0;
    for (i = 0; i < ui->ndesk && nsel < UI_MAX_DESK_ICONS; i++) {
        if (!ui->desk[i].selected) {
            continue;
        }
        if (app_desktop_item(i)->is_trash) {
            trash_sel = 1;
        } else if (app_desktop_item(i)->connection) {
            sel_connections[nselconn++] = app_desktop_item(i)->connection;
        } else if (app_desktop_item(i)->path[0]) {
            strncpy(sel_paths[nsel], app_desktop_item(i)->path, UI_PATH_N - 1);
            sel_paths[nsel][UI_PATH_N - 1] = '\0';
            nsel++;
        }
    }

    fs_ensure_desktop();
    ui->ndesk = 0;

    nvol = fs_volume_count();
    nconn = app_connections_active_count();
    nf = 0;
    desk[0] = '\0';
    desk_locked = 0;
    if (fs_desktop_path(desk, (int)sizeof(desk)) == 0) {
        fs_list_desktop(desk, files, UI_MAX_DESK_ICONS, &nf, prefs_show_hidden());
        sort_desk_ents(files, nf);
        desk_locked = app_path_is_locked(desk);
    }

    slots = UI_MAX_DESK_ICONS - 1;
    vkeep = nvol;
    fkeep = nf;
    if (vkeep + fkeep > slots) {
        fkeep = slots - vkeep;
        if (fkeep < 0) {
            fkeep = 0;
            vkeep = slots;
        }
    }

    x_right = UI_SCREEN_W - UI_DESK_RIGHT - UI_ICON;
    y_start = UI_MENUBAR_H + 8;
    trash_y = UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4;
    cell = UI_ICON + UI_ICON_LABEL_H + UI_DESK_GAP;
    col_w = UI_ICON_GRID_W;
    col = 0;
    x = x_right;
    y = y_start;

    if (nconn > slots - vkeep) {
        nconn = slots - vkeep;
    }
    if (fkeep > slots - vkeep - nconn) {
        fkeep = slots - vkeep - nconn;
    }
    for (i = 0; i < vkeep + nconn; i++) {
        v = i < vkeep ? fs_volume_at(i) : NULL;
        connection = i >= vkeep ? app_connection_at(i - vkeep) : NULL;
        if (v == NULL && connection == NULL) {
            continue;
        }
        limit_y = (col == 0) ? trash_y : (UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4);
        if (y + UI_ICON + UI_ICON_LABEL_H > limit_y && y != y_start) {
            col++;
            x = x_right - col * col_w;
            if (x < 8) {
                x = 8;
            }
            y = y_start;
        }
        if (connection != NULL) {
            add_icon(x, y, icon_ftp(), connection->name, 0, 0, 0, NULL, 0);
            app_desktop_item(ui->ndesk - 1)->connection = connection->id;
        } else {
            fmt_vol_caption(v, label, (int)sizeof(label));
            path[0] = (char)v->letter;
            path[1] = ':';
            path[2] = '/';
            path[3] = '\0';
            add_icon(x, y, vol_icon(v), label, v->letter, 1, 0, path, 0);
        }
        y += cell;
    }
    for (i = 0; i < fkeep; i++) {
        limit_y = (col == 0) ? trash_y : (UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4);
        if (y + UI_ICON + UI_ICON_LABEL_H > limit_y && y != y_start) {
            col++;
            x = x_right - col * col_w;
            if (x < 8) {
                x = 8;
            }
            y = y_start;
        }
        if (fs_join(path, (int)sizeof(path), desk, files[i].label) != 0) {
            continue;
        }
        attr = files[i].attr;
        if (desk_locked) {
            attr &= ~FS_ATTR_RDONLY;
        }
        add_icon(x, y, ent_icon(&files[i], path), files[i].label, 0,
                 (files[i].attr & FS_ATTR_DIR) ? 1 : 0, 0, path, attr);
        y += cell;
    }

    trash[0] = '\0';
    fs_trash_path(trash, (int)sizeof(trash));
    tic = icon_trash();
    if (fs_trash_count() > 0) {
        tic = icon_trash_full();
    }
    add_icon(x_right, trash_y, tic, "Trash", 0, 0, 1, trash[0] != '\0' ? trash : NULL,
             0);

    for (i = 0; i < ui->ndesk; i++) {
        if (app_desktop_item(i)->is_trash) {
            ui->desk[i].selected = trash_sel;
        } else {
            int s;
            ui->desk[i].selected = 0;
            for (s = 0; s < nselconn && app_desktop_item(i)->connection; s++) {
                if (app_desktop_item(i)->connection == sel_connections[s]) {
                    ui->desk[i].selected = 1;
                    break;
                }
            }
            for (s = 0; s < nsel && app_desktop_item(i)->path[0]; s++) {
                if (plat_pathcasecmp(app_desktop_item(i)->path, sel_paths[s]) == 0) {
                    ui->desk[i].selected = 1;
                    break;
                }
            }
        }
    }
    ui->desk_anchor = -1;
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected) {
            ui->desk_anchor = i;
            break;
        }
    }
    ui_mark_dirty();
}

/* Report whether the window covers an icon, and where a move to the
 * left would clear the icons in its vertical span. */
static int
desktop_icon_overlap(const UiState *ui, const UiWindow *w, int *right)
{
    const UiDeskIcon *icon;
    UiBox boxes[2];
    int i, j, shadow_w, shadow_h, overlap;

    shadow_w = w->w + UI_SHADOW;
    shadow_h = w->h + UI_SHADOW;
    *right = w->x + shadow_w;
    overlap = 0;
    for (i = 0; i < ui->ndesk; i++) {
        icon = &ui->desk[i];
        boxes[0].x = icon->x;
        boxes[0].y = icon->y;
        boxes[0].w = boxes[0].h = UI_ICON;
        ui_screen_label_box(icon->x + UI_ICON / 2,
                            icon->y + UI_ICON + UI_ICON_LABEL_GAP, icon->label,
                            UI_SCREEN_W, &boxes[1]);
        for (j = 0; j < 2; j++) {
            if (boxes[j].y >= w->y + shadow_h || boxes[j].y + boxes[j].h <= w->y) {
                continue;
            }
            if (boxes[j].x < *right) {
                *right = boxes[j].x;
            }
            if (ui_damage_overlap(w->x, w->y, shadow_w, shadow_h, boxes[j].x,
                                  boxes[j].y, boxes[j].w, boxes[j].h)) {
                overlap = 1;
            }
        }
    }
    return overlap;
}

static void
uncover_desktop_icons(const UiState *ui, UiWindow *w)
{
    int right, x, width;

    if (!desktop_icon_overlap(ui, w, &right)) {
        return;
    }
    if (w->zoomed && w->has_zoom) {
        ui_window_zoom_toggle(w);
        if (!desktop_icon_overlap(ui, w, &right)) {
            return;
        }
    }
    width = w->w;
    if (w->has_grow && width > right - UI_SHADOW) {
        width = right - UI_SHADOW;
        if (width < w->min_w) {
            width = w->min_w;
        }
    }
    x = right - width - UI_SHADOW;
    ui_window_set_frame(w, x > 0 ? x : 0, w->y, width, w->h);
}

void
app_focus_desktop(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    if (ui->dialog_open || ui->modal.open || ui->progress_open) {
        return;
    }
    ui_dismiss_popups();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use) {
            uncover_desktop_icons(ui, &ui->windows[i]);
        }
    }
    ui_focus_desktop();
}

void
desktop_init(void)
{
    desktop_rebuild();
}
