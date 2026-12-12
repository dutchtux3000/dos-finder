#include "shell/menus.h"
#include "shell/desktop_model.h"
#include "shell/window.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/selection.h"
#include "platform/plat.h"
#include "apps/editor/editor.h"

static int desk_has_file_sel(void);

#define TYPE_SELECT_TIMEOUT_MS 1000UL

static char g_type_prefix[FS_NAME_N];
static size_t g_type_len;
static unsigned long g_type_time;
static int g_type_window;

static int
type_select_key(const GrEvent *ev)
{
    return !(ev->kbstat & (GRKBS_CTRL | GRKBS_ALT))
           && (ev->p2 == GRKEY_KEYCODE || ev->p2 <= 1) && ev->p1 >= 0x20
           && ev->p1 <= 0xff && ev->p1 != 0x7f;
}

void
app_selection_observe_event(const GrEvent *ev)
{
    /* Also see the keys consumed by menus, Help, and window switching. */
    if ((ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED)
        || (ev->type == GREV_KEY && !type_select_key(ev))) {
        g_type_len = 0;
    }
}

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

FolderView *
app_selection_front_folder(void)
{
    UiState *ui;
    ui = ui_get();
    /* active_win == -1 is the desktop. Do not replace it with top z-order. */
    return folder_at(ui->active_win);
}

int
app_selection_has_track(void)
{
    UiState *ui;
    FolderView *m;
    int i;

    ui = ui_get();
    m = NULL;
    /* Desktop drags are files. A folder drag still names its window
     * after the outline tracking flag is cleared. */
    if (ui->drag_from == -1) {
        return 0;
    }
    if (ui->drag_from >= 0) {
        m = folder_at(ui->drag_from);
    } else {
        m = app_selection_front_folder();
    }
    if (m == NULL) {
        return 0;
    }
    for (i = 0; i < m->n; i++) {
        if (m->ents[i].selected && m->ents[i].file != NULL
            && (m->ents[i].file->attr & FS_ATTR_TRACK)) {
            return 1;
        }
    }
    return 0;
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
        ui_invalidate_icon_at(ui->desk[i].x, ui->desk[i].y, ui->desk[i].label,
                              UI_SCREEN_W);
    }
}

int
app_desk_hit(int mx, int my)
{
    UiState *ui;
    int i, x, y, w, h;
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        ui_icon_bounds(ui->desk[i].x, ui->desk[i].y, ui->desk[i].label, UI_SCREEN_W, &x,
                       &y, &w, &h);
        if (ui_in_rect(mx, my, x, y, w, h)) {
            return i;
        }
    }
    return -1;
}

/* One block of FS_PATH_N rows. Grown to the selection, not reserved
 * for every folder entry up front. */
static char *g_sel_paths;
static int g_sel_cap;

static char *
sel_path(int i)
{
    return g_sel_paths + (size_t)i * FS_PATH_N;
}

static int
sel_reserve(int need)
{
    char *block;

    if (need <= g_sel_cap) {
        return 0;
    }
    block = (char *)realloc(g_sel_paths, (size_t)need * FS_PATH_N);
    if (block == NULL) {
        return -1;
    }
    g_sel_paths = block;
    g_sel_cap = need;
    return 0;
}

static void
sel_source(FolderView **out)
{
    UiState *ui;

    ui = ui_get();
    if (ui->tracking == UI_TRACK_DRAG_ICON && ui->drag_from >= 0) {
        *out = folder_at(ui->drag_from);
    } else if (ui->tracking == UI_TRACK_DRAG_ICON && ui->drag_from == -1) {
        *out = NULL;
    } else if (desk_has_file_sel()) {
        *out = NULL;
    } else {
        *out = app_selection_front_folder();
    }
}

static int
desk_file_selected(int i)
{
    UiState *ui;

    ui = ui_get();
    return ui->desk[i].selected && app_desktop_item(i)->path[0]
           && !app_desktop_item(i)->is_trash && !app_desktop_item(i)->volume;
}

int
app_selection_collect(char **buf, int max)
{
    FolderView *m;
    UiState *ui;
    int n, i, limit;

    if (buf == NULL || max <= 0) {
        return 0;
    }
    ui = ui_get();
    sel_source(&m);
    limit = max;
    if (limit > APP_SEL_MAX) {
        limit = APP_SEL_MAX;
    }
    n = 0;
    if (m) {
        for (i = 0; i < m->n && n < limit; i++) {
            if (m->ents[i].selected) {
                n++;
            }
        }
    } else {
        for (i = 0; i < ui->ndesk && n < limit; i++) {
            if (desk_file_selected(i)) {
                n++;
            }
        }
    }
    if (n <= 0) {
        return 0;
    }
    if (sel_reserve(n) != 0) {
        return -ENOMEM;
    }
    n = 0;
    if (m) {
        for (i = 0; i < m->n && n < limit; i++) {
            if (m->ents[i].selected) {
                if (fs_join(sel_path(n), FS_PATH_N, m->path, m->ents[i].file->label)
                    != 0) {
                    return -ENAMETOOLONG;
                }
                buf[n] = sel_path(n);
                n++;
            }
        }
        return n;
    }
    for (i = 0; i < ui->ndesk && n < limit; i++) {
        if (desk_file_selected(i)) {
            strncpy(sel_path(n), app_desktop_item(i)->path, FS_PATH_N - 1);
            sel_path(n)[FS_PATH_N - 1] = '\0';
            buf[n] = sel_path(n);
            n++;
        }
    }
    return n;
}

int
app_selection_take(char **paths, int max)
{
    int n;

    n = app_selection_collect(paths, max);
    if (n < 0) {
        ui_error(fs_err_text(-n));
    }
    return n;
}

int
app_selection_has_volumes(void)
{
    UiState *ui;
    int i;
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected && app_desktop_item(i)->volume) {
            return 1;
        }
    }
    return 0;
}

int
app_selection_cdrom(void)
{
    UiState *ui;
    const Volume *v;
    int i, count, letter;

    if (!app_selection_desktop_front()) {
        return 0;
    }
    ui = ui_get();
    count = letter = 0;
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected) {
            count++;
            letter = app_desktop_item(i)->volume;
        }
    }
    if (count != 1 || !letter) return 0;
    v = fs_volume_letter(letter);
    return v != NULL && v->drive == PLAT_DRIVE_CDROM ? letter : 0;
}

static int
desk_has_file_sel(void)
{
    UiState *ui;
    int i;
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected && app_desktop_item(i)->path[0]
            && !app_desktop_item(i)->is_trash && !app_desktop_item(i)->volume) {
            return 1;
        }
    }
    return 0;
}

void
app_selection_select_desktop_path(const char *path)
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
        if (plat_pathcasecmp(app_desktop_item(i)->path, path) == 0) {
            ui->desk[i].selected = 1;
            break;
        }
    }
    app_deselect_folders();
    ui_mark_dirty();
}

int
app_selection_desktop_front(void)
{
    UiState *ui;
    ui = ui_get();
    return ui->active_win < 0;
}

/* Copyable files and folders in the front folder, or on the desktop.
 * *volumes is 1 when a disk icon is selected. */
int
app_selection_copyable(int *volumes)
{
    FolderView *m;
    UiState *ui;
    int i, n;

    if (volumes) {
        *volumes = 0;
    }
    n = 0;
    m = app_selection_front_folder();
    if (m) {
        for (i = 0; i < m->n; i++) {
            if (m->ents[i].selected) {
                n++;
            }
        }
        return n;
    }
    if (!app_selection_desktop_front()) {
        return 0;
    }
    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        if (!ui->desk[i].selected) {
            continue;
        }
        if (app_desktop_item(i)->volume) {
            if (volumes) {
                *volumes = 1;
            }
            continue;
        }
        if (app_desktop_item(i)->is_trash || app_desktop_item(i)->path[0] == '\0') {
            continue;
        }
        n++;
    }
    return n;
}

/* A selected host file whose name ends .ZIP. A folder of that name,
 * and a .ZIP entry inside an open archive, do not count. */
int
app_selection_has_zip(void)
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
        m = app_selection_front_folder();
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
        if (!ui->desk[i].selected || app_desktop_item(i)->is_folder
            || app_desktop_item(i)->volume || app_desktop_item(i)->is_trash
            || app_desktop_item(i)->path[0] == '\0') {
            continue;
        }
        if (fs_is_zip_name(app_desktop_item(i)->path)) {
            return 1;
        }
    }
    return 0;
}

void
app_select_all(void)
{
    FolderView *m;
    UiState *ui;
    int i;
    if (editor_menu_command(CMD_SELECT_ALL)) return;
    m = app_selection_front_folder();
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
    if (editor_menu_command(CMD_CLEAR)) return;
    m = app_selection_front_folder();
    if (m) {
        folder_state_clear_sel(m);
        ui_mark_dirty();
        return;
    }
    ui = ui_get();
    if (ui->active_win != -1) return;
    for (i = 0; i < ui->ndesk; i++) {
        ui->desk[i].selected = 0;
    }
    ui->desk_anchor = -1;
    ui_mark_dirty();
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
    return k == GrKey_Left || k == GrKey_Right || k == GrKey_Up || k == GrKey_Down
           || k == GrKey_PageUp || k == GrKey_PageDown || k == GrKey_Home
           || k == GrKey_End;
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
type_select_match(const GrEvent *ev, const UiState *ui, const FolderView *m)
{
    unsigned long now;
    const char *label;
    int i, count;

    now = (unsigned long)ev->time;
    if (g_type_window != ui->active_win
        || now - g_type_time >= TYPE_SELECT_TIMEOUT_MS) {
        g_type_len = 0;
    }
    g_type_window = ui->active_win;
    g_type_time = now;
    if (g_type_len == sizeof(g_type_prefix) - 1) {
        return -1;
    }
    g_type_prefix[g_type_len++] = (char)ev->p1;
    g_type_prefix[g_type_len] = '\0';
    count = m ? m->n : ui->ndesk;
    for (i = 0; i < count; i++) {
        label = m ? m->ents[i].file->label : ui->desk[i].label;
        if (strncasecmp(label, g_type_prefix, g_type_len) == 0) {
            return i;
        }
    }
    return -1;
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
    int typed;

    k = (int)ev->p1;
    shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    m = app_selection_front_folder();
    ui = ui_get();
    if (m == NULL && ui->active_win != -1) {
        g_type_len = 0;
        return;
    }
    typed = type_select_key(ev);
    if (typed) {
        if (ui->menu_open >= 0 || ui->dialog_open || ui->modal.open || ui->progress_open
            || ui->tracking != UI_TRACK_NONE
            || (m && !ui_window_input_allowed(ui->active_win))) {
            g_type_len = 0;
            return;
        }
        idx = type_select_match(ev, ui, m);
        if (idx < 0) {
            return;
        }
        if (m == NULL) {
            app_deselect_folders();
            app_deselect_desktop();
            ui->desk[idx].selected = 1;
            ui->desk_anchor = idx;
            ui_invalidate_icon_at(ui->desk[idx].x, ui->desk[idx].y, ui->desk[idx].label,
                                  UI_SCREEN_W);
            return;
        }
    } else {
        g_type_len = 0;
        idx = -1;
    }
    if (k == GrKey_Escape || k == 27) {
        app_clear_sel();
        return;
    }
    if (k == GrKey_Return) {
        app_open_selection();
        return;
    }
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
        if (typed) {
            folder_select(m, idx, 0, 0);
            reveal_folder(m);
            folder_key_damage(m, was, sx, sy);
            return;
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
        if (k == GrKey_Home || k == GrKey_End || k == GrKey_PageUp
            || k == GrKey_PageDown) {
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
    if (idx < 0 && ui->ndesk > 0
        && (k == GrKey_Up || k == GrKey_Down || k == GrKey_Left || k == GrKey_Right)) {
        app_deselect_folders();
        ui->desk[0].selected = 1;
        ui_invalidate_icon_at(ui->desk[0].x, ui->desk[0].y, ui->desk[0].label,
                              UI_SCREEN_W);
        return;
    }
    if (k == GrKey_Up && idx > 0) {
        if (!shift) {
            for (i = 0; i < ui->ndesk; i++) {
                if (ui->desk[i].selected) {
                    ui->desk[i].selected = 0;
                    ui_invalidate_icon_at(ui->desk[i].x, ui->desk[i].y,
                                          ui->desk[i].label, UI_SCREEN_W);
                }
            }
        }
        app_deselect_folders();
        ui->desk[idx - 1].selected = 1;
        ui_invalidate_icon_at(ui->desk[idx - 1].x, ui->desk[idx - 1].y,
                              ui->desk[idx - 1].label, UI_SCREEN_W);
    } else if (k == GrKey_Down && idx >= 0 && idx + 1 < ui->ndesk) {
        if (!shift) {
            for (i = 0; i < ui->ndesk; i++) {
                if (ui->desk[i].selected) {
                    ui->desk[i].selected = 0;
                    ui_invalidate_icon_at(ui->desk[i].x, ui->desk[i].y,
                                          ui->desk[i].label, UI_SCREEN_W);
                }
            }
        }
        app_deselect_folders();
        ui->desk[idx + 1].selected = 1;
        ui_invalidate_icon_at(ui->desk[idx + 1].x, ui->desk[idx + 1].y,
                              ui->desk[idx + 1].label, UI_SCREEN_W);
    }
}
