#include <string.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "fs/fs.h"
#include "platform/plat.h"

static void
add_icon(int x, int y, const UiIcon *ic, const char *label,
         int vol, int folder, int trash, const char *path, int readonly)
{
    UiState *ui;
    UiDeskIcon *d;
    ui = ui_get();
    if (ui->ndesk >= UI_MAX_DESK_ICONS) {
        return;
    }
    d = &ui->desk[ui->ndesk++];
    memset(d, 0, sizeof(*d));
    d->x = x;
    d->y = y;
    d->icon = ic;
    strncpy(d->label, label, sizeof(d->label) - 1);
    d->volume = vol;
    d->is_folder = folder;
    d->is_trash = trash;
    if (path) {
        strncpy(d->path, path, UI_PATH_N - 1);
    }
    d->readonly = readonly;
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
ent_icon(const FolderEntry *e)
{
    return icon_for_name(e->attr & FS_ATTR_DIR, e->label);
}

static int
desk_ent_cmp(const FolderEntry *a, const FolderEntry *b)
{
    int da, db;
    da = (a->attr & FS_ATTR_DIR) ? 0 : 1;
    db = (b->attr & FS_ATTR_DIR) ? 0 : 1;
    if (da != db) {
        return da - db;
    }
    return plat_pathcasecmp(a->label, b->label);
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
    static FolderEntry files[UI_MAX_DESK_ICONS];
    int nsel, trash_sel, i, nf, slots, vkeep, fkeep;
    int desk_locked, ro;
    int x_right, y_start, trash_y, cell, col_w, col, x, y, limit_y;
    char desk[FS_PATH_N], path[FS_PATH_N], label[32];
    int nvol;

    ui = ui_get();
    nsel = 0;
    trash_sel = 0;
    for (i = 0; i < ui->ndesk && nsel < UI_MAX_DESK_ICONS; i++) {
        if (!ui->desk[i].selected) {
            continue;
        }
        if (ui->desk[i].is_trash) {
            trash_sel = 1;
        } else if (ui->desk[i].path[0]) {
            strncpy(sel_paths[nsel], ui->desk[i].path, UI_PATH_N - 1);
            sel_paths[nsel][UI_PATH_N - 1] = '\0';
            nsel++;
        }
    }

    fs_ensure_desktop();
    ui->ndesk = 0;

    nvol = fs_volume_count();
    nf = 0;
    desk[0] = '\0';
    desk_locked = 0;
    if (fs_desktop_path(desk, (int)sizeof(desk)) == 0) {
        fs_list_dir(desk, files, UI_MAX_DESK_ICONS, &nf);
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

    for (i = 0; i < vkeep; i++) {
        v = fs_volume_at(i);
        if (v == NULL) {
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
        fmt_vol_caption(v, label, (int)sizeof(label));
        path[0] = (char)v->letter;
        path[1] = ':';
        path[2] = '/';
        path[3] = '\0';
        add_icon(x, y, vol_icon(v), label, v->letter, 1, 0, path, 0);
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
        ro = 0;
        if (!desk_locked && (files[i].attr & FS_ATTR_RDONLY) != 0) {
            ro = 1;
        }
        add_icon(x, y, ent_icon(&files[i]), files[i].label, 0,
                 (files[i].attr & FS_ATTR_DIR) ? 1 : 0, 0, path, ro);
        y += cell;
    }

    add_icon(x_right, trash_y, icon_trash(), "Trash", 0, 0, 1, NULL, 0);

    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].is_trash) {
            ui->desk[i].selected = trash_sel;
        } else {
            int s;
            ui->desk[i].selected = 0;
            for (s = 0; s < nsel; s++) {
                if (plat_pathcasecmp(ui->desk[i].path, sel_paths[s]) == 0) {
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

void
desktop_init(void)
{
    desktop_rebuild();
}
