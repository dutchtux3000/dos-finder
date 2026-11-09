#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "app/app.h"
#include "editor/editor.h"
#include "picture/picture.h"

#define INFO_TAG     0x494E464F
#define INFO_MAX     8
#define INFO_PAD     16
#define INFO_BOX     12
#define INFO_ATTR_N  4
/* First field baseline. Five rows of 20 end with Modified at 144,
 * so that text finishes at 158. The group frame starts at 176. */
#define INFO_ROWS_Y  64
#define INFO_ROW_H   20
#define INFO_GROUP_Y 176
#define INFO_GROUP_H 62
#define INFO_IMAGE_GAP 16
#define INFO_IMAGE_EXTRA (INFO_GROUP_H + INFO_IMAGE_GAP)

static const int k_attr_bit[INFO_ATTR_N] = {
    PLAT_ATTR_RDONLY, PLAT_ATTR_HIDDEN, PLAT_ATTR_SYSTEM, PLAT_ATTR_ARCH
};

static const char *k_attr_name[INFO_ATTR_N] = {
    "Read only", "Hidden", "System", "Archive"
};

typedef struct {
    int tag;
    int in_use;
    int show_attrs;
    int show_image;
    PicInfo image;
    int attrs;
    int pressed;
    int over;
    const UiIcon *icon;
    char path[FS_PATH_N];
    char name[FS_NAME_N];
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
static void draw_attrs(const UiWindow *w, InfoWin *inf);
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
    return icon_for_name(is_dir, name);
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
    } else if (fs_is_image_name(name)) {
        s = "Picture";
    } else if (fs_is_sound_name(name)) {
        s = "Sound";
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

    if (fs_zip_contains(logical)) {
        FolderEntry *ents;
        ents = (FolderEntry *)malloc((size_t)FS_MAX_ENTRIES * sizeof(FolderEntry));
        if (ents == NULL) {
            return ENOMEM;
        }
        e = fs_list_dir(logical, ents, FS_MAX_ENTRIES, &n);
        free(ents);
        if (e != 0 && e != FS_ERR_TOOMANY) {
            return e;
        }
        if (out) {
            *out = n;
        }
        return 0;
    }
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
    int e, letter, root, drive, is_dir, attrs, skip_stat;

    if (inf == NULL || logical == NULL || logical[0] == '\0') {
        return ENOENT;
    }
    copy_text(inf->path, (int)sizeof(inf->path), logical);
    inf->pressed = -1;
    inf->over = 0;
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
        if (drive == PLAT_DRIVE_FLOPPY || drive == PLAT_DRIVE_CDROM) {
            /* Stored by the open that listed the disc. Do not probe here. */
            if (vol != NULL && vol->media) {
                fmt_volume_size(vol->total_k, vol->free_k, inf->size_line,
                                (int)sizeof(inf->size_line));
            } else {
                inf->size_line[0] = '\0';
            }
        } else {
            if (plat_disk_space(letter, &total_k, &free_k) != 0) {
                if (vol) {
                    total_k = vol->total_k;
                    free_k = vol->free_k;
                } else {
                    total_k = 0;
                    free_k = 0;
                }
            }
            fmt_volume_size(total_k, free_k, inf->size_line,
                            (int)sizeof(inf->size_line));
        }
        inf->show_attrs = 0;
        inf->attrs = 0;
    } else if (fs_zip_is_inside(logical)) {
        unsigned long zsize, zmtime;
        zsize = 0;
        zmtime = 0;
        is_dir = 0;
        e = fs_zip_stat(logical, &is_dir, &zsize, &zmtime);
        if (e != 0) {
            return e;
        }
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
            fs_format_size(zsize, inf->size_line, (int)sizeof(inf->size_line));
        }
        inf->show_attrs = 0;
        inf->attrs = 0;
        created = 0;
        fmt_when(zmtime, inf->modified, (int)sizeof(inf->modified));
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
        if (plat_get_attrs(host, &attrs) == 0) {
            inf->show_attrs = 1;
            inf->attrs = attrs & PLAT_ATTR_MASK;
        } else {
            inf->show_attrs = 0;
            inf->attrs = 0;
        }
        if (!plat_creation_time(host, &created)) {
            created = 0;
        }
        fmt_when((unsigned long)st.st_mtime, inf->modified,
                 (int)sizeof(inf->modified));
    }

    inf->show_image = !root && !is_dir && fs_is_image_name(inf->name);
    if (inf->show_image) {
        picture_get_info(logical, &inf->image);
    }
    fmt_kind(root, drive, is_dir, inf->name, inf->kind, (int)sizeof(inf->kind));
    inf->icon = kind_icon(root, drive, is_dir, inf->name);
    if (root) {
        created = 0;
        /* An unread floppy or CD-ROM has not been listed. Leave it alone. */
        skip_stat = (drive == PLAT_DRIVE_FLOPPY || drive == PLAT_DRIVE_CDROM)
                    && (vol == NULL || !vol->media);
        if (!skip_stat
            && plat_host_path(logical, host, (int)sizeof(host)) == 0
            && stat(host, &st) == 0) {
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
            g_info[i].pressed = -1;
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
group_rect(const UiWindow *w, int *x, int *y, int *gw, int *gh)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    *x = cx + INFO_PAD;
    *y = cy + INFO_GROUP_Y;
    *gw = cw - INFO_PAD * 2;
    *gh = INFO_GROUP_H;
}

static void
attr_box_at(const UiWindow *w, int i, int *x, int *y)
{
    int gx, gy, gw, gh;

    group_rect(w, &gx, &gy, &gw, &gh);
    *x = gx + 14 + (i & 1) * (gw / 2);
    *y = gy + 16 + (i >> 1) * 24;
}

static int
hit_attr(const UiWindow *w, int mx, int my)
{
    InfoWin *inf;
    int i, x, y, lw;

    inf = info_of(w);
    if (inf == NULL || !inf->show_attrs) {
        return -1;
    }
    for (i = 0; i < INFO_ATTR_N; i++) {
        attr_box_at(w, i, &x, &y);
        lw = ui_text_width(k_attr_name[i]);
        if (ui_in_rect(mx, my, x - 2, y - 2, INFO_BOX + 8 + lw + 6, 18)) {
            return i;
        }
    }
    return -1;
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
draw_image_value(int x, int y, const char *text)
{
    ui_text(x, y, text[0] != '\0' ? text : "-", GrBlack(), GrWhite());
}

static void
draw_image(const UiWindow *w, const InfoWin *inf)
{
    int gx, gy, gw, gh, tx, tw, x, y;
    char value[64];

    if (!inf->show_image) return;
    group_rect(w, &gx, &gy, &gw, &gh);
    gy += INFO_IMAGE_EXTRA;
    GrBox(gx, gy, gx + gw - 1, gy + gh - 1, GrBlack());
    tx = gx + 10;
    tw = ui_text_width("Image");
    ui_fill_white(tx - 4, gy, tx + tw + 3, gy);
    ui_text(tx, gy - 7, "Image", GrBlack(), GrWhite());
    x = gx + 14;
    y = gy + 16;
    draw_bold(x, y, "Pixel size:");
    value[0] = '\0';
    if (inf->image.width && inf->image.height) {
        sprintf(value, "%lu x %lu", inf->image.width, inf->image.height);
    }
    draw_image_value(x + 112, y, value);
    y += INFO_ROW_H;
    draw_bold(x, y, "Color depth:");
    value[0] = '\0';
    if (inf->image.depth) {
        sprintf(value, "%d-bit%s", inf->image.depth,
                inf->image.palette ? ", palette" : "");
    }
    draw_image_value(x + 112, y, value);
}

static void
draw_info(UiWindow *w)
{
    InfoWin *inf;
    const char *vals[5];
    int cx, cy, cw, ch, i, y, lw, name_x, name_w;
    int label_r, value_x, value_w, vw;

    inf = info_of(w);
    if (inf == NULL) {
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    ui_icon_blit(cx + INFO_PAD, cy + 12, inf->icon, 0);

    name_x = cx + INFO_PAD + 32 + 8;
    y = cy + 12 + (32 - 14) / 2;
    name_w = cx + cw - INFO_PAD - name_x;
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
    y = cy + INFO_ROWS_Y;
    for (i = 0; i < 5; i++) {
        lw = bold_width(k_row_label[i]);
        draw_bold(label_r - lw, y, k_row_label[i]);
        draw_fit(value_x, y, vals[i], value_w);
        y += INFO_ROW_H;
    }
    draw_attrs(w, inf);
    draw_image(w, inf);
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
            d->text.readonly = locked ? 1 : 0;
        }
    }
}

static void
draw_attrs(const UiWindow *w, InfoWin *inf)
{
    int gx, gy, gw, gh, tw, tx, i, x, y;

    if (inf == NULL || !inf->show_attrs) {
        return;
    }
    group_rect(w, &gx, &gy, &gw, &gh);
    GrBox(gx, gy, gx + gw - 1, gy + gh - 1, GrBlack());
    tw = ui_text_width("File attributes");
    tx = gx + 10;
    ui_fill_white(tx - 4, gy, tx + tw + 3, gy);
    ui_text(tx, gy - 7, "File attributes", GrBlack(), GrWhite());
    for (i = 0; i < INFO_ATTR_N; i++) {
        attr_box_at(w, i, &x, &y);
        draw_check(x, y, (inf->attrs & k_attr_bit[i]) != 0,
                   inf->pressed == i && inf->over);
        ui_text(x + INFO_BOX + 6, y - 1, k_attr_name[i], GrBlack(), GrWhite());
    }
}

static void
toggle_attr(InfoWin *inf, int which)
{
    char host[PLAT_PATH_N];
    int e, bit, attrs, got;

    if (inf == NULL || !inf->show_attrs || which < 0 || which >= INFO_ATTR_N) {
        return;
    }
    bit = k_attr_bit[which];
    attrs = inf->attrs;
    if (attrs & bit) {
        attrs &= ~bit;
    } else {
        attrs |= bit;
    }
    e = plat_host_path(inf->path, host, (int)sizeof(host));
    if (e != 0) {
        ui_error(fs_err_text(e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e));
        return;
    }
    e = plat_set_attrs(host, attrs);
    if (e != 0) {
        ui_error(fs_err_text(e));
        return;
    }
    if (plat_get_attrs(host, &got) == 0) {
        inf->attrs = got & PLAT_ATTR_MASK;
    } else {
        inf->attrs = attrs & PLAT_ATTR_MASK;
    }
    if (bit == PLAT_ATTR_RDONLY) {
        sync_editor_lock(inf->path, (inf->attrs & PLAT_ATTR_RDONLY) ? 1 : 0);
        app_folder_sync_lock(inf->path);
        app_folder_note_readonly(inf->path,
                                 (inf->attrs & PLAT_ATTR_RDONLY) ? 1 : 0);
    }
    ui_mark_dirty();
}

static void
on_press(UiWindow *w, int mx, int my)
{
    InfoWin *inf;
    UiState *ui;
    int hit;

    inf = info_of(w);
    hit = hit_attr(w, mx, my);
    if (inf == NULL || hit < 0) {
        return;
    }
    inf->pressed = hit;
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
    if (inf == NULL || inf->pressed < 0) {
        return;
    }
    inf->over = (hit_attr(w, mx, my) == inf->pressed);
    ui_mark_dirty();
}

static void
on_release(UiWindow *w, int mx, int my)
{
    InfoWin *inf;
    int which, go;

    inf = info_of(w);
    if (inf == NULL) {
        return;
    }
    which = inf->pressed;
    go = which >= 0 && hit_attr(w, mx, my) == which;
    inf->pressed = -1;
    inf->over = 0;
    ui_mark_dirty();
    if (go) {
        toggle_attr(inf, which);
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
place_info(int *x, int *y, int height)
{
    int step;

    step = g_cascade % 5;
    g_cascade++;
    *x = (UI_SCREEN_W - UI_INFO_W) / 2 + step * 20;
    *y = (UI_SCREEN_H - height) / 2 + step * 16;
    if (*y < UI_MENUBAR_H) {
        *y = UI_MENUBAR_H;
    }
    if (*x < 0) {
        *x = 0;
    }
    if (*x + UI_INFO_W > UI_SCREEN_W) {
        *x = UI_SCREEN_W - UI_INFO_W;
    }
    if (*y + height > UI_SCREEN_H) {
        *y = UI_SCREEN_H - height;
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
    int idx, e, x, y, height;

    if (logical == NULL || logical[0] == '\0') {
        ui_error("The item could not be found.");
        return;
    }
    /* Get Info on the drive lists it. A successful list stores size
     * and label, the same values a folder window would show. */
    if (path_is_root(logical)
        && fs_volume_is_removable(fs_volume_of(logical))) {
        ui_cursor_begin_wait();
        ui_frame();
        fs_volume_mount(fs_volume_of(logical));
        ui_cursor_end_wait();
        app_refresh_volume_chrome(logical);
    }
    idx = find_info(logical);
    if (idx >= 0) {
        ui = ui_get();
        inf = info_of(&ui->windows[idx]);
        e = fill_info(inf, logical);
        if (e != 0) {
            ui_error(fs_err_text(e));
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
        ui_error("Too many windows to open.");
        return;
    }
    e = fill_info(inf, logical);
    if (e != 0) {
        inf->in_use = 0;
        ui_error(fs_err_text(e));
        return;
    }
    height = UI_INFO_H + (inf->show_image ? INFO_IMAGE_EXTRA : 0);
    place_info(&x, &y, height);
    idx = ui_window_create(UI_WK_DIALOG, "Info", x, y, UI_INFO_W, height);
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

void
app_info_refresh_volume(int letter)
{
    UiState *ui;
    InfoWin *inf;
    int i;

    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        inf = info_of(&ui->windows[i]);
        if (inf == NULL || fs_volume_of(inf->path) != letter) {
            continue;
        }
        if (fill_info(inf, inf->path) != 0) {
            continue;
        }
        ui_mark_dirty();
    }
}
