#include <mgrxkeys.h>
#include "fileui/fileui.h"
#include "res/resources.h"
#include "shell/window.h"
#include "apps/help/topics.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "fs/description.h"
#include "shell/connections.h"
#include "platform/plat.h"
#include "shell/app.h"
#include "apps/editor/editor.h"
#include "net/profile.h"
#include "apps/picture/picture.h"
#include "apps/sound/sndinfo.h"
#include "apps/video/decoder.h"

#define INFO_TAG     0x494E464F
#define INFO_MAX     8
#define INFO_PAD     16
#define INFO_BOX     UI_CHECKBOX_SIZE
#define INFO_ATTR_N  4
/* Icon ends at 44. The PC8x8 group title hangs 4 px above the frame,
 * so y 60 leaves 12 px under the icon. Rows start at +16 inside the
 * frame. Both stamps use five rows and a 100 px frame. One Date row
 * uses four rows and an 84 px frame.
 * File attributes starts 16 px below General. Image, Video, Sound, or Track
 * follows File attributes or takes its place when hidden.
 * A file is only one of those. Sound is WAV, MP3, MIDI,
 * MOD, S3M, or XM. Track is one audio CD track. */
#define INFO_GEN_Y   60
#define INFO_FIELD_Y 16
#define INFO_FIELD_H 16
#define INFO_FIELD_TEXT_H 8
#define INFO_FIELD_BOTTOM 12
#define INFO_FIELDS_HEIGHT(rows) (INFO_FIELD_Y + ((rows) - 1) * INFO_FIELD_H \
                                  + INFO_FIELD_TEXT_H + INFO_FIELD_BOTTOM)
#define INFO_LABEL_X 14
#define INFO_VALUE_GAP 8
#define INFO_GROUP_GAP 16
#define INFO_GROUP_H 62
/* Keep the established clearance between the last group and the frame. */
#define INFO_BOTTOM_PAD 17
#define INFO_COMMENT_TOP 12
#define INFO_COMMENT_BOTTOM 10
#define INFO_VIDEO_ROWS 5
#define INFO_SOUND_BASE_ROWS 2
#define INFO_SOUND_MAX_ROWS 5

static const int k_attr_bit[INFO_ATTR_N] = {PLAT_ATTR_RDONLY, PLAT_ATTR_HIDDEN,
                                            PLAT_ATTR_SYSTEM, PLAT_ATTR_ARCH};

static const char *k_attr_name[INFO_ATTR_N] = {"Read only", "Hidden", "System",
                                               "Archive"};

typedef struct {
    FsDescription saved;
    UiTextArea area;
    int saving;
} InfoComment;

typedef struct {
    InfoComment *comment;
    int tag;
    int in_use;
    int remote;
    int modified_date_only;
    int show_attrs;
    int show_image;
    VideoInfo video;
    int show_video;
    int show_sound;
    int show_track;
    PicInfo image;
    SndInfo sound;
    char track_len[16];
    char track_start[16];
    int attrs;
    int pressed;
    int attr_focus;
    int over;
    const UiIcon *icon;
    char path[FS_PATH_N];
    char name[FS_NAME_N];
    char kind[24];
    char size_line[96];
    char where[FS_PATH_N];
    unsigned long created, modified;
} InfoWin;

typedef struct {
    const char *labels[INFO_SOUND_MAX_ROWS];
    const char *values[INFO_SOUND_MAX_ROWS];
    int count;
} InfoSoundFields;

static InfoWin g_info[INFO_MAX];
static int g_cascade;

static const char *k_row_label[5] = {
    "Kind:", "Size:", "Where:", "Created:", "Modified:"};

static const char *k_date_label[4] = {"Kind:", "Size:", "Where:", "Date:"};

static const char *k_image_label[2] = {"Pixel size:", "Color depth:"};

static const char *k_track_label[2] = {"Length:", "Start:"};

static InfoWin *info_of(const UiWindow *w);
static int fill_info(InfoWin *inf, const char *logical);
static void draw_attrs(const UiWindow *w, InfoWin *inf);
static void draw_info(UiWindow *w);
static int info_event(UiWindow *w, GrEvent *ev);
static int info_close(UiWindow *w);

static void
set_info_title(UiWindow *w, const InfoWin *inf)
{
    snprintf(w->title, sizeof(w->title), "Info: %.*s", (int)sizeof(w->title) - 7,
             inf->name);
}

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
kind_icon(int root, int drive, int is_dir, const char *name, const char *path)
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
    return icon_for_name(is_dir, name, path);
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
    } else if (fs_video_kind(name)) {
        s = fs_video_kind(name);
    } else {
        s = "Document";
    }
    copy_text(out, n, s);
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
    char sized[24];
    unsigned long bytes;
    int count, files, e;

    count = 0;
    files = 0;
    bytes = 0;
    e = fs_dir_usage(logical, &count, &bytes, &files);
    if (e != 0 && e != FS_ERR_TOOMANY) {
        copy_text(out, n, "-");
        return;
    }
    if (files == 0) {
        if (count == 1) {
            copy_text(out, n, "1 item");
        } else {
            sprintf(out, "%d items", count);
            if (n > 0) {
                out[n - 1] = '\0';
            }
        }
        return;
    }
    fs_format_size(bytes, sized, (int)sizeof(sized));
    if (count == 1) {
        sprintf(out, "1 item, %s", sized);
    } else {
        sprintf(out, "%d items, %s", count, sized);
    }
    if (n > 0) {
        out[n - 1] = '\0';
    }
}

static int
fill_track(InfoWin *inf, int letter, int number)
{
    static FsCdTrack tracks[PLAT_CD_MAX];
    const Volume *vol;
    int n, rc, i;

    vol = fs_volume_letter(letter);
    sprintf(inf->name, "Track %02d", number);
    fmt_vol_name(vol, letter, inf->where, (int)sizeof(inf->where));
    copy_text(inf->kind, (int)sizeof(inf->kind), "Audio track");
    inf->icon = icon_track();
    inf->show_attrs = 0;
    inf->show_image = 0;
    inf->show_video = 0;
    inf->show_sound = 0;
    inf->show_track = 1;
    inf->attrs = 0;
    inf->created = 0;
    inf->modified = 0;
    inf->modified_date_only = 0;
    inf->pressed = -1;
    inf->over = 0;
    copy_text(inf->size_line, (int)sizeof(inf->size_line), "-");
    copy_text(inf->track_len, (int)sizeof(inf->track_len), "-");
    copy_text(inf->track_start, (int)sizeof(inf->track_start), "-");
    n = 0;
    rc = fs_cd_audio(letter, tracks, PLAT_CD_MAX, &n);
    if (rc != 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (tracks[i].number != number) {
            continue;
        }
        fs_format_size(tracks[i].bytes, inf->size_line, (int)sizeof(inf->size_line));
        fs_cd_format_time(tracks[i].frames, inf->track_len,
                          (int)sizeof(inf->track_len));
        fs_cd_format_time(tracks[i].start_frame, inf->track_start,
                          (int)sizeof(inf->track_start));
        break;
    }
    return 0;
}

static int
fill_remote_info(InfoWin *inf, const char *folder, const FolderRecord *record)
{
    const ConnectionProfile *profile;
    const char *path;
    int is_dir;

    path = connection_path_remote(folder);
    if (!path) return ENOENT;
    profile = connection_profile_find(connection_path_id(folder));
    is_dir = (record->attr & FS_ATTR_DIR) != 0;
    inf->remote = 1;
    inf->show_video = 0;
    if (!is_dir && fs_video_kind(record->label)) {
        char logical[FS_PATH_N];

        if (fs_join(logical, sizeof(logical), folder, record->label) == 0) {
            inf->show_video = video_current_info(logical, &inf->video);
        }
    }
    copy_text(inf->path, sizeof(inf->path), folder);
    copy_text(inf->name, sizeof(inf->name), record->label);
    if (profile) {
        snprintf(inf->where, sizeof(inf->where), "%s: %s", profile->name, path);
    } else {
        copy_text(inf->where, sizeof(inf->where), path);
    }
    fmt_kind(0, 0, is_dir, inf->name, inf->kind, sizeof(inf->kind));
    inf->icon = kind_icon(0, 0, is_dir, inf->name, NULL);
    if (is_dir) {
        copy_text(inf->size_line, sizeof(inf->size_line), "-");
    } else {
        fs_format_size(record->size, inf->size_line, sizeof(inf->size_line));
    }
    inf->created = 0;
    inf->modified = record->mtime;
    inf->modified_date_only = (record->attr & FS_ATTR_DATE_ONLY) != 0;
    return 0;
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
    int tletter, tnumber;

    if (inf == NULL || logical == NULL || logical[0] == '\0') {
        return ENOENT;
    }
    copy_text(inf->path, (int)sizeof(inf->path), logical);
    inf->modified_date_only = 0;
    /* A track is not a file. Do not stat it. */
    if (fs_cd_track_path(logical, &tletter, &tnumber)) {
        return fill_track(inf, tletter, tnumber);
    }
    inf->pressed = -1;
    inf->attr_focus = 0;
    inf->over = 0;
    letter = fs_volume_of(logical);
    root = path_is_root(logical);
    vol = fs_volume_letter(letter);
    drive = vol ? vol->drive : plat_drive_kind(letter);
    created = 0;
    inf->modified = 0;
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
        inf->modified = zmtime;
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
        inf->modified = (unsigned long)st.st_mtime;
    }

    inf->show_image = !root && !is_dir && fs_is_image_name(inf->name);
    inf->show_video = 0;
    inf->show_sound = 0;
    inf->show_track = 0;
    memset(&inf->image, 0, sizeof(inf->image));
    memset(&inf->sound, 0, sizeof(inf->sound));
    inf->show_video = !root && !is_dir && video_current_info(logical, &inf->video);
    if (inf->show_image) {
        picture_get_info(logical, &inf->image);
    } else if (!root && !is_dir && snd_fmt_from_name(inf->name) != SND_INFO_NONE) {
        inf->show_sound = 1;
        sound_get_info(logical, &inf->sound);
    }
    fmt_kind(root, drive, is_dir, inf->name, inf->kind, (int)sizeof(inf->kind));
    inf->icon = kind_icon(root, drive, is_dir, inf->name, logical);
    if (root) {
        created = 0;
        /* An unread floppy or CD-ROM has not been listed. Leave it alone. */
        skip_stat = (drive == PLAT_DRIVE_FLOPPY || drive == PLAT_DRIVE_CDROM)
                    && (vol == NULL || !vol->media);
        if (!skip_stat && plat_host_path(logical, host, (int)sizeof(host)) == 0
            && stat(host, &st) == 0) {
            inf->modified = (unsigned long)st.st_mtime;
            if (!plat_creation_time(host, &created)) {
                created = 0;
            }
        } else {
            inf->modified = 0;
        }
    }
    inf->created = created;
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

    /* A foreign model can belong to an already unloaded app image. */
    if (w == NULL || !w->in_use || w->draw_content != draw_info) {
        return NULL;
    }
    inf = (InfoWin *)w->model;
    if (inf == NULL || inf->tag != INFO_TAG) {
        return NULL;
    }
    return inf;
}

static const char *
info_location(UiWindow *w)
{
    InfoWin *inf;

    inf = info_of(w);
    if (inf == NULL || !inf->in_use || inf->remote || inf->path[0] == '\0') {
        return NULL;
    }
    return inf->path;
}

static int
find_info(const char *path, const FolderRecord *record)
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
        if (inf == NULL || inf->remote != (record != NULL)) continue;
        if (record
                ? strcmp(inf->path, path) == 0 && strcmp(inf->name, record->label) == 0
                : plat_pathcasecmp(inf->path, path) == 0) {
            return i;
        }
    }
    return -1;
}

static int
font_w(GrFont *font, const char *s)
{
    if (s == NULL || font == NULL) {
        return 0;
    }
    return GrFontStringWidth(font, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
draw_fit_font(GrFont *font, int x, int y, const char *s, int max_w)
{
    char buf[FS_PATH_N];
    int n;

    if (s == NULL || font == NULL || max_w < 8) {
        return;
    }
    copy_text(buf, (int)sizeof(buf), s);
    n = (int)strlen(buf);
    while (n > 4 && font_w(font, buf) > max_w) {
        n--;
        buf[n] = '\0';
        buf[n - 1] = '.';
        buf[n - 2] = '.';
        buf[n - 3] = '.';
    }
    ui_text_font(font, x, y, buf, GrBlack(), GrWhite());
}

static void
draw_fit(int x, int y, const char *s, int max_w)
{
    draw_fit_font(&GrFont_PC8x14, x, y, s, max_w);
}

/* Both stamps are present. A missing stamp uses the single Date row. */
static int
info_both_dates(const InfoWin *inf)
{
    return inf->created != 0 && inf->modified != 0;
}

static int
info_general_h(const InfoWin *inf)
{
    return INFO_FIELDS_HEIGHT(info_both_dates(inf) ? 5 : 4);
}

static int
info_group_y(const InfoWin *inf)
{
    return INFO_GEN_Y + info_general_h(inf) + INFO_GROUP_GAP;
}

/* Labels share a colon column parked on the left inset. The longest
 * label starts at that inset, so a short label is not centered. */
static void
draw_fields(int gx, int gy, int gw, const char *const *labels,
            const char *const *values, int n)
{
    int i, x, y, w, lw, label_r, value_x, value_w;

    x = gx + INFO_LABEL_X;
    lw = 0;
    for (i = 0; i < n; i++) {
        w = font_w(&GrFont_PC8x8, labels[i]);
        if (w > lw) {
            lw = w;
        }
    }
    label_r = x + lw;
    value_x = label_r + INFO_VALUE_GAP;
    value_w = gx + gw - INFO_LABEL_X - value_x;
    if (value_w < 8) {
        value_w = 8;
    }
    y = gy + INFO_FIELD_Y;
    for (i = 0; i < n; i++) {
        w = font_w(&GrFont_PC8x8, labels[i]);
        ui_text_font(&GrFont_PC8x8, label_r - w, y, labels[i], GrBlack(), GrWhite());
        draw_fit_font(&GrFont_PC6x8, value_x, y, values[i], value_w);
        y += INFO_FIELD_H;
    }
}

static void
group_rect(const UiWindow *w, int top, int *x, int *y, int *gw, int *gh)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    *x = cx + INFO_PAD;
    *y = cy + top;
    *gw = cw - INFO_PAD * 2;
    *gh = INFO_GROUP_H;
}

static void
attr_box_at(const UiWindow *w, int i, int *x, int *y)
{
    InfoWin *inf;
    int gx, gy, gw, gh;

    inf = info_of(w);
    if (inf == NULL) {
        *x = 0;
        *y = 0;
        return;
    }
    group_rect(w, info_group_y(inf), &gx, &gy, &gw, &gh);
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
        lw = font_w(&GrFont_PC8x8, k_attr_name[i]);
        if (ui_in_rect(mx, my, x - 2, y - 2, INFO_BOX + 8 + lw + 6, 18)) {
            return i;
        }
    }
    return -1;
}

static void
draw_check(int x, int y, int on, int down)
{
    ui_draw_checkbox(x, y, INFO_BOX, on, down);
}

/* Metadata starts in the first slot below General or follows File attributes. */
static int
metadata_group_y(const InfoWin *inf)
{
    if (inf->show_attrs) {
        return info_group_y(inf) + INFO_GROUP_H + INFO_GROUP_GAP;
    }
    return info_group_y(inf);
}

static InfoSoundFields
sound_fields(const SndInfo *sound)
{
    const char *const tag_labels[] = {"Title:", "Artist:", "Album:"};
    const char *const tag_values[] = {sound->mp3_tags.title, sound->mp3_tags.artist,
                                      sound->mp3_tags.album};
    InfoSoundFields fields = {0};
    int i, format_row, detail_row;

    if (sound->fmt == SND_INFO_MP3) {
        for (i = 0; i < INFO_SOUND_MAX_ROWS - INFO_SOUND_BASE_ROWS; i++) {
            if (tag_values[i][0] != '\0') {
                fields.labels[fields.count] = tag_labels[i];
                fields.values[fields.count] = tag_values[i];
                fields.count++;
            }
        }
    }
    if (sound->fmt == SND_INFO_MP3 || sound->title_row) {
        detail_row = fields.count;
        format_row = detail_row + 1;
    } else {
        format_row = 0;
        detail_row = 1;
    }
    fields.labels[format_row] = "Format:";
    fields.labels[detail_row] = sound->title_row ? "Title:" : "Length:";
    fields.values[format_row] = sound->format[0] != '\0' ? sound->format : "-";
    fields.values[detail_row] = sound->extra[0] != '\0' ? sound->extra : "-";
    fields.count += INFO_SOUND_BASE_ROWS;
    return fields;
}

static int
info_base_height(const InfoWin *inf)
{
    int bottom;

    if (inf->show_video) {
        bottom = metadata_group_y(inf) + INFO_FIELDS_HEIGHT(INFO_VIDEO_ROWS);
    } else if (inf->show_sound) {
        bottom =
            metadata_group_y(inf) + INFO_FIELDS_HEIGHT(sound_fields(&inf->sound).count);
    } else if (inf->show_image || inf->show_track) {
        bottom = metadata_group_y(inf) + INFO_GROUP_H;
    } else if (inf->show_attrs) {
        bottom = info_group_y(inf) + INFO_GROUP_H;
    } else {
        bottom = INFO_GEN_Y + info_general_h(inf);
    }
    return UI_TITLEBAR_H + 2 * UI_FRAME + bottom + INFO_BOTTOM_PAD;
}

static int
remote_description(InfoWin *inf, FsDescription *d)
{
    FtpSession *session;
    FolderModel *model;
    char remote[FTP_FILE_PATH_N];
    int i, err = 0;

    session = app_connection_session(connection_path_id(inf->path));
    if (!session) {
        return 0;
    }
    model = fs_model_acquire(inf->path);
    if (!model) {
        return ENOMEM;
    }
    for (i = 0; i < model->listing.n; i++) {
        const FolderRecord *entry = &model->listing.ents[i];
        FILE *file;

        if ((entry->attr & FS_ATTR_DIR) || plat_pathcasecmp(entry->label, DESC_NAME)) {
            continue;
        }
        d->present = 1;
        if (entry->size > 1024UL * 1024) {
            err = EFBIG;
            break;
        }
        if (ftp_child_path(remote, sizeof(remote), connection_path_remote(inf->path),
                           entry->label)) {
            err = ENAMETOOLONG;
            break;
        }
        file = tmpfile();
        if (!file) {
            err = errno;
            break;
        }
        err = ftp_transfer(session, remote, file, 0, entry->size, DESC_NAME, NULL);
        if (!err && fseek(file, 0, SEEK_SET)) {
            err = EIO;
        }
        if (!err) {
            err = desc_read_stream(file, inf->name, d);
        }
        fclose(file);
        break;
    }
    fs_model_release(model);
    return err;
}

static int
comment_dirty(const InfoWin *inf)
{
    return inf->comment && inf->comment->saved.editable
           && strcmp(inf->comment->saved.text, inf->comment->area.text);
}

static void
load_comment(InfoWin *inf)
{
    InfoComment *c;
    int err;

    if (comment_dirty(inf) || inf->show_track
        || (!inf->remote
            && (path_is_root(inf->path)
                || fs_cd_cached_audio(fs_volume_of(inf->path))))) {
        return;
    }
    c = calloc(1, sizeof(*c));
    if (!c) {
        ui_error(fs_err_text(ENOMEM));
        return;
    }
    err = inf->remote ? remote_description(inf, &c->saved)
                      : desc_load(inf->path, &c->saved);
    free(inf->comment);
    inf->comment = NULL;
    if (err) {
        c->saved.editable = 0;
        strcpy(c->saved.text, "Cannot read DESCRIPT.ION.");
    }
    if (!c->saved.present && !c->saved.editable
        && (inf->remote || fs_zip_is_inside(inf->path)
            || !plat_local_drive(fs_volume_of(inf->path)))) {
        free(c);
        inf->attr_focus = 0;
        return;
    }
    inf->comment = c;
    ui_area_set(&c->area, c->saved.text, !c->saved.editable);
    if (!inf->show_attrs) {
        inf->attr_focus = INFO_ATTR_N;
    }
}

static int
save_comment(InfoWin *inf, int closing)
{
    int err;
    InfoComment *c = inf->comment;

    if (!comment_dirty(inf)) {
        return FINDER_TRUE;
    }
    if (c->saving) {
        return FINDER_FALSE;
    }
    c->saving = 1;
    for (;;) {
        const char *reason;
        char msg[192];

        err = desc_save(inf->path, &c->saved, c->area.text);
        if (!err) {
            app_folder_entry_changed(inf->path);
            break;
        }
        reason = err == EBUSY   ? "The item or its comment changed."
                 : err == EFBIG ? "The comment record exceeds 4096 bytes."
                                : fs_err_text(err);

        snprintf(msg, sizeof(msg), "Cannot save comment for %.50s.\n%.100s", inf->name,
                 reason);
        if (closing) {
            int answer = ui_confirm3(msg, "Discard", "Cancel", "Retry");

            if (answer == 2) {
                continue;
            }
            if (answer == 1) {
                ui_area_set(&c->area, c->saved.text, 0);
                err = 0;
            }
        } else {
            ui_error(msg);
        }
        break;
    }
    c->saving = 0;
    return !err;
}

int
app_info_save_all(void)
{
    int i;

    for (i = 0; i < INFO_MAX; i++) {
        if (g_info[i].in_use && !save_comment(&g_info[i], FINDER_TRUE)) {
            return FINDER_FALSE;
        }
    }
    return FINDER_TRUE;
}

static void
info_deactivate(UiWindow *w)
{
    InfoWin *inf = info_of(w);

    if (inf) {
        save_comment(inf, FINDER_FALSE);
    }
}

static int
comment_height(const InfoWin *inf)
{
    int available =
        UI_SCREEN_H - UI_MENUBAR_H - UI_SHADOW - info_base_height(inf) - INFO_GROUP_GAP;
    /* Six 10 px rows, with 3 px above and below the text. */
    int height = INFO_COMMENT_TOP + 6 * 10 + 6 + INFO_COMMENT_BOTTOM;

    while (height > available && height > 48) {
        height -= 10;
    }
    return height;
}

static int
info_outer_height(const InfoWin *inf)
{
    return info_base_height(inf)
           + (inf->comment ? INFO_GROUP_GAP + comment_height(inf) : 0);
}

static UiBox
comment_box(const UiWindow *w, const InfoWin *inf)
{
    int x, y, width, height, h = comment_height(inf);
    UiBox box = {0};

    ui_window_content_rect(w, &x, &y, &width, &height);
    box.x = x + INFO_PAD + 10;
    box.y = y + height - INFO_BOTTOM_PAD - h + INFO_COMMENT_TOP;
    box.w = width - 2 * (INFO_PAD + 10);
    box.h = h - INFO_COMMENT_TOP - INFO_COMMENT_BOTTOM;
    return box;
}

static int
info_ibeam(UiWindow *w, int x, int y)
{
    InfoWin *inf = info_of(w);

    return inf && inf->comment
           && ui_area_ibeam(&inf->comment->area, comment_box(w, inf), x, y);
}

static int
info_wheel(UiWindow *w, int x, int y, int dx, int dy)
{
    InfoWin *inf = info_of(w);
    UiBox box;

    (void)dx;
    if (!inf || !inf->comment) {
        return 0;
    }
    box = comment_box(w, inf);
    if (x < box.x || x >= box.x + box.w || y < box.y || y >= box.y + box.h) {
        return 0;
    }
    ui_area_wheel(&inf->comment->area, box, dy);
    ui_invalidate_window(w);
    return 1;
}

static const UiTextField *
info_edit_field(const UiWindow *w)
{
    InfoWin *inf = info_of(w);

    return inf && inf->comment && inf->attr_focus == INFO_ATTR_N
               ? &inf->comment->area.field
               : NULL;
}

static int
info_key(UiWindow *w, GrEvent *ev)
{
    InfoWin *inf = info_of(w);

    if (!inf || !inf->comment) {
        return 0;
    }
    if (ev->p1 == GrKey_Control_S && !(ev->kbstat & GRKBS_ALT)) {
        save_comment(inf, FINDER_FALSE);
        return 1;
    }
    if (!info_edit_field(w) || ui_tab_direction(ev)) {
        return 0;
    }
    if (!ui_area_event(&inf->comment->area, comment_box(w, inf), ev)) {
        return 0;
    }
    ui_invalidate_window(w);
    return 1;
}

static void
draw_image(const UiWindow *w, const InfoWin *inf)
{
    int gx, gy, gw, gh;
    char size_line[64], depth_line[64];
    const char *vals[2];

    if (!inf->show_image) return;
    group_rect(w, metadata_group_y(inf), &gx, &gy, &gw, &gh);
    ui_draw_group_font(gx, gy, gw, gh, "Image", &GrFont_PC8x8);
    size_line[0] = '\0';
    if (inf->image.width && inf->image.height) {
        sprintf(size_line, "%lu x %lu", inf->image.width, inf->image.height);
    }
    depth_line[0] = '\0';
    if (inf->image.depth) {
        sprintf(depth_line, "%d-bit%s", inf->image.depth,
                inf->image.palette ? ", palette" : "");
    }
    vals[0] = size_line[0] != '\0' ? size_line : "-";
    vals[1] = depth_line[0] != '\0' ? depth_line : "-";
    draw_fields(gx, gy, gw, k_image_label, vals, 2);
}

static void
draw_sound(const UiWindow *w, const InfoWin *inf)
{
    int gx, gy, gw, gh;
    InfoSoundFields fields;

    if (!inf->show_sound) return;
    group_rect(w, metadata_group_y(inf), &gx, &gy, &gw, &gh);
    fields = sound_fields(&inf->sound);
    gh = INFO_FIELDS_HEIGHT(fields.count);
    ui_draw_group_font(gx, gy, gw, gh, "Sound", &GrFont_PC8x8);
    draw_fields(gx, gy, gw, fields.labels, fields.values, fields.count);
}

static void
draw_track(const UiWindow *w, const InfoWin *inf)
{
    int gx, gy, gw, gh;
    const char *vals[2];

    if (!inf->show_track) {
        return;
    }
    group_rect(w, metadata_group_y(inf), &gx, &gy, &gw, &gh);
    ui_draw_group_font(gx, gy, gw, gh, "Track", &GrFont_PC8x8);
    vals[0] = inf->track_len[0] != '\0' ? inf->track_len : "-";
    vals[1] = inf->track_start[0] != '\0' ? inf->track_start : "-";
    draw_fields(gx, gy, gw, k_track_label, vals, 2);
}

static const char *
codec_label(const char *name)
{
    static const struct {
        const char *name, *label;
    } codecs[] = {{"mpeg1video", "MPEG-1"},
                  {"mpeg2video", "MPEG-2"},
                  {"mpeg4", "MPEG-4 Part 2"},
                  {"cinepak", "Cinepak"},
                  {"msvideo1", "Microsoft Video 1"},
                  {"msrle", "Microsoft RLE"},
                  {"mjpeg", "Motion JPEG"},
                  {"indeo3", "Indeo 3"},
                  {"flic", "FLIC"},
                  {"mp2", "MP2"},
                  {"mp3", "MP3"},
                  {"pcm_u8", "PCM 8-bit"},
                  {"pcm_s16le", "PCM 16-bit"},
                  {"pcm_s24le", "PCM 24-bit"}};
    unsigned i;

    for (i = 0; i < sizeof(codecs) / sizeof(codecs[0]); i++) {
        if (!strcmp(name, codecs[i].name)) return codecs[i].label;
    }
    return name[0] ? name : "-";
}

static void
draw_video_info(const UiWindow *w, const InfoWin *inf)
{
    static const char *const labels[INFO_VIDEO_ROWS] = {
        "Resolution:", "Length:", "Video codec:", "Audio codec:", "FPS:"};
    const VideoInfo *video = &inf->video;
    char resolution[32], duration[32] = "-", fps[24] = "-";
    const char *values[INFO_VIDEO_ROWS] = {resolution, duration, NULL, NULL, fps};
    int gx, gy, gw, gh;

    if (!inf->show_video) return;
    snprintf(resolution, sizeof(resolution), "%d x %d", video->width, video->height);
    if (video->duration) {
        unsigned long seconds = video->duration / 1000;

        snprintf(duration, sizeof(duration), "%lu:%02lu", seconds / 60, seconds % 60);
    }
    values[2] = codec_label(video->codec);
    values[3] = video->has_audio ? codec_label(video->audio_codec) : "None";
    if (video->fps_num > 0 && video->fps_den > 0) {
        int64_t hundredths =
            ((int64_t)video->fps_num * 100 + video->fps_den / 2) / video->fps_den;

        snprintf(fps, sizeof(fps), "%ld.%02d", (long)(hundredths / 100),
                 (int)(hundredths % 100));
    }
    group_rect(w, metadata_group_y(inf), &gx, &gy, &gw, &gh);
    ui_draw_group_font(gx, gy, gw, INFO_FIELDS_HEIGHT(INFO_VIDEO_ROWS), "Video",
                       &GrFont_PC8x8);
    draw_fields(gx, gy, gw, labels, values, INFO_VIDEO_ROWS);
}

static void
draw_info(UiWindow *w)
{
    InfoWin *inf;
    const char *vals[5];
    const char *const *labels;
    char created[48], modified[48], date[48];
    unsigned long stamp;
    int cx, cy, cw, ch, y, name_x, name_w;
    int gx, gy, gw, gh, rows, with_time;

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
    if (info_both_dates(inf)) {
        ui_format_timestamp(inf->created, created, sizeof(created), 1);
        ui_format_timestamp(inf->modified, modified, sizeof(modified),
                            !inf->modified_date_only);
        vals[3] = created;
        vals[4] = modified;
        labels = k_row_label;
        rows = 5;
    } else {
        if (inf->modified != 0) {
            stamp = inf->modified;
            with_time = !inf->modified_date_only;
        } else {
            stamp = inf->created;
            with_time = 1;
        }
        ui_format_timestamp(stamp, date, sizeof(date), with_time);
        vals[3] = date;
        labels = k_date_label;
        rows = 4;
    }
    gx = cx + INFO_PAD;
    gy = cy + INFO_GEN_Y;
    gw = cw - INFO_PAD * 2;
    gh = INFO_FIELDS_HEIGHT(rows);
    ui_draw_group_font(gx, gy, gw, gh, "General", &GrFont_PC8x8);
    draw_fields(gx, gy, gw, labels, vals, rows);
    draw_attrs(w, inf);
    draw_image(w, inf);
    draw_sound(w, inf);
    draw_video_info(w, inf);
    draw_track(w, inf);
    if (inf->comment) {
        UiBox box = comment_box(w, inf);

        ui_draw_group_font(gx, box.y - INFO_COMMENT_TOP, gw, comment_height(inf),
                           inf->comment->saved.editable ? "Comment"
                                                        : "Comment (read only)",
                           &GrFont_PC8x8);
        ui_area_draw(&inf->comment->area, box,
                     info_edit_field(w) != NULL
                         && ui_window_front() == (int)(w - ui_get()->windows));
    }
}

static void
draw_attrs(const UiWindow *w, InfoWin *inf)
{
    int gx, gy, gw, gh, i, x, y;

    if (inf == NULL || !inf->show_attrs) {
        return;
    }
    group_rect(w, info_group_y(inf), &gx, &gy, &gw, &gh);
    ui_draw_group_font(gx, gy, gw, gh, "File attributes", &GrFont_PC8x8);
    for (i = 0; i < INFO_ATTR_N; i++) {
        attr_box_at(w, i, &x, &y);
        draw_check(x, y, (inf->attrs & k_attr_bit[i]) != 0,
                   inf->pressed == i && inf->over);
        ui_text_font(&GrFont_PC8x8, x + INFO_BOX + 6, y + (INFO_BOX - 8) / 2,
                     k_attr_name[i], GrBlack(), GrWhite());
        if (i == inf->attr_focus && ui_window_front() == (int)(w - ui_get()->windows)) {
            ui_draw_focus_outline(x, y, INFO_BOX, INFO_BOX, UI_DEFAULT_RING);
        }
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
    if (bit == PLAT_ATTR_HIDDEN) {
        app_folder_entry_changed(inf->path);
    }
    if (bit == PLAT_ATTR_RDONLY) {
        editor_sync_lock(inf->path, (inf->attrs & PLAT_ATTR_RDONLY) ? 1 : 0);
        app_folder_sync_lock(inf->path);
        app_folder_note_readonly(inf->path, (inf->attrs & PLAT_ATTR_RDONLY) ? 1 : 0);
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
    inf->attr_focus = hit;
    inf->over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = (int)(w - ui->windows);
    ui_invalidate_window(w);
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
    ui_invalidate_window(w);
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
    ui_invalidate_window(w);
    if (go) {
        toggle_attr(inf, which);
    }
}

static int
info_event(UiWindow *w, GrEvent *ev)
{
    InfoWin *inf;
    int step;

    inf = info_of(w);
    if (!inf) return 0;
    if (ev->type == GREV_KEY) {
        int count = INFO_ATTR_N + (inf->comment != NULL);

        if (!inf->show_attrs) return 1;
        step = ui_tab_direction(ev);
        if (step != 0) {
            inf->attr_focus = (inf->attr_focus + step + count) % count;
            ui_invalidate_window(w);
        } else if (ev->p1 == ' ' || ev->p1 == GrKey_Return || ev->p1 == '\r') {
            toggle_attr(inf, inf->attr_focus);
        }
        return 1;
    }
    if (inf->comment && ui_area_event(&inf->comment->area, comment_box(w, inf), ev)) {
        inf->attr_focus = INFO_ATTR_N;
        if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
            ui_get()->tracking = UI_TRACK_BTN;
            ui_get()->track_win = (int)(w - ui_get()->windows);
        }
        ui_invalidate_window(w);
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
        if (!save_comment(inf, FINDER_TRUE)) return 0;
        free(inf->comment);
        inf->comment = NULL;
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
    if (*y + height + UI_SHADOW > UI_SCREEN_H) {
        *y = UI_SCREEN_H - height - UI_SHADOW;
    }
    if (*x < 0) {
        *x = 0;
    }
    if (*y < UI_MENUBAR_H) {
        *y = UI_MENUBAR_H;
    }
}

static int
fill_info_shown(InfoWin *inf, const char *logical)
{
    int walk, e;

    /* A track is not a directory. stat() is FindFirst, and on MS-DOS
     * that takes a playing disc out of play mode. */
    walk = logical != NULL && !path_is_root(logical)
           && !fs_cd_track_path(logical, NULL, NULL) && fs_is_dir(logical);
    if (walk) {
        ui_cursor_begin_wait();
        ui_frame();
    }
    e = fill_info(inf, logical);
    if (walk) {
        ui_cursor_end_wait();
    }
    return e;
}

static void
refresh_info_frame(UiWindow *w, const InfoWin *inf)
{
    int height, y;

    set_info_title(w, inf);
    height = info_outer_height(inf);
    if (height == w->h) {
        return;
    }
    y = w->y;
    if (y + height + UI_SHADOW > UI_SCREEN_H) {
        y = UI_SCREEN_H - height - UI_SHADOW;
    }
    w->min_h = height;
    ui_window_set_frame(w, w->x, y, w->w, height);
}

static void
show_info(const char *logical, const FolderRecord *record)
{
    UiState *ui;
    UiWindow *w;
    InfoWin *inf;
    int idx, e, x, y, height;

    if (logical == NULL || logical[0] == '\0') {
        ui_zoom_cancel();
        ui_error("The item could not be found.");
        return;
    }
    /* Get Info on the drive lists it. A successful list stores size
     * and label, the same values a folder window would show. */
    if (!record && path_is_root(logical)
        && fs_volume_is_removable(fs_volume_of(logical))) {
        ui_cursor_begin_wait();
        ui_frame();
        fs_volume_mount(fs_volume_of(logical));
        ui_cursor_end_wait();
        app_refresh_volume_chrome(logical);
    }
    idx = find_info(logical, record);
    if (idx >= 0) {
        ui = ui_get();
        w = &ui->windows[idx];
        inf = info_of(w);
        e = record ? fill_remote_info(inf, logical, record)
                   : fill_info_shown(inf, logical);
        if (e != 0) {
            ui_zoom_cancel();
            ui_error(fs_err_text(e));
            if (comment_dirty(inf)) return;
            if (inf != NULL) {
                free(inf->comment);
                inf->in_use = 0;
            }
            w->model = NULL;
            ui_window_destroy(idx);
            return;
        }
        ui_zoom_cancel();
        load_comment(inf);
        refresh_info_frame(w, inf);
        ui_window_raise(idx);
        ui_invalidate_window(w);
        return;
    }

    inf = alloc_info();
    if (inf == NULL) {
        ui_zoom_cancel();
        ui_error("Too many windows to open.");
        return;
    }
    e = record ? fill_remote_info(inf, logical, record) : fill_info_shown(inf, logical);
    if (e != 0) {
        inf->in_use = 0;
        ui_zoom_cancel();
        ui_error(fs_err_text(e));
        return;
    }
    load_comment(inf);
    height = info_outer_height(inf);
    place_info(&x, &y, height);
    idx = app_window_create(UI_WK_DIALOG, "Info", x, y, UI_INFO_W, height);
    if (idx < 0) {
        free(inf->comment);
        inf->in_use = 0;
        ui_zoom_cancel();
        return;
    }
    ui = ui_get();
    w = &ui->windows[idx];
    set_info_title(w, inf);
    w->model = inf;
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = UI_INFO_W;
    w->min_h = height;
    w->context_tag = HELP_INFO;
    w->draw_content = draw_info;
    w->event_content = info_event;
    w->close_query = info_close;
    w->deactivate = info_deactivate;
    w->edit_field = info_edit_field;
    w->capture_key = info_key;
    w->ibeam_at = info_ibeam;
    w->on_wheel = info_wheel;
    w->location = info_location;
    ui_invalidate_window(w);
}

void
app_info_show(const char *logical)
{
    show_info(logical, NULL);
}

void
app_info_show_remote(const char *folder, const FolderRecord *record)
{
    show_info(folder, record);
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
        if (inf == NULL || inf->remote || fs_volume_of(inf->path) != letter) {
            continue;
        }
        if (fill_info_shown(inf, inf->path) != 0) {
            continue;
        }
        load_comment(inf);
        refresh_info_frame(&ui->windows[i], inf);
        ui_invalidate_window(&ui->windows[i]);
    }
}
