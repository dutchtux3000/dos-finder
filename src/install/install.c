#include "res/resources.h"
#include "fileui/fileui.h"
#include "shell/window.h"
#include "apps/help/window.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __DJGPP__
#include <conio.h>
#include <crt0.h>
#endif

#include <mgrx.h>
#include <mgrxkeys.h>

#include "shell/switches.h"
#include "shell/types.h"
#include "fs/fs.h"
#include "install/install.h"
#include "platform/memmeter.h"
#include "platform/perf.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "ui/finderui.h"
#include "ui/input_backend.h"
#include "install_icon.h"
#include "license_text.h"

#ifdef __DJGPP__
/* The command line takes literal paths and /?, which DOS can glob. */
char **
__crt0_glob_function(char *arg)
{
    (void)arg;
    return NULL;
}
#endif

/* gfx/icons/install.png. Linked only into the installer. */
static const UiIcon ic_install = {"install", finder_icon_install,
                                  finder_icon_install_16};

#define INST_W    420
#define INST_H    360
#define INST_FINISHED_H 180
#define INST_PAD  12
#define INST_ROW  16
#define INST_LIC_OUTSET 2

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
static int g_focus = HIT_SCROLL;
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
/* Drive-list scrollbar. Separate from the license bar (HIT_SCROLL). */
#define LIST_BAR_UP 1
#define LIST_BAR_DOWN 2
#define LIST_BAR_THUMB 3
#define LIST_BAR_TRACK 4
static int g_list_part;
static int g_list_over;
static int g_list_grab;
static int g_list_hold;
static int g_list_hold_top;
static long g_list_next;
static char g_letters[FS_MAX_VOLS];
static long g_last_click;
static int g_last_row;
#define INSTALL_FIELD_N 13
static char g_name[INSTALL_FIELD_N];
static UiTextField g_field;
static int g_installed;
static char g_inst_path[FS_PATH_N];
#define INSTALL_COMMAND_N (FS_PATH_N + sizeof("/FINDER") + 2)

static void
dos_path(char *out, const char *path)
{
    for (; *path; path++, out++) {
        *out = *path == '/' ? '\\' : *path;
    }
    *out = '\0';
}

static void
run_command(char command[INSTALL_COMMAND_N], const char *dest)
{
    char path[FS_PATH_N];
    const char *quote;

    dos_path(path, dest);
    quote = strchr(path, ' ') != NULL ? "\"" : "";
    sprintf(command, "%s%s\\FINDER%s", quote, path, quote);
}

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
    btn_y = L->footer_y + 1 + (L->cy + L->ch - L->footer_y - 1 - UI_BTN_H) / 2;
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
    L->inst_w = btn_w(g_page == PAGE_LOCATION   ? "Install"
                      : g_page == PAGE_FINISHED ? "Done"
                                                : "Next");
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

/* A full ui_mark_dirty banks the whole VGA frame. Repaint the control. */
static int
clip_hits(int x, int y, int w, int h)
{
    if (w < 1 || h < 1) {
        return 0;
    }
    return ui_clip_hits(x, y, x + w - 1, y + h - 1);
}

static void
inval_box(int x, int y, int w, int h)
{
    if (w > 0 && h > 0) {
        ui_invalidate(x, y, w, h);
    }
}

static void
inval_license(const Lay *L)
{
    inval_box(L->lic_x - INST_LIC_OUTSET, L->lic_y - INST_LIC_OUTSET,
              L->lic_w + 2 * INST_LIC_OUTSET, L->lic_h + 2 * INST_LIC_OUTSET);
}

static void
inval_field(const Lay *L)
{
    inval_box(L->field_x, L->field_y, L->field_w, L->field_h);
}

static void
inval_list(const Lay *L)
{
    inval_box(L->list_x, L->list_y, L->list_w, L->list_h);
}

static void
inval_row(const Lay *L, int idx)
{
    int slot, y;

    if (idx < g_top || idx >= g_top + L->vis) {
        return;
    }
    slot = idx - g_top;
    y = L->list_y + 1 + slot * INST_ROW;
    inval_box(L->list_x, y, L->list_w, INST_ROW);
}

static void
place_field(const Lay *L)
{
    g_field.x = L->field_x;
    g_field.y = L->field_y;
    g_field.w = L->field_w;
    g_field.h = L->field_h;
}

static void
button_rect(const Lay *L, int which, int *x, int *y, int *w)
{
    *y = L->inst_y;
    if (which == HIT_CANCEL) {
        *x = L->cancel_x;
        *w = L->cancel_w;
    } else if (which == HIT_BACK) {
        *x = L->back_x;
        *w = L->back_w;
    } else {
        *x = L->inst_x;
        *w = L->inst_w;
    }
}

static void
inval_button(const Lay *L, int which)
{
    int x, y, w;

    if (which == HIT_CANCEL && g_page == PAGE_FINISHED) {
        return;
    }
    if (which == HIT_BACK && g_page != PAGE_LOCATION) {
        return;
    }
    button_rect(L, which, &x, &y, &w);
    inval_box(x - UI_DEFAULT_RING, y - UI_DEFAULT_RING, w + 2 * UI_DEFAULT_RING,
              UI_BTN_H + 2 * UI_DEFAULT_RING);
}

static int
ring_owner(int focus)
{
    if (focus == HIT_CANCEL) {
        return HIT_CANCEL;
    }
    if (focus == HIT_BACK) {
        return HIT_BACK;
    }
    return HIT_INSTALL;
}

/* Focus rings, the folder field, and the drive highlight. */
static void
inval_chrome(const UiWindow *w, int old_focus, int old_sel, int old_top)
{
    Lay L;

    lay_of(w, &L);
    if (old_focus != g_focus) {
        if (old_focus == HIT_SCROLL || g_focus == HIT_SCROLL) {
            inval_license(&L);
        }
        if (old_focus == HIT_FIELD || g_focus == HIT_FIELD) {
            inval_field(&L);
        }
        if (ring_owner(old_focus) != ring_owner(g_focus)) {
            inval_button(&L, ring_owner(old_focus));
            inval_button(&L, ring_owner(g_focus));
        }
    }
    if (g_page != PAGE_LOCATION) {
        return;
    }
    if (old_top != g_top) {
        inval_list(&L);
    } else if (old_sel != g_sel || (old_focus == HIT_ROW) != (g_focus == HIT_ROW)) {
        inval_row(&L, old_sel);
        inval_row(&L, g_sel);
    }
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
    int maxs, prev;

    maxs = license_rows(L) - L->lic_vis;
    if (maxs < 0) {
        maxs = 0;
    }
    prev = g_license_top;
    g_license_top = plat_clamp_int(top, 0, maxs);
    if (g_license_top != prev) {
        inval_license(L);
    }
}

static void
set_page(UiWindow *w, int page)
{
    int ox, oy, ow, oh;

    ox = w->x;
    oy = w->y;
    ow = w->w;
    oh = w->h;
    if (page == PAGE_FINISHED) {
        w->h = INST_FINISHED_H;
        w->min_h = INST_FINISHED_H;
        w->y = (UI_SCREEN_H - w->h) / 2;
    }
    g_page = page;
    g_focus = page == PAGE_LICENSE    ? HIT_SCROLL
              : page == PAGE_LOCATION ? (g_n > 0 ? HIT_ROW : HIT_FIELD)
                                      : HIT_INSTALL;
    g_field.focused = g_focus == HIT_FIELD;
    g_field.w = 0;
    g_hit = HIT_NONE;
    g_over = 0;
    g_last_row = -1;
    g_last_click = 0;
    g_list_part = 0;
    g_list_over = 0;
    g_list_hold = 0;
    g_list_next = 0;
    ui_get()->tracking = UI_TRACK_NONE;
    ui_get()->btn_press = 0;
    if (ox != w->x || oy != w->y || ow != w->w || oh != w->h) {
        ui_invalidate(ox, oy, ow + UI_SHADOW, oh + UI_SHADOW);
    }
    ui_invalidate_window(w);
}

/* Keep g_top in range without pulling the selection back on screen. */
static void
clamp_list(int vis)
{
    int maxs;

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
    maxs = g_n - vis;
    if (maxs < 0) {
        maxs = 0;
    }
    if (g_top < 0) {
        g_top = 0;
    }
    if (g_top > maxs) {
        g_top = maxs;
    }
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

static int
list_max_top(int vis)
{
    int maxs;

    if (vis < 1) {
        vis = 1;
    }
    maxs = g_n - vis;
    if (maxs < 0) {
        maxs = 0;
    }
    return maxs;
}

static int
list_scroll_by(const Lay *L, int delta)
{
    int before, last;

    before = g_top;
    last = list_max_top(L->vis);
    g_top += delta;
    if (g_top < 0) {
        g_top = 0;
    }
    if (g_top > last) {
        g_top = last;
    }
    if (g_top != before) {
        inval_list(L);
    }
    return g_top != before;
}

static void
list_bar_arm(UiWindow *w, int part)
{
    UiState *ui;

    g_list_part = part;
    g_list_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);
}

/* 1 when the press landed on the drive-list scrollbar. */
static int
list_bar_press(UiWindow *w, const Lay *L, int mx, int my)
{
    int x, y, h, n, track, thumb, pos, page, last;

    x = L->list_x + L->list_w - UI_SCROLL_W;
    y = L->list_y;
    h = L->list_h;
    if (!ui_in_rect(mx, my, x, y, UI_SCROLL_W, h)) {
        return 0;
    }
    n = g_n;
    last = list_max_top(L->vis);
    if (g_top < 0) {
        g_top = 0;
    }
    if (g_top > last) {
        g_top = last;
    }
    g_list_hold = 0;
    g_list_next = 0;
    if (ui_in_rect(mx, my, x, y, UI_SCROLL_W, UI_ARROW)) {
        if (list_scroll_by(L, -1)) {
            g_list_next = (long)GrMsecTime() + UI_SCROLL_ARROW_DELAY;
        }
        list_bar_arm(w, LIST_BAR_UP);
        inval_list(L);
        return 1;
    }
    if (h >= 2 * UI_ARROW
        && ui_in_rect(mx, my, x, y + h - UI_ARROW, UI_SCROLL_W, UI_ARROW)) {
        if (list_scroll_by(L, 1)) {
            g_list_next = (long)GrMsecTime() + UI_SCROLL_ARROW_DELAY;
        }
        list_bar_arm(w, LIST_BAR_DOWN);
        inval_list(L);
        return 1;
    }
    if (n > L->vis && h >= 2 * UI_ARROW) {
        page = L->vis - 1;
        if (page < 1) {
            page = 1;
        }
        track = h - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, L->vis, n);
        pos = ui_thumb_pos(track, thumb, g_top, L->vis, n);
        if (thumb > 0 && my < y + UI_ARROW + pos) {
            list_scroll_by(L, -page);
            list_bar_arm(w, LIST_BAR_TRACK);
            inval_list(L);
            return 1;
        }
        if (thumb > 0 && my >= y + UI_ARROW + pos + thumb) {
            list_scroll_by(L, page);
            list_bar_arm(w, LIST_BAR_TRACK);
            inval_list(L);
            return 1;
        }
        if (thumb > 0) {
            g_list_grab = my - (y + UI_ARROW + pos);
            if (!ui_live_scroll()) {
                g_list_hold = 1;
                g_list_hold_top = g_top;
            }
            list_bar_arm(w, LIST_BAR_THUMB);
            inval_list(L);
            return 1;
        }
    }
    list_bar_arm(w, LIST_BAR_TRACK);
    inval_list(L);
    return 1;
}

static void
list_bar_move(UiWindow *w, int mx, int my)
{
    Lay L;
    int x, track, thumb, range, maxs, pos, over;

    lay_of(w, &L);
    if (g_list_part == LIST_BAR_THUMB) {
        track = L.list_h - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, L.vis, g_n);
        range = track - thumb;
        maxs = list_max_top(L.vis);
        if (range <= 0 || maxs <= 0 || thumb <= 0) {
            return;
        }
        pos = my - (L.list_y + UI_ARROW) - g_list_grab;
        if (pos < 0) {
            pos = 0;
        }
        if (pos > range) {
            pos = range;
        }
        pos = (int)(((long)pos * (long)maxs) / (long)range);
        if (g_list_hold) {
            if (g_list_hold_top != pos) {
                g_list_hold_top = pos;
                inval_list(&L);
            }
            return;
        }
        if (pos != g_top) {
            g_top = pos;
            inval_list(&L);
        }
        return;
    }
    if (g_list_part == LIST_BAR_UP || g_list_part == LIST_BAR_DOWN) {
        x = L.list_x + L.list_w - UI_SCROLL_W;
        over = ui_in_rect(mx, my, x,
                          g_list_part == LIST_BAR_UP ? L.list_y
                                                     : L.list_y + L.list_h - UI_ARROW,
                          UI_SCROLL_W, UI_ARROW);
        if (over != g_list_over) {
            g_list_over = over;
            inval_list(&L);
        }
    }
}

static void
list_bar_release(UiWindow *w)
{
    Lay L;

    if (g_list_hold && g_list_hold_top != g_top) {
        g_top = g_list_hold_top;
    }
    g_list_hold = 0;
    g_list_part = 0;
    g_list_over = 0;
    g_list_next = 0;
    lay_of(w, &L);
    inval_list(&L);
}

static long
list_bar_wake(long until)
{
    if ((g_list_part != LIST_BAR_UP && g_list_part != LIST_BAR_DOWN) || !g_list_over
        || g_list_next == 0) {
        return until;
    }
    if (g_list_next < until) {
        return g_list_next;
    }
    return until;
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
    if (mx >= L->list_x + L->list_w - UI_SCROLL_W) {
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
        && ui_in_rect(mx, my, L.lic_x + L.lic_w - UI_SCROLL_W, L.lic_y, UI_SCROLL_W,
                      L.lic_h)) {
        return HIT_SCROLL;
    }
    if (g_page != PAGE_LOCATION) {
        return HIT_NONE;
    }
    if (ui_in_rect(mx, my, L.label_x, L.field_y, (L.field_x + L.field_w) - L.label_x,
                   L.field_h)) {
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
    int i, idx, iy, letter, row_r, pressed, top;
    int text_right, free_w;
    char cap[64], freeb[32];
    GrColor fg, bg;
    const UiIcon *ic;

    lay_of(w, &L);
    clamp_list(L.vis);
    if (clip_hits(L.icon_x, L.icon_y, ICON_SIZE, ICON_SIZE)
        || clip_hits(L.label_x, L.cy + INST_PAD, L.cw - (L.label_x - L.cx),
                     ui_text_height())) {
        ui_icon_blit(L.icon_x, L.icon_y, &ic_install, 0);
        ui_text(L.label_x, L.cy + INST_PAD, "Copy DOS Finder onto a hard disk.",
                GrBlack(), GrWhite());
    }
    if (clip_hits(L.label_x, L.label_y, L.field_x + L.field_w - L.label_x, L.field_h)) {
        ui_text(L.label_x, L.label_y, "Folder:", GrBlack(), GrWhite());
        ui_field_draw(L.field_x, L.field_y, L.field_w, L.field_h, g_name, &g_field);
    }
    if (!clip_hits(L.list_x, L.list_y, L.list_w, L.list_h)) {
        return;
    }

    ui_fill_white(L.list_x, L.list_y, L.list_x + L.list_w - 1, L.list_y + L.list_h - 1);
    GrBox(L.list_x, L.list_y, L.list_x + L.list_w - 1, L.list_y + L.list_h - 1,
          GrBlack());
    row_r = L.list_x + L.list_w - UI_SCROLL_W - 1;
    ic = icon_disk();
    for (i = 0; i < L.vis; i++) {
        idx = g_top + i;
        if (idx >= g_n) {
            break;
        }
        iy = L.list_y + 1 + i * INST_ROW;
        if (!clip_hits(L.list_x, iy, L.list_w, INST_ROW)) {
            continue;
        }
        letter = g_letters[idx];
        disk_caption(letter, cap, (int)sizeof(cap));
        disk_free(letter, freeb, (int)sizeof(freeb));
        if (idx == g_sel && g_focus == HIT_ROW) {
            ui_fill_black(L.list_x + 1, iy, row_r, iy + INST_ROW - 1);
            fg = GrWhite();
            bg = GrBlack();
        } else {
            fg = GrBlack();
            bg = GrWhite();
        }
        ui_icon_blit16(L.list_x + 4, iy, ic, idx == g_sel && g_focus == HIT_ROW);
        free_w = freeb[0] != '\0' ? ui_text_width(freeb) : 0;
        text_right = row_r - 4 - free_w;
        if (free_w > 0) {
            text_right -= 8;
        }
        if (text_right < L.list_x + 22) {
            text_right = L.list_x + 22;
        }
        ui_clip_push(L.list_x + 22, iy, text_right, iy + INST_ROW - 1);
        ui_text(L.list_x + 22, iy + 1, cap, fg, bg);
        ui_clip_pop();
        if (free_w > 0) {
            ui_text(row_r - 4 - free_w, iy + 1, freeb, fg, bg);
        }
    }
    pressed = 0;
    if (g_list_over && g_list_part == LIST_BAR_UP) {
        pressed = 1;
    } else if (g_list_over && g_list_part == LIST_BAR_DOWN) {
        pressed = 2;
    }
    top = g_list_hold ? g_list_hold_top : g_top;
    ui_draw_vscroll(L.list_x + L.list_w - UI_SCROLL_W, L.list_y, L.list_h, top, L.vis,
                    g_n, pressed);
}

static void
draw_install(UiWindow *w)
{
    Lay L;
    const char *s;
    char line[128], path[FS_PATH_N], command[INSTALL_COMMAND_N];
    int row, y, cols;

    lay_of(w, &L);
    if (g_page == PAGE_LOCATION) {
        draw_location(w);
    } else if (g_page == PAGE_LICENSE) {
        if (clip_hits(L.lic_x, L.cy + INST_PAD, L.lic_w, ui_text_height())) {
            ui_text(L.lic_x, L.cy + INST_PAD, "License", GrBlack(), GrWhite());
        }
        if (clip_hits(L.lic_x - INST_LIC_OUTSET, L.lic_y - INST_LIC_OUTSET,
                      L.lic_w + 2 * INST_LIC_OUTSET, L.lic_h + 2 * INST_LIC_OUTSET)) {
            GrBox(L.lic_x, L.lic_y, L.lic_x + L.lic_w - 1, L.lic_y + L.lic_h - 1,
                  GrBlack());
            s = g_license_text;
            row = 0;
            y = L.lic_y + 4;
            while (*s != '\0' && row < g_license_top + L.lic_vis) {
                s = license_line(s, L.lic_cols, line);
                if (row >= g_license_top) {
                    if (clip_hits(L.lic_x + 4, y, L.lic_cols * 8, 14)) {
                        ui_text_font(&GrFont_PC8x14, L.lic_x + 4, y, line, GrBlack(),
                                     GrWhite());
                    }
                    y += 14;
                }
                row++;
            }
            ui_draw_vscroll(L.lic_x + L.lic_w - UI_SCROLL_W, L.lic_y, L.lic_h,
                            g_license_top, L.lic_vis, license_rows(&L), 0);
            if (g_focus == HIT_SCROLL) {
                ui_draw_focus_outline(L.lic_x, L.lic_y, L.lic_w, L.lic_h,
                                      INST_LIC_OUTSET);
            }
        }
    } else if (clip_hits(L.icon_x, L.icon_y, ICON_SIZE, ICON_SIZE)
               || clip_hits(L.label_x, L.cy + INST_PAD,
                            L.cx + L.cw - INST_PAD - L.label_x, 80)) {
        ui_icon_blit(L.icon_x, L.icon_y, &ic_install, 0);
        cols = (L.cx + L.cw - INST_PAD - L.label_x) / 8;
        ui_text(L.label_x, L.cy + INST_PAD, "DOS Finder is installed in", GrBlack(),
                GrWhite());
        dos_path(path, g_inst_path);
        fs_fit_path(line, sizeof(line), path, cols);
        ui_text(L.label_x, L.cy + INST_PAD + 18, line, GrBlack(), GrWhite());
        run_command(command, g_inst_path);
        if (strlen(command) <= (size_t)cols) {
            ui_text(L.label_x, L.cy + INST_PAD + 48,
                    "At the DOS prompt, type:", GrBlack(), GrWhite());
            ui_text(L.label_x, L.cy + INST_PAD + 66, command, GrBlack(), GrWhite());
        } else {
            ui_text(L.label_x, L.cy + INST_PAD + 48,
                    "The full command appears after Done.", GrBlack(), GrWhite());
        }
    }
    if (clip_hits(L.cx, L.footer_y, L.cw, 1)) {
        GrLine(L.cx, L.footer_y, L.cx + L.cw - 1, L.footer_y, GrBlack());
    }
    if (g_page != PAGE_FINISHED
        && clip_hits(L.cancel_x - UI_DEFAULT_RING, L.cancel_y - UI_DEFAULT_RING,
                     L.cancel_w + 2 * UI_DEFAULT_RING,
                     UI_BTN_H + 2 * UI_DEFAULT_RING)) {
        ui_draw_button(L.cancel_x, L.cancel_y, L.cancel_w, UI_BTN_H, "Cancel",
                       g_hit == HIT_CANCEL && g_over, g_focus == HIT_CANCEL);
    }
    if (g_page == PAGE_LOCATION
        && clip_hits(L.back_x - UI_DEFAULT_RING, L.inst_y - UI_DEFAULT_RING,
                     L.back_w + 2 * UI_DEFAULT_RING, UI_BTN_H + 2 * UI_DEFAULT_RING)) {
        ui_draw_button(L.back_x, L.inst_y, L.back_w, UI_BTN_H, "Back",
                       g_hit == HIT_BACK && g_over, g_focus == HIT_BACK);
    }
    if (clip_hits(L.inst_x - UI_DEFAULT_RING, L.inst_y - UI_DEFAULT_RING,
                  L.inst_w + 2 * UI_DEFAULT_RING, UI_BTN_H + 2 * UI_DEFAULT_RING)) {
        ui_draw_button(L.inst_x, L.inst_y, L.inst_w, UI_BTN_H,
                       g_page == PAGE_LOCATION   ? "Install"
                       : g_page == PAGE_FINISHED ? "Done"
                                                 : "Next",
                       g_hit == HIT_INSTALL && g_over,
                       g_focus != HIT_BACK && g_focus != HIT_CANCEL);
    }
}

static int
hook_pump(void *ctx)
{
    (void)ctx;
    return ui_progress_cancelled();
}

static void
hook_discover(void *ctx, const char *title, const char *path, unsigned long nfiles,
              unsigned long ndirs)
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

static const char *
copy_error(int e, const char *missing, char msg[UI_MSG_N])
{
    if (e == FS_ERR_CANCEL) {
        return "Install was cancelled.";
    }
    if (e == FS_ERR_SELF) {
        return "DOS Finder is already in that folder.";
    }
    if (e == ENOENT && missing[0] != '\0') {
        snprintf(msg, UI_MSG_N, "%s was not found next to the installer.", missing);
        return msg;
    }
    if (e == EINVAL) {
        return "Choose a hard disk.";
    }
    return fs_err_text(e);
}

static void
report_copy(UiWindow *w, const char *dest, int e, const char *missing)
{
    char msg[UI_MSG_N];

    if (e == 0) {
        g_installed = 1;
        strcpy(g_inst_path, dest);
        set_page(w, PAGE_FINISHED);
    } else if (e == FS_ERR_CANCEL) {
        ui_alert(copy_error(e, missing, msg));
    } else {
        ui_error(copy_error(e, missing, msg));
    }
}

static void
do_install(UiWindow *w)
{
    UiState *ui;
    FsHooks h;
    char missing[FS_PATH_N], dest[FS_PATH_N];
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
            return;
        }
    }
    h = copy_hooks();
    missing[0] = '\0';
    e = install_copy(NULL, letter, g_name, &h, missing, (int)sizeof(missing));
    snprintf(dest, sizeof(dest), "%c:/%s", letter, g_name);
    report_copy(w, dest, e, missing);
    g_busy = 0;
}

static int
confirm_quit(void)
{
    if (!g_installed && ui_confirm("Cancel installation and quit?", "No", "Yes") != 2) {
        return 0;
    }
    g_quit = 1;
    return 1;
}

static void
quit_install(UiWindow *w)
{
    ui_close_window(win_index(w));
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
on_press(UiWindow *w, int mx, int my, long t, int shift)
{
    UiState *ui;
    Lay L;
    int hit, row, track, thumb, pos, sy;
    int old_focus, old_sel, old_top;

    if (g_busy) {
        return;
    }
    lay_of(w, &L);
    old_focus = g_focus;
    old_sel = g_sel;
    old_top = g_top;
    if (g_page == PAGE_LOCATION && list_bar_press(w, &L, mx, my)) {
        g_hit = HIT_NONE;
        g_over = 0;
        if (g_n > 0) {
            g_focus = HIT_ROW;
            g_field.focused = 0;
        }
        inval_chrome(w, old_focus, old_sel, old_top);
        return;
    }
    hit = hit_test(w, mx, my);
    row = g_page == PAGE_LOCATION ? row_at(&L, mx, my) : -1;
    if (hit != HIT_NONE) {
        g_focus = hit;
    }
    if (hit == HIT_SCROLL) {
        track = L.lic_h - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, L.lic_vis, license_rows(&L));
        pos = ui_thumb_pos(track, thumb, g_license_top, L.lic_vis, license_rows(&L));
        sy = L.lic_y + UI_ARROW + pos;
        g_scroll_drag = my >= sy && my < sy + thumb;
        g_scroll_offset = my - sy;
        if (!g_scroll_drag) {
            license_scroll(&L, g_license_top
                                   + (my < L.lic_y + UI_ARROW              ? -1
                                      : my >= L.lic_y + L.lic_h - UI_ARROW ? 1
                                      : my < sy ? -L.lic_vis
                                                : L.lic_vis));
        }
        g_hit = HIT_SCROLL;
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = win_index(w);
        inval_chrome(w, old_focus, old_sel, old_top);
        return;
    }
    if (hit == HIT_FIELD) {
        g_last_row = -1;
        g_hit = HIT_FIELD;
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = win_index(w);
        place_field(&L);
        if (ui_in_rect(mx, my, L.field_x, L.field_y, L.field_w, L.field_h)) {
            ui_field_press(g_name, &g_field, mx, my, ui_field_text_x(L.field_x), t,
                           shift);
        } else {
            g_field.focused = 1;
            ui_field_key(g_name, &g_field, GrKey_Control_A, 0);
            inval_field(&L);
        }
        inval_chrome(w, old_focus, old_sel, old_top);
        return;
    }
    if (hit == HIT_ROW && row >= 0) {
        g_field.focused = 0;
        if (row == g_sel && g_last_row == row
            && t - g_last_click < (long)ui_dblclick_ms() && t >= g_last_click) {
            g_last_click = 0;
            g_last_row = -1;
            inval_chrome(w, old_focus, old_sel, old_top);
            do_install(w);
            return;
        }
        g_sel = row;
        g_last_row = row;
        g_last_click = t;
        reveal(L.vis);
        inval_chrome(w, old_focus, old_sel, old_top);
        return;
    }
    if (hit != HIT_CANCEL && hit != HIT_INSTALL && hit != HIT_BACK) {
        return;
    }
    g_field.focused = 0;
    g_hit = hit;
    g_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);
    inval_chrome(w, old_focus, old_sel, old_top);
    inval_button(&L, hit);
}

static void
on_move(UiWindow *w, int mx, int my)
{
    Lay L;
    int hit, over, track, thumb, range, maxs;

    if (g_list_part != 0) {
        list_bar_move(w, mx, my);
        return;
    }
    if (g_hit == HIT_SCROLL) {
        if (g_scroll_drag) {
            lay_of(w, &L);
            track = L.lic_h - 2 * UI_ARROW;
            thumb = ui_thumb_len(track, L.lic_vis, license_rows(&L));
            range = track - thumb;
            maxs = license_rows(&L) - L.lic_vis;
            if (range > 0 && maxs > 0) {
                license_scroll(&L,
                               (int)((long)(my - L.lic_y - UI_ARROW - g_scroll_offset)
                                     * maxs / range));
            }
        }
        return;
    }
    if (g_hit == HIT_FIELD) {
        lay_of(w, &L);
        place_field(&L);
        ui_field_drag(g_name, &g_field, mx, ui_field_text_x(L.field_x));
        return;
    }
    if (g_hit != HIT_CANCEL && g_hit != HIT_INSTALL && g_hit != HIT_BACK) {
        return;
    }
    hit = hit_test(w, mx, my);
    over = (hit == g_hit);
    if (over == g_over) {
        return;
    }
    g_over = over;
    lay_of(w, &L);
    inval_button(&L, g_hit);
}

static void
on_release(UiWindow *w, int mx, int my)
{
    Lay L;
    int which, hit, was_over;

    if (g_list_part != 0) {
        list_bar_release(w);
        g_hit = HIT_NONE;
        g_over = 0;
        return;
    }
    which = g_hit;
    was_over = g_over;
    g_hit = HIT_NONE;
    g_over = 0;
    hit = hit_test(w, mx, my);
    if (was_over
        && (which == HIT_CANCEL || which == HIT_INSTALL || which == HIT_BACK)) {
        lay_of(w, &L);
        inval_button(&L, which);
    }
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

static void
step_focus(UiWindow *w, int direction)
{
    int order[5], n, old_focus, old_sel, old_top;

    n = 0;
    if (g_page == PAGE_LICENSE) {
        order[n++] = HIT_SCROLL;
    }
    if (g_page == PAGE_LOCATION) {
        order[n++] = HIT_FIELD;
        if (g_n > 0) {
            order[n++] = HIT_ROW;
        }
    }
    if (g_page != PAGE_FINISHED) {
        order[n++] = HIT_CANCEL;
    }
    if (g_page == PAGE_LOCATION) {
        order[n++] = HIT_BACK;
    }
    order[n++] = HIT_INSTALL;
    old_focus = g_focus;
    old_sel = g_sel;
    old_top = g_top;
    g_focus = ui_focus_next(order, n, g_focus, direction);
    g_field.focused = g_focus == HIT_FIELD;
    inval_chrome(w, old_focus, old_sel, old_top);
}

static void
focus_field(UiWindow *w)
{
    int old_focus, old_sel, old_top;

    old_focus = g_focus;
    old_sel = g_sel;
    old_top = g_top;
    g_focus = HIT_FIELD;
    if (old_focus == HIT_FIELD && g_field.focused) {
        return;
    }
    g_field.focused = 1;
    inval_chrome(w, old_focus, old_sel, old_top);
}

static void
focus_list(UiWindow *w)
{
    int old_focus, old_sel, old_top;

    if (g_n < 1) {
        return;
    }
    old_focus = g_focus;
    old_sel = g_sel;
    old_top = g_top;
    g_focus = HIT_ROW;
    if (old_focus == HIT_ROW && !g_field.focused) {
        return;
    }
    g_field.focused = 0;
    inval_chrome(w, old_focus, old_sel, old_top);
}

static int
install_event(UiWindow *w, GrEvent *ev)
{
    Lay L;
    long k;
    int step, old_sel, old_top;

    if (ev->type == GREV_KEY) {
        k = ev->p1;
        if (k == GrKey_Escape || k == 27) {
            quit_install(w);
            return 1;
        }
        step = ui_tab_direction(ev);
        if (step != 0) {
            step_focus(w, step);
            return 1;
        }
        if (k == GrKey_Return || k == '\n' || k == '\r'
            || (k == ' '
                && (g_focus == HIT_CANCEL || g_focus == HIT_BACK
                    || g_focus == HIT_INSTALL))) {
            if (g_focus == HIT_CANCEL) {
                quit_install(w);
            } else if (g_focus == HIT_BACK) {
                set_page(w, g_page - 1);
            } else {
                next_page(w);
            }
            return 1;
        }
        if (g_page == PAGE_LICENSE && g_focus == HIT_SCROLL) {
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
        if (g_field.focused) {
            if (ui_field_event(g_name, &g_field, ev)) {
                lay_of(w, &L);
                inval_field(&L);
                return 1;
            }
            /* Down leaves for the list. Up does not change the drive. */
            if (k == GrKey_Down) {
                focus_list(w);
            }
            return 1;
        }
        if (g_focus != HIT_ROW) return 1;
        lay_of(w, &L);
        if (k == GrKey_Up) {
            if (g_sel > 0) {
                old_sel = g_sel;
                old_top = g_top;
                g_sel--;
                reveal(L.vis);
                inval_chrome(w, g_focus, old_sel, old_top);
            } else {
                focus_field(w);
            }
            return 1;
        }
        if (k == GrKey_Down && g_sel + 1 < g_n) {
            old_sel = g_sel;
            old_top = g_top;
            g_sel++;
            reveal(L.vis);
            inval_chrome(w, g_focus, old_sel, old_top);
            return 1;
        }
        if (k == GrKey_Home && g_n > 0) {
            old_sel = g_sel;
            old_top = g_top;
            g_sel = 0;
            reveal(L.vis);
            inval_chrome(w, g_focus, old_sel, old_top);
            return 1;
        }
        if (k == GrKey_End && g_n > 0) {
            old_sel = g_sel;
            old_top = g_top;
            g_sel = g_n - 1;
            reveal(L.vis);
            inval_chrome(w, g_focus, old_sel, old_top);
            return 1;
        }
        return 0;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        on_press(w, (int)ev->p2, (int)ev->p3, ev->time,
                 (ev->kbstat & GRKBS_SHIFT) != 0);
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
    int top;

    (void)dx;
    if (g_page == PAGE_LOCATION) {
        if (dy != 0) {
            lay_of(w, &L);
            if (ui_in_rect(mx, my, L.list_x, L.list_y, L.list_w, L.list_h)) {
                top = ui_wheel_rows(g_top, g_n, L.vis, dy, 1);
                if (top != g_top) {
                    g_top = top;
                    inval_list(&L);
                }
            }
        }
        return 1;
    }
    (void)mx;
    (void)my;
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

    g_sel = g_n > 0 ? 0 : -1;
    fileui_field_short_set(g_name, &g_field, INSTALL_FOLDER, 1);
    x = (UI_SCREEN_W - INST_W) / 2;
    y = (UI_SCREEN_H - INST_H) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = app_window_create(UI_WK_DIALOG, "Install DOS Finder", x, y, INST_W, INST_H);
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
    set_page(w, PAGE_LICENSE);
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

/* Register before GrSetDriver so this runs after MGRX restores text mode. */
static void
print_run_hint(void)
{
    char path[FS_PATH_N], command[INSTALL_COMMAND_N];

    if (!g_installed || g_inst_path[0] == '\0') {
        return;
    }
    dos_path(path, g_inst_path);
    run_command(command, g_inst_path);
#ifdef __DJGPP__
    cputs("\r\nDOS Finder is installed in ");
    cputs(path);
    cputs(".\r\n\r\nAt the DOS prompt, type:\r\n\r\n");
    cputs(command);
    cputs("\r\n\r\n");
#else
    printf("\nDOS Finder is installed in %s.\n\nAt the DOS prompt, type:"
           "\n\n%s\n\n",
           path, command);
#endif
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
    UiInputEvent input = ui_input_from_event(ev);

    if (ui_get()->dialog_open || ui_get()->progress_open) return help_route(&input);
    if (ev->type == GREV_KEY && ev->p1 == GrKey_F1) {
        install_command(INSTALL_CMD_HELP);
        return 1;
    }
    return help_route(&input);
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

typedef struct {
    const char *dest;
    int replace, noui, log, redraw, perf, mem;
} InstallOptions;

static int
option_eq(const char *arg, const char *name)
{
    return plat_pathcasecmp(arg, name) == 0;
}

static int
wants_help(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        if (option_eq(argv[i], "/?") || option_eq(argv[i], "/help")
            || option_eq(argv[i], "--help") || option_eq(argv[i], "-h")
            || option_eq(argv[i], "-?")) {
            return 1;
        }
    }
    return 0;
}

static void
print_help(void)
{
    puts("DOS Finder Installer\n"
         "\n"
         "Usage: install [/d directory [/y [/noui]]] [options]\n"
         "\n"
         "  /d directory  Install directly to a folder, such as C:\\FINDER.\n"
         "                The folder must be on a hard disk. Its parent must exist.\n"
         "  /y            Replace installed files without asking. Requires /d.\n"
         "  /noui         Use the console. Requires /d and /y.\n"
         "                Returns 0 on success or 1 on error.\n"
         "  /log          Write INSTALL.LOG for this run.\n"
         "  /debug-redraw Flash repaints and show timings. F12 forces a full redraw.\n"
         "  /perf         Show task timings. F11 toggles the meter.\n"
         "  /mem          Show memory usage. F10 toggles the meter.\n"
         "  /?, /help     Print this help. Also --help and -h.\n"
         "\n"
         "The diagnostic overlays require the graphical installer.\n"
         "Example: install /d C:\\FINDER /Y /noui");
}

static const char *
parse_options(int argc, char **argv, InstallOptions *opts)
{
    const char *arg;
    int i;

    memset(opts, 0, sizeof(*opts));
    for (i = 1; i < argc; i++) {
        arg = argv[i];
        if (option_eq(arg, "/d") || option_eq(arg, "-d")) {
            if (opts->dest != NULL) {
                return "Specify /d only once.";
            }
            if (i + 1 >= argc || argv[i + 1][0] == '\0' || argv[i + 1][0] == '/'
                || argv[i + 1][0] == '-') {
                return "/d requires a destination such as C:\\FINDER.";
            }
            opts->dest = argv[++i];
        } else if (option_eq(arg, "/y") || option_eq(arg, "-y")) {
            opts->replace = 1;
        } else if (option_eq(arg, "/noui") || option_eq(arg, "--noui")) {
            opts->noui = 1;
        } else if (plat_log_switch(arg) || option_eq(arg, "/log")) {
            opts->log = 1;
        } else if (debug_redraw_switch(arg) || option_eq(arg, "/debug-redraw")) {
            opts->redraw = 1;
        } else if (perf_switch(arg) || option_eq(arg, "/perf")) {
            opts->perf = 1;
        } else if (mem_switch(arg) || option_eq(arg, "/mem")) {
            opts->mem = 1;
        } else {
            return "Unknown installer option.";
        }
    }
    if (opts->noui && (opts->dest == NULL || !opts->replace)) {
        return "/noui requires both /d and /y.";
    }
    if (opts->replace && opts->dest == NULL) {
        return "/y requires /d.";
    }
    return NULL;
}

static int
confirm_destination(const char *dest)
{
    char path[FS_PATH_N], fitted[80], msg[UI_MSG_N];

    dos_path(path, dest);
    fs_fit_path(fitted, sizeof(fitted), path, 60);
    snprintf(msg, sizeof(msg), "%s already exists. Replace its installation files?",
             fitted);
    return ui_confirm(msg, "Cancel", "Replace") == 2;
}

static void
console_copy_update(void *ctx, const char *src, const char *dest, unsigned long done,
                    unsigned long total, unsigned long n_done, unsigned long n_total)
{
    char *last = ctx;
    char name[FS_NAME_N];

    (void)dest;
    (void)done;
    (void)total;
    (void)n_done;
    (void)n_total;

    /* Copy reports progress for each buffer. Print once per source file. */
    if (strcmp(last, src) == 0) {
        return;
    }
    strcpy(last, src);
    fs_basename(src, name, sizeof(name));
    printf("Copying %s...\n", name);
    fflush(stdout);
}

static int
install_console(const char *dest)
{
    FsHooks hooks = {0};
    char last[FS_PATH_N] = "";
    char missing[FS_PATH_N], msg[UI_MSG_N];
    char path[FS_PATH_N], command[INSTALL_COMMAND_N];
    int e;

    dos_path(path, dest);
    printf("Installing DOS Finder in %s...\n", path);
    fflush(stdout);
    hooks.update = console_copy_update;
    hooks.ctx = last;
    e = install_copy_to(NULL, dest, &hooks, NULL, missing, sizeof(missing));
    if (e != 0) {
        fprintf(stderr, "Install failed. %s\n", copy_error(e, missing, msg));
        return 1;
    }
    run_command(command, dest);
    printf("Installation complete. To start DOS Finder, run %s\n", command);
    return 0;
}

static void
list_bar_tick(void)
{
    UiState *ui;
    UiWindow *w;
    Lay L;
    long now;

    if ((g_list_part != LIST_BAR_UP && g_list_part != LIST_BAR_DOWN) || !g_list_over
        || g_list_next == 0) {
        return;
    }
    ui = ui_get();
    if (ui->tracking != UI_TRACK_BTN || ui->track_win < 0
        || ui->track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui->windows[ui->track_win];
    if (!w->in_use || w->draw_content != draw_install) {
        g_list_part = 0;
        g_list_over = 0;
        g_list_hold = 0;
        g_list_next = 0;
        return;
    }
    now = GrMsecTime();
    if (now < g_list_next) {
        return;
    }
    lay_of(w, &L);
    if (!list_scroll_by(&L, g_list_part == LIST_BAR_UP ? -1 : 1)) {
        g_list_next = 0;
        return;
    }
    g_list_next = now + UI_SCROLL_ARROW_REPEAT;
}

int
main(int argc, char **argv)
{
    GrEvent ev;
    UiState *ui;
    InstallOptions opts;
    FsHooks hooks;
    const char *error;
    char dest[FS_PATH_N];
    char paths[INSTALL_MAX_FILES][FS_PATH_N];
    char names[INSTALL_MAX_FILES][INSTALL_NAME_N];
    char missing[FS_PATH_N];
    char msg[UI_MSG_N];
    int n, result, idx;
    unsigned long started;

    if (wants_help(argc, argv)) {
        print_help();
        return 0;
    }
    error = parse_options(argc, argv, &opts);
    if (error != NULL) {
        fprintf(stderr, "%s Use INSTALL /? for help.\n", error);
        return 1;
    }
    plat_set_exe(argv[0]);
    if (opts.log) {
        plat_log_open("INSTALL.LOG");
        atexit(plat_log_close);
    }
    started = plat_msec();
    result = fs_init();
    plat_log_step(started, "fs_init: %d", result);
    if (result != 0) {
        fputs("Could not initialize the installer.\n", stderr);
        return 1;
    }
    if (opts.dest != NULL) {
        started = plat_msec();
        result = plat_user_path(opts.dest, dest, sizeof(dest));
        plat_log_step(started, "Install destination %s: error %d (%s)", opts.dest,
                      result, result ? fs_err_text(result) : dest);
        if (result != 0) {
            fprintf(stderr, "Invalid installation directory %s. %s\n", opts.dest,
                    fs_err_text(result));
            plat_shutdown();
            return 1;
        }
    }
    if (opts.noui) {
        result = install_console(dest);
        plat_shutdown();
        return result;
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
    ui_redraw_debug_set(opts.redraw);
    ui_meters_configure(opts.perf, opts.mem);
    install_ui_handlers();
    plat_clip_init();

    if (opts.dest != NULL) {
        g_page = PAGE_LOCATION;
        ui_frame();
        hooks = copy_hooks();
        result = install_copy_to(NULL, dest, &hooks,
                                 opts.replace ? NULL : confirm_destination, missing,
                                 sizeof(missing));
        if (result != 0) {
            if (result == FS_ERR_CANCEL) {
                plat_log("Quit");
                shutdown_gfx();
                return 1;
            }
            return alert_stop(copy_error(result, missing, msg));
        }
        idx = open_install();
        if (idx < 0) {
            shutdown_gfx();
            return 1;
        }
        report_copy(&ui_get()->windows[idx], dest, 0, missing);
    } else {
        result = install_sources(NULL, paths, names, &n, missing, sizeof(missing));
        if (result != 0) {
            return alert_stop(copy_error(result, missing, msg));
        }
        result = install_modules(NULL, missing, sizeof(missing));
        if (result != 0) {
            return alert_stop(copy_error(result, missing, msg));
        }
        g_n = install_hard_disks(g_letters, FS_MAX_VOLS);
        plat_log("installer: %d hard disks", g_n);
        if (g_n <= 0) {
            return alert_stop("There is no hard disk to install on.");
        }
        if (open_install() < 0) {
            shutdown_gfx();
            return 1;
        }
    }
    ui_frame();

    ui = ui_get();
    while (!g_quit) {
        perf_loop_begin();
        if (ui->dirty || ui_is_tracking()) {
            long horizon, soon;

            horizon = GrMsecTime() + 60000L;
            soon = list_bar_wake(horizon);
            if (soon != horizon) {
                ui_wait_event(&ev, soon);
            } else {
                GrEventRead(&ev);
            }
        } else {
            long wake, rep;

            wake = ui_clock_wake_ms();
            rep = ui_scroll_repeat_ms();
            if (rep >= 0 && (long)(rep - wake) < 0) {
                wake = rep;
            }
            wake = list_bar_wake(wake);
            ui_wait_event(&ev, wake);
        }
        if (ev.type != GREV_NULL) {
            perf_clear(PERF_DISPATCH);
            perf_begin(PERF_DISPATCH);
            ui_dispatch(&ev);
            perf_end(PERF_DISPATCH);
        }
        ui_scroll_repeat_tick();
        list_bar_tick();
        if (ui->dirty || ui_is_tracking()) {
            ui_frame();
        }
        perf_loop_end();
        ui_clock_refresh();
    }

    if (!g_installed) {
        plat_log("Cancel");
    }
    plat_log("Quit");
    shutdown_gfx();
    return 0;
}
