#include "shell/desktop_model.h"
#include "shell/window.h"
#include <string.h>
#include "ui/finderui.h"
#include "fileui/fileui.h"
#include "res/resources.h"
#include "shell/app.h"
#include "shell/connections.h"
#include "shell/selection.h"
#include "shell/operation_ui.h"
#include "fs/fs.h"
#include "platform/plat.h"

static int g_drop_kind;
static int g_drop_index = -1;
static char g_drop_path[UI_PATH_N];

static FolderView *
drag_source_folder(const UiState *ui)
{
    const UiWindow *w;

    if (ui->drag_from < 0 || ui->drag_from >= UI_MAX_WINDOWS) return NULL;
    w = &ui->windows[ui->drag_from];
    return w->in_use && w->kind == UI_WK_FOLDER ? w->model : NULL;
}

static void
drag_drop_icon(UiState *ui, int idx)
{
    if (idx < 0 || idx >= ui->ndesk) {
        return;
    }
    ui_invalidate_icon_at(ui->desk[idx].x, ui->desk[idx].y, ui->desk[idx].label,
                          UI_SCREEN_W);
}

void
app_drag_update(int mx, int my)
{
    UiState *ui;
    int dhit, widx, prev_drop;
    UiWindow *w;
    FolderView *m, *source;
    const ConnectionProfile *profile;
    int cx, cy, cw, ch, hit;
    ui = ui_get();
    prev_drop = g_drop_index;
    ui->mouse_x = mx;
    ui->mouse_y = my;
    if (mx - ui->track_wx > 4 || ui->track_wx - mx > 4 || my - ui->track_wy > 4
        || ui->track_wy - my > 4) {
        ui->drag_moved = 1;
    }
    g_drop_kind = UI_DROP_NONE;
    g_drop_path[0] = '\0';
    g_drop_index = -1;
    ui->drop_desk = -1;
    if (!ui->drag_moved) {
        return;
    }
    source = drag_source_folder(ui);
    widx = ui_window_at(mx, my);
    dhit = widx < 0 ? app_desk_hit(mx, my) : -1;
    if (dhit >= 0) {
        if (app_desktop_item(dhit)->is_trash) {
            if (!source || !fs_folder_is_virtual(source->path)) {
                g_drop_kind = UI_DROP_TRASH;
                g_drop_index = dhit;
                ui->drop_desk = dhit;
            }
        } else if (app_desktop_item(dhit)->volume) {
            g_drop_kind = UI_DROP_VOLUME;
            g_drop_index = dhit;
            ui->drop_desk = dhit;
            strncpy(g_drop_path, app_desktop_item(dhit)->path, UI_PATH_N - 1);
        } else if (app_desktop_item(dhit)->is_folder) {
            g_drop_kind = UI_DROP_DESK_FOLDER;
            g_drop_index = dhit;
            ui->drop_desk = dhit;
            strncpy(g_drop_path, app_desktop_item(dhit)->path, UI_PATH_N - 1);
        } else if (app_desktop_item(dhit)->connection
                   && (!source || !fs_folder_is_virtual(source->path))) {
            profile = connection_profile_find(app_desktop_item(dhit)->connection);
            if (profile
                && !connection_path_make(g_drop_path, sizeof(g_drop_path), profile->id,
                                         profile->folder)) {
                g_drop_kind = UI_DROP_DESK_FOLDER;
                g_drop_index = dhit;
                ui->drop_desk = dhit;
            }
        }
        if (prev_drop != g_drop_index) {
            drag_drop_icon(ui, prev_drop);
            drag_drop_icon(ui, g_drop_index);
        }
        return;
    }
    if (widx >= 0 && ui->windows[widx].kind == UI_WK_FOLDER) {
        w = &ui->windows[widx];
        m = (FolderView *)w->model;
        if (m && fs_folder_is_virtual(m->path) && source
            && fs_folder_is_virtual(source->path)) {
            m = NULL;
        }
        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        if (m && m->view == 0 && ui_in_rect(mx, my, cx, cy, cw, ch)) {
            folder_state_layout_icons(m, cw);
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
                if (fs_join(p, sizeof(p), m->path, m->ents[hit].file->label) == 0
                    && (!fs_folder_is_virtual(m->path) || connection_path_id(p))) {
                    g_drop_kind = UI_DROP_FOLDER_ICON;
                    strncpy(g_drop_path, p, UI_PATH_N - 1);
                }
            } else if (ui_in_rect(mx, my, cx, cy, cw, ch)) {
                g_drop_kind = UI_DROP_FOLDER_WIN;
                strncpy(g_drop_path, m->path, UI_PATH_N - 1);
            }
        } else if (m && ui_in_rect(mx, my, cx, cy, cw, ch)) {
            g_drop_kind = UI_DROP_FOLDER_WIN;
            strncpy(g_drop_path, m->path, UI_PATH_N - 1);
        }
    }
    if (g_drop_kind == UI_DROP_NONE && my >= UI_MENUBAR_H && widx < 0) {
        g_drop_kind = UI_DROP_DESKTOP;
        if (fs_desktop_path(g_drop_path, UI_PATH_N) != 0) {
            g_drop_kind = UI_DROP_NONE;
            g_drop_path[0] = '\0';
        }
    }
    if (prev_drop != g_drop_index) {
        drag_drop_icon(ui, prev_drop);
        drag_drop_icon(ui, g_drop_index);
    }
}

/* True when dest is already the parent of every source. */
static int
drop_already_here(char *const *srcs, int n, const char *dest)
{
    char parent[FS_PATH_N];
    int i;

    if (dest == NULL || dest[0] == '\0' || n <= 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (fs_parent(srcs[i], parent, (int)sizeof(parent)) != 0
            || plat_pathcasecmp(parent, dest) != 0) {
            return 0;
        }
    }
    return 1;
}

static const UiIcon *
ghost_icon(const FolderView *m, const FolderItem *e)
{
    char path[FS_PATH_N];
    const char *full;

    if (e == NULL || e->file == NULL) {
        return NULL;
    }
    if (e->file->attr & FS_ATTR_TRACK) {
        return icon_track();
    }
    full = NULL;
    if (m != NULL && m->path != NULL
        && fs_join(path, (int)sizeof(path), m->path, e->file->label) == 0) {
        full = path;
    }
    return icon_for_name(e->file->attr & FS_ATTR_DIR, e->file->label, full);
}

/* One outline per selected folder icon, plus the caption under it.
 * Several icons move by the same amount as the pointer.
 * One icon stays centered on the pointer, with its name under that outline.
 * A list of several rows outlines each small icon and skips the name. */
int
app_drag_ghosts(int mx, int my, struct UiBox *out, int max)
{
    UiState *ui;
    UiWindow *w;
    FolderView *m;
    int dx, dy, n, i, total, win;
    int cx, cy, cw, ch;

    ui = ui_get();
    if (out == NULL || max < 1 || !ui->drag_moved || ui->drag_from < 0) {
        return 0;
    }
    win = ui->drag_from;
    if (win >= UI_MAX_WINDOWS) {
        return 0;
    }
    w = &ui->windows[win];
    if (!w->in_use || w->kind != UI_WK_FOLDER || w->model == NULL) {
        return 0;
    }
    m = (FolderView *)w->model;
    total = 0;
    for (i = 0; i < m->n; i++) {
        if (m->ents[i].selected) {
            total++;
        }
    }
    if (total < 1) {
        return 0;
    }
    if (total == 1) {
        for (i = 0; i < m->n; i++) {
            if (!m->ents[i].selected) {
                continue;
            }
            return ui_icon_ghost_boxes(out, max, mx - UI_ICON / 2, my - UI_ICON / 2,
                                       ghost_icon(m, &m->ents[i]), 0,
                                       m->ents[i].file != NULL ? m->ents[i].file->label
                                                               : NULL);
        }
        return 0;
    }
    dx = mx - ui->track_wx;
    dy = my - ui->track_wy;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (m->view == 0) {
        folder_state_layout_icons(m, cw);
    }
    n = 0;
    for (i = 0; i < m->n && n < max; i++) {
        if (!m->ents[i].selected) {
            continue;
        }
        if (m->view == 0) {
            n += ui_icon_ghost_boxes(
                out + n, max - n, cx + m->ents[i].x - w->scroll_x + dx,
                cy + m->ents[i].y - w->scroll_y + dy, ghost_icon(m, &m->ents[i]), 0,
                m->ents[i].file != NULL ? m->ents[i].file->label : NULL);
        } else {
            n += ui_icon_ghost_boxes(out + n, max - n, cx + 2 + dx,
                                     cy + UI_LIST_HEADER_H + i * UI_LIST_ROW_H
                                         - w->scroll_y + dy,
                                     ghost_icon(m, &m->ents[i]), 1, NULL);
        }
    }
    return n;
}

void
app_drag_drop(int mx, int my, int ctrl)
{
    UiState *ui;
    FolderView *source;
    char *srcs[APP_SEL_MAX];
    unsigned long connection;
    int n, e, move, di;
    FsHooks h;
    ui = ui_get();
    app_drag_update(mx, my);
    app_folder_click_release(ui->drag_moved);
    di = g_drop_index;
    g_drop_index = -1;
    ui->drop_desk = -1;
    drag_drop_icon(ui, di);
    if (!ui->drag_moved || g_drop_kind == UI_DROP_NONE) {
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        return;
    }
    if (ui->drag_from == -1 && g_drop_kind == UI_DROP_TRASH) {
        connection = app_connection_eject_target();
        if (connection) {
            ui->tracking = UI_TRACK_NONE;
            ui->drag_from = -2;
            app_connection_eject(connection);
            return;
        }
    }
    source = drag_source_folder(ui);
    if (source && fs_folder_is_virtual(source->path)) {
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        if (g_drop_path[0] != '\0'
            && plat_pathcasecmp(source->path, g_drop_path) == 0) {
            return;
        }
        app_connection_download(source, g_drop_path);
        return;
    }
    n = app_selection_collect(srcs, APP_SEL_MAX);
    ui->tracking = UI_TRACK_NONE;
    if (n <= 0) {
        ui->drag_from = -2;
        if (n < 0) {
            ui_error(fs_err_text(-n));
        }
        return;
    }
    if (app_selection_has_track()) {
        plat_beep();
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        return;
    }
    /* A drop into the folder that already holds every source does nothing.
     * That covers the same file window, its folder icon, and the desktop. */
    if (drop_already_here(srcs, n, g_drop_path)) {
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        return;
    }
    if (g_drop_kind == UI_DROP_TRASH) {
        ui->tracking = UI_TRACK_NONE;
        app_trash_sel();
        return;
    }
    if (g_drop_path[0] == '\0') {
        ui->tracking = UI_TRACK_NONE;
        return;
    }
    if (connection_path_id(g_drop_path)) {
        ui->drag_from = -2;
        app_connection_upload(g_drop_path, srcs, n);
        return;
    }
    move = 0;
    if (!ctrl && n > 0) {
        move = (fs_volume_of(srcs[0]) == fs_volume_of(g_drop_path));
    }
    /* Dragging an entry out of its zip copies it. Move To and Cut still move. */
    if (move && fs_zip_drag_leaves(srcs, n, g_drop_path)) {
        move = 0;
    }
    /* Progress opens after the ghost is gone. Leave tracking clear. */
    ui->tracking = UI_TRACK_NONE;
    ui->drag_from = -2;
    h = app_operation_hooks();
    h.rename_names = app_operation_rename_names;
    e = fs_copy(srcs, n, g_drop_path, move, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert(move ? "Move was cancelled." : "Copy was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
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
}

/* Icons the desktop box touches. The rectangle matches a click:
 * the bitmap and the caption under it. */
static void
desk_marquee_select(UiState *ui, int mx, int my)
{
    int i, x0, y0, x1, y1, t, bx, by, bw, bh, first;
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
        ui_icon_bounds(ui->desk[i].x, ui->desk[i].y, ui->desk[i].label, UI_SCREEN_W,
                       &bx, &by, &bw, &bh);
        if (bx < x1 && bx + bw > x0 && by < y1 && by + bh > y0) {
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
            ui_invalidate_icon_at(ui->desk[i].x, ui->desk[i].y, ui->desk[i].label,
                                  UI_SCREEN_W);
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
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y0 > y1) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    folder_state_layout_icons(m, cw);
    {
        int first, bx, by, bw, bh;
        const char *label;

        first = -1;
        for (i = 0; i < m->n; i++) {
            ix = cx + m->ents[i].x - w->scroll_x;
            iy = cy + m->ents[i].y - w->scroll_y;
            label = NULL;
            if (m->ents[i].file != NULL) {
                label = m->ents[i].file->label;
            }
            ui_icon_bounds(ix, iy, label, 0, &bx, &by, &bw, &bh);
            if (bx < x1 && bx + bw > x0 && by < y1 && by + bh > y0) {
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
