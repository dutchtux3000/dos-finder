#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "app/app.h"
#include "editor/editor.h"

#define INFO_TAG   0x494E464F
#define INFO_MAX   8
#define INFO_PAD   16
#define INFO_BOX   12

typedef struct {
    int tag;
    int in_use;
    int show_lock;
    int locked;
    int pressed;
    int over;
    const UiIcon *icon;
    char path[FS_PATH_N];
    char name[64];
    char kind[24];
    char size_line[96];
    char where[FS_PATH_N];
    char created[48];
    char modified[48];
} InfoWin;

static InfoWin g_info[INFO_MAX];
static int g_cascade;

static const char *k_row_label[5] = {
    "Kind:", "Size:", "Where:", "Created:", "Modified:"
};

static InfoWin *info_of(const UiWindow *w);
static int fill_info(InfoWin *inf, const char *logical);
static void draw_info(UiWindow *w);
static int info_event(UiWindow *w, GrEvent *ev);
static int info_close(UiWindow *w);

static int
path_is_root(const char *path)
{
    if (path == NULL || path[0] == '\0' || path[1] != ':') {
        return 0;
    }
    if (path[2] == '\0') {
        return 1;
    }
    if ((path[2] == '/' || path[2] == '\\') && path[3] == '\0') {
        return 1;
    }
    return 0;
}

static void
copy_text(char *dst, int n, const char *src)
{
    int i;

    if (dst == NULL || n < 1) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static void
fmt_when(unsigned long t, char *buf, int n)
{
    static const char *wdays[] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    static const char *months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    time_t tt;
    struct tm *tm;
    char tmp[48];
    int year, mon, mday, hour, min, wday, h12;

    if (buf == NULL || n < 2) {
        return;
    }
    if (t == 0) {
        copy_text(buf, n, "-");
        return;
    }
    tt = (time_t)t;
    tm = localtime(&tt);
    if (tm == NULL || tm->tm_wday < 0 || tm->tm_wday > 6
        || tm->tm_mon < 0 || tm->tm_mon > 11) {
        copy_text(buf, n, "-");
        return;
    }
    year = tm->tm_year + 1900;
    mon = tm->tm_mon;
    mday = tm->tm_mday;
    hour = tm->tm_hour;
    min = tm->tm_min;
    wday = tm->tm_wday;
    h12 = hour % 12;
    if (h12 == 0) {
        h12 = 12;
    }
    sprintf(tmp, "%s, %s %d, %d, %d:%02d %s",
            wdays[wday], months[mon], mday, year, h12, min,
            hour < 12 ? "AM" : "PM");
    copy_text(buf, n, tmp);
}

static void
fmt_vol_name(const Volume *v, int letter, char *out, int n)
{
    int i;

    if (out == NULL || n < 3) {
        return;
    }
    letter = toupper((unsigned char)letter);
    out[0] = (char)letter;
    out[1] = ':';
    if (v == NULL || v->label[0] == '\0' || n < 7) {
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
kind_icon(int root, int drive, int is_dir, const char *name)
{
    if (root) {
        if (drive == PLAT_DRIVE_FLOPPY) {
            return icon_floppy();
        }
        if (drive == PLAT_DRIVE_CDROM) {
            return icon_cdrom();
        }
        return icon_disk();
    }
    if (is_dir) {
        return icon_folder();
    }
    if (fs_is_app_name(name)) {
        return icon_program();
    }
    return icon_document();
}

static void
fmt_kind(int root, int drive, int is_dir, const char *name, char *out, int n)
{
    const char *s;

    if (root) {
        if (drive == PLAT_DRIVE_FLOPPY) {
            s = "floppy disk";
        } else if (drive == PLAT_DRIVE_CDROM) {
            s = "CD-ROM";
        } else {
            s = "hard disk";
        }
    } else if (is_dir) {
        s = "Folder";
    } else if (fs_is_app_name(name)) {
        s = "Application";
    } else if (fs_is_text_name(name)) {
        s = "Text";
    } else {
        s = "Document";
    }
    copy_text(out, n, s);
}

static int
count_dir(const char *logical, int *out)
{
    char host[PLAT_PATH_N];
    DIR *dp;
    struct dirent *de;
    int n, e;

    e = plat_host_path(logical, host, (int)sizeof(host));
    if (e != 0) {
        return e;
    }
    dp = opendir(host);
    if (dp == NULL) {
        return errno ? errno : -1;
    }
    n = 0;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.' && (de->d_name[1] == '\0'
            || (de->d_name[1] == '.' && de->d_name[2] == '\0'))) {
            continue;
        }
        n++;
    }
    closedir(dp);
    if (out) {
        *out = n;
    }
    return 0;
}

static void
fmt_volume_size(unsigned long total_k, unsigned long free_k, char *out, int n)
{
    char tot[24], avail[24];

    fs_format_k(total_k, tot, (int)sizeof(tot));
    fs_format_k(free_k, avail, (int)sizeof(avail));
    sprintf(out, "%s in disk, %s available", tot, avail);
    if (n > 0) {
        out[n - 1] = '\0';
    }
}

static void
fmt_folder_size(const char *logical, char *out, int n)
{
    int count, e;

    e = count_dir(logical, &count);
    if (e != 0) {
        copy_text(out, n, "-");
        return;
    }
    if (count == 1) {
        copy_text(out, n, "1 item");
        return;
    }
    sprintf(out, "%d items", count);
    if (n > 0) {
        out[n - 1] = '\0';
    }
}

static int
fill_info(InfoWin *inf, const char *logical)
{
    char host[PLAT_PATH_N];
    char parent[FS_PATH_N];
    struct stat st;
    const Volume *vol;
    unsigned long created, total_k, free_k;
    int e, letter, root, drive, is_dir, ro;

    if (inf == NULL || logical == NULL || logical[0] == '\0') {
        return ENOENT;
    }
    copy_text(inf->path, (int)sizeof(inf->path), logical);
    letter = fs_volume_of(logical);
    root = path_is_root(logical);
    vol = fs_volume_letter(letter);
    drive = vol ? vol->drive : plat_drive_kind(letter);
    created = 0;
    is_dir = 0;
    memset(&st, 0, sizeof(st));

    if (root) {
        is_dir = 1;
        fmt_vol_name(vol, letter, inf->name, (int)sizeof(inf->name));
        inf->where[0] = (char)letter;
        inf->where[1] = ':';
        inf->where[2] = '/';
        inf->where[3] = '\0';
        if (plat_disk_space(letter, &total_k, &free_k) != 0) {
            if (vol) {
                total_k = vol->total_k;
                free_k = vol->free_k;
            } else {
                total_k = 0;
                free_k = 0;
            }
        }
        fmt_volume_size(total_k, free_k, inf->size_line, (int)sizeof(inf->size_line));
        inf->show_lock = 0;
        inf->locked = 0;
    } else {
        e = plat_host_path(logical, host, (int)sizeof(host));
        if (e != 0) {
            return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
        }
        if (stat(host, &st) != 0) {
            return errno ? errno : ENOENT;
        }
        is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
        fs_basename(logical, inf->name, (int)sizeof(inf->name));
        if (fs_parent(logical, parent, (int)sizeof(parent)) != 0) {
            copy_text(inf->where, (int)sizeof(inf->where), "-");
        } else if (path_is_root(parent)) {
            fmt_vol_name(vol, letter, inf->where, (int)sizeof(inf->where));
        } else {
            copy_text(inf->where, (int)sizeof(inf->where), parent);
        }
        if (is_dir) {
            fmt_folder_size(logical, inf->size_line, (int)sizeof(inf->size_line));
        } else {
            fs_format_size((unsigned long)st.st_size, inf->size_line,
                           (int)sizeof(inf->size_line));
        }
        ro = plat_readonly(host);
        inf->show_lock = (ro >= 0) ? 1 : 0;
        inf->locked = (ro == 1) ? 1 : 0;
        if (!plat_creation_time(host, &created)) {
            created = 0;
        }
        fmt_when((unsigned long)st.st_mtime, inf->modified,
                 (int)sizeof(inf->modified));
    }

    fmt_kind(root, drive, is_dir, inf->name, inf->kind, (int)sizeof(inf->kind));
    inf->icon = kind_icon(root, drive, is_dir, inf->name);
    if (root) {
        created = 0;
        if (plat_host_path(logical, host, (int)sizeof(host)) == 0 && stat(host, &st) == 0) {
            fmt_when((unsigned long)st.st_mtime, inf->modified,
                     (int)sizeof(inf->modified));
            if (!plat_creation_time(host, &created)) {
                created = 0;
            }
        } else {
            copy_text(inf->modified, (int)sizeof(inf->modified), "-");
        }
    }
    fmt_when(created, inf->created, (int)sizeof(inf->created));
    if (!root && inf->modified[0] == '\0') {
        copy_text(inf->modified, (int)sizeof(inf->modified), "-");
    }
    return 0;
}

static InfoWin *
alloc_info(void)
{
    int i;

    for (i = 0; i < INFO_MAX; i++) {
        if (!g_info[i].in_use) {
            memset(&g_info[i], 0, sizeof(g_info[i]));
            g_info[i].tag = INFO_TAG;
            g_info[i].in_use = 1;
            return &g_info[i];
        }
    }
    return NULL;
}

static InfoWin *
info_of(const UiWindow *w)
{
    InfoWin *inf;

    if (w == NULL) {
        return NULL;
    }
    inf = (InfoWin *)w->model;
    if (inf == NULL || inf->tag != INFO_TAG) {
        return NULL;
    }
    return inf;
}

static int
find_info(const char *path)
{
    UiState *ui;
    InfoWin *inf;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) {
            continue;
        }
        inf = info_of(&ui->windows[i]);
        if (inf != NULL && plat_pathcasecmp(inf->path, path) == 0) {
            return i;
        }
    }
    return -1;
}

static void
draw_fit(int x, int y, const char *s, int max_w)
{
    char buf[FS_PATH_N];
    int n;

    if (s == NULL || max_w < 8) {
        return;
    }
    copy_text(buf, (int)sizeof(buf), s);
    n = (int)strlen(buf);
    while (n > 4 && ui_text_width(buf) > max_w) {
        n--;
        buf[n] = '\0';
        buf[n - 1] = '.';
        buf[n - 2] = '.';
        buf[n - 3] = '.';
    }
    ui_text(x, y, buf, GrBlack(), GrWhite());
}

static void
draw_bold(int x, int y, const char *s)
{
    ui_text(x, y, s, GrBlack(), GrNOCOLOR);
    ui_text(x + 1, y, s, GrBlack(), GrNOCOLOR);
}

static int
bold_width(const char *s)
{
    return ui_text_width(s) + 1;
}

static void
lock_box(const UiWindow *w, int *x, int *y)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    *x = cx + cw - INFO_PAD - INFO_BOX;
    *y = cy + 12 + (32 - 14) / 2 + 1;
}

static int
hit_lock(const UiWindow *w, int mx, int my)
{
    InfoWin *inf;
    int x, y, lw;

    inf = info_of(w);
    if (inf == NULL || !inf->show_lock) {
        return 0;
    }
    lock_box(w, &x, &y);
    lw = ui_text_width("Locked");
    return ui_in_rect(mx, my, x - 6 - lw - 2, y - 2, lw + 6 + INFO_BOX + 4, 16);
}

static void
draw_check(int x, int y, int on, int down)
{
    GrColor ink;

    if (down) {
        ui_fill_black(x, y, x + INFO_BOX - 1, y + INFO_BOX - 1);
        ink = GrWhite();
    } else {
        ui_fill_white(x, y, x + INFO_BOX - 1, y + INFO_BOX - 1);
        ink = GrBlack();
    }
    GrBox(x, y, x + INFO_BOX - 1, y + INFO_BOX - 1, GrBlack());
    if (on) {
        GrLine(x + 2, y + 2, x + INFO_BOX - 3, y + INFO_BOX - 3, ink);
        GrLine(x + INFO_BOX - 3, y + 2, x + 2, y + INFO_BOX - 3, ink);
    }
}

static void
draw_info(UiWindow *w)
{
    InfoWin *inf;
    const char *vals[5];
    int cx, cy, cw, ch, i, y, lx, ly, lw, name_x, name_w;
    int label_r, value_x, value_w, vw;

    inf = info_of(w);
    if (inf == NULL) {
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_icon_blit(cx + INFO_PAD, cy + 12, inf->icon, 0);

    name_x = cx + INFO_PAD + 32 + 8;
    y = cy + 12 + (32 - 14) / 2;
    if (inf->show_lock) {
        lock_box(w, &lx, &ly);
        lw = ui_text_width("Locked");
        ui_text(lx - 6 - lw, y, "Locked", GrBlack(), GrWhite());
        draw_check(lx, ly, inf->locked, inf->pressed && inf->over);
        name_w = lx - 6 - lw - 8 - name_x;
    } else {
        name_w = cx + cw - INFO_PAD - name_x;
    }
    draw_fit(name_x, y, inf->name, name_w);

    vals[0] = inf->kind;
    vals[1] = inf->size_line;
    vals[2] = inf->where;
    vals[3] = inf->created;
    vals[4] = inf->modified;
    lw = bold_width("Modified:");
    value_w = 0;
    for (i = 0; i < 5; i++) {
        vw = ui_text_width(vals[i]);
        if (vw > value_w) {
            value_w = vw;
        }
    }
    if (value_w > cw - INFO_PAD * 2 - lw - 8) {
        value_w = cw - INFO_PAD * 2 - lw - 8;
    }
    if (value_w < 8) {
        value_w = 8;
    }
    label_r = cx + (cw - (lw + 8 + value_w)) / 2 + lw;
    if (label_r - lw < cx + 8) {
        label_r = cx + 8 + lw;
    }
    value_x = label_r + 8;
    if (value_x + value_w > cx + cw - 8) {
        value_w = cx + cw - 8 - value_x;
    }
    y = cy + 12 + 32 + 20;
    for (i = 0; i < 5; i++) {
        lw = bold_width(k_row_label[i]);
        draw_bold(label_r - lw, y, k_row_label[i]);
        draw_fit(value_x, y, vals[i], value_w);
        y += 20;
    }
}

static void
sync_editor_lock(const char *path, int locked)
{
    UiState *ui;
    EditorDoc *d;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_DOCUMENT) {
            continue;
        }
        d = (EditorDoc *)ui->windows[i].model;
        if (d != NULL && plat_pathcasecmp(d->path, path) == 0) {
            d->readonly = locked ? 1 : 0;
        }
    }
}

static void
toggle_lock(InfoWin *inf)
{
    char host[PLAT_PATH_N];
    int e, want;

    if (inf == NULL || !inf->show_lock) {
        return;
    }
    want = inf->locked ? 0 : 1;
    if (!want) {
        if (ui_confirm("Unlock this item?", "Cancel", "OK") != 2) {
            return;
        }
    }
    e = plat_host_path(inf->path, host, (int)sizeof(host));
    if (e != 0) {
        ui_alert(fs_err_text(e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e));
        return;
    }
    e = plat_set_readonly(host, want);
    if (e != 0) {
        ui_alert(fs_err_text(e));
        return;
    }
    inf->locked = want;
    sync_editor_lock(inf->path, want);
    ui_mark_dirty();
}

static void
on_press(UiWindow *w, int mx, int my)
{
    InfoWin *inf;
    UiState *ui;

    inf = info_of(w);
    if (inf == NULL || !hit_lock(w, mx, my)) {
        return;
    }
    inf->pressed = 1;
    inf->over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = (int)(w - ui->windows);
    ui_mark_dirty();
}

static void
on_move(UiWindow *w, int mx, int my)
{
    InfoWin *inf;

    inf = info_of(w);
    if (inf == NULL || !inf->pressed) {
        return;
    }
    inf->over = hit_lock(w, mx, my);
    ui_mark_dirty();
}

static void
on_release(UiWindow *w, int mx, int my)
{
    InfoWin *inf;
    int go;

    inf = info_of(w);
    if (inf == NULL) {
        return;
    }
    go = inf->pressed && hit_lock(w, mx, my);
    inf->pressed = 0;
    inf->over = 0;
    ui_mark_dirty();
    if (go) {
        toggle_lock(inf);
    }
}

static int
info_event(UiWindow *w, GrEvent *ev)
{
    if (ev->type == GREV_KEY) {
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        on_press(w, (int)ev->p2, (int)ev->p3);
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
info_close(UiWindow *w)
{
    InfoWin *inf;

    inf = info_of(w);
    if (inf != NULL) {
        inf->in_use = 0;
        w->model = NULL;
    }
    return 1;
}

static void
place_info(int *x, int *y)
{
    int step;

    step = g_cascade % 5;
    g_cascade++;
    *x = (UI_SCREEN_W - UI_INFO_W) / 2 + step * 20;
    *y = (UI_SCREEN_H - UI_INFO_H) / 2 + step * 16;
    if (*y < UI_MENUBAR_H) {
        *y = UI_MENUBAR_H;
    }
    if (*x < 0) {
        *x = 0;
    }
    if (*x + UI_INFO_W > UI_SCREEN_W) {
        *x = UI_SCREEN_W - UI_INFO_W;
    }
    if (*y + UI_INFO_H > UI_SCREEN_H) {
        *y = UI_SCREEN_H - UI_INFO_H;
    }
    if (*x < 0) {
        *x = 0;
    }
    if (*y < UI_MENUBAR_H) {
        *y = UI_MENUBAR_H;
    }
}

void
app_info_show(const char *logical)
{
    UiState *ui;
    UiWindow *w;
    InfoWin *inf;
    int idx, e, x, y;

    if (logical == NULL || logical[0] == '\0') {
        ui_alert("The item could not be found.");
        return;
    }
    idx = find_info(logical);
    if (idx >= 0) {
        ui = ui_get();
        inf = info_of(&ui->windows[idx]);
        e = fill_info(inf, logical);
        if (e != 0) {
            ui_alert(fs_err_text(e));
            if (inf != NULL) {
                inf->in_use = 0;
            }
            ui->windows[idx].model = NULL;
            ui_window_destroy(idx);
            return;
        }
        ui_window_raise(idx);
        ui_mark_dirty();
        return;
    }

    inf = alloc_info();
    if (inf == NULL) {
        ui_alert("Too many windows to open.");
        return;
    }
    e = fill_info(inf, logical);
    if (e != 0) {
        inf->in_use = 0;
        ui_alert(fs_err_text(e));
        return;
    }
    place_info(&x, &y);
    idx = ui_window_create(UI_WK_DIALOG, "Info", x, y, UI_INFO_W, UI_INFO_H);
    if (idx < 0) {
        inf->in_use = 0;
        return;
    }
    ui = ui_get();
    w = &ui->windows[idx];
    w->model = inf;
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = UI_INFO_W;
    w->min_h = UI_INFO_H;
    w->draw_content = draw_info;
    w->event_content = info_event;
    w->close_query = info_close;
    ui_mark_dirty();
}
