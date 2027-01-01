#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "fs/fs.h"
#include "fs/description.h"
#include "platform/plat.h"

/* Each connected hard disk can have X:/TRASH. The folder is created at
 * that drive root when an item is placed there, not at startup.
 * TRASH.MAP, TRASH.TMP and an optional DESCRIPT.ION live there. Folder
 * windows, the Trash count and Empty Trash skip these names. An incoming
 * file with a reserved name gets another name. Only hard disks have Trash.
 * A map left at the disk root is moved into the folder.
 * DOS rename does not replace an existing file: the map is written to
 * TRASH.TMP, the old map is removed, then the temp is renamed. */

#define MAP_LINE_N (FS_NAME_N + FS_PATH_N + 8)

struct TrashEnt {
    char name[FS_NAME_N];
    char path[FS_PATH_N];
};

static struct TrashEnt *g_ents;
static int g_n;
static int g_cap;
static int g_loaded;
static int g_map_letter;
static int g_count = -1;

static int norm_letter(int letter);

static void
map_fail(int err)
{
    plat_log("trash map: error %d (%s)", err, fs_err_text(err));
}

static void
strip_slash(char *path)
{
    int n;

    n = (int)strlen(path);
    while (n > 3 && (path[n - 1] == '/' || path[n - 1] == '\\')) {
        n--;
        path[n] = '\0';
    }
}

static int
volume_root(const char *path)
{
    char norm[FS_PATH_N];

    if (path == NULL || (int)strlen(path) >= FS_PATH_N) {
        return 0;
    }
    strcpy(norm, path);
    strip_slash(norm);
    return norm[1] == ':' && (norm[2] == '/' || norm[2] == '\\') && norm[3] == '\0';
}

static int
same_path(const char *a, const char *b)
{
    char norm[FS_PATH_N];

    if (a == NULL || b == NULL || (int)strlen(a) >= FS_PATH_N) {
        return 0;
    }
    strcpy(norm, a);
    strip_slash(norm);
    return plat_pathcasecmp(norm, b) == 0;
}

/* 1 when src contains the Trash folder. A volume root is not an ancestor
 * here; the caller rejects that as EINVAL. */
static int
holds_trash(const char *src, const char *trash)
{
    char norm[FS_PATH_N];
    char head[FS_PATH_N];
    int n;

    if (src == NULL || trash == NULL || (int)strlen(src) >= FS_PATH_N) {
        return 0;
    }
    strcpy(norm, src);
    strip_slash(norm);
    n = (int)strlen(norm);
    if (n < 3 || plat_pathcasecmp(norm, trash) == 0) {
        return 0;
    }
    if ((int)strlen(trash) <= n || n >= FS_PATH_N) {
        return 0;
    }
    memcpy(head, trash, (size_t)n);
    head[n] = '\0';
    if (plat_pathcasecmp(head, norm) != 0) {
        return 0;
    }
    return trash[n] == '/' || trash[n] == '\\';
}

static int
parent_is(const char *path, const char *dir)
{
    char norm[FS_PATH_N];
    char parent[FS_PATH_N];

    if (path == NULL || dir == NULL || (int)strlen(path) >= FS_PATH_N) {
        return 0;
    }
    strcpy(norm, path);
    strip_slash(norm);
    if (fs_parent(norm, parent, (int)sizeof(parent)) != 0) {
        return 0;
    }
    return plat_pathcasecmp(parent, dir) == 0;
}

/* 1 when path's parent is the trash root of a connected hard disk. */
static int
parent_trash(const char *path, int *letter)
{
    char norm[FS_PATH_N];
    char parent[FS_PATH_N];
    char trash[FS_PATH_N];
    int let;

    if (path == NULL || letter == NULL || (int)strlen(path) >= FS_PATH_N) {
        return 0;
    }
    strcpy(norm, path);
    strip_slash(norm);
    if (fs_parent(norm, parent, (int)sizeof(parent)) != 0) {
        return 0;
    }
    let = norm_letter(fs_volume_of(parent));
    if (fs_trash_for(let, trash, (int)sizeof(trash)) != 0) {
        return 0;
    }
    if (plat_pathcasecmp(parent, trash) != 0) {
        return 0;
    }
    *letter = let;
    return 1;
}

static int
norm_letter(int letter)
{
    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    return letter;
}

static int
hard_letter(int letter)
{
    const Volume *v;

    letter = norm_letter(letter);
    v = fs_volume_letter(letter);
    return v != NULL && v->present && v->drive == PLAT_DRIVE_HARD;
}

static int
install_letter(void)
{
    char install[FS_PATH_N];

    if (plat_install_dir(install, (int)sizeof(install)) != 0) {
        return 0;
    }
    return norm_letter(fs_volume_of(install));
}

int
fs_trash_for(int letter, char *out, int n)
{
    char root[4];

    letter = norm_letter(letter);
    if (!hard_letter(letter) || out == NULL) {
        return -1;
    }
    root[0] = (char)letter;
    root[1] = ':';
    root[2] = '/';
    root[3] = '\0';
    return fs_join(out, n, root, "TRASH");
}

int
fs_trash_path(char *out, int n)
{
    return fs_trash_for(install_letter(), out, n);
}

int
fs_trash_is(const char *path)
{
    char trash[FS_PATH_N];
    int letter;

    if (path == NULL) {
        return 0;
    }
    letter = norm_letter(fs_volume_of(path));
    if (fs_trash_for(letter, trash, (int)sizeof(trash)) != 0) {
        return 0;
    }
    return plat_pathcasecmp(path, trash) == 0;
}

int
fs_in_trash(const char *path)
{
    char trash[FS_PATH_N];
    char norm[FS_PATH_N];
    char head[FS_PATH_N];
    int n;

    if (path == NULL || (int)strlen(path) >= FS_PATH_N) {
        return 0;
    }
    strcpy(norm, path);
    strip_slash(norm);
    if (fs_trash_is(norm)) {
        return 1;
    }
    if (fs_trash_for(norm_letter(fs_volume_of(norm)), trash, (int)sizeof(trash)) != 0) {
        return 0;
    }
    n = (int)strlen(trash);
    if (n < 1 || (int)strlen(norm) <= n) {
        return 0;
    }
    memcpy(head, norm, (size_t)n);
    head[n] = '\0';
    if (plat_pathcasecmp(head, trash) != 0) {
        return 0;
    }
    return norm[n] == '/' || norm[n] == '\\';
}

int
fs_trash_private_name(const char *name)
{
    return name != NULL
           && (plat_pathcasecmp(name, "TRASH.MAP") == 0
               || plat_pathcasecmp(name, "TRASH.TMP") == 0
               || plat_pathcasecmp(name, DESC_NAME) == 0);
}

void
fs_trash_invalidate(void)
{
    g_count = -1;
}

static int
ensure_letter(int letter)
{
    char trash[FS_PATH_N];
    char host[PLAT_PATH_N];
    struct stat st;
    int e;

    if (fs_trash_for(letter, trash, (int)sizeof(trash)) != 0) {
        return FS_ERR_NOTRASH;
    }
    e = plat_host_path(trash, host, (int)sizeof(host));
    if (e == PLAT_ERR_SANDBOX) {
        return FS_ERR_SANDBOX;
    }
    if (e != 0) {
        return e;
    }
    if (stat(host, &st) != 0) {
        e = plat_mkdir(host);
        if (e != 0) {
            if (stat(host, &st) == 0 && S_ISDIR(st.st_mode)) {
                return 0;
            }
            return e;
        }
        fs_trash_invalidate();
        return 0;
    }
    if (!S_ISDIR(st.st_mode)) {
        return ENOTDIR;
    }
    return 0;
}

int
fs_ensure_trash(void)
{
    const Volume *v;
    int i, e, first;

    first = 0;
    for (i = 0; i < fs_volume_count(); i++) {
        v = fs_volume_at(i);
        if (v == NULL || !v->present || v->drive != PLAT_DRIVE_HARD) {
            continue;
        }
        e = ensure_letter(v->letter);
        if (e != 0 && first == 0) {
            first = e;
        }
    }
    return first;
}

static int
count_letter(int letter, int *out)
{
    char trash[FS_PATH_N];
    char host[PLAT_PATH_N];
    DIR *dp;
    struct dirent *de;
    struct stat st;
    int n, err, e;

    *out = 0;
    if (fs_trash_for(letter, trash, (int)sizeof(trash)) != 0) {
        return 0;
    }
    e = plat_host_path(trash, host, (int)sizeof(host));
    if (e != 0) {
        return -1;
    }
    if (stat(host, &st) != 0) {
        if (errno == ENOENT) {
            return 0;
        }
        return -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        return 0;
    }
    fs_trash_adopt_root(letter);
    dp = opendir(host);
    if (dp == NULL) {
        return -1;
    }
    n = 0;
    err = 0;
    for (;;) {
        errno = 0;
        de = readdir(dp);
        if (de == NULL) {
#ifdef ENMFILE
            if (errno == ENMFILE) {
                errno = 0;
            }
#endif
            err = errno;
            break;
        }
        if (de->d_name[0] == '.'
            && (de->d_name[1] == '\0'
                || (de->d_name[1] == '.' && de->d_name[2] == '\0'))) {
            continue;
        }
        if (fs_trash_private_name(de->d_name)) {
            continue;
        }
        n++;
    }
    closedir(dp);
    if (err != 0) {
        return -1;
    }
    *out = n;
    return 0;
}

int
fs_trash_count(void)
{
    const Volume *v;
    int i, n, part, e;

    if (g_count >= 0) {
        return g_count;
    }
    n = 0;
    for (i = 0; i < fs_volume_count(); i++) {
        v = fs_volume_at(i);
        if (v == NULL || !v->present || v->drive != PLAT_DRIVE_HARD) {
            continue;
        }
        e = count_letter(v->letter, &part);
        if (e != 0) {
            return -1;
        }
        n += part;
    }
    g_count = n;
    return n;
}

static int
map_logical(char *out, int n, const char *leaf)
{
    char trash[FS_PATH_N];

    if (g_map_letter == 0 || leaf == NULL) {
        return -1;
    }
    if (fs_trash_for(g_map_letter, trash, (int)sizeof(trash)) != 0) {
        return FS_ERR_NOTRASH;
    }
    return fs_join(out, n, trash, leaf);
}

static int
map_host(const char *logical, char *host, int n)
{
    int e;

    e = plat_host_path(logical, host, n);
    if (e == PLAT_ERR_SANDBOX) {
        return FS_ERR_SANDBOX;
    }
    return e;
}

/* 1 when host is a regular file whose first line is a map record. */
static int
map_file_looks_ours(const char *host)
{
    FILE *fp;
    char line[MAP_LINE_N];
    struct stat st;
    int ours;

    if (host == NULL || stat(host, &st) != 0 || !S_ISREG(st.st_mode)) {
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    ours = 0;
    if (fgets(line, (int)sizeof(line), fp) != NULL && strchr(line, '\t') != NULL) {
        ours = 1;
    }
    fclose(fp);
    return ours;
}

void
fs_trash_adopt_root(int letter)
{
    char trash[FS_PATH_N];
    char inside[FS_PATH_N], outside[FS_PATH_N], outside_tmp[FS_PATH_N];
    char hin[PLAT_PATH_N], hout[PLAT_PATH_N], htmp[PLAT_PATH_N], htrash[PLAT_PATH_N];
    char root[4];
    struct stat st;
    int outside_ours, tmp_ours;

    letter = norm_letter(letter);
    if (fs_trash_for(letter, trash, (int)sizeof(trash)) != 0) {
        return;
    }
    if (plat_host_path(trash, htrash, (int)sizeof(htrash)) != 0
        || stat(htrash, &st) != 0 || !S_ISDIR(st.st_mode)) {
        return;
    }
    root[0] = (char)letter;
    root[1] = ':';
    root[2] = '/';
    root[3] = '\0';
    if (fs_join(inside, (int)sizeof(inside), trash, "TRASH.MAP") != 0
        || fs_join(outside, (int)sizeof(outside), root, "TRASH.MAP") != 0
        || fs_join(outside_tmp, (int)sizeof(outside_tmp), root, "TRASH.TMP") != 0) {
        return;
    }
    if (plat_host_path(inside, hin, (int)sizeof(hin)) != 0
        || plat_host_path(outside, hout, (int)sizeof(hout)) != 0
        || plat_host_path(outside_tmp, htmp, (int)sizeof(htmp)) != 0) {
        return;
    }
    outside_ours = map_file_looks_ours(hout);
    tmp_ours = map_file_looks_ours(htmp);
    if (!outside_ours && !tmp_ours) {
        return;
    }
    if (stat(hin, &st) == 0 && S_ISREG(st.st_mode)) {
        if (outside_ours) {
            remove(hout);
        }
        if (tmp_ours) {
            remove(htmp);
        }
        plat_log("trash map: removed leftover %s", outside);
        return;
    }
    if (outside_ours) {
        if (rename(hout, hin) == 0) {
            if (tmp_ours) {
                remove(htmp);
            }
            plat_log("trash map: %s -> %s", outside, inside);
        } else {
            plat_log("trash map: could not move %s (%d)", outside,
                     errno ? errno : EACCES);
        }
        return;
    }
    if (rename(htmp, hin) == 0) {
        plat_log("trash map: %s -> %s", outside_tmp, inside);
    } else {
        plat_log("trash map: could not move %s (%d)", outside_tmp,
                 errno ? errno : EACCES);
    }
}

static void
map_unload(void)
{
    free(g_ents);
    g_ents = NULL;
    g_n = 0;
    g_cap = 0;
    g_loaded = 0;
    g_map_letter = 0;
}

static int
map_grow(void)
{
    struct TrashEnt *nn;
    int cap;

    if (g_n < g_cap) {
        return 0;
    }
    if (g_n >= FS_MAX_ENTRIES) {
        return FS_ERR_TOOMANY;
    }
    cap = g_cap == 0 ? 8 : g_cap * 2;
    if (cap > FS_MAX_ENTRIES) {
        cap = FS_MAX_ENTRIES;
    }
    if (cap <= g_n) {
        return FS_ERR_TOOMANY;
    }
    nn = (struct TrashEnt *)realloc(g_ents, (size_t)cap * sizeof(*nn));
    if (nn == NULL) {
        return ENOMEM;
    }
    g_ents = nn;
    g_cap = cap;
    return 0;
}

static void
discard_rest(FILE *fp)
{
    int c;

    while ((c = fgetc(fp)) != EOF && c != '\n') {
    }
}

static int
map_save(void)
{
    char logical[FS_PATH_N], tmp_logical[FS_PATH_N];
    char host[PLAT_PATH_N], tmp_host[PLAT_PATH_N];
    FILE *fp;
    int i, e;

    e = map_logical(logical, (int)sizeof(logical), "TRASH.MAP");
    if (e == 0) {
        e = map_logical(tmp_logical, (int)sizeof(tmp_logical), "TRASH.TMP");
    }
    if (e == 0) {
        e = map_host(logical, host, (int)sizeof(host));
    }
    if (e == 0) {
        e = map_host(tmp_logical, tmp_host, (int)sizeof(tmp_host));
    }
    if (e != 0) {
        map_fail(e);
        return e;
    }
    if (g_n <= 0) {
        remove(host);
        remove(tmp_host);
        return 0;
    }
    fp = fopen(tmp_host, "wb");
    if (fp == NULL) {
        e = errno ? errno : EACCES;
        map_fail(e);
        return e;
    }
    for (i = 0; i < g_n; i++) {
        if (fprintf(fp, "%s\t%s\n", g_ents[i].name, g_ents[i].path) < 0) {
            e = errno ? errno : EIO;
            fclose(fp);
            remove(tmp_host);
            map_fail(e);
            return e;
        }
    }
    if (fclose(fp) != 0) {
        e = errno ? errno : EIO;
        remove(tmp_host);
        map_fail(e);
        return e;
    }
    /* Close the temp before removing the destination. DOS rename
     * does not replace a file that is already there. */
    remove(host);
    if (rename(tmp_host, host) != 0) {
        e = errno ? errno : EACCES;
        map_fail(e);
        return e;
    }
    return 0;
}

static int
map_load(void)
{
    char logical[FS_PATH_N];
    char host[PLAT_PATH_N];
    char line[MAP_LINE_N];
    FILE *fp;
    int e, nread;

    if (g_loaded) {
        return 0;
    }
    fs_trash_adopt_root(g_map_letter);
    e = map_logical(logical, (int)sizeof(logical), "TRASH.MAP");
    if (e == 0) {
        e = map_host(logical, host, (int)sizeof(host));
    }
    if (e != 0) {
        map_fail(e);
        return e;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        if (errno == ENOENT) {
            g_n = 0;
            g_loaded = 1;
            return 0;
        }
        e = errno ? errno : EACCES;
        map_fail(e);
        return e;
    }
    g_n = 0;
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        char *tab;
        char *end;
        int nlen, plen;

        nread = (int)strlen(line);
        if (nread > 0 && line[nread - 1] != '\n' && !feof(fp)) {
            discard_rest(fp);
            continue;
        }
        while (nread > 0 && (line[nread - 1] == '\n' || line[nread - 1] == '\r')) {
            nread--;
            line[nread] = '\0';
        }
        tab = strchr(line, '\t');
        if (tab == NULL || tab == line) {
            continue;
        }
        *tab = '\0';
        end = tab + 1;
        if (end[0] == '\0' || strchr(end, '\t') != NULL) {
            continue;
        }
        if (strchr(line, '/') != NULL || strchr(line, '\\') != NULL
            || strchr(line, ':') != NULL) {
            continue;
        }
        nlen = (int)strlen(line);
        plen = (int)strlen(end);
        if (nlen <= 0 || nlen >= FS_NAME_N || plen <= 0 || plen >= FS_PATH_N) {
            continue;
        }
        if (g_n >= FS_MAX_ENTRIES) {
            fclose(fp);
            map_unload();
            map_fail(FS_ERR_TOOMANY);
            return FS_ERR_TOOMANY;
        }
        e = map_grow();
        if (e != 0) {
            fclose(fp);
            map_unload();
            map_fail(e);
            return e;
        }
        memset(&g_ents[g_n], 0, sizeof(g_ents[g_n]));
        memcpy(g_ents[g_n].name, line, (size_t)nlen + 1);
        memcpy(g_ents[g_n].path, end, (size_t)plen + 1);
        g_n++;
    }
    e = ferror(fp) ? EIO : 0;
    fclose(fp);
    if (e != 0) {
        map_unload();
        map_fail(e);
        return e;
    }
    g_loaded = 1;
    return 0;
}

static int
map_bind(int letter)
{
    letter = norm_letter(letter);
    if (!hard_letter(letter)) {
        map_fail(FS_ERR_NOTRASH);
        return FS_ERR_NOTRASH;
    }
    if (g_loaded && g_map_letter == letter) {
        return 0;
    }
    map_unload();
    g_map_letter = letter;
    return map_load();
}

static void
map_drop_at(int idx)
{
    if (idx < 0 || idx >= g_n) {
        return;
    }
    if (idx < g_n - 1) {
        memmove(&g_ents[idx], &g_ents[idx + 1],
                (size_t)(g_n - idx - 1) * sizeof(g_ents[0]));
    }
    g_n--;
}

static int
map_index(const char *name)
{
    int i;

    for (i = 0; i < g_n; i++) {
        if (plat_pathcasecmp(g_ents[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static void
map_remember(const char *name, const char *origin)
{
    int idx, e, nlen, plen;

    if (name == NULL || origin == NULL) {
        return;
    }
    nlen = (int)strlen(name);
    plen = (int)strlen(origin);
    if (nlen <= 0 || nlen >= FS_NAME_N || plen <= 0 || plen >= FS_PATH_N) {
        map_fail(ENAMETOOLONG);
        return;
    }
    e = map_load();
    if (e != 0) {
        return;
    }
    idx = map_index(name);
    if (idx >= 0) {
        memcpy(g_ents[idx].path, origin, (size_t)plen + 1);
        map_save();
        return;
    }
    e = map_grow();
    if (e != 0) {
        map_fail(e);
        return;
    }
    memset(&g_ents[g_n], 0, sizeof(g_ents[g_n]));
    memcpy(g_ents[g_n].name, name, (size_t)nlen + 1);
    memcpy(g_ents[g_n].path, origin, (size_t)plen + 1);
    g_n++;
    map_save();
}

static void
map_forget(const char *name)
{
    int idx, e;

    e = map_load();
    if (e != 0) {
        return;
    }
    idx = map_index(name);
    if (idx < 0) {
        return;
    }
    map_drop_at(idx);
    map_save();
}

static void
map_rename_key(const char *old_name, const char *new_name)
{
    int found, i, e, nlen;

    nlen = new_name != NULL ? (int)strlen(new_name) : 0;
    if (new_name == NULL || nlen <= 0 || nlen >= FS_NAME_N) {
        map_fail(ENAMETOOLONG);
        return;
    }
    e = map_load();
    if (e != 0) {
        return;
    }
    found = map_index(old_name);
    if (found < 0) {
        return;
    }
    for (i = 0; i < g_n; i++) {
        if (i != found && plat_pathcasecmp(g_ents[i].name, new_name) == 0) {
            map_drop_at(i);
            if (i < found) {
                found--;
            }
            break;
        }
    }
    memcpy(g_ents[found].name, new_name, (size_t)nlen + 1);
    map_save();
}

static void
map_clear(void)
{
    g_n = 0;
    g_loaded = 1;
    map_save();
}

void
fs_trash_note_move(const char *src, const char *dest)
{
    char sb[FS_NAME_N];
    char db[FS_NAME_N];
    int src_in, dest_in, src_let, dest_let;

    if (src == NULL || dest == NULL) {
        return;
    }
    if (plat_pathcasecmp(src, dest) == 0) {
        return;
    }
    src_let = 0;
    dest_let = 0;
    src_in = parent_trash(src, &src_let);
    dest_in = parent_trash(dest, &dest_let);
    if (!src_in && !dest_in) {
        return;
    }
    if (fs_basename(src, sb, (int)sizeof(sb)) != 0
        || fs_basename(dest, db, (int)sizeof(db)) != 0) {
        return;
    }
    fs_trash_invalidate();
    /* The bookkeeping file is not an item. A thrown-away file that was
     * already named TRASH.MAP lands under another name, so its source
     * name can be private while the Trash name is not. */
    if ((dest_in && fs_trash_private_name(db))
        || (src_in && fs_trash_private_name(sb))) {
        return;
    }
    if (src_in && dest_in && src_let == dest_let) {
        if (strcmp(sb, db) != 0 && map_bind(src_let) == 0) {
            map_rename_key(sb, db);
        }
        return;
    }
    if (src_in && map_bind(src_let) == 0) {
        map_forget(sb);
    }
    if (dest_in && map_bind(dest_let) == 0) {
        map_remember(db, src);
    }
}

void
fs_trash_note_rename(const char *src, const char *new_name)
{
    char base[FS_NAME_N];
    int letter;

    if (src == NULL || new_name == NULL || new_name[0] == '\0') {
        return;
    }
    if (!parent_trash(src, &letter)) {
        return;
    }
    if (fs_basename(src, base, (int)sizeof(base)) != 0) {
        return;
    }
    if (fs_trash_private_name(base) || fs_trash_private_name(new_name)) {
        return;
    }
    if (strcmp(base, new_name) == 0) {
        return;
    }
    if (map_bind(letter) != 0) {
        return;
    }
    map_rename_key(base, new_name);
}

void
fs_trash_note_delete(const char *src)
{
    char base[FS_NAME_N];
    int letter;

    if (src == NULL) {
        return;
    }
    if (!parent_trash(src, &letter)) {
        return;
    }
    if (fs_basename(src, base, (int)sizeof(base)) != 0) {
        return;
    }
    if (fs_trash_private_name(base)) {
        return;
    }
    fs_trash_invalidate();
    if (map_bind(letter) != 0) {
        return;
    }
    map_forget(base);
}

static int
name_reserved(char **names, int n, const char *cand)
{
    int i;

    for (i = 0; i < n; i++) {
        if (names[i] != NULL && plat_pathcasecmp(names[i], cand) == 0) {
            return 1;
        }
    }
    return 0;
}

static int
pick_name(const char *trash, const char *base, char **chosen, int nchosen, char *out)
{
    char cand[FS_NAME_N];
    int taken, e, i;

    e = fs_name_taken(trash, base, &taken);
    if (e != 0) {
        return e;
    }
    if (!taken && !name_reserved(chosen, nchosen, base)
        && !fs_trash_private_name(base)) {
        if ((int)strlen(base) >= FS_NAME_N) {
            return ENAMETOOLONG;
        }
        strcpy(out, base);
        return 0;
    }
    for (i = 1; i <= 999; i++) {
        e = fs_duplicate_candidate(trash, base, i, cand, (int)sizeof(cand));
        if (e != 0) {
            return e;
        }
        e = fs_name_taken(trash, cand, &taken);
        if (e != 0) {
            return e;
        }
        if (!taken && !name_reserved(chosen, nchosen, cand)
            && !fs_trash_private_name(cand)) {
            strcpy(out, cand);
            return 0;
        }
    }
    return EEXIST;
}

int
fs_trash_move(char *const *srcs, int nsrc, FsHooks *hk)
{
    char trash[FS_PATH_N];
    char *store;
    char **names;
    char **keep;
    const Volume *v;
    int i, e, nkeep, vi, letter, on_drive;
    unsigned long started;

    store = NULL;
    names = NULL;
    keep = NULL;
    started = plat_msec();
    if (nsrc < 0 || (nsrc > 0 && (size_t)nsrc > (SIZE_MAX / (size_t)FS_NAME_N))) {
        e = ENOMEM;
    } else if (srcs == NULL || nsrc == 0) {
        e = EINVAL;
    } else {
        e = 0;
    }
    for (i = 0; e == 0 && i < nsrc; i++) {
        plat_log("trash source %s", srcs[i] != NULL ? srcs[i] : "(null)");
    }
    for (i = 0; e == 0 && i < nsrc; i++) {
        if (srcs[i] == NULL || srcs[i][0] == '\0') {
            e = EINVAL;
        } else if (volume_root(srcs[i])) {
            e = EINVAL;
        } else {
            letter = norm_letter(fs_volume_of(srcs[i]));
            if (!hard_letter(letter)
                || fs_trash_for(letter, trash, (int)sizeof(trash)) != 0) {
                e = FS_ERR_NOTRASH;
            } else if (same_path(srcs[i], trash) || holds_trash(srcs[i], trash)) {
                e = FS_ERR_SELF;
            }
        }
    }
    if (e == 0) {
        store = (char *)malloc((size_t)nsrc * FS_NAME_N);
        names = (char **)malloc((size_t)nsrc * sizeof(char *));
        keep = (char **)malloc((size_t)nsrc * sizeof(char *));
        if (store == NULL || names == NULL || keep == NULL) {
            e = ENOMEM;
        }
    }
    for (vi = 0; e == 0 && vi < fs_volume_count(); vi++) {
        v = fs_volume_at(vi);
        if (v == NULL || !v->present || v->drive != PLAT_DRIVE_HARD) {
            continue;
        }
        if (fs_trash_for(v->letter, trash, (int)sizeof(trash)) != 0) {
            e = FS_ERR_NOTRASH;
            break;
        }
        on_drive = 0;
        for (i = 0; i < nsrc; i++) {
            if (norm_letter(fs_volume_of(srcs[i])) == norm_letter(v->letter)) {
                on_drive = 1;
                break;
            }
        }
        if (!on_drive) {
            continue;
        }
        nkeep = 0;
        memset(names, 0, (size_t)nsrc * sizeof(char *));
        for (i = 0; e == 0 && i < nsrc; i++) {
            char base[FS_NAME_N];

            if (norm_letter(fs_volume_of(srcs[i])) != norm_letter(v->letter)) {
                continue;
            }
            if (parent_is(srcs[i], trash)) {
                plat_log("trash skip %s", srcs[i]);
                continue;
            }
            if (fs_basename(srcs[i], base, (int)sizeof(base)) != 0 || base[0] == '\0') {
                e = FS_ERR_BADNAME;
                break;
            }
            keep[nkeep] = srcs[i];
            nkeep++;
        }
        if (e != 0) {
            break;
        }
        if (nkeep == 0) {
            continue;
        }
        e = ensure_letter(v->letter);
        if (e != 0) {
            break;
        }
        for (i = 0; e == 0 && i < nkeep; i++) {
            char base[FS_NAME_N];
            char *slot;

            if (fs_basename(keep[i], base, (int)sizeof(base)) != 0 || base[0] == '\0') {
                e = FS_ERR_BADNAME;
                break;
            }
            slot = store + i * FS_NAME_N;
            e = pick_name(trash, base, names, i, slot);
            if (e != 0) {
                break;
            }
            names[i] = slot;
        }
        if (e == 0) {
            plat_log("trash dest %s", trash);
            e = fs_copy_as(keep, nkeep, trash, names, 1, hk);
        }
    }
    free(store);
    free(names);
    free(keep);
    plat_log_step(started, "trash batch: %d sources, error %d (%s)", nsrc, e,
                  e != 0 ? fs_err_text(e) : "ok");
    return e;
}

int
fs_trash_put_away(char *const *srcs, int nsrc, FsHooks *hk)
{
    int i, e, idx, letter;
    unsigned long started;

    started = plat_msec();
    if (nsrc < 0 || (nsrc > 0 && (size_t)nsrc > (SIZE_MAX / (size_t)FS_NAME_N))) {
        e = ENOMEM;
    } else if (srcs == NULL || nsrc == 0) {
        e = EINVAL;
    } else {
        e = 0;
    }
    for (i = 0; e == 0 && i < nsrc; i++) {
        plat_log("put away source %s", srcs[i] != NULL ? srcs[i] : "(null)");
    }
    for (i = 0; e == 0 && i < nsrc; i++) {
        char origin[FS_PATH_N];
        char parent[FS_PATH_N];
        char base[FS_NAME_N];
        char leaf[FS_NAME_N];
        char *one;
        char *dname;

        letter = 0;
        if (srcs[i] == NULL || !parent_trash(srcs[i], &letter)) {
            e = FS_ERR_ORIGIN;
            break;
        }
        e = map_bind(letter);
        if (e != 0) {
            break;
        }
        if (fs_basename(srcs[i], leaf, (int)sizeof(leaf)) != 0 || leaf[0] == '\0') {
            e = FS_ERR_BADNAME;
            break;
        }
        idx = map_index(leaf);
        if (idx < 0) {
            e = FS_ERR_ORIGIN;
            break;
        }
        memcpy(origin, g_ents[idx].path, strlen(g_ents[idx].path) + 1);
        if (fs_parent(origin, parent, (int)sizeof(parent)) != 0
            || fs_basename(origin, base, (int)sizeof(base)) != 0 || base[0] == '\0') {
            e = FS_ERR_HOME;
            break;
        }
        if (!fs_exists(parent) || !fs_is_dir(parent)) {
            e = FS_ERR_HOME;
            break;
        }
        one = srcs[i];
        dname = base;
        e = fs_copy_as(&one, 1, parent, &dname, 1, hk);
    }
    plat_log_step(started, "put away batch: %d sources, error %d (%s)", nsrc, e,
                  e != 0 ? fs_err_text(e) : "ok");
    return e;
}

int
fs_trash_empty(FsHooks *hk)
{
    const Volume *v;
    char trash[FS_PATH_N];
    char host[PLAT_PATH_N];
    char **paths;
    DIR *dp;
    struct dirent *de;
    struct stat st;
    int n, cap, e, i, vi, he;
    unsigned long started;

    paths = NULL;
    dp = NULL;
    n = 0;
    cap = 0;
    started = plat_msec();
    plat_log("empty trash");
    e = 0;
    for (vi = 0; e == 0 && vi < fs_volume_count(); vi++) {
        v = fs_volume_at(vi);
        if (v == NULL || !v->present || v->drive != PLAT_DRIVE_HARD) {
            continue;
        }
        if (fs_trash_for(v->letter, trash, (int)sizeof(trash)) != 0) {
            continue;
        }
        he = plat_host_path(trash, host, (int)sizeof(host));
        if (he == PLAT_ERR_SANDBOX) {
            e = FS_ERR_SANDBOX;
            break;
        }
        if (he != 0) {
            e = he;
            break;
        }
        if (stat(host, &st) != 0) {
            if (errno == ENOENT) {
                continue;
            }
            e = errno ? errno : EIO;
            break;
        }
        if (!S_ISDIR(st.st_mode)) {
            continue;
        }
        dp = opendir(host);
        if (dp == NULL) {
            e = errno ? errno : EACCES;
            break;
        }
        /* Read every name and close this directory before the next one
         * or any delete. DOS FindNext is one global search. */
        while (e == 0) {
            char *path;
            char **nn;

            errno = 0;
            de = readdir(dp);
            if (de == NULL) {
#ifdef ENMFILE
                if (errno == ENMFILE) {
                    errno = 0;
                }
#endif
                if (errno != 0) {
                    e = errno;
                }
                break;
            }
            if (de->d_name[0] == '.'
                && (de->d_name[1] == '\0'
                    || (de->d_name[1] == '.' && de->d_name[2] == '\0'))) {
                continue;
            }
            if (fs_trash_private_name(de->d_name)) {
                continue;
            }
            if (n >= cap) {
                cap = cap == 0 ? 8 : cap * 2;
                nn = (char **)realloc(paths, (size_t)cap * sizeof(char *));
                if (nn == NULL) {
                    e = ENOMEM;
                    continue;
                }
                paths = nn;
            }
            path = (char *)malloc(FS_PATH_N);
            if (path == NULL) {
                e = ENOMEM;
                continue;
            }
            if (fs_join(path, FS_PATH_N, trash, de->d_name) != 0) {
                free(path);
                e = ENAMETOOLONG;
                continue;
            }
            paths[n++] = path;
        }
        closedir(dp);
        dp = NULL;
    }
    if (e == 0 && n > 0) {
        e = fs_delete(paths, n, hk);
    }
    if (e == 0) {
        for (vi = 0; vi < fs_volume_count(); vi++) {
            v = fs_volume_at(vi);
            if (v == NULL || !v->present || v->drive != PLAT_DRIVE_HARD) {
                continue;
            }
            if (map_bind(v->letter) == 0) {
                map_clear();
            }
        }
        g_count = 0;
    }
    for (i = 0; i < n; i++) {
        free(paths[i]);
    }
    free(paths);
    plat_log_step(started, "empty trash: %d items, error %d (%s)", n, e,
                  e != 0 ? fs_err_text(e) : "ok");
    return e;
}
