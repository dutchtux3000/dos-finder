#include <ctype.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "platform/plat.h"

static FolderModel *g_pick_model;
static int g_pick_result; /* 0 running, 1 ok, -1 cancel */
static char g_pick_out[FS_PATH_N];

static void
reload_pick(void)
{
    UiState *ui;
    ui = ui_get();
    if (g_pick_model) {
        fs_model_release(g_pick_model);
        g_pick_model = NULL;
    }
    g_pick_model = fs_model_acquire(ui->picker.dir);
    ui->picker.list_top = 0;
    ui->picker.list_sel = 0;
    ui_mark_dirty();
}

void
ui_draw_picker(void)
{
    UiState *ui;
    UiFilePicker *p;
    int x, y, w, h, i, row, vis, iy;
    int lx, ly, lw, lh;
    char name[40];
    const FolderEntry *e;
    const Volume *vol;

    ui = ui_get();
    if (!ui->picker_open) {
        return;
    }
    p = &ui->picker;
    w = UI_PICKER_W;
    h = (p->save_mode == 1) ? UI_PICKER_H + 40 : UI_PICKER_H;
    x = (UI_SCREEN_W - w) / 2;
    y = (UI_SCREEN_H - h) / 2;

    ui_fill_black(x + UI_SHADOW, y + UI_SHADOW, x + w - 1 + UI_SHADOW, y + h - 1 + UI_SHADOW);
    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    GrBox(x + 2, y + 2, x + w - 3, y + h - 3, GrBlack());

    fs_basename(p->dir, name, (int)sizeof(name));
    ui_draw_button(x + 16, y + 12, UI_PICKER_DIRBTN_W, UI_PICKER_DIRBTN_H, name, 0, 0);

    lx = x + 16;
    ly = y + 40;
    lw = w - 16 - 16 - UI_PICKER_BTN_W - 16;
    lh = h - 40 - 16;
    ui_fill_white(lx, ly, lx + lw - 1, ly + lh - 1);
    GrBox(lx, ly, lx + lw - 1, ly + lh - 1, GrBlack());

    vis = lh / UI_PICKER_LIST_H;
    if (g_pick_model) {
        for (i = 0; i < vis; i++) {
            row = p->list_top + i;
            if (row >= g_pick_model->n) {
                break;
            }
            e = &g_pick_model->ents[row];
            iy = ly + 1 + i * UI_PICKER_LIST_H;
            if (row == p->list_sel) {
                ui_fill_black(lx + 1, iy, lx + lw - 2, iy + UI_PICKER_LIST_H - 1);
                ui_icon_blit16(lx + 4, iy, (e->attr & FS_ATTR_DIR) ? icon_folder() : icon_document(), 1);
                ui_text_font(&GrFont_PC8x8, lx + 24, iy + 4, e->label, GrWhite(), GrBlack());
            } else {
                ui_icon_blit16(lx + 4, iy, (e->attr & FS_ATTR_DIR) ? icon_folder() : icon_document(), 0);
                ui_text_font(&GrFont_PC8x8, lx + 24, iy + 4, e->label, GrBlack(), GrWhite());
            }
        }
    }

    ui_draw_button(x + w - 16 - UI_PICKER_BTN_W, y + 40, UI_PICKER_BTN_W, UI_BTN_H,
                   "Eject", 0, 0);
    ui_draw_button(x + w - 16 - UI_PICKER_BTN_W, y + 40 + UI_BTN_H + 8, UI_PICKER_BTN_W, UI_BTN_H,
                   "Drive", 0, 0);
    ui_draw_button(x + w - 16 - UI_PICKER_BTN_W, y + h - 16 - 2 * UI_BTN_H - 8, UI_PICKER_BTN_W, UI_BTN_H,
                   (p->save_mode == 1) ? "Save" : "Open", 0, 1);
    ui_draw_button(x + w - 16 - UI_PICKER_BTN_W, y + h - 16 - UI_BTN_H, UI_PICKER_BTN_W, UI_BTN_H,
                   "Cancel", 0, 0);
    if (p->save_mode == 1) {
        ui_text_font(&GrFont_PC8x8, x + 16, y + h - 52, "Save this document as:",
                     GrBlack(), GrWhite());
        ui_fill_black(x + 16, y + h - 36, x + 16 + 180, y + h - 20);
        ui_text_font(&GrFont_PC8x8, x + 18, y + h - 34, p->filename,
                     GrWhite(), GrBlack());
    }
    vol = fs_volume_letter(fs_volume_of(p->dir));
    (void)vol;
}

static int
hit_btn_col(int mx, int my, int which)
{
    int x, y, w, h, bx;
    w = UI_PICKER_W;
    h = (ui_get()->picker.save_mode == 1) ? UI_PICKER_H + 40 : UI_PICKER_H;
    x = (UI_SCREEN_W - w) / 2;
    y = (UI_SCREEN_H - h) / 2;
    bx = x + w - 16 - UI_PICKER_BTN_W;
    if (which == 0) { /* eject */
        return ui_in_rect(mx, my, bx, y + 40, UI_PICKER_BTN_W, UI_BTN_H);
    }
    if (which == 1) { /* drive */
        return ui_in_rect(mx, my, bx, y + 40 + UI_BTN_H + 8, UI_PICKER_BTN_W, UI_BTN_H);
    }
    if (which == 2) { /* open */
        return ui_in_rect(mx, my, bx, y + h - 16 - 2 * UI_BTN_H - 8, UI_PICKER_BTN_W, UI_BTN_H);
    }
    if (which == 3) { /* cancel */
        return ui_in_rect(mx, my, bx, y + h - 16 - UI_BTN_H, UI_PICKER_BTN_W, UI_BTN_H);
    }
    if (which == 4) { /* parent dir button */
        return ui_in_rect(mx, my, x + 16, y + 12, UI_PICKER_DIRBTN_W, UI_PICKER_DIRBTN_H);
    }
    return 0;
}

static void
accept_current(void)
{
    UiState *ui;
    ui = ui_get();
    strncpy(g_pick_out, ui->picker.dir, FS_PATH_N - 1);
    g_pick_out[FS_PATH_N - 1] = '\0';
    g_pick_result = 1;
}

static void
enter_sel(void)
{
    UiState *ui;
    char next[FS_PATH_N];
    FolderEntry *e;
    ui = ui_get();
    if (g_pick_model == NULL || ui->picker.list_sel < 0
        || ui->picker.list_sel >= g_pick_model->n) {
        if (ui->picker.save_mode == 2) {
            accept_current();
        } else {
            plat_beep();
        }
        return;
    }
    e = &g_pick_model->ents[ui->picker.list_sel];
    if (e->attr & FS_ATTR_DIR) {
        if (fs_join(next, (int)sizeof(next), ui->picker.dir, e->label) == 0) {
            strncpy(ui->picker.dir, next, FS_PATH_N - 1);
            reload_pick();
        }
        return;
    }
    if (ui->picker.save_mode == 2) {
        plat_beep();
        return;
    }
    if (ui->picker.save_mode == 1) {
        strncpy(ui->picker.filename, e->label, UI_FIELD_N - 1);
        ui->picker.filename[UI_FIELD_N - 1] = '\0';
        ui_mark_dirty();
        return;
    }
    if (fs_join(g_pick_out, (int)sizeof(g_pick_out), ui->picker.dir, e->label) == 0) {
        g_pick_result = 1;
    }
}

static void
picker_click(int mx, int my)
{
    UiState *ui;
    int x, y, w, h, lx, ly, lw, lh, row, vis;
    char parent[FS_PATH_N];
    ui = ui_get();
    w = UI_PICKER_W;
    h = (ui->picker.save_mode == 1) ? UI_PICKER_H + 40 : UI_PICKER_H;
    x = (UI_SCREEN_W - w) / 2;
    y = (UI_SCREEN_H - h) / 2;
    if (hit_btn_col(mx, my, 0)) {
        plat_beep(); /* Eject disabled */
        return;
    }
    if (hit_btn_col(mx, my, 1)) {
        /* cycle volumes */
        {
            int n, i, cur, next;
            const Volume *v;
            n = fs_volume_count();
            if (n <= 0) {
                return;
            }
            cur = fs_volume_of(ui->picker.dir);
            next = 0;
            for (i = 0; i < n; i++) {
                v = fs_volume_at(i);
                if (v && v->letter == cur) {
                    next = (i + 1) % n;
                    break;
                }
            }
            v = fs_volume_at(next);
            if (v) {
                strncpy(ui->picker.dir, v->root, FS_PATH_N - 1);
                reload_pick();
            }
        }
        return;
    }
    if (hit_btn_col(mx, my, 2)) {
        if (ui->picker.save_mode == 1) {
            if (ui->picker.filename[0] == '\0') {
                plat_beep();
                return;
            }
            if (fs_join(g_pick_out, (int)sizeof(g_pick_out), ui->picker.dir,
                        ui->picker.filename) == 0) {
                g_pick_result = 1;
            }
            return;
        }
        enter_sel();
        return;
    }
    if (hit_btn_col(mx, my, 3)) {
        g_pick_result = -1;
        return;
    }
    if (hit_btn_col(mx, my, 4)) {
        if (fs_parent(ui->picker.dir, parent, (int)sizeof(parent)) == 0) {
            if (plat_pathcasecmp(parent, ui->picker.dir) == 0) {
                plat_beep();
            } else {
                strncpy(ui->picker.dir, parent, FS_PATH_N - 1);
                reload_pick();
            }
        }
        return;
    }
    lx = x + 16;
    ly = y + 40;
    lw = w - 16 - 16 - UI_PICKER_BTN_W - 16;
    lh = h - 40 - 16;
    if (ui_in_rect(mx, my, lx, ly, lw, lh) && g_pick_model) {
        vis = lh / UI_PICKER_LIST_H;
        row = ui->picker.list_top + (my - ly) / UI_PICKER_LIST_H;
        if (row >= 0 && row < g_pick_model->n && row < ui->picker.list_top + vis) {
            if (row == ui->picker.list_sel) {
                enter_sel();
            } else {
                ui->picker.list_sel = row;
                ui_mark_dirty();
            }
        }
    }
}

int
ui_pick_folder(char *out, int n)
{
    UiState *ui;
    GrEvent ev;
    ui = ui_get();
    memset(&ui->picker, 0, sizeof(ui->picker));
    strcpy(ui->picker.dir, "C:/");
    if (ui->active_win >= 0
        && ui->windows[ui->active_win].kind == UI_WK_FOLDER
        && ui->windows[ui->active_win].model) {
        FolderModel *fm = (FolderModel *)ui->windows[ui->active_win].model;
        strncpy(ui->picker.dir, fm->path, FS_PATH_N - 1);
    }
    ui->picker.save_mode = 2;
    ui->picker_open = 1;
    g_pick_result = 0;
    g_pick_out[0] = '\0';
    reload_pick();
    ui_frame();
    while (g_pick_result == 0) {
        GrEventWait(&ev);
        if (ev.type == GREV_KEY) {
            if (ev.p1 == GrKey_Escape || ev.p1 == 27) {
                g_pick_result = -1;
            } else if (ev.p1 == GrKey_Return) {
                enter_sel();
            } else if (ev.p1 == GrKey_Up && g_pick_model && ui->picker.list_sel > 0) {
                ui->picker.list_sel--;
                ui_mark_dirty();
            } else if (ev.p1 == GrKey_Down && g_pick_model
                       && ui->picker.list_sel + 1 < g_pick_model->n) {
                ui->picker.list_sel++;
                ui_mark_dirty();
            }
        } else if (ev.type == GREV_MOUSE && ev.p1 == GRMOUSE_LB_PRESSED) {
            picker_click((int)ev.p2, (int)ev.p3);
        } else if (ev.type == GREV_WMEND) {
            g_pick_result = -1;
        }
        ui_frame();
    }
    ui->picker_open = 0;
    if (g_pick_model) {
        fs_model_release(g_pick_model);
        g_pick_model = NULL;
    }
    ui_mark_dirty();
    ui_frame();
    if (g_pick_result == 1 && out && n > 0) {
        strncpy(out, g_pick_out, (size_t)n - 1);
        out[n - 1] = '\0';
        return 1;
    }
    return 0;
}

static int
pick_run(char *out, int n, int mode, const char *defname)
{
    UiState *ui;
    GrEvent ev;
    ui = ui_get();
    memset(&ui->picker, 0, sizeof(ui->picker));
    strcpy(ui->picker.dir, "C:/");
    if (ui->active_win >= 0 && ui->windows[ui->active_win].kind == UI_WK_FOLDER
        && ui->windows[ui->active_win].model) {
        FolderModel *fm = (FolderModel *)ui->windows[ui->active_win].model;
        strncpy(ui->picker.dir, fm->path, FS_PATH_N - 1);
    }
    ui->picker.save_mode = mode;
    if (defname) {
        strncpy(ui->picker.filename, defname, UI_FIELD_N - 1);
    } else if (mode == 1) {
        strcpy(ui->picker.filename, "UNTITLED.TXT");
    }
    ui->picker_open = 1;
    g_pick_result = 0;
    g_pick_out[0] = '\0';
    reload_pick();
    ui_frame();
    while (g_pick_result == 0) {
        GrEventWait(&ev);
        if (ev.type == GREV_KEY) {
            if (ev.p1 == GrKey_Escape || ev.p1 == 27) {
                g_pick_result = -1;
            } else if (ev.p1 == GrKey_Return) {
                if (mode == 1) {
                    if (ui->picker.filename[0]
                        && fs_join(g_pick_out, (int)sizeof(g_pick_out),
                                   ui->picker.dir, ui->picker.filename) == 0) {
                        g_pick_result = 1;
                    }
                } else {
                    enter_sel();
                }
            } else if (ev.p1 == GrKey_Up && g_pick_model && ui->picker.list_sel > 0) {
                ui->picker.list_sel--;
                ui_mark_dirty();
            } else if (ev.p1 == GrKey_Down && g_pick_model
                       && ui->picker.list_sel + 1 < g_pick_model->n) {
                ui->picker.list_sel++;
                ui_mark_dirty();
            } else if (mode == 1 && ev.p1 == GrKey_BackSpace) {
                int L = (int)strlen(ui->picker.filename);
                if (L > 0) {
                    ui->picker.filename[L - 1] = '\0';
                    ui_mark_dirty();
                }
            } else if (mode == 1 && ev.p1 >= 0x20 && ev.p1 <= 0x7E) {
                int L = (int)strlen(ui->picker.filename);
                if (L < 12) {
                    ui->picker.filename[L] = (char)ev.p1;
                    ui->picker.filename[L + 1] = '\0';
                    ui_mark_dirty();
                }
            }
        } else if (ev.type == GREV_MOUSE && ev.p1 == GRMOUSE_LB_PRESSED) {
            picker_click((int)ev.p2, (int)ev.p3);
        } else if (ev.type == GREV_WMEND) {
            g_pick_result = -1;
        }
        ui_frame();
    }
    ui->picker_open = 0;
    if (g_pick_model) {
        fs_model_release(g_pick_model);
        g_pick_model = NULL;
    }
    ui_mark_dirty();
    ui_frame();
    if (g_pick_result == 1 && out && n > 0) {
        strncpy(out, g_pick_out, (size_t)n - 1);
        out[n - 1] = '\0';
        return 1;
    }
    return 0;
}

int
ui_pick_file(char *out, int n)
{
    return pick_run(out, n, 0, NULL);
}

int
ui_pick_save(char *out, int n, const char *defname)
{
    return pick_run(out, n, 1, defname);
}
