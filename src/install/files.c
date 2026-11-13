#include <errno.h>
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

/* Drop a trailing slash so C:/FINDER/ and C:/FINDER compare equal.
 * A drive root stays C:/. */
static void
norm_dir(const char *in, char *out, int n)
{
    int len;

    if (out == NULL || n < 1) {
        return;
    }
    out[0] = '\0';
    if (in == NULL) {
        return;
    }
    strncpy(out, in, (size_t)n - 1);
    out[n - 1] = '\0';
    len = (int)strlen(out);
    while (len > 3 && (out[len - 1] == '/' || out[len - 1] == '\\')) {
        len--;
        out[len] = '\0';
    }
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
push_file(const char *dir, const char *name, int required,
          char paths[][FS_PATH_N], char names[][INSTALL_NAME_N], int *n,
          char *missing, int missing_n)
{
    char path[FS_PATH_N];

    if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
        return -1;
    }
    if (!fs_exists(path)) {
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
                char names[][INSTALL_NAME_N], int *n,
                char *missing, int missing_n)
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
    return push_file(dir, "WELCOME.TXT", 0, paths, names, n, missing, missing_n);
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
    norm_dir(dir, a, (int)sizeof(a));
    norm_dir(dest, b, (int)sizeof(b));
    return plat_pathcasecmp(a, b) == 0;
}

int
install_copy(const char *src_dir, int letter, const char *folder,
             FsHooks *hk, char *missing, int missing_n)
{
    char buf[FS_PATH_N];
    char paths[INSTALL_MAX_FILES][FS_PATH_N];
    char names[INSTALL_MAX_FILES][INSTALL_NAME_N];
    char root[8], name[16], dest[FS_PATH_N];
    char *srcp[INSTALL_MAX_FILES];
    char *namep[INSTALL_MAX_FILES];
    const char *dir;
    int n, i, e, created;

    set_missing(missing, missing_n, "");
    if (!hard_disk(letter)) {
        return EINVAL;
    }
    if (copy_folder(folder, name, (int)sizeof(name)) != 0) {
        return FS_ERR_BADNAME;
    }
    dir = source_dir(src_dir, buf, (int)sizeof(buf));
    if (dir == NULL) {
        return -1;
    }
    e = install_sources(dir, paths, names, &n, missing, missing_n);
    if (e != 0) {
        return e;
    }
    if (install_same_place(dir, letter, name)) {
        return FS_ERR_SELF;
    }
    if (drive_root(letter, root, (int)sizeof(root)) != 0) {
        return EINVAL;
    }
    if (fs_join(dest, (int)sizeof(dest), root, name) != 0) {
        return -1;
    }
    if (fs_exists(dest) && !fs_is_dir(dest)) {
        return ENOTDIR;
    }
    created = 0;
    if (!fs_exists(dest)) {
        e = fs_mkdir(root, name);
        if (e != 0) {
            return e;
        }
        created = 1;
    }
    for (i = 0; i < n; i++) {
        srcp[i] = paths[i];
        namep[i] = names[i];
    }
    e = fs_copy_as(srcp, n, dest, namep, 0, hk);
    if (e != 0 && created) {
        remove_if_empty(dest);
    }
    return e;
}
