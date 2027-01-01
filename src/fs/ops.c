#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include "fs/fs.h"
#include "fs/description.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "platform/perf.h"

#define COPY_CHUNK 32768
#define MAX_DEPTH 32
#ifndef O_BINARY
#define O_BINARY 0
#endif
/* copy_file left the destination in place. Caller must not delete the source. */
#define COPY_SKIPPED 1005

struct copy_state {
    unsigned char *buf;
    int overwrite;
};

static unsigned long g_op_bytes;
static void (*g_changed)(const char *logical);

void
fs_watch_changes(void (*changed)(const char *logical))
{
    g_changed = changed;
}

void
fs_note_change(const char *logical)
{
    if (g_changed && logical) {
        g_changed(logical);
    }
}

void
fs_op_bytes(unsigned long n)
{
    g_op_bytes = n;
}

unsigned long
fs_op_byte_count(void)
{
    return g_op_bytes;
}

static int
pump(FsHooks *hk)
{
    if (hk && hk->pump) {
        return hk->pump(hk->ctx);
    }
    return 0;
}

static void
upd(FsHooks *hk, const char *src, const char *dest, unsigned long done,
    unsigned long total, unsigned long nd, unsigned long nt)
{
    if (hk && hk->update) {
        hk->update(hk->ctx, src, dest, done, total, nd, nt);
    }
}

/* Remember Yes-to-all / No-to-all for the rest of this fs_copy.
 * *replace is 1 to overwrite, 0 to leave the destination and continue. */
static int
take_ow(FsHooks *hk, const char *name, int many, int *policy, int *replace)
{
    int r;

    *replace = 1;
    if (*policy == FS_OW_YES_ALL) {
        return 0;
    }
    if (*policy == FS_OW_NO_ALL) {
        *replace = 0;
        return 0;
    }
    if (hk == NULL || hk->overwrite == NULL) {
        return 0;
    }
    r = hk->overwrite(hk->ctx, name, many);
    if (r == FS_OW_YES_ALL) {
        *policy = FS_OW_YES_ALL;
        return 0;
    }
    if (r == FS_OW_NO_ALL) {
        *policy = FS_OW_NO_ALL;
        *replace = 0;
        return 0;
    }
    if (r == FS_OW_REPLACE) {
        return 0;
    }
    return FS_ERR_CANCEL;
}

static int
copy_is_many(char *const *srcs, int nsrc)
{
    int i;

    if (nsrc > 1) {
        return 1;
    }
    for (i = 0; i < nsrc; i++) {
        if (srcs[i] != NULL && fs_is_dir(srcs[i])) {
            return 1;
        }
    }
    return 0;
}

static int
host_of(const char *logical, char *host, int n)
{
    int e;
    e = plat_host_path(logical, host, n);
    if (e == PLAT_ERR_SANDBOX) {
        return FS_ERR_SANDBOX;
    }
    return e;
}

static int
is_prefix_path(const char *parent, const char *child)
{
    int lp;
    lp = (int)strlen(parent);
    if (lp <= 0) {
        return 0;
    }
    if (plat_pathcasecmp(parent, child) == 0) {
        return 1;
    }
    if ((int)strlen(child) <= lp) {
        return 0;
    }
    if (plat_pathcasecmp(parent, child) != 0) {
        /* compare prefix */
        char tmp[FS_PATH_N];
        if (lp >= FS_PATH_N) {
            return 0;
        }
        memcpy(tmp, child, (size_t)lp);
        tmp[lp] = '\0';
        if (plat_pathcasecmp(tmp, parent) != 0) {
            return 0;
        }
        return child[lp] == '/' || child[lp] == '\\';
    }
    return 0;
}

static int
scan_cancel(FsHooks *hk)
{
    if (hk && hk->discover && pump(hk)) {
        return 1;
    }
    return 0;
}

struct dir_names {
    char **names;
    int n;
};

static void
dir_names_free(struct dir_names *list)
{
    int i;

    if (list->names != NULL) {
        for (i = 0; i < list->n; i++) {
            free(list->names[i]);
        }
        free(list->names);
    }
    list->names = NULL;
    list->n = 0;
}

/* Keep callbacks outside the entire DOS search. Even a stat from a
 * progress callback can invalidate FindNext and look like normal EOF. */
static int
dir_names_load(const char *host, struct dir_names *list, FsHooks *hk, int scanning)
{
    DIR *dp;
    struct dirent *de;
    char **nn;
    char *s;
    int cap, e;

    list->names = NULL;
    list->n = 0;
    if (scanning ? scan_cancel(hk) : pump(hk)) {
        return FS_ERR_CANCEL;
    }
    dp = opendir(host);
    if (dp == NULL) {
        return errno ? errno : EACCES;
    }
    cap = 0;
    for (;;) {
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
                closedir(dp);
                dir_names_free(list);
                return e;
            }
            break;
        }
        if (de->d_name[0] == '.'
            && (de->d_name[1] == '\0'
                || (de->d_name[1] == '.' && de->d_name[2] == '\0'))) {
            continue;
        }
        if (list->n >= cap) {
            cap = cap == 0 ? 32 : cap * 2;
            nn = (char **)realloc(list->names, (size_t)cap * sizeof(char *));
            if (nn == NULL) {
                closedir(dp);
                dir_names_free(list);
                return ENOMEM;
            }
            list->names = nn;
        }
        s = (char *)malloc(strlen(de->d_name) + 1);
        if (s == NULL) {
            closedir(dp);
            dir_names_free(list);
            return ENOMEM;
        }
        strcpy(s, de->d_name);
        list->names[list->n++] = s;
    }
    if (closedir(dp) != 0) {
        e = errno ? errno : EIO;
        dir_names_free(list);
        return e;
    }
    if (scanning ? scan_cancel(hk) : pump(hk)) {
        dir_names_free(list);
        return FS_ERR_CANCEL;
    }
    return 0;
}

static void
scan_note(FsHooks *hk, const char *title, const char *path, unsigned long nfiles,
          unsigned long ndirs)
{
    if (hk && hk->discover) {
        hk->discover(hk->ctx, title, path, nfiles, ndirs);
    }
}

static int
scan_one(const char *src, unsigned long *bytes, unsigned long *nfiles,
         unsigned long *ndirs, int depth, FsHooks *hk, const char *title)
{
    char host[PLAT_PATH_N], child[FS_PATH_N];
    struct dir_names kids;
    struct stat st;
    int i, e;

    if (depth > MAX_DEPTH) {
        return -1;
    }
    if (scan_cancel(hk)) {
        return FS_ERR_CANCEL;
    }
    e = host_of(src, host, (int)sizeof(host));
    if (e != 0) {
        return e;
    }
    if (stat(host, &st) != 0) {
        return errno ? errno : ENOENT;
    }
    if (S_ISDIR(st.st_mode)) {
        (*ndirs)++;
        scan_note(hk, title, src, *nfiles, *ndirs);
        e = dir_names_load(host, &kids, hk, 1);
        if (e != 0) {
            return e;
        }
        for (i = 0; i < kids.n; i++) {
            if (scan_cancel(hk)) {
                dir_names_free(&kids);
                return FS_ERR_CANCEL;
            }
            if (fs_join(child, (int)sizeof(child), src, kids.names[i]) != 0) {
                dir_names_free(&kids);
                return ENAMETOOLONG;
            }
            e = scan_one(child, bytes, nfiles, ndirs, depth + 1, hk, title);
            if (e != 0) {
                dir_names_free(&kids);
                return e;
            }
        }
        dir_names_free(&kids);
        return 0;
    }
    (*nfiles)++;
    *bytes += (unsigned long)st.st_size;
    scan_note(hk, title, src, *nfiles, *ndirs);
    return 0;
}

/* Open progress before the walk when discover is set. A self-copy is
 * rejected before that, so the window does not flash for an instant error.
 * Cancel during the walk copies or deletes nothing. */
static int
prescan(char *const *srcs, int nsrc, const char *dest_dir, int check_self, FsHooks *hk,
        const char *title, unsigned long *bytes, unsigned long *nfiles,
        unsigned long *ndirs, unsigned long *ends)
{
    int i, e, opened;

    *bytes = 0;
    *nfiles = 0;
    *ndirs = 0;
    opened = 0;
    e = 0;
    for (i = 0; i < nsrc; i++) {
        if (check_self && dest_dir != NULL && is_prefix_path(srcs[i], dest_dir)) {
            e = FS_ERR_SELF;
            break;
        }
        if (!opened && hk && hk->discover) {
            hk->discover(hk->ctx, title, NULL, 0, 0);
            opened = 1;
        }
        e = scan_one(srcs[i], bytes, nfiles, ndirs, 0, hk, title);
        if (e != 0) {
            break;
        }
        if (ends != NULL) {
            ends[i] = *nfiles + *ndirs;
        }
    }
    if (e == 0 && opened && scan_cancel(hk)) {
        e = FS_ERR_CANCEL;
    }
    if (e != 0 && opened && hk && hk->end) {
        hk->end(hk->ctx);
    }
    return e;
}

static void
note_io(FsHooks *hk, int phase, unsigned long nbytes)
{
    if (hk != NULL && hk->blocking != NULL) {
        hk->blocking(hk->ctx, phase, nbytes);
    }
}

static int
copy_file(const char *src, const char *dest, int move, FsHooks *hk, unsigned long *done,
          unsigned long total, unsigned long *nd, unsigned long nt, int many,
          struct copy_state *copy)
{
    char hs[PLAT_PATH_N], hd[PLAT_PATH_N];
    int in, out, e;
    int nread, nwrite, off, painted, exists;
    unsigned long nbytes, written, started;
    struct stat st;

#ifdef FINDER_INSTALL
    (void)move;
#endif
    started = plat_msec();
    written = 0;

    e = host_of(src, hs, (int)sizeof(hs));
    if (e != 0) {
        return e;
    }
    e = host_of(dest, hd, (int)sizeof(hd));
    if (e != 0) {
        return e;
    }
    exists = stat(hd, &st) == 0;
    if (exists) {
        int replace, de, isdir;
        isdir = S_ISDIR(st.st_mode);
        de = take_ow(hk, dest, many, &copy->overwrite, &replace);
        if (de != 0) {
            return de;
        }
        if (!replace) {
            if (stat(hs, &st) == 0 && st.st_size > 0) {
                *done += (unsigned long)st.st_size;
            }
            (*nd)++;
            upd(hk, src, dest, *done, total, *nd, nt);
            return COPY_SKIPPED;
        }
        if (isdir) {
            return EISDIR;
        }
#ifndef FINDER_INSTALL
        e = desc_prepare(src, dest, move, hk);
        if (e) return e;
#endif
    }
    if (copy->buf == NULL) {
        copy->buf = plat_block_alloc(COPY_CHUNK);
        if (copy->buf == NULL) {
            plat_log_step(started, "copy file %s -> %s: buffer error %d (%s)", src,
                          dest, ENOMEM, fs_err_text(ENOMEM));
            return ENOMEM;
        }
    }
    if (exists) {
        unlink(hd);
    }
    /* DOS text mode stops at Ctrl-Z and rewrites CRLF. Copy the bytes. */
    in = open(hs, O_RDONLY | O_BINARY);
    if (in < 0) {
        return errno ? errno : EACCES;
    }
    out = open(hd, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0644);
    if (out < 0) {
        e = errno ? errno : EACCES;
        close(in);
        return e;
    }
    nbytes = 0;
    if (stat(hs, &st) == 0 && st.st_size > 0) {
        nbytes = (unsigned long)st.st_size;
    }
    painted = 0;
    e = 0;
    for (;;) {
        if (pump(hk)) {
            close(in);
            close(out);
            unlink(hd);
            e = FS_ERR_CANCEL;
            goto io_out;
        }
        /* After pump, which may blit. Paint before the blocking read. */
        if (!painted) {
            note_io(hk, 1, nbytes);
            painted = 1;
        }
        nread = (int)read(in, copy->buf, COPY_CHUNK);
        if (nread < 0) {
            e = errno ? errno : EIO;
            close(in);
            close(out);
            unlink(hd);
            goto io_out;
        }
        if (nread == 0) {
            break;
        }
        off = 0;
        while (off < nread) {
            nwrite = (int)write(out, copy->buf + off, (size_t)(nread - off));
            if (nwrite <= 0) {
                e = errno ? errno : ENOSPC;
                close(in);
                close(out);
                unlink(hd);
                goto io_out;
            }
            written += (unsigned long)nwrite;
            off += nwrite;
            *done += (unsigned long)nwrite;
            upd(hk, src, dest, *done, total, *nd, nt);
        }
    }
    close(in);
    close(out);
    (*nd)++;
    upd(hk, src, dest, *done, total, *nd, nt);
io_out:
    plat_log_step(started, "copy file %s -> %s: %lu bytes written, error %d (%s)", src,
                  dest, written, e, e != 0 ? fs_err_text(e) : "ok");
    if (painted) {
        note_io(hk, 0, nbytes);
    }
    return e;
}

static int
copy_tree(const char *src, const char *dest, int move, FsHooks *hk, unsigned long *done,
          unsigned long total, unsigned long *nd, unsigned long nt, int depth, int many,
          struct copy_state *copy, int indexed_parent)
{
    char host[PLAT_PATH_N], childs[FS_PATH_N], childd[FS_PATH_N];
    char parent[FS_PATH_N], base[FS_NAME_N];
    struct dir_names kids;
    struct stat st;
    int i, e, fresh = 0;
#ifdef FINDER_INSTALL
    (void)indexed_parent;
#endif

    if (depth > MAX_DEPTH) {
        return -1;
    }
    if (pump(hk)) {
        return FS_ERR_CANCEL;
    }
    if (fs_parent(dest, parent, sizeof(parent)) != 0
        || fs_basename(dest, base, sizeof(base)) != 0 || !fs_valid_name(parent, base)) {
        return FS_ERR_BADNAME;
    }
    e = host_of(src, host, (int)sizeof(host));
    if (e != 0) {
        return e;
    }
    if (stat(host, &st) != 0) {
        return errno ? errno : ENOENT;
    }
#ifndef FINDER_INSTALL
    if (!indexed_parent && (S_ISDIR(st.st_mode) || !fs_exists(dest))) {
        e = desc_prepare(src, dest, move, hk);
        if (e) return e;
    }
#endif
    if (!S_ISDIR(st.st_mode)) {
        e = copy_file(src, dest, move, hk, done, total, nd, nt, many, copy);
        if (e == COPY_SKIPPED) {
            return 0;
        }
#ifndef FINDER_INSTALL
        if (!e && !indexed_parent) e = desc_copy(src, dest);
        if (!e && !plat_pathcasecmp(base, DESC_NAME)) {
            int attrs;

            if (!plat_get_attrs(host, &attrs) && !host_of(dest, host, sizeof(host))) {
                e = plat_set_attrs(host, attrs);
            }
        }
#endif
        if (e == 0 && move) {
            char hs[PLAT_PATH_N];
            if (host_of(src, hs, (int)sizeof(hs)) == 0) {
                if (unlink(hs)) return errno;
#ifndef FINDER_INSTALL
                if (!indexed_parent) e = desc_remove(src);
#endif
            }
        }
        return e;
    }
    /* directory */
    e = host_of(dest, host, (int)sizeof(host));
    if (e != 0) {
        return e;
    }
    if (stat(host, &st) != 0) {
        e = plat_mkdir(host);
        fresh = e == 0;
        if (e != 0 && e != EEXIST) {
            return e;
        }
    }
    (*nd)++;
    upd(hk, src, dest, *done, total, *nd, nt);
    e = host_of(src, host, (int)sizeof(host));
    if (e != 0) {
        return e;
    }
    e = dir_names_load(host, &kids, hk, 0);
    if (e != 0) {
        return e;
    }
    /* In a new folder copy the entire index once, including unknown
     * records. Move it last so an interrupted move retains the source. */
    if (fresh && move) {
        for (i = 0; i < kids.n; i++) {
            if (!plat_pathcasecmp(kids.names[i], DESC_NAME)) {
                char *tmp = kids.names[i];

                kids.names[i] = kids.names[kids.n - 1];
                kids.names[kids.n - 1] = tmp;
                break;
            }
        }
    }
    for (i = 0; i < kids.n; i++) {
        if (fs_join(childs, (int)sizeof(childs), src, kids.names[i]) != 0
            || fs_join(childd, (int)sizeof(childd), dest, kids.names[i]) != 0) {
            dir_names_free(&kids);
            return ENAMETOOLONG;
        }
#ifndef FINDER_INSTALL
        /* Each successful child carries its record. Do not copy the raw
         * index over a merged directory, or reopen a removed index. */
        if (!fresh && !plat_pathcasecmp(kids.names[i], DESC_NAME)
            && !fs_is_dir(childs)) {
            (*nd)++;
            continue;
        }
#endif
        e = copy_tree(childs, childd, move, hk, done, total, nd, nt, depth + 1, many,
                      copy, fresh);
        if (e != 0) {
            dir_names_free(&kids);
            return e;
        }
    }
    dir_names_free(&kids);
#ifndef FINDER_INSTALL
    if (!indexed_parent) e = desc_copy(src, dest);
    if (e) return e;
#endif
    /* A skipped child leaves this directory in place. That is not a
     * failure of the move. An empty directory is removed. */
    if (move) {
        if (host_of(src, host, (int)sizeof(host)) == 0) {
            if (rmdir(host) == 0) {
#ifndef FINDER_INSTALL
                if (!indexed_parent) return desc_remove(src);
#endif
            }
        }
    }
    return 0;
}

static int
del_tree(const char *src, FsHooks *hk, unsigned long *nd, unsigned long nt, int depth)
{
    char host[PLAT_PATH_N], child[FS_PATH_N];
    struct dir_names kids;
    struct stat st;
    int i, e;

    if (depth > MAX_DEPTH) {
        return -1;
    }
    if (pump(hk)) {
        return FS_ERR_CANCEL;
    }
    e = host_of(src, host, (int)sizeof(host));
    if (e != 0) {
        return e;
    }
    if (stat(host, &st) != 0) {
        return errno ? errno : ENOENT;
    }
    if (S_ISDIR(st.st_mode)) {
        e = dir_names_load(host, &kids, hk, 0);
        if (e != 0) {
            return e;
        }
        for (i = 0; i < kids.n; i++) {
            if (fs_join(child, (int)sizeof(child), src, kids.names[i]) != 0) {
                dir_names_free(&kids);
                return ENAMETOOLONG;
            }
            e = del_tree(child, hk, nd, nt, depth + 1);
            if (e != 0) {
                dir_names_free(&kids);
                return e;
            }
        }
        dir_names_free(&kids);
        if (rmdir(host) != 0) {
            return errno ? errno : EACCES;
        }
    } else {
        if (unlink(host) != 0) {
            return errno ? errno : EACCES;
        }
    }
#ifndef FINDER_INSTALL
    if (!depth) {
        e = desc_remove(src);
        if (e) return e;
    }
#endif
    (*nd)++;
    upd(hk, src, NULL, *nd, nt, *nd, nt);
    return 0;
}

/* *taken is 1 when dir already has name, ignoring case.
 * The directory is closed before return. DOS FindNext is one global
 * search, so the caller must not mkdir while it is open. */
int
fs_name_taken(const char *dir, const char *name, int *taken)
{
    char host[PLAT_PATH_N];
    DIR *dp;
    struct dirent *de;
    int e;

    *taken = 0;
#ifndef FINDER_INSTALL
    if (fs_zip_contains(dir)) {
        char child[FS_PATH_N];
        if (fs_join(child, sizeof(child), dir, name) != 0) {
            return ENAMETOOLONG;
        }
        *taken = fs_exists(child);
        return 0;
    }
#endif
    e = host_of(dir, host, (int)sizeof(host));
    if (e != 0) {
        return e;
    }
    dp = opendir(host);
    if (dp == NULL) {
        return errno ? errno : EACCES;
    }
    for (;;) {
        errno = 0;
        de = readdir(dp);
        if (de == NULL) {
#ifdef ENMFILE
            if (errno == ENMFILE) {
                errno = 0;
            }
#endif
            break;
        }
        if (plat_pathcasecmp(de->d_name, name) == 0) {
            closedir(dp);
            *taken = 1;
            return 0;
        }
    }
    e = errno;
    closedir(dp);
    return e;
}

static int
mkdir_impl(const char *dir, const char *name)
{
    char path[FS_PATH_N], host[PLAT_PATH_N];
    int e, taken;

    if (dir == NULL || dir[0] == '\0' || name == NULL || name[0] == '\0') {
        return FS_ERR_BADNAME;
    }
    if (strchr(name, '/') != NULL || strchr(name, '\\') != NULL
        || strchr(name, ':') != NULL) {
        return FS_ERR_BADNAME;
    }
    if (!fs_valid_name(dir, name)) {
        return FS_ERR_BADNAME;
    }
    if (fs_trash_is(dir) && fs_trash_private_name(name)) {
        return EEXIST;
    }
#ifndef FINDER_INSTALL
    if (fs_zip_contains(dir)) {
        return fs_zip_mkdir(dir, name);
    }
#endif
    e = fs_name_taken(dir, name, &taken);
    if (e != 0) {
        return e;
    }
    if (taken) {
        return EEXIST;
    }
    if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
        return -1;
    }
    e = host_of(path, host, (int)sizeof(host));
    if (e != 0) {
        return e;
    }
    e = plat_mkdir(host);
    if (!e) {
        fs_note_change(path);
    }
    return e;
}

int
fs_mkdir_newfolder(const char *dir, char *created, int n)
{
    char name[16], path[FS_PATH_N], host[PLAT_PATH_N];
    int i, e;
    const char *cand;

    for (i = 0; i < 100; i++) {
        if (i == 0) {
            cand = "NEWFOLDR";
        } else if (i < 10) {
            sprintf(name, "NEWFOLD%d", i);
            cand = name;
        } else {
            sprintf(name, "NEWFOL%02d", i);
            cand = name;
        }
        if (fs_join(path, (int)sizeof(path), dir, cand) != 0) {
            return -1;
        }
        e = host_of(path, host, (int)sizeof(host));
        if (e != 0) {
            return e;
        }
        if (!fs_exists(path)) {
            e = plat_mkdir(host);
            if (e != 0) {
                return e;
            }
            fs_note_change(path);
            if (created && n > 0) {
                strncpy(created, cand, (size_t)n - 1);
                created[n - 1] = '\0';
            }
            return 0;
        }
    }
    return EEXIST;
}

int
fs_ensure_desktop(void)
{
    char desk[FS_PATH_N], host[PLAT_PATH_N];
    struct stat st;
    int e;

    if (fs_desktop_path(desk, (int)sizeof(desk)) != 0) {
        return -1;
    }
    e = host_of(desk, host, (int)sizeof(host));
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
    } else if (!S_ISDIR(st.st_mode)) {
        return ENOTDIR;
    }
    return 0;
}

int
fs_duplicate_candidate(const char *dir, const char *name, int index, char *out, int n)
{
    char cand[FS_NAME_N], suffix[16];
    const char *dot;
    int sl, component, path, lfn, length;

    if (dir == NULL || name == NULL || out == NULL || index < 1 || index > 999) {
        return FS_ERR_BADNAME;
    }
    lfn = plat_name_limits(dir, &component, &path);
    dot = strrchr(name, '.');
    sl = dot != NULL && dot != name ? (int)(dot - name) : (int)strlen(name);
    if (lfn) {
        sprintf(suffix, " (%d)", index);
        length = fs_name_max(dir) - (int)strlen(suffix)
                 - (dot != NULL && dot != name ? (int)strlen(dot) : 0);
        if (length < 1) {
            return ENAMETOOLONG;
        }
        if (sl > length) {
            sl = length;
        }
    } else {
        sprintf(suffix, ".%03d", index);
        if (sl > 8) {
            sl = 8;
        }
    }
    memcpy(cand, name, (size_t)sl);
    strcpy(cand + sl, suffix);
    if (lfn && dot != NULL && dot != name) {
        strcat(cand, dot);
    }
    if (!fs_valid_name(dir, cand) || (int)strlen(cand) >= n) {
        return ENAMETOOLONG;
    }
    strcpy(out, cand);
    return 0;
}

int
fs_duplicate_name(const char *dir, const char *name, char *out, int n)
{
    char cand[FS_NAME_N];
    int i, e, taken;

    for (i = 1; i <= 999; i++) {
        e = fs_duplicate_candidate(dir, name, i, cand, sizeof(cand));
        if (e != 0) {
            return e;
        }
        e = fs_name_taken(dir, cand, &taken);
        if (e != 0) {
            return e;
        }
        if (!taken) {
            if (out == NULL || (int)strlen(cand) >= n) {
                return ENAMETOOLONG;
            }
            strcpy(out, cand);
            return 0;
        }
    }
    return EEXIST;
}

/* Name created in the destination. A set dest_names entry replaces the
 * source base name. A slash or colon is rejected so the name stays one entry. */
static int
dest_base(char *const *dest_names, int i, const char *src, char *base, int n)
{
    const char *name;

    name = NULL;
    if (dest_names != NULL && dest_names[i] != NULL && dest_names[i][0] != '\0') {
        name = dest_names[i];
        if (strchr(name, '/') != NULL || strchr(name, '\\') != NULL
            || strchr(name, ':') != NULL) {
            return FS_ERR_BADNAME;
        }
    }
    if (name != NULL) {
        if ((int)strlen(name) >= n) {
            return ENAMETOOLONG;
        }
        strncpy(base, name, (size_t)n - 1);
        base[n - 1] = '\0';
        return 0;
    }
    fs_basename(src, base, n);
    return 0;
}

static int
copy_paths(char *const *srcs, int nsrc, const char *dest_dir, char *const *dest_names,
           int move, FsHooks *hk)
{
    unsigned long bytes, nfiles, ndirs, total, done, nd, nt;
    unsigned long single, *ends;
    char dest[FS_PATH_N], base[FS_PATH_N];
    struct copy_state copy = {0};
    int i, e, samevol, many;
    const char *title;

    if (srcs == NULL || nsrc <= 0 || dest_dir == NULL) {
        return EINVAL;
    }
#ifndef FINDER_INSTALL
    if (fs_zip_op_needed(srcs, nsrc, dest_dir)) {
        return fs_zip_copy(srcs, nsrc, dest_dir, dest_names, move, hk);
    }
#endif
    /* Refuse a destination that is the source before progress opens.
     * Copying a file onto itself would unlink it. */
    if (dest_names != NULL) {
        for (i = 0; i < nsrc; i++) {
            e = dest_base(dest_names, i, srcs[i], base, (int)sizeof(base));
            if (e != 0) {
                return e;
            }
            if (fs_join(dest, (int)sizeof(dest), dest_dir, base) != 0) {
                return -1;
            }
            if (plat_pathcasecmp(srcs[i], dest) == 0) {
                return FS_ERR_SELF;
            }
        }
    }
    if (fs_trash_is(dest_dir)) {
        for (i = 0; i < nsrc; i++) {
            e = dest_base(dest_names, i, srcs[i], base, (int)sizeof(base));
            if (e != 0) {
                return e;
            }
            if (fs_trash_private_name(base)) {
                return EEXIST;
            }
        }
    }
    title = move ? "Move" : "Copy";
    /* A whole-tree rename or deliberate skip covers all of its descendants.
     * Keep the cumulative item count at each source boundary. */
    ends = nsrc == 1 ? &single : calloc(nsrc, sizeof(*ends));
    if (ends == NULL) {
        return ENOMEM;
    }
    e = prescan(srcs, nsrc, dest_dir, 1, hk, title, &bytes, &nfiles, &ndirs, ends);
    if (e != 0) {
        if (ends != &single) {
            free(ends);
        }
        return e;
    }
    nt = nfiles + ndirs;
    total = bytes > 0 ? bytes : nt;
    if (hk && hk->begin) {
        hk->begin(hk->ctx, title, total);
    }
    done = 0;
    nd = 0;
    e = 0;
    many = copy_is_many(srcs, nsrc);
    for (i = 0; i < nsrc; i++) {
        e = dest_base(dest_names, i, srcs[i], base, (int)sizeof(base));
        if (e != 0) {
            break;
        }
        if (fs_join(dest, (int)sizeof(dest), dest_dir, base) != 0) {
            e = -1;
            break;
        }
        if (dest_names != NULL && plat_pathcasecmp(srcs[i], dest) == 0) {
            e = FS_ERR_SELF;
            break;
        }
        if (!fs_valid_name(dest_dir, base)) {
            e = FS_ERR_BADNAME;
            break;
        }
        samevol = (fs_volume_of(srcs[i]) == fs_volume_of(dest_dir));
        if (move && samevol) {
            char hs[PLAT_PATH_N], hd[PLAT_PATH_N];
            int graft;

            /* DOS cannot move a directory into another folder with one
             * rename. The C library then walks that tree with the single
             * FindNext and can remove the source without leaving it at
             * the destination. Read every name and copy it first. */
            graft = 0;
#ifdef __DJGPP__
            {
                char parent[FS_PATH_N];

                if (fs_is_dir(srcs[i])
                    && (fs_parent(srcs[i], parent, (int)sizeof(parent)) != 0
                        || plat_pathcasecmp(parent, dest_dir) != 0)) {
                    graft = 1;
                }
            }
#endif
            if (graft) {
                e = 0;
                if (fs_exists(dest)) {
                    int replace, de;

                    replace = 1;
                    de = take_ow(hk, dest, many, &copy.overwrite, &replace);
                    if (de != 0) {
                        e = de;
                    } else if (!replace) {
                        nd = ends[i];
                    } else if (fs_is_dir(dest)) {
                        e = copy_tree(srcs[i], dest, 1, hk, &done, total, &nd, nt, 0,
                                      many, &copy, 0);
                    } else {
                        e = host_of(dest, hd, (int)sizeof(hd));
                        if (e == 0 && unlink(hd) != 0) {
                            e = errno ? errno : EACCES;
                        }
                        if (e == 0) {
                            e = copy_tree(srcs[i], dest, 1, hk, &done, total, &nd, nt,
                                          0, many, &copy, 0);
                        }
                    }
                } else {
                    e = copy_tree(srcs[i], dest, 1, hk, &done, total, &nd, nt, 0, many,
                                  &copy, 0);
                }
            } else {
                e = host_of(srcs[i], hs, (int)sizeof(hs));
                if (e == 0) {
                    e = host_of(dest, hd, (int)sizeof(hd));
                }
                if (e == 0 && fs_exists(dest)) {
                    int replace, de;
                    replace = 1;
                    de = take_ow(hk, dest, many, &copy.overwrite, &replace);
                    if (de != 0) {
                        e = de;
                    } else if (!replace) {
                        nd = ends[i];
                    } else if (fs_is_dir(dest)) {
                        /* merge via copy_tree then delete src */
                        e = copy_tree(srcs[i], dest, 1, hk, &done, total, &nd, nt, 0,
                                      many, &copy, 0);
                    } else {
#ifndef FINDER_INSTALL
                        e = desc_prepare(srcs[i], dest, 1, hk);
                        if (e) break;
#endif
                        unlink(hd);
                        if (rename(hs, hd) != 0) {
                            e = errno ? errno : EACCES;
                        } else {
#ifndef FINDER_INSTALL
                            fs_zip_retarget(srcs[i], dest);
                            e = desc_move(srcs[i], dest);
#endif
                            nd = ends[i];
                        }
                    }
                } else if (e == 0) {
#ifndef FINDER_INSTALL
                    e = desc_prepare(srcs[i], dest, 1, hk);
                    if (e) break;
#endif
                    if (rename(hs, hd) != 0) {
                        if (errno == EXDEV) {
                            e = copy_tree(srcs[i], dest, 1, hk, &done, total, &nd, nt,
                                          0, many, &copy, 0);
                        } else {
                            e = errno ? errno : EACCES;
                        }
                    } else {
#ifndef FINDER_INSTALL
                        fs_zip_retarget(srcs[i], dest);
                        e = desc_move(srcs[i], dest);
#endif
                        nd = ends[i];
                        upd(hk, srcs[i], dest, done, total, nd, nt);
                    }
                }
            }
        } else {
            e = copy_tree(srcs[i], dest, move, hk, &done, total, &nd, nt, 0, many,
                          &copy, 0);
        }
        if (e == 0 && nd != ends[i]) {
            plat_log("%s incomplete %s: %lu items, expected %lu", title, srcs[i], nd,
                     ends[i]);
            e = FS_ERR_INCOMPLETE;
        }
        /* No to a replace leaves the source. Only a source that left
         * updates the Trash map. */
        if (move && !fs_exists(srcs[i])) {
            fs_trash_note_move(srcs[i], dest);
            if (hk && hk->moved) hk->moved(hk->ctx, srcs[i], dest);
        }
        if (e) break;
    }
    if (ends != &single) {
        free(ends);
    }
    plat_block_free(copy.buf);
    if (hk && hk->end) {
        hk->end(hk->ctx);
    }
    fs_op_bytes(done);
    return e;
}

int
fs_copy(char *const *srcs, int nsrc, const char *dest_dir, int move, FsHooks *hk)
{
    return fs_copy_as(srcs, nsrc, dest_dir, NULL, move, hk);
}

int
fs_copy_as(char *const *srcs, int nsrc, const char *dest_dir, char *const *dest_names,
           int move, FsHooks *hk)
{
    unsigned long started;
    int result, i;
    const char *op;

    op = move ? "move" : "copy";
    for (i = 0; srcs != NULL && i < nsrc; i++) {
        plat_log("%s source %s -> %s%s%s", op, srcs[i],
                 dest_dir != NULL ? dest_dir : "(null)",
                 dest_names != NULL && dest_names[i] != NULL ? "/" : "",
                 dest_names != NULL && dest_names[i] != NULL ? dest_names[i] : "");
    }
    fs_op_bytes(0);
    started = plat_msec();
    result = copy_paths(srcs, nsrc, dest_dir, dest_names, move, hk);
    if (g_changed && srcs && dest_dir) {
        char base[FS_NAME_N], target[FS_PATH_N];

        for (i = 0; i < nsrc; i++) {
            if (move) {
                fs_note_change(srcs[i]);
            }
            if (srcs[i] && dest_base(dest_names, i, srcs[i], base, sizeof(base)) == 0
                && fs_join(target, sizeof(target), dest_dir, base) == 0) {
                fs_note_change(target);
            }
        }
    }
    plat_log_step(started, "%s batch: %d sources, error %d (%s)", op, nsrc, result,
                  result != 0 ? fs_err_text(result) : "ok");
    if (perf_on()) {
        perf_task(PERF_TASK_FILE, plat_msec() - started, fs_op_byte_count(), op);
    }
    return result;
}

static int
rename_impl(const char *src, const char *new_name)
{
    char parent[FS_PATH_N], dest[FS_PATH_N], base[FS_PATH_N];
    char hs[PLAT_PATH_N], hd[PLAT_PATH_N];
    int e, same;

    if (src == NULL || src[0] == '\0' || new_name == NULL || new_name[0] == '\0') {
        return FS_ERR_BADNAME;
    }
    if (strchr(new_name, '/') != NULL || strchr(new_name, '\\') != NULL
        || strchr(new_name, ':') != NULL) {
        return FS_ERR_BADNAME;
    }
    if (src[1] == ':' && (src[2] == '/' || src[2] == '\\') && src[3] == '\0') {
        return EINVAL;
    }
#ifndef FINDER_INSTALL
    if (fs_zip_is_inside(src)) {
        if (fs_parent(src, parent, sizeof(parent)) != 0
            || !fs_valid_name(parent, new_name)) {
            return FS_ERR_BADNAME;
        }
        return fs_zip_rename(src, new_name);
    }
#endif
    if (fs_parent(src, parent, (int)sizeof(parent)) != 0) {
        return FS_ERR_BADNAME;
    }
    if (!fs_valid_name(parent, new_name)) {
        return FS_ERR_BADNAME;
    }
    if (fs_trash_is(parent) && fs_trash_private_name(new_name)) {
        return EEXIST;
    }
    if (fs_join(dest, (int)sizeof(dest), parent, new_name) != 0) {
        return -1;
    }
    fs_basename(src, base, (int)sizeof(base));
    if (strcmp(base, new_name) == 0) {
        return 0;
    }
    e = host_of(src, hs, (int)sizeof(hs));
    if (e != 0) {
        return e;
    }
    e = host_of(dest, hd, (int)sizeof(hd));
    if (e != 0) {
        return e;
    }
    same = (plat_pathcasecmp(src, dest) == 0);
    if (!same && fs_exists(dest)) {
        return EEXIST;
    }
#ifndef FINDER_INSTALL
    e = desc_prepare(src, dest, 1, NULL);
    if (e) return e;
#endif
    if (rename(hs, hd) != 0) {
        return errno ? errno : EACCES;
    }
#ifndef FINDER_INSTALL
    fs_zip_retarget(src, dest);
    e = desc_move(src, dest);
#endif
    fs_trash_note_rename(src, new_name);
    fs_note_change(src);
    fs_note_change(dest);
    return e;
}

static int
fs_delete_impl(char *const *srcs, int nsrc, FsHooks *hk)
{
    unsigned long bytes, nfiles, ndirs, nd, nt;
    int i, e;

    if (srcs == NULL || nsrc <= 0) {
        return EINVAL;
    }
#ifndef FINDER_INSTALL
    if (fs_zip_op_needed(srcs, nsrc, NULL)) {
        return fs_zip_delete(srcs, nsrc, hk);
    }
#endif
    e = prescan(srcs, nsrc, NULL, 0, hk, "Delete", &bytes, &nfiles, &ndirs, NULL);
    if (e != 0) {
        return e;
    }
    fs_op_bytes(bytes);
    nt = nfiles + ndirs;
    if (hk && hk->begin) {
        hk->begin(hk->ctx, "Delete", nt);
    }
    nd = 0;
    e = 0;
    for (i = 0; i < nsrc; i++) {
#ifndef FINDER_INSTALL
        e = desc_prepare(srcs[i], NULL, 1, hk);
        if (e) break;
#endif
        e = del_tree(srcs[i], hk, &nd, nt, 0);
        if (e != 0) {
            break;
        }
        fs_trash_note_delete(srcs[i]);
    }
    if (hk && hk->end) {
        hk->end(hk->ctx);
    }
    return e;
}

int
fs_delete(char *const *srcs, int nsrc, FsHooks *hk)
{
    unsigned long started;
    int result, i;

    for (i = 0; srcs != NULL && i < nsrc; i++) {
        plat_log("delete source %s", srcs[i]);
    }
    fs_op_bytes(0);
    started = plat_msec();
    result = fs_delete_impl(srcs, nsrc, hk);
    for (i = 0; g_changed && srcs && i < nsrc; i++) {
        fs_note_change(srcs[i]);
    }
    plat_log_step(started, "delete batch: %d sources, error %d (%s)", nsrc, result,
                  result != 0 ? fs_err_text(result) : "ok");
    if (perf_on()) {
        perf_task(PERF_TASK_FILE, plat_msec() - started, fs_op_byte_count(), "delete");
    }
    return result;
}

int
fs_mkdir(const char *dir, const char *name)
{
    unsigned long started;
    int e;

    started = plat_msec();
    plat_log("New folder: %s / %s", dir ? dir : "(null)", name ? name : "(null)");
    e = mkdir_impl(dir, name);
    plat_log_step(started, "New folder: error %d (%s)", e, e ? fs_err_text(e) : "ok");
    return e;
}

int
fs_rename(const char *src, const char *name)
{
    unsigned long started;
    int e;

    started = plat_msec();
    plat_log("Rename: %s -> %s", src ? src : "(null)", name ? name : "(null)");
    e = rename_impl(src, name);
    plat_log_step(started, "Rename: error %d (%s)", e, e ? fs_err_text(e) : "ok");
    return e;
}
