#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "fs/fs.h"
#include "apps/picture/picfmt.h"
#include "platform/plat.h"
#include "shell/types.h"

int
fs_volume_of(const char *logical)
{
    if (logical == NULL || logical[1] != ':') {
        return 0;
    }
    return (int)toupper((unsigned char)logical[0]);
}

int
fs_desktop_path(char *out, int n)
{
    char install[FS_PATH_N];

    if (plat_install_dir(install, (int)sizeof(install)) != 0) {
        return -1;
    }
    return fs_join(out, n, install, "DESKTOP");
}

int
fs_join(char *out, int n, const char *dir, const char *name)
{
    int ld, ln;
    char sep;

    if (out == NULL || n < 4 || dir == NULL || name == NULL) {
        return -1;
    }
    ld = (int)strlen(dir);
    ln = (int)strlen(name);
    sep = '/';
    if (ld > 0 && (dir[ld - 1] == '/' || dir[ld - 1] == '\\')) {
        if (ld + ln + 1 > n) {
            return -1;
        }
        memcpy(out, dir, (size_t)ld);
        memcpy(out + ld, name, (size_t)ln + 1);
        return 0;
    }
    if (ld + 1 + ln + 1 > n) {
        return -1;
    }
    memcpy(out, dir, (size_t)ld);
    out[ld] = sep;
    memcpy(out + ld + 1, name, (size_t)ln + 1);
    return 0;
}

int
fs_parent(const char *path, char *out, int n)
{
    int i, len;

    if (path == NULL || out == NULL) {
        return -1;
    }
    len = (int)strlen(path);
    if (len < 3) {
        return -1;
    }
    i = len - 1;
    while (i > 2 && (path[i] == '/' || path[i] == '\\')) {
        i--;
    }
    while (i > 2 && path[i] != '/' && path[i] != '\\') {
        i--;
    }
    if (i <= 2) {
        if (n < 4) {
            return -1;
        }
        out[0] = (char)toupper((unsigned char)path[0]);
        out[1] = ':';
        out[2] = '/';
        out[3] = '\0';
        return 0;
    }
    if (i + 1 > n) {
        return -1;
    }
    memcpy(out, path, (size_t)i);
    out[i] = '\0';
    return 0;
}

int
fs_basename(const char *path, char *out, int n)
{
    const char *p, *s;
    int len;

    if (path == NULL || out == NULL || n < 2) {
        return -1;
    }
    p = path;
    s = path;
    while (*p) {
        if (*p == '/' || *p == '\\') {
            s = p + 1;
        }
        p++;
    }
    if (s[0] == '\0') {
        out[0] = (char)toupper((unsigned char)path[0]);
        out[1] = ':';
        out[2] = '\0';
        return 0;
    }
    len = (int)strlen(s);
    if (len >= n) {
        len = n - 1;
    }
    memcpy(out, s, (size_t)len);
    out[len] = '\0';
    return 0;
}

void
fs_fit_path(char *out, int n, const char *path, int max_chars)
{
    int len, name_off, head, tail, i, p;
    char tmp[FS_PATH_N];

    if (out == NULL || n < 2) {
        return;
    }
    if (path == NULL) {
        path = "";
    }
    if (max_chars < 1) {
        max_chars = 1;
    }
    if (max_chars > n - 1) {
        max_chars = n - 1;
    }
    if (max_chars > FS_PATH_N - 1) {
        max_chars = FS_PATH_N - 1;
    }
    len = (int)strlen(path);
    if (len <= max_chars) {
        memcpy(out, path, (size_t)len);
        out[len] = '\0';
        return;
    }
    name_off = 0;
    for (i = 0; i < len; i++) {
        if (path[i] == '/' || path[i] == '\\') {
            name_off = i + 1;
        }
    }
    if (name_off <= 0 || name_off >= len) {
        tail = len / 3;
        if (tail < 1) {
            tail = 1;
        }
        if (tail > len - 1) {
            tail = len - 1;
        }
        head = len - tail;
    } else {
        head = name_off;
        tail = len - name_off;
    }
    /* Drop the middle of the location before touching the file name. */
    while (head + 3 + tail > max_chars) {
        if (head > 1) {
            head--;
        } else if (tail > 1) {
            tail--;
        } else if (head > 0) {
            head--;
        } else if (tail > 0) {
            tail--;
        } else {
            break;
        }
    }
    if (head + 3 + tail > max_chars) {
        memcpy(out, path, (size_t)max_chars);
        out[max_chars] = '\0';
        return;
    }
    p = 0;
    if (head > 0) {
        memcpy(tmp + p, path, (size_t)head);
        p += head;
    }
    memcpy(tmp + p, "...", 3);
    p += 3;
    if (tail > 0) {
        memcpy(tmp + p, path + (len - tail), (size_t)tail);
        p += tail;
    }
    tmp[p] = '\0';
    memcpy(out, tmp, (size_t)p + 1);
}

int
fs_valid_83(const char *name)
{
    int i, stem, ext, seen_dot;
    unsigned char c;

    if (name == NULL || name[0] == '\0') {
        return FINDER_FALSE;
    }
    if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) {
        return FINDER_FALSE;
    }
    stem = 0;
    ext = 0;
    seen_dot = 0;
    for (i = 0; name[i] != '\0'; i++) {
        c = (unsigned char)name[i];
        if (c == '.') {
            if (seen_dot || stem == 0) {
                return FINDER_FALSE;
            }
            seen_dot = 1;
            continue;
        }
        if (c <= (unsigned char)' ' || c > 0x7E) {
            return FINDER_FALSE;
        }
        if (strchr("\"*+,/:;<=>?[]\\|", (int)c) != NULL) {
            return FINDER_FALSE;
        }
        if (seen_dot) {
            ext++;
            if (ext > 3) {
                return FINDER_FALSE;
            }
        } else {
            stem++;
            if (stem > 8) {
                return FINDER_FALSE;
            }
        }
    }
    if (seen_dot && ext == 0) {
        return FINDER_FALSE;
    }
    return stem >= 1;
}

int
fs_is_text_name(const char *name)
{
    const char *dot;

    if (name == NULL) {
        return FINDER_FALSE;
    }
    dot = strrchr(name, '.');
    if (dot == NULL) {
        return FINDER_FALSE;
    }
    /* .BAT is an application. .LOG and plain-text .DOC use the document icon. */
    if (plat_pathcasecmp(dot, ".BAT") == 0) {
        return FINDER_FALSE;
    }
    if (plat_pathcasecmp(dot, ".TXT") == 0 || plat_pathcasecmp(dot, ".MD") == 0
        || plat_pathcasecmp(dot, ".C") == 0 || plat_pathcasecmp(dot, ".H") == 0
        || plat_pathcasecmp(dot, ".LOG") == 0 || plat_pathcasecmp(dot, ".DOC") == 0) {
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

int
fs_is_app_name(const char *name)
{
    const char *dot;

    if (name == NULL) {
        return FINDER_FALSE;
    }
    dot = strrchr(name, '.');
    if (dot == NULL) {
        return FINDER_FALSE;
    }
    return plat_pathcasecmp(dot, ".EXE") == 0 || plat_pathcasecmp(dot, ".COM") == 0
           || plat_pathcasecmp(dot, ".BAT") == 0;
}

int
fs_is_image_name(const char *name)
{
    return pic_fmt_from_name(name) != 0;
}

/* MID and MIDI, then WAV, MP3, MOD, S3M, and XM. The factory association
 * rows in src/host/assoc.c list these same seven suffixes. */
int
fs_is_midi_name(const char *name)
{
    const char *dot;

    if (name == NULL) {
        return FINDER_FALSE;
    }
    dot = strrchr(name, '.');
    if (dot == NULL) {
        return FINDER_FALSE;
    }
    return plat_pathcasecmp(dot, ".MID") == 0 || plat_pathcasecmp(dot, ".MIDI") == 0;
}

const char *
fs_video_kind(const char *name)
{
    const char *dot = name ? strrchr(name, '.') : NULL;

    if (!dot) return NULL;
    if (!plat_pathcasecmp(dot, ".MPG") || !plat_pathcasecmp(dot, ".MPEG")
        || !plat_pathcasecmp(dot, ".M1V")) {
        return "MPEG video";
    }
    if (!plat_pathcasecmp(dot, ".AVI")) return "AVI movie";
    if (!plat_pathcasecmp(dot, ".MOV")) return "QuickTime movie";
    if (!plat_pathcasecmp(dot, ".FLI") || !plat_pathcasecmp(dot, ".FLC")
        || !plat_pathcasecmp(dot, ".FLX")) {
        return "FLIC animation";
    }
    return NULL;
}

int
fs_is_sound_name(const char *name)
{
    const char *dot;

    if (name == NULL) {
        return FINDER_FALSE;
    }
    dot = strrchr(name, '.');
    if (dot == NULL) {
        return FINDER_FALSE;
    }
    return plat_pathcasecmp(dot, ".WAV") == 0 || plat_pathcasecmp(dot, ".MP3") == 0
           || plat_pathcasecmp(dot, ".MOD") == 0 || plat_pathcasecmp(dot, ".S3M") == 0
           || plat_pathcasecmp(dot, ".XM") == 0 || fs_is_midi_name(name);
}

int
fs_is_zip_name(const char *name)
{
    const char *dot;

    if (name == NULL) {
        return FINDER_FALSE;
    }
    dot = strrchr(name, '.');
    if (dot == NULL) {
        return FINDER_FALSE;
    }
    return plat_pathcasecmp(dot, ".ZIP") == 0;
}

int
fs_kind(const FolderEntry *e)
{
    return e != NULL ? fs_name_kind(e->label, e->attr) : 3;
}

int
fs_name_kind(const char *name, unsigned attr)
{
    if (attr & FS_ATTR_DIR) {
        return 0;
    }
    if (attr & FS_ATTR_TRACK) {
        return 5;
    }
    if (fs_is_app_name(name)) {
        return 2;
    }
    if (fs_is_text_name(name)) {
        return 1;
    }
    if (fs_is_image_name(name)) {
        return 4;
    }
    if (fs_video_kind(name)) return 6;
    if (fs_is_sound_name(name)) {
        return 5;
    }
    return 3;
}

const char *
fs_kind_label(const char *name, unsigned attr)
{
    switch (fs_name_kind(name, attr)) {
    case 0:
        return "Folder";
    case 1:
        return "Text";
    case 2:
        return "Application";
    case 4:
        return "Picture";
    case 5:
        return "Sound";
    case 6:
        return fs_video_kind(name);
    default:
        return "Document";
    }
}

/* DOS LFN syntax also keeps Linux-created names usable on DOS. */
int
fs_valid_component(const char *name)
{
    int i;
    unsigned char c;

    if (name == NULL || name[0] == '\0') {
        return FINDER_FALSE;
    }
    for (i = 0; name[i] != '\0'; i++) {
        c = (unsigned char)name[i];
        if (i >= FS_NAME_N - 1 || c < 32 || c == 127
            || strchr("\\/:*?\"<>|", c) != NULL) {
            return FINDER_FALSE;
        }
    }
    return name[i - 1] != ' ' && name[i - 1] != '.';
}

int
fs_name_max(const char *dir)
{
    int component, path, left, lfn;

    if (dir == NULL) {
        return 0;
    }
    lfn = plat_name_limits(dir, &component, &path);
    left = path - 1 - (int)strlen(dir);
    if (dir[0] != '\0' && dir[strlen(dir) - 1] != '/' && dir[strlen(dir) - 1] != '\\') {
        left--;
    }
    if (!lfn && component > 12) {
        component = 12;
    }
    return component < left ? component : left;
}

int
fs_valid_name(const char *dir, const char *name)
{
    int component, path, lfn;
    char joined[FS_PATH_N];

    if (dir == NULL || !fs_valid_component(name)) {
        return FINDER_FALSE;
    }
    lfn = plat_name_limits(dir, &component, &path);
    return (lfn || fs_valid_83(name)) && (int)strlen(name) <= component
           && fs_join(joined, sizeof(joined), dir, name) == 0
           && (int)strlen(joined) < path;
}

/* Preserve the extension where possible. 8.3 disks use STEM~1.EXT on a
 * collision; LFN disks use Stem (1).ext. Illegal characters become '_'. */
int
fs_fit_copy_name(const char *name, int dir, int lfn, int limit, int number, char *out)
{
    char stem[1024], ext[1024], suffix[16];
    const char *dot;
    int i, sl, el, room, c;

    dot = dir ? NULL : strrchr(name, '.');
    sl = dot != NULL && dot != name ? (int)(dot - name) : (int)strlen(name);
    el = dot != NULL && dot != name ? (int)strlen(dot + 1) : 0;
    if (sl >= (int)sizeof(stem) || el >= (int)sizeof(ext)) {
        return ENAMETOOLONG;
    }
    for (i = 0; i < sl; i++) {
        c = (unsigned char)name[i];
        if (c < 32 || c == 127 || strchr("\\/:*?\"<>|", c) != NULL
            || (!lfn && (c <= ' ' || c > 126 || strchr(".+,;=[]", c) != NULL))) {
            c = '_';
        }
        stem[i] = lfn ? (char)c : (char)toupper(c);
    }
    while (sl > 0 && (stem[sl - 1] == '.' || stem[sl - 1] == ' ')) {
        sl--;
    }
    if (sl == 0) {
        stem[sl++] = '_';
    }
    for (i = 0; i < el; i++) {
        c = (unsigned char)dot[1 + i];
        if (c < 32 || c == 127 || strchr("\\/:*?\"<>|", c) != NULL
            || (!lfn && (c <= ' ' || c > 126 || strchr(".+,;=[]", c) != NULL))) {
            c = '_';
        }
        ext[i] = lfn ? (char)c : (char)toupper(c);
    }
    while (el > 0 && (ext[el - 1] == '.' || ext[el - 1] == ' ')) {
        el--;
    }
    suffix[0] = '\0';
    if (number > 0) {
        sprintf(suffix, lfn ? " (%d)" : "~%d", number);
    }
    /* Replacement names stay compact instead of consuming the whole path
     * budget. This also avoids DOSBox-X directory-cache overflows with
     * near-255-byte components in a mounted host directory. Valid names
     * are kept verbatim and never pass through this conversion. */
    room = limit < 63 ? limit : 63;
    if (!lfn && room > 12) {
        room = 12;
    }
    if (!lfn && el > 3) {
        el = 3;
    }
    /* Leave at least one stem byte before a collision suffix. */
    if (el > room - (int)strlen(suffix) - 2) {
        el = room - (int)strlen(suffix) - 2;
    }
    if (el < 0) {
        el = 0;
    }
    room -= (int)strlen(suffix) + (el > 0 ? el + 1 : 0);
    if (!lfn && room > 8 - (int)strlen(suffix)) {
        room = 8 - (int)strlen(suffix);
    }
    if (room < 1) {
        return ENAMETOOLONG;
    }
    if (sl > room) {
        sl = room;
    }
    while (sl > 1 && (stem[sl - 1] == '.' || stem[sl - 1] == ' ')) {
        sl--;
    }
    memcpy(out, stem, (size_t)sl);
    strcpy(out + sl, suffix);
    sl += (int)strlen(suffix);
    if (el > 0) {
        out[sl++] = '.';
        memcpy(out + sl, ext, (size_t)el);
        sl += el;
    }
    out[sl] = '\0';
    return fs_valid_component(out) && (lfn || fs_valid_83(out)) ? 0 : FS_ERR_BADNAME;
}

void
fs_retarget_path(char *path, int n, const char *oldp, const char *newp)
{
    char tmp[FS_PATH_N], rest[FS_PATH_N];
    int lo, lp;

    if (path == NULL || path[0] == '\0' || oldp == NULL || newp == NULL || n < 2) {
        return;
    }
    lo = (int)strlen(oldp);
    lp = (int)strlen(path);
    if (plat_pathcasecmp(path, oldp) == 0) {
        strncpy(path, newp, (size_t)n - 1);
        path[n - 1] = '\0';
        return;
    }
    if (lp <= lo || lo >= FS_PATH_N) {
        return;
    }
    memcpy(tmp, path, (size_t)lo);
    tmp[lo] = '\0';
    if (plat_pathcasecmp(tmp, oldp) != 0) {
        return;
    }
    if (path[lo] != '/' && path[lo] != '\\') {
        return;
    }
    strncpy(rest, path + lo, FS_PATH_N - 1);
    rest[FS_PATH_N - 1] = '\0';
    if ((int)strlen(newp) + (int)strlen(rest) >= n) {
        return;
    }
    strcpy(path, newp);
    strcat(path, rest);
}
