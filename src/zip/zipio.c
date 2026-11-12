#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "zip.h"
#include "zip/zipio.h"
#include "platform/plat.h"

/* Signed 32-bit seek. DJGPP fseek/ftell use a 32-bit long. */
#define SEEK_MAX 2147483647UL

#define EOCD_SIG  0x06054b50UL
#define CEN_SIG   0x02014b50UL
#define LOC_SIG   0x04034b50UL
#define Z64_SIG   0x07064b50UL
#define AES_EXTRA 0x9901U
#define ZIP64_EXTRA 0x0001U

static unsigned long
ru16(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8);
}

static unsigned long
ru32(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8)
        | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static int
map_err(int e)
{
    if (e == 0) {
        return ZIPIO_OK;
    }
    if (e == ZIP_EPASSWD) {
        return ZIPIO_PASSWORD;
    }
    if (e == ZIP_ENOSUP64 || e == ZIP_EFSEEK) {
        return ZIPIO_SEEK;
    }
    if (e == ZIP_EOOMEM || e == ZIP_EMEMNOALLOC) {
        return ZIPIO_NOMEM;
    }
    if (e == ZIP_ENOENT || e == ZIP_EINVIDX) {
        return ZIPIO_NOTFOUND;
    }
    if (e == ZIP_EINVENTNAME || e == ZIP_EINVZIPNAME) {
        return ZIPIO_BADNAME;
    }
    if (e == ZIP_EFWRITE || e == ZIP_EWRTENT || e == ZIP_EWRTHDR) {
        return ZIPIO_NOSPACE;
    }
    if (e == ZIP_ERINIT || e == ZIP_ENOFILE || e == ZIP_ENOHDR) {
        return ZIPIO_NOTZIP;
    }
    return ZIPIO_IO;
}

static int
too_big(unsigned long long v)
{
    return v > (unsigned long long)SEEK_MAX;
}

/* Uncomplemented CRC, the form PKWARE key updates use. */
static unsigned long g_crc[256];
static int g_crc_ready;

static void
crc_init(void)
{
    unsigned long c;
    int n, k;

    if (g_crc_ready) {
        return;
    }
    for (n = 0; n < 256; n++) {
        c = (unsigned long)n;
        for (k = 0; k < 8; k++) {
            if (c & 1UL) {
                c = 0xEDB88320UL ^ (c >> 1);
            } else {
                c >>= 1;
            }
        }
        g_crc[n] = c;
    }
    g_crc_ready = 1;
}

static unsigned long
crc_raw(unsigned long crc, unsigned char b)
{
    return g_crc[(crc ^ b) & 0xff] ^ (crc >> 8);
}

static int
pkware_check(const char *host, unsigned long local_ofs, unsigned long flags,
             unsigned long crc, unsigned long dostime, const char *password)
{
    FILE *fp;
    unsigned char hdr[30];
    unsigned char enc[12];
    unsigned long keys[3];
    unsigned long name_len, extra_len;
    unsigned char expect, got;
    int i;
    const char *pw;

    crc_init();
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    if (fseek(fp, (long)local_ofs, SEEK_SET) != 0
        || fread(hdr, 1, 30, fp) != 30
        || ru32(hdr) != LOC_SIG) {
        fclose(fp);
        return 0;
    }
    name_len = ru16(hdr + 26);
    extra_len = ru16(hdr + 28);
    if (fseek(fp, (long)(name_len + extra_len), SEEK_CUR) != 0
        || fread(enc, 1, 12, fp) != 12) {
        fclose(fp);
        return 0;
    }
    fclose(fp);

    keys[0] = 305419896UL;
    keys[1] = 591751049UL;
    keys[2] = 878082192UL;
    pw = password != NULL ? password : "";
    while (*pw) {
        keys[0] = crc_raw(keys[0], (unsigned char)*pw);
        keys[1] = keys[1] + (keys[0] & 0xffUL);
        keys[1] = keys[1] * 134775813UL + 1UL;
        keys[2] = crc_raw(keys[2], (unsigned char)(keys[1] >> 24));
        pw++;
    }
    for (i = 0; i < 12; i++) {
        unsigned int temp;
        unsigned char dec;
        temp = (unsigned int)((keys[2] | 2UL) & 0xffffUL);
        dec = (unsigned char)(enc[i] ^ (unsigned char)((temp * (temp ^ 1)) >> 8));
        keys[0] = crc_raw(keys[0], dec);
        keys[1] = keys[1] + (keys[0] & 0xffUL);
        keys[1] = keys[1] * 134775813UL + 1UL;
        keys[2] = crc_raw(keys[2], (unsigned char)(keys[1] >> 24));
        got = dec;
    }
    if (flags & 8UL) {
        expect = (unsigned char)((dostime >> 8) & 0xffUL);
    } else {
        expect = (unsigned char)((crc >> 24) & 0xffUL);
    }
    return got == expect;
}

struct Scan {
    int encrypted;
    int have_file;
    unsigned long local_ofs;
    unsigned long flags;
    unsigned long crc;
    unsigned long dostime;
};

static int
extra_bad(const unsigned char *extra, unsigned long n, unsigned long method,
          unsigned long comp, unsigned long uncomp, unsigned long *local_fix)
{
    unsigned long i, id, sz;
    unsigned long skip;

    i = 0;
    while (i + 4 <= n) {
        id = ru16(extra + i);
        sz = ru16(extra + i + 2);
        if (i + 4 + sz > n) {
            return ZIPIO_NOTZIP;
        }
        if (id == AES_EXTRA || method == 99UL) {
            return ZIPIO_AES;
        }
        if (id == ZIP64_EXTRA) {
            skip = 0;
            if (uncomp == 0xFFFFFFFFUL) {
                skip += 8;
            }
            if (comp == 0xFFFFFFFFUL) {
                skip += 8;
            }
            if (skip + 8 <= sz) {
                unsigned long long off;
                const unsigned char *q;
                q = extra + i + 4 + skip;
                off = (unsigned long long)ru32(q)
                    | ((unsigned long long)ru32(q + 4) << 32);
                if (too_big(off)) {
                    return ZIPIO_SEEK;
                }
                if (local_fix != NULL) {
                    *local_fix = (unsigned long)off;
                }
            } else if (uncomp == 0xFFFFFFFFUL || comp == 0xFFFFFFFFUL) {
                unsigned long long v;
                const unsigned char *q;
                if (sz < 8) {
                    return ZIPIO_SEEK;
                }
                q = extra + i + 4;
                v = (unsigned long long)ru32(q)
                    | ((unsigned long long)ru32(q + 4) << 32);
                if (too_big(v)) {
                    return ZIPIO_SEEK;
                }
            }
        }
        i += 4 + sz;
    }
    if (method == 99UL) {
        return ZIPIO_AES;
    }
    return ZIPIO_OK;
}

static int
scan_archive(const char *host, struct Scan *sc)
{
    FILE *fp;
    struct stat st;
    unsigned char tail[22 + 65535];
    unsigned char hdr[46];
    unsigned char *extra;
    long size, back, pos, cd_off, comment;
    unsigned long entries, cd_size, off, i;

    memset(sc, 0, sizeof(*sc));
    if (host == NULL || stat(host, &st) != 0) {
        return ZIPIO_NOTZIP;
    }
    if (!S_ISREG(st.st_mode)) {
        return ZIPIO_NOTZIP;
    }
    if (st.st_size < 22 || too_big((unsigned long long)st.st_size)) {
        return st.st_size < 22 ? ZIPIO_NOTZIP : ZIPIO_SEEK;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return ZIPIO_IO;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return ZIPIO_SEEK;
    }
    size = ftell(fp);
    if (size < 22 || too_big((unsigned long long)size)) {
        fclose(fp);
        return size < 22 ? ZIPIO_NOTZIP : ZIPIO_SEEK;
    }
    back = size < (long)sizeof(tail) ? size : (long)sizeof(tail);
    if (fseek(fp, size - back, SEEK_SET) != 0
        || fread(tail, 1, (size_t)back, fp) != (size_t)back) {
        fclose(fp);
        return ZIPIO_IO;
    }
    pos = -1;
    for (i = (unsigned long)back - 22; (long)i >= 0; i--) {
        if (ru32(tail + i) == EOCD_SIG) {
            comment = (long)ru16(tail + i + 20);
            if ((long)i + 22 + comment == back) {
                pos = (long)i;
                break;
            }
        }
        if (i == 0) {
            break;
        }
    }
    if (pos < 0) {
        fclose(fp);
        return ZIPIO_NOTZIP;
    }
    if (pos >= 20 && ru32(tail + pos - 20) == Z64_SIG) {
        unsigned long long zoff;
        zoff = (unsigned long long)ru32(tail + pos - 12)
            | ((unsigned long long)ru32(tail + pos - 8) << 32);
        if (too_big(zoff)) {
            fclose(fp);
            return ZIPIO_SEEK;
        }
    }
    entries = ru16(tail + pos + 10);
    cd_size = ru32(tail + pos + 12);
    off = ru32(tail + pos + 16);
    if (too_big(cd_size) || too_big(off)) {
        fclose(fp);
        return ZIPIO_SEEK;
    }
    if (ru16(tail + pos + 4) != 0 || ru16(tail + pos + 6) != 0) {
        fclose(fp);
        return ZIPIO_IO;
    }
    cd_off = (long)off;
    extra = NULL;
    for (i = 0; i < entries; i++) {
        unsigned long method, flags, namelen, extralen, comlen, local, comp, uncomp;
        unsigned long fixed;
        int bad;

        if (fseek(fp, cd_off, SEEK_SET) != 0 || fread(hdr, 1, 46, fp) != 46) {
            fclose(fp);
            free(extra);
            return ZIPIO_IO;
        }
        if (ru32(hdr) != CEN_SIG) {
            fclose(fp);
            free(extra);
            return ZIPIO_NOTZIP;
        }
        flags = ru16(hdr + 8);
        method = ru16(hdr + 10);
        comp = ru32(hdr + 20);
        uncomp = ru32(hdr + 24);
        namelen = ru16(hdr + 28);
        extralen = ru16(hdr + 30);
        comlen = ru16(hdr + 32);
        local = ru32(hdr + 42);
        /* 0xFFFFFFFF is the ZIP64 sentinel, not a literal size. */
        if ((comp != 0xFFFFFFFFUL && too_big(comp))
            || (uncomp != 0xFFFFFFFFUL && too_big(uncomp))
            || (local != 0xFFFFFFFFUL && too_big(local))) {
            fclose(fp);
            free(extra);
            return ZIPIO_SEEK;
        }
        if (flags & 0x40UL) {
            fclose(fp);
            free(extra);
            return ZIPIO_AES;
        }
        fixed = local;
        /* Central order is name, extra, comment. */
        if (namelen > 0 && fseek(fp, (long)namelen, SEEK_CUR) != 0) {
            fclose(fp);
            free(extra);
            return ZIPIO_IO;
        }
        if (extralen > 0) {
            unsigned char *grow;
            grow = (unsigned char *)realloc(extra, extralen);
            if (grow == NULL) {
                fclose(fp);
                free(extra);
                return ZIPIO_NOMEM;
            }
            extra = grow;
            if (fread(extra, 1, extralen, fp) != extralen) {
                fclose(fp);
                free(extra);
                return ZIPIO_IO;
            }
            bad = extra_bad(extra, extralen, method, comp, uncomp, &fixed);
            if (bad != ZIPIO_OK) {
                fclose(fp);
                free(extra);
                return bad;
            }
        } else if (method == 99UL) {
            fclose(fp);
            free(extra);
            return ZIPIO_AES;
        }
        if (too_big(fixed) || (local == 0xFFFFFFFFUL && fixed == local)) {
            fclose(fp);
            free(extra);
            return ZIPIO_SEEK;
        }
        cd_off += 46 + (long)namelen + (long)extralen + (long)comlen;
        if ((flags & 1UL) && method != 99UL
            && (ru32(hdr + 38) & 0x10UL) == 0 && comp >= 12UL) {
            sc->encrypted = 1;
            if (!sc->have_file) {
                sc->have_file = 1;
                sc->local_ofs = fixed;
                sc->flags = flags;
                sc->crc = ru32(hdr + 16);
                sc->dostime = ru16(hdr + 12);
            }
        } else if ((flags & 1UL) && method != 99UL) {
            sc->encrypted = 1;
        }
    }
    fclose(fp);
    free(extra);
    return ZIPIO_OK;
}

int
zipio_probe(const char *host, int *encrypted)
{
    struct Scan sc;
    int st;

    st = scan_archive(host, &sc);
    if (encrypted != NULL) {
        *encrypted = (st == ZIPIO_OK && sc.encrypted) ? 1 : 0;
    }
    return st;
}

int
zipio_password_ok(const char *host, const char *password)
{
    struct Scan sc;
    struct zip_t *z;
    int err, st;

    st = scan_archive(host, &sc);
    if (st != ZIPIO_OK) {
        return 0;
    }
    if (!sc.encrypted) {
        return 1;
    }
    if (password == NULL || password[0] == '\0') {
        return 0;
    }
    err = 0;
    z = zip_open_with_password_and_error(host, 0, 'r', password, &err);
    if (z == NULL) {
        return 0;
    }
    zip_close(z);
    if (!sc.have_file) {
        return 1;
    }
    return pkware_check(host, sc.local_ofs, sc.flags, sc.crc, sc.dostime,
                        password);
}

struct ZipRead {
    struct zip_t *z;
    FILE *fp;
};

static void
zipread_close(struct ZipRead *r)
{
    if (r == NULL) {
        return;
    }
    if (r->z != NULL) {
        zip_close(r->z);
        r->z = NULL;
    }
    if (r->fp != NULL) {
        fclose(r->fp);
        r->fp = NULL;
    }
}

static int
zipread_open(struct ZipRead *r, const char *host, const char *password)
{
    int err;

    r->z = NULL;
    r->fp = NULL;
    err = 0;
    if (password != NULL && password[0] != '\0') {
        r->z = zip_open_with_password_and_error(host, 0, 'r', password, &err);
        if (r->z == NULL) {
            return map_err(err);
        }
        return ZIPIO_OK;
    }
    r->fp = fopen(host, "rb");
    if (r->fp == NULL) {
        return ZIPIO_IO;
    }
    r->z = zip_cstream_openwitherror(r->fp, 0, 'r', &err);
    if (r->z == NULL) {
        fclose(r->fp);
        r->fp = NULL;
        return map_err(err);
    }
    return ZIPIO_OK;
}

static int
is_drive(const char *s)
{
    return s[0] != '\0' && s[1] == ':'
        && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z'));
}

/* 1 when the entry can be shown and joined. Copies a cleaned name to dst. */
static int
clean_name(char *dst, int n, const char *src)
{
    char tmp[1024];
    int i, o, start;

    if (src == NULL || dst == NULL || n < 2) {
        return 0;
    }
    o = 0;
    for (i = 0; src[i] != '\0' && o < (int)sizeof(tmp) - 1; i++) {
        tmp[o++] = (src[i] == '\\') ? '/' : src[i];
    }
    if (src[i] != '\0') {
        return 0;
    }
    tmp[o] = '\0';
    if (o == 0 || tmp[0] == '/' || is_drive(tmp)) {
        return 0;
    }
    i = 0;
    o = 0;
    while (tmp[i] != '\0') {
        start = i;
        while (tmp[i] != '\0' && tmp[i] != '/') {
            i++;
        }
        if (i == start) {
            if (tmp[i] == '/') {
                i++;
            }
            continue;
        }
        if (i - start == 1 && tmp[start] == '.') {
            if (tmp[i] == '/') {
                i++;
            }
            continue;
        }
        if (i - start == 2 && tmp[start] == '.' && tmp[start + 1] == '.') {
            return 0;
        }
        if (o > 0) {
            if (o >= n - 1) {
                return 0;
            }
            dst[o++] = '/';
        }
        if (o + (i - start) >= n) {
            return 0;
        }
        memcpy(dst + o, tmp + start, (size_t)(i - start));
        o += i - start;
        if (tmp[i] == '/') {
            i++;
        }
    }
    dst[o] = '\0';
    return o > 0;
}

static int
comp_eq(const char *a, const char *b)
{
    return strcasecmp(a, b) == 0;
}

static const char *
next_comp(const char *path, char *comp, int n)
{
    int i;

    i = 0;
    while (path[i] != '\0' && path[i] != '/') {
        if (i < n - 1) {
            comp[i] = path[i];
        }
        i++;
    }
    if (i < n) {
        comp[i] = '\0';
    } else {
        comp[n - 1] = '\0';
    }
    if (path[i] == '/') {
        return path + i + 1;
    }
    return path + i;
}

static int
under_prefix(const char *name, const char *prefix, const char **rest)
{
    char want[64], got[256];
    const char *np, *pp;

    if (prefix == NULL || prefix[0] == '\0') {
        *rest = name;
        return 1;
    }
    np = name;
    pp = prefix;
    while (*pp != '\0') {
        pp = next_comp(pp, want, (int)sizeof(want));
        if (*np == '\0') {
            return 0;
        }
        np = next_comp(np, got, (int)sizeof(got));
        if (!comp_eq(want, got)) {
            return 0;
        }
    }
    *rest = np;
    return 1;
}

static void
put_comp(char *dst, int n, const char *comp)
{
    int i;

    for (i = 0; i < n - 1 && comp[i] != '\0'; i++) {
        dst[i] = comp[i];
    }
    dst[i] = '\0';
}

static int
find_ent(ZipioEnt *ents, int n, const char *name)
{
    int i;

    for (i = 0; i < n; i++) {
        if (comp_eq(ents[i].name, name)) {
            return i;
        }
    }
    return -1;
}

static unsigned long
fit_size(unsigned long long sz)
{
    if (sz > 0xFFFFFFFFUL) {
        return 0xFFFFFFFFUL;
    }
    return (unsigned long)sz;
}

/* File offset of the central directory (EOCD + 16).
 * 0xFFFFFFFF is the ZIP64 sentinel. A miss leaves the stamp blank. */
static int
cd_base_of(FILE *fp, unsigned long *base)
{
    unsigned char *tail;
    long size, back, pos, comment;
    unsigned long off, i;
    int ok;

    if (fp == NULL || base == NULL) {
        return 0;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        return 0;
    }
    size = ftell(fp);
    if (size < 22 || too_big((unsigned long long)size)) {
        return 0;
    }
    back = size < (long)(22 + 65535) ? size : (long)(22 + 65535);
    tail = (unsigned char *)malloc((size_t)back);
    if (tail == NULL) {
        return 0;
    }
    ok = 0;
    pos = -1;
    if (fseek(fp, size - back, SEEK_SET) == 0
        && fread(tail, 1, (size_t)back, fp) == (size_t)back) {
        for (i = (unsigned long)back - 22; (long)i >= 0; i--) {
            if (ru32(tail + i) == EOCD_SIG) {
                comment = (long)ru16(tail + i + 20);
                if ((long)i + 22 + comment == back) {
                    pos = (long)i;
                    break;
                }
            }
            if (i == 0) {
                break;
            }
        }
    }
    if (pos >= 0) {
        off = ru32(tail + pos + 16);
        if (off != 0xFFFFFFFFUL && !too_big(off)) {
            *base = off;
            ok = 1;
        }
    }
    free(tail);
    return ok;
}

/* zip_entry_dir_offset is an index into the central directory, not a
 * file offset. Time is central header +12 and date is +14. A miss stays 0. */
static void
entry_stamp(struct zip_t *z, FILE *fp, unsigned long cd_base,
            unsigned *date, unsigned *time)
{
    unsigned char hdr[16];
    unsigned long long off;

    *date = 0;
    *time = 0;
    if (z == NULL || fp == NULL) {
        return;
    }
    off = (unsigned long long)cd_base + zip_entry_dir_offset(z);
    if (off > (unsigned long long)SEEK_MAX - 16ULL) {
        return;
    }
    if (fseek(fp, (long)off, SEEK_SET) != 0
        || fread(hdr, 1, 16, fp) != 16
        || ru32(hdr) != CEN_SIG) {
        return;
    }
    *time = (unsigned)ru16(hdr + 12);
    *date = (unsigned)ru16(hdr + 14);
}

static int
visit_one(struct zip_t *z, int index, FILE *fp, int have_cd,
          unsigned long cd_base, char *name, int name_n,
          int *is_dir, int *is_link, unsigned long *size,
          unsigned *dos_date, unsigned *dos_time)
{
    const char *raw;
    int d, link;

    if (dos_date != NULL) {
        *dos_date = 0;
    }
    if (dos_time != NULL) {
        *dos_time = 0;
    }
    if (zip_entry_openbyindex(z, (size_t)index) != 0) {
        return ZIPIO_IO;
    }
    raw = zip_entry_name(z);
    if (raw == NULL || !clean_name(name, name_n, raw)) {
        zip_entry_close(z);
        return ZIPIO_BADNAME;
    }
    d = zip_entry_isdir(z) == 1;
    link = zip_entry_issymlink(z) == 1;
    if (link) {
        d = 0;
    }
    *is_dir = d;
    *is_link = link;
    *size = d ? 0 : fit_size(zip_entry_size(z));
    if (have_cd && dos_date != NULL && dos_time != NULL) {
        entry_stamp(z, fp, cd_base, dos_date, dos_time);
    }
    zip_entry_close(z);
    return ZIPIO_OK;
}

int
zipio_each(const char *host, const char *password, ZipioEachFn fn, void *ctx)
{
    struct ZipRead r;
    ssize_t total, i;
    char name[1024];
    FILE *fp;
    int st, is_dir, is_link, rc, have_cd;
    unsigned long size, cd_base;
    unsigned dos_date, dos_time;

    if (fn == NULL) {
        return ZIPIO_IO;
    }
    st = zipread_open(&r, host, password);
    if (st != ZIPIO_OK) {
        return st;
    }
    fp = fopen(host, "rb");
    cd_base = 0;
    have_cd = cd_base_of(fp, &cd_base);
    total = zip_entries_total(r.z);
    if (total < 0) {
        st = map_err((int)total);
        if (fp != NULL) {
            fclose(fp);
        }
        zipread_close(&r);
        return st;
    }
    for (i = 0; i < total; i++) {
        st = visit_one(r.z, (int)i, fp, have_cd, cd_base, name, (int)sizeof(name),
                       &is_dir, &is_link, &size, &dos_date, &dos_time);
        if (st == ZIPIO_BADNAME) {
            continue;
        }
        if (st != ZIPIO_OK) {
            if (fp != NULL) {
                fclose(fp);
            }
            zipread_close(&r);
            return st;
        }
        rc = fn(ctx, name, is_dir, is_link, size, dos_date, dos_time);
        if (rc != 0) {
            if (fp != NULL) {
                fclose(fp);
            }
            zipread_close(&r);
            return rc;
        }
    }
    if (fp != NULL) {
        fclose(fp);
    }
    zipread_close(&r);
    return ZIPIO_OK;
}

int
zipio_list(const char *host, const char *password, const char *prefix,
           ZipioEnt *ents, int max, int *n, int *truncated)
{
    struct ZipRead r;
    ssize_t total, i;
    char name[1024];
    char comp[256];
    const char *rest;
    FILE *fp;
    int st, is_dir, is_link, at, count, cut, own, have_cd;
    unsigned long size, cd_base;
    unsigned dos_date, dos_time;

    count = 0;
    cut = 0;
    if (n != NULL) {
        *n = 0;
    }
    if (truncated != NULL) {
        *truncated = 0;
    }
    st = zipread_open(&r, host, password);
    if (st != ZIPIO_OK) {
        return st;
    }
    fp = fopen(host, "rb");
    cd_base = 0;
    have_cd = cd_base_of(fp, &cd_base);
    total = zip_entries_total(r.z);
    if (total < 0) {
        st = map_err((int)total);
        if (fp != NULL) {
            fclose(fp);
        }
        zipread_close(&r);
        return st;
    }
    for (i = 0; i < total; i++) {
        st = visit_one(r.z, (int)i, fp, have_cd, cd_base, name, (int)sizeof(name),
                       &is_dir, &is_link, &size, &dos_date, &dos_time);
        if (st == ZIPIO_BADNAME) {
            continue;
        }
        if (st != ZIPIO_OK) {
            if (fp != NULL) {
                fclose(fp);
            }
            zipread_close(&r);
            return st;
        }
        if (!under_prefix(name, prefix, &rest)) {
            continue;
        }
        if (rest[0] == '\0') {
            continue;
        }
        next_comp(rest, comp, (int)sizeof(comp));
        if (comp[0] == '\0') {
            continue;
        }
        /* A child such as dir/file.txt makes "dir" a folder with no stamp. */
        own = strchr(rest, '/') == NULL;
        if (!own) {
            dos_date = 0;
            dos_time = 0;
        }
        if (strchr(rest, '/') != NULL || is_dir) {
            is_dir = 1;
            size = 0;
        }
        if (ents == NULL || max <= 0) {
            count++;
            continue;
        }
        at = find_ent(ents, count, comp);
        if (at >= 0) {
            if (own && is_dir) {
                ents[at].is_dir = 1;
                ents[at].size = 0;
                ents[at].dos_date = dos_date;
                ents[at].dos_time = dos_time;
            } else if (is_dir) {
                if (!ents[at].is_dir) {
                    ents[at].dos_date = 0;
                    ents[at].dos_time = 0;
                }
                ents[at].is_dir = 1;
                ents[at].size = 0;
            }
            continue;
        }
        if (count >= max) {
            cut = 1;
            continue;
        }
        put_comp(ents[count].name, (int)sizeof(ents[count].name), comp);
        ents[count].is_dir = is_dir ? 1 : 0;
        ents[count].size = is_dir ? 0 : size;
        ents[count].dos_date = dos_date;
        ents[count].dos_time = dos_time;
        count++;
    }
    if (fp != NULL) {
        fclose(fp);
    }
    zipread_close(&r);
    if (n != NULL) {
        *n = count;
    }
    if (truncated != NULL) {
        *truncated = cut;
    }
    return ZIPIO_OK;
}

static int
open_named(struct ZipRead *r, const char *entry)
{
    char alt[1024];
    ssize_t total, i;
    const char *raw;
    int st;

    if (zip_entry_open(r->z, entry) == 0) {
        return ZIPIO_OK;
    }
    total = zip_entries_total(r->z);
    if (total < 0) {
        return map_err((int)total);
    }
    for (i = 0; i < total; i++) {
        if (zip_entry_openbyindex(r->z, (size_t)i) != 0) {
            continue;
        }
        raw = zip_entry_name(r->z);
        if (raw != NULL && clean_name(alt, (int)sizeof(alt), raw)
            && strcasecmp(alt, entry) == 0) {
            return ZIPIO_OK;
        }
        zip_entry_close(r->z);
    }
    (void)st;
    return ZIPIO_NOTFOUND;
}

static unsigned long
crc32_zip(const unsigned char *p, unsigned long n)
{
    unsigned long crc, i;

    crc_init();
    crc = 0xFFFFFFFFUL;
    for (i = 0; i < n; i++) {
        crc = crc_raw(crc, p[i]);
    }
    return crc ^ 0xFFFFFFFFUL;
}

struct BitIn {
    const unsigned char *p;
    const unsigned char *end;
    unsigned long acc;
    int n;
};

static int
bits_get(struct BitIn *b, int n)
{
    unsigned long v;

    while (b->n < n) {
        if (b->p >= b->end) {
            return -1;
        }
        b->acc |= (unsigned long)(*b->p++) << b->n;
        b->n += 8;
    }
    v = b->acc & ((1UL << n) - 1UL);
    b->acc >>= n;
    b->n -= n;
    return (int)v;
}

struct SfTree {
    unsigned short code[256];
    unsigned char len[256];
    int nsym;
};

/* APPNOTE 5.3.7–5.3.8. Codes are built in a 16-bit word and then
 * bit-reversed, so the first bit on the wire is the low bit. */
static int
sf_load(const unsigned char **pp, const unsigned char *end,
        struct SfTree *t, int nsym)
{
    unsigned char lens[256];
    int idx[256];
    int nbytes, i, k, n, bl, si, sym;
    unsigned code, inc, last, bitlen, rev, c;
    const unsigned char *p;

    p = *pp;
    if (p >= end || nsym < 1 || nsym > 256) {
        return -1;
    }
    nbytes = (int)(*p++) + 1;
    if ((unsigned long)nbytes > (unsigned long)(end - p)) {
        return -1;
    }
    i = 0;
    for (k = 0; k < nbytes; k++) {
        n = (int)(p[k] >> 4) + 1;
        bl = (int)(p[k] & 15) + 1;
        while (n > 0) {
            if (i >= nsym) {
                return -1;
            }
            lens[i++] = (unsigned char)bl;
            n--;
        }
    }
    p += nbytes;
    if (i != nsym) {
        return -1;
    }
    *pp = p;

    for (i = 0; i < nsym; i++) {
        idx[i] = i;
    }
    for (i = 1; i < nsym; i++) {
        sym = idx[i];
        bl = (int)lens[sym];
        k = i;
        while (k > 0 && (int)lens[idx[k - 1]] > bl) {
            idx[k] = idx[k - 1];
            k--;
        }
        idx[k] = sym;
    }

    code = 0;
    inc = 0;
    last = 0;
    for (si = nsym - 1; si >= 0; si--) {
        sym = idx[si];
        bitlen = lens[sym];
        code = (code + inc) & 0xFFFFU;
        if (bitlen != last) {
            last = bitlen;
            inc = 1U << (16U - bitlen);
        }
        rev = 0;
        c = code;
        for (k = 0; k < 16; k++) {
            rev = (rev << 1) | (c & 1U);
            c >>= 1;
        }
        if (bitlen >= 16U) {
            t->code[sym] = (unsigned short)rev;
        } else {
            t->code[sym] = (unsigned short)(rev & ((1U << bitlen) - 1U));
        }
        t->len[sym] = (unsigned char)bitlen;
    }
    t->nsym = nsym;
    return 0;
}

static int
sf_decode(struct BitIn *b, const struct SfTree *t)
{
    unsigned acc;
    int n, i, bit;

    acc = 0;
    n = 0;
    for (;;) {
        bit = bits_get(b, 1);
        if (bit < 0) {
            return -1;
        }
        acc |= (unsigned)bit << n;
        n++;
        if (n > 16) {
            return -1;
        }
        for (i = 0; i < t->nsym; i++) {
            if ((int)t->len[i] == n && t->code[i] == acc) {
                return i;
            }
        }
    }
}

/* PKZIP method 6. Flag bit 1 selects an 8K window. Flag bit 2 stores a
 * literal tree, and the minimum match is then 3 instead of 2. */
static int
explode(const unsigned char *src, unsigned long src_len,
        unsigned char *dst, unsigned long dst_len,
        int large_dict, int have_lit)
{
    const unsigned char *p, *end;
    struct SfTree lit, length, dist;
    struct BitIn bits;
    int min_len, low_bits, marker, ch, low, hi, sym, extra, nlen;
    unsigned long pos, distance, k;

    p = src;
    end = src + src_len;
    if (have_lit) {
        if (sf_load(&p, end, &lit, 256) != 0) {
            return -1;
        }
        min_len = 3;
    } else {
        min_len = 2;
    }
    if (sf_load(&p, end, &length, 64) != 0
        || sf_load(&p, end, &dist, 64) != 0) {
        return -1;
    }
    low_bits = large_dict ? 7 : 6;
    bits.p = p;
    bits.end = end;
    bits.acc = 0;
    bits.n = 0;
    pos = 0;
    while (pos < dst_len) {
        marker = bits_get(&bits, 1);
        if (marker < 0) {
            return -1;
        }
        if (marker == 1) {
            if (have_lit) {
                ch = sf_decode(&bits, &lit);
            } else {
                ch = bits_get(&bits, 8);
            }
            if (ch < 0) {
                return -1;
            }
            dst[pos++] = (unsigned char)ch;
            continue;
        }
        low = bits_get(&bits, low_bits);
        hi = sf_decode(&bits, &dist);
        sym = sf_decode(&bits, &length);
        if (low < 0 || hi < 0 || sym < 0) {
            return -1;
        }
        nlen = sym + min_len;
        if (nlen == 63 + min_len) {
            extra = bits_get(&bits, 8);
            if (extra < 0) {
                return -1;
            }
            nlen += extra;
        }
        if (nlen < 0 || (unsigned long)nlen > dst_len - pos) {
            return -1;
        }
        distance = ((unsigned long)hi << low_bits) | (unsigned long)low;
        distance += 1UL;
        for (k = 0; k < (unsigned long)nlen; k++) {
            if (distance > pos + k) {
                dst[pos + k] = 0;
            } else {
                dst[pos + k] = dst[pos + k - distance];
            }
        }
        pos += (unsigned long)nlen;
    }
    return 0;
}

/* PKZIP method 1. Codes are 9 to 13 bits, low bit first.
 * The sequence 256,1 widens the next code. 256,2 drops dictionary leaves. */
#define SHR_MAX  8191
#define SHR_CTRL 256
#define SHR_FREE 0xFFFFU

struct Shrink {
    unsigned short prefix[SHR_MAX + 1];
    unsigned char ext[SHR_MAX + 1];
    unsigned short queue[SHR_MAX + 1];
    int qpos;
    int code_size;
};

static void
shrink_reset_queue(struct Shrink *s)
{
    int i, n;

    n = 0;
    for (i = SHR_CTRL + 1; i <= SHR_MAX; i++) {
        if (s->prefix[i] == SHR_FREE) {
            s->queue[n++] = (unsigned short)i;
        }
    }
    s->queue[n] = SHR_FREE;
    s->qpos = 0;
}

static void
shrink_init(struct Shrink *s)
{
    int i;

    for (i = 0; i < 256; i++) {
        s->prefix[i] = (unsigned short)i;
        s->ext[i] = (unsigned char)i;
    }
    for (; i <= SHR_MAX; i++) {
        s->prefix[i] = SHR_FREE;
    }
    shrink_reset_queue(s);
    s->code_size = 9;
}

static void
shrink_clear(struct Shrink *s)
{
    unsigned char parent[SHR_MAX + 1];
    unsigned p;
    int i;

    memset(parent, 0, sizeof(parent));
    for (i = SHR_CTRL + 1; i <= SHR_MAX; i++) {
        p = s->prefix[i];
        if (p != SHR_FREE && p <= SHR_MAX) {
            parent[p] = 1;
        }
    }
    for (i = SHR_CTRL + 1; i <= SHR_MAX; i++) {
        if (!parent[i]) {
            s->prefix[i] = SHR_FREE;
        }
    }
    shrink_reset_queue(s);
}

static int
shrink_read(struct Shrink *s, struct BitIn *b)
{
    int code, ctl;

    for (;;) {
        code = bits_get(b, s->code_size);
        if (code < 0) {
            return -1;
        }
        if (code != SHR_CTRL) {
            return code;
        }
        ctl = bits_get(b, s->code_size);
        if (ctl < 0) {
            return -1;
        }
        if (ctl == 1 && s->code_size < 13) {
            s->code_size++;
            continue;
        }
        if (ctl == 2) {
            shrink_clear(s);
            continue;
        }
        return -1;
    }
}

static int
shrink_emit(struct Shrink *s, unsigned code, unsigned char *dst,
            unsigned long *pos, unsigned long dst_len, int *first)
{
    unsigned char stack[SHR_MAX + 1];
    unsigned c;
    int n, i;

    if (code <= 255U) {
        if (*pos >= dst_len) {
            return -1;
        }
        dst[(*pos)++] = (unsigned char)code;
        *first = (int)code;
        return 0;
    }
    n = 0;
    c = code;
    while (c > 255U) {
        if (c > SHR_MAX || s->prefix[c] == SHR_FREE || s->prefix[c] == c
            || n >= SHR_MAX) {
            return -1;
        }
        stack[n++] = s->ext[c];
        c = s->prefix[c];
    }
    if (n >= SHR_MAX) {
        return -1;
    }
    stack[n++] = (unsigned char)c;
    if ((unsigned long)n > dst_len - *pos) {
        return -1;
    }
    *first = (int)stack[n - 1];
    for (i = n - 1; i >= 0; i--) {
        dst[(*pos)++] = stack[i];
    }
    return 0;
}

/* 0 on success, -2 when the dictionary cannot be allocated, -1 on bad data. */
static int
unshrink(const unsigned char *src, unsigned long src_len,
         unsigned char *dst, unsigned long dst_len)
{
    struct Shrink *s;
    struct BitIn bits;
    unsigned long pos;
    int code, prev, first, got, nxt, nc, st;

    s = (struct Shrink *)malloc(sizeof(*s));
    if (s == NULL) {
        return -2;
    }
    shrink_init(s);
    bits.p = src;
    bits.end = src + src_len;
    bits.acc = 0;
    bits.n = 0;
    pos = 0;
    st = -1;
    if (dst_len == 0) {
        st = 0;
        goto done;
    }
    code = shrink_read(s, &bits);
    if (code < 0 || code > 255) {
        goto done;
    }
    if (shrink_emit(s, (unsigned)code, dst, &pos, dst_len, &first) != 0) {
        goto done;
    }
    prev = code;
    while (pos < dst_len) {
        code = shrink_read(s, &bits);
        if (code < 0) {
            goto done;
        }
        nxt = (int)s->queue[s->qpos];
        if (nxt != (int)SHR_FREE && code == nxt) {
            if (shrink_emit(s, (unsigned)prev, dst, &pos, dst_len, &got) != 0
                || pos >= dst_len) {
                goto done;
            }
            dst[pos++] = (unsigned char)first;
            nc = (int)s->queue[s->qpos];
            if (nc == (int)SHR_FREE || nc > SHR_MAX) {
                goto done;
            }
            s->qpos++;
            s->prefix[nc] = (unsigned short)prev;
            s->ext[nc] = (unsigned char)first;
        } else {
            if (shrink_emit(s, (unsigned)code, dst, &pos, dst_len, &got) != 0) {
                goto done;
            }
            nc = (int)s->queue[s->qpos];
            if (nc != (int)SHR_FREE) {
                if (nc > SHR_MAX) {
                    goto done;
                }
                s->qpos++;
                s->prefix[nc] = (unsigned short)prev;
                s->ext[nc] = (unsigned char)got;
            }
            first = got;
        }
        prev = code;
    }
    st = 0;
done:
    free(s);
    return st;
}

struct EntryLoc {
    unsigned method;
    unsigned flags;
    unsigned long crc;
    unsigned long comp;
    unsigned long uncomp;
    unsigned long data_ofs;
};

static int
entry_loc(struct zip_t *z, const char *host, struct EntryLoc *e)
{
    unsigned char hdr[30];
    unsigned long long off, comp, uncomp;
    unsigned long name_len, extra_len, sum;
    FILE *fp;

    memset(e, 0, sizeof(*e));
    off = zip_entry_header_offset(z);
    comp = zip_entry_comp_size(z);
    uncomp = zip_entry_uncomp_size(z);
    if (off > (unsigned long long)SEEK_MAX
        || comp > (unsigned long long)SEEK_MAX
        || uncomp > (unsigned long long)SEEK_MAX) {
        return ZIPIO_SEEK;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return ZIPIO_IO;
    }
    if (fseek(fp, (long)off, SEEK_SET) != 0
        || fread(hdr, 1, 30, fp) != 30
        || ru32(hdr) != LOC_SIG) {
        fclose(fp);
        return ZIPIO_IO;
    }
    fclose(fp);
    e->flags = (unsigned)ru16(hdr + 6);
    e->method = (unsigned)ru16(hdr + 8);
    e->crc = zip_entry_crc32(z);
    e->comp = (unsigned long)comp;
    e->uncomp = (unsigned long)uncomp;
    name_len = ru16(hdr + 26);
    extra_len = ru16(hdr + 28);
    sum = (unsigned long)off;
    if (sum > SEEK_MAX - 30UL || name_len > SEEK_MAX - (sum + 30UL)) {
        return ZIPIO_SEEK;
    }
    sum += 30UL + name_len;
    if (extra_len > SEEK_MAX - sum) {
        return ZIPIO_SEEK;
    }
    e->data_ofs = sum + extra_len;
    return ZIPIO_OK;
}

static int
read_span(const char *host, unsigned long ofs, unsigned long n,
          unsigned char **out)
{
    FILE *fp;
    unsigned char *buf;

    *out = NULL;
    if (n == 0) {
        return ZIPIO_OK;
    }
    buf = (unsigned char *)malloc((size_t)n);
    if (buf == NULL) {
        return ZIPIO_NOMEM;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        free(buf);
        return ZIPIO_IO;
    }
    if (fseek(fp, (long)ofs, SEEK_SET) != 0 || fread(buf, 1, (size_t)n, fp) != (size_t)n) {
        fclose(fp);
        free(buf);
        return ZIPIO_IO;
    }
    fclose(fp);
    *out = buf;
    return ZIPIO_OK;
}

/* Legacy codecs need compressed input plus their decoding workspace, but
 * can write directly into either an owned result or a caller's destination. */
static int
legacy_into(const char *host, const struct EntryLoc *e, void *buffer)
{
    unsigned char *comp;
    int st, dec;

    comp = NULL;
    st = read_span(host, e->data_ofs, e->comp, &comp);
    if (st != ZIPIO_OK) {
        return st;
    }
    if (e->method == 1) {
        dec = unshrink(comp, e->comp, (unsigned char *)buffer, e->uncomp);
    } else {
        dec = explode(comp, e->comp, (unsigned char *)buffer, e->uncomp,
                      (e->flags & 2U) != 0, (e->flags & 4U) != 0);
    }
    free(comp);
    if (dec == -2) {
        return ZIPIO_NOMEM;
    }
    if (dec != 0 || crc32_zip((const unsigned char *)buffer, e->uncomp) != e->crc) {
        return ZIPIO_IO;
    }
    return ZIPIO_OK;
}

static int
load_open_entry(struct zip_t *z, const char *host, void **out,
                unsigned long *len)
{
    struct EntryLoc loc;
    void *buf;
    size_t nbuf;
    ssize_t n;
    int st;

    *out = NULL;
    if (len != NULL) {
        *len = 0;
    }
    if (zip_entry_isdir(z) == 1) {
        return ZIPIO_BADNAME;
    }
    st = entry_loc(z, host, &loc);
    if (st != ZIPIO_OK) {
        return st;
    }
    if (loc.uncomp == 0) {
        buf = malloc(1);
        if (buf == NULL) {
            return ZIPIO_NOMEM;
        }
        *out = buf;
        return ZIPIO_OK;
    }
    if (loc.method == 1 || loc.method == 6) {
        if ((loc.flags & 1U) != 0) {
            return ZIPIO_METHOD;
        }
        buf = malloc((size_t)loc.uncomp);
        if (buf == NULL) {
            return ZIPIO_NOMEM;
        }
        st = legacy_into(host, &loc, buf);
        if (st != ZIPIO_OK) {
            free(buf);
            return st;
        }
        *out = buf;
        if (len != NULL) {
            *len = loc.uncomp;
        }
        return ZIPIO_OK;
    }
    if (loc.method != 0 && loc.method != 8) {
        return ZIPIO_METHOD;
    }
    buf = NULL;
    nbuf = 0;
    n = zip_entry_read(z, &buf, &nbuf);
    if (n < 0) {
        free(buf);
        return map_err((int)n);
    }
    *out = buf;
    if (len != NULL) {
        *len = (unsigned long)n;
    }
    return ZIPIO_OK;
}

#define WRITE_CHUNK 32768UL

struct Sink {
    FILE *fp;
    ZipioTickFn tick;
    void *ctx;
    int stop; /* 1 cancel, 2 short write */
};

static int
sink_write(struct Sink *s, const void *data, unsigned long n)
{
    const unsigned char *p;
    unsigned long left, chunk;
    size_t w;

    p = (const unsigned char *)data;
    left = n;
    while (left > 0) {
        chunk = left;
        if (chunk > WRITE_CHUNK) {
            chunk = WRITE_CHUNK;
        }
        w = fwrite(p, 1, (size_t)chunk, s->fp);
        if (w != (size_t)chunk) {
            s->stop = 2;
            return -1;
        }
        p += chunk;
        left -= chunk;
        if (s->tick != NULL && s->tick(s->ctx, chunk) != 0) {
            s->stop = 1;
            return -1;
        }
    }
    return 0;
}

static size_t
sink_extract(void *arg, uint64_t offset, const void *data, size_t size)
{
    struct Sink *s;

    (void)offset;
    s = (struct Sink *)arg;
    if (size == 0) {
        return 0;
    }
    if (data == NULL || sink_write(s, data, (unsigned long)size) != 0) {
        return 0;
    }
    return size;
}

static void
sink_drop(struct Sink *s, const char *dest_host)
{
    if (s->fp != NULL) {
        fclose(s->fp);
        s->fp = NULL;
    }
    if (dest_host != NULL) {
        unlink(dest_host);
    }
}

static int
sink_finish(struct Sink *s, const char *dest_host, int rc)
{
    if (s->stop == 1) {
        sink_drop(s, dest_host);
        return ZIPIO_CANCEL;
    }
    if (s->stop == 2) {
        sink_drop(s, dest_host);
        return ZIPIO_NOSPACE;
    }
    if (rc != 0) {
        sink_drop(s, dest_host);
        return map_err(rc);
    }
    if (s->fp != NULL && fclose(s->fp) != 0) {
        plat_log("zip extract destination close %s: error %d (%s)",
                 dest_host, errno, strerror(errno));
        s->fp = NULL;
        unlink(dest_host);
        return ZIPIO_IO;
    }
    s->fp = NULL;
    /* A symlink entry is stored bytes, written here as a regular file. */
    chmod(dest_host, 0644);
    return ZIPIO_OK;
}

static int
zipio_extract_tick_impl(const char *host, const char *password, const char *entry,
                   const char *dest_host, ZipioTickFn tick, void *ctx)
{
    struct ZipRead r;
    struct EntryLoc loc;
    struct Sink sink;
    char clean[1024];
    void *buf;
    unsigned long n;
    int st, rc;

    if (!clean_name(clean, (int)sizeof(clean), entry)) {
        return ZIPIO_BADNAME;
    }
    st = zipread_open(&r, host, password);
    if (st != ZIPIO_OK) {
        plat_log("zip extract source open %s: zip status %d error %d (%s)",
                 host, st, errno, strerror(errno));
        return st;
    }
    st = open_named(&r, clean);
    if (st != ZIPIO_OK) {
        plat_log("zip extract entry open %s/%s: zip status %d", host, entry, st);
        zipread_close(&r);
        return st;
    }
    if (zip_entry_isdir(r.z) == 1) {
        zip_entry_close(r.z);
        zipread_close(&r);
        return ZIPIO_BADNAME;
    }
    st = entry_loc(r.z, host, &loc);
    if (st != ZIPIO_OK) {
        plat_log("zip extract entry location %s/%s: zip status %d error %d (%s)",
                 host, entry, st, errno, strerror(errno));
        zip_entry_close(r.z);
        zipread_close(&r);
        return st;
    }
    memset(&sink, 0, sizeof(sink));
    sink.tick = tick;
    sink.ctx = ctx;
    /* Shrink and implode decode in one buffer, then the write is chunked.
     * Stored and deflate, including a traditional password, stream. */
    if (loc.method == 1 || loc.method == 6) {
        buf = NULL;
        n = 0;
        st = load_open_entry(r.z, host, &buf, &n);
        zip_entry_close(r.z);
        zipread_close(&r);
        if (st != ZIPIO_OK) {
            free(buf);
            return st;
        }
        sink.fp = fopen(dest_host, "wb");
        if (sink.fp == NULL) {
            plat_log("zip extract destination open %s: error %d (%s)",
                     dest_host, errno, strerror(errno));
            free(buf);
            return ZIPIO_IO;
        }
        if (n > 0) {
            sink_write(&sink, buf, n);
        }
        free(buf);
        return sink_finish(&sink, dest_host, 0);
    }
    if (loc.method != 0 && loc.method != 8) {
        zip_entry_close(r.z);
        zipread_close(&r);
        return ZIPIO_METHOD;
    }
    sink.fp = fopen(dest_host, "wb");
    if (sink.fp == NULL) {
        plat_log("zip extract destination open %s: error %d (%s)",
                 dest_host, errno, strerror(errno));
        zip_entry_close(r.z);
        zipread_close(&r);
        return ZIPIO_IO;
    }
    rc = zip_entry_extract(r.z, sink_extract, &sink);
    if (rc != 0) {
        plat_log("zip extract decode %s/%s: library result %d (%s), sink stop %d",
                 host, entry, rc, zip_strerror(rc), sink.stop);
    }
    zip_entry_close(r.z);
    zipread_close(&r);
    return sink_finish(&sink, dest_host, rc);
}

int
zipio_extract_tick(const char *host, const char *password, const char *entry,
                   const char *dest_host, ZipioTickFn tick, void *ctx)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = zipio_extract_tick_impl(host, password, entry, dest_host, tick, ctx);
    plat_log_step(started, "zip extract file %s/%s -> %s: zip status %d",
                  host != NULL ? host : "(null)",
                  entry != NULL ? entry : "(null)",
                  dest_host != NULL ? dest_host : "(null)", result);
    return result;
}

int
zipio_extract(const char *host, const char *password, const char *entry,
              const char *dest_host)
{
    return zipio_extract_tick(host, password, entry, dest_host, NULL, NULL);
}

int
zipio_read(const char *host, const char *password, const char *entry,
           void **out, unsigned long *len)
{
    struct ZipRead r;
    char clean[1024];
    int st;

    if (out == NULL) {
        return ZIPIO_IO;
    }
    *out = NULL;
    if (len != NULL) {
        *len = 0;
    }
    if (!clean_name(clean, (int)sizeof(clean), entry)) {
        return ZIPIO_BADNAME;
    }
    st = zipread_open(&r, host, password);
    if (st != ZIPIO_OK) {
        return st;
    }
    st = open_named(&r, clean);
    if (st != ZIPIO_OK) {
        zipread_close(&r);
        return st;
    }
    st = load_open_entry(r.z, host, out, len);
    zip_entry_close(r.z);
    zipread_close(&r);
    if (st != ZIPIO_OK) {
        free(*out);
        *out = NULL;
        if (len != NULL) {
            *len = 0;
        }
    }
    return st;
}

static int
read_into_impl(const char *host, const char *password, const char *entry,
               void *buffer, unsigned long capacity, unsigned long *len)
{
    struct ZipRead r;
    struct EntryLoc loc;
    char clean[1024];
    ssize_t got;
    int st;

    if (len != NULL) {
        *len = 0;
    }
    if (buffer == NULL || !clean_name(clean, (int)sizeof(clean), entry)) {
        return ZIPIO_BADNAME;
    }
    st = zipread_open(&r, host, password);
    if (st != ZIPIO_OK) {
        return st;
    }
    st = open_named(&r, clean);
    if (st != ZIPIO_OK) {
        zipread_close(&r);
        return st;
    }
    st = zip_entry_isdir(r.z) == 1 ? ZIPIO_BADNAME : entry_loc(r.z, host, &loc);
    if (st == ZIPIO_OK && loc.uncomp > capacity) {
        st = ZIPIO_TOOBIG;
    }
    if (st == ZIPIO_OK && loc.uncomp > 0) {
        if (loc.method == 1 || loc.method == 6) {
            st = (loc.flags & 1U) != 0 ? ZIPIO_METHOD : legacy_into(host, &loc, buffer);
        } else if (loc.method == 0 || loc.method == 8) {
            got = zip_entry_noallocread(r.z, buffer, (size_t)capacity);
            if (got < 0) {
                st = map_err((int)got);
            } else if ((unsigned long)got != loc.uncomp) {
                st = ZIPIO_IO;
            }
        } else {
            st = ZIPIO_METHOD;
        }
    }
    if (st == ZIPIO_OK && len != NULL) {
        *len = loc.uncomp;
    }
    zip_entry_close(r.z);
    zipread_close(&r);
    return st;
}

int
zipio_read_into(const char *host, const char *password, const char *entry,
                void *buffer, unsigned long capacity, unsigned long *len)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = read_into_impl(host, password, entry, buffer, capacity, len);
    plat_log_step(started, "zip read into %s/%s: %lu bytes, zip status %d",
                  host != NULL ? host : "(null)", entry != NULL ? entry : "(null)",
                  result == ZIPIO_OK && len != NULL ? *len : 0ul, result);
    return result;
}

static int
open_modify(struct zip_t **out, const char *host, const char *password,
            char mode)
{
    struct zip_t *z;
    int err;

    err = 0;
    if (password != NULL && password[0] != '\0') {
        z = zip_open_with_password_and_error(host, ZIP_DEFAULT_COMPRESSION_LEVEL,
                                             mode, password, &err);
    } else {
        z = zip_openwitherror(host, ZIP_DEFAULT_COMPRESSION_LEVEL, mode, &err);
    }
    if (z == NULL) {
        return map_err(err);
    }
    *out = z;
    return ZIPIO_OK;
}

static int
entry_present(const char *host, const char *password, const char *clean)
{
    struct ZipRead r;
    int st;

    st = zipread_open(&r, host, password);
    if (st != ZIPIO_OK) {
        return st;
    }
    st = open_named(&r, clean);
    if (st == ZIPIO_OK) {
        zip_entry_close(r.z);
    }
    zipread_close(&r);
    return st;
}

/* Library delete matches the stored spelling, including a trailing slash. */
static int
resolve_stored(const char *host, const char *password, const char *want,
               char *out, int n)
{
    struct ZipRead r;
    const char *raw;
    char clean[1024];
    int st;

    if (!clean_name(clean, (int)sizeof(clean), want)) {
        return ZIPIO_BADNAME;
    }
    st = zipread_open(&r, host, password);
    if (st != ZIPIO_OK) {
        return st;
    }
    st = open_named(&r, clean);
    if (st != ZIPIO_OK) {
        zipread_close(&r);
        return st;
    }
    raw = zip_entry_name(r.z);
    if (raw == NULL || (int)strlen(raw) >= n) {
        zip_entry_close(r.z);
        zipread_close(&r);
        return ZIPIO_BADNAME;
    }
    strcpy(out, raw);
    zip_entry_close(r.z);
    zipread_close(&r);
    return ZIPIO_OK;
}

static int
delete_one(const char *host, const char *password, const char *clean)
{
    struct zip_t *z;
    char *names[1];
    char buf[1024];
    ssize_t n;
    int st;

    st = resolve_stored(host, password, clean, buf, (int)sizeof(buf));
    if (st == ZIPIO_NOTFOUND) {
        return ZIPIO_OK;
    }
    if (st != ZIPIO_OK) {
        return st;
    }
    names[0] = buf;
    st = open_modify(&z, host, password, 'd');
    if (st != ZIPIO_OK) {
        return st;
    }
    n = zip_entries_delete(z, names, 1);
    zip_close(z);
    if (n < 0) {
        return map_err((int)n);
    }
    return ZIPIO_OK;
}

struct WritePack {
    ZipioTickFn tick;
    void *ctx;
    int cancel;
};

/* The library finishes the entry. A cancel is remembered and reported
 * after the entry is closed. */
static int
write_cb(void *opaque, size_t n)
{
    struct WritePack *p;

    p = (struct WritePack *)opaque;
    if (n == 0 || p == NULL || p->tick == NULL) {
        return 0;
    }
    if (p->tick(p->ctx, (unsigned long)n) != 0) {
        p->cancel = 1;
    }
    return 0;
}

static int
write_new(const char *host, const char *password, const char *clean,
          const void *data, unsigned long len, const char *src_host,
          ZipioTickFn tick, void *ctx)
{
    struct zip_t *z;
    struct WritePack pack;
    int st, rc;

    st = open_modify(&z, host, password, 'a');
    if (st != ZIPIO_OK) {
        return st;
    }
    rc = zip_entry_open(z, clean);
    if (rc != 0) {
        zip_close(z);
        return map_err(rc);
    }
    pack.tick = tick;
    pack.ctx = ctx;
    pack.cancel = 0;
    if (src_host != NULL && tick != NULL) {
        rc = zip_entry_fwrite_cb(z, src_host, write_cb, &pack);
    } else if (src_host != NULL) {
        rc = zip_entry_fwrite(z, src_host);
    } else if (len == 0) {
        rc = zip_entry_write(z, "", 0);
    } else {
        rc = zip_entry_write(z, data, (size_t)len);
    }
    if (rc == 0) {
        rc = zip_entry_close(z);
    } else {
        zip_entry_close(z);
    }
    zip_close(z);
    if (rc != 0) {
        return map_err(rc);
    }
    if (src_host != NULL && tick != NULL && pack.cancel) {
        return ZIPIO_CANCEL;
    }
    return ZIPIO_OK;
}

static int
replace_entry(const char *host, const char *password, const char *entry,
              const void *data, unsigned long len, const char *src_host,
              ZipioTickFn tick, void *ctx)
{
    char clean[1024];
    int st;

    if (entry == NULL || !clean_name(clean, (int)sizeof(clean), entry)) {
        return ZIPIO_BADNAME;
    }
    /* clean_name drops a trailing slash. Directory entries keep it. */
    if (entry[strlen(entry) - 1] == '/' && clean[strlen(clean) - 1] != '/') {
        if (strlen(clean) + 2 >= sizeof(clean)) {
            return ZIPIO_BADNAME;
        }
        strcat(clean, "/");
    }
    st = entry_present(host, password, clean);
    if (st == ZIPIO_OK) {
        st = delete_one(host, password, clean);
        if (st != ZIPIO_OK) {
            return st;
        }
    } else if (st != ZIPIO_NOTFOUND) {
        return st;
    }
    return write_new(host, password, clean, data, len, src_host, tick, ctx);
}

int
zipio_write(const char *host, const char *password, const char *entry,
            const void *data, unsigned long len)
{
    return replace_entry(host, password, entry, data, len, NULL, NULL, NULL);
}

int
zipio_write_file(const char *host, const char *password, const char *entry,
                 const char *src_host)
{
    return zipio_write_file_tick(host, password, entry, src_host, NULL, NULL);
}

static int
zipio_write_file_tick_impl(const char *host, const char *password, const char *entry,
                      const char *src_host, ZipioTickFn tick, void *ctx)
{
    return replace_entry(host, password, entry, NULL, 0, src_host, tick, ctx);
}

int
zipio_write_file_tick(const char *host, const char *password, const char *entry,
                      const char *src_host, ZipioTickFn tick, void *ctx)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = zipio_write_file_tick_impl(host, password, entry, src_host, tick, ctx);
    plat_log_step(started, "zip compress file %s -> %s/%s: zip status %d",
                  src_host != NULL ? src_host : "(null)",
                  host != NULL ? host : "(null)",
                  entry != NULL ? entry : "(null)", result);
    return result;
}

int
zipio_delete(const char *host, const char *password, char *const *names,
             int count)
{
    struct zip_t *z;
    char **clean;
    int i, st, kept;
    ssize_t n;

    if (count <= 0) {
        return ZIPIO_OK;
    }
    if (names == NULL) {
        return ZIPIO_IO;
    }
    clean = (char **)calloc((size_t)count, sizeof(char *));
    if (clean == NULL) {
        return ZIPIO_NOMEM;
    }
    kept = 0;
    for (i = 0; i < count; i++) {
        char buf[1024];
        int rst;

        if (names[i] == NULL) {
            continue;
        }
        rst = resolve_stored(host, password, names[i], buf, (int)sizeof(buf));
        if (rst == ZIPIO_NOTFOUND || rst == ZIPIO_BADNAME) {
            continue;
        }
        if (rst != ZIPIO_OK) {
            st = rst;
            goto done;
        }
        clean[kept] = (char *)malloc(strlen(buf) + 1);
        if (clean[kept] == NULL) {
            st = ZIPIO_NOMEM;
            goto done;
        }
        strcpy(clean[kept], buf);
        kept++;
    }
    if (kept == 0) {
        st = ZIPIO_OK;
        goto done;
    }
    st = open_modify(&z, host, password, 'd');
    if (st != ZIPIO_OK) {
        goto done;
    }
    n = zip_entries_delete(z, clean, (size_t)kept);
    zip_close(z);
    st = n < 0 ? map_err((int)n) : ZIPIO_OK;
done:
    for (i = 0; i < kept; i++) {
        free(clean[i]);
    }
    free(clean);
    return st;
}

int
zipio_create(const char *host, const char *password)
{
    struct zip_t *z;
    int err;

    err = 0;
    if (password != NULL && password[0] != '\0') {
        z = zip_open_with_password_and_error(host, ZIP_DEFAULT_COMPRESSION_LEVEL,
                                             'w', password, &err);
    } else {
        z = zip_openwitherror(host, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w', &err);
    }
    if (z == NULL) {
        return map_err(err);
    }
    zip_close(z);
    return ZIPIO_OK;
}
