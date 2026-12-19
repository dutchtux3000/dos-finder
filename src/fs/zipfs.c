#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fs/fs.h"
#include "fs/listing.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "platform/perf.h"
#include "zip/zipio.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

/* Logical paths stay DOS paths. The first real file whose name ends in
 * .ZIP is the archive. The rest is the entry, with '/'. A directory that
 * is itself named .ZIP is a directory. zip.h stays out of this file. */

#define ZIP_PASS_N 8
#define ZIP_PASS_LEN 16
#define ZIP_SKIP 1006
#define ZIP_DEPTH 32

struct ZipPass {
    int used;
    char path[FS_PATH_N];
    char pass[ZIP_PASS_LEN];
};

struct Arch {
    char logical[FS_PATH_N];
    char inner[FS_PATH_N];
    char host[PLAT_PATH_N];
    char passbuf[ZIP_PASS_LEN];
    const char *pass;
};

struct Hit {
    const char *inner;
    int found;
    int is_dir;
    unsigned long size;
    unsigned dos_date;
    unsigned dos_time;
    char full[1024];
};

struct Strs {
    char **v;
    unsigned char *isdir;
    unsigned long *sz;
    int n;
    int cap;
};

struct Col {
    struct Strs *s;
    const char *prefix;
    int include_exact;
    int err;
};

struct CopyCtl {
    FsHooks *hk;
    unsigned long done;
    unsigned long total;
    unsigned long nd;
    unsigned long nt;
    int policy;
    int many;
    int move;
};

static struct ZipPass g_pass[ZIP_PASS_N];

static int fs_zip_split(const char *logical, char *archive, int an, char *inner,
                        int inn);
static int open_arch(const char *logical, struct Arch *a);
static int map_io(int st);
static int lookup_hit(struct Arch *a, struct Hit *h);
static int same_archive_path(const char *archive, const char *dest_logical);
static int copy_zip_names(char *const *srcs, int nsrc, const char *dest_dir,
                          char *const *dest_names, int move, FsHooks *hk, int *handled);

static int
ncasecmp(const char *a, const char *b, size_t n)
{
    size_t i;
    int ca, cb;

    for (i = 0; i < n; i++) {
        ca = tolower((unsigned char)a[i]);
        cb = tolower((unsigned char)b[i]);
        if (ca != cb) {
            return ca - cb;
        }
        if (a[i] == '\0') {
            return 0;
        }
    }
    return 0;
}

/* Full components must match: a cut display label is never a path alias. */
static int
comp_eq(const char *a, const char *b)
{
    size_t n;

    n = strlen(a);
    return n == strlen(b) && ncasecmp(a, b, n) == 0;
}

static int
take_comp(const char *path, char *comp, int n, const char **rest)
{
    int i, o;

    i = 0;
    o = 0;
    while (path[i] != '\0' && path[i] != '/') {
        if (o < n - 1) {
            comp[o++] = path[i];
        }
        i++;
    }
    comp[o] = '\0';
    if (path[i] == '/') {
        *rest = path + i + 1;
    } else {
        *rest = path + i;
    }
    return comp[0] != '\0';
}

/* 1 when every component of prefix matches the start of name.
 * *rest is the unmatched tail of name. */
static int
match_prefix(const char *name, const char *prefix, const char **rest)
{
    char ca[256], cb[256];
    const char *na, *nb, *ra, *rb;

    if (rest != NULL) {
        *rest = name != NULL ? name : "";
    }
    if (name == NULL) {
        return 0;
    }
    if (prefix == NULL || prefix[0] == '\0') {
        return 1;
    }
    na = name;
    nb = prefix;
    while (nb[0] != '\0') {
        if (!take_comp(nb, cb, (int)sizeof(cb), &rb)) {
            break;
        }
        if (!take_comp(na, ca, (int)sizeof(ca), &ra)) {
            return 0;
        }
        if (!comp_eq(ca, cb)) {
            return 0;
        }
        na = ra;
        nb = rb;
    }
    if (rest != NULL) {
        *rest = na;
    }
    return 1;
}

static int
same_entry(const char *a, const char *b)
{
    const char *ra, *rb;

    if (!match_prefix(a, b, &ra) || ra[0] != '\0') {
        return 0;
    }
    if (!match_prefix(b, a, &rb) || rb[0] != '\0') {
        return 0;
    }
    return 1;
}

static int
entry_under(const char *prefix, const char *path)
{
    const char *rest;

    if (prefix == NULL || prefix[0] == '\0') {
        return 0;
    }
    if (!match_prefix(path, prefix, &rest)) {
        return 0;
    }
    return rest[0] != '\0';
}

static int
ends_zip(const char *name, int nlen)
{
    if (nlen < 4) {
        return 0;
    }
    return ncasecmp(name + nlen - 4, ".zip", 4) == 0;
}

static int
real_kind(const char *logical)
{
    char host[PLAT_PATH_N];
    struct stat st;

    if (logical == NULL || logical[0] == '\0') {
        return 0;
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    if (stat(host, &st) != 0) {
        return 0;
    }
    if (S_ISDIR(st.st_mode)) {
        return 2;
    }
    if (S_ISREG(st.st_mode)) {
        return 1;
    }
    return 0;
}

static int
append_comp(char *path, int n, const char *comp, int clen)
{
    int lp;

    lp = (int)strlen(path);
    if (lp > 0 && path[lp - 1] != '/') {
        if (lp + 1 >= n) {
            return -1;
        }
        path[lp++] = '/';
        path[lp] = '\0';
    }
    if (lp + clen + 1 > n) {
        return -1;
    }
    memcpy(path + lp, comp, (size_t)clen);
    path[lp + clen] = '\0';
    return 0;
}

static int
fs_zip_split(const char *logical, char *archive, int an, char *inner, int inn)
{
    char cur[FS_PATH_N];
    const char *p, *start;
    int i, k, clen, o;

    if (archive != NULL && an > 0) {
        archive[0] = '\0';
    }
    if (inner != NULL && inn > 0) {
        inner[0] = '\0';
    }
    if (logical == NULL || logical[0] == '\0' || archive == NULL || an < 4
        || inner == NULL || inn < 2) {
        return 0;
    }
    /* The path itself is a real directory, including one named FOO.ZIP. */
    if (real_kind(logical) == 2) {
        return 0;
    }
    i = 0;
    if (((logical[0] >= 'A' && logical[0] <= 'Z')
         || (logical[0] >= 'a' && logical[0] <= 'z'))
        && logical[1] == ':') {
        i = 2;
        if (logical[2] == '/' || logical[2] == '\\') {
            i = 3;
        }
    }
    if (i >= (int)sizeof(cur)) {
        return 0;
    }
    memcpy(cur, logical, (size_t)i);
    cur[i] = '\0';
    p = logical + i;
    while (p[0] != '\0') {
        start = p;
        while (p[0] != '\0' && p[0] != '/' && p[0] != '\\') {
            p++;
        }
        clen = (int)(p - start);
        if (clen == 0) {
            p++;
            continue;
        }
        if (append_comp(cur, (int)sizeof(cur), start, clen) != 0) {
            return 0;
        }
        k = real_kind(cur);
        if (k == 2) {
            if (p[0] == '/' || p[0] == '\\') {
                p++;
            }
            continue;
        }
        if (k != 1 || !ends_zip(start, clen)) {
            return 0;
        }
        if ((int)strlen(cur) >= an) {
            return 0;
        }
        strcpy(archive, cur);
        if (p[0] == '/' || p[0] == '\\') {
            p++;
        }
        o = 0;
        while (p[0] != '\0' && o < inn - 1) {
            inner[o++] = (p[0] == '\\') ? '/' : p[0];
            p++;
        }
        if (p[0] != '\0') {
            return 0;
        }
        while (o > 0 && inner[o - 1] == '/') {
            o--;
        }
        inner[o] = '\0';
        return 1;
    }
    return 0;
}

int
fs_zip_is_file(const char *logical)
{
    char arch[FS_PATH_N], inner[FS_PATH_N];

    if (!fs_zip_split(logical, arch, (int)sizeof(arch), inner, (int)sizeof(inner))) {
        return 0;
    }
    return inner[0] == '\0';
}

int
fs_zip_is_inside(const char *logical)
{
    char arch[FS_PATH_N], inner[FS_PATH_N];

    if (!fs_zip_split(logical, arch, (int)sizeof(arch), inner, (int)sizeof(inner))) {
        return 0;
    }
    return inner[0] != '\0';
}

int
fs_zip_archive(const char *logical, char *archive, int n)
{
    char inner[FS_PATH_N];

    if (archive == NULL || n < 2) {
        return 0;
    }
    archive[0] = '\0';
    return fs_zip_split(logical, archive, n, inner, (int)sizeof(inner));
}

int
fs_zip_contains(const char *logical)
{
    char arch[FS_PATH_N], inner[FS_PATH_N];

    return fs_zip_split(logical, arch, (int)sizeof(arch), inner, (int)sizeof(inner));
}

int
fs_zip_drag_leaves(char *const *srcs, int nsrc, const char *dest)
{
    char src_arch[FS_PATH_N], src_inner[FS_PATH_N];
    char dest_arch[FS_PATH_N], dest_inner[FS_PATH_N];
    int i, dest_zip;

    if (srcs == NULL || nsrc <= 0 || dest == NULL || dest[0] == '\0') {
        return 0;
    }
    dest_zip = fs_zip_split(dest, dest_arch, (int)sizeof(dest_arch), dest_inner,
                            (int)sizeof(dest_inner));
    for (i = 0; i < nsrc; i++) {
        if (srcs[i] == NULL) {
            continue;
        }
        if (!fs_zip_split(srcs[i], src_arch, (int)sizeof(src_arch), src_inner,
                          (int)sizeof(src_inner))) {
            continue;
        }
        /* The archive file is a normal file. Only an entry can leave. */
        if (src_inner[0] == '\0') {
            continue;
        }
        if (!dest_zip || plat_pathcasecmp(src_arch, dest_arch) != 0) {
            return 1;
        }
    }
    return 0;
}

static int
map_io(int st)
{
    if (st == ZIPIO_OK || st == 0) {
        return 0;
    }
    if (st >= 1000) {
        return st;
    }
    switch (st) {
    case ZIPIO_NOTZIP:
        return FS_ERR_NOTZIP;
    case ZIPIO_AES:
        return FS_ERR_ZIPAES;
    case ZIPIO_PASSWORD:
        return FS_ERR_ZIPPASS;
    case ZIPIO_SEEK:
        return FS_ERR_ZIPSEEK;
    case ZIPIO_IO:
        return EIO;
    case ZIPIO_NOMEM:
        return ENOMEM;
    case ZIPIO_TOOBIG:
        return EFBIG;
    case ZIPIO_BADNAME:
        return FS_ERR_BADNAME;
    case ZIPIO_NOSPACE:
        return ENOSPC;
    case ZIPIO_NOTFOUND:
        return ENOENT;
    case ZIPIO_METHOD:
        return FS_ERR_ZIPMETHOD;
    case ZIPIO_CANCEL:
        return FS_ERR_CANCEL;
    default:
        return EIO;
    }
}

static int
pass_find(const char *arch, int create)
{
    int i, free_i;

    free_i = -1;
    for (i = 0; i < ZIP_PASS_N; i++) {
        if (g_pass[i].used && plat_pathcasecmp(g_pass[i].path, arch) == 0) {
            return i;
        }
        if (!g_pass[i].used && free_i < 0) {
            free_i = i;
        }
    }
    if (!create) {
        return -1;
    }
    if (free_i < 0) {
        free_i = 0;
    }
    memset(&g_pass[free_i], 0, sizeof(g_pass[free_i]));
    g_pass[free_i].used = 1;
    strncpy(g_pass[free_i].path, arch, FS_PATH_N - 1);
    return free_i;
}

static int
arch_of(const char *logical, char *arch, int n)
{
    char inner[FS_PATH_N];

    if (!fs_zip_split(logical, arch, n, inner, (int)sizeof(inner))) {
        return 0;
    }
    return 1;
}

void
fs_zip_set_password(const char *logical, const char *password)
{
    char arch[FS_PATH_N];
    int slot;

    if (!arch_of(logical, arch, (int)sizeof(arch))) {
        return;
    }
    slot = pass_find(arch, 1);
    strncpy(g_pass[slot].pass, password != NULL ? password : "", ZIP_PASS_LEN - 1);
    g_pass[slot].pass[ZIP_PASS_LEN - 1] = '\0';
}

int
fs_zip_have_password(const char *logical)
{
    char arch[FS_PATH_N];

    if (!arch_of(logical, arch, (int)sizeof(arch))) {
        return 0;
    }
    return pass_find(arch, 0) >= 0;
}

void
fs_zip_retarget(const char *oldp, const char *newp)
{
    int i, lo, ln;
    char tmp[FS_PATH_N], rest[FS_PATH_N];

    if (oldp == NULL || newp == NULL || oldp[0] == '\0') {
        return;
    }
    lo = (int)strlen(oldp);
    ln = (int)strlen(newp);
    for (i = 0; i < ZIP_PASS_N; i++) {
        if (!g_pass[i].used) {
            continue;
        }
        if (plat_pathcasecmp(g_pass[i].path, oldp) == 0) {
            strncpy(g_pass[i].path, newp, FS_PATH_N - 1);
            g_pass[i].path[FS_PATH_N - 1] = '\0';
            continue;
        }
        if ((int)strlen(g_pass[i].path) <= lo) {
            continue;
        }
        memcpy(tmp, g_pass[i].path, (size_t)lo);
        tmp[lo] = '\0';
        if (plat_pathcasecmp(tmp, oldp) != 0) {
            continue;
        }
        if (g_pass[i].path[lo] != '/' && g_pass[i].path[lo] != '\\') {
            continue;
        }
        strncpy(rest, g_pass[i].path + lo, FS_PATH_N - 1);
        rest[FS_PATH_N - 1] = '\0';
        if (ln + (int)strlen(rest) >= FS_PATH_N) {
            continue;
        }
        strcpy(g_pass[i].path, newp);
        strcat(g_pass[i].path, rest);
    }
}

int
fs_zip_probe(const char *logical, int *encrypted)
{
    char arch[FS_PATH_N], inner[FS_PATH_N], host[PLAT_PATH_N];
    int enc, st;

    if (encrypted != NULL) {
        *encrypted = 0;
    }
    if (!fs_zip_split(logical, arch, (int)sizeof(arch), inner, (int)sizeof(inner))) {
        return FS_ERR_NOTZIP;
    }
    if (plat_host_path(arch, host, (int)sizeof(host)) != 0) {
        return FS_ERR_SANDBOX;
    }
    enc = 0;
    st = zipio_probe(host, &enc);
    if (st == ZIPIO_OK && encrypted != NULL) {
        *encrypted = enc;
    }
    return map_io(st);
}

int
fs_zip_password_ok(const char *logical, const char *password)
{
    char arch[FS_PATH_N], inner[FS_PATH_N], host[PLAT_PATH_N];

    if (!fs_zip_split(logical, arch, (int)sizeof(arch), inner, (int)sizeof(inner))) {
        return 0;
    }
    if (plat_host_path(arch, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    return zipio_password_ok(host, password);
}

static int
open_arch_impl(const char *logical, struct Arch *a)
{
    int slot, enc, st;

    memset(a, 0, sizeof(*a));
    if (!fs_zip_split(logical, a->logical, (int)sizeof(a->logical), a->inner,
                      (int)sizeof(a->inner))) {
        return FS_ERR_NOTZIP;
    }
    if (plat_host_path(a->logical, a->host, (int)sizeof(a->host)) != 0) {
        return FS_ERR_SANDBOX;
    }
    slot = pass_find(a->logical, 0);
    if (slot < 0) {
        enc = 0;
        st = zipio_probe(a->host, &enc);
        if (st != ZIPIO_OK) {
            return map_io(st);
        }
        if (enc) {
            return FS_ERR_ZIPPASS;
        }
        fs_zip_set_password(a->logical, "");
        a->pass = NULL;
        return 0;
    }
    if (g_pass[slot].pass[0] == '\0') {
        a->pass = NULL;
        return 0;
    }
    strncpy(a->passbuf, g_pass[slot].pass, ZIP_PASS_LEN - 1);
    a->pass = a->passbuf;
    return 0;
}

static int
open_arch(const char *logical, struct Arch *a)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = open_arch_impl(logical, a);
    plat_log_step(started, "zip open %s: result %d",
                  logical != NULL ? logical : "(null)", result);
    return result;
}

int
fs_zip_title(const char *logical, char *out, int n)
{
    char arch[FS_PATH_N], inner[FS_PATH_N], base[FS_PATH_N];
    int i, o, nb, ni;

    if (out == NULL || n < 2) {
        return -1;
    }
    out[0] = '\0';
    if (!fs_zip_split(logical, arch, (int)sizeof(arch), inner, (int)sizeof(inner))) {
        return -1;
    }
    fs_basename(arch, base, (int)sizeof(base));
    nb = (int)strlen(base);
    ni = (int)strlen(inner);
    o = 0;
    for (i = 0; i < nb && o < n - 1; i++) {
        out[o++] = base[i];
    }
    if (inner[0] != '\0') {
        if (o < n - 1) {
            out[o++] = '/';
        }
        for (i = 0; i < ni && o < n - 1; i++) {
            out[o++] = inner[i];
        }
    }
    out[o] = '\0';
    return 0;
}

int
fs_zip_writable(const char *logical)
{
    char arch[FS_PATH_N], inner[FS_PATH_N], host[PLAT_PATH_N];

    if (!fs_zip_split(logical, arch, (int)sizeof(arch), inner, (int)sizeof(inner))) {
        return 0;
    }
    if (plat_host_path(arch, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    return access(host, W_OK) == 0;
}

static int
hit_cb(void *ctx, const char *name, int is_dir, int is_link, unsigned long size,
       unsigned dos_date, unsigned dos_time)
{
    struct Hit *h;
    const char *rest;

    (void)is_link;
    h = (struct Hit *)ctx;
    if (!match_prefix(name, h->inner, &rest)) {
        return 0;
    }
    if (rest[0] == '\0') {
        h->found = 1;
        if (is_dir) {
            h->is_dir = 1;
            h->size = 0;
            h->dos_date = dos_date;
            h->dos_time = dos_time;
        } else if (!h->is_dir) {
            h->size = size;
            h->dos_date = dos_date;
            h->dos_time = dos_time;
            strncpy(h->full, name, sizeof(h->full) - 1);
            h->full[sizeof(h->full) - 1] = '\0';
        }
        return 0;
    }
    /* A child implies this folder. It does not supply the folder's date. */
    h->found = 1;
    if (!h->is_dir) {
        h->dos_date = 0;
        h->dos_time = 0;
    }
    h->is_dir = 1;
    h->size = 0;
    return 0;
}

static int
lookup_hit(struct Arch *a, struct Hit *h)
{
    int st;

    memset(h, 0, sizeof(*h));
    h->inner = a->inner;
    st = zipio_each(a->host, a->pass, hit_cb, h);
    if (st != ZIPIO_OK) {
        return map_io(st);
    }
    return 0;
}

int
fs_zip_stat(const char *logical, int *is_dir, unsigned long *size, unsigned long *mtime)
{
    struct Arch a;
    struct Hit hit;
    int e;

    if (is_dir != NULL) {
        *is_dir = 0;
    }
    if (size != NULL) {
        *size = 0;
    }
    if (mtime != NULL) {
        *mtime = 0;
    }
    e = open_arch(logical, &a);
    if (e != 0) {
        return e;
    }
    if (a.inner[0] == '\0') {
        return ENOENT;
    }
    e = lookup_hit(&a, &hit);
    if (e != 0) {
        return e;
    }
    if (!hit.found) {
        return ENOENT;
    }
    if (is_dir != NULL) {
        *is_dir = hit.is_dir;
    }
    if (size != NULL) {
        *size = hit.size;
    }
    if (mtime != NULL) {
        *mtime = fs_fat_mtime(hit.dos_date, hit.dos_time);
    }
    return 0;
}

static int
read_zip(const char *logical, void **out, void *buffer, unsigned long capacity,
         unsigned long *len)
{
    struct Arch a;
    struct Hit hit;
    int e, st;

    if (out == NULL && buffer == NULL) {
        return EINVAL;
    }
    if (out != NULL) {
        *out = NULL;
    }
    if (len != NULL) {
        *len = 0;
    }
    e = open_arch(logical, &a);
    if (e != 0) {
        return e;
    }
    e = lookup_hit(&a, &hit);
    if (e != 0) {
        return e;
    }
    if (!hit.found) {
        return ENOENT;
    }
    if (hit.is_dir) {
        return EISDIR;
    }
    if (hit.full[0] == '\0') {
        strncpy(hit.full, a.inner, sizeof(hit.full) - 1);
    }
    if (out != NULL) {
        st = zipio_read(a.host, a.pass, hit.full, out, len);
    } else {
        st = zipio_read_into(a.host, a.pass, hit.full, buffer, capacity, len);
    }
    return map_io(st);
}

int
fs_zip_read(const char *logical, void **out, unsigned long *len)
{
    return read_zip(logical, out, NULL, 0, len);
}

int
fs_zip_read_into(const char *logical, void *buffer, unsigned long capacity,
                 unsigned long *len)
{
    return read_zip(logical, NULL, buffer, capacity, len);
}

int
fs_zip_write(const char *logical, const void *data, unsigned long len)
{
    struct Arch a;
    struct Hit hit;
    const char *entry;
    int e, st;

    if (!fs_zip_writable(logical)) {
        return EACCES;
    }
    e = open_arch(logical, &a);
    if (e != 0) {
        return e;
    }
    if (a.inner[0] == '\0') {
        return EISDIR;
    }
    e = lookup_hit(&a, &hit);
    if (e != 0) {
        return e;
    }
    if (hit.found && hit.is_dir) {
        return EISDIR;
    }
    entry = (hit.found && hit.full[0] != '\0') ? hit.full : a.inner;
    st = zipio_write(a.host, a.pass, entry, data, len);
    return map_io(st);
}

static int make_temp_in(const char *dir, char *logical, int n, char *host, int hn,
                        const char *ext);

static int
copy_host_file(const char *src, const char *dst)
{
    FILE *in, *out;
    char buf[4096];
    size_t n;
    int err;

    in = fopen(src, "rb");
    if (in == NULL) {
        return errno ? errno : EIO;
    }
    out = fopen(dst, "wb");
    if (out == NULL) {
        err = errno ? errno : EIO;
        fclose(in);
        return err;
    }
    err = 0;
    for (;;) {
        n = fread(buf, 1, sizeof(buf), in);
        if (n == 0) {
            break;
        }
        if (fwrite(buf, 1, n, out) != n) {
            err = EIO;
            break;
        }
    }
    if (err == 0 && ferror(in)) {
        err = EIO;
    }
    if (fclose(out) != 0 && err == 0) {
        err = errno ? errno : EIO;
    }
    fclose(in);
    if (err != 0) {
        unlink(dst);
    }
    return err;
}

static int
archive_dir(const char *archive, char *dir, int n)
{
    const char *slash;
    int len;

    slash = strrchr(archive, '/');
    if (slash == NULL) {
        return -1;
    }
    len = (int)(slash - archive);
    if (len < 2) {
        if (n < 4) {
            return -1;
        }
        dir[0] = archive[0];
        dir[1] = ':';
        dir[2] = '/';
        dir[3] = '\0';
        return 0;
    }
    if (len >= n) {
        return -1;
    }
    memcpy(dir, archive, (size_t)len);
    dir[len] = '\0';
    return 0;
}

int
fs_zip_stage_member(const char *logical, const char *data_host, char *stage_logical,
                    int stage_n)
{
    struct Arch a;
    struct Hit hit;
    char dir[FS_PATH_N], stage_host[PLAT_PATH_N];
    const char *entry;
    unsigned long started;
    int e, st;

    if (stage_logical != NULL && stage_n > 0) {
        stage_logical[0] = '\0';
    }
    if (logical == NULL || data_host == NULL || data_host[0] == '\0'
        || stage_logical == NULL || stage_n < 2) {
        return EINVAL;
    }
    if (!fs_zip_writable(logical)) {
        return EACCES;
    }
    started = plat_msec();
    e = open_arch(logical, &a);
    if (e != 0) {
        plat_log_step(started, "zip stage member %s: error %d", logical, e);
        return e;
    }
    if (a.inner[0] == '\0') {
        plat_log_step(started, "zip stage member %s: error %d", logical, EISDIR);
        return EISDIR;
    }
    e = lookup_hit(&a, &hit);
    if (e != 0) {
        plat_log_step(started, "zip stage member %s: error %d", logical, e);
        return e;
    }
    if (hit.found && hit.is_dir) {
        plat_log_step(started, "zip stage member %s: error %d", logical, EISDIR);
        return EISDIR;
    }
    entry = (hit.found && hit.full[0] != '\0') ? hit.full : a.inner;
    if (archive_dir(a.logical, dir, (int)sizeof(dir)) != 0) {
        plat_log_step(started, "zip stage member %s: error %d", logical, EINVAL);
        return EINVAL;
    }
    e = make_temp_in(dir, stage_logical, stage_n, stage_host, (int)sizeof(stage_host),
                     ".ZIP");
    if (e != 0) {
        plat_log_step(started, "zip stage member %s: error %d", logical, e);
        return e < 0 ? FS_ERR_BADNAME : e;
    }
    e = copy_host_file(a.host, stage_host);
    if (e != 0) {
        stage_logical[0] = '\0';
        plat_log_step(started, "zip stage member %s: error %d", logical, e);
        return e;
    }
    st = zipio_write_file(stage_host, a.pass, entry, data_host);
    if (st != ZIPIO_OK) {
        unlink(stage_host);
        stage_logical[0] = '\0';
        e = map_io(st);
        plat_log_step(started, "zip stage member %s: error %d", logical, e);
        return e;
    }
    plat_log_step(started, "zip stage member %s: error 0", logical);
    return 0;
}

static void
put_ent(FolderEntry *e, const ZipioEnt *z)
{
    memset(e, 0, sizeof(*e));
    strncpy(e->label, z->name, sizeof(e->label) - 1);
    e->label[sizeof(e->label) - 1] = '\0';
    e->attr = FS_ATTR_ZIP_MEMBER;
    if (z->is_dir) {
        e->attr = (unsigned)(e->attr | FS_ATTR_DIR);
    } else {
        e->size = z->size;
    }
    e->mtime = fs_fat_mtime(z->dos_date, z->dos_time);
}

int
fs_zip_list(const char *logical, FolderEntry *ents, int max, int *out_n)
{
    struct Arch a;
    ZipioEnt *zents;
    int e, st, n, trunc, i, c;

    if (out_n != NULL) {
        *out_n = 0;
    }
    e = open_arch(logical, &a);
    if (e != 0) {
        return e;
    }
    zents = NULL;
    if (ents != NULL && max > 0) {
        zents = (ZipioEnt *)plat_block_alloc((unsigned long)max * sizeof(ZipioEnt));
        if (zents == NULL) {
            return ENOMEM;
        }
    }
    n = 0;
    trunc = 0;
    st = zipio_list(a.host, a.pass, a.inner, zents, max, &n, &trunc);
    if (st != ZIPIO_OK) {
        plat_block_free(zents);
        return map_io(st);
    }
    c = n;
    if (ents != NULL && zents != NULL) {
        if (c > max) {
            c = max;
        }
        for (i = 0; i < c; i++) {
            put_ent(&ents[i], &zents[i]);
        }
    }
    plat_block_free(zents);
    if (out_n != NULL) {
        *out_n = c;
    }
    return trunc ? FS_ERR_TOOMANY : 0;
}

struct CompactList {
    FolderListing *listing;
    const char *prefix;
    int error;
};

static int
compact_list_cb(void *ctx, const char *name, int is_dir, int is_link,
                unsigned long size, unsigned dos_date, unsigned dos_time)
{
    struct CompactList *build;
    FolderListing *listing;
    FolderRecord *record;
    FolderEntry row;
    const char *rest, *tail;
    int i, own, err;

    (void)is_link;
    build = (struct CompactList *)ctx;
    listing = build->listing;
    if (!match_prefix(name, build->prefix, &rest) || rest[0] == '\0') {
        return 0;
    }
    memset(&row, 0, sizeof(row));
    if (!take_comp(rest, row.label, (int)sizeof(row.label), &tail)) {
        return 0;
    }
    own = strchr(rest, '/') == NULL;
    if (!own) {
        dos_date = dos_time = 0;
        is_dir = 1;
    }
    for (i = 0; i < listing->n; i++) {
        record = &listing->ents[i];
        if (!comp_eq(record->label, row.label)) {
            continue;
        }
        /* Match fixed-span ZIP listing: explicit directory stamps win over
         * implied parents, and a directory wins over a file of the same name. */
        if (own && is_dir) {
            record->mtime = fs_fat_mtime(dos_date, dos_time);
        } else if (is_dir && !(record->attr & FS_ATTR_DIR)) {
            record->mtime = 0;
        }
        if (is_dir) {
            record->attr |= FS_ATTR_DIR;
            record->size = 0;
        }
        return 0;
    }
    if (listing->n >= FS_MAX_ENTRIES) {
        listing->truncated = 1;
        return 0;
    }
    row.attr = FS_ATTR_ZIP_MEMBER | (is_dir ? FS_ATTR_DIR : 0);
    row.size = is_dir ? 0 : size;
    row.mtime = fs_fat_mtime(dos_date, dos_time);
    err = fs_listing_append(listing, &row);
    if (err != 0) {
        build->error = err;
        return ZIPIO_NOMEM;
    }
    return 0;
}

int
fs_zip_read_listing(const char *logical, FolderListing *listing)
{
    struct Arch archive;
    struct CompactList build;
    int err;

    err = open_arch(logical, &archive);
    if (err != 0) {
        return err;
    }
    memset(&build, 0, sizeof(build));
    build.listing = listing;
    build.prefix = archive.inner;
    err = zipio_each(archive.host, archive.pass, compact_list_cb, &build);
    if (build.error != 0) {
        return build.error;
    }
    if (err != ZIPIO_OK) {
        return map_io(err);
    }
    return listing->truncated ? FS_ERR_TOOMANY : 0;
}

static void
strs_init(struct Strs *s)
{
    s->v = NULL;
    s->isdir = NULL;
    s->sz = NULL;
    s->n = 0;
    s->cap = 0;
}

static void
strs_free(struct Strs *s)
{
    int i;

    if (s->v != NULL) {
        for (i = 0; i < s->n; i++) {
            free(s->v[i]);
        }
        free(s->v);
    }
    free(s->isdir);
    free(s->sz);
    strs_init(s);
}

static int
strs_add(struct Strs *s, const char *name, int is_dir, unsigned long sz)
{
    char **nv;
    unsigned char *nd;
    unsigned long *ns;
    char *copy;
    int cap;

    if (s->n >= s->cap) {
        cap = s->cap == 0 ? 16 : s->cap * 2;
        nv = (char **)malloc((size_t)cap * sizeof(char *));
        nd = (unsigned char *)malloc((size_t)cap);
        ns = (unsigned long *)malloc((size_t)cap * sizeof(unsigned long));
        if (nv == NULL || nd == NULL || ns == NULL) {
            free(nv);
            free(nd);
            free(ns);
            return ENOMEM;
        }
        if (s->n > 0) {
            memcpy(nv, s->v, (size_t)s->n * sizeof(char *));
            memcpy(nd, s->isdir, (size_t)s->n);
            memcpy(ns, s->sz, (size_t)s->n * sizeof(unsigned long));
        }
        free(s->v);
        free(s->isdir);
        free(s->sz);
        s->v = nv;
        s->isdir = nd;
        s->sz = ns;
        s->cap = cap;
    }
    copy = (char *)malloc(strlen(name) + 1);
    if (copy == NULL) {
        return ENOMEM;
    }
    strcpy(copy, name);
    s->v[s->n] = copy;
    s->isdir[s->n] = is_dir ? 1 : 0;
    s->sz[s->n] = sz;
    s->n++;
    return 0;
}

static int
collect_cb(void *ctx, const char *name, int is_dir, int is_link, unsigned long size,
           unsigned dos_date, unsigned dos_time)
{
    struct Col *c;
    const char *rest;

    (void)is_link;
    (void)dos_date;
    (void)dos_time;
    c = (struct Col *)ctx;
    if (!match_prefix(name, c->prefix, &rest)) {
        return 0;
    }
    if (rest[0] == '\0' && !c->include_exact) {
        return 0;
    }
    if (strs_add(c->s, name, is_dir, size) != 0) {
        c->err = ENOMEM;
        return ZIPIO_NOMEM;
    }
    return 0;
}

static int
collect_under(struct Arch *a, int include_exact, struct Strs *out)
{
    struct Col col;
    int st;

    strs_init(out);
    col.s = out;
    col.prefix = a->inner;
    col.include_exact = include_exact;
    col.err = 0;
    st = zipio_each(a->host, a->pass, collect_cb, &col);
    if (col.err != 0 || st == ZIPIO_NOMEM) {
        strs_free(out);
        return ENOMEM;
    }
    if (st != ZIPIO_OK) {
        strs_free(out);
        return map_io(st);
    }
    return 0;
}

static int
join2(char *out, int n, const char *a, const char *b)
{
    int la, lb;

    if (a == NULL || a[0] == '\0') {
        if (b == NULL) {
            return -1;
        }
        if ((int)strlen(b) + 1 > n) {
            return -1;
        }
        strcpy(out, b);
        return 0;
    }
    if (b == NULL || b[0] == '\0') {
        if ((int)strlen(a) + 1 > n) {
            return -1;
        }
        strcpy(out, a);
        return 0;
    }
    la = (int)strlen(a);
    lb = (int)strlen(b);
    if (la + 1 + lb + 1 > n) {
        return -1;
    }
    memcpy(out, a, (size_t)la);
    out[la] = '/';
    memcpy(out + la + 1, b, (size_t)lb + 1);
    return 0;
}

static int
as_dir(char *out, int n, const char *name)
{
    int l;

    l = (int)strlen(name);
    if (l + 2 > n) {
        return -1;
    }
    memcpy(out, name, (size_t)l);
    if (l == 0 || name[l - 1] != '/') {
        out[l++] = '/';
    }
    out[l] = '\0';
    return 0;
}

static int
host_children(const char *logical, struct Strs *out)
{
    char host[PLAT_PATH_N];
    DIR *dp;
    struct dirent *de;
    int e;

    strs_init(out);
    e = plat_host_path(logical, host, (int)sizeof(host));
    if (e != 0) {
        return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
    }
    dp = opendir(host);
    if (dp == NULL) {
        return errno ? errno : ENOENT;
    }
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.'
            && (de->d_name[1] == '\0'
                || (de->d_name[1] == '.' && de->d_name[2] == '\0'))) {
            continue;
        }
        if (strs_add(out, de->d_name, 0, 0) != 0) {
            closedir(dp);
            strs_free(out);
            return ENOMEM;
        }
    }
    closedir(dp);
    return 0;
}

static int
mkdir_chain(const char *logical)
{
    char build[FS_PATH_N], comp[256], host[PLAT_PATH_N];
    const char *p, *rest;
    int e;

    if (logical == NULL || logical[0] == '\0') {
        return EINVAL;
    }
    build[0] = '\0';
    p = logical;
    if (((logical[0] >= 'A' && logical[0] <= 'Z')
         || (logical[0] >= 'a' && logical[0] <= 'z'))
        && logical[1] == ':') {
        build[0] = logical[0];
        build[1] = ':';
        build[2] = '/';
        build[3] = '\0';
        p = logical + 2;
        if (p[0] == '/' || p[0] == '\\') {
            p++;
        }
    }
    while (p[0] != '\0') {
        if (!take_comp(p, comp, (int)sizeof(comp), &rest)) {
            break;
        }
        if (!fs_valid_name(build, comp)) {
            return FS_ERR_BADNAME;
        }
        if (append_comp(build, (int)sizeof(build), comp, (int)strlen(comp)) != 0) {
            return ENAMETOOLONG;
        }
        if (!fs_is_dir(build)) {
            if (fs_exists(build)) {
                return ENOTDIR;
            }
            e = plat_host_path(build, host, (int)sizeof(host));
            if (e != 0) {
                return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
            }
            e = plat_mkdir(host);
            if (e != 0 && !fs_is_dir(build)) {
                return e;
            }
        }
        p = rest;
    }
    return 0;
}

static int
ensure_dest_dir(const char *logical)
{
    struct Arch a;
    char dname[1024];
    int e, st;

    if (!fs_zip_contains(logical)) {
        return mkdir_chain(logical);
    }
    e = open_arch(logical, &a);
    if (e != 0) {
        return e;
    }
    if (a.inner[0] == '\0') {
        return 0;
    }
    if (as_dir(dname, (int)sizeof(dname), a.inner) != 0) {
        return FS_ERR_BADNAME;
    }
    st = zipio_write(a.host, a.pass, dname, "", 0);
    return map_io(st);
}

/* Last component's extension, including the dot. .JPEG becomes .JPG,
 * .TIFF becomes .TIF, and .MIDI becomes .MID: a four-character
 * extension is not an 8.3 name. The picture loader and the player
 * treat the short form as the same format. No usable extension
 * leaves ext empty. */
void
fs_temp_extension(const char *name, char *ext, int n)
{
    const char *base, *slash, *dot;

    if (ext == NULL || n < 2) {
        return;
    }
    ext[0] = '\0';
    if (name == NULL || name[0] == '\0') {
        return;
    }
    base = name;
    slash = strrchr(name, '/');
    if (slash != NULL && slash[1] != '\0') {
        base = slash + 1;
    }
    dot = strrchr(base, '.');
    if (dot == NULL || dot == base || dot[1] == '\0') {
        return;
    }
    if (plat_pathcasecmp(dot, ".JPEG") == 0) {
        if (n < 5) {
            return;
        }
        memcpy(ext, ".JPG", 5);
        return;
    }
    if (plat_pathcasecmp(dot, ".TIFF") == 0) {
        if (n < 5) {
            return;
        }
        memcpy(ext, ".TIF", 5);
        return;
    }
    if (plat_pathcasecmp(dot, ".MIDI") == 0) {
        if (n < 5) {
            return;
        }
        memcpy(ext, ".MID", 5);
        return;
    }
    if ((int)strlen(dot) > 4) {
        return;
    }
    strncpy(ext, dot, (size_t)n - 1);
    ext[n - 1] = '\0';
}

/* TEMP or TMP from the environment, when it is a DOS directory path.
 * A Unix path has no drive letter and is ignored. The drive letter is
 * uppercased and '\' becomes '/'. */
static int
env_dos_dir(const char *key, char *out, int n)
{
    const char *env;
    int i, len;

    if (out == NULL || n < 4 || key == NULL) {
        return 0;
    }
    out[0] = '\0';
    env = getenv(key);
    if (env == NULL || env[0] == '\0') {
        return 0;
    }
    if (!isalpha((unsigned char)env[0]) || env[1] != ':') {
        return 0;
    }
    if (env[2] != '/' && env[2] != '\\') {
        return 0;
    }
    len = (int)strlen(env);
    if (len >= n) {
        return 0;
    }
    for (i = 0; i < len; i++) {
        out[i] = (env[i] == '\\') ? '/' : env[i];
    }
    out[len] = '\0';
    out[0] = (char)toupper((unsigned char)out[0]);
    while (len > 3 && out[len - 1] == '/') {
        len--;
        out[len] = '\0';
    }
    return 1;
}

/* A real hard-disk directory, not a folder inside a zip.
 * Floppy and CD-ROM are rejected before any stat. */
static int
usable_temp_dir(const char *dir)
{
    if (dir == NULL || dir[1] != ':') {
        return 0;
    }
    if (plat_drive_kind((unsigned char)dir[0]) != PLAT_DRIVE_HARD) {
        return 0;
    }
    if (!fs_is_dir(dir)) {
        return 0;
    }
    if (fs_zip_is_inside(dir)) {
        return 0;
    }
    return 1;
}

static int
found_env_temp(char *dir, int n)
{
    char got[FS_PATH_N];

    if (env_dos_dir("TEMP", got, (int)sizeof(got)) && usable_temp_dir(got)) {
        if ((int)strlen(got) < n) {
            memcpy(dir, got, strlen(got) + 1);
            return 1;
        }
    }
    if (env_dos_dir("TMP", got, (int)sizeof(got)) && usable_temp_dir(got)) {
        if ((int)strlen(got) < n) {
            memcpy(dir, got, strlen(got) + 1);
            return 1;
        }
    }
    return 0;
}

/* letter:/TEMP when that drive is a hard disk and the folder is there. */
static int
drive_temp(char *dir, int n, int letter)
{
    char root[4];

    letter = toupper((unsigned char)letter);
    if (letter < 'A' || letter > 'Z') {
        return 0;
    }
    if (plat_drive_kind(letter) != PLAT_DRIVE_HARD) {
        return 0;
    }
    root[0] = (char)letter;
    root[1] = ':';
    root[2] = '/';
    root[3] = '\0';
    if (fs_join(dir, n, root, "TEMP") != 0) {
        return 0;
    }
    return usable_temp_dir(dir);
}

static int
found_drive_temp(char *dir, int n)
{
    char letters[26];
    int i, count;

    if (drive_temp(dir, n, 'C')) {
        return 1;
    }
    count = plat_list_drives(letters, (int)sizeof(letters));
    for (i = 0; i < count; i++) {
        if (toupper((unsigned char)letters[i]) == 'C') {
            continue;
        }
        if (drive_temp(dir, n, letters[i])) {
            return 1;
        }
    }
    return 0;
}

/* Create TEMP under the install directory. Only a hard disk. */
static int
made_install_temp(char *dir, int n)
{
    char install[FS_PATH_N];
    int e;

    if (plat_install_dir(install, (int)sizeof(install)) != 0) {
        return 0;
    }
    if (install[1] != ':') {
        return 0;
    }
    if (plat_drive_kind((unsigned char)install[0]) != PLAT_DRIVE_HARD) {
        return 0;
    }
    if (fs_zip_is_inside(install)) {
        return 0;
    }
    if (fs_join(dir, n, install, "TEMP") != 0) {
        return 0;
    }
    if (usable_temp_dir(dir)) {
        return 1;
    }
    e = fs_mkdir(install, "TEMP");
    if (e != 0) {
        return 0;
    }
    return usable_temp_dir(dir);
}

/* Temporary directory for opened files. Entry scratch files from copy and rename stay
 * on C:/. A new archive is written in the folder that will hold it.
 * Find a temp folder, else create TEMP in the install directory when that
 * drive is a hard disk, else C:/. */
void
fs_temp_directory(char *dir, int n)
{
    if (dir == NULL || n < 4) {
        return;
    }
    if (found_env_temp(dir, n)) {
        return;
    }
    if (found_drive_temp(dir, n)) {
        return;
    }
    if (made_install_temp(dir, n)) {
        return;
    }
    dir[0] = 'C';
    dir[1] = ':';
    dir[2] = '/';
    dir[3] = '\0';
}

static int
make_temp_in(const char *dir, char *logical, int n, char *host, int hn, const char *ext)
{
    int i;
    char name[16];

    if (dir == NULL || dir[0] == '\0') {
        dir = "C:/";
    }
    if (ext == NULL || ext[0] != '.' || (int)strlen(ext) > 4) {
        ext = ".TMP";
    }
    for (i = 0; i < 1000; i++) {
        sprintf(name, "~Z%05d%s", i, ext);
        if (fs_join(logical, n, dir, name) != 0) {
            return -1;
        }
        if (fs_exists(logical)) {
            continue;
        }
        if (plat_host_path(logical, host, hn) != 0) {
            return FS_ERR_SANDBOX;
        }
        return 0;
    }
    return EEXIST;
}

static int
make_temp(char *logical, int n, char *host, int hn)
{
    return make_temp_in("C:/", logical, n, host, hn, ".TMP");
}

static int
fs_zip_extract_temp_impl(const char *logical, char *out, int n)
{
    struct Arch a;
    struct Hit hit;
    char tmp_l[FS_PATH_N], tmp_h[PLAT_PATH_N];
    char place[FS_PATH_N];
    char ext[8];
    int e, st;

    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (logical == NULL || logical[0] == '\0' || out == NULL || n < 2) {
        return EINVAL;
    }
    e = open_arch(logical, &a);
    if (e != 0) {
        return e;
    }
    if (a.inner[0] == '\0') {
        return EISDIR;
    }
    e = lookup_hit(&a, &hit);
    if (e != 0) {
        return e;
    }
    if (!hit.found) {
        return ENOENT;
    }
    if (hit.is_dir) {
        return EISDIR;
    }
    if (hit.full[0] == '\0') {
        strncpy(hit.full, a.inner, sizeof(hit.full) - 1);
        hit.full[sizeof(hit.full) - 1] = '\0';
    }
    fs_temp_extension(hit.full, ext, (int)sizeof(ext));
    if (ext[0] == '\0') {
        fs_temp_extension(logical, ext, (int)sizeof(ext));
    }
    fs_temp_directory(place, (int)sizeof(place));
    e = make_temp_in(place, tmp_l, (int)sizeof(tmp_l), tmp_h, (int)sizeof(tmp_h), ext);
    if (e != 0) {
        return e < 0 ? FS_ERR_BADNAME : e;
    }
    st = zipio_extract(a.host, a.pass, hit.full, tmp_h);
    if (st != ZIPIO_OK) {
        unlink(tmp_h);
        return map_io(st);
    }
    if ((int)strlen(tmp_l) >= n) {
        unlink(tmp_h);
        return ENAMETOOLONG;
    }
    memcpy(out, tmp_l, (size_t)strlen(tmp_l) + 1);
    return 0;
}

int
fs_zip_extract_temp(const char *logical, char *out, int n)
{
    unsigned long started;
    int result;

    plat_log("zip extract temporary %s", logical != NULL ? logical : "(null)");
    started = plat_msec();
    result = fs_zip_extract_temp_impl(logical, out, n);
    plat_log_step(started, "zip extract temporary: error %d (%s)", result,
                  result != 0 ? fs_err_text(result) : "ok");
    return result;
}

static int
zip_pump(FsHooks *hk)
{
    if (hk != NULL && hk->pump != NULL && hk->pump(hk->ctx)) {
        return FS_ERR_CANCEL;
    }
    return 0;
}

static void
zip_upd(FsHooks *hk, const char *src, const char *dest, unsigned long done,
        unsigned long total, unsigned long nd, unsigned long nt)
{
    if (hk != NULL && hk->update != NULL) {
        hk->update(hk->ctx, src, dest, done, total, nd, nt);
    }
}

static void
zip_note(FsHooks *hk, const char *title, const char *path, unsigned long nfiles,
         unsigned long ndirs)
{
    if (hk != NULL && hk->discover != NULL) {
        hk->discover(hk->ctx, title, path, nfiles, ndirs);
    }
}

static void
zip_block(FsHooks *hk, int phase, unsigned long n)
{
    if (hk != NULL && hk->blocking != NULL) {
        hk->blocking(hk->ctx, phase, n);
    }
}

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
under_path(const char *parent, const char *child)
{
    int lp;
    char tmp[FS_PATH_N];

    if (parent == NULL || child == NULL || parent[0] == '\0') {
        return 0;
    }
    if (plat_pathcasecmp(parent, child) == 0) {
        return 1;
    }
    lp = (int)strlen(parent);
    if ((int)strlen(child) <= lp || lp >= FS_PATH_N) {
        return 0;
    }
    memcpy(tmp, child, (size_t)lp);
    tmp[lp] = '\0';
    if (plat_pathcasecmp(tmp, parent) != 0) {
        return 0;
    }
    return child[lp] == '/' || child[lp] == '\\';
}

struct ProgTick {
    struct CopyCtl *c;
    const char *src;
    const char *dest;
    unsigned long base;
    unsigned long got;
    unsigned long span;
    int per_item;
    int cancel;
};

static int prog_tick(void *ctx, unsigned long n);

static void
tick_arm(struct ProgTick *t, struct CopyCtl *c, const char *src, const char *dest,
         unsigned long span, int per_item)
{
    memset(t, 0, sizeof(*t));
    t->c = c;
    t->src = src;
    t->dest = dest;
    t->base = c->done;
    t->span = span;
    t->per_item = per_item;
}

static void
tick_finish(struct CopyCtl *c, struct ProgTick *t)
{
    unsigned long shown, tot;

    c->nd++;
    if (t->per_item) {
        shown = t->got;
        tot = t->span > 0 ? t->span : 1;
    } else {
        c->done = t->base + t->got;
        shown = c->done;
        tot = c->total > 0 ? c->total : 1;
    }
    zip_upd(c->hk, t->src, t->dest, shown, tot, c->nd, c->nt);
}

/* per_item stops after this entry is finished. A host extract stops now. */
static int
prog_tick(void *ctx, unsigned long n)
{
    struct ProgTick *t;
    unsigned long shown, tot;

    t = (struct ProgTick *)ctx;
    t->got += n;
    if (t->per_item) {
        shown = t->got;
        tot = t->span > 0 ? t->span : 1;
    } else {
        t->c->done = t->base + t->got;
        shown = t->c->done;
        tot = t->c->total > 0 ? t->c->total : 1;
    }
    zip_upd(t->c->hk, t->src, t->dest, shown, tot, t->c->nd, t->c->nt);
    if (zip_pump(t->c->hk) != 0) {
        t->cancel = 1;
        if (!t->per_item) {
            return 1;
        }
    }
    return 0;
}

static unsigned long
host_size(const char *logical)
{
    char host[PLAT_PATH_N];
    struct stat st;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    if (stat(host, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) {
        return 0;
    }
    return (unsigned long)st.st_size;
}

static int
prepare_parent(const char *dest_logical)
{
    char parent[FS_PATH_N];

    if (fs_parent(dest_logical, parent, (int)sizeof(parent)) != 0) {
        return -1;
    }
    return ensure_dest_dir(parent);
}

/* Copy one file. from != NULL reads a zip entry. Otherwise host_src is a file.
 * ZIP_SKIP leaves the destination and does not count as failure.
 * A host extract adds destination bytes to the running total. A write into
 * a zip cannot know the compressed size, so the bar is this item only. */
static int
copy_one_file(struct Arch *from, const char *zip_entry, const char *host_src,
              const char *dest_logical, unsigned long sz, struct CopyCtl *c,
              const char *show_src)
{
    struct Arch dst;
    struct ProgTick tick;
    char host_dst[PLAT_PATH_N], tmp_l[FS_PATH_N], tmp_h[PLAT_PATH_N];
    char src_host[PLAT_PATH_N];
    char parent[FS_PATH_N], base[FS_NAME_N];
    unsigned long span, phase, step;
    int e, st, replace, have_tmp, per_item, same;
    const char *op;

    if (fs_parent(dest_logical, parent, sizeof(parent)) != 0
        || fs_basename(dest_logical, base, sizeof(base)) != 0
        || !fs_valid_name(parent, base)) {
        return FS_ERR_BADNAME;
    }
    have_tmp = 0;
    st = ZIPIO_OK;
    per_item = 1;
    if (from != NULL && !fs_zip_contains(dest_logical)) {
        per_item = 0;
    }
    e = zip_pump(c->hk);
    if (e != 0) {
        return e;
    }
    if (fs_exists(dest_logical)) {
        if (fs_is_dir(dest_logical)) {
            return EISDIR;
        }
        e = take_ow(c->hk, dest_logical, c->many, &c->policy, &replace);
        if (e != 0) {
            return e;
        }
        if (!replace) {
            if (!per_item) {
                c->done += sz;
            }
            c->nd++;
            if (per_item) {
                span = sz > 0 ? sz : 1;
                zip_upd(c->hk, show_src, dest_logical, sz > 0 ? sz : 0, span, c->nd,
                        c->nt);
            } else {
                zip_upd(c->hk, show_src, dest_logical, c->done, c->total, c->nd, c->nt);
            }
            return ZIP_SKIP;
        }
        if (!fs_zip_is_inside(dest_logical)) {
            if (plat_host_path(dest_logical, host_dst, (int)sizeof(host_dst)) == 0) {
                unlink(host_dst);
            }
        }
    }
    e = prepare_parent(dest_logical);
    if (e != 0) {
        return e;
    }
    tick_arm(&tick, c, show_src, dest_logical, sz, per_item);
    zip_block(c->hk, 1, sz);
    if (from != NULL) {
        if (fs_zip_contains(dest_logical)) {
            op = c->move ? "move" : "copy";
            phase = plat_msec();
            same = same_archive_path(from->logical, dest_logical);
            e = open_arch(dest_logical, &dst);
            if (e == 0) {
                e = make_temp(tmp_l, (int)sizeof(tmp_l), tmp_h, (int)sizeof(tmp_h));
            }
            if (e == 0) {
                have_tmp = 1;
                /* The temp file is not the destination. Show this item
                 * empty, then move the bar as the archive write accepts
                 * source bytes. */
                zip_upd(c->hk, show_src, dest_logical, 0, sz > 0 ? sz : 1, c->nd,
                        c->nt);
                step = plat_msec();
                st = zipio_extract(from->host, from->pass, zip_entry, tmp_h);
                plat_log_step(step, "zip %s extract %s -> %s: zip status %d", op,
                              show_src != NULL ? show_src : "(null)", tmp_l, st);
                if (st == ZIPIO_OK) {
                    step = plat_msec();
                    st = zipio_write_file_tick(dst.host, dst.pass, dst.inner, tmp_h,
                                               prog_tick, &tick);
                    plat_log_step(step, "zip %s write %s -> %s: zip status %d", op,
                                  tmp_l, dest_logical, st);
                }
                e = map_io(st);
            }
            plat_log_step(
                phase,
                "zip %s entry %s -> %s: %lu bytes, same archive %d, error %d (%s)", op,
                show_src != NULL ? show_src : "(null)",
                dest_logical != NULL ? dest_logical : "(null)", sz, same, e,
                e != 0 ? fs_err_text(e) : "ok");
        } else {
            e = plat_host_path(dest_logical, host_dst, (int)sizeof(host_dst));
            if (e != 0) {
                e = e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
            } else {
                st = zipio_extract_tick(from->host, from->pass, zip_entry, host_dst,
                                        prog_tick, &tick);
                if (st != ZIPIO_OK) {
                    unlink(host_dst);
                }
                e = map_io(st);
            }
        }
    } else {
        e = open_arch(dest_logical, &dst);
        if (e == 0) {
            e = plat_host_path(host_src, src_host, (int)sizeof(src_host));
            if (e != 0) {
                e = e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
            }
        }
        if (e == 0) {
            zip_upd(c->hk, show_src, dest_logical, 0, sz > 0 ? sz : 1, c->nd, c->nt);
            st = zipio_write_file_tick(dst.host, dst.pass, dst.inner, src_host,
                                       prog_tick, &tick);
            e = map_io(st);
        }
    }
    if (have_tmp) {
        unlink(tmp_h);
    }
    zip_block(c->hk, 0, sz);
    /* The entry was closed intact. Count it, then stop before the next. */
    if (e == FS_ERR_CANCEL && per_item && tick.cancel) {
        tick_finish(c, &tick);
        return FS_ERR_CANCEL;
    }
    if (e != 0) {
        return e;
    }
    tick_finish(c, &tick);
    return 0;
}

/* 1 when dest_logical is an entry in the archive file `archive`. */
static int
same_archive_path(const char *archive, const char *dest_logical)
{
    char arch[FS_PATH_N];
    char inner[FS_PATH_N];

    if (archive == NULL || dest_logical == NULL) {
        return 0;
    }
    if (!fs_zip_split(dest_logical, arch, (int)sizeof(arch), inner,
                      (int)sizeof(inner))) {
        return 0;
    }
    return plat_pathcasecmp(archive, arch) == 0;
}

static void
log_rename_copy(unsigned long started, const char *src, const char *dest, int st)
{
    plat_log_step(started, "zip rename keep copy %s -> %s: zip status %d",
                  src != NULL ? src : "(null)", dest != NULL ? dest : "(null)", st);
}

/* 0 with *done 0 leaves the copy path in charge. ZIPIO_METHOD is that path:
 * the archive was not modified. Other zipio errors stop the move. */
static int
inplace_move(struct Arch *a, const char *old_inner, const char *dest_dir,
             const char *base, struct CopyCtl *c, const char *show, unsigned long sz,
             int is_dir, int *done)
{
    struct Arch dst;
    char dest[FS_PATH_N];
    unsigned long started, span;
    int e, st, nren;

    *done = 0;
    if (c == NULL || !c->move || old_inner == NULL || old_inner[0] == '\0') {
        return 0;
    }
    if (!same_archive_path(a->logical, dest_dir)) {
        return 0;
    }
    if (fs_join(dest, (int)sizeof(dest), dest_dir, base) != 0) {
        return ENAMETOOLONG;
    }
    if (is_dir && fs_exists(dest) && !fs_is_dir(dest)) {
        return ENOTDIR;
    }
    e = open_arch(dest, &dst);
    if (e != 0) {
        return e;
    }
    if (dst.inner[0] == '\0' || strcmp(old_inner, dst.inner) == 0) {
        if (dst.inner[0] != '\0' && strcmp(old_inner, dst.inner) == 0) {
            *done = 1;
        }
        return 0;
    }
    e = zip_pump(c->hk);
    if (e != 0) {
        return e;
    }
    started = plat_msec();
    nren = 0;
    st = zipio_rename_prefix(a->host, old_inner, dst.inner, &nren);
    if (st == ZIPIO_METHOD) {
        log_rename_copy(started, show != NULL ? show : dest, dest, st);
        return 0;
    }
    if (st != ZIPIO_OK) {
        return map_io(st);
    }
    if (is_dir) {
        if (nren < 1) {
            nren = 1;
        }
        c->nd += (unsigned long)nren;
        span = c->total > 0 ? c->total : 1;
        zip_upd(c->hk, show, dest, c->done, span, c->nd, c->nt);
    } else {
        c->nd++;
        span = sz > 0 ? sz : 1;
        zip_upd(c->hk, show, dest, sz > 0 ? sz : 0, span, c->nd, c->nt);
    }
    *done = 1;
    return 0;
}

static int
remove_zip_path(const char *logical)
{
    struct Arch a;
    struct Strs names;
    unsigned long started, phase;
    int e, st, nnames;
    const char *shown;

    nnames = 0;
    st = ZIPIO_OK;
    shown = logical != NULL ? logical : "(null)";
    started = plat_msec();
    e = open_arch(logical, &a);
    if (e == 0) {
        phase = plat_msec();
        e = collect_under(&a, 1, &names);
        if (e == 0) {
            nnames = names.n;
        }
        plat_log_step(phase, "zip remove list %s: %d names, error %d (%s)", shown,
                      nnames, e, e != 0 ? fs_err_text(e) : "ok");
        if (e == 0 && names.n == 0) {
            e = ENOENT;
        }
        if (e == 0) {
            phase = plat_msec();
            st = zipio_delete(a.host, a.pass, names.v, names.n);
            e = map_io(st);
            plat_log_step(phase, "zip remove delete %s: %d names, error %d (%s)", shown,
                          names.n, e, e != 0 ? fs_err_text(e) : "ok");
        }
        strs_free(&names);
    }
    plat_log_step(started, "zip remove done %s: %d names, error %d (%s)", shown, nnames,
                  e, e != 0 ? fs_err_text(e) : "ok");
    return e;
}

static int
host_remove(const char *logical, int depth)
{
    struct Strs kids;
    char host[PLAT_PATH_N], child[FS_PATH_N];
    int i, e;

    if (depth > ZIP_DEPTH) {
        return -1;
    }
    if (fs_is_dir(logical)) {
        e = host_children(logical, &kids);
        if (e != 0) {
            return e;
        }
        for (i = 0; i < kids.n; i++) {
            if (fs_join(child, (int)sizeof(child), logical, kids.v[i]) != 0) {
                strs_free(&kids);
                return ENAMETOOLONG;
            }
            e = host_remove(child, depth + 1);
            if (e != 0) {
                strs_free(&kids);
                return e;
            }
        }
        strs_free(&kids);
        e = plat_host_path(logical, host, (int)sizeof(host));
        if (e != 0) {
            return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
        }
        if (rmdir(host) != 0) {
            return errno ? errno : EACCES;
        }
        return 0;
    }
    e = plat_host_path(logical, host, (int)sizeof(host));
    if (e != 0) {
        return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
    }
    if (unlink(host) != 0 && errno != ENOENT) {
        return errno ? errno : EACCES;
    }
    return 0;
}

static int
copy_zip_item(const char *src, const char *dest_dir, const char *base,
              struct CopyCtl *c)
{
    struct Arch a;
    struct Hit hit;
    struct Strs kids;
    char dest[FS_PATH_N], rel[FS_PATH_N], show[FS_PATH_N];
    const char *rest;
    int i, e, done;

    done = 0;

    e = open_arch(src, &a);
    if (e != 0) {
        return e;
    }
    e = lookup_hit(&a, &hit);
    if (e != 0) {
        return e;
    }
    if (!hit.found) {
        return ENOENT;
    }
    if (!hit.is_dir) {
        if (hit.full[0] == '\0') {
            strncpy(hit.full, a.inner, sizeof(hit.full) - 1);
        }
        e = inplace_move(&a, hit.full, dest_dir, base, c, src, hit.size, 0, &done);
        if (e != 0) {
            return e;
        }
        if (done) {
            return 0;
        }
        if (fs_join(dest, (int)sizeof(dest), dest_dir, base) != 0) {
            return ENAMETOOLONG;
        }
        e = copy_one_file(&a, hit.full, NULL, dest, hit.size, c, src);
        if (e == ZIP_SKIP) {
            return 0;
        }
        if (e != 0) {
            return e;
        }
        if (c->move) {
            return remove_zip_path(src);
        }
        return 0;
    }
    e = inplace_move(&a, a.inner, dest_dir, base, c, src, 0, 1, &done);
    if (e != 0) {
        return e;
    }
    if (done) {
        return 0;
    }
    if (fs_join(dest, (int)sizeof(dest), dest_dir, base) != 0) {
        return ENAMETOOLONG;
    }
    if (fs_exists(dest) && !fs_is_dir(dest)) {
        return ENOTDIR;
    }
    e = ensure_dest_dir(dest);
    if (e != 0) {
        return e;
    }
    c->nd++;
    zip_upd(c->hk, src, dest, c->done, c->total, c->nd, c->nt);
    e = collect_under(&a, 0, &kids);
    if (e != 0) {
        return e;
    }
    for (i = 0; i < kids.n; i++) {
        if (!match_prefix(kids.v[i], a.inner, &rest)) {
            continue;
        }
        if (join2(rel, (int)sizeof(rel), base, rest) != 0
            || fs_join(dest, (int)sizeof(dest), dest_dir, rel) != 0
            || fs_join(show, (int)sizeof(show), a.logical, kids.v[i]) != 0) {
            strs_free(&kids);
            return ENAMETOOLONG;
        }
        if (kids.isdir[i]) {
            e = ensure_dest_dir(dest);
            if (e == 0) {
                c->nd++;
                zip_upd(c->hk, show, dest, c->done, c->total, c->nd, c->nt);
            }
        } else {
            e = copy_one_file(&a, kids.v[i], NULL, dest, kids.sz[i], c, show);
            if (e == ZIP_SKIP) {
                e = 0;
            }
        }
        if (e != 0) {
            strs_free(&kids);
            return e;
        }
    }
    strs_free(&kids);
    if (c->move) {
        return remove_zip_path(src);
    }
    return 0;
}

static int
copy_host_item(const char *src, const char *dest_dir, const char *rel, int depth,
               int top, struct CopyCtl *c)
{
    struct Strs kids;
    char dest[FS_PATH_N], child[FS_PATH_N], crel[FS_PATH_N];
    int i, e;
    unsigned long sz;

    if (depth > ZIP_DEPTH) {
        return -1;
    }
    e = zip_pump(c->hk);
    if (e != 0) {
        return e;
    }
    if (fs_join(dest, (int)sizeof(dest), dest_dir, rel) != 0) {
        return ENAMETOOLONG;
    }
    if (fs_is_dir(src)) {
        if (fs_exists(dest) && !fs_is_dir(dest)) {
            return ENOTDIR;
        }
        e = ensure_dest_dir(dest);
        if (e != 0) {
            return e;
        }
        c->nd++;
        zip_upd(c->hk, src, dest, c->done, c->total, c->nd, c->nt);
        e = host_children(src, &kids);
        if (e != 0) {
            return e;
        }
        for (i = 0; i < kids.n; i++) {
            if (fs_join(child, (int)sizeof(child), src, kids.v[i]) != 0
                || join2(crel, (int)sizeof(crel), rel, kids.v[i]) != 0) {
                strs_free(&kids);
                return ENAMETOOLONG;
            }
            e = copy_host_item(child, dest_dir, crel, depth + 1, 0, c);
            if (e != 0) {
                strs_free(&kids);
                return e;
            }
        }
        strs_free(&kids);
        if (top && c->move) {
            return host_remove(src, 0);
        }
        return 0;
    }
    sz = host_size(src);
    e = copy_one_file(NULL, NULL, src, dest, sz, c, src);
    if (e == ZIP_SKIP) {
        return 0;
    }
    if (e != 0) {
        return e;
    }
    if (top && c->move) {
        return host_remove(src, 0);
    }
    return 0;
}

struct Tally {
    const char *prefix;
    const char *arch;
    const char *title;
    FsHooks *hk;
    unsigned long *bytes;
    unsigned long *nfiles;
    unsigned long *ndirs;
    int err;
};

static int
tally_cb(void *ctx, const char *name, int is_dir, int is_link, unsigned long size,
         unsigned dos_date, unsigned dos_time)
{
    struct Tally *t;
    const char *rest;
    char show[FS_PATH_N];

    (void)is_link;
    (void)dos_date;
    (void)dos_time;
    t = (struct Tally *)ctx;
    if (zip_pump(t->hk) != 0) {
        t->err = FS_ERR_CANCEL;
        return FS_ERR_CANCEL;
    }
    if (!match_prefix(name, t->prefix, &rest) || rest[0] == '\0') {
        return 0;
    }
    if (is_dir) {
        (*t->ndirs)++;
    } else {
        (*t->nfiles)++;
        *t->bytes += size;
    }
    show[0] = '\0';
    if (fs_join(show, (int)sizeof(show), t->arch, name) != 0) {
        strncpy(show, name, sizeof(show) - 1);
        show[sizeof(show) - 1] = '\0';
    }
    zip_note(t->hk, t->title, show, *t->nfiles, *t->ndirs);
    return 0;
}

static int
count_host(const char *logical, unsigned long *bytes, unsigned long *nfiles,
           unsigned long *ndirs, int depth, FsHooks *hk, const char *title)
{
    struct Strs kids;
    char child[FS_PATH_N];
    int i, e;

    if (depth > ZIP_DEPTH) {
        return -1;
    }
    e = zip_pump(hk);
    if (e != 0) {
        return e;
    }
    if (fs_is_dir(logical)) {
        (*ndirs)++;
        zip_note(hk, title, logical, *nfiles, *ndirs);
        e = host_children(logical, &kids);
        if (e != 0) {
            return e;
        }
        for (i = 0; i < kids.n; i++) {
            if (fs_join(child, (int)sizeof(child), logical, kids.v[i]) != 0) {
                strs_free(&kids);
                return ENAMETOOLONG;
            }
            e = count_host(child, bytes, nfiles, ndirs, depth + 1, hk, title);
            if (e != 0) {
                strs_free(&kids);
                return e;
            }
        }
        strs_free(&kids);
        return 0;
    }
    (*nfiles)++;
    *bytes += host_size(logical);
    zip_note(hk, title, logical, *nfiles, *ndirs);
    return 0;
}

static int
count_zip(const char *src, unsigned long *bytes, unsigned long *nfiles,
          unsigned long *ndirs, FsHooks *hk, const char *title)
{
    struct Arch a;
    struct Hit hit;
    struct Tally tally;
    int e, st;

    e = open_arch(src, &a);
    if (e != 0) {
        return e;
    }
    e = lookup_hit(&a, &hit);
    if (e != 0) {
        return e;
    }
    if (!hit.found) {
        return ENOENT;
    }
    if (!hit.is_dir) {
        (*nfiles)++;
        *bytes += hit.size;
        zip_note(hk, title, src, *nfiles, *ndirs);
        return 0;
    }
    (*ndirs)++;
    zip_note(hk, title, src, *nfiles, *ndirs);
    memset(&tally, 0, sizeof(tally));
    tally.prefix = a.inner;
    tally.arch = a.logical;
    tally.title = title;
    tally.hk = hk;
    tally.bytes = bytes;
    tally.nfiles = nfiles;
    tally.ndirs = ndirs;
    st = zipio_each(a.host, a.pass, tally_cb, &tally);
    if (tally.err != 0) {
        return tally.err;
    }
    if (st == FS_ERR_CANCEL) {
        return FS_ERR_CANCEL;
    }
    if (st != ZIPIO_OK) {
        return map_io(st);
    }
    return 0;
}

static int
count_src(const char *src, unsigned long *bytes, unsigned long *nfiles,
          unsigned long *ndirs, FsHooks *hk, const char *title)
{
    if (fs_zip_is_inside(src)) {
        return count_zip(src, bytes, nfiles, ndirs, hk, title);
    }
    return count_host(src, bytes, nfiles, ndirs, 0, hk, title);
}

static int
dest_base_of(char *const *dest_names, int i, const char *src, char *base, int n)
{
    const char *name;

    name = NULL;
    if (dest_names != NULL && dest_names[i] != NULL && dest_names[i][0] != '\0') {
        name = dest_names[i];
        if (strchr(name, '/') != NULL || strchr(name, '\\') != NULL
            || strchr(name, ':') != NULL) {
            return FS_ERR_BADNAME;
        }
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
copy_is_self(const char *src, const char *dest_dir, const char *base)
{
    char dest[FS_PATH_N];
    char sa[FS_PATH_N], si[FS_PATH_N];
    char da[FS_PATH_N], di[FS_PATH_N];
    int ss, ds;

    if (fs_join(dest, (int)sizeof(dest), dest_dir, base) != 0) {
        return 1;
    }
    if (plat_pathcasecmp(src, dest) == 0) {
        return 1;
    }
    ss = fs_zip_split(src, sa, (int)sizeof(sa), si, (int)sizeof(si));
    ds = fs_zip_split(dest, da, (int)sizeof(da), di, (int)sizeof(di));
    if (ss && ds && plat_pathcasecmp(sa, da) == 0) {
        if (si[0] == '\0' || same_entry(si, di) || entry_under(si, di)) {
            return 1;
        }
    }
    if (ds && (plat_pathcasecmp(src, da) == 0 || under_path(src, da))) {
        return 1;
    }
    if (!ss && under_path(src, dest)) {
        return 1;
    }
    return 0;
}

static int
copy_many(char *const *srcs, int nsrc)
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

int
fs_zip_op_needed(char *const *srcs, int nsrc, const char *dest)
{
    int i;

    if (dest != NULL && fs_zip_contains(dest)) {
        return 1;
    }
    for (i = 0; i < nsrc; i++) {
        if (srcs != NULL && srcs[i] != NULL && fs_zip_is_inside(srcs[i])) {
            return 1;
        }
    }
    return 0;
}

static int
fs_zip_copy_impl(char *const *srcs, int nsrc, const char *dest_dir,
                 char *const *dest_names, int move, FsHooks *hk)
{
    struct CopyCtl ctl;
    unsigned long bytes, nfiles, ndirs, counted;
    char base[FS_PATH_N];
    const char *title;
    int i, e, opened, handled;

    if (srcs == NULL || nsrc <= 0 || dest_dir == NULL) {
        return EINVAL;
    }
    e = copy_zip_names(srcs, nsrc, dest_dir, dest_names, move, hk, &handled);
    if (handled) {
        return e;
    }
    for (i = 0; i < nsrc; i++) {
        e = dest_base_of(dest_names, i, srcs[i], base, (int)sizeof(base));
        if (e != 0) {
            return e;
        }
        if (copy_is_self(srcs[i], dest_dir, base)) {
            return FS_ERR_SELF;
        }
    }
    title = move ? "Move" : "Copy";
    bytes = 0;
    nfiles = 0;
    ndirs = 0;
    opened = 0;
    if (hk != NULL && hk->discover != NULL) {
        hk->discover(hk->ctx, title, NULL, 0, 0);
        opened = 1;
    }
    e = 0;
    counted = plat_msec();
    for (i = 0; i < nsrc; i++) {
        e = count_src(srcs[i], &bytes, &nfiles, &ndirs, hk, title);
        if (e != 0) {
            break;
        }
    }
    plat_log_step(counted,
                  "zip %s count: %lu bytes, %lu files, %lu dirs, error %d (%s)",
                  move ? "move" : "copy", bytes, nfiles, ndirs, e,
                  e != 0 ? fs_err_text(e) : "ok");
    if (e != 0) {
        if (opened && hk != NULL && hk->end != NULL) {
            hk->end(hk->ctx);
        }
        return e;
    }
    memset(&ctl, 0, sizeof(ctl));
    ctl.hk = hk;
    ctl.total = bytes > 0 ? bytes : nfiles + ndirs;
    ctl.nt = nfiles + ndirs;
    ctl.many = copy_many(srcs, nsrc);
    ctl.move = move;
    if (hk != NULL && hk->begin != NULL) {
        hk->begin(hk->ctx, title, ctl.total);
    }
    e = 0;
    for (i = 0; i < nsrc; i++) {
        e = dest_base_of(dest_names, i, srcs[i], base, (int)sizeof(base));
        if (e != 0) {
            break;
        }
        if (fs_zip_is_inside(srcs[i])) {
            e = copy_zip_item(srcs[i], dest_dir, base, &ctl);
        } else {
            e = copy_host_item(srcs[i], dest_dir, base, 0, 1, &ctl);
        }
        if (e != 0) {
            break;
        }
        if (move && !fs_exists(srcs[i])) {
            char landed[FS_PATH_N];

            if (fs_join(landed, (int)sizeof(landed), dest_dir, base) == 0) {
                fs_trash_note_move(srcs[i], landed);
                if (hk && hk->moved && fs_exists(landed)) {
                    hk->moved(hk->ctx, srcs[i], landed);
                }
            }
        }
    }
    if (hk != NULL && hk->end != NULL) {
        hk->end(hk->ctx);
    }
    fs_op_bytes(ctl.done);
    return e;
}

int
fs_zip_copy(char *const *srcs, int nsrc, const char *dest_dir, char *const *dest_names,
            int move, FsHooks *hk)
{
    unsigned long started;
    int result, i;

    for (i = 0; srcs != NULL && i < nsrc; i++) {
        plat_log("zip %s source %s -> %s", move ? "move" : "copy", srcs[i],
                 dest_dir != NULL ? dest_dir : "(null)");
    }
    started = plat_msec();
    result = fs_zip_copy_impl(srcs, nsrc, dest_dir, dest_names, move, hk);
    plat_log_step(started, "zip %s: %d sources, error %d (%s)", move ? "move" : "copy",
                  nsrc, result, result != 0 ? fs_err_text(result) : "ok");
    return result;
}

/* First path component. Fails when it does not fit, instead of cutting it. */
static int
root_comp(const char *path, char *comp, int n)
{
    int i;

    if (path == NULL || comp == NULL || n < 2) {
        return -1;
    }
    i = 0;
    while (path[i] != '\0' && path[i] != '/') {
        if (i >= n - 1) {
            return -1;
        }
        comp[i] = path[i];
        i++;
    }
    comp[i] = '\0';
    return comp[0] != '\0' ? 0 : -1;
}

static int
remember_root(struct Strs *tops, const char *comp, int is_dir)
{
    int j;

    for (j = 0; j < tops->n; j++) {
        if (plat_pathcasecmp(tops->v[j], comp) == 0) {
            if (is_dir) {
                tops->isdir[j] = 1;
            }
            return 0;
        }
    }
    return strs_add(tops, comp, is_dir, 0);
}

/* Distinct top-level names. A directory wins over a file of the same name.
 * On failure *tops is freed. */
static int
archive_roots(struct Arch *a, struct Strs *tops)
{
    struct Strs all;
    char comp[1024];
    int i, e, is_dir;

    e = collect_under(a, 0, &all);
    if (e != 0) {
        return e;
    }
    strs_init(tops);
    for (i = 0; i < all.n; i++) {
        if (root_comp(all.v[i], comp, (int)sizeof(comp)) != 0) {
            strs_free(&all);
            strs_free(tops);
            return ENAMETOOLONG;
        }
        is_dir = all.isdir[i] || strchr(all.v[i], '/') != NULL;
        e = remember_root(tops, comp, is_dir);
        if (e != 0) {
            strs_free(&all);
            strs_free(tops);
            return e;
        }
    }
    strs_free(&all);
    return 0;
}

/* Folder path beside the archive: PACK.ZIP -> parent/PACK. Does not create it. */
static int
extract_dir_path(const char *archive, const char *parent, char *out, int n)
{
    char base[FS_PATH_N];
    char *dot;

    fs_basename(archive, base, (int)sizeof(base));
    dot = strrchr(base, '.');
    if (dot == NULL || dot == base || plat_pathcasecmp(dot, ".ZIP") != 0) {
        return FS_ERR_BADNAME;
    }
    *dot = '\0';
    if (!fs_valid_name(parent, base)) {
        return FS_ERR_BADNAME;
    }
    if (fs_join(out, n, parent, base) != 0) {
        return ENAMETOOLONG;
    }
    return 0;
}

/* Create the folder, or keep an existing directory. A file of that name is EEXIST. */
static int
extract_dir_make(const char *parent, const char *folder)
{
    char stem[FS_NAME_N], host[PLAT_PATH_N];
    int e;

    if (fs_is_dir(folder)) {
        e = plat_host_path(folder, host, sizeof(host));
        if (e != 0) {
            return e;
        }
        e = plat_readonly(host);
        return e > 0 ? EACCES : (e < 0 ? (errno ? errno : EACCES) : 0);
    }
    if (fs_exists(folder)) {
        return EEXIST;
    }
    fs_basename(folder, stem, (int)sizeof(stem));
    e = fs_mkdir(parent, stem);
    if (e == EEXIST && fs_is_dir(folder)) {
        return 0;
    }
    return e;
}

/* Plan destination names before touching the disk. Source names stay intact:
 * a ZIP entry can exceed the 260-byte logical-path limit used by the UI. */
struct ExtractNode {
    char *source;
    char dest[FS_PATH_N];
    int parent;
    int group;
    int depth;
    int dir;
    int reserve;
    unsigned long size;
};

struct ExtractPlan {
    struct ExtractNode *nodes;
    struct Arch *groups;
    int direct, group, top;
    int n, cap, changed, long_source, err;
    int lfn, component, path_limit;
    char root_name[FS_NAME_N];
    const char *parent;
    const char *archive;
    FsHooks *hk;
};

static void
extract_plan_free(struct ExtractPlan *p)
{
    int i;

    for (i = 0; i < p->n; i++) {
        free(p->nodes[i].source);
    }
    free(p->nodes);
    free(p->groups);
    p->nodes = NULL;
    p->groups = NULL;
    p->n = p->cap = 0;
}

static int
extract_node_add(struct ExtractPlan *p, const char *source, int parent, int dir,
                 unsigned long size)
{
    struct ExtractNode *nodes, *node;
    char *copy;
    int i, cap;

    for (i = 0; i < p->n; i++) {
        if (p->nodes[i].group == p->group
            && plat_pathcasecmp(p->nodes[i].source, source) == 0) {
            if (dir) {
                p->nodes[i].dir = 1;
                p->nodes[i].size = 0;
            }
            return i;
        }
    }
    if (p->n == p->cap) {
        if (p->cap > INT_MAX / 2) {
            return -1;
        }
        cap = p->cap == 0 ? 16 : p->cap * 2;
        if ((size_t)cap > (size_t)-1 / sizeof(*nodes)) {
            return -1;
        }
        nodes = (struct ExtractNode *)realloc(p->nodes, (size_t)cap * sizeof(*nodes));
        if (nodes == NULL) {
            return -1;
        }
        p->nodes = nodes;
        p->cap = cap;
    }
    copy = (char *)malloc(strlen(source) + 1);
    if (copy == NULL) {
        return -1;
    }
    strcpy(copy, source);
    node = &p->nodes[p->n];
    memset(node, 0, sizeof(*node));
    node->source = copy;
    node->parent = parent;
    node->group = p->group;
    node->depth = parent >= 0 ? p->nodes[parent].depth + 1 : 0;
    node->dir = dir;
    node->size = dir ? 0 : size;
    return p->n++;
}

static int
extract_plan_cb(void *ctx, const char *name, int dir, int link, unsigned long size,
                unsigned dos_date, unsigned dos_time)
{
    struct ExtractPlan *p;
    char prefix[1024];
    const char *slash;
    int parent, index, len;

    (void)link;
    (void)dos_date;
    (void)dos_time;
    p = (struct ExtractPlan *)ctx;
    p->err = zip_pump(p->hk);
    if (p->err != 0) {
        return p->err;
    }
    parent = 0;
    slash = name;
    for (;;) {
        slash = strchr(slash, '/');
        len = slash != NULL ? (int)(slash - name) : (int)strlen(name);
        if (len >= (int)sizeof(prefix)) {
            p->err = ENAMETOOLONG;
            return p->err;
        }
        memcpy(prefix, name, (size_t)len);
        prefix[len] = '\0';
        index = extract_node_add(p, prefix, parent, slash != NULL || dir, size);
        if (index < 0) {
            p->err = ENOMEM;
            return p->err;
        }
        parent = index;
        if (slash == NULL) {
            break;
        }
        slash++;
    }
    if (strlen(p->archive) + 1 + strlen(name) >= FS_PATH_N) {
        p->long_source = 1;
    }
    return 0;
}

static const char *
extract_node_name(const struct ExtractPlan *p, int index)
{
    const char *name;

    if (index == 0) {
        return p->root_name;
    }
    name = strrchr(p->nodes[index].source, '/');
    return name != NULL ? name + 1 : p->nodes[index].source;
}

static int
extract_name_limit(const struct ExtractPlan *p, int index, const char *parent)
{
    int limit, remaining, len;

    len = (int)strlen(parent);
    remaining = p->path_limit - 1 - len - (len > 0 && parent[len - 1] != '/')
                - p->nodes[index].reserve;
    limit = p->component < FS_NAME_N - 1 ? p->component : FS_NAME_N - 1;
    return remaining < limit ? remaining : limit;
}

static int
extract_name_fits(const struct ExtractPlan *p, const char *name, int limit)
{
    return (int)strlen(name) <= limit && fs_valid_component(name)
           && (p->lfn || fs_valid_83(name));
}

static int
extract_name_used(struct ExtractPlan *p, int index, const char *parent,
                  const char *name, int *used)
{
    const char *other;
    int j, limit;

    *used = 0;
    for (j = 0; j < p->n; j++) {
        if (j == index || p->nodes[j].parent < 0
            || plat_pathcasecmp(p->nodes[p->nodes[j].parent].dest, parent) != 0) {
            continue;
        }
        if (p->nodes[j].dest[0] != '\0') {
            other = strrchr(p->nodes[j].dest, '/');
            other = other != NULL ? other + 1 : p->nodes[j].dest;
        } else {
            other = extract_node_name(p, j);
            limit = extract_name_limit(p, j, parent);
            if (!extract_name_fits(p, other, limit)) {
                continue;
            }
        }
        if (plat_pathcasecmp(name, other) == 0) {
            *used = 1;
            return 0;
        }
    }
    if (fs_is_dir(parent)) {
        return fs_name_taken(parent, name, used);
    }
    return 0;
}

static void
extract_reserve_paths(struct ExtractPlan *p, int extensions)
{
    const char *name, *dot;
    int i, parent, need, ext;

    for (i = 0; i < p->n; i++) {
        p->nodes[i].reserve = 0;
    }
    for (i = p->n - 1; i > 0; i--) {
        need = 1;
        if (extensions && !p->nodes[i].dir) {
            name = extract_node_name(p, i);
            dot = strrchr(name, '.');
            if (dot != NULL && dot != name && dot[1] != '\0') {
                ext = (int)strlen(dot + 1);
                if (ext > (p->lfn ? 16 : 3)) {
                    ext = p->lfn ? 16 : 3;
                }
                need += ext + 1;
            }
        }
        parent = p->nodes[i].parent;
        need += 1 + p->nodes[i].reserve;
        if (p->nodes[parent].reserve < need) {
            p->nodes[parent].reserve = need;
        }
    }
}

static void
extract_plan_init(struct ExtractPlan *p, const char *parent, FsHooks *hk)
{
    memset(p, 0, sizeof(*p));
    p->parent = parent;
    p->hk = hk;
    p->lfn = plat_name_limits(parent, &p->component, &p->path_limit);
    if (p->path_limit > FS_PATH_N) {
        p->path_limit = FS_PATH_N;
    }
    /* DOSBox-X reports 260 via the LFN volume API, but its path parser
     * copies input into a 255-byte buffer. DJGPP may add two quotes, so
     * generated DOS extraction paths leave room for those and the NUL. */
    if (plat_is_dos() && p->path_limit > 253) {
        p->path_limit = 253;
    }
}

static int
extract_plan_map(struct ExtractPlan *p)
{
    struct ExtractNode *node;
    const char *dir, *name;
    char candidate[FS_NAME_N];
    int i, e, limit, number, used, depth, max_depth;

    /* Prefer room for normal extensions at the leaves. If the selected
     * destination is too deep even for that, fall back to minimum names. */
    extract_reserve_paths(p, 1);
    for (i = p->direct ? 1 : 0; i < p->n; i++) {
        if ((!p->direct && i == 0) || (p->direct && p->nodes[i].parent == 0)) {
            if (extract_name_limit(p, i, p->parent) < 1) {
                extract_reserve_paths(p, 0);
                break;
            }
        }
    }
    max_depth = 0;
    for (i = 0; i < p->n; i++) {
        if (p->nodes[i].depth > max_depth) {
            max_depth = p->nodes[i].depth;
        }
    }
    /* Map each parent level before its children. Separate selected trees
     * can merge into the same destination folder, so sibling reservations
     * must compare mapped parent paths rather than source node indices. */
    for (depth = p->direct ? 1 : 0; depth <= max_depth; depth++) {
        for (i = p->direct ? 1 : 0; i < p->n; i++) {
            if (p->nodes[i].depth != depth) {
                continue;
            }
            e = zip_pump(p->hk);
            if (e != 0) {
                return e;
            }
            node = &p->nodes[i];
            dir = i == 0 ? p->parent : p->nodes[node->parent].dest;
            name = extract_node_name(p, i);
            limit = extract_name_limit(p, i, dir);
            if (extract_name_fits(p, name, limit)) {
                strcpy(candidate, name);
            } else {
                for (number = 0; number <= 999; number++) {
                    e = fs_fit_copy_name(name, node->dir, p->lfn, limit, number,
                                         candidate);
                    if (e != 0) {
                        return e;
                    }
                    e = extract_name_used(p, i, dir, candidate, &used);
                    if (e != 0) {
                        return e;
                    }
                    if (!used) {
                        break;
                    }
                }
                if (number > 999) {
                    return EEXIST;
                }
                p->changed++;
            }
            if (fs_join(node->dest, sizeof(node->dest), dir, candidate) != 0
                || !fs_valid_name(dir, candidate)) {
                return ENAMETOOLONG;
            }
        }
    }
    return 0;
}

static int
extract_plan_build(struct Arch *a, const char *parent, FsHooks *hk,
                   struct ExtractPlan *p)
{
    char *dot;
    int e;

    extract_plan_init(p, parent, hk);
    p->archive = a->logical;
    fs_basename(a->logical, p->root_name, sizeof(p->root_name));
    dot = strrchr(p->root_name, '.');
    if (dot == NULL || plat_pathcasecmp(dot, ".ZIP") != 0) {
        return FS_ERR_BADNAME;
    }
    *dot = '\0';
    if (extract_node_add(p, "", -1, 1, 0) < 0) {
        return ENOMEM;
    }
    e = zipio_each(a->host, a->pass, extract_plan_cb, p);
    if (e != ZIPIO_OK) {
        return p->err != 0 ? p->err : map_io(e);
    }
    return extract_plan_map(p);
}

static int
extract_plan_run(struct Arch *a, struct ExtractPlan *p, FsHooks *hk)
{
    struct CopyCtl ctl;
    struct ExtractNode *node;
    struct Arch *from;
    const char *title;
    unsigned long bytes, files, dirs, started;
    int i, e, opened;

    title = p->direct ? "Copy" : "Extract";
    bytes = files = dirs = 0;
    opened = hk != NULL && hk->discover != NULL;
    if (opened) {
        hk->discover(hk->ctx, title, NULL, 0, 0);
    }
    for (i = 1; i < p->n; i++) {
        e = zip_pump(hk);
        if (e != 0) {
            if (opened && hk->end != NULL) {
                hk->end(hk->ctx);
            }
            return e;
        }
        node = &p->nodes[i];
        if (node->dir) {
            dirs++;
        } else {
            files++;
            bytes += node->size;
        }
        zip_note(hk, title, node->source, files, dirs);
    }
    e = p->direct ? 0 : extract_dir_make(p->parent, p->nodes[0].dest);
    if (e != 0) {
        if (opened && hk->end != NULL) {
            hk->end(hk->ctx);
        }
        return e;
    }
    memset(&ctl, 0, sizeof(ctl));
    ctl.hk = hk;
    ctl.total = bytes > 0 ? bytes : files + dirs;
    ctl.nt = files + dirs;
    ctl.many = p->n > 2 || (p->n > 1 && p->nodes[1].dir);
    if (hk != NULL && hk->begin != NULL) {
        hk->begin(hk->ctx, title, ctl.total);
    }
    started = plat_msec();
    for (i = 1; i < p->n; i++) {
        e = zip_pump(hk);
        if (e != 0) {
            break;
        }
        node = &p->nodes[i];
        from = p->direct ? &p->groups[node->group] : a;
        plat_log("zip %s name %s/%s -> %s", p->direct ? "copy" : "extract",
                 from->logical, node->source, node->dest);
        if (node->dir) {
            e = ensure_dest_dir(node->dest);
            if (e == 0) {
                ctl.nd++;
                zip_upd(hk, node->source, node->dest, ctl.done, ctl.total, ctl.nd,
                        ctl.nt);
            }
        } else {
            e = copy_one_file(from, node->source, NULL, node->dest, node->size, &ctl,
                              node->source);
            if (e == ZIP_SKIP) {
                e = 0;
            }
        }
        if (e != 0) {
            break;
        }
    }
    plat_log_step(started, "zip %s files %s: error %d (%s)",
                  p->direct ? "copy" : "extract", p->direct ? p->parent : a->logical, e,
                  e != 0 ? fs_err_text(e) : "ok");
    if (!p->direct) {
        fs_note_change(p->nodes[0].dest);
    }
    if (hk != NULL && hk->end != NULL) {
        hk->end(hk->ctx);
    }
    return e;
}

/* Only the selected subtree is copied. The shared naming plan still keeps
 * full ZIP entry names, including descendants too long for a UI path. */
static int
copy_plan_cb(void *ctx, const char *name, int dir, int link, unsigned long size,
             unsigned dos_date, unsigned dos_time)
{
    struct ExtractPlan *p;
    const char *rest, *slash;
    char prefix[1024];
    int parent, index, len;

    (void)link;
    (void)dos_date;
    (void)dos_time;
    p = (struct ExtractPlan *)ctx;
    p->err = zip_pump(p->hk);
    if (p->err != 0) {
        return p->err;
    }
    if (!match_prefix(name, p->groups[p->group].inner, &rest) || rest[0] == '\0') {
        return 0;
    }
    parent = p->top;
    slash = rest;
    for (;;) {
        slash = strchr(slash, '/');
        len = slash != NULL ? (int)(slash - name) : (int)strlen(name);
        if (len >= (int)sizeof(prefix)) {
            p->err = ENAMETOOLONG;
            return p->err;
        }
        memcpy(prefix, name, (size_t)len);
        prefix[len] = '\0';
        index = extract_node_add(p, prefix, parent, slash != NULL || dir, size);
        if (index < 0) {
            p->err = ENOMEM;
            return p->err;
        }
        parent = index;
        if (slash == NULL) {
            break;
        }
        slash++;
    }
    if (strlen(p->groups[p->group].logical) + 1 + strlen(name) >= FS_PATH_N) {
        p->long_source = 1;
    }
    return 0;
}

/* A handled result is final. Otherwise the existing copy path runs, keeping
 * ordinary copies and intra-archive operations unchanged. */
static int
copy_zip_names(char *const *srcs, int nsrc, const char *dest_dir,
               char *const *dest_names, int move, FsHooks *hk, int *handled)
{
    struct ExtractPlan plan;
    struct Hit hit;
    struct Arch *a;
    unsigned long started;
    int i, j, e, opened;

    *handled = 0;
    if (move || dest_names != NULL || hk == NULL || hk->rename_names == NULL
        || fs_zip_contains(dest_dir)) {
        return 0;
    }
    for (i = 0; i < nsrc; i++) {
        if (!fs_zip_is_inside(srcs[i])) {
            return 0;
        }
    }
    *handled = 1;
    started = plat_msec();
    plat_log("zip drop name preflight: %d sources -> %s", nsrc, dest_dir);
    extract_plan_init(&plan, dest_dir, hk);
    plan.direct = 1;
    e = 0;
    opened = hk->discover != NULL;
    if (opened) {
        hk->discover(hk->ctx, "Copy", NULL, 0, 0);
    }
    if ((size_t)nsrc > (size_t)-1 / sizeof(*plan.groups)) {
        e = ENOMEM;
    } else {
        plan.groups = (struct Arch *)calloc((size_t)nsrc, sizeof(*plan.groups));
        if (plan.groups == NULL || extract_node_add(&plan, "", -1, 1, 0) < 0) {
            e = ENOMEM;
        } else if (strlen(dest_dir) >= sizeof(plan.nodes[0].dest)) {
            e = ENAMETOOLONG;
        } else {
            strcpy(plan.nodes[0].dest, dest_dir);
        }
    }
    for (i = 0; e == 0 && i < nsrc; i++) {
        a = &plan.groups[i];
        e = open_arch(srcs[i], a);
        if (e != 0) {
            break;
        }
        e = lookup_hit(a, &hit);
        if (e != 0 || !hit.found) {
            if (e == 0) {
                e = ENOENT;
            }
            break;
        }
        plan.group = i;
        plan.top = extract_node_add(&plan, hit.full[0] != '\0' ? hit.full : a->inner, 0,
                                    hit.is_dir, hit.size);
        if (plan.top < 0) {
            e = ENOMEM;
            break;
        }
        if (hit.is_dir) {
            e = zipio_each(a->host, a->pass, copy_plan_cb, &plan);
            if (e != ZIPIO_OK) {
                e = plan.err != 0 ? plan.err : map_io(e);
            }
        }
    }
    if (e == 0) {
        e = extract_plan_map(&plan);
    }
    /* A drop must never replace one of the archives currently being read. */
    for (i = 1; e == 0 && i < plan.n; i++) {
        for (j = 0; j < nsrc; j++) {
            if (plat_pathcasecmp(plan.nodes[i].dest, plan.groups[j].logical) == 0) {
                e = FS_ERR_SELF;
                break;
            }
        }
    }
    if (opened && hk->end != NULL) {
        hk->end(hk->ctx);
    }
    plat_log_step(started, "zip drop name preflight: %d names to rename, error %d (%s)",
                  plan.changed, e, e != 0 ? fs_err_text(e) : "ok");
    if (e == 0 && plan.changed > 0) {
        if (!hk->rename_names(hk->ctx)) {
            e = FS_ERR_CANCEL;
        }
        plat_log("zip drop rename confirmation: %s", e == 0 ? "continue" : "cancel");
    }
    if (e == 0 && (plan.changed > 0 || plan.long_source)) {
        e = extract_plan_run(NULL, &plan, hk);
    } else if (e == 0) {
        *handled = 0;
    }
    extract_plan_free(&plan);
    return e;
}

static int
fs_zip_extract_impl(const char *archive, const char *dest_dir, FsHooks *hk)
{
    struct Arch a;
    struct ExtractPlan plan;
    struct Strs tops;
    struct CopyCtl ctl;
    char folder[FS_PATH_N];
    char src[FS_PATH_N];
    char dest[FS_PATH_N];
    unsigned long bytes, nfiles, ndirs, started;
    int i, e, opened, many;

    if (archive == NULL || dest_dir == NULL || dest_dir[0] == '\0') {
        return EINVAL;
    }
    e = open_arch(archive, &a);
    if (e != 0) {
        return e;
    }
    /* An entry path is not the archive file. */
    if (a.inner[0] != '\0') {
        return EINVAL;
    }
    opened = hk != NULL && hk->discover != NULL;
    if (opened) {
        hk->discover(hk->ctx, "Extract", NULL, 0, 0);
    }
    started = plat_msec();
    plat_log("zip extract name preflight %s -> %s", archive, dest_dir);
    e = extract_plan_build(&a, dest_dir, hk, &plan);
    plat_log_step(started,
                  "zip extract name preflight %s: %d names to rename, error %d (%s)",
                  archive, plan.changed, e, e != 0 ? fs_err_text(e) : "ok");
    if (opened && hk->end != NULL) {
        hk->end(hk->ctx);
    }
    if (e == 0 && plan.changed > 0) {
        if (hk == NULL || hk->rename_names == NULL) {
            e = FS_ERR_BADNAME;
        } else if (!hk->rename_names(hk->ctx)) {
            e = FS_ERR_CANCEL;
        }
        plat_log("zip extract rename confirmation %s: %s", archive,
                 e == 0 ? "continue" : "not accepted");
    }
    if (e != 0 || plan.changed > 0 || plan.long_source) {
        if (e == 0) {
            e = extract_plan_run(&a, &plan, hk);
        }
        extract_plan_free(&plan);
        return e;
    }
    extract_plan_free(&plan);
    e = extract_dir_path(archive, dest_dir, folder, (int)sizeof(folder));
    if (e != 0) {
        return e;
    }
    e = archive_roots(&a, &tops);
    if (e != 0) {
        return e;
    }
    if (tops.n == 0) {
        strs_free(&tops);
        return extract_dir_make(dest_dir, folder);
    }
    for (i = 0; i < tops.n; i++) {
        if (fs_join(src, (int)sizeof(src), archive, tops.v[i]) != 0
            || fs_join(dest, (int)sizeof(dest), folder, tops.v[i]) != 0) {
            strs_free(&tops);
            return ENAMETOOLONG;
        }
        /* Case-insensitive, so DOS cannot replace the archive under another
         * spelling. copy_is_self also refuses a copy into itself. */
        if (plat_pathcasecmp(dest, archive) == 0
            || copy_is_self(src, folder, tops.v[i])) {
            strs_free(&tops);
            return FS_ERR_SELF;
        }
    }
    bytes = 0;
    nfiles = 0;
    ndirs = 0;
    opened = 0;
    e = 0;
    if (hk != NULL && hk->discover != NULL) {
        hk->discover(hk->ctx, "Extract", NULL, 0, 0);
        opened = 1;
    }
    for (i = 0; i < tops.n; i++) {
        if (fs_join(src, (int)sizeof(src), archive, tops.v[i]) != 0) {
            e = ENAMETOOLONG;
            break;
        }
        e = count_src(src, &bytes, &nfiles, &ndirs, hk, "Extract");
        if (e != 0) {
            break;
        }
    }
    if (e != 0) {
        if (opened && hk != NULL && hk->end != NULL) {
            hk->end(hk->ctx);
        }
        strs_free(&tops);
        return e;
    }
    e = extract_dir_make(dest_dir, folder);
    if (e != 0) {
        if (opened && hk != NULL && hk->end != NULL) {
            hk->end(hk->ctx);
        }
        strs_free(&tops);
        return e;
    }
    many = tops.n > 1;
    for (i = 0; i < tops.n && !many; i++) {
        if (tops.isdir[i]) {
            many = 1;
        }
    }
    memset(&ctl, 0, sizeof(ctl));
    ctl.hk = hk;
    ctl.total = bytes > 0 ? bytes : nfiles + ndirs;
    ctl.nt = nfiles + ndirs;
    ctl.many = many;
    if (hk != NULL && hk->begin != NULL) {
        hk->begin(hk->ctx, "Extract", ctl.total);
    }
    started = plat_msec();
    for (i = 0; i < tops.n; i++) {
        if (fs_join(src, (int)sizeof(src), archive, tops.v[i]) != 0) {
            e = ENAMETOOLONG;
            break;
        }
        e = copy_zip_item(src, folder, tops.v[i], &ctl);
        if (e != 0) {
            break;
        }
    }
    plat_log_step(started, "zip extract files %s: error %d (%s)", archive, e,
                  e != 0 ? fs_err_text(e) : "ok");
    fs_note_change(folder);
    if (hk != NULL && hk->end != NULL) {
        hk->end(hk->ctx);
    }
    fs_op_bytes(ctl.done);
    strs_free(&tops);
    return e;
}

int
fs_zip_extract(const char *archive, const char *dest_dir, FsHooks *hk)
{
    unsigned long started;
    int result;

    plat_log("zip extract %s -> %s", archive != NULL ? archive : "(null)",
             dest_dir != NULL ? dest_dir : "(null)");
    fs_op_bytes(0);
    started = plat_msec();
    result = fs_zip_extract_impl(archive, dest_dir, hk);
    plat_log_step(started, "zip extract: error %d (%s)", result,
                  result != 0 ? fs_err_text(result) : "ok");
    if (perf_on()) {
        perf_task(PERF_TASK_FILE, plat_msec() - started, fs_op_byte_count(), "extract");
    }
    return result;
}

static int
delete_one_src(const char *src, struct CopyCtl *c)
{
    struct Arch a;
    struct Strs names;
    char show[FS_PATH_N];
    int i, e, st;

    if (!fs_zip_is_inside(src)) {
        e = host_remove(src, 0);
        if (e == 0) {
            c->nd++;
            zip_upd(c->hk, src, NULL, c->nd, c->nt, c->nd, c->nt);
        }
        return e;
    }
    e = open_arch(src, &a);
    if (e != 0) {
        return e;
    }
    e = collect_under(&a, 1, &names);
    if (e != 0) {
        return e;
    }
    if (names.n == 0) {
        strs_free(&names);
        return ENOENT;
    }
    for (i = 0; i < names.n; i++) {
        if (fs_join(show, (int)sizeof(show), a.logical, names.v[i]) != 0) {
            strncpy(show, names.v[i], sizeof(show) - 1);
            show[sizeof(show) - 1] = '\0';
        }
        c->nd++;
        zip_upd(c->hk, show, NULL, c->nd, c->nt, c->nd, c->nt);
    }
    st = zipio_delete(a.host, a.pass, names.v, names.n);
    strs_free(&names);
    return map_io(st);
}

static int
fs_zip_delete_impl(char *const *srcs, int nsrc, FsHooks *hk)
{
    struct CopyCtl ctl;
    unsigned long bytes, nfiles, ndirs;
    int i, e, opened;

    if (srcs == NULL || nsrc <= 0) {
        return EINVAL;
    }
    bytes = 0;
    nfiles = 0;
    ndirs = 0;
    opened = 0;
    if (hk != NULL && hk->discover != NULL) {
        hk->discover(hk->ctx, "Delete", NULL, 0, 0);
        opened = 1;
    }
    for (i = 0; i < nsrc; i++) {
        e = count_src(srcs[i], &bytes, &nfiles, &ndirs, hk, "Delete");
        if (e != 0) {
            if (opened && hk != NULL && hk->end != NULL) {
                hk->end(hk->ctx);
            }
            return e;
        }
    }
    memset(&ctl, 0, sizeof(ctl));
    ctl.hk = hk;
    ctl.nt = nfiles + ndirs;
    ctl.total = ctl.nt;
    if (hk != NULL && hk->begin != NULL) {
        hk->begin(hk->ctx, "Delete", ctl.nt);
    }
    e = 0;
    for (i = 0; i < nsrc; i++) {
        e = delete_one_src(srcs[i], &ctl);
        if (e != 0) {
            break;
        }
    }
    if (hk != NULL && hk->end != NULL) {
        hk->end(hk->ctx);
    }
    fs_op_bytes(bytes);
    return e;
}

int
fs_zip_delete(char *const *srcs, int nsrc, FsHooks *hk)
{
    unsigned long started;
    int result, i;

    for (i = 0; srcs != NULL && i < nsrc; i++) {
        plat_log("zip %s source %s", "delete", srcs[i]);
    }
    started = plat_msec();
    result = fs_zip_delete_impl(srcs, nsrc, hk);
    plat_log_step(started, "zip %s: %d sources, error %d (%s)", "delete", nsrc, result,
                  result != 0 ? fs_err_text(result) : "ok");
    return result;
}

int
fs_zip_mkdir(const char *dir, const char *name)
{
    struct Arch a;
    char path[FS_PATH_N], dname[1024];
    int e, st;

    if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
        return -1;
    }
    if (fs_exists(path)) {
        return EEXIST;
    }
    e = open_arch(path, &a);
    if (e != 0) {
        return e;
    }
    if (a.inner[0] == '\0') {
        return EINVAL;
    }
    if (as_dir(dname, (int)sizeof(dname), a.inner) != 0) {
        return FS_ERR_BADNAME;
    }
    st = zipio_write(a.host, a.pass, dname, "", 0);
    return map_io(st);
}

static int
rename_tree(struct Arch *src, const char *full_or_inner, struct Arch *dst)
{
    struct Strs kids;
    char neu[1024], dname[1024], tmp_l[FS_PATH_N], tmp_h[PLAT_PATH_N];
    const char *rest;
    int i, e, st, same;

    same = same_entry(src->inner, dst->inner);
    e = collect_under(src, 1, &kids);
    if (e != 0) {
        return e;
    }
    if (kids.n == 0 && full_or_inner != NULL && full_or_inner[0] != '\0') {
        e = strs_add(&kids, full_or_inner, 0, 0);
        if (e != 0) {
            strs_free(&kids);
            return e;
        }
    }
    for (i = 0; i < kids.n; i++) {
        if (!match_prefix(kids.v[i], src->inner, &rest)) {
            rest = "";
        }
        if (join2(neu, (int)sizeof(neu), dst->inner, rest) != 0) {
            strs_free(&kids);
            return ENAMETOOLONG;
        }
        if (kids.isdir[i]) {
            if (as_dir(dname, (int)sizeof(dname), neu) != 0) {
                strs_free(&kids);
                return FS_ERR_BADNAME;
            }
            st = zipio_write(dst->host, dst->pass, dname, "", 0);
            e = map_io(st);
        } else {
            e = make_temp(tmp_l, (int)sizeof(tmp_l), tmp_h, (int)sizeof(tmp_h));
            if (e == 0) {
                st = zipio_extract(src->host, src->pass, kids.v[i], tmp_h);
                if (st == ZIPIO_OK) {
                    st = zipio_write_file(dst->host, dst->pass, neu, tmp_h);
                }
                unlink(tmp_h);
                e = map_io(st);
            }
        }
        if (e != 0) {
            strs_free(&kids);
            return e;
        }
    }
    if (!same) {
        st = zipio_delete(src->host, src->pass, kids.v, kids.n);
        e = map_io(st);
    }
    strs_free(&kids);
    return e;
}

int
fs_zip_rename(const char *src, const char *new_name)
{
    struct Arch a, dst;
    struct Hit hit;
    char parent[FS_PATH_N], dest[FS_PATH_N], base[FS_PATH_N];
    char tmp_l[FS_PATH_N], tmp_h[PLAT_PATH_N];
    unsigned long started;
    int e, st, same;
    const char *old_inner;

    if (fs_parent(src, parent, (int)sizeof(parent)) != 0
        || fs_join(dest, (int)sizeof(dest), parent, new_name) != 0) {
        return -1;
    }
    fs_basename(src, base, (int)sizeof(base));
    if (strcmp(base, new_name) == 0) {
        return 0;
    }
    if (plat_pathcasecmp(src, dest) != 0 && fs_exists(dest)) {
        return EEXIST;
    }
    e = open_arch(src, &a);
    if (e != 0) {
        return e;
    }
    e = open_arch(dest, &dst);
    if (e != 0) {
        return e;
    }
    e = lookup_hit(&a, &hit);
    if (e != 0) {
        return e;
    }
    if (!hit.found) {
        return ENOENT;
    }
    if (hit.is_dir) {
        old_inner = a.inner;
    } else if (hit.full[0] != '\0') {
        old_inner = hit.full;
    } else {
        old_inner = a.inner;
    }
    started = plat_msec();
    st = zipio_rename_prefix(a.host, old_inner, dst.inner, NULL);
    if (st == ZIPIO_OK) {
        return 0;
    }
    if (st != ZIPIO_METHOD) {
        return map_io(st);
    }
    log_rename_copy(started, src, dest, st);
    if (hit.is_dir) {
        return rename_tree(&a, hit.full, &dst);
    }
    if (hit.full[0] == '\0') {
        strncpy(hit.full, a.inner, sizeof(hit.full) - 1);
    }
    same = same_entry(hit.full, dst.inner);
    e = make_temp(tmp_l, (int)sizeof(tmp_l), tmp_h, (int)sizeof(tmp_h));
    if (e != 0) {
        return e;
    }
    st = zipio_extract(a.host, a.pass, hit.full, tmp_h);
    if (st == ZIPIO_OK) {
        st = zipio_write_file(dst.host, dst.pass, dst.inner, tmp_h);
    }
    unlink(tmp_h);
    e = map_io(st);
    if (e != 0) {
        return e;
    }
    if (!same) {
        return remove_zip_path(src);
    }
    return 0;
}

/* Stem of the item, then .ZIP. NOTES.TXT and a folder NOTES are NOTES.ZIP. */
static int
compress_name(const char *src, char *name, int n)
{
    char base[FS_PATH_N], parent[FS_PATH_N];
    char *dot;
    int stem;

    if (name == NULL || n < 6) {
        return FS_ERR_BADNAME;
    }
    fs_basename(src, base, (int)sizeof(base));
    if (base[0] == '\0') {
        return FS_ERR_BADNAME;
    }
    dot = strrchr(base, '.');
    if (dot != NULL && dot != base && dot[1] != '\0') {
        *dot = '\0';
    }
    stem = (int)strlen(base);
    if (stem + 5 > n) {
        return FS_ERR_BADNAME;
    }
    memcpy(name, base, (size_t)stem);
    memcpy(name + stem, ".ZIP", 5);
    if (fs_parent(src, parent, sizeof(parent)) != 0 || !fs_valid_name(parent, name)) {
        return FS_ERR_BADNAME;
    }
    return 0;
}

int
fs_zip_compress_dest(const char *src, char *out, int n)
{
    char parent[FS_PATH_N];
    char name[FS_NAME_N];
    int e;

    if (src == NULL || src[0] == '\0' || out == NULL || n < 2) {
        return EINVAL;
    }
    e = compress_name(src, name, (int)sizeof(name));
    if (e != 0) {
        return e;
    }
    if (fs_parent(src, parent, (int)sizeof(parent)) != 0) {
        return ENAMETOOLONG;
    }
    if (parent[0] == '\0') {
        return EINVAL;
    }
    if (fs_join(out, n, parent, name) != 0) {
        return ENAMETOOLONG;
    }
    return 0;
}

static void
progress_end(FsHooks *hk)
{
    if (hk != NULL && hk->end != NULL) {
        hk->end(hk->ctx);
    }
}

/* Copy the bytes. A failed write removes a partial dest.
 * c == NULL copies without moving the bar (a merge into the temp zip,
 * or the backup taken before the destination is replaced). When c is
 * set, done is how many of this file's bytes have landed. */
static int
copy_host_bytes(const char *src_logical, const char *dest_logical, struct CopyCtl *c,
                const char *show_src)
{
    char hs[PLAT_PATH_N], hd[PLAT_PATH_N];
    char buf[4096];
    const char *from;
    unsigned long shown, scale;
    int in, out, nread, nwrite, off, e, blocked;

    e = plat_host_path(src_logical, hs, (int)sizeof(hs));
    if (e != 0) {
        return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
    }
    e = plat_host_path(dest_logical, hd, (int)sizeof(hd));
    if (e != 0) {
        return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
    }
    shown = 0;
    scale = 1;
    blocked = 0;
    from = show_src != NULL ? show_src : dest_logical;
    if (c != NULL) {
        scale = host_size(src_logical);
        if (scale == 0) {
            scale = 1;
        }
        zip_upd(c->hk, from, dest_logical, 0, scale, c->nd, c->nt);
    }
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
    if (c != NULL) {
        zip_block(c->hk, 1, scale);
        blocked = 1;
    }
    e = 0;
    for (;;) {
        if (c != NULL && zip_pump(c->hk) != 0) {
            e = FS_ERR_CANCEL;
            break;
        }
        nread = (int)read(in, buf, sizeof(buf));
        if (nread < 0) {
            e = errno ? errno : EIO;
            break;
        }
        if (nread == 0) {
            break;
        }
        off = 0;
        while (off < nread) {
            nwrite = (int)write(out, buf + off, (size_t)(nread - off));
            if (nwrite <= 0) {
                e = errno ? errno : ENOSPC;
                break;
            }
            off += nwrite;
            if (c != NULL) {
                shown += (unsigned long)nwrite;
                zip_upd(c->hk, from, dest_logical, shown, scale, c->nd, c->nt);
            }
        }
        if (e != 0) {
            break;
        }
    }
    close(in);
    close(out);
    if (blocked) {
        zip_block(c->hk, 0, scale);
    }
    if (e != 0) {
        unlink(hd);
    }
    return e;
}

/* Unused ~Z#####.ZIP in dir, the folder that will hold the archive. */
static int
make_temp_zip(const char *dir, const char *avoid, char *logical, int n, char *host,
              int hn)
{
    char zname[16];
    int i;

    if (dir == NULL || dir[0] == '\0') {
        dir = "C:/";
    }
    for (i = 0; i < 1000; i++) {
        sprintf(zname, "~Z%05d.ZIP", i);
        if (fs_join(logical, n, dir, zname) != 0) {
            return ENAMETOOLONG;
        }
        if (avoid != NULL && plat_pathcasecmp(logical, avoid) == 0) {
            continue;
        }
        if (fs_exists(logical)) {
            continue;
        }
        if (plat_host_path(logical, host, hn) != 0) {
            return FS_ERR_SANDBOX;
        }
        return 0;
    }
    return EEXIST;
}

/* Folder that holds the finished archive file. A path inside a zip uses
 * the folder that holds the outer archive. */
static int
zip_place_dir(const char *dest, char *dir, int n)
{
    char arch[FS_PATH_N], inner[FS_PATH_N];
    const char *file;

    if (dest == NULL || dest[0] == '\0' || dir == NULL || n < 4) {
        return EINVAL;
    }
    file = dest;
    if (fs_zip_split(dest, arch, (int)sizeof(arch), inner, (int)sizeof(inner))
        && inner[0] != '\0') {
        file = arch;
    }
    if (fs_parent(file, dir, n) != 0 || dir[0] == '\0') {
        return EINVAL;
    }
    return 0;
}

static int
host_rename(const char *from_logical, const char *to_logical)
{
    char hs[PLAT_PATH_N], hd[PLAT_PATH_N];
    int e;

    e = plat_host_path(from_logical, hs, (int)sizeof(hs));
    if (e != 0) {
        return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
    }
    e = plat_host_path(to_logical, hd, (int)sizeof(hd));
    if (e != 0) {
        return e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
    }
    if (rename(hs, hd) != 0) {
        return errno ? errno : EIO;
    }
    return 0;
}

static int
same_folder(const char *a, const char *b)
{
    char pa[FS_PATH_N], pb[FS_PATH_N];

    if (a == NULL || b == NULL) {
        return 0;
    }
    if (fs_parent(a, pa, (int)sizeof(pa)) != 0
        || fs_parent(b, pb, (int)sizeof(pb)) != 0) {
        return 0;
    }
    return plat_pathcasecmp(pa, pb) == 0;
}

/* Copy the session password onto another archive path. The string is
 * saved first: the table holds 8 paths, and a new path reuses slot 0. */
static int
remember_pass(const char *from, const char *to, char *saved, int n)
{
    int slot;

    if (saved == NULL || n < 2) {
        return 0;
    }
    saved[0] = '\0';
    slot = pass_find(from, 0);
    if (slot < 0) {
        return 0;
    }
    strncpy(saved, g_pass[slot].pass, (size_t)(n - 1));
    saved[n - 1] = '\0';
    fs_zip_set_password(to, saved);
    return 1;
}

static void
restore_pass(const char *arch, const char *saved)
{
    if (saved == NULL || saved[0] == '\0') {
        return;
    }
    if (!fs_zip_have_password(arch)) {
        fs_zip_set_password(arch, saved);
    }
}

static void
pass_forget(const char *arch)
{
    int slot;

    slot = pass_find(arch, 0);
    if (slot >= 0) {
        g_pass[slot].used = 0;
        g_pass[slot].pass[0] = '\0';
    }
}

/* Put a finished temp archive at dest. A temp already in that folder is
 * renamed into place. A temp in another folder is copied, and only that
 * copy moves the bar. The previous file is restored when the place stops
 * short. The backup does not move the bar. nd stays the count from the fill. */
static int
install_zip(const char *temp_logical, const char *dest_logical, struct CopyCtl *c,
            const char *show_src)
{
    char backup_l[FS_PATH_N], backup_h[PLAT_PATH_N];
    char parent[FS_PATH_N];
    int had, e;

    if (fs_is_dir(dest_logical)) {
        return EISDIR;
    }
    had = fs_exists(dest_logical);
    plat_log("zip compress place %s -> %s",
             temp_logical != NULL ? temp_logical : "(null)",
             dest_logical != NULL ? dest_logical : "(null)");
    backup_l[0] = '\0';
    backup_h[0] = '\0';
    if (fs_parent(dest_logical, parent, (int)sizeof(parent)) != 0) {
        return EINVAL;
    }
    if (same_folder(temp_logical, dest_logical)) {
        if (had) {
            e = make_temp_zip(parent, temp_logical, backup_l, (int)sizeof(backup_l),
                              backup_h, (int)sizeof(backup_h));
            if (e != 0) {
                return e;
            }
            e = host_rename(dest_logical, backup_l);
            if (e != 0) {
                return e;
            }
        }
        e = host_rename(temp_logical, dest_logical);
        if (e != 0 && !had) {
            return copy_host_bytes(temp_logical, dest_logical, c, show_src);
        }
        if (e != 0) {
            if (host_rename(backup_l, dest_logical) != 0) {
                copy_host_bytes(backup_l, dest_logical, NULL, NULL);
                unlink(backup_h);
            }
            return e;
        }
        if (had) {
            unlink(backup_h);
        }
        return 0;
    }
    if (had) {
        e = make_temp_zip(parent, temp_logical, backup_l, (int)sizeof(backup_l),
                          backup_h, (int)sizeof(backup_h));
        if (e != 0) {
            return e;
        }
        e = copy_host_bytes(dest_logical, backup_l, NULL, NULL);
        if (e != 0) {
            unlink(backup_h);
            return e;
        }
    }
    e = copy_host_bytes(temp_logical, dest_logical, c, show_src);
    if (e != 0) {
        if (had) {
            copy_host_bytes(backup_l, dest_logical, NULL, NULL);
            unlink(backup_h);
        }
        return e;
    }
    if (had) {
        unlink(backup_h);
    }
    return 0;
}

/* Fills the temp zip. On success the window stays open so the caller
 * can place that zip at the destination. On failure the window closes. */
static int
compress_fill(char **use, int nuse, const char *dest, FsHooks *hk, struct CopyCtl *ctl)
{
    unsigned long bytes, nfiles, ndirs, started;
    char base[FS_PATH_N];
    int i, e, opened;

    bytes = 0;
    nfiles = 0;
    ndirs = 0;
    opened = 0;
    memset(ctl, 0, sizeof(*ctl));
    ctl->hk = hk;
    if (hk != NULL && hk->discover != NULL) {
        hk->discover(hk->ctx, "Compress", NULL, 0, 0);
        opened = 1;
    }
    for (i = 0; i < nuse; i++) {
        e = count_src(use[i], &bytes, &nfiles, &ndirs, hk, "Compress");
        if (e != 0) {
            if (opened) {
                progress_end(hk);
            }
            return e;
        }
    }
    ctl->total = bytes > 0 ? bytes : nfiles + ndirs;
    ctl->nt = nfiles + ndirs;
    ctl->many = 1;
    /* Merge already chose this zip. Same names are replaced. */
    ctl->policy = FS_OW_YES_ALL;
    ctl->move = 0;
    if (hk != NULL && hk->begin != NULL) {
        hk->begin(hk->ctx, "Compress", ctl->total);
    }
    started = plat_msec();
    e = 0;
    for (i = 0; i < nuse; i++) {
        e = dest_base_of(NULL, 0, use[i], base, (int)sizeof(base));
        if (e != 0) {
            break;
        }
        if (fs_zip_is_inside(use[i])) {
            e = copy_zip_item(use[i], dest, base, ctl);
        } else {
            e = copy_host_item(use[i], dest, base, 0, 1, ctl);
        }
        if (e != 0) {
            break;
        }
    }
    plat_log_step(started, "zip compress files %s: error %d (%s)", dest, e,
                  e != 0 ? fs_err_text(e) : "ok");
    if (e != 0) {
        progress_end(hk);
    }
    return e;
}

static int
compress_host(char **use, int nuse, const char *dest, int replace, const char *password,
              FsHooks *hk)
{
    struct CopyCtl ctl;
    char tmp_l[FS_PATH_N], tmp_h[PLAT_PATH_N];
    char place[FS_PATH_N];
    char saved_pass[ZIP_PASS_LEN];
    const char *pw;
    int e, st, copied_pass, merged, set_pw;

    /* Merge keeps the archive's password. A new or replaced archive
     * uses this one. compress_fill opens the temp through that table. */
    pw = (password != NULL && password[0] != '\0') ? password : NULL;
    e = zip_place_dir(dest, place, (int)sizeof(place));
    if (e != 0) {
        return e;
    }
    e = make_temp_zip(place, dest, tmp_l, (int)sizeof(tmp_l), tmp_h,
                      (int)sizeof(tmp_h));
    if (e != 0) {
        return e;
    }
    copied_pass = 0;
    set_pw = 0;
    saved_pass[0] = '\0';
    merged = !replace && fs_exists(dest);
    if (merged) {
        /* The window is not open yet. This copy must not move a bar. */
        e = copy_host_bytes(dest, tmp_l, NULL, NULL);
        if (e == 0) {
            copied_pass =
                remember_pass(dest, tmp_l, saved_pass, (int)sizeof(saved_pass));
        }
    } else {
        st = zipio_create(tmp_h, pw);
        e = map_io(st);
        if (e == 0 && pw != NULL) {
            fs_zip_set_password(tmp_l, pw);
            set_pw = 1;
        }
    }
    if (e != 0) {
        if (set_pw) {
            pass_forget(tmp_l);
        }
        unlink(tmp_h);
        return e;
    }
    e = compress_fill(use, nuse, tmp_l, hk, &ctl);
    if (copied_pass) {
        pass_forget(tmp_l);
        restore_pass(dest, saved_pass);
    }
    if (set_pw) {
        pass_forget(tmp_l);
    }
    if (e != 0) {
        fs_op_bytes(ctl.done);
        unlink(tmp_h);
        return e;
    }
    e = install_zip(tmp_l, dest, &ctl, use[0]);
    progress_end(hk);
    unlink(tmp_h);
    /* The password encrypted the temp archive. Do not keep it on dest.
     * Drop a password already cached for this path, including an empty
     * one from an earlier open, so the next open asks. Merge leaves
     * the archive's session password. */
    if (e == 0 && !merged) {
        pass_forget(dest);
    }
    fs_op_bytes(ctl.done);
    return e;
}

static int
compress_nested(char **use, int nuse, const char *dest, int replace,
                const char *password, FsHooks *hk)
{
    struct Arch dst;
    struct CopyCtl ctl;
    struct ProgTick tick;
    char tmp_l[FS_PATH_N], tmp_h[PLAT_PATH_N];
    char place[FS_PATH_N];
    const char *pw;
    unsigned long span;
    int e, st, existed, set_pw;

    /* The password stays on the temp archive. Keying it to dest would
     * replace the outer archive's session password. */
    pw = (password != NULL && password[0] != '\0') ? password : NULL;
    set_pw = 0;
    e = open_arch(dest, &dst);
    if (e != 0) {
        return e;
    }
    existed = fs_exists(dest);
    if (existed && fs_is_dir(dest)) {
        return EISDIR;
    }
    e = zip_place_dir(dest, place, (int)sizeof(place));
    if (e != 0) {
        return e;
    }
    e = make_temp_zip(place, NULL, tmp_l, (int)sizeof(tmp_l), tmp_h,
                      (int)sizeof(tmp_h));
    if (e != 0) {
        return e;
    }
    if (existed && !replace) {
        st = zipio_extract(dst.host, dst.pass, dst.inner, tmp_h);
        if (st != ZIPIO_OK) {
            unlink(tmp_h);
            return map_io(st);
        }
        st = zipio_probe(tmp_h, NULL);
        if (st != ZIPIO_OK) {
            unlink(tmp_h);
            return map_io(st);
        }
    } else {
        st = zipio_create(tmp_h, pw);
        if (st != ZIPIO_OK) {
            unlink(tmp_h);
            return map_io(st);
        }
        if (pw != NULL) {
            fs_zip_set_password(tmp_l, pw);
            set_pw = 1;
        }
    }
    e = compress_fill(use, nuse, tmp_l, hk, &ctl);
    if (set_pw) {
        pass_forget(tmp_l);
    }
    if (e != 0) {
        fs_op_bytes(ctl.done);
        unlink(tmp_h);
        return e;
    }
    /* The temp zip's compressed size is not known until this write.
     * Show that file on its own, and leave the window up through it. */
    span = host_size(tmp_l);
    tick_arm(&tick, &ctl, dest, dest, span, 1);
    zip_upd(ctl.hk, dest, dest, 0, span > 0 ? span : 1, ctl.nd, ctl.nt);
    zip_block(hk, 1, span);
    st = zipio_write_file_tick(dst.host, dst.pass, dst.inner, tmp_h, prog_tick, &tick);
    zip_block(hk, 0, span);
    unlink(tmp_h);
    progress_end(hk);
    fs_op_bytes(ctl.done);
    return map_io(st);
}

static int
fs_zip_compress_at_impl(char *const *srcs, int nsrc, const char *dest_path, int replace,
                        const char *password, FsHooks *hk)
{
    char dest[FS_PATH_N];
    char base[FS_PATH_N];
    char **use;
    struct Arch gate;
    int nuse, i, e, len;

    use = NULL;
    if (srcs == NULL || nsrc <= 0 || nsrc > FS_MAX_ENTRIES || dest_path == NULL
        || dest_path[0] == '\0') {
        return EINVAL;
    }
    len = (int)strlen(dest_path);
    if (len + 1 > (int)sizeof(dest)) {
        return ENAMETOOLONG;
    }
    memcpy(dest, dest_path, (size_t)len + 1);
    use = (char **)malloc((size_t)nsrc * sizeof(*use));
    if (use == NULL) {
        return ENOMEM;
    }
    nuse = 0;
    for (i = 0; i < nsrc; i++) {
        if (srcs[i] == NULL || srcs[i][0] == '\0') {
            continue;
        }
        if (plat_pathcasecmp(srcs[i], dest) == 0) {
            continue;
        }
        use[nuse++] = srcs[i];
    }
    if (nuse == 0) {
        free(use);
        return FS_ERR_SELF;
    }
    for (i = 0; i < nuse; i++) {
        e = dest_base_of(NULL, 0, use[i], base, (int)sizeof(base));
        if (e != 0) {
            free(use);
            return e;
        }
        if (copy_is_self(use[i], dest, base)) {
            free(use);
            return FS_ERR_SELF;
        }
    }
    if (fs_is_dir(dest)) {
        free(use);
        return EISDIR;
    }
    if (!fs_zip_is_inside(dest) && fs_exists(dest) && !replace) {
        e = open_arch(dest, &gate);
        if (e != 0) {
            free(use);
            return e;
        }
    }
    if (fs_zip_is_inside(dest)) {
        e = compress_nested(use, nuse, dest, replace, password, hk);
    } else {
        e = compress_host(use, nuse, dest, replace, password, hk);
    }
    free(use);
    return e;
}

int
fs_zip_compress_password(char *const *srcs, int nsrc, const char *dest_path,
                         int replace, const char *password, FsHooks *hk)
{
    unsigned long started;
    int result;
    const char *mark;

    mark = (password != NULL && password[0] != '\0') ? ", encrypted" : "";
    plat_log("zip compress %d sources -> %s (%s%s)", nsrc,
             dest_path != NULL ? dest_path : "(null)", replace ? "replace" : "merge",
             mark);
    fs_op_bytes(0);
    started = plat_msec();
    result = fs_zip_compress_at_impl(srcs, nsrc, dest_path, replace, password, hk);
    plat_log_step(started, "zip compress: error %d (%s)", result,
                  result != 0 ? fs_err_text(result) : "ok");
    if (perf_on()) {
        perf_task(PERF_TASK_FILE, plat_msec() - started, fs_op_byte_count(),
                  "compress");
    }
    return result;
}

int
fs_zip_compress_at(char *const *srcs, int nsrc, const char *dest_path, int replace,
                   FsHooks *hk)
{
    return fs_zip_compress_password(srcs, nsrc, dest_path, replace, NULL, hk);
}

int
fs_zip_compress(char *const *srcs, int nsrc, int replace, FsHooks *hk)
{
    char dest[FS_PATH_N];
    int e;
    unsigned long started;

    started = plat_msec();
    if (srcs == NULL || nsrc <= 0 || nsrc > FS_MAX_ENTRIES) {
        plat_log_step(started, "zip compress: error %d (%s)", EINVAL,
                      fs_err_text(EINVAL));
        if (perf_on()) {
            perf_task(PERF_TASK_FILE, plat_msec() - started, 0, "compress");
        }
        return EINVAL;
    }
    e = fs_zip_compress_dest(srcs[0], dest, (int)sizeof(dest));
    if (e != 0) {
        plat_log_step(started, "zip compress destination: error %d (%s)", e,
                      fs_err_text(e));
        if (perf_on()) {
            perf_task(PERF_TASK_FILE, plat_msec() - started, 0, "compress");
        }
        return e;
    }
    return fs_zip_compress_at(srcs, nsrc, dest, replace, hk);
}
