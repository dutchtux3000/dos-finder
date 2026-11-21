#include "app/desktop_model.h"
#include "app/window.h"
#include <string.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "app/selection.h"
#include "app/operation_ui.h"
#include "platform/plat.h"

static int g_drop_kind;
static int g_drop_index = -1;
static char g_drop_path[UI_PATH_N];

/* Last rubber-band rects. They are not window state, so the next
 * paint has to be told to erase them. */
static int g_drag_box;
static int g_drag_box_x, g_drag_box_y;
static int g_marq_on;
static int g_marq_x, g_marq_y, g_marq_w, g_marq_h;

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
    prev_drop = g_drop_index;
    ui->mouse_x = mx;
    ui->mouse_y = my;
    if (mx - ui->track_wx > 4 || ui->track_wx - mx > 4
        || my - ui->track_wy > 4 || ui->track_wy - my > 4) {
        ui->drag_moved = 1;
    }
    g_drop_kind = UI_DROP_NONE;
    g_drop_path[0] = '\0';
    g_drop_index = -1;
    ui->drop_desk = -1;
    if (!ui->drag_moved) {
        return;
    }
    dhit = app_desk_hit(mx, my);
    if (dhit >= 0) {
        if (app_desktop_item(dhit)->is_trash) {
            g_drop_kind = UI_DROP_TRASH;
            g_drop_index = dhit;
            ui->drop_desk = dhit;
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
        }
        drag_box_move(mx - 16, my - 16);
        if (prev_drop != g_drop_index) {
            drag_drop_icon(ui, prev_drop);
            drag_drop_icon(ui, g_drop_index);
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
                g_drop_kind = UI_DROP_FOLDER_ICON;
                strncpy(g_drop_path, p, UI_PATH_N - 1);
            } else if (ui_in_rect(mx, my, cx, cy, cw, ch)) {
                g_drop_kind = UI_DROP_FOLDER_WIN;
                strncpy(g_drop_path, m->path, UI_PATH_N - 1);
            }
        } else if (m && ui_in_rect(mx, my, cx, cy, cw, ch)) {
            g_drop_kind = UI_DROP_FOLDER_WIN;
            strncpy(g_drop_path, m->path, UI_PATH_N - 1);
        }
    }
    if (g_drop_kind == UI_DROP_NONE && my >= UI_MENUBAR_H
        && ui_window_at(mx, my) < 0) {
        g_drop_kind = UI_DROP_DESKTOP;
        if (fs_desktop_path(g_drop_path, UI_PATH_N) != 0) {
            g_drop_kind = UI_DROP_NONE;
            g_drop_path[0] = '\0';
        }
    }
    drag_box_move(mx - 16, my - 16);
    if (prev_drop != g_drop_index) {
        drag_drop_icon(ui, prev_drop);
        drag_drop_icon(ui, g_drop_index);
    }
}

void
app_drag_drop(int mx, int my, int ctrl)
{
    UiState *ui;
    char *srcs[APP_SEL_MAX];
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
    di = g_drop_index;
    g_drop_index = -1;
    ui->drop_desk = -1;
    drag_drop_icon(ui, di);
    if (!ui->drag_moved || g_drop_kind == UI_DROP_NONE) {
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        return;
    }
    n = app_selection_take(srcs, APP_SEL_MAX);
    if (n <= 0) {
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        return;
    }
    if (app_selection_has_track()) {
        plat_beep();
        ui->tracking = UI_TRACK_NONE;
        ui->drag_from = -2;
        return;
    }
    if (g_drop_kind == UI_DROP_DESKTOP) {
        char parent[FS_PATH_N];
        int i, all_here;
        all_here = 1;
        for (i = 0; i < n; i++) {
            if (fs_parent(srcs[i], parent, (int)sizeof(parent)) != 0
                || plat_pathcasecmp(parent, g_drop_path) != 0) {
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
    if (g_drop_kind == UI_DROP_TRASH) {
        ui->tracking = UI_TRACK_NONE;
        app_trash_sel();
        return;
    }
    if (g_drop_path[0] == '\0') {
        ui->tracking = UI_TRACK_NONE;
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
    /* Drop outline would paint over the progress window once it opens. */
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
