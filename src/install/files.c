#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "fs/fs.h"
#include "install/install.h"
#include "platform/plat.h"

static int
drive_root(int letter, char *out, int n)
{
    if (out == NULL || n < 4) {
        return -1;
    }
    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    if (letter < 'A' || letter > 'Z') {
        return -1;
    }
    out[0] = (char)letter;
    out[1] = ':';
    out[2] = '/';
    out[3] = '\0';
    return 0;
}

static int
hard_disk(int letter)
{
    const Volume *v;

    v = fs_volume_letter(letter);
    return v != NULL && v->present && v->drive == PLAT_DRIVE_HARD;
}

/* Copy a valid 8.3 folder name. */
static int
copy_folder(const char *folder, char *out, int n)
{
    int len;

    if (out == NULL || n < 2 || !fs_valid_83(folder)) {
        return -1;
    }
    len = (int)strlen(folder);
    if (len >= n) {
        return -1;
    }
    memcpy(out, folder, (size_t)len + 1);
    return 0;
}

static void
set_missing(char *missing, int missing_n, const char *name)
{
    if (missing == NULL || missing_n <= 0) {
        return;
    }
    strncpy(missing, name != NULL ? name : "", (size_t)missing_n - 1);
    missing[missing_n - 1] = '\0';
}

static const char *
source_dir(const char *src_dir, char *buf, int n)
{
    if (src_dir != NULL && src_dir[0] != '\0') {
        return src_dir;
    }
    if (plat_install_dir(buf, n) != 0) {
        return NULL;
    }
    return buf;
}

static int
push_file(const char *dir, const char *name, int required, char paths[][FS_PATH_N],
          char names[][INSTALL_NAME_N], int *n, char *missing, int missing_n)
{
    char path[FS_PATH_N];
    unsigned long started;
    int exists;

    if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
        return -1;
    }
    started = plat_msec();
    plat_log("Checking installer source %s", path);
    exists = fs_exists(path);
    plat_log_step(started, "Installer source %s: %s", path,
                  exists ? "found" : "missing");
    if (!exists) {
        if (!required) {
            return 0;
        }
        set_missing(missing, missing_n, name);
        return ENOENT;
    }
    if (*n >= INSTALL_MAX_FILES) {
        return -1;
    }
    memcpy(paths[*n], path, strlen(path) + 1);
    strncpy(names[*n], name, INSTALL_NAME_N - 1);
    names[*n][INSTALL_NAME_N - 1] = '\0';
    (*n)++;
    return 0;
}

static void
remove_if_empty(const char *dest)
{
    FolderEntry ent;
    char path[FS_PATH_N];
    char *p;
    int n, e;

    n = 0;
    e = fs_list_dir(dest, &ent, 1, &n);
    if (e != 0 || n != 0) {
        return;
    }
    strncpy(path, dest, sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';
    p = path;
    fs_delete(&p, 1, NULL);
}

int
install_hard_disks(char *letters, int max)
{
    const Volume *v;
    int i, n, c;

    if (letters == NULL || max <= 0) {
        return 0;
    }
    n = fs_volume_count();
    c = 0;
    for (i = 0; i < n && c < max; i++) {
        v = fs_volume_at(i);
        if (v != NULL && v->present && v->drive == PLAT_DRIVE_HARD) {
            plat_log("installer hard disk %c:", v->letter);
            letters[c++] = v->letter;
        }
    }
    return c;
}

int
install_sources(const char *src_dir, char paths[][FS_PATH_N],
                char names[][INSTALL_NAME_N], int *n, char *missing, int missing_n)
{
    char buf[FS_PATH_N];
    const char *dir;
    int e;

    if (paths == NULL || names == NULL || n == NULL) {
        return -1;
    }
    *n = 0;
    set_missing(missing, missing_n, "");
    dir = source_dir(src_dir, buf, (int)sizeof(buf));
    if (dir == NULL) {
        return -1;
    }
    e = push_file(dir, "FINDER.EXE", 1, paths, names, n, missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = push_file(dir, "FINDUI.EXE", 1, paths, names, n, missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = push_file(dir, "CWSDPMI.EXE", 1, paths, names, n, missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = push_file(dir, "HELP.ZIP", 1, paths, names, n, missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = push_file(dir, "README.TXT", 0, paths, names, n, missing, missing_n);
    if (e != 0) {
        return e;
    }
    return push_file(dir, "CACERT.PEM", 0, paths, names, n, missing, missing_n);
}

static int
require_modules(const char *dir, char path[FS_PATH_N], char *missing, int missing_n)
{
    unsigned long started;
    int isdir;

    if (fs_join(path, FS_PATH_N, dir, "MODULES") != 0) {
        return -1;
    }
    started = plat_msec();
    plat_log("Checking installer source %s", path);
    isdir = fs_is_dir(path);
    plat_log_step(started, "Installer source %s: %s", path,
                  isdir ? "found" : "missing");
    if (!isdir) {
        set_missing(missing, missing_n, "MODULES");
        return ENOENT;
    }
    return 0;
}

static int
require_bundle(const char *apps, const char *id, const char *label, char *missing,
               int missing_n)
{
    char bundle[FS_PATH_N], file[FS_PATH_N];
    const char *names[] = {"MANIFEST.INI", "MAIN.APP"};
    int i;

    if (fs_join(bundle, sizeof(bundle), apps, id) != 0 || !fs_is_dir(bundle)) {
        set_missing(missing, missing_n, label);
        return ENOENT;
    }
    for (i = 0; i < 2; i++) {
        if (fs_join(file, sizeof(file), bundle, names[i]) != 0 || !fs_exists(file)
            || fs_is_dir(file)) {
            set_missing(missing, missing_n, names[i]);
            return ENOENT;
        }
    }
    return 0;
}

static int
optional_apps(const char *dir, char path[FS_PATH_N], char *missing, int missing_n)
{
    int e;

    if (fs_join(path, FS_PATH_N, dir, "APPS") != 0) return ENAMETOOLONG;
    if (!fs_exists(path)) {
#ifdef __DJGPP__
        set_missing(missing, missing_n, "APPS");
        return ENOENT;
#else
        /* The Linux installer can also install older DOS payloads. */
        path[0] = '\0';
        return 0;
#endif
    }
    if (!fs_is_dir(path)) {
        set_missing(missing, missing_n, "APPS");
        return ENOENT;
    }
    e = require_bundle(path, "CALC.APP", "APPS/CALC.APP", missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = require_bundle(path, "MIXER.APP", "APPS/MIXER.APP", missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = require_bundle(path, "PICTURE.APP", "APPS/PICTURE.APP", missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = require_bundle(path, "EDITOR.APP", "APPS/EDITOR.APP", missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = require_bundle(path, "SOUND.APP", "APPS/SOUND.APP", missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = require_bundle(path, "VIDEO.APP", "APPS/VIDEO.APP", missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = require_bundle(path, "CDPLAYER.APP", "APPS/CDPLAYER.APP", missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = require_bundle(path, "VIEWER.APP", "APPS/VIEWER.APP", missing, missing_n);
    if (e != 0) {
        return e;
    }
    return require_bundle(path, "KYUSHIKI.APP", "APPS/KYUSHIKI.APP", missing,
                          missing_n);
}

int
install_modules(const char *src_dir, char *missing, int missing_n)
{
    char buf[FS_PATH_N], path[FS_PATH_N];
    const char *dir;
    int e;

    set_missing(missing, missing_n, "");
    dir = source_dir(src_dir, buf, (int)sizeof(buf));
    if (dir == NULL) {
        return -1;
    }
    e = require_modules(dir, path, missing, missing_n);
    return e ? e : optional_apps(dir, path, missing, missing_n);
}

int
install_has_finder(int letter, const char *folder)
{
    char root[8], name[16], dir[FS_PATH_N], exe[FS_PATH_N];

    if (copy_folder(folder, name, (int)sizeof(name)) != 0) {
        return 0;
    }
    if (drive_root(letter, root, (int)sizeof(root)) != 0) {
        return 0;
    }
    if (fs_join(dir, (int)sizeof(dir), root, name) != 0) {
        return 0;
    }
    if (fs_join(exe, (int)sizeof(exe), dir, "FINDER.EXE") != 0) {
        return 0;
    }
    return fs_exists(exe);
}

/* Compare existing paths after resolving aliases so a forced install
 * cannot unlink its own source files. */
static int
same_existing_path(const char *src, const char *dest)
{
    char host[PLAT_PATH_N];
    char *a, *b;
    int same;

    if (plat_host_path(dest, host, sizeof(host)) != 0) {
        return 0;
    }
    b = realpath(host, NULL);
    if (b == NULL) {
        return 0;
    }
    a = plat_host_path(src, host, sizeof(host)) == 0 ? realpath(host, NULL) : NULL;
    same = a != NULL && plat_pathcasecmp(a, b) == 0;
    free(a);
    free(b);
    return same;
}

int
install_same_place(const char *src_dir, int letter, const char *folder)
{
    char buf[FS_PATH_N], root[8], name[16], dest[FS_PATH_N];
    char a[FS_PATH_N], b[FS_PATH_N];
    const char *dir;

    if (copy_folder(folder, name, (int)sizeof(name)) != 0) {
        return 0;
    }
    dir = source_dir(src_dir, buf, (int)sizeof(buf));
    if (dir == NULL) {
        return 0;
    }
    if (drive_root(letter, root, (int)sizeof(root)) != 0) {
        return 0;
    }
    if (fs_join(dest, (int)sizeof(dest), root, name) != 0) {
        return 0;
    }
    return plat_dos_path(dir, a, (int)sizeof(a)) == 0
           && plat_dos_path(dest, b, (int)sizeof(b)) == 0
           && plat_pathcasecmp(a, b) == 0;
}

static int
copy_to(const char *src_dir, const char *dest, FsHooks *hk,
        int (*confirm)(const char *), char *missing, int missing_n)
{
    char buf[FS_PATH_N], src[FS_PATH_N], parent[FS_PATH_N], name[FS_NAME_N];
    char target[FS_PATH_N];
    char paths[INSTALL_MAX_FILES][FS_PATH_N];
    char names[INSTALL_MAX_FILES][INSTALL_NAME_N];
    char modpath[FS_PATH_N], apppath[FS_PATH_N];
    char *srcp[INSTALL_MAX_FILES + 2];
    char *namep[INSTALL_MAX_FILES + 2];
    const char *dir;
    int n, i, e, created;

    if (!hard_disk(fs_volume_of(dest))) {
        return EINVAL;
    }
    if (dest[3] == '\0' || fs_parent(dest, parent, sizeof(parent)) != 0
        || fs_basename(dest, name, sizeof(name)) != 0 || !fs_valid_name(parent, name)) {
        return FS_ERR_BADNAME;
    }
    dir = source_dir(src_dir, buf, (int)sizeof(buf));
    if (dir == NULL) {
        return -1;
    }
    plat_log("Install from %s to %s", dir, dest);
    if (plat_dos_path(dir, src, (int)sizeof(src)) == 0
        && plat_pathcasecmp(src, dest) == 0) {
        return FS_ERR_SELF;
    }
    e = install_sources(dir, paths, names, &n, missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = require_modules(dir, modpath, missing, missing_n);
    if (e != 0) {
        return e;
    }
    e = optional_apps(dir, apppath, missing, missing_n);
    if (e) return e;
    /* Validate the program-file targets before writing any files. */
    for (i = 0; i < n; i++) {
        if (fs_join(target, sizeof(target), dest, names[i]) != 0) {
            return ENAMETOOLONG;
        }
        if (fs_is_dir(target)) {
            return EISDIR;
        }
        if (fs_exists(target) && same_existing_path(paths[i], target)) {
            return FS_ERR_SELF;
        }
        srcp[i] = paths[i];
        namep[i] = names[i];
    }
    srcp[n] = modpath;
    namep[n++] = NULL;
    if (apppath[0]) {
        srcp[n] = apppath;
        namep[n++] = NULL;
    }
    created = 0;
    if (fs_exists(dest)) {
        if (!fs_is_dir(dest)) {
            return ENOTDIR;
        }
        if (confirm != NULL && !confirm(dest)) {
            return FS_ERR_CANCEL;
        }
    } else {
        e = fs_mkdir(parent, name);
        if (e != 0) {
            return e;
        }
        created = 1;
    }
    e = fs_copy_as(srcp, n, dest, namep, 0, hk);
    if (e != 0 && created) {
        remove_if_empty(dest);
    }
    return e;
}

int
install_copy_to(const char *src_dir, const char *dest, FsHooks *hk,
                int (*confirm)(const char *), char *missing, int missing_n)
{
    char logical[FS_PATH_N];
    unsigned long started;
    int e;

    set_missing(missing, missing_n, "");
    started = plat_msec();
    e = plat_dos_path(dest, logical, sizeof(logical));
    if (e == 0) {
        plat_log("Checking installation directory %s", logical);
        e = copy_to(src_dir, logical, hk, confirm, missing, missing_n);
    }
    plat_log_step(started, "Install to %s: error %d (%s)", dest != NULL ? dest : "", e,
                  e ? fs_err_text(e) : "ok");
    return e;
}

int
install_copy(const char *src_dir, int letter, const char *folder, FsHooks *hk,
             char *missing, int missing_n)
{
    char root[8], name[INSTALL_NAME_N], dest[FS_PATH_N];

    set_missing(missing, missing_n, "");
    if (!hard_disk(letter) || drive_root(letter, root, sizeof(root)) != 0) {
        return EINVAL;
    }
    if (copy_folder(folder, name, sizeof(name)) != 0
        || fs_join(dest, sizeof(dest), root, name) != 0) {
        return FS_ERR_BADNAME;
    }
    return install_copy_to(src_dir, dest, hk, NULL, missing, missing_n);
}
