#include "fileui/fileui.h"
#include "res/resources.h"
#include "shell/window.h"
#include "shell/folder_place.h"
#include "shell/folder_prefs.h"
#include "shell/folder_comments.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "fs/description.h"
#include "shell/app.h"
#include "shell/desktop_model.h"
#include "shell/prefs.h"
#include "shell/connections.h"
#include "shell/selection.h"
#include "apps/help/topics.h"
#include "host/app_module.h"
#include "platform/plat.h"

#define LIST_NAME_TEXT_X (2 + UI_LIST_ICON + 4)

static void clamp_scroll(UiWindow *w, int cw, int ch);
static void clamp_folder_scroll(UiWindow *w, FolderView *m);
static int folder_wheel(UiWindow *w, int mx, int my, int dx, int dy);

static void
fmt_info(FolderView *m, char *buf, int n)
{
    char tot[24], fr[24];
    const Volume *vol;
    unsigned long total_k, free_k;

    (void)n;
    if (connection_path_id(m->path)) {
        sprintf(buf, "%d items\t\t", m->n);
        return;
    }
    vol = fs_volume_letter(fs_volume_of(m->path));
    /* Unread floppy or CD-ROM: item count only. Sizes stay blank. */
    if (vol != NULL && !vol->media
        && (vol->drive == PLAT_DRIVE_FLOPPY || vol->drive == PLAT_DRIVE_CDROM)) {
        sprintf(buf, "%d items\t\t", m->n);
        return;
    }
    if (vol != NULL) {
        total_k = vol->total_k;
        free_k = vol->free_k;
    } else {
        total_k = m->data->disk_total_k;
        free_k = m->data->disk_free_k;
    }
    fs_format_k(total_k, tot, (int)sizeof(tot));
    fs_format_k(free_k, fr, (int)sizeof(fr));
    /* Tabs split left / center / right for the info strip. */
    sprintf(buf, "%d items\t%s in disk\t%s available", m->n, tot, fr);
}

/* 1 when this folder window cannot be written. A CD-ROM is read-only
 * even when the host directory still has a write bit. */
static int
host_is_readonly(const char *logical)
{
    char host[PLAT_PATH_N];

    if (logical == NULL || logical[0] == '\0') {
        return 0;
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    return plat_readonly(host) == 1;
}

int
app_path_is_locked(const char *logical)
{
    const Volume *vol;
    char arch[FS_PATH_N];
    const char *p;
    int letter, n;

    if (logical == NULL || logical[0] == '\0') {
        return 0;
    }
    if (connection_path_id(logical)) return 0;
    letter = fs_volume_of(logical);
    vol = fs_volume_letter(letter);
    if (vol != NULL && vol->drive == PLAT_DRIVE_CDROM) {
        return 1;
    }
    if (vol == NULL && plat_drive_kind(letter) == PLAT_DRIVE_CDROM) {
        return 1;
    }
    if (host_is_readonly(logical)) {
        return 1;
    }
    /* A folder inside a zip is read-only when the archive file is. */
    if (!fs_zip_is_inside(logical)) {
        return 0;
    }
    p = logical;
    n = 0;
    while (p[n] != '\0') {
        if ((p[n] == '.') && (p[n + 1] == 'Z' || p[n + 1] == 'z')
            && (p[n + 2] == 'I' || p[n + 2] == 'i')
            && (p[n + 3] == 'P' || p[n + 3] == 'p')
            && (p[n + 4] == '/' || p[n + 4] == '\\' || p[n + 4] == '\0')) {
            n += 4;
            break;
        }
        n++;
    }
    if (n < 5 || n >= (int)sizeof(arch)) {
        return 0;
    }
    memcpy(arch, logical, (size_t)n);
    arch[n] = '\0';
    return host_is_readonly(arch);
}

static int
window_is_locked(const FolderView *m)
{
    if (m == NULL) {
        return 0;
    }
    return app_path_is_locked(m->path);
}

/* The item is read-only, and the folder that holds it can be written.
 * A locked window already shows folder_lock.png beside the item count. */
static int
entry_shows_readonly(const FolderView *m, const FolderItem *e)
{
    if (m == NULL || e == NULL) {
        return 0;
    }
    if ((e->file->attr & FS_ATTR_RDONLY) == 0) {
        return 0;
    }
    if (window_is_locked(m)) {
        return 0;
    }
    return 1;
}

static void
apply_info(UiWindow *w, FolderView *m)
{
    fmt_info(m, w->info_text, (int)sizeof(w->info_text));
    /* Trash, and every folder inside it, uses the lock's slot. */
    if (m != NULL && fs_in_trash(m->path)) {
        w->info_mark.draw = ui_draw_folder_trash;
        w->info_mark.w = ui_folder_trash_w();
        w->info_mark.h = ui_folder_trash_h();
        return;
    }
    w->info_mark.draw = window_is_locked(m) ? ui_draw_folder_lock : NULL;
    w->info_mark.w = ui_folder_lock_w();
    w->info_mark.h = ui_folder_lock_h();
}

static void
fmt_date(const FolderItem *e, char *buf)
{
    ui_format_timestamp(e->file->mtime, buf, 16, 0);
}

static const UiIcon *
ent_icon(const FolderView *m, const FolderItem *e)
{
    char path[FS_PATH_N];
    const char *full;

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

typedef struct {
    int size_x, kind_x, date_x, comment_x;
    int show_comment;
} ListLayout;

static void
list_layout(const FolderView *m, int cx, int cw, ListLayout *lay)
{
    int name_w, fixed;

    lay->show_comment = 0;
    if (m != NULL) {
        lay->show_comment =
            folder_list_shows_comment(cw, prefs_show_comments(), m->comment_file);
    }
    fixed = UI_LIST_COL_SIZE + UI_LIST_COL_KIND + UI_LIST_COL_DATE;
    if (lay->show_comment) {
        fixed += UI_LIST_COL_COMMENT;
    }
    name_w = cw - fixed;
    /* Comment already required FOLDER_LIST_NAME_MIN. Raising the name
     * width here would draw that column past the window. */
    if (!lay->show_comment && name_w < FOLDER_LIST_NAME_MIN) {
        name_w = FOLDER_LIST_NAME_MIN;
    }
    lay->size_x = cx + name_w;
    lay->kind_x = lay->size_x + UI_LIST_COL_SIZE;
    lay->date_x = lay->kind_x + UI_LIST_COL_KIND;
    lay->comment_x = lay->date_x + UI_LIST_COL_DATE;
}

static int
list_name_overflow(int label_len, int text_w)
{
    int overflow;

    overflow = label_len * GrFont_PC6x8.h.width - text_w;
    return overflow > 0 ? overflow : 0;
}

static void
list_content_size(UiWindow *w, const FolderView *m, int cx, int cw)
{
    ListLayout lay;
    int text_w;

    list_layout(m, cx, cw, &lay);
    text_w = lay.size_x - cx - LIST_NAME_TEXT_X;
    w->content_w = cw + list_name_overflow(m->longest_label, text_w);
    w->content_h = UI_LIST_HEADER_H + m->n * UI_LIST_ROW_H + 8;
}

/* Header stays fixed. Rows are clipped to the area under it. */
static void
draw_list_header(int cx, int cy, int cw, const ListLayout *lay, int sort,
                 int descending)
{
    static const char *const labels[] = {"Name", "Size", "Kind", "Date", "Comment"};
    int edges[6];
    int n, i;

    edges[0] = cx;
    edges[1] = lay->size_x;
    edges[2] = lay->kind_x;
    edges[3] = lay->date_x;
    n = 4;
    if (lay->show_comment) {
        edges[4] = lay->comment_x;
        edges[5] = cx + cw;
        n = 5;
    } else {
        edges[4] = cx + cw;
    }
    ui_fill_white(cx, cy, cx + cw - 1, cy + UI_LIST_HEADER_H - 1);
    GrLine(cx, cy + UI_LIST_HEADER_H - 1, cx + cw - 1, cy + UI_LIST_HEADER_H - 1,
           GrBlack());
    GrLine(lay->size_x, cy, lay->size_x, cy + UI_LIST_HEADER_H - 1, GrBlack());
    GrLine(lay->kind_x, cy, lay->kind_x, cy + UI_LIST_HEADER_H - 1, GrBlack());
    GrLine(lay->date_x, cy, lay->date_x, cy + UI_LIST_HEADER_H - 1, GrBlack());
    if (lay->show_comment) {
        GrLine(lay->comment_x, cy, lay->comment_x, cy + UI_LIST_HEADER_H - 1,
               GrBlack());
    }
    for (i = 0; i < n; i++) {
        ui_draw_list_heading(edges[i], cy, edges[i + 1], labels[i], i < 4 && i == sort,
                             descending);
    }
}

static void
draw_list_rows(UiWindow *w, FolderView *m, int cx, int cy, int cw, int ch,
               const ListLayout *lay)
{
    int i, yy, invert, row_top, row_bot, name_x;
    int clip_x1, clip_y1, clip_x2, clip_y2;
    char buf[32], date[16];
    const char *comment;
    const FolderItem *e;
    GrColor fg, bg;

    name_x = cx + LIST_NAME_TEXT_X;
    row_top = cy + UI_LIST_HEADER_H;
    row_bot = cy + ch - 1;
    if (row_bot < row_top) {
        return;
    }
    /* Keep scrolled rows from painting the column titles, and stay
     * inside the damage clip already on the stack. */
    ui_clip_push(cx, row_top, cx + cw - 1, row_bot);
    GrGetClipBox(&clip_x1, &clip_y1, &clip_x2, &clip_y2);
    GrLine(lay->size_x, row_top, lay->size_x, row_bot, GrBlack());
    GrLine(lay->kind_x, row_top, lay->kind_x, row_bot, GrBlack());
    GrLine(lay->date_x, row_top, lay->date_x, row_bot, GrBlack());
    if (lay->show_comment) {
        GrLine(lay->comment_x, row_top, lay->comment_x, row_bot, GrBlack());
    }
    for (i = 0; i < m->n; i++) {
        e = &m->ents[i];
        yy = cy + UI_LIST_HEADER_H + i * UI_LIST_ROW_H - w->scroll_y;
        if (yy > clip_y2 || yy + UI_LIST_ROW_H - 1 < clip_y1) {
            continue;
        }
        invert = e->selected;
        fg = invert ? GrWhite() : GrBlack();
        bg = invert ? GrBlack() : GrWhite();
        if (invert) {
            ui_fill_black(cx, yy, cx + cw - 1, yy + UI_LIST_ROW_H - 1);
        }
        ui_icon_draw(cx + 2, yy, ent_icon(m, e), ICON_SMALL, invert,
                     e->file->attr & FS_ATTR_HIDDEN);
        if (entry_shows_readonly(m, e)) {
            if (e->file->attr & FS_ATTR_DIR) {
                ui_draw_folder_lock_badge(cx + 2, yy, UI_LIST_ICON, invert);
            } else {
                ui_draw_icon_lock_badge(cx + 2, yy, UI_LIST_ICON, invert);
            }
        }
        ui_clip_push(name_x, yy, lay->size_x - 1, yy + UI_LIST_ROW_H - 1);
        ui_text_font(&GrFont_PC6x8, name_x - w->scroll_x, yy + 4, e->file->label, fg,
                     bg);
        ui_clip_pop();
        fs_format_list_size(e->file->attr, e->file->size, buf, (int)sizeof(buf));
        ui_text_font(&GrFont_PC6x8, lay->size_x + 4, yy + 4, buf, fg, bg);
        ui_clip_push(lay->kind_x + 1, yy, lay->date_x - 1, yy + UI_LIST_ROW_H - 1);
        ui_text_font(&GrFont_PC6x8, lay->kind_x + 4, yy + 4,
                     fs_kind_label(e->file->label, e->file->attr), fg, bg);
        ui_clip_pop();
        fmt_date(e, date);
        ui_text_font(&GrFont_PC6x8, lay->date_x + 4, yy + 4, date, fg, bg);
        if (lay->show_comment) {
            comment = folder_comments_text(m, e->file);
            ui_clip_push(lay->comment_x + 1, yy, cx + cw - 1, yy + UI_LIST_ROW_H - 1);
            ui_text_font(&GrFont_PC6x8, lay->comment_x + 4, yy + 4, comment, fg, bg);
            ui_clip_pop();
        }
    }
    ui_clip_pop();
}

static int
icon_cols(int cw)
{
    int cols;

    cols = (cw - UI_ICON_VIEW_PAD) / UI_ICON_GRID_W;
    if (cols < 1) {
        cols = 1;
    }
    return cols;
}

static void
layout_folder_icons(FolderView *m, int cw)
{
    folder_state_layout_icons(m, cw);
}

static void
icon_content_size(UiWindow *w, FolderView *m, int cw, int *cols_out)
{
    int cols;

    cols = icon_cols(cw);
    layout_folder_icons(m, cw);
    w->content_w = UI_ICON_VIEW_PAD + UI_ICON_GRID_W * cols;
    w->content_h = UI_ICON_VIEW_PAD + ((m->n + cols - 1) / cols) * UI_ICON_GRID_H
                   + UI_ICON_VIEW_PAD;
    if (cols_out != NULL) {
        *cols_out = cols;
    }
}

static void
draw_folder(UiWindow *w)
{
    FolderView *m;
    int cx, cy, cw, ch, i, ix, iy, cols;
    ListLayout lay;
    const FolderItem *e;

    m = (FolderView *)w->model;
    if (m == NULL) {
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (m->view == 0) {
        int clip_x1, clip_y1, clip_x2, clip_y2;
        int bx, by, bw, bh;
        GrGetClipBox(&clip_x1, &clip_y1, &clip_x2, &clip_y2);
        icon_content_size(w, m, cw, &cols);
        for (i = 0; i < m->n; i++) {
            e = &m->ents[i];
            ix = cx + e->x - w->scroll_x;
            iy = cy + e->y - w->scroll_y;
            ui_icon_bounds(ix, iy, e->file->label, 0, &bx, &by, &bw, &bh);
            if (bx > clip_x2 || bx + bw - 1 < clip_x1 || by > clip_y2
                || by + bh - 1 < clip_y1) {
                continue;
            }
            ui_icon_draw(ix, iy, ent_icon(m, e), ICON_SIZE, e->selected,
                         e->file->attr & FS_ATTR_HIDDEN);
            if (entry_shows_readonly(m, e)) {
                ui_draw_icon_lock_badge(ix, iy, UI_ICON, e->selected);
            }
            ui_draw_label(ix + UI_ICON / 2, iy + UI_ICON + UI_ICON_LABEL_GAP,
                          e->file->label, e->selected);
        }
        return;
    }
    /* list view: titles last, so a scrolled row cannot cover them */
    list_layout(m, cx, cw, &lay);
    list_content_size(w, m, cx, cw);
    clamp_scroll(w, cw, ch);
    draw_list_rows(w, m, cx, cy, cw, ch, &lay);
    draw_list_header(cx, cy, cw, &lay, m->sort, m->sort_dir);
}

static UiWindow *
front_folder_window(void)
{
    UiState *ui;
    UiWindow *w;

    ui = ui_get();
    if (ui->active_win < 0 || ui->active_win >= UI_MAX_WINDOWS) {
        return NULL;
    }
    w = &ui->windows[ui->active_win];
    if (!w->in_use || w->kind != UI_WK_FOLDER || w->model == NULL) {
        return NULL;
    }
    return w;
}

static UiWindow *
front_list_window(void)
{
    UiWindow *w;
    FolderView *m;

    w = front_folder_window();
    if (w == NULL) {
        return NULL;
    }
    m = (FolderView *)w->model;
    if (m->view != 1) {
        return NULL;
    }
    return w;
}

static void
clamp_scroll(UiWindow *w, int cw, int ch)
{
    int maxs;

    maxs = w->content_h - ch;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_y < 0) {
        w->scroll_y = 0;
    } else if (w->scroll_y > maxs) {
        w->scroll_y = maxs;
    }
    maxs = w->content_w - cw;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_x < 0) {
        w->scroll_x = 0;
    } else if (w->scroll_x > maxs) {
        w->scroll_x = maxs;
    }
}

static void
icon_metrics(UiWindow *w, FolderView *m, int *cw_out, int *ch_out, int *cols_out)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cy;
    icon_content_size(w, m, cw, cols_out);
    *cw_out = cw;
    *ch_out = ch;
}

void
app_list_reveal(void)
{
    UiWindow *w;
    FolderView *m;
    int cx, cy, cw, ch;
    int vis, row_y, idx;

    w = front_list_window();
    if (w == NULL) {
        return;
    }
    m = (FolderView *)w->model;
    idx = m->primary;
    if (idx < 0 || idx >= m->n) {
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    list_content_size(w, m, cx, cw);
    /* Body under the fixed header. scroll_y is the first row's offset. */
    vis = ch - UI_LIST_HEADER_H;
    if (vis < 1) {
        vis = 1;
    }
    row_y = idx * UI_LIST_ROW_H;
    if (row_y < w->scroll_y) {
        w->scroll_y = row_y;
    } else if (row_y + UI_LIST_ROW_H > w->scroll_y + vis) {
        w->scroll_y = row_y + UI_LIST_ROW_H - vis;
        if (w->scroll_y > row_y) {
            w->scroll_y = row_y;
        }
    }
    clamp_scroll(w, cw, ch);
}

int
app_list_page_rows(void)
{
    UiWindow *w;
    int cx, cy, cw, ch, vis, rows;

    w = front_list_window();
    if (w == NULL) {
        return 1;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cy;
    (void)cw;
    vis = ch - UI_LIST_HEADER_H;
    rows = vis / UI_LIST_ROW_H;
    if (rows < 1) {
        rows = 1;
    }
    return rows;
}

void
app_list_scroll_rows(int delta)
{
    UiWindow *w;
    FolderView *m;
    int cx, cy, cw, ch;

    if (delta == 0) {
        return;
    }
    w = front_list_window();
    if (w == NULL) {
        return;
    }
    m = (FolderView *)w->model;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    list_content_size(w, m, cx, cw);
    w->scroll_y += delta * UI_LIST_ROW_H;
    clamp_scroll(w, cw, ch);
}

void
app_icon_reveal(void)
{
    UiWindow *w;
    FolderView *m;
    int cw, ch, cols, idx;
    int top, bot, left, right;
    const FolderItem *e;

    w = front_folder_window();
    if (w == NULL) {
        return;
    }
    m = (FolderView *)w->model;
    if (m->view != 0) {
        return;
    }
    idx = m->primary;
    if (idx < 0 || idx >= m->n) {
        return;
    }
    icon_metrics(w, m, &cw, &ch, &cols);
    e = &m->ents[idx];
    /* First icon includes the grid pad so Home shows the top of the window.
     * Other columns include the caption that hangs left of the bitmap. */
    top = (idx == 0) ? 0 : e->y;
    bot = e->y + UI_ICON_GRID_H;
    left = e->x - UI_ICON_LABEL_OVERHANG;
    if ((idx % cols) == 0 || left < 0) {
        left = 0;
    }
    right = e->x + UI_ICON_GRID_W;
    if (top < w->scroll_y) {
        w->scroll_y = top;
    } else if (bot > w->scroll_y + ch) {
        w->scroll_y = bot - ch;
        if (w->scroll_y > top) {
            w->scroll_y = top;
        }
    }
    if (left < w->scroll_x) {
        w->scroll_x = left;
    } else if (right > w->scroll_x + cw) {
        w->scroll_x = right - cw;
        if (w->scroll_x > left) {
            w->scroll_x = left;
        }
    }
    clamp_scroll(w, cw, ch);
}

int
app_icon_page_items(void)
{
    UiWindow *w;
    FolderView *m;
    int cw, ch, cols, rows;

    w = front_folder_window();
    if (w == NULL) {
        return 1;
    }
    m = (FolderView *)w->model;
    if (m->view != 0) {
        return 1;
    }
    icon_metrics(w, m, &cw, &ch, &cols);
    rows = ch / UI_ICON_GRID_H;
    if (rows < 1) {
        rows = 1;
    }
    return rows * cols;
}

void
app_icon_scroll_items(int old_idx, int new_idx)
{
    UiWindow *w;
    FolderView *m;
    int cw, ch, cols, old_row, new_row;

    if (old_idx == new_idx) {
        return;
    }
    w = front_folder_window();
    if (w == NULL) {
        return;
    }
    m = (FolderView *)w->model;
    if (m->view != 0) {
        return;
    }
    icon_metrics(w, m, &cw, &ch, &cols);
    old_row = (old_idx < 0) ? 0 : old_idx / cols;
    new_row = (new_idx < 0) ? 0 : new_idx / cols;
    w->scroll_y += (new_row - old_row) * UI_ICON_GRID_H;
    clamp_scroll(w, cw, ch);
}

static int
hit_icon(FolderView *m, int cx, int cy, int mx, int my, int sx, int sy)
{
    int i, ix, iy, x, y, w, h;
    const char *label;

    for (i = 0; i < m->n; i++) {
        ix = cx + m->ents[i].x - sx;
        iy = cy + m->ents[i].y - sy;
        label = NULL;
        if (m->ents[i].file != NULL) {
            label = m->ents[i].file->label;
        }
        ui_icon_bounds(ix, iy, label, 0, &x, &y, &w, &h);
        if (ui_in_rect(mx, my, x, y, w, h)) {
            return i;
        }
    }
    return -1;
}

static int
hit_list(FolderView *m, int cx, int cy, int ch, int mx, int my, int sy, int cw)
{
    int yy, i;
    (void)cw;
    if (my < cy + UI_LIST_HEADER_H) {
        return -2; /* header */
    }
    for (i = 0; i < m->n; i++) {
        yy = cy + UI_LIST_HEADER_H + i * UI_LIST_ROW_H - sy;
        if (ui_in_rect(mx, my, cx, yy, 10000, UI_LIST_ROW_H)) {
            if (yy >= cy && yy < cy + ch) {
                return i;
            }
        }
    }
    return -1;
}

void
app_inval_folder_entry(FolderView *m, int idx)
{
    UiState *ui;
    UiWindow *w;
    int i, cx, cy, cw, ch, ix, iy, yy, badge_h;

    if (m == NULL || idx < 0 || idx >= m->n) {
        return;
    }
    ui = ui_get();
    w = NULL;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].model == (void *)m) {
            w = &ui->windows[i];
            break;
        }
    }
    if (w == NULL) {
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (m->view == 0) {
        layout_folder_icons(m, cw);
        ix = cx + m->ents[idx].x - w->scroll_x;
        iy = cy + m->ents[idx].y - w->scroll_y;
        ui_invalidate_icon_at(
            ix, iy, m->ents[idx].file != NULL ? m->ents[idx].file->label : NULL, 0);
        return;
    }
    yy = cy + UI_LIST_HEADER_H + idx * UI_LIST_ROW_H - w->scroll_y;
    badge_h = ui_list_lock_badge_h();
    if (badge_h > UI_LIST_ROW_H) {
        yy -= badge_h - UI_LIST_ROW_H;
        ui_invalidate(cx, yy, cw, badge_h);
        return;
    }
    ui_invalidate(cx, yy, cw, UI_LIST_ROW_H);
}

static void
remember_sel(const FolderView *m, unsigned char *was)
{
    int i;
    for (i = 0; i < m->n && i < FS_MAX_ENTRIES; i++) {
        was[i] = (unsigned char)m->ents[i].selected;
    }
}

static void
inval_sel_delta(FolderView *m, const unsigned char *was)
{
    int i;
    for (i = 0; i < m->n && i < FS_MAX_ENTRIES; i++) {
        if (was[i] != (unsigned char)m->ents[i].selected) {
            app_inval_folder_entry(m, i);
        }
    }
}

/* 0 none. 1 turn this item off on release. 2 select only this row. */
static int g_click_kind;
static int g_click_win;
static int g_click_idx;

static void
sel_apply(FolderView *m, int idx, int shift, int ctrl)
{
    unsigned char was[FS_MAX_ENTRIES];
    if (m == NULL || idx < 0 || idx >= m->n) {
        return;
    }
    remember_sel(m, was);
    folder_state_click_sel(m, idx, shift, ctrl);
    app_deselect_desktop();
    inval_sel_delta(m, was);
}

static void
click_arm(int kind, int win, int idx)
{
    g_click_kind = kind;
    g_click_win = win;
    g_click_idx = idx;
}

void
app_folder_click_release(int moved)
{
    UiState *ui;
    UiWindow *w;
    FolderView *m;
    int kind, win, idx;

    kind = g_click_kind;
    win = g_click_win;
    idx = g_click_idx;
    g_click_kind = 0;
    if (moved || kind == 0) {
        return;
    }
    ui = ui_get();
    if (win < 0 || win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui->windows[win];
    if (!w->in_use || w->model == NULL) {
        return;
    }
    m = (FolderView *)w->model;
    if (idx < 0 || idx >= m->n) {
        return;
    }
    if (kind == 1) {
        if (m->ents[idx].selected) {
            sel_apply(m, idx, 0, 1);
        }
    } else if (kind == 2) {
        sel_apply(m, idx, 0, 0);
    }
}

/* A drag keeps the group. Ctrl turns one selected item off only when
 * the pointer did not move. A details-view click on a selected row
 * selects that row alone on the same release. */
static void
arm_item_drag(UiState *ui, UiWindow *w, int mx, int my)
{
    ui->drag_from = (int)(w - ui->windows);
    ui->track_wx = mx;
    ui->track_wy = my;
    ui->drag_moved = 0;
    ui->tracking = UI_TRACK_DRAG_ICON;
}

static void
press_item(FolderView *m, UiWindow *w, int hit, int shift, int ctrl, int list,
           long time, int mx, int my)
{
    UiState *ui;
    int dbl, win;

    ui = ui_get();
    win = (int)(w - ui->windows);
    dbl = (time - ui->last_click_time < (long)ui_dblclick_ms()
           && ui->last_click_icon == hit && mx - ui->last_click_x < 4
           && mx - ui->last_click_x > -4);
    if (dbl) {
        click_arm(0, 0, 0);
        sel_apply(m, hit, 0, 0);
        app_open_entry(m, hit);
    } else if (shift) {
        click_arm(0, 0, 0);
        sel_apply(m, hit, 1, ctrl);
        arm_item_drag(ui, w, mx, my);
    } else if (ctrl && m->ents[hit].selected) {
        click_arm(1, win, hit);
        arm_item_drag(ui, w, mx, my);
    } else if (ctrl) {
        click_arm(0, 0, 0);
        sel_apply(m, hit, 0, 1);
        arm_item_drag(ui, w, mx, my);
    } else if (!m->ents[hit].selected) {
        click_arm(0, 0, 0);
        sel_apply(m, hit, 0, 0);
        arm_item_drag(ui, w, mx, my);
    } else if (list) {
        click_arm(2, win, hit);
        arm_item_drag(ui, w, mx, my);
    } else {
        click_arm(0, 0, 0);
        arm_item_drag(ui, w, mx, my);
    }
    ui->last_click_time = time;
    ui->last_click_x = mx;
    ui->last_click_y = my;
    ui->last_click_icon = hit;
}

static int
folder_close(UiWindow *w)
{
    FolderView *view;
    FinderPrefs prefs;

    view = (FolderView *)w->model;
    if (view != NULL) {
        prefs_get(&prefs);
        folder_prefs_save(view, prefs.folderview);
        folder_state_release(view);
        w->model = NULL;
    }
    return 1;
}

int
app_clear_folder_views(int remote_removable_only)
{
    UiState *ui;
    UiWindow *w;
    FolderView *view;
    int i, error;

    error = folder_prefs_clear(remote_removable_only);
    if (error) return error;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->kind != UI_WK_FOLDER || w->model == NULL) continue;
        view = (FolderView *)w->model;
        if (!remote_removable_only || folder_prefs_remote_removable(view->path)) {
            folder_state_record_view(view);
        }
    }
    return 0;
}

static int
folder_event(UiWindow *w, GrEvent *ev)
{
    FolderView *m;
    int cx, cy, cw, ch, hit, mx, my, shift, ctrl;
    int col;
    ListLayout lay;
    UiState *ui;

    m = (FolderView *)w->model;
    ui = ui_get();
    if (m == NULL || ev->type != GREV_MOUSE || ev->p1 != GRMOUSE_LB_PRESSED) {
        return 0;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    ctrl = (ev->kbstat & GRKBS_CTRL) ? 1 : 0;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    /* The info strip is chrome. A click there must not clear or marquee. */
    if (mx < cx || my < cy || mx >= cx + cw || my >= cy + ch) {
        return 1;
    }

    if (m->view == 1) {
        list_layout(m, cx, cw, &lay);
        if (my >= cy && my < cy + UI_LIST_HEADER_H) {
            col = 0;
            if (lay.show_comment && mx >= lay.comment_x) {
                return 1;
            }
            if (mx >= lay.date_x) {
                col = 3;
            } else if (mx >= lay.kind_x) {
                col = 2;
            } else if (mx >= lay.size_x) {
                col = 1;
            }
            folder_state_choose_column(m, col);
            ui_invalidate_window(w);
            return 1;
        }
        hit = hit_list(m, cx, cy, ch, mx, my, w->scroll_y, cw);
        if (hit >= 0) {
            press_item(m, w, hit, shift, ctrl, 1, ev->time, mx, my);
            return 1;
        }
        click_arm(0, 0, 0);
        if (!shift && !ctrl) {
            unsigned char was[FS_MAX_ENTRIES];
            remember_sel(m, was);
            folder_state_clear_sel(m);
            inval_sel_delta(m, was);
        }
        return 1;
    }

    layout_folder_icons(m, cw);
    hit = hit_icon(m, cx, cy, mx, my, w->scroll_x, w->scroll_y);
    if (hit >= 0) {
        press_item(m, w, hit, shift, ctrl, 0, ev->time, mx, my);
        return 1;
    }
    /* empty: marquee. Shift or Ctrl keeps the selection and the band adds. */
    click_arm(0, 0, 0);
    if (!shift && !ctrl) {
        unsigned char was[FS_MAX_ENTRIES];
        remember_sel(m, was);
        folder_state_clear_sel(m);
        inval_sel_delta(m, was);
    }
    ui->tracking = UI_TRACK_MARQUEE;
    ui->track_win = (int)(w - ui->windows);
    ui->track_orig_x = mx;
    ui->track_orig_y = my;
    ui->drag_from = ui->track_win;
    return 1;
}

/* Folder strips, the desktop caption, and an open drive Info window. */
void
app_refresh_volume_chrome(const char *logical)
{
    UiState *ui;
    FolderView *m;
    int i, letter;

    letter = fs_volume_of(logical);
    if (!fs_volume_is_removable(letter)) {
        return;
    }
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_FOLDER
            || ui->windows[i].model == NULL) {
            continue;
        }
        m = (FolderView *)ui->windows[i].model;
        if (fs_volume_of(m->path) != letter) {
            continue;
        }
        apply_info(&ui->windows[i], m);
    }
    desktop_rebuild();
    app_info_refresh_volume(letter);
}

/* Get Info toggled Read only on this path. Update that open folder
 * window. A child file or folder does not lock its parent. */
void
app_folder_sync_lock(const char *logical)
{
    UiState *ui;
    FolderView *m;
    int i;

    if (logical == NULL || logical[0] == '\0') {
        return;
    }
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_FOLDER
            || ui->windows[i].model == NULL) {
            continue;
        }
        m = (FolderView *)ui->windows[i].model;
        if (plat_pathcasecmp(m->path, logical) != 0) {
            continue;
        }
        apply_info(&ui->windows[i], m);
        ui_invalidate_window(&ui->windows[i]);
    }
}

/* Get Info changed Read only on this path. The parent listing keeps
 * the bit. Desktop icons are rebuilt from the listing. */
void
app_folder_note_readonly(const char *logical, int on)
{
    UiState *ui;
    FolderView *m;
    char parent[FS_PATH_N];
    char base[FS_NAME_N];
    int i, j;

    if (logical == NULL || logical[0] == '\0') {
        return;
    }
    parent[0] = '\0';
    base[0] = '\0';
    if (fs_parent(logical, parent, (int)sizeof(parent)) == 0) {
        fs_basename(logical, base, (int)sizeof(base));
    }
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_FOLDER
            || ui->windows[i].model == NULL || parent[0] == '\0') {
            continue;
        }
        m = (FolderView *)ui->windows[i].model;
        if (plat_pathcasecmp(m->path, parent) != 0) {
            continue;
        }
        for (j = 0; j < m->n; j++) {
            if (plat_pathcasecmp(m->ents[j].file->label, base) != 0) {
                continue;
            }
            if (on) {
                m->ents[j].file->attr |= FS_ATTR_RDONLY;
            } else {
                m->ents[j].file->attr &= ~(unsigned)FS_ATTR_RDONLY;
            }
            app_inval_folder_entry(m, j);
        }
    }
    desktop_rebuild();
}

void
app_folder_title(const char *logical, char *out, int n)
{
    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    if (fs_zip_title(logical, out, n) == 0) {
        return;
    }
    if (logical != NULL && fs_trash_is(logical)) {
        strncpy(out, "Trash", (size_t)n - 1);
        out[n - 1] = '\0';
        return;
    }
    fs_basename(logical, out, n);
    if (out[0] == '\0' || (out[1] == ':' && out[2] == '\0')) {
        strncpy(out, logical != NULL ? logical : "", (size_t)n - 1);
        out[n - 1] = '\0';
    }
}

/* Ask once per archive. Cancel returns -1 and does not alert.
 * A wrong password alerts and does not open a window. */
int
app_zip_prepare(const char *logical)
{
    char pass[16];
    int enc, st;

    if (!fs_zip_contains(logical)) {
        return 0;
    }
    if (fs_zip_have_password(logical)) {
        return 0;
    }
    enc = 0;
    st = fs_zip_probe(logical, &enc);
    if (st != 0) {
        ui_error(fs_err_text(st));
        return -1;
    }
    if (!enc) {
        fs_zip_set_password(logical, "");
        return 0;
    }
    if (!ui_prompt("Password:", "OK", "", pass, (int)sizeof(pass))) {
        return -1;
    }
    if (!fs_zip_password_ok(logical, pass)) {
        ui_error("The password is not correct.");
        return -1;
    }
    fs_zip_set_password(logical, pass);
    return 0;
}

static const char *
folder_location(UiWindow *w)
{
    FolderView *v;

    v = (FolderView *)w->model;
    return v != NULL && !connection_path_id(v->path) ? v->path : NULL;
}

/* The next unused step. Folders and documents share it. A window that
 * was dragged off its step leaves that step free. */
void
app_cascade_point(int frame_w, int frame_h, int *x, int *y)
{
    UiState *ui;
    int xs[UI_MAX_WINDOWS], ys[UI_MAX_WINDOWS];
    int i, n;

    ui = ui_get();
    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) {
            continue;
        }
        if (ui->windows[i].kind != UI_WK_FOLDER
            && ui->windows[i].kind != UI_WK_DOCUMENT) {
            continue;
        }
        xs[n] = ui->windows[i].x;
        ys[n] = ui->windows[i].y;
        n++;
    }
    app_cascade_place(UI_SCREEN_W, UI_SCREEN_H, UI_MENUBAR_H, frame_w, frame_h, xs, ys,
                      n, x, y);
}

static void
place_cascade(int *x, int *y)
{
    app_cascade_point(FOLDER_PLACE_W, FOLDER_PLACE_H, x, y);
}

static const char *
listed_sidecar(const FolderView *v)
{
    const FolderRecord *file;
    int i;

    for (i = 0; i < v->data->listing.n; i++) {
        file = &v->data->listing.ents[i];
        if (file->label == NULL || (file->attr & FS_ATTR_DIR)) {
            continue;
        }
        if (plat_pathcasecmp(file->label, DESC_NAME) == 0) {
            return file->label;
        }
    }
    return NULL;
}

static unsigned long
listed_sidecar_size(const FolderView *v, const char *spelling)
{
    int i;

    for (i = 0; i < v->data->listing.n; i++) {
        if (v->data->listing.ents[i].label != NULL
            && strcmp(v->data->listing.ents[i].label, spelling) == 0) {
            return v->data->listing.ents[i].size;
        }
    }
    return 0;
}

static void
log_remote_comments(unsigned long started, const char *label, int err)
{
    plat_log_step(started, "read comments %s: 0 rows, error %d", label, err);
}

/* FTP has no host path. Download the listed sidecar once, then keep
 * the column when that file exists even if the transfer cannot be read. */
static void
sync_remote_comments(FolderView *v)
{
    FtpSession *session;
    FILE *file;
    const char *spelling;
    char remote[FTP_FILE_PATH_N];
    char label[FS_PATH_N];
    unsigned long started, size;
    int err;

    spelling = listed_sidecar(v);
    if (spelling == NULL) {
        folder_comments_sync(v, 0);
        return;
    }
    if (fs_join(label, (int)sizeof(label), v->path, spelling) != 0) {
        strncpy(label, v->path, sizeof(label) - 1);
        label[sizeof(label) - 1] = '\0';
    }
    started = plat_msec();
    size = listed_sidecar_size(v, spelling);
    session = app_connection_session(connection_path_id(v->path));
    if (session == NULL || size == 0 || size > 1024UL * 1024UL) {
        folder_comments_mark_present(v);
        if (session == NULL) {
            err = FTP_ERR_CLOSED;
        } else if (size > 1024UL * 1024UL) {
            err = EFBIG;
        } else {
            err = 0;
        }
        log_remote_comments(started, label, err);
        return;
    }
    err = ftp_child_path(remote, sizeof(remote), connection_path_remote(v->path),
                         spelling);
    if (err != 0) {
        folder_comments_mark_present(v);
        log_remote_comments(started, label, err);
        return;
    }
    file = tmpfile();
    if (file == NULL) {
        folder_comments_mark_present(v);
        log_remote_comments(started, label, errno ? errno : EIO);
        return;
    }
    err = ftp_transfer(session, remote, file, 0, size, spelling, NULL);
    if (err == 0 && fseek(file, 0, SEEK_SET) != 0) {
        err = EIO;
    }
    if (err != 0) {
        fclose(file);
        folder_comments_mark_present(v);
        log_remote_comments(started, label, err);
        return;
    }
    folder_comments_sync_file(v, file, 1, label);
    fclose(file);
}

static void
sync_folder_comments(FolderView *v)
{
    if (v == NULL || v->data == NULL) {
        return;
    }
    if (!prefs_show_comments()) {
        folder_comments_sync(v, 0);
        return;
    }
    if (connection_path_id(v->path) != 0) {
        sync_remote_comments(v);
        return;
    }
    folder_comments_sync(v, 1);
}

int
app_open_folder(const char *logical, int x, int y)
{
    return app_open_folder_checked(logical, x, y, NULL);
}

int
app_open_folder_checked(const char *logical, int x, int y, int *load_error)
{
    UiState *ui;
    FolderView *m;
    FinderPrefs prefs;
    int i, idx, zerr;
    unsigned long connection;
    const ConnectionProfile *profile;
    const char *remote;
    UiWindow *w;
    char title[FS_PATH_N];

    if (load_error) {
        *load_error = 0;
    }
    ui = ui_get();
    connection = connection_path_id(logical);
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_FOLDER
            && ui->windows[i].model) {
            m = (FolderView *)ui->windows[i].model;
            if (connection ? strcmp(m->path, logical) == 0
                           : plat_pathcasecmp(m->path, logical) == 0) {
                ui_zoom_cancel();
                ui_window_raise(i);
                app_folder_help_tag(&ui->windows[i]);
                /* A later open of a floppy or CD-ROM reads the disc again. */
                if (!connection && fs_volume_is_removable(fs_volume_of(logical))) {
                    ui_cursor_begin_wait();
                    folder_state_reload(m);
                    sync_folder_comments(m);
                    app_refresh_volume_chrome(logical);
                    ui_mark_dirty();
                    ui_frame();
                    ui_cursor_end_wait();
                }
                return i;
            }
        }
    }
    if (!connection && app_zip_prepare(logical) != 0) {
        ui_zoom_cancel();
        return -1;
    }
    ui_cursor_begin_wait();
    m = folder_state_acquire(logical);
    if (m == NULL) {
        ui_cursor_end_wait();
        ui_zoom_cancel();
        ui_error("Too many windows to open.");
        return -1;
    }
    if ((connection || fs_zip_contains(logical)) && m->data->load_err != 0
        && m->data->load_err != FS_ERR_TOOMANY) {
        zerr = m->data->load_err;
        folder_state_release(m);
        ui_cursor_end_wait();
        ui_zoom_cancel();
        if (load_error) {
            *load_error = zerr;
        } else if (zerr != FS_ERR_CANCEL) {
            ui_error(connection ? ftp_error(zerr) : fs_err_text(zerr));
        }
        return -1;
    }
    if (connection) {
        remote = connection_path_remote(logical);
        profile = connection_profile_find(connection);
        if (profile && strcmp(profile->folder, remote) == 0) {
            snprintf(title, sizeof(title), "%s", profile->name);
        } else {
            snprintf(title, sizeof(title), "%s", strrchr(remote, '/') + 1);
        }
    } else {
        app_folder_title(logical, title, (int)sizeof(title));
    }
    strncpy(m->title, title, sizeof(m->title) - 1);
    m->title[sizeof(m->title) - 1] = '\0';
    if (x < 0 || y < 0) {
        place_cascade(&x, &y);
    }
    idx = app_window_create(UI_WK_FOLDER, title, x, y, FOLDER_PLACE_W, FOLDER_PLACE_H);
    if (idx < 0) {
        folder_state_release(m);
        ui_cursor_end_wait();
        ui_zoom_cancel();
        return -1;
    }
    w = &ui->windows[idx];
    prefs_get(&prefs);
    folder_state_show_hidden(m, prefs.showhidden);
    sync_folder_comments(m);
    m->transient = app_connection_copy_path(m->path);
    folder_prefs_load(m, prefs.folderview);
    w->model = m;
    app_folder_help_tag(w);
    if (connection) {
        w->context_tag = HELP_CONNECTIONS;
    }
    w->location = folder_location;
    w->draw_content = draw_folder;
    w->event_content = folder_event;
    w->on_wheel = folder_wheel;
    w->close_query = folder_close;
    apply_info(w, m);
    if (!connection) {
        app_refresh_volume_chrome(logical);
    }
    ui_mark_dirty();
    ui_frame();
    ui_cursor_end_wait();
    if (m->data->listing.truncated) {
        ui_alert(fs_err_text(FS_ERR_TOOMANY));
    }
    return idx;
}

/* Guest creates and deletes already update a DOSBox directory cache.
 * View > Refresh is the only path that runs RESCAN. */
void
app_refresh_folders(void)
{
    UiState *ui;
    const Volume *v;
    int i;
    FolderView *m;
    ui = ui_get();
    fs_trash_invalidate();
    fs_refresh_volumes();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_FOLDER
            && ui->windows[i].model) {
            m = (FolderView *)ui->windows[i].model;
            if (connection_path_id(m->path)) continue;
            folder_state_reload(m);
            sync_folder_comments(m);
            apply_info(&ui->windows[i], m);
        }
    }
    desktop_rebuild();
    for (i = 0; i < fs_volume_count(); i++) {
        v = fs_volume_at(i);
        if (v != NULL && fs_volume_is_removable(v->letter)) {
            app_info_refresh_volume(v->letter);
        }
    }
    ui_mark_dirty();
}

static void
copy_label(char *dst, const char *src)
{
    size_t n;

    n = strlen(src);
    if (n >= FS_NAME_N) {
        n = FS_NAME_N - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int
count_sel(const FolderView *m)
{
    int i, n;

    n = 0;
    for (i = 0; i < m->n; i++) {
        if (m->ents[i].selected) {
            n++;
        }
    }
    return n;
}

/* Names that are still in the folder stay selected. A name that
 * disappeared is dropped. The primary follows its old name. */
static void
restore_sel(FolderView *m, const char *names, int nnames, const char *primary,
            const char *anchor)
{
    int i, s;
    const char *nm;
    int (*compare)(const char *, const char *);

    compare = connection_path_id(m->path) ? strcmp : plat_pathcasecmp;

    for (i = 0; i < m->n; i++) {
        m->ents[i].selected = 0;
    }
    for (s = 0; s < nnames; s++) {
        nm = names + s * FS_NAME_N;
        for (i = 0; i < m->n; i++) {
            if (compare(m->ents[i].file->label, nm) == 0) {
                m->ents[i].selected = 1;
                break;
            }
        }
    }
    m->primary = -1;
    m->anchor = -1;
    if (primary != NULL && primary[0] != '\0') {
        for (i = 0; i < m->n; i++) {
            if (compare(m->ents[i].file->label, primary) == 0) {
                m->primary = i;
                m->ents[i].selected = 1;
                break;
            }
        }
    }
    if (anchor != NULL && anchor[0] != '\0') {
        for (i = 0; i < m->n; i++) {
            if (compare(m->ents[i].file->label, anchor) == 0) {
                m->anchor = i;
                break;
            }
        }
    }
    if (m->primary < 0) {
        for (i = 0; i < m->n; i++) {
            if (m->ents[i].selected) {
                m->primary = i;
                break;
            }
        }
    }
    if (m->anchor < 0) {
        m->anchor = m->primary;
    }
}

static void
clamp_folder_scroll(UiWindow *w, FolderView *m)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (m->view == 0) {
        icon_content_size(w, m, cw, NULL);
    } else {
        list_content_size(w, m, cx, cw);
    }
    clamp_scroll(w, cw, ch);
}

static int
folder_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    FolderView *m;
    int cx, cy, cw, ch;
    int stepx, stepy, oldx, oldy;

    (void)mx;
    (void)my;
    m = (FolderView *)w->model;
    if (m == NULL) {
        return 1;
    }
    clamp_folder_scroll(w, m);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (m->view == 0) {
        stepy = UI_ICON_GRID_H;
        stepx = UI_ICON_GRID_W;
    } else {
        stepy = 3 * UI_LIST_ROW_H;
        stepx = 3 * UI_LIST_ROW_H;
    }
    oldx = w->scroll_x;
    oldy = w->scroll_y;
    if (dy != 0 && w->content_h > ch) {
        w->scroll_y += dy * stepy;
    }
    if (dx != 0 && w->content_w > cw) {
        w->scroll_x += dx * stepx;
    }
    clamp_scroll(w, cw, ch);
    if (w->scroll_x != oldx || w->scroll_y != oldy) {
        ui_invalidate_window(w);
    }
    return 1;
}

enum { REFRESH_PARENT, REFRESH_RESCAN, REFRESH_VISIBILITY };

static void
refresh_folder_window(UiWindow *w, int mode)
{
    FolderView *m;
    char *names;
    char primary[FS_NAME_N];
    char anchor[FS_NAME_N];
    char desk[FS_PATH_N];
    int nsel, i, err, kept, rescan = mode == REFRESH_RESCAN;

    m = (FolderView *)w->model;
    nsel = count_sel(m);
    names = NULL;
    if (nsel > 0) {
        names = (char *)malloc((size_t)nsel * FS_NAME_N);
    }
    kept = 0;
    primary[0] = '\0';
    anchor[0] = '\0';
    if (m->primary >= 0 && m->primary < m->n) {
        copy_label(primary, m->ents[m->primary].file->label);
    }
    if (m->anchor >= 0 && m->anchor < m->n) {
        copy_label(anchor, m->ents[m->anchor].file->label);
    }
    if (names != NULL) {
        for (i = 0; i < m->n && kept < nsel; i++) {
            if (!m->ents[i].selected) {
                continue;
            }
            copy_label(names + kept * FS_NAME_N, m->ents[i].file->label);
            kept++;
        }
    }
    ui_cursor_begin_wait();
    if (rescan && !connection_path_id(m->path)) {
        plat_dosbox_rescan(fs_volume_of(m->path));
        fs_refresh_volumes();
        app_catalog_changed(m->path);
    }
    if (mode == REFRESH_VISIBILITY) {
        folder_state_show_hidden(m, prefs_show_hidden());
        folder_state_sort(m);
        err = 0;
    } else {
        err = folder_state_reload(m);
        sync_folder_comments(m);
    }
    restore_sel(m, names, kept, primary, anchor);
    if (names != NULL) {
        free(names);
    }
    apply_info(w, m);
    if (m == app_selection_front_folder()) {
        if (m->view == 1) {
            app_list_reveal();
        } else {
            app_icon_reveal();
        }
    }
    clamp_folder_scroll(w, m);
    if (rescan && fs_volume_is_removable(fs_volume_of(m->path))) {
        app_refresh_volume_chrome(m->path);
    } else if (rescan && fs_desktop_path(desk, (int)sizeof(desk)) == 0
               && plat_pathcasecmp(m->path, desk) == 0) {
        desktop_rebuild();
    }
    ui_invalidate_window(w);
    if (rescan) ui_frame();
    ui_cursor_end_wait();
    if (!rescan) return;
    if (err != 0 && err != FS_ERR_TOOMANY && err != FS_ERR_CANCEL) {
        ui_error(connection_path_id(m->path) ? ftp_error(err) : fs_err_text(err));
    } else if (m->data->listing.truncated) {
        ui_alert(fs_err_text(FS_ERR_TOOMANY));
    }
}

void
app_toggle_hidden(void)
{
    FinderPrefs prefs;
    UiState *ui = ui_get();
    int i;

    prefs_get(&prefs);
    prefs.showhidden = !prefs.showhidden;
    prefs_set(&prefs);
    if (prefs_save() != 0) {
        prefs.showhidden = !prefs.showhidden;
        prefs_set(&prefs);
        ui_error("Could not save FINDER.INI.");
        return;
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        UiWindow *w = &ui->windows[i];
        FolderView *m;
        int j;

        if (!w->in_use || w->kind != UI_WK_FOLDER || !w->model) continue;
        m = w->model;
        /* Avoid disturbing scroll and selection in unaffected windows. */
        for (j = 0; j < m->data->listing.n; j++) {
            if (m->data->listing.ents[j].attr & FS_ATTR_HIDDEN) break;
        }
        if (j == m->data->listing.n) {
            m->show_hidden = prefs.showhidden;
        } else {
            refresh_folder_window(w, REFRESH_VISIBILITY);
        }
    }
    desktop_rebuild();
    app_sync_menus();
}

void
app_toggle_comments(void)
{
    FinderPrefs prefs;
    UiState *ui;
    UiWindow *w;
    int i, on;

    prefs_get(&prefs);
    prefs.showcomments = !prefs.showcomments;
    prefs_set(&prefs);
    if (prefs_save() != 0) {
        prefs.showcomments = !prefs.showcomments;
        prefs_set(&prefs);
        ui_error("Could not save FINDER.INI.");
        return;
    }
    on = prefs.showcomments;
    ui = ui_get();
    if (on) {
        ui_cursor_begin_wait();
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->kind != UI_WK_FOLDER || w->model == NULL) {
            continue;
        }
        sync_folder_comments((FolderView *)w->model);
        ui_invalidate_window(w);
    }
    if (on) {
        ui_cursor_end_wait();
    }
    app_sync_menus();
}

/* Changes to attributes or comments can affect visible entries. Only reload
 * matching listings, without rescanning removable drives or opening UI. */
void
app_folder_entry_changed(const char *logical)
{
    UiState *ui = ui_get();
    char parent[FS_PATH_N], desk[FS_PATH_N];
    int i;

    if (fs_parent(logical, parent, sizeof(parent))) return;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        UiWindow *w = &ui->windows[i];
        FolderView *m;

        if (!w->in_use || w->kind != UI_WK_FOLDER || !w->model) continue;
        m = w->model;
        if (!plat_pathcasecmp(parent, m->path)) {
            refresh_folder_window(w, REFRESH_PARENT);
        }
    }
    if (!fs_desktop_path(desk, sizeof(desk)) && !plat_pathcasecmp(parent, desk)) {
        desktop_rebuild();
    }
}

void
app_connection_refresh_folder(const char *path)
{
    UiState *ui;
    UiWindow *w;
    FolderView *view;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->kind != UI_WK_FOLDER || !w->model) continue;
        view = w->model;
        if (strcmp(view->path, path) == 0) {
            refresh_folder_window(w, REFRESH_RESCAN);
            return;
        }
    }
}

void
app_refresh_front(void)
{
    UiState *ui;
    char desk[FS_PATH_N];

    ui = ui_get();
    if (ui->active_win < 0) {
        ui_cursor_begin_wait();
        if (fs_desktop_path(desk, (int)sizeof(desk)) == 0) {
            plat_dosbox_rescan(fs_volume_of(desk));
        }
        fs_refresh_volumes();
        desktop_rebuild();
        ui_frame();
        ui_cursor_end_wait();
    } else if (app_selection_front_folder()) {
        refresh_folder_window(&ui->windows[ui->active_win], REFRESH_RESCAN);
    } else {
        plat_beep();
    }
}

void
app_zoom_from_entry(FolderView *m, int idx)
{
    UiState *ui;
    UiWindow *w;
    int i, cx, cy, cw, ch, ix, iy;

    if (m == NULL || idx < 0 || idx >= m->n) {
        return;
    }
    ui = ui_get();
    w = NULL;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].model == (void *)m) {
            w = &ui->windows[i];
            break;
        }
    }
    if (w == NULL) {
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (m->view == 0) {
        layout_folder_icons(m, cw);
        ix = cx + m->ents[idx].x - w->scroll_x;
        iy = cy + m->ents[idx].y - w->scroll_y;
        ui_zoom_from(ix, iy, UI_ICON, UI_ICON);
        return;
    }
    iy = cy + UI_LIST_HEADER_H + idx * UI_LIST_ROW_H - w->scroll_y;
    ui_zoom_from(cx + 2, iy, UI_LIST_ICON, UI_LIST_ICON);
}

/* "C:/" and "C:" name the same volume. A longer path keeps its slash. */
static int
same_path(const char *a, const char *b)
{
    char aa[FS_PATH_N], bb[FS_PATH_N];
    int na, nb;

    if (a == NULL || b == NULL || a[0] == '\0' || b[0] == '\0') {
        return 0;
    }
    na = (int)strlen(a);
    nb = (int)strlen(b);
    if (na >= FS_PATH_N || nb >= FS_PATH_N) {
        return 0;
    }
    memcpy(aa, a, (size_t)na + 1);
    memcpy(bb, b, (size_t)nb + 1);
    while (na > 2 && (aa[na - 1] == '/' || aa[na - 1] == '\\')) {
        aa[--na] = '\0';
    }
    while (nb > 2 && (bb[nb - 1] == '/' || bb[nb - 1] == '\\')) {
        bb[--nb] = '\0';
    }
    return plat_pathcasecmp(aa, bb) == 0;
}

static int
arm_desktop_path(const char *path)
{
    UiState *ui;
    AppDesktopItem *item;
    int i;

    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        item = app_desktop_item(i);
        if (item != NULL && same_path(item->path, path)) {
            ui_zoom_from(ui->desk[i].x, ui->desk[i].y, UI_ICON, UI_ICON);
            return 1;
        }
    }
    return 0;
}

/* Squared distance between window centers. */
static long
window_dist2(const UiWindow *a, const UiWindow *b)
{
    long dx, dy;

    dx = (long)(a->x + a->w / 2) - (long)(b->x + b->w / 2);
    dy = (long)(a->y + a->h / 2) - (long)(b->y + b->h / 2);
    return dx * dx + dy * dy;
}

/* The folder window nearest this one. The icon's own window is already gone. */
static int
arm_closest_folder(UiWindow *w)
{
    UiState *ui;
    int i, found;
    long best, dist;

    ui = ui_get();
    found = -1;
    best = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || &ui->windows[i] == w
            || ui->windows[i].kind != UI_WK_FOLDER) {
            continue;
        }
        dist = window_dist2(w, &ui->windows[i]);
        if (found < 0 || dist < best
            || (dist == best && ui->windows[i].z > ui->windows[found].z)) {
            best = dist;
            found = i;
        }
    }
    if (found < 0) {
        return 0;
    }
    ui_zoom_from(ui->windows[found].x, ui->windows[found].y, ui->windows[found].w,
                 ui->windows[found].h);
    return 1;
}

static int
arm_drive_icon(const char *path)
{
    char vol[4];
    int letter;

    letter = fs_volume_of(path);
    if (letter == 0) {
        return 0;
    }
    vol[0] = (char)letter;
    vol[1] = ':';
    vol[2] = '/';
    vol[3] = '\0';
    return arm_desktop_path(vol);
}

void
app_arm_zoom_close(UiWindow *w)
{
    const char *path;
    UiState *ui;
    FolderView *m;
    char child[FS_PATH_N];
    int i, idx, found_win, found_idx, found_z;

    if (w == NULL || w->location == NULL) {
        return;
    }
    path = w->location(w);
    if (path == NULL || path[0] == '\0') {
        return;
    }
    ui = ui_get();
    found_win = -1;
    found_idx = -1;
    found_z = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || &ui->windows[i] == w
            || ui->windows[i].kind != UI_WK_FOLDER || ui->windows[i].model == NULL) {
            continue;
        }
        m = (FolderView *)ui->windows[i].model;
        if (m->path == NULL) {
            continue;
        }
        for (idx = 0; idx < m->n; idx++) {
            if (m->ents == NULL || m->ents[idx].file == NULL) {
                continue;
            }
            if (fs_join(child, (int)sizeof(child), m->path, m->ents[idx].file->label)
                != 0) {
                continue;
            }
            if (!same_path(child, path)) {
                continue;
            }
            if (ui->windows[i].z >= found_z) {
                found_z = ui->windows[i].z;
                found_win = i;
                found_idx = idx;
            }
        }
    }
    if (found_win >= 0) {
        app_zoom_from_entry((FolderView *)ui->windows[found_win].model, found_idx);
        return;
    }
    if (arm_desktop_path(path)) {
        return;
    }
    /* The window that held this icon is gone. Aim at a window that is
     * still open, or at this volume's drive icon. */
    if (arm_closest_folder(w)) {
        return;
    }
    arm_drive_icon(path);
}

void
app_open_entry(FolderView *m, int idx)
{
    char path[FS_PATH_N];
    FolderItem *e;
    if (m == NULL || idx < 0 || idx >= m->n) {
        return;
    }
    e = &m->ents[idx];
    app_zoom_from_entry(m, idx);
    if (connection_path_id(m->path)) {
        app_connection_open_entry(m, idx);
        return;
    }
    if (fs_join(path, (int)sizeof(path), m->path, e->file->label) != 0) {
        ui_zoom_cancel();
        return;
    }
    finder_open_item(path, e->file->attr);
}
