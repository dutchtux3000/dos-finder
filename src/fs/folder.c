#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <errno.h>
#ifdef __DJGPP__
#include <dir.h>
#include <fcntl.h>
#include <time.h>
#endif
#include "fs/fs.h"
#include "fs/listing.h"
#include "platform/plat.h"
#include "platform/perf.h"
#include "platform/plat_memory.h"

#ifndef FINDER_INSTALL
static FolderModel g_models[FS_MAX_MODELS];
#endif

static int
name_cmp(const void *a, const void *b)
{
    const FolderRecord *ea, *eb;
    int da, db;

    ea = (const FolderRecord *)a;
    eb = (const FolderRecord *)b;
    da = (ea->attr & FS_ATTR_DIR) ? 0 : 1;
    db = (eb->attr & FS_ATTR_DIR) ? 0 : 1;
    return da != db ? da - db : plat_natcasecmp(ea->label, eb->label);
}

static int
year_is_leap(unsigned int year)
{
    return (year % 4u) == 0u && ((year % 100u) != 0u || (year % 400u) == 0u);
}

unsigned long
fs_fat_mtime(unsigned int date, unsigned int time)
{
    static const int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    unsigned int year, month, day, hour, min, sec;
    unsigned long dim;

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
#ifdef __DJGPP__
    /* stat() stores this calendar with mktime. The list must do the
     * same: localtime then prints the FAT day. A raw UTC stamp does
     * not, when the DOS zone offset is not a few hours. */
    {
        struct tm when;
        time_t stamp;

        memset(&when, 0, sizeof(when));
        when.tm_year = (int)year - 1900;
        when.tm_mon = (int)month - 1;
        when.tm_mday = (int)day;
        when.tm_hour = (int)hour;
        when.tm_min = (int)min;
        when.tm_sec = (int)sec;
        when.tm_isdst = -1;
        stamp = mktime(&when);
        if (stamp == (time_t)-1) {
            return 0;
        }
        return (unsigned long)stamp;
    }
#else
    {
        unsigned int y;
        unsigned long days, clock;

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
        clock = (unsigned long)hour * 3600ul + (unsigned long)min * 60ul
                + (unsigned long)sec;
        if (days > (unsigned long)-1 - clock) {
            return 0;
        }
        return days + clock;
    }
#endif
}

static int
is_dot_or_dotdot(const char *name)
{
    return name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'));
}

static void
store_entry_name(FolderEntry *e, const char *name)
{
    int nl;

    memset(e, 0, sizeof(*e));
    nl = (int)strlen(name);
    if (nl >= FS_NAME_N) {
        nl = FS_NAME_N - 1;
    }
    memcpy(e->label, name, (size_t)nl);
    e->label[nl] = '\0';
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

void
fs_listing_clear(FolderListing *listing)
{
    plat_block_free(listing->ents);
    plat_block_free(listing->names);
    memset(listing, 0, sizeof(*listing));
}

int
fs_listing_append(FolderListing *listing, const FolderEntry *entry)
{
    FolderRecord *records, *record;
    char *names;
    unsigned long used, cap;
    int capacity, i, len;

    if (listing->n >= FS_MAX_ENTRIES) {
        return FS_ERR_TOOMANY;
    }
    if (listing->n == listing->capacity) {
        capacity = listing->capacity > 0 ? listing->capacity * 2 : 16;
        if (capacity > FS_MAX_ENTRIES) {
            capacity = FS_MAX_ENTRIES;
        }
        records = (FolderRecord *)plat_block_realloc(
            listing->ents, (unsigned long)capacity * sizeof(*records));
        if (records == NULL) {
            return ENOMEM;
        }
        listing->ents = records;
        listing->capacity = capacity;
    }
    len = (int)strlen(entry->label);
    if (len >= FS_NAME_N) {
        len = FS_NAME_N - 1;
    }
    used = listing->names_used + (unsigned long)len + 1ul;
    if (used > listing->names_capacity) {
        cap = listing->names_capacity > 0 ? listing->names_capacity : 256ul;
        while (cap < used) {
            cap *= 2ul;
        }
        names = (char *)plat_block_alloc(cap);
        if (names == NULL) {
            return ENOMEM;
        }
        if (listing->names_used > 0) {
            memcpy(names, listing->names, (size_t)listing->names_used);
        }
        /* Rebase while the old arena is still alive, before releasing it. */
        for (i = 0; i < listing->n; i++) {
            listing->ents[i].label = names + (listing->ents[i].label - listing->names);
        }
        plat_block_free(listing->names);
        listing->names = names;
        listing->names_capacity = cap;
    }
    record = &listing->ents[listing->n];
    record->label = listing->names + listing->names_used;
    memcpy(listing->names + listing->names_used, entry->label, (size_t)len);
    listing->names[used - 1ul] = '\0';
    listing->names_used = used;
    record->size = entry->size;
    record->mtime = entry->mtime;
    record->attr = entry->attr;
    listing->n++;
    return 0;
}

static int
finish_dir(const char *logical, FolderEntry *ents, int max, int *out_n, int err,
           FolderListing *listing)
{
#ifndef FINDER_INSTALL
    FolderEntry tracks[PLAT_CD_MAX];
    int n, i, result;

    if (listing == NULL) {
        return fs_cd_finish(logical, ents, max, out_n, err);
    }
    if (err == 0 && listing->n > 0) {
        return 0;
    }
    n = 0;
    result = fs_cd_finish(logical, tracks, PLAT_CD_MAX, &n, err);
    if (result != 0) {
        return result;
    }
    if (n > 0) {
        fs_listing_clear(listing);
    }
    for (i = 0; i < n; i++) {
        result = fs_listing_append(listing, &tracks[i]);
        if (result != 0) {
            return result;
        }
    }
    return 0;
#else
    (void)logical;
    (void)ents;
    (void)max;
    (void)out_n;
    (void)listing;
    return err;
#endif
}

static int
listing_is_root(const char *path)
{
    int n;

    if (path == NULL || path[0] == '\0' || path[1] != ':') {
        return 0;
    }
    n = (int)strlen(path);
    if (n == 2) {
        return 1;
    }
    return n == 3 && (path[2] == '/' || path[2] == '\\');
}

static int
fill_dir_ents(const char *logical, FolderEntry *ents, int max, int *out_n,
              FolderListing *listing, int show_hidden)
{
    char host[PLAT_PATH_N];
    FolderEntry row, *entry;
    int err, n, trunc, hide_book;

    hide_book = 0;
    if (out_n) {
        *out_n = 0;
    }
    if (logical == NULL || (ents == NULL && listing == NULL) || max < 0) {
        return -1;
    }
#ifndef FINDER_INSTALL
    /* A playing or paused disc must not start a directory read.
     * An audio-only root still lists its tracks. */
    if (plat_cd_busy(fs_volume_of(logical))) {
        return finish_dir(logical, ents, max, out_n, 0, listing);
    }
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
        return finish_dir(logical, ents, max, out_n, err, listing);
    }
    hide_book = fs_trash_is(logical);
    if (listing_is_root(logical)) {
        fs_trash_adopt_root(logical[0]);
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
            return finish_dir(logical, ents, max, out_n, ENAMETOOLONG, listing);
        }
        memset(&ff, 0, sizeof(ff));
        done = findfirst(spec, &ff, attr);
        if (done) {
            if (errno == ENMFILE) {
                return finish_dir(logical, ents, max, out_n, 0, listing);
            }
            return finish_dir(logical, ents, max, out_n, errno ? errno : ENOENT,
                              listing);
        }
        for (;;) {
            if (ff.ff_name[0] != '\0' && !is_dot_or_dotdot(ff.ff_name)
                && (ff.ff_attrib & FA_LABEL) == 0
                && (show_hidden || !(ff.ff_attrib & FA_HIDDEN))) {
                strncpy(shown, ff.ff_name, sizeof(shown) - 1);
                shown[sizeof(shown) - 1] = '\0';
                fold_dos_name(shown);
                if (hide_book && fs_trash_private_name(shown)) {
                    if (findnext(&ff) != 0) {
                        break;
                    }
                    continue;
                }
                if (n >= max) {
                    trunc = 1;
                    dos_find_close(&ff);
                    break;
                }
                entry = listing != NULL ? &row : &ents[n];
                store_entry_name(entry, shown);
                if (ff.ff_attrib & FA_DIREC) {
                    entry->attr |= FS_ATTR_DIR;
                } else {
                    entry->size = ff.ff_fsize;
                }
                /* Keep the read-only bit on a file or a folder. */
                if (ff.ff_attrib & FA_RDONLY) {
                    entry->attr |= FS_ATTR_RDONLY;
                }
                if (ff.ff_attrib & FA_HIDDEN) {
                    entry->attr |= FS_ATTR_HIDDEN;
                }
                entry->mtime = fs_fat_mtime(ff.ff_fdate, ff.ff_ftime);
                if (listing != NULL) {
                    err = fs_listing_append(listing, entry);
                    if (err != 0) {
                        dos_find_close(&ff);
                        return err;
                    }
                }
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
            return finish_dir(logical, ents, max, out_n, errno ? errno : ENOENT,
                              listing);
        }
        while ((de = readdir(dp)) != NULL) {
            int attrs = 0, mapped;

            if (is_dot_or_dotdot(de->d_name)) {
                continue;
            }
            if (hide_book && fs_trash_private_name(de->d_name)) {
                continue;
            }
            if (fs_join(child, (int)sizeof(child), logical, de->d_name) != 0) {
                continue;
            }
            mapped = plat_host_path(child, hchild, (int)sizeof(hchild)) == 0;
            if (mapped) {
                if (plat_get_attrs(hchild, &attrs) != 0) {
                    attrs = 0;
                }
                if (!show_hidden && (attrs & PLAT_ATTR_HIDDEN)) continue;
            }
            if (n >= max) {
                trunc = 1;
                break;
            }
            entry = listing != NULL ? &row : &ents[n];
            store_entry_name(entry, de->d_name);
            if (mapped && stat(hchild, &st) == 0) {
                if (attrs & PLAT_ATTR_HIDDEN) {
                    entry->attr |= FS_ATTR_HIDDEN;
                }
                if (S_ISDIR(st.st_mode)) {
                    entry->attr |= FS_ATTR_DIR;
                }
                if (mode_readonly(&st)) {
                    entry->attr |= FS_ATTR_RDONLY;
                }
                entry->size = (unsigned long)st.st_size;
                entry->mtime = (unsigned long)st.st_mtime;
            }
            if (listing != NULL) {
                err = fs_listing_append(listing, entry);
                if (err != 0) {
                    closedir(dp);
                    return err;
                }
            }
            n++;
        }
        closedir(dp);
    }
#endif
    if (listing == NULL) {
        mark_cdrom_folders(logical, ents, n);
    }
    if (out_n) {
        *out_n = n;
    }
    return finish_dir(logical, ents, max, out_n, trunc ? FS_ERR_TOOMANY : 0, listing);
}

int
fs_list_dir(const char *logical, FolderEntry *ents, int max, int *n)
{
    return fill_dir_ents(logical, ents, max, n, NULL, 1);
}

#ifndef FINDER_INSTALL
int
fs_list_desktop(const char *logical, FolderEntry *ents, int max, int *n,
                int show_hidden)
{
    return fill_dir_ents(logical, ents, max, n, NULL, show_hidden);
}

static int (*g_provider_matches)(const char *);
static int (*g_provider_read)(const char *, FolderListing *);

void
fs_folder_provider(int (*matches)(const char *),
                   int (*read)(const char *, FolderListing *))
{
    g_provider_matches = matches;
    g_provider_read = read;
}

int
fs_folder_is_virtual(const char *logical)
{
    return g_provider_matches && g_provider_matches(logical);
}
#endif

int
fs_listing_read(FolderListing *listing, const char *logical)
{
    int err, n;

    if (listing == NULL || logical == NULL) {
        return EINVAL;
    }
#ifndef FINDER_INSTALL
    if (fs_folder_is_virtual(logical)) {
        err = g_provider_read(logical, listing);
        /* Icon view shows this order until a column sort replaces it. */
        if ((err == 0 || err == FS_ERR_TOOMANY) && listing->n > 1) {
            qsort(listing->ents, (size_t)listing->n, sizeof(*listing->ents), name_cmp);
        }
        return err;
    }
#endif
    fs_listing_clear(listing);
#ifndef FINDER_INSTALL
    if (fs_zip_contains(logical)) {
        err = fs_zip_read_listing(logical, listing);
    } else
#endif
    {
        err = fill_dir_ents(logical, NULL, FS_MAX_ENTRIES, &n, listing, 1);
    }
    if (err != 0 && err != FS_ERR_TOOMANY) {
        fs_listing_clear(listing);
    } else {
        int i, letter;

        listing->truncated = err == FS_ERR_TOOMANY;
        letter = fs_volume_of(logical);
        if (letter != 0 && plat_drive_kind(letter) == PLAT_DRIVE_CDROM) {
            for (i = 0; i < listing->n; i++) {
                if (listing->ents[i].attr & FS_ATTR_DIR) {
                    listing->ents[i].attr |= FS_ATTR_RDONLY;
                }
            }
        }
        if (listing->n > 1) {
            qsort(listing->ents, (size_t)listing->n, sizeof(*listing->ents), name_cmp);
        }
    }
    return err;
}

#ifndef FINDER_INSTALL

#define USAGE_DEPTH_MAX 32
#define USAGE_SEEN_MAX  128

struct UsageId {
    unsigned long long dev;
    unsigned long long ino;
};

static void
usage_add(unsigned long *total, unsigned long n)
{
    if (n > ~0ul - *total) {
        *total = ~0ul;
        return;
    }
    *total += n;
}

static int
usage_id_of(const char *logical, struct UsageId *id)
{
    char host[PLAT_PATH_N];
    struct stat st;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    if (stat(host, &st) != 0 || !S_ISDIR(st.st_mode)) {
        return 0;
    }
    id->dev = (unsigned long long)st.st_dev;
    id->ino = (unsigned long long)st.st_ino;
    return 1;
}

static int
usage_known(const struct UsageId *seen, int nseen, const struct UsageId *id)
{
    int i;

    for (i = 0; i < nseen; i++) {
        if (seen[i].dev == id->dev && seen[i].ino == id->ino) {
            return 1;
        }
    }
    return 0;
}

static void
usage_free_names(char **names, int n)
{
    int i;

    if (names == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        free(names[i]);
    }
    free(names);
}

static int
usage_copy_dirs(const FolderListing *listing, char ***out, int *out_n)
{
    char **names, *copy;
    int i, n, len, at;

    *out = NULL;
    *out_n = 0;
    n = 0;
    for (i = 0; i < listing->n; i++) {
        if (listing->ents[i].attr & FS_ATTR_DIR) {
            n++;
        }
    }
    if (n == 0) {
        return 0;
    }
    names = (char **)malloc((size_t)n * sizeof(char *));
    if (names == NULL) {
        return ENOMEM;
    }
    at = 0;
    for (i = 0; i < listing->n; i++) {
        if ((listing->ents[i].attr & FS_ATTR_DIR) == 0) {
            continue;
        }
        len = (int)strlen(listing->ents[i].label);
        copy = (char *)malloc((size_t)len + 1);
        if (copy == NULL) {
            usage_free_names(names, at);
            return ENOMEM;
        }
        memcpy(copy, listing->ents[i].label, (size_t)len + 1);
        names[at++] = copy;
    }
    *out = names;
    *out_n = at;
    return 0;
}

static void
usage_clear(unsigned long *bytes, int *files)
{
    if (bytes != NULL) {
        *bytes = 0;
    }
    if (files != NULL) {
        *files = 0;
    }
}

static int
usage_walk(const char *logical, int depth, struct UsageId *seen, int *nseen, int top,
           int *count, unsigned long *bytes, int *files)
{
    FolderListing listing;
    struct UsageId id;
    char **dirs;
    char child[FS_PATH_N];
    unsigned long sum, sub;
    int err, i, ndirs, suberr, limited, nfiles, subfiles;

    sum = 0;
    dirs = NULL;
    ndirs = 0;
    limited = 0;
    nfiles = 0;
    memset(&listing, 0, sizeof(listing));
    if (depth >= USAGE_DEPTH_MAX) {
        usage_clear(bytes, files);
        return 0;
    }
    if (usage_id_of(logical, &id)) {
        if (usage_known(seen, *nseen, &id)) {
            plat_log("folder size %s: already counted", logical);
            usage_clear(bytes, files);
            return 0;
        }
        if (*nseen < USAGE_SEEN_MAX) {
            seen[*nseen] = id;
            (*nseen)++;
        }
    }
    err = fs_listing_read(&listing, logical);
    if (err != 0 && err != FS_ERR_TOOMANY) {
        fs_listing_clear(&listing);
        return err;
    }
    if (top && count != NULL) {
        *count = listing.n;
    }
    for (i = 0; i < listing.n; i++) {
        if (listing.ents[i].attr & FS_ATTR_DIR) {
            continue;
        }
        usage_add(&sum, listing.ents[i].size);
        nfiles++;
    }
    suberr = usage_copy_dirs(&listing, &dirs, &ndirs);
    fs_listing_clear(&listing);
    if (suberr != 0) {
        return suberr;
    }
    for (i = 0; i < ndirs; i++) {
        if (fs_join(child, (int)sizeof(child), logical, dirs[i]) != 0) {
            plat_log("folder size %s/%s: error %d (%s)", logical, dirs[i], ENAMETOOLONG,
                     fs_err_text(ENAMETOOLONG));
            continue;
        }
        sub = 0;
        subfiles = 0;
        suberr = usage_walk(child, depth + 1, seen, nseen, 0, NULL, &sub, &subfiles);
        if (suberr == ENOMEM) {
            usage_free_names(dirs, ndirs);
            return ENOMEM;
        }
        if (suberr != 0 && suberr != FS_ERR_TOOMANY) {
            plat_log("folder size %s: error %d (%s)", child, suberr,
                     fs_err_text(suberr));
            continue;
        }
        if (suberr == FS_ERR_TOOMANY) {
            limited = 1;
        }
        usage_add(&sum, sub);
        nfiles += subfiles;
    }
    usage_free_names(dirs, ndirs);
    if (bytes != NULL) {
        *bytes = sum;
    }
    if (files != NULL) {
        *files = nfiles;
    }
    if (err == FS_ERR_TOOMANY || limited) {
        return FS_ERR_TOOMANY;
    }
    return 0;
}

int
fs_dir_usage(const char *logical, int *count, unsigned long *bytes, int *files)
{
    struct UsageId seen[USAGE_SEEN_MAX];
    unsigned long started, total;
    int n, nfiles, nseen, err;

    n = 0;
    nfiles = 0;
    nseen = 0;
    total = 0;
    if (count != NULL) {
        *count = 0;
    }
    if (bytes != NULL) {
        *bytes = 0;
    }
    if (files != NULL) {
        *files = 0;
    }
    if (logical == NULL || logical[0] == '\0') {
        return EINVAL;
    }
    started = plat_msec();
    err = usage_walk(logical, 0, seen, &nseen, 1, &n, &total, &nfiles);
    if (count != NULL) {
        *count = n;
    }
    if (bytes != NULL) {
        *bytes = total;
    }
    if (files != NULL) {
        *files = nfiles;
    }
    plat_log_step(started,
                  "folder size %s: %d items, %d files, %lu bytes, error %d (%s)",
                  logical, n, nfiles, total, err, err != 0 ? fs_err_text(err) : "ok");
    return err;
}

#endif /* !FINDER_INSTALL */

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
    int err, letter;
    const Volume *vol;

    if (m == NULL) {
        return -1;
    }
    m->load_err = 0;
    if (fs_folder_is_virtual(m->path)) {
        err = fs_listing_read(&m->listing, m->path);
        m->load_err = err == FS_ERR_TOOMANY ? 0 : err;
        return err;
    }
    letter = fs_volume_of(m->path);
    /* A refresh keeps the rows it already has. A new window
     * still receives the audio tracks from the stored table. */
    if (plat_cd_busy(letter) && m->listing.n > 0) {
        return 0;
    }
    err = fs_listing_read(&m->listing, m->path);
    if (err != 0 && err != FS_ERR_TOOMANY) {
        m->load_err = err;
        /* A failed root read invalidates removable-media information. */
        if (path_is_root(m->path) && fs_volume_is_removable(letter)) {
            fs_volume_clear_media(letter);
            m->disk_total_k = 0;
            m->disk_free_k = 0;
        }
        return err;
    }
    /* Listing succeeded, so the disc is in. Read size and label now.
     * Playback already has the drive, so skip that probe. */
    if (!plat_cd_busy(letter) && fs_volume_is_removable(letter)) {
        fs_volume_read_media(letter);
    }
    vol = fs_volume_letter(letter);
    if (vol) {
        m->disk_total_k = vol->total_k;
        m->disk_free_k = vol->free_k;
    } else {
        plat_disk_space(letter, &m->disk_total_k, &m->disk_free_k);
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
    plat_log_step(started, "folder %s: %d names, %lu bytes, error %d (%s)",
                  m != NULL ? m->path : "(null)", m != NULL ? m->listing.n : 0,
                  m != NULL
                      ? (unsigned long)m->listing.capacity * sizeof(*m->listing.ents)
                            + m->listing.names_capacity
                      : 0ul,
                  result, result != 0 ? fs_err_text(result) : "ok");
    if (perf_on() && m != NULL) {
        perf_task(PERF_TASK_LIST, plat_msec() - started, (unsigned long)m->listing.n,
                  fs_zip_contains(m->path) ? "zip" : "folder");
    }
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
    for (i = 0; i < FS_MAX_MODELS; i++) {
        if (g_models[i].in_use
            && (fs_folder_is_virtual(logical)
                    ? strcmp(g_models[i].path, logical) == 0
                    : plat_pathcasecmp(g_models[i].path, logical) == 0)) {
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
    strncpy(m->path, logical, FS_PATH_N - 1);
    /* Return the model on failure too so the caller can show the error. */
    fs_model_reload(m);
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
        plat_log("folder release %s: %d names, %lu bytes", m->path, m->listing.n,
                 (unsigned long)m->listing.capacity * sizeof(*m->listing.ents)
                     + m->listing.names_capacity);
        fs_listing_clear(&m->listing);
        m->in_use = 0;
    }
}

#endif /* !FINDER_INSTALL */

/* FindFirst on a playing disc moves the head. The drive leaves play
 * mode, and the player then starts the next track. The root is still
 * a folder. Anything else, including a track name, is left unknown. */
static int
cd_busy_skip(const char *logical)
{
    int letter;

    if (logical == NULL || logical[0] == '\0') {
        return 0;
    }
    letter = fs_volume_of(logical);
    if (!plat_cd_busy(letter)) {
        return 0;
    }
    plat_log("cd busy %c: skipped directory lookup %s", letter, logical);
    return 1;
}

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
    if (cd_busy_skip(logical)) {
        return listing_is_root(logical);
    }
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
    if (cd_busy_skip(logical)) {
        return listing_is_root(logical);
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    if (stat(host, &st) != 0) {
        return 0;
    }
    return S_ISDIR(st.st_mode) ? 1 : 0;
}

/* Unit 0 is bytes, then KB, MB, GB, TB.
 * Bytes stay a whole number. KB and up show two digits after the decimal,
 * truncated. Two remainder steps keep that hundredth exact on 32-bit longs. */
static void
format_scaled(unsigned long amount, int unit, const char *gap, char *tmp)
{
    static const char *suffix[] = {"B", "KB", "MB", "GB", "TB"};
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
        sprintf(tmp, "%lu%s%s", amount, gap, suffix[unit]);
        return;
    }
    sub = rem_hi * 1024ul + rem_lo;
    frac = (sub * 100ul) / (1024ul * 1024ul);
    sprintf(tmp, "%lu.%02lu%s%s", amount, frac, gap, suffix[unit]);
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

    format_scaled(bytes, 0, "", tmp);
    format_copy(tmp, buf, n);
}

void
fs_format_list_size(unsigned attr, unsigned long bytes, char *buf, int n)
{
    if (attr & FS_ATTR_DIR) {
        format_copy("-", buf, n);
        return;
    }
    fs_format_size(bytes, buf, n);
}

void
fs_format_k(unsigned long kb, char *buf, int n)
{
    char tmp[32];

    format_scaled(kb, 1, "", tmp);
    format_copy(tmp, buf, n);
}

void
fs_format_memory(unsigned long amount, int in_kb, char *buf, int n)
{
    char tmp[32];

    format_scaled(amount, in_kb ? 1 : 0, " ", tmp);
    format_copy(tmp, buf, n);
}
