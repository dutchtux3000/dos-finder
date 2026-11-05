#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <errno.h>
#ifdef __DJGPP__
#include <dir.h>
#include <fcntl.h>
#endif
#include "fs/fs.h"
#include "platform/plat.h"

#ifndef FINDER_INSTALL
static FolderModel g_models[8];

static int
kind_rank(const FolderEntry *e)
{
    return fs_kind(e);
}

static int
cmp_ent(const FolderEntry *a, const FolderEntry *b, int sort, int dir)
{
    int r, ka, kb, da, db;
    /* Folders stay above files for every column and both directions. */
    da = (a->attr & FS_ATTR_DIR) ? 0 : 1;
    db = (b->attr & FS_ATTR_DIR) ? 0 : 1;
    if (da != db) {
        return da - db;
    }
    r = 0;
    switch (sort) {
    case 1:
        if (a->size < b->size) {
            r = -1;
        } else if (a->size > b->size) {
            r = 1;
        } else {
            r = plat_pathcasecmp(a->label, b->label);
        }
        break;
    case 2:
        ka = kind_rank(a);
        kb = kind_rank(b);
        if (ka != kb) {
            r = ka - kb;
        } else {
            r = plat_pathcasecmp(a->label, b->label);
        }
        break;
    case 3:
        if (a->mtime < b->mtime) {
            r = -1;
        } else if (a->mtime > b->mtime) {
            r = 1;
        } else {
            r = plat_pathcasecmp(a->label, b->label);
        }
        break;
    default:
        r = plat_pathcasecmp(a->label, b->label);
        break;
    }
    if (dir) {
        r = -r;
    }
    return r;
}

void
fs_model_sort(FolderModel *m)
{
    int i, j;
    char anchor_name[32], primary_name[32];
    FolderEntry tmp;
    if (m == NULL) {
        return;
    }
    /* The anchor and the primary follow their files through the sort,
     * so a later Shift-click still starts at the file that was clicked. */
    anchor_name[0] = '\0';
    primary_name[0] = '\0';
    if (m->anchor >= 0 && m->anchor < m->n) {
        strncpy(anchor_name, m->ents[m->anchor].label, sizeof(anchor_name) - 1);
        anchor_name[sizeof(anchor_name) - 1] = '\0';
    }
    if (m->primary >= 0 && m->primary < m->n) {
        strncpy(primary_name, m->ents[m->primary].label, sizeof(primary_name) - 1);
        primary_name[sizeof(primary_name) - 1] = '\0';
    }
    for (i = 0; i < m->n; i++) {
        for (j = i + 1; j < m->n; j++) {
            if (cmp_ent(&m->ents[j], &m->ents[i], m->sort, m->sort_dir) < 0) {
                tmp = m->ents[i];
                m->ents[i] = m->ents[j];
                m->ents[j] = tmp;
            }
        }
    }
    if (anchor_name[0] != '\0') {
        m->anchor = -1;
        for (i = 0; i < m->n; i++) {
            if (plat_pathcasecmp(m->ents[i].label, anchor_name) == 0) {
                m->anchor = i;
                break;
            }
        }
    }
    if (primary_name[0] != '\0') {
        m->primary = -1;
        for (i = 0; i < m->n; i++) {
            if (plat_pathcasecmp(m->ents[i].label, primary_name) == 0) {
                m->primary = i;
                break;
            }
        }
    }
}

void
fs_model_choose_column(FolderModel *m, int sort, int from_list)
{
    if (m == NULL) {
        return;
    }
    /* A new folder is already name, ascending. Treating "same column"
     * as a toggle would turn A-Z into Z-A the first time icon view
     * becomes a list. */
    if (from_list && m->sort == sort) {
        m->sort_dir = !m->sort_dir;
    } else {
        m->sort = sort;
        m->sort_dir = 0;
    }
    m->view = 1;
    fs_model_sort(m);
}

void
fs_model_layout_xy(FolderModel *m, int pad, int cell_w, int cell_h, int content_w)
{
    int cols, i;
    if (m == NULL) {
        return;
    }
    cols = (content_w - pad) / cell_w;
    if (cols < 1) {
        cols = 1;
    }
    for (i = 0; i < m->n; i++) {
        m->ents[i].x = pad + (i % cols) * cell_w;
        m->ents[i].y = pad + (i / cols) * cell_h;
    }
}
#endif /* !FINDER_INSTALL */

static int
year_is_leap(unsigned int year)
{
    return (year % 4u) == 0u
        && ((year % 100u) != 0u || (year % 400u) == 0u);
}

unsigned long
fs_fat_mtime(unsigned int date, unsigned int time)
{
    static const int mdays[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    unsigned int year, month, day, hour, min, sec, y;
    unsigned long days, clock, dim;

    date &= 0xffffu;
    time &= 0xffffu;
    if (date == 0) {
        return 0;
    }
    day = date & 31u;
    month = (date >> 5) & 15u;
    year = ((date >> 9) & 127u) + 1980u;
    sec = (time & 31u) * 2u;
    min = (time >> 5) & 63u;
    hour = (time >> 11) & 31u;
    if (month < 1u || month > 12u || hour > 23u || min > 59u) {
        return 0;
    }
    dim = (unsigned long)mdays[month - 1u];
    if (month == 2u && year_is_leap(year)) {
        dim++;
    }
    if (day < 1u || (unsigned long)day > dim) {
        return 0;
    }
    days = 0;
    for (y = 1970u; y < year; y++) {
        days += 365ul + (unsigned long)year_is_leap(y);
    }
    for (y = 1u; y < month; y++) {
        dim = (unsigned long)mdays[y - 1u];
        if (y == 2u && year_is_leap(year)) {
            dim++;
        }
        days += dim;
    }
    days += (unsigned long)(day - 1u);
    if (days > (unsigned long)-1 / 86400ul) {
        return 0;
    }
    days *= 86400ul;
    clock = (unsigned long)hour * 3600ul
        + (unsigned long)min * 60ul
        + (unsigned long)sec;
    if (days > (unsigned long)-1 - clock) {
        return 0;
    }
    return days + clock;
}

static int
is_dot_or_dotdot(const char *name)
{
    return name[0] == '.' && (name[1] == '\0'
        || (name[1] == '.' && name[2] == '\0'));
}

static void
store_entry_name(FolderEntry *e, const char *name)
{
    int nl;

    memset(e, 0, sizeof(*e));
    nl = (int)strlen(name);
    if (nl > 31) {
        nl = 31;
    }
    memcpy(e->label, name, (size_t)nl);
    e->label[nl] = '\0';
    if (nl > 12) {
        nl = 12;
    }
    memcpy(e->name83, name, (size_t)nl);
    e->name83[nl] = '\0';
}

#ifdef __DJGPP__
/* readdir lowercases an 8.3 name unless the volume preserves case. */
static void
fold_dos_name(char *name)
{
    char *p;

    if (_preserve_fncase() || !_is_DOS83(name)) {
        return;
    }
    for (p = name; *p != '\0'; p++) {
        if (*p >= 'A' && *p <= 'Z') {
            *p = (char)(*p + ('a' - 'A'));
        }
    }
}

/* An LFN search keeps a handle until FindNext reports the end.
 * Stopping at FS_MAX_ENTRIES names has to close that handle. A short-name
 * search has no handle. */
static void
dos_find_close(struct ffblk *ff)
{
    if (memcmp(ff->lfn_magic, "LFN32", 5) == 0 && ff->lfn_handle != 0) {
        _lfn_find_close(ff->lfn_handle);
        ff->lfn_handle = 0;
    }
}

static int
dos_find_spec(char *spec, int n, const char *host)
{
    int len, slash;

    len = (int)strlen(host);
    slash = (len == 0 || (host[len - 1] != '/' && host[len - 1] != '\\'));
    if (len + slash + 3 >= n) {
        return -1;
    }
    memcpy(spec, host, (size_t)len);
    if (slash) {
        spec[len++] = '/';
    }
    spec[len++] = '*';
    spec[len++] = '.';
    spec[len++] = '*';
    spec[len] = '\0';
    return 0;
}
#endif

#ifndef __DJGPP__
/* The listing already called stat. Owner, then group, then other.
 * The same bits apply to a file and a directory. */
static int
mode_readonly(const struct stat *st)
{
    if (st->st_uid == geteuid()) {
        return (st->st_mode & S_IWUSR) == 0;
    }
    if (st->st_gid == getegid()) {
        return (st->st_mode & S_IWGRP) == 0;
    }
    return (st->st_mode & S_IWOTH) == 0;
}
#endif

/* Every folder on a CD-ROM is read-only. The host directory can still
 * have a write bit, as the Linux D.CD marker does. */
static void
mark_cdrom_folders(const char *logical, FolderEntry *ents, int n)
{
    int i, letter;

    letter = fs_volume_of(logical);
    if (letter == 0 || plat_drive_kind(letter) != PLAT_DRIVE_CDROM) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (ents[i].attr & FS_ATTR_DIR) {
            ents[i].attr |= FS_ATTR_RDONLY;
        }
    }
}

static int
fill_dir_ents(const char *logical, FolderEntry *ents, int max, int *out_n)
{
    char host[PLAT_PATH_N];
    int err, n, trunc;

    if (out_n) {
        *out_n = 0;
    }
    if (logical == NULL || ents == NULL || max < 0) {
        return -1;
    }
#ifndef FINDER_INSTALL
    if (fs_zip_contains(logical)) {
        err = fs_zip_list(logical, ents, max, out_n);
        if ((err == 0 || err == FS_ERR_TOOMANY) && out_n != NULL) {
            mark_cdrom_folders(logical, ents, *out_n);
        }
        return err;
    }
#endif
    err = plat_host_path(logical, host, (int)sizeof(host));
    if (err != 0) {
        return err;
    }
    n = 0;
    trunc = 0;
#ifdef __DJGPP__
    {
        /* One FindFirst/FindNext. stat() starts a new FindFirst for
         * every name, opens many files, and recounts every subdirectory.
         * The attribute, size, and stamp are already in this record. */
        struct ffblk ff;
        char spec[PLAT_PATH_N + 8];
        char shown[260];
        int done;
        int attr = FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_DIREC | FA_ARCH;

        if (dos_find_spec(spec, (int)sizeof(spec), host) != 0) {
            return ENAMETOOLONG;
        }
        memset(&ff, 0, sizeof(ff));
        done = findfirst(spec, &ff, attr);
        if (done) {
            if (errno == ENMFILE) {
                return 0;
            }
            return errno ? errno : ENOENT;
        }
        for (;;) {
            if (ff.ff_name[0] != '\0' && !is_dot_or_dotdot(ff.ff_name)
                && (ff.ff_attrib & FA_LABEL) == 0) {
                if (n >= max) {
                    trunc = 1;
                    dos_find_close(&ff);
                    break;
                }
                strncpy(shown, ff.ff_name, sizeof(shown) - 1);
                shown[sizeof(shown) - 1] = '\0';
                fold_dos_name(shown);
                store_entry_name(&ents[n], shown);
                if (ff.ff_attrib & FA_DIREC) {
                    ents[n].attr |= FS_ATTR_DIR;
                } else {
                    ents[n].size = ff.ff_fsize;
                }
                /* Keep the read-only bit on a file or a folder. */
                if (ff.ff_attrib & FA_RDONLY) {
                    ents[n].attr |= FS_ATTR_RDONLY;
                }
                ents[n].mtime = fs_fat_mtime(ff.ff_fdate, ff.ff_ftime);
                n++;
            }
            if (findnext(&ff) != 0) {
                break;
            }
        }
    }
#else
    {
        DIR *dp;
        struct dirent *de;
        struct stat st;
        char child[FS_PATH_N], hchild[PLAT_PATH_N];

        dp = opendir(host);
        if (dp == NULL) {
            return errno ? errno : ENOENT;
        }
        while ((de = readdir(dp)) != NULL) {
            if (is_dot_or_dotdot(de->d_name)) {
                continue;
            }
            if (n >= max) {
                trunc = 1;
                break;
            }
            if (fs_join(child, (int)sizeof(child), logical, de->d_name) != 0) {
                continue;
            }
            store_entry_name(&ents[n], de->d_name);
            if (plat_host_path(child, hchild, (int)sizeof(hchild)) == 0
                && stat(hchild, &st) == 0) {
                if (S_ISDIR(st.st_mode)) {
                    ents[n].attr |= FS_ATTR_DIR;
                }
                if (mode_readonly(&st)) {
                    ents[n].attr |= FS_ATTR_RDONLY;
                }
                ents[n].size = (unsigned long)st.st_size;
                ents[n].mtime = (unsigned long)st.st_mtime;
            }
            n++;
        }
        closedir(dp);
    }
#endif
    mark_cdrom_folders(logical, ents, n);
    if (out_n) {
        *out_n = n;
    }
    return trunc ? FS_ERR_TOOMANY : 0;
}

int
fs_list_dir(const char *logical, FolderEntry *ents, int max, int *n)
{
    return fill_dir_ents(logical, ents, max, n);
}

int
fs_volume_mount(int letter)
{
    char path[4];
    char host[PLAT_PATH_N];
    DIR *dp;
    int err;

    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    if (!fs_volume_is_removable(letter)) {
        return 0;
    }
    path[0] = (char)letter;
    path[1] = ':';
    path[2] = '/';
    path[3] = '\0';
    err = plat_host_path(path, host, (int)sizeof(host));
    if (err != 0) {
        fs_volume_clear_media(letter);
        return err;
    }
    dp = opendir(host);
    if (dp == NULL) {
        fs_volume_clear_media(letter);
        return errno ? errno : ENOENT;
    }
    closedir(dp);
    fs_volume_read_media(letter);
    if (fs_volume_letter(letter) == NULL || !fs_volume_letter(letter)->media) {
        return -1;
    }
    return 0;
}

#ifndef FINDER_INSTALL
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

static int
fs_model_reload_impl(FolderModel *m)
{
    int err, n, letter;
    const Volume *vol;

    if (m == NULL) {
        return -1;
    }
    m->load_err = 0;
    err = fill_dir_ents(m->path, m->ents, FS_MAX_ENTRIES, &n);
    letter = fs_volume_of(m->path);
    if (err != 0 && err != FS_ERR_TOOMANY) {
        m->load_err = err;
        m->n = 0;
        /* The drive itself did not list: no disc. A missing folder
         * inside a disc that is already open leaves the size alone. */
        if (path_is_root(m->path) && fs_volume_is_removable(letter)) {
            fs_volume_clear_media(letter);
            m->disk_total_k = 0;
            m->disk_free_k = 0;
        }
        return err;
    }
    m->n = n;
    m->truncated = (err == FS_ERR_TOOMANY);
    /* Listing succeeded, so the disc is in. Read size and label now. */
    if (fs_volume_is_removable(letter)) {
        fs_volume_read_media(letter);
    }
    vol = fs_volume_letter(letter);
    if (vol) {
        m->disk_total_k = vol->total_k;
        m->disk_free_k = vol->free_k;
    } else {
        plat_disk_space(letter, &m->disk_total_k, &m->disk_free_k);
    }
    fs_model_sort(m);
    if (m->primary >= m->n) {
        m->primary = m->n ? 0 : -1;
    }
    if (m->anchor >= m->n) {
        m->anchor = m->primary;
    }
    return err;
}

int
fs_model_reload(FolderModel *m)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = fs_model_reload_impl(m);
    plat_log_step(started, "folder %s: %d names, error %d (%s)",
                  m != NULL ? m->path : "(null)", m != NULL ? m->n : 0,
                  result, result != 0 ? fs_err_text(result) : "ok");
    return result;
}

FolderModel *
fs_model_acquire(const char *logical)
{
    int i, freei;
    FolderModel *m;
    if (logical == NULL || logical[0] == '\0') {
        return NULL;
    }
    freei = -1;
    for (i = 0; i < 8; i++) {
        if (g_models[i].in_use
            && plat_pathcasecmp(g_models[i].path, logical) == 0) {
            g_models[i].refs++;
            return &g_models[i];
        }
        if (!g_models[i].in_use && freei < 0) {
            freei = i;
        }
    }
    if (freei < 0) {
        return NULL;
    }
    m = &g_models[freei];
    memset(m, 0, sizeof(*m));
    m->in_use = 1;
    m->refs = 1;
    m->primary = -1;
    m->anchor = -1;
    strncpy(m->path, logical, FS_PATH_N - 1);
    fs_basename(logical, m->title, (int)sizeof(m->title));
    if (m->title[0] == '\0' || (m->title[1] == ':' && m->title[2] == '\0')) {
        strncpy(m->title, logical, sizeof(m->title) - 1);
    }
    if (fs_model_reload(m) != 0 && fs_model_reload(m) != FS_ERR_TOOMANY) {
        /* still return model so UI can show empty/error */
    }
    return m;
}

void
fs_model_release(FolderModel *m)
{
    if (m == NULL) {
        return;
    }
    if (m->refs > 0) {
        m->refs--;
    }
    if (m->refs <= 0) {
        m->in_use = 0;
    }
}

void
fs_model_clear_sel(FolderModel *m)
{
    int i;
    if (m == NULL) {
        return;
    }
    for (i = 0; i < m->n; i++) {
        m->ents[i].selected = 0;
    }
    m->primary = -1;
    m->anchor = -1;
}

void
fs_model_click_sel(FolderModel *m, int idx, int shift, int ctrl)
{
    int i, a, b, t, best, dist, d;

    if (m == NULL || idx < 0 || idx >= m->n) {
        return;
    }
    if (shift) {
        a = m->anchor;
        if (a < 0 || a >= m->n) {
            a = idx;
            m->anchor = idx;
        }
        b = idx;
        if (a > b) {
            t = a;
            a = b;
            b = t;
        }
        if (!ctrl) {
            for (i = 0; i < m->n; i++) {
                m->ents[i].selected = 0;
            }
        }
        for (i = a; i <= b; i++) {
            m->ents[i].selected = 1;
        }
        m->primary = idx;
        return;
    }
    if (ctrl) {
        if (m->ents[idx].selected) {
            m->ents[idx].selected = 0;
            if (m->primary == idx || m->primary < 0 || m->primary >= m->n
                || !m->ents[m->primary].selected) {
                best = -1;
                dist = m->n + 1;
                for (i = 0; i < m->n; i++) {
                    if (!m->ents[i].selected) {
                        continue;
                    }
                    d = i - idx;
                    if (d < 0) {
                        d = -d;
                    }
                    if (d < dist) {
                        dist = d;
                        best = i;
                    }
                }
                m->primary = best;
            }
        } else {
            m->ents[idx].selected = 1;
            m->primary = idx;
        }
        m->anchor = idx;
        return;
    }
    fs_model_clear_sel(m);
    m->ents[idx].selected = 1;
    m->primary = idx;
    m->anchor = idx;
}

int
fs_model_sel_count(const FolderModel *m)
{
    int i, n;
    if (m == NULL) {
        return 0;
    }
    n = 0;
    for (i = 0; i < m->n; i++) {
        if (m->ents[i].selected) {
            n++;
        }
    }
    return n;
}

FolderEntry *
fs_model_primary(FolderModel *m)
{
    if (m == NULL || m->primary < 0 || m->primary >= m->n) {
        return NULL;
    }
    return &m->ents[m->primary];
}
#endif /* !FINDER_INSTALL */

int
fs_exists(const char *logical)
{
    char host[PLAT_PATH_N];
    struct stat st;
#ifndef FINDER_INSTALL
    if (fs_zip_is_inside(logical)) {
        return fs_zip_stat(logical, NULL, NULL, NULL) == 0;
    }
#endif
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    return stat(host, &st) == 0;
}

int
fs_is_dir(const char *logical)
{
    char host[PLAT_PATH_N];
    struct stat st;
#ifndef FINDER_INSTALL
    int zip_dir;

    if (fs_zip_is_inside(logical)) {
        zip_dir = 0;
        if (fs_zip_stat(logical, &zip_dir, NULL, NULL) != 0) {
            return 0;
        }
        return zip_dir;
    }
#endif
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    if (stat(host, &st) != 0) {
        return 0;
    }
    return S_ISDIR(st.st_mode) ? 1 : 0;
}

/* unit 0 is bytes, then K, MB, GB, TB.
 * Bytes stay a whole number. KB and up show two digits after the decimal,
 * truncated. Two remainder steps keep that hundredth exact on 32-bit longs. */
static void
format_scaled(unsigned long amount, int unit, char *tmp)
{
    static const char *suffix[] = { "", "K", "MB", "GB", "TB" };
    unsigned long rem_hi, rem_lo, sub, frac;

    if (unit < 0) {
        unit = 0;
    }
    if (unit > 4) {
        unit = 4;
    }
    rem_hi = 0;
    rem_lo = 0;
    while (unit < 4 && amount >= 1024ul) {
        rem_lo = rem_hi;
        rem_hi = amount % 1024ul;
        amount /= 1024ul;
        unit++;
    }
    if (unit == 0) {
        sprintf(tmp, "%lu", amount);
        return;
    }
    sub = rem_hi * 1024ul + rem_lo;
    frac = (sub * 100ul) / (1024ul * 1024ul);
    sprintf(tmp, "%lu.%02lu%s", amount, frac, suffix[unit]);
}

static void
format_copy(const char *tmp, char *buf, int n)
{
    int i;

    if (buf == NULL || n < 1) {
        return;
    }
    for (i = 0; i < n - 1 && tmp[i] != '\0'; i++) {
        buf[i] = tmp[i];
    }
    buf[i] = '\0';
}

void
fs_format_size(unsigned long bytes, char *buf, int n)
{
    char tmp[32];

    format_scaled(bytes, 0, tmp);
    format_copy(tmp, buf, n);
}

void
fs_format_k(unsigned long kb, char *buf, int n)
{
    char tmp[32];

    format_scaled(kb, 1, tmp);
    format_copy(tmp, buf, n);
}
