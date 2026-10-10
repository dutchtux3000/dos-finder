#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "app/app.h"
#include "editor/editor.h"
#include "platform/plat.h"

static void
fmt_info(FolderModel *m, char *buf, int n)
{
    char tot[24], fr[24];
    (void)n;
    fs_format_k(m->disk_total_k, tot, (int)sizeof(tot));
    fs_format_k(m->disk_free_k, fr, (int)sizeof(fr));
    /* Tabs split left / center / right for the info strip. */
    sprintf(buf, "%d items\t%s in disk\t%s available", m->n, tot, fr);
}

static void
fmt_size(const FolderEntry *e, char *buf, int n)
{
    if (e->attr & FS_ATTR_DIR) {
        strcpy(buf, "--");
        buf[0] = '-';
        buf[1] = '-';
        buf[2] = '\0';
        /* em dash stand-in */
        strcpy(buf, "-");
        return;
    }
    fs_format_size(e->size, buf, n);
}

static void
fmt_kind(const FolderEntry *e, char *buf)
{
    switch (fs_kind(e)) {
    case 0: strcpy(buf, "Folder"); break;
    case 1: strcpy(buf, "Text"); break;
    case 2: strcpy(buf, "Application"); break;
    default: strcpy(buf, "Document"); break;
    }
}

static void
fmt_date(const FolderEntry *e, char *buf)
{
    unsigned long t = e->mtime;
    /* DOS-ish: show MM/DD/YY from unix mtime crudely via gmtime if available */
    if (t == 0) {
        strcpy(buf, "-");
        return;
    }
    {
        /* Keep C89: simple epoch breakdown is heavy; show hex-less short. */
        unsigned long days = t / 86400ul;
        unsigned long y = 1970, m = 1, d;
        static const int mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
        int leap, i, dim;
        while (1) {
            leap = ((y % 4) == 0 && ((y % 100) != 0 || (y % 400) == 0));
            dim = 365 + leap;
            if (days >= (unsigned long)dim) {
                days -= (unsigned long)dim;
                y++;
            } else {
                break;
            }
        }
        for (i = 0; i < 12; i++) {
            dim = mdays[i];
            if (i == 1) {
                leap = ((y % 4) == 0 && ((y % 100) != 0 || (y % 400) == 0));
                dim += leap;
            }
            if (days >= (unsigned long)dim) {
                days -= (unsigned long)dim;
            } else {
                m = (unsigned long)(i + 1);
                break;
            }
        }
        d = days + 1;
        sprintf(buf, "%02lu/%02lu/%02lu", m, d, y % 100ul);
    }
}

static const UiIcon *
ent_icon(const FolderEntry *e)
{
    if (e->attr & FS_ATTR_DIR) {
        return icon_folder();
    }
    if (fs_is_app_name(e->label)) {
        return icon_program();
    }
    return icon_document();
}

static void
draw_folder(UiWindow *w)
{
    FolderModel *m;
    int cx, cy, cw, ch, i, ix, iy, cols;
    int nx, sx, kx, dx, yy, invert;
    char buf[32], kind[20], date[16];
    const FolderEntry *e;
    GrColor fg, bg;

    m = (FolderModel *)w->model;
    if (m == NULL) {
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (m->view == 0) {
        fs_model_layout_xy(m, 16, UI_ICON_GRID_W, UI_ICON_GRID_H, cw);
        cols = (cw - 16) / UI_ICON_GRID_W;
        if (cols < 1) {
            cols = 1;
        }
        w->content_w = 16 + UI_ICON_GRID_W * cols;
        w->content_h = 16 + ((m->n + cols - 1) / cols) * UI_ICON_GRID_H + 16;
        for (i = 0; i < m->n; i++) {
            e = &m->ents[i];
            ix = cx + e->x - w->scroll_x;
            iy = cy + e->y - w->scroll_y;
            ui_icon_blit(ix, iy, ent_icon(e), e->selected);
            ui_draw_label(ix + UI_ICON / 2, iy + UI_ICON + UI_ICON_LABEL_GAP,
                          e->label, e->selected);
        }
        return;
    }
    /* list view */
    nx = cx;
    sx = cx + cw - UI_LIST_COL_DATE - UI_LIST_COL_KIND - UI_LIST_COL_SIZE;
    if (sx < cx + 80) {
        sx = cx + 80;
    }
    kx = sx + UI_LIST_COL_SIZE;
    dx = kx + UI_LIST_COL_KIND;
    ui_fill_white(cx, cy, cx + cw - 1, cy + UI_LIST_HEADER_H - 1);
    GrLine(cx, cy + UI_LIST_HEADER_H - 1, cx + cw - 1, cy + UI_LIST_HEADER_H - 1, GrBlack());
    GrLine(sx, cy, sx, cy + ch - 1, GrBlack());
    GrLine(kx, cy, kx, cy + ch - 1, GrBlack());
    GrLine(dx, cy, dx, cy + ch - 1, GrBlack());
    ui_text_font(&GrFont_PC8x8, nx + 4, cy + 3, "Name", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, sx + 4, cy + 3, "Size", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, kx + 4, cy + 3, "Kind", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, dx + 4, cy + 3, "Date", GrBlack(), GrWhite());
    if (m->sort == 0) {
        GrLine(nx + 4, cy + 12, nx + 4 + 32, cy + 12, GrBlack());
    } else if (m->sort == 1) {
        GrLine(sx + 4, cy + 12, sx + 4 + 32, cy + 12, GrBlack());
    } else if (m->sort == 2) {
        GrLine(kx + 4, cy + 12, kx + 4 + 32, cy + 12, GrBlack());
    } else {
        GrLine(dx + 4, cy + 12, dx + 4 + 32, cy + 12, GrBlack());
    }
    w->content_w = cw;
    w->content_h = UI_LIST_HEADER_H + m->n * UI_LIST_ROW_H + 8;
    for (i = 0; i < m->n; i++) {
        e = &m->ents[i];
        yy = cy + UI_LIST_HEADER_H + i * UI_LIST_ROW_H - w->scroll_y;
        if (yy + UI_LIST_ROW_H < cy + UI_LIST_HEADER_H || yy > cy + ch) {
            continue;
        }
        invert = e->selected;
        fg = invert ? GrWhite() : GrBlack();
        bg = invert ? GrBlack() : GrWhite();
        if (invert) {
            ui_fill_black(cx, yy, cx + cw - 1, yy + UI_LIST_ROW_H - 1);
        }
        ui_icon_blit16(nx + 2, yy, ent_icon(e), invert);
        ui_text_font(&GrFont_PC6x8, nx + 22, yy + 4, e->label, fg, bg);
        fmt_size(e, buf, (int)sizeof(buf));
        ui_text_font(&GrFont_PC6x8, sx + 4, yy + 4, buf, fg, bg);
        fmt_kind(e, kind);
        ui_text_font(&GrFont_PC6x8, kx + 4, yy + 4, kind, fg, bg);
        fmt_date(e, date);
        ui_text_font(&GrFont_PC6x8, dx + 4, yy + 4, date, fg, bg);
    }
}

static int
hit_icon(FolderModel *m, int cx, int cy, int mx, int my, int sx, int sy)
{
    int i, ix, iy;
    for (i = 0; i < m->n; i++) {
        ix = cx + m->ents[i].x - sx;
        iy = cy + m->ents[i].y - sy;
        if (ui_in_rect(mx, my, ix, iy, UI_ICON, UI_ICON + UI_ICON_LABEL_H)) {
            return i;
        }
    }
    return -1;
}

static int
hit_list(FolderModel *m, int cx, int cy, int ch, int mx, int my, int sy, int cw)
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

static void
sel_one(FolderModel *m, int idx, int shift, int list)
{
    int i, a, b;
    if (idx < 0 || idx >= m->n) {
        return;
    }
    if (shift && list) {
        a = m->anchor >= 0 ? m->anchor : idx;
        b = idx;
        if (a > b) {
            int t = a; a = b; b = t;
        }
        for (i = 0; i < m->n; i++) {
            m->ents[i].selected = (i >= a && i <= b);
        }
    } else if (shift) {
        m->ents[idx].selected = 1;
    } else {
        fs_model_clear_sel(m);
        m->ents[idx].selected = 1;
        m->anchor = idx;
    }
    m->primary = idx;
    app_deselect_desktop();
}

static int
folder_close(UiWindow *w)
{
    if (w->model) {
        fs_model_release((FolderModel *)w->model);
        w->model = NULL;
    }
    return 1;
}

static int
folder_event(UiWindow *w, GrEvent *ev)
{
    FolderModel *m;
    int cx, cy, cw, ch, hit, mx, my, shift;
    int nx, sx, kx, dx;
    UiState *ui;

    m = (FolderModel *)w->model;
    ui = ui_get();
    if (m == NULL || ev->type != GREV_MOUSE || ev->p1 != GRMOUSE_LB_PRESSED) {
        return 0;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    /* The info strip is chrome. A click there must not clear or marquee. */
    if (mx < cx || my < cy || mx >= cx + cw || my >= cy + ch) {
        return 1;
    }

    if (m->view == 1) {
        nx = cx;
        sx = cx + cw - UI_LIST_COL_DATE - UI_LIST_COL_KIND - UI_LIST_COL_SIZE;
        if (sx < cx + 80) {
            sx = cx + 80;
        }
        kx = sx + UI_LIST_COL_SIZE;
        dx = kx + UI_LIST_COL_KIND;
        if (my >= cy && my < cy + UI_LIST_HEADER_H) {
            int col = 0;
            if (mx >= dx) {
                col = 3;
            } else if (mx >= kx) {
                col = 2;
            } else if (mx >= sx) {
                col = 1;
            }
            if (m->sort == col) {
                m->sort_dir = !m->sort_dir;
            } else {
                m->sort = col;
                m->sort_dir = 0;
            }
            m->view = 1;
            fs_model_sort(m);
            ui_mark_dirty();
            return 1;
        }
        hit = hit_list(m, cx, cy, ch, mx, my, w->scroll_y, cw);
        if (hit >= 0) {
            if (ev->time - ui->last_click_time < (long)ui_dblclick_ms()
                && ui->last_click_icon == hit
                && mx - ui->last_click_x < 4 && mx - ui->last_click_x > -4) {
                sel_one(m, hit, 0, 1);
                app_open_entry(m, hit);
            } else {
                sel_one(m, hit, shift, 1);
                ui->tracking = UI_TRACK_NONE;
                ui->drag_from = (int)(w - ui->windows);
                ui->track_wx = mx;
                ui->track_wy = my;
                ui->drag_moved = 0;
                ui->tracking = UI_TRACK_DRAG_ICON;
            }
            ui->last_click_time = ev->time;
            ui->last_click_x = mx;
            ui->last_click_y = my;
            ui->last_click_icon = hit;
            ui_mark_dirty();
            return 1;
        }
        if (!shift) {
            fs_model_clear_sel(m);
            ui_mark_dirty();
        }
        return 1;
    }

    fs_model_layout_xy(m, 16, UI_ICON_GRID_W, UI_ICON_GRID_H, cw);
    hit = hit_icon(m, cx, cy, mx, my, w->scroll_x, w->scroll_y);
    if (hit >= 0) {
        if (ev->time - ui->last_click_time < (long)ui_dblclick_ms()
            && ui->last_click_icon == hit
            && mx - ui->last_click_x < 4 && mx - ui->last_click_x > -4) {
            sel_one(m, hit, 0, 0);
            app_open_entry(m, hit);
        } else {
            if (!m->ents[hit].selected) {
                sel_one(m, hit, shift, 0);
            }
            ui->drag_from = (int)(w - ui->windows);
            ui->track_wx = mx;
            ui->track_wy = my;
            ui->drag_moved = 0;
            ui->tracking = UI_TRACK_DRAG_ICON;
        }
        ui->last_click_time = ev->time;
        ui->last_click_x = mx;
        ui->last_click_y = my;
        ui->last_click_icon = hit;
        ui_mark_dirty();
        return 1;
    }
    /* empty: marquee */
    if (!shift) {
        fs_model_clear_sel(m);
    }
    ui->tracking = UI_TRACK_MARQUEE;
    ui->track_win = (int)(w - ui->windows);
    ui->track_orig_x = mx;
    ui->track_orig_y = my;
    ui->drag_from = ui->track_win;
    ui_mark_dirty();
    (void)nx;
    return 1;
}

int
app_open_folder(const char *logical, int x, int y)
{
    UiState *ui;
    FolderModel *m;
    int i, idx;
    UiWindow *w;
    char title[64];

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_FOLDER
            && ui->windows[i].model) {
            m = (FolderModel *)ui->windows[i].model;
            if (plat_pathcasecmp(m->path, logical) == 0) {
                ui_window_raise(i);
                return i;
            }
        }
    }
    ui_cursor_begin_wait();
    m = fs_model_acquire(logical);
    if (m == NULL) {
        ui_cursor_end_wait();
        ui_alert("Too many windows to open.");
        return -1;
    }
    fs_basename(logical, title, (int)sizeof(title));
    if (title[0] == '\0' || (title[1] == ':' && title[2] == '\0')) {
        strcpy(title, logical);
    }
    idx = ui_window_create(UI_WK_FOLDER, title, x, y, 400, 280);
    if (idx < 0) {
        fs_model_release(m);
        ui_cursor_end_wait();
        return -1;
    }
    w = &ui->windows[idx];
    w->model = m;
    w->draw_content = draw_folder;
    w->event_content = folder_event;
    w->close_query = folder_close;
    fmt_info(m, w->info_text, (int)sizeof(w->info_text));
    ui_mark_dirty();
    ui_frame();
    ui_cursor_end_wait();
    if (m->truncated) {
        ui_alert("This folder has too many items (showing 512).");
    }
    return idx;
}

void
app_refresh_folders(void)
{
    UiState *ui;
    int i;
    FolderModel *m;
    ui = ui_get();
    fs_refresh_volumes();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_FOLDER
            && ui->windows[i].model) {
            m = (FolderModel *)ui->windows[i].model;
            fs_model_reload(m);
            fmt_info(m, ui->windows[i].info_text, (int)sizeof(ui->windows[i].info_text));
        }
    }
    desktop_rebuild();
    ui_mark_dirty();
}

void
app_open_entry(FolderModel *m, int idx)
{
    char path[FS_PATH_N];
    FolderEntry *e;
    if (m == NULL || idx < 0 || idx >= m->n) {
        return;
    }
    e = &m->ents[idx];
    if (fs_join(path, (int)sizeof(path), m->path, e->label) != 0) {
        return;
    }
    if (e->attr & FS_ATTR_DIR) {
        app_open_folder(path, 70, 50);
        return;
    }
    if (fs_is_app_name(e->label)) {
        ui_alert("DOS Finder cannot run programs yet.");
        return;
    }
    editor_open_path(path);
}
