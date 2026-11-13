#include "res/resources.h"
#include "fileui/fileui.h"
#include "app/window.h"
#include "help/window.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __DJGPP__
#include <conio.h>
#endif

#include <mgrx.h>
#include <mgrxkeys.h>

#include "app/types.h"
#include "fs/fs.h"
#include "install/install.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "ui/finderui.h"
#include "install_icon.h"
#include "license_text.h"

/* gfx/icons/install.png. Linked only into the installer. */
static const UiIcon ic_install = {
    "install", finder_icon_install, finder_icon_install_16
};

#define INST_W    420
#define INST_H    360
#define INST_FINISHED_H 180
#define INST_PAD  12
#define INST_ROW  16

enum {
    HIT_NONE = 0,
    HIT_CANCEL,
    HIT_INSTALL,
    HIT_BACK,
    HIT_SCROLL,
    HIT_FIELD,
    HIT_ROW
};

enum { PAGE_LICENSE, PAGE_LOCATION, PAGE_FINISHED };

static int g_page;
static int g_license_top;
static int g_scroll_drag;
static int g_scroll_offset;
static int g_quit;
static int g_busy;
static int g_hit;
static int g_over;
static int g_sel;
static int g_top;
static int g_n;
static char g_letters[FS_MAX_VOLS];
static long g_last_click;
static int g_last_row;
#define INSTALL_FIELD_N 13
static char g_name[INSTALL_FIELD_N];
static UiTextField g_field;
static int g_installed;
static int g_inst_letter;
static char g_inst_name[INSTALL_FIELD_N];

typedef struct {
    int cx, cy, cw, ch;
    int label_x, label_y;
    int field_x, field_y, field_w, field_h;
    int list_x, list_y, list_w, list_h, vis;
    int cancel_x, cancel_y, cancel_w;
    int inst_x, inst_y, inst_w;
    int footer_y;
    int icon_x, icon_y;
    int back_x, back_w;
    int lic_x, lic_y, lic_w, lic_h, lic_vis, lic_cols;
} Lay;

static int
win_index(const UiWindow *w)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (&ui->windows[i] == w) {
            return i;
        }
    }
    return -1;
}

static int
btn_w(const char *label)
{
    int w;

    w = ui_text_width(label) + 16;
    if (w < UI_BTN_W) {
        w = UI_BTN_W;
    }
    return w;
}

static void
lay_of(const UiWindow *w, Lay *L)
{
    int text_h, y, btn_y, right, band;

    memset(L, 0, sizeof(*L));
    ui_window_content_rect(w, &L->cx, &L->cy, &L->cw, &L->ch);
    text_h = ui_text_height();
    L->field_h = UI_FIELD_H;
    L->field_y = L->cy + INST_PAD + text_h + 6;
    /* One icon beside the title line and the folder field. */
    band = (L->field_y + L->field_h) - (L->cy + INST_PAD);
    L->icon_x = L->cx + INST_PAD;
    L->icon_y = L->cy + INST_PAD;
    if (band > ICON_SIZE) {
        L->icon_y += (band - ICON_SIZE) / 2;
    }
    L->label_x = L->icon_x + ICON_SIZE + 8;
    L->label_y = L->field_y + (L->field_h - text_h) / 2;
    L->field_x = L->label_x + ui_text_width("Folder:") + 8;
    right = L->cx + L->cw - INST_PAD;
    L->field_w = right - L->field_x;
    if (L->field_w < 8) {
        L->field_w = 8;
    }
    y = L->field_y + L->field_h + 8;
    L->footer_y = L->cy + L->ch - INST_PAD - UI_DEFAULT_RING - UI_BTN_H - 8;
    btn_y = L->footer_y + 1
          + (L->cy + L->ch - L->footer_y - 1 - UI_BTN_H) / 2;
    L->list_x = L->cx + INST_PAD;
    L->list_y = y;
    L->list_w = L->cw - 2 * INST_PAD;
    L->list_h = L->footer_y - 8 - L->list_y;
    if (L->list_w < 40) {
        L->list_w = 40;
    }
    if (L->list_h < INST_ROW + 2) {
        L->list_h = INST_ROW + 2;
    }
    L->vis = (L->list_h - 2) / INST_ROW;
    if (L->vis < 1) {
        L->vis = 1;
    }
    L->cancel_w = btn_w("Cancel");
    L->inst_w = btn_w(g_page == PAGE_LOCATION ? "Install" :
                       g_page == PAGE_FINISHED ? "Done" : "Next");
    L->cancel_x = L->cx + INST_PAD;
    L->cancel_y = btn_y;
    L->inst_x = L->cx + L->cw - INST_PAD - UI_DEFAULT_RING - L->inst_w;
    L->inst_y = btn_y;
    L->back_w = btn_w("Back");
    L->back_x = L->inst_x - 12 - L->back_w;
    L->lic_x = L->cx + INST_PAD;
    L->lic_y = L->cy + INST_PAD + text_h + 8;
    L->lic_w = L->cw - 2 * INST_PAD;
    L->lic_h = L->footer_y - 8 - L->lic_y;
    L->lic_vis = (L->lic_h - 8) / 14;
    L->lic_cols = (L->lic_w - UI_SCROLL_W - 8) / 8;
}

/* Word-wrap the compiled license without dropping characters. */
static const char *
license_line(const char *s, int cols, char *line)
{
    int n, end, space;

    n = 0;
    space = -1;
    while (s[n] != '\0' && s[n] != '\n' && n < cols) {
        if (s[n] == ' ') {
            space = n;
        }
        n++;
    }
    end = n;
    if (n == cols && s[n] != '\0' && s[n] != '\n' && space > 0) {
        end = space;
        n = space + 1;
    } else if (s[n] == '\n') {
        n++;
    }
    if (line != NULL) {
        memcpy(line, s, (size_t)end);
        line[end] = '\0';
    }
    return s + n;
}

static int
license_rows(const Lay *L)
{
    const char *s;
    int rows;

    rows = 0;
    for (s = g_license_text; *s != '\0'; rows++) {
        s = license_line(s, L->lic_cols, NULL);
    }
    return rows;
}

static void
license_scroll(const Lay *L, int top)
{
    int maxs;

    maxs = license_rows(L) - L->lic_vis;
    if (maxs < 0) {
        maxs = 0;
    }
    g_license_top = plat_clamp_int(top, 0, maxs);
    ui_mark_dirty();
}

static void
set_page(UiWindow *w, int page)
{
    if (page == PAGE_FINISHED) {
        w->h = INST_FINISHED_H;
        w->min_h = INST_FINISHED_H;
        w->y = (UI_SCREEN_H - w->h) / 2;
    }
    g_page = page;
    g_hit = HIT_NONE;
    g_over = 0;
    g_last_row = -1;
    g_last_click = 0;
    ui_get()->tracking = UI_TRACK_NONE;
    ui_get()->btn_press = 0;
    ui_mark_dirty();
}

static void
reveal(int vis)
{
    if (vis < 1) {
        vis = 1;
    }
    if (g_n <= 0) {
        g_sel = -1;
        g_top = 0;
        return;
    }
    if (g_sel < 0) {
        g_sel = 0;
    }
    if (g_sel >= g_n) {
        g_sel = g_n - 1;
    }
    if (g_sel < g_top) {
        g_top = g_sel;
    }
    if (g_sel >= g_top + vis) {
        g_top = g_sel - vis + 1;
    }
    if (g_top < 0) {
        g_top = 0;
    }
    if (g_n <= vis) {
        g_top = 0;
    } else if (g_top > g_n - vis) {
        g_top = g_n - vis;
    }
}

static void
disk_caption(int letter, char *out, int n)
{
    const Volume *v;
    int i, ch;

    if (out == NULL || n < 3) {
        return;
    }
    ch = letter;
    if (ch >= 'a' && ch <= 'z') {
        ch = ch - 'a' + 'A';
    }
    out[0] = (char)ch;
    out[1] = ':';
    out[2] = '\0';
    v = fs_volume_letter(letter);
    if (v == NULL || v->label[0] == '\0' || n < 7) {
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

static void
disk_free(int letter, char *out, int n)
{
    const Volume *v;
    char kb[32];

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    v = fs_volume_letter(letter);
    if (v == NULL) {
        return;
    }
    fs_format_k(v->free_k, kb, (int)sizeof(kb));
    if ((int)strlen(kb) + 6 >= n) {
        return;
    }
    sprintf(out, "%s free", kb);
}

static int
row_at(const Lay *L, int mx, int my)
{
    int row, idx;

    if (g_n <= 0 || !ui_in_rect(mx, my, L->list_x, L->list_y, L->list_w, L->list_h)) {
        return -1;
    }
    row = (my - (L->list_y + 1)) / INST_ROW;
    if (row < 0 || row >= L->vis) {
        return -1;
    }
    idx = g_top + row;
    if (idx < 0 || idx >= g_n) {
        return -1;
    }
    return idx;
}

static int
hit_test(const UiWindow *w, int mx, int my)
{
    Lay L;

    lay_of(w, &L);
    if (g_page != PAGE_FINISHED
        && ui_in_rect(mx, my, L.cancel_x, L.cancel_y, L.cancel_w, UI_BTN_H)) {
        return HIT_CANCEL;
    }
    if (ui_in_rect(mx, my, L.inst_x, L.inst_y, L.inst_w, UI_BTN_H)) {
        return HIT_INSTALL;
    }
    if (g_page == PAGE_LOCATION
        && ui_in_rect(mx, my, L.back_x, L.inst_y, L.back_w, UI_BTN_H)) {
        return HIT_BACK;
    }
    if (g_page == PAGE_LICENSE
        && ui_in_rect(mx, my, L.lic_x + L.lic_w - UI_SCROLL_W,
                      L.lic_y, UI_SCROLL_W, L.lic_h)) {
        return HIT_SCROLL;
    }
    if (g_page != PAGE_LOCATION) {
        return HIT_NONE;
    }
    if (ui_in_rect(mx, my, L.label_x, L.field_y,
                   (L.field_x + L.field_w) - L.label_x, L.field_h)) {
        return HIT_FIELD;
    }
    if (row_at(&L, mx, my) >= 0) {
        return HIT_ROW;
    }
    return HIT_NONE;
}

static int
install_ibeam(UiWindow *w, int mx, int my)
{
    Lay L;

    if (g_page != PAGE_LOCATION) {
        return 0;
    }
    if (g_hit == HIT_FIELD && ui_get()->tracking == UI_TRACK_BTN
        && ui_get()->track_win == win_index(w)) {
        return 1;
    }
    lay_of(w, &L);
    return ui_in_rect(mx, my, L.field_x, L.field_y, L.field_w, L.field_h);
}

static void
draw_location(UiWindow *w)
{
    Lay L;
    int i, idx, iy, letter;
    int text_right, free_w;
    char cap[64], freeb[32];
    GrColor fg, bg;
    const UiIcon *ic;

    lay_of(w, &L);
    reveal(L.vis);
    ui_icon_blit(L.icon_x, L.icon_y, &ic_install, 0);
    ui_text(L.label_x, L.cy + INST_PAD,
            "Copy DOS Finder onto a hard disk.", GrBlack(), GrWhite());
    ui_text(L.label_x, L.label_y, "Folder:", GrBlack(), GrWhite());
    ui_field_draw(L.field_x, L.field_y, L.field_w, L.field_h, g_name, &g_field);

    ui_fill_white(L.list_x, L.list_y, L.list_x + L.list_w - 1,
                  L.list_y + L.list_h - 1);
    GrBox(L.list_x, L.list_y, L.list_x + L.list_w - 1,
          L.list_y + L.list_h - 1, GrBlack());
    ic = icon_disk();
    for (i = 0; i < L.vis; i++) {
        idx = g_top + i;
        if (idx >= g_n) {
            break;
        }
        iy = L.list_y + 1 + i * INST_ROW;
        letter = g_letters[idx];
        disk_caption(letter, cap, (int)sizeof(cap));
        disk_free(letter, freeb, (int)sizeof(freeb));
        if (idx == g_sel && !g_field.focused) {
            ui_fill_black(L.list_x + 1, iy, L.list_x + L.list_w - 2,
                          iy + INST_ROW - 1);
            fg = GrWhite();
            bg = GrBlack();
        } else {
            fg = GrBlack();
            bg = GrWhite();
        }
        ui_icon_blit16(L.list_x + 4, iy, ic, idx == g_sel && !g_field.focused);
        free_w = freeb[0] != '\0' ? ui_text_width(freeb) : 0;
        text_right = L.list_x + L.list_w - 6 - free_w;
        if (free_w > 0) {
            text_right -= 8;
        }
        if (text_right < L.list_x + 22) {
            text_right = L.list_x + 22;
        }
        GrSetClipBox(L.list_x + 22, iy, text_right, iy + INST_ROW - 1);
        ui_text(L.list_x + 22, iy + 1, cap, fg, bg);
        GrSetClipBox(L.cx, L.cy, L.cx + L.cw - 1, L.cy + L.ch - 1);
        if (free_w > 0) {
            ui_text(L.list_x + L.list_w - 6 - free_w, iy + 1, freeb, fg, bg);
        }
    }

}

static void
draw_install(UiWindow *w)
{
    Lay L;
    const char *s;
    char line[128];
    int row, y;

    lay_of(w, &L);
    if (g_page == PAGE_LOCATION) {
        draw_location(w);
    } else if (g_page == PAGE_LICENSE) {
        ui_text(L.lic_x, L.cy + INST_PAD, "License", GrBlack(), GrWhite());
        GrBox(L.lic_x, L.lic_y, L.lic_x + L.lic_w - 1,
              L.lic_y + L.lic_h - 1, GrBlack());
        s = g_license_text;
        row = 0;
        y = L.lic_y + 4;
        while (*s != '\0' && row < g_license_top + L.lic_vis) {
            s = license_line(s, L.lic_cols, line);
            if (row >= g_license_top) {
                ui_text_font(&GrFont_PC8x14, L.lic_x + 4, y, line,
                             GrBlack(), GrWhite());
                y += 14;
            }
            row++;
        }
        ui_draw_vscroll(L.lic_x + L.lic_w - UI_SCROLL_W, L.lic_y,
                         L.lic_h, g_license_top, L.lic_vis,
                         license_rows(&L), 0);
    } else {
        ui_icon_blit(L.icon_x, L.icon_y, &ic_install, 0);
        sprintf(line, "DOS Finder is installed on %c:", g_inst_letter);
        ui_text(L.label_x, L.cy + INST_PAD, line, GrBlack(), GrWhite());
        sprintf(line, "in the %s folder.", g_inst_name);
        ui_text(L.label_x, L.cy + INST_PAD + 18, line, GrBlack(), GrWhite());
        ui_text(L.label_x, L.cy + INST_PAD + 48,
                "At the DOS prompt, type:", GrBlack(), GrWhite());
        sprintf(line, "%c:\\%s\\FINDER", g_inst_letter, g_inst_name);
        ui_text(L.label_x, L.cy + INST_PAD + 66, line, GrBlack(), GrWhite());
    }
    GrLine(L.cx, L.footer_y, L.cx + L.cw - 1, L.footer_y, GrBlack());
    if (g_page != PAGE_FINISHED) {
        ui_draw_button(L.cancel_x, L.cancel_y, L.cancel_w, UI_BTN_H, "Cancel",
                       g_hit == HIT_CANCEL && g_over, 0);
    }
    if (g_page == PAGE_LOCATION) {
        ui_draw_button(L.back_x, L.inst_y, L.back_w, UI_BTN_H, "Back",
                       g_hit == HIT_BACK && g_over, 0);
    }
    ui_draw_button(L.inst_x, L.inst_y, L.inst_w, UI_BTN_H,
                   g_page == PAGE_LOCATION ? "Install" :
                   g_page == PAGE_FINISHED ? "Done" : "Next",
                   g_hit == HIT_INSTALL && g_over, 1);
}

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
    fileui_progress_discover(title, path, nfiles, ndirs);
}

static void
hook_begin(void *ctx, const char *title, unsigned long total)
{
    (void)ctx;
    fileui_progress_begin(title, total);
}

static void
hook_update(void *ctx, const char *src, const char *dest, unsigned long done,
            unsigned long total, unsigned long n_done, unsigned long n_total)
{
    (void)ctx;
    fileui_progress_update(src, dest, done, total, n_done, n_total);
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

static FsHooks
copy_hooks(void)
{
    FsHooks h;

    memset(&h, 0, sizeof(h));
    h.pump = hook_pump;
    h.discover = hook_discover;
    h.begin = hook_begin;
    h.update = hook_update;
    h.end = hook_end;
    h.blocking = hook_blocking;
    /* The Replace confirm already ran. Do not ask again per file. */
    return h;
}

static void
report_copy(UiWindow *w, int letter, const char *folder, int e, const char *missing)
{
    char msg[UI_MSG_N];

    if (folder == NULL || folder[0] == '\0') {
        folder = INSTALL_FOLDER;
    }
    if (e == 0) {
        g_installed = 1;
        g_inst_letter = letter;
        strncpy(g_inst_name, folder, sizeof(g_inst_name) - 1);
        g_inst_name[sizeof(g_inst_name) - 1] = '\0';
        set_page(w, PAGE_FINISHED);
        return;
    }
    if (e == FS_ERR_CANCEL) {
        ui_alert("Install was cancelled.");
        return;
    }
    if (e == FS_ERR_SELF) {
        ui_error("DOS Finder is already in that folder.");
        return;
    }
    if (e == ENOTDIR) {
        sprintf(msg, "%s on that disk is a file, not a folder.", folder);
        ui_error(msg);
        return;
    }
    if (e == ENOENT) {
        sprintf(msg, "%s was not found next to the installer.",
                (missing != NULL && missing[0] != '\0') ? missing : "A file");
        ui_error(msg);
        return;
    }
    if (e == EINVAL) {
        ui_error("Choose a hard disk.");
        return;
    }
    ui_error(fs_err_text(e));
}

static void
do_install(UiWindow *w)
{
    UiState *ui;
    FsHooks h;
    char missing[INSTALL_NAME_N];
    char msg[UI_MSG_N];
    int letter, e;

    if (g_page != PAGE_LOCATION || g_busy || g_sel < 0 || g_sel >= g_n) {
        return;
    }
    if (!fs_valid_83(g_name)) {
        plat_beep();
        return;
    }
    g_busy = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_NONE;
    ui->btn_press = 0;
    g_hit = HIT_NONE;
    g_over = 0;
    letter = (unsigned char)g_letters[g_sel];
    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    if (install_has_finder(letter, g_name)) {
        sprintf(msg, "A copy of DOS Finder is already in %s on %c:. Replace it?",
                g_name, letter);
        if (ui_confirm(msg, "Cancel", "Replace") != 2) {
            g_busy = 0;
            ui_mark_dirty();
            return;
        }
    }
    h = copy_hooks();
    missing[0] = '\0';
    e = install_copy(NULL, letter, g_name, &h, missing, (int)sizeof(missing));
    plat_log("Install %c:/%s: error %d (%s)",
             letter, g_name, e, e != 0 ? fs_err_text(e) : "ok");
    report_copy(w, letter, g_name, e, missing);
    g_busy = 0;
    ui_mark_dirty();
}

static int
confirm_quit(void)
{
    if (!g_installed &&
        ui_confirm("Cancel installation and quit?", "No", "Yes") != 2) {
        return 0;
    }
    g_quit = 1;
    return 1;
}

static void
quit_install(UiWindow *w)
{
    if (confirm_quit()) {
        ui_window_destroy(win_index(w));
    }
}

static void
next_page(UiWindow *w)
{
    if (g_page == PAGE_LICENSE) {
        set_page(w, g_page + 1);
    } else if (g_page == PAGE_LOCATION) {
        do_install(w);
    } else {
        quit_install(w);
    }
}

static void
on_press(UiWindow *w, int mx, int my, long t)
{
    UiState *ui;
    Lay L;
    int hit, row, track, thumb, pos, sy;

    if (g_busy) {
        return;
    }
    lay_of(w, &L);
    hit = hit_test(w, mx, my);
    row = g_page == PAGE_LOCATION ? row_at(&L, mx, my) : -1;
    if (hit == HIT_SCROLL) {
        track = L.lic_h - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, L.lic_vis, license_rows(&L));
        pos = ui_thumb_pos(track, thumb, g_license_top,
                           L.lic_vis, license_rows(&L));
        sy = L.lic_y + UI_ARROW + pos;
        g_scroll_drag = my >= sy && my < sy + thumb;
        g_scroll_offset = my - sy;
        if (!g_scroll_drag) {
            license_scroll(&L, g_license_top +
                           (my < L.lic_y + UI_ARROW ? -1 :
                            my >= L.lic_y + L.lic_h - UI_ARROW ? 1 :
                            my < sy ? -L.lic_vis : L.lic_vis));
        }
        g_hit = HIT_SCROLL;
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = win_index(w);
        return;
    }
    if (hit == HIT_FIELD) {
        g_last_row = -1;
        g_hit = HIT_FIELD;
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = win_index(w);
        if (ui_in_rect(mx, my, L.field_x, L.field_y, L.field_w, L.field_h)) {
            ui_field_press(g_name, &g_field, mx, my,
                           ui_field_text_x(L.field_x), t, 0);
        } else {
            char tmp[INSTALL_FIELD_N];

            memcpy(tmp, g_name, sizeof(tmp));
            fileui_field_short_set(g_name, &g_field, tmp, 1);
        }
        ui_mark_dirty();
        return;
    }
    if (hit == HIT_ROW && row >= 0) {
        g_field.focused = 0;
        if (row == g_sel && g_last_row == row
            && t - g_last_click < (long)ui_dblclick_ms()
            && t >= g_last_click) {
            g_last_click = 0;
            g_last_row = -1;
            do_install(w);
            return;
        }
        g_sel = row;
        g_last_row = row;
        g_last_click = t;
        reveal(L.vis);
        ui_mark_dirty();
        return;
    }
    if (g_page == PAGE_LOCATION && g_field.focused) {
        g_field.focused = 0;
        ui_mark_dirty();
    }
    if (hit != HIT_CANCEL && hit != HIT_INSTALL && hit != HIT_BACK) {
        return;
    }
    g_hit = hit;
    g_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);
    ui_mark_dirty();
}

static void
on_move(UiWindow *w, int mx, int my)
{
    Lay L;
    int hit, track, thumb, range, maxs;

    if (g_hit == HIT_SCROLL) {
        if (g_scroll_drag) {
            lay_of(w, &L);
            track = L.lic_h - 2 * UI_ARROW;
            thumb = ui_thumb_len(track, L.lic_vis, license_rows(&L));
            range = track - thumb;
            maxs = license_rows(&L) - L.lic_vis;
            if (range > 0 && maxs > 0) {
                license_scroll(&L, (int)((long)(my - L.lic_y - UI_ARROW
                                - g_scroll_offset) * maxs / range));
            }
        }
        return;
    }
    if (g_hit == HIT_FIELD) {
        lay_of(w, &L);
        ui_field_drag(g_name, &g_field, mx, ui_field_text_x(L.field_x));
        return;
    }
    if (g_hit != HIT_CANCEL && g_hit != HIT_INSTALL && g_hit != HIT_BACK) {
        return;
    }
    hit = hit_test(w, mx, my);
    g_over = (hit == g_hit);
    ui_mark_dirty();
}

static void
on_release(UiWindow *w, int mx, int my)
{
    int which, hit;

    which = g_hit;
    g_hit = HIT_NONE;
    g_over = 0;
    hit = hit_test(w, mx, my);
    ui_mark_dirty();
    if (hit != which) {
        return;
    }
    if (which == HIT_CANCEL) {
        quit_install(w);
    } else if (which == HIT_BACK) {
        set_page(w, g_page - 1);
    } else if (which == HIT_INSTALL) {
        next_page(w);
    }
}

static int
key_is_tab(long k)
{
    return k == '\t' || k == GrKey_Tab;
}

static void
focus_field(void)
{
    if (g_field.focused) {
        return;
    }
    g_field.focused = 1;
    ui_mark_dirty();
}

static void
focus_list(void)
{
    if (!g_field.focused) {
        return;
    }
    g_field.focused = 0;
    ui_mark_dirty();
}

static int
install_event(UiWindow *w, GrEvent *ev)
{
    Lay L;
    long k;
    int extend;

    if (ev->type == GREV_KEY) {
        k = ev->p1;
        if (k == GrKey_Escape || k == 27) {
            quit_install(w);
            return 1;
        }
        if (k == GrKey_Return || k == '\n' || k == '\r') {
            next_page(w);
            return 1;
        }
        if (g_page == PAGE_LICENSE) {
            lay_of(w, &L);
            if (k == GrKey_Up) {
                license_scroll(&L, g_license_top - 1);
            } else if (k == GrKey_Down) {
                license_scroll(&L, g_license_top + 1);
            } else if (k == GrKey_PageUp) {
                license_scroll(&L, g_license_top - L.lic_vis);
            } else if (k == GrKey_PageDown || k == ' ') {
                license_scroll(&L, g_license_top + L.lic_vis);
            } else if (k == GrKey_Home) {
                license_scroll(&L, 0);
            } else if (k == GrKey_End) {
                license_scroll(&L, license_rows(&L));
            }
            return 1;
        }
        if (g_page != PAGE_LOCATION) {
            return 1;
        }
        /* Two controls. Tab and Shift+Tab switch either way. */
        if (key_is_tab(k) || k == GrKey_BackTab) {
            if (g_field.focused) {
                focus_list();
            } else {
                focus_field();
            }
            return 1;
        }
        if (g_field.focused) {
            if (ev->p2 != GRKEY_KEYCODE && ev->p2 > 1) {
                return 1;
            }
            extend = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
            k = ui_field_map_nav(ev->p1, &extend);
            if (ui_field_key(g_name, &g_field, k, extend)) {
                ui_mark_dirty();
                return 1;
            }
            /* Down leaves for the list. Up does not change the drive. */
            if (k == GrKey_Down) {
                focus_list();
            }
            return 1;
        }
        lay_of(w, &L);
        if (k == GrKey_Up) {
            if (g_sel > 0) {
                g_sel--;
                reveal(L.vis);
                ui_mark_dirty();
            } else {
                focus_field();
            }
            return 1;
        }
        if (k == GrKey_Down && g_sel + 1 < g_n) {
            g_sel++;
            reveal(L.vis);
            ui_mark_dirty();
            return 1;
        }
        if (k == GrKey_Home && g_n > 0) {
            g_sel = 0;
            reveal(L.vis);
            ui_mark_dirty();
            return 1;
        }
        if (k == GrKey_End && g_n > 0) {
            g_sel = g_n - 1;
            reveal(L.vis);
            ui_mark_dirty();
            return 1;
        }
        return 0;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        on_press(w, (int)ev->p2, (int)ev->p3, ev->time);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        on_release(w, (int)ev->p2, (int)ev->p3);
        return 1;
    }
    if (ev->type == GREV_MMOVE) {
        on_move(w, (int)ev->p2, (int)ev->p3);
        return 1;
    }
    return 0;
}

static int
install_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    Lay L;

    (void)mx;
    (void)my;
    (void)dx;
    if (g_page != PAGE_LICENSE || dy == 0) {
        return 1;
    }
    lay_of(w, &L);
    license_scroll(&L, g_license_top + 3 * dy);
    return 1;
}

static int
install_close(UiWindow *w)
{
    (void)w;
    return confirm_quit();
}

static int
open_install(void)
{
    UiWindow *w;
    int idx, x, y;

    g_page = PAGE_LICENSE;
    g_license_top = 0;
    g_n = install_hard_disks(g_letters, FS_MAX_VOLS);
    g_sel = g_n > 0 ? 0 : -1;
    g_top = 0;
    g_last_row = -1;
    g_last_click = 0;
    memset(&g_field, 0, sizeof(g_field));
    fileui_field_short_set(g_name, &g_field, INSTALL_FOLDER, 1);
    x = (UI_SCREEN_W - INST_W) / 2;
    y = (UI_SCREEN_H - INST_H) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = app_window_create(UI_WK_DIALOG, "Install DOS Finder",
                           x, y, INST_W, INST_H);
    if (idx < 0) {
        return -1;
    }
    w = &ui_get()->windows[idx];
    w->min_w = INST_W;
    w->min_h = INST_H;
    w->draw_content = draw_install;
    w->event_content = install_event;
    w->on_wheel = install_wheel;
    w->ibeam_at = install_ibeam;
    w->close_query = install_close;
    ui_mark_dirty();
    return idx;
}

static void
shutdown_gfx(void)
{
    ui_shutdown();
    GrMouseEraseCursor();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
}

static void
console_write(const char *s)
{
#ifdef __DJGPP__
    /* BIOS console, not stdout. stdout is wiped with the mode restore. */
    cputs(s);
#else
    fputs(s, stdout);
#endif
}

/* MGRX's atexit handler restores the DOS text mode and clears the screen
 * after main returns. This must be registered before GrSetDriver so it
 * runs after that clear. */
static void
print_run_hint(void)
{
    char line[80];

    if (!g_installed || g_inst_name[0] == '\0') {
        return;
    }
    sprintf(line, "DOS Finder is installed on %c: in the %s folder.",
            g_inst_letter, g_inst_name);
    console_write("\r\n");
    console_write(line);
    console_write("\r\n\r\nAt the DOS prompt, type:\r\n\r\n");
    sprintf(line, "%c:\\%s\\FINDER", g_inst_letter, g_inst_name);
    console_write(line);
    console_write("\r\n\r\n");
    fflush(stdout);
}

static int
alert_stop(const char *msg)
{
    plat_log("installer stopped: %s", msg);
    plat_log("Quit");
    ui_error(msg);
    shutdown_gfx();
    return 1;
}

enum { INSTALL_CMD_QUIT = 1, INSTALL_CMD_HELP };

static void
install_request_quit(void)
{
    confirm_quit();
}

static int
install_shortcut(int key)
{
    if (key == GrKey_Control_Q) return INSTALL_CMD_QUIT;
    if (key == GrKey_F1) return INSTALL_CMD_HELP;
    return 0;
}

static void
install_command(int command)
{
    if (command == INSTALL_CMD_QUIT) {
        install_request_quit();
    } else if (command == INSTALL_CMD_HELP) {
        help_show(HELP_INSTALL, g_page);
    }
}

static int
install_help_event(GrEvent *ev)
{
    if (ui_get()->dialog_open || ui_get()->progress_open) return help_route(ev);
    if (ev->type == GREV_KEY && ev->p1 == GrKey_F1) {
        install_command(INSTALL_CMD_HELP);
        return 1;
    }
    return help_route(ev);
}

static void
install_menus(void)
{
    UiState *ui;
    UiMenu *m;
    UiMenuItem *item;

    ui = ui_get();
    ui->nmenus = 2;
    memset(ui->menus, 0, sizeof(ui->menus));
    m = &ui->menus[0];
    strcpy(m->title, "File");
    m->nitems = 1;
    item = &m->items[0];
    strcpy(item->label, "Exit");
    item->command = INSTALL_CMD_QUIT;
    item->shortcut = GrKey_Control_Q;
    item->shortcut_letter = 'Q';

    m = &ui->menus[1];
    strcpy(m->title, "Help");
    m->nitems = 1;
    item = &m->items[0];
    strcpy(item->label, "Help");
    item->command = INSTALL_CMD_HELP;
    item->shortcut = GrKey_F1;
}

static void
install_ui_handlers(void)
{
    UiHandlers handlers;

    memset(&handlers, 0, sizeof(handlers));
    handlers.request_quit = install_request_quit;
    handlers.shortcut_command = install_shortcut;
    handlers.command = install_command;
    handlers.event_filter = install_help_event;
    ui_set_handlers(&handlers);
    install_menus();
}

int
main(int argc, char **argv)
{
    GrEvent ev;
    UiState *ui;
    char paths[INSTALL_MAX_FILES][FS_PATH_N];
    char names[INSTALL_MAX_FILES][INSTALL_NAME_N];
    char missing[INSTALL_NAME_N];
    char msg[UI_MSG_N];
    int n, result;
    unsigned long started;
    plat_set_exe(argv != NULL ? argv[0] : NULL);
    if (plat_log_requested(argc, argv)) {
        plat_log_open("INSTALL.LOG");
        atexit(plat_log_close);
    }
    started = plat_msec();
    result = fs_init();
    plat_log_step(started, "fs_init: %d", result);
    if (result != 0) {
        plat_log("install: fs_init failed");
        return 1;
    }
    atexit(print_run_hint);
    if (!finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H)) {
        plat_shutdown();
        return 1;
    }
    finder_init_input();
    finder_restore_gfx();
#ifdef __XWIN__
    {
        char wt[] = "Install DOS Finder";
        GrSetWindowTitle(wt);
    }
#endif
    started = plat_msec();
    result = ui_init();
    plat_log_step(started, "ui_init: %s", result ? "ok" : "failed (backbuffer)");
    if (!result) {
        shutdown_gfx();
        return 1;
    }
    install_ui_handlers();
    plat_clip_init();

    {
        char dir[FS_PATH_N], path[FS_PATH_N];
        static const char *files[INSTALL_MAX_FILES] = {
            "FINDER.EXE", "FINDUI.EXE", "CWSDPMI.EXE", "WELCOME.TXT"
        };
        int i;

        if (plat_install_dir(dir, (int)sizeof(dir)) == 0) {
            for (i = 0; i < INSTALL_MAX_FILES; i++) {
                if (fs_join(path, (int)sizeof(path), dir, files[i]) == 0) {
                    plat_log("installer source %s: %s", path,
                             fs_exists(path) ? "found" : "missing");
                }
            }
        }
    }
    n = 0;
    missing[0] = '\0';
    if (install_sources(NULL, paths, names, &n, missing, (int)sizeof(missing))
        != 0) {
        sprintf(msg, "%s was not found next to the installer.",
                missing[0] != '\0' ? missing : "FINDER.EXE");
        return alert_stop(msg);
    }
    result = install_hard_disks(g_letters, FS_MAX_VOLS);
    plat_log("installer: %d hard disks", result);
    if (result <= 0) {
        return alert_stop("There is no hard disk to install on.");
    }
    if (open_install() < 0) {
        shutdown_gfx();
        return 1;
    }
    ui_frame();

    ui = ui_get();
    while (!g_quit) {
        if (ui->dirty || ui_is_tracking()) {
            GrEventRead(&ev);
        } else {
            long wake, rep;

            wake = ui_clock_wake_ms();
            rep = ui_scroll_repeat_ms();
            if (rep >= 0 && (long)(rep - wake) < 0) {
                wake = rep;
            }
            ui_wait_event(&ev, wake);
        }
        if (ev.type != GREV_NULL) {
            ui_dispatch(&ev);
        }
        ui_scroll_repeat_tick();
        if (ui->dirty || ui_is_tracking()) {
            ui_frame();
        }
        ui_clock_refresh();
    }

    if (!g_installed) {
        plat_log("Cancel");
    }
    plat_log("Quit");
    shutdown_gfx();
    return 0;
}
