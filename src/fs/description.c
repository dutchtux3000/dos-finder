#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fs/description.h"
#include "platform/plat.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

/* Physical byte offsets allow a rewrite to copy all unrelated bytes, even
 * after a DOS EOF marker. ZIP input is already in memory. */
typedef struct {
    FILE *file;
    const unsigned char *data;
    long pos, length, start, end;
    int separator, encoding, error;
} Reader;

static int
next_byte(Reader *r)
{
    int c;

    if (r->file) {
        c = getc(r->file);
        if (c == EOF && ferror(r->file)) {
            r->error = EIO;
        }
    } else {
        c = r->pos < r->length ? r->data[r->pos] : EOF;
    }
    if (c != EOF) {
        r->pos++;
    }
    return c;
}

/* Unicode sidecars are display only. Keep the ASCII subset, substituting
 * unsupported glyphs, and recognize the Unicode U+00C2 application ID. */
static int
next_char(Reader *r)
{
    int c, b, count;

    c = next_byte(r);
    if (!r->encoding || c == EOF) {
        return c;
    }
    if (r->encoding == 8) {
        if (c < 128) {
            return c;
        }
        count = c < 224 ? 1 : c < 240 ? 2 : 3;
        c &= 127 >> (count + 1);
        while (count--) {
            b = next_byte(r);
            if (b < 128 || b >= 192) {
                r->error = EINVAL;
                return EOF;
            }
            c = (c << 6) | (b & 63);
        }
    } else {
        b = next_byte(r);
        if (b == EOF) {
            r->error = EINVAL;
            return EOF;
        }
        c = r->encoding == 16 ? c + b * 256 : b + c * 256;
    }
    return c < 128 || c == 194 ? c : '?';
}

static int
decode(FsDescription *d)
{
    char *p = d->row + d->offset, *out = d->text;
    char *tail = strchr(p, 4), *s;
    int marked = 0;

    for (s = tail; s; s = strchr(s + 2, 4)) {
        if (!s[1] || s[1] == 4) {
            return EINVAL;
        }
        if ((unsigned char)s[1] == 194) {
            if (marked || (s[2] && s[2] != 4)) {
                return EINVAL;
            }
            marked = 1;
        }
    }
    while (*p && p != tail) {
        if (marked && *p == '\\' && (p[1] == 'n' || p[1] == '\\')) {
            *out++ = p[1] == 'n' ? '\n' : '\\';
            p += 2;
        } else {
            *out++ = *p++;
        }
    }
    *out = 0;
    return 0;
}

static int
read_bom(Reader *r)
{
    int a, b;

    a = next_byte(r);
    b = next_byte(r);
    if (a == 255 && b == 254) {
        r->encoding = 16;
    } else if (a == 254 && b == 255) {
        r->encoding = -16;
    } else if (a == 239 && b == 187 && next_byte(r) == 191) {
        r->encoding = 8;
    } else {
        if (r->file && fseek(r->file, 0, SEEK_SET)) {
            return EIO;
        }
        r->pos = 0;
    }
    return 0;
}

static int
scan(Reader *r, const char *name, FsDescription *d, int exact)
{
    char line[DESC_LIMIT + 1], *key, *end;
    int c, n, last = 0, quoted;
    long start, pos;

    d->present = 1;
    if (read_bom(r)) {
        return EIO;
    }
    if (r->encoding) {
        d->editable = 0;
    }
    for (;;) {
        start = r->pos;
        n = 0;
        for (;;) {
            pos = r->pos;
            c = next_char(r);
            if (c == EOF || c == 26 || c == '\r' || c == '\n') {
                break;
            }
            if (!c || n == DESC_LIMIT) {
                return EINVAL;
            }
            line[n++] = (char)c;
        }
        if (r->error) {
            return r->error;
        }
        if (!n && c == '\n' && last == '\r' && d->row[0] && r->end == start) {
            r->end++;
        }
        line[n] = 0;
        quoted = line[0] == '"';
        key = line + quoted;
        end = quoted ? strchr(key, '"') : strpbrk(key, " \t");
        if (quoted && (!end || (end[1] != ' ' && end[1] != '\t'))) {
            return EINVAL;
        }
        if (end) {
            char delim = *end;
            int match;

            *end = 0;
            match = exact ? !strcmp(key, name) : !plat_pathcasecmp(key, name);
            *end = delim;
            if (match) {
                if (d->row[0]) {
                    return EEXIST;
                }
                strcpy(d->row, line);
                d->offset = (int)(end - line) + 1 + quoted;
                r->start = start;
                r->end = c == EOF || c == 26 ? pos : r->pos;
                if (decode(d)) {
                    return EINVAL;
                }
            }
        }
        if (c == EOF || c == 26) {
            if (!d->row[0]) {
                r->start = r->end = pos;
                r->separator = n != 0;
            }
            return 0;
        }
        last = c;
    }
}

int
desc_read_stream(FILE *file, const char *name, FsDescription *d)
{
    Reader r = {0};

    memset(d, 0, sizeof(*d));
    r.file = file;
    return scan(&r, name, d, 1);
}

static int
emit_comment(char *line, int (*visit)(void *, const char *, const char *), void *ctx)
{
    FsDescription d;
    char name[FS_NAME_N];
    char *key, *end, delim;
    int quoted, nlen;

    quoted = line[0] == '"';
    key = line + quoted;
    end = quoted ? strchr(key, '"') : strpbrk(key, " \t");
    if (quoted && (end == NULL || (end[1] != ' ' && end[1] != '\t'))) {
        return EINVAL;
    }
    if (end == NULL) {
        return 0;
    }
    delim = *end;
    *end = '\0';
    nlen = (int)strlen(key);
    if (nlen <= 0 || nlen >= FS_NAME_N) {
        *end = delim;
        return 0;
    }
    memcpy(name, key, (size_t)nlen + 1);
    *end = delim;
    memset(&d, 0, sizeof(d));
    memcpy(d.row, line, strlen(line) + 1);
    d.offset = (int)(end - line) + 1 + quoted;
    if (decode(&d) != 0) {
        return EINVAL;
    }
    return visit(ctx, name, d.text);
}

static int
walk_comments(Reader *r, int (*visit)(void *, const char *, const char *),
              int (*pump)(void *), void *ctx)
{
    char line[DESC_LIMIT + 1];
    int c, n, e;

    if (read_bom(r) != 0) {
        return EIO;
    }
    for (;;) {
        if (pump != NULL && pump(ctx) != 0) {
            return FS_ERR_CANCEL;
        }
        n = 0;
        for (;;) {
            c = next_char(r);
            if (c == EOF || c == 26 || c == '\r' || c == '\n') {
                break;
            }
            if (c == 0 || n == DESC_LIMIT) {
                return EINVAL;
            }
            line[n++] = (char)c;
        }
        if (r->error) {
            return r->error;
        }
        line[n] = '\0';
        if (n > 0) {
            e = emit_comment(line, visit, ctx);
            if (e != 0) {
                return e;
            }
        }
        if (c == EOF || c == 26) {
            return 0;
        }
    }
}

struct SideOpen {
    Reader reader;
    unsigned char *buf;
    int present;
};

static void
close_sidecar(struct SideOpen *open)
{
    if (open->reader.file != NULL) {
        fclose(open->reader.file);
        open->reader.file = NULL;
    }
    free(open->buf);
    open->buf = NULL;
}

static int
open_sidecar(const char *dir, const char *sidecar, struct SideOpen *open)
{
    char spelling[sizeof(DESC_NAME)];
    char side[FS_PATH_N];
    char host[PLAT_PATH_N];
    const char *use;
    unsigned long size, len;
    int is_dir, e;

    memset(open, 0, sizeof(*open));
    use = sidecar;
    if (use == NULL || use[0] == '\0') {
        memcpy(spelling, DESC_NAME, sizeof(spelling));
        if (!fs_zip_contains(dir)) {
            e = plat_find_sidecar(dir, spelling);
            if (e != 0) {
                return e;
            }
        }
        use = spelling;
    }
    if (fs_join(side, (int)sizeof(side), dir, use) != 0) {
        return ENAMETOOLONG;
    }
    if (fs_zip_contains(dir)) {
        is_dir = 0;
        size = 0;
        e = fs_zip_stat(side, &is_dir, &size, NULL);
        if (e == ENOENT || (e == 0 && is_dir)) {
            return 0;
        }
        if (e != 0) {
            return e;
        }
        /* Same cap Get Info uses before it reads a zip sidecar. */
        if (size > 1024UL * 1024UL) {
            return EFBIG;
        }
        if (size == 0) {
            open->present = 1;
            return 0;
        }
        open->buf = (unsigned char *)malloc((size_t)size);
        if (open->buf == NULL) {
            return ENOMEM;
        }
        e = fs_zip_read_into(side, open->buf, size, &len);
        if (e != 0) {
            free(open->buf);
            open->buf = NULL;
            return e;
        }
        open->reader.data = open->buf;
        open->reader.length = (long)len;
        open->present = 1;
        return 0;
    }
    if (plat_host_path(side, host, (int)sizeof(host)) != 0) {
        return FS_ERR_SANDBOX;
    }
    open->reader.file = fopen(host, "rb");
    if (open->reader.file == NULL) {
        return errno == ENOENT ? 0 : (errno ? errno : EIO);
    }
    open->present = 1;
    return 0;
}

int
desc_each_comment_present(const char *dir, const char *sidecar,
                          int (*visit)(void *ctx, const char *name, const char *text),
                          int (*pump)(void *ctx), void *ctx, int *present)
{
    struct SideOpen open;
    int e;

    if (present != NULL) {
        *present = 0;
    }
    if (dir == NULL || dir[0] == '\0' || visit == NULL) {
        return EINVAL;
    }
    e = open_sidecar(dir, sidecar, &open);
    if (present != NULL) {
        *present = open.present;
    }
    if (e != 0 || !open.present) {
        close_sidecar(&open);
        return e;
    }
    e = walk_comments(&open.reader, visit, pump, ctx);
    close_sidecar(&open);
    return e;
}

int
desc_each_comment(const char *dir, const char *sidecar,
                  int (*visit)(void *ctx, const char *name, const char *text),
                  int (*pump)(void *ctx), void *ctx)
{
    return desc_each_comment_present(dir, sidecar, visit, pump, ctx, NULL);
}

int
desc_walk_file(FILE *file, int (*visit)(void *ctx, const char *name, const char *text),
               int (*pump)(void *ctx), void *ctx)
{
    Reader r;

    if (file == NULL || visit == NULL) {
        return EINVAL;
    }
    memset(&r, 0, sizeof(r));
    r.file = file;
    return walk_comments(&r, visit, pump, ctx);
}

static int
side_path(const char *path, char *side, char *name)
{
    char dir[FS_PATH_N], spelling[sizeof(DESC_NAME)] = DESC_NAME;

    if (fs_parent(path, dir, sizeof(dir)) || fs_basename(path, name, FS_NAME_N)) {
        return EINVAL;
    }
    if (!fs_zip_is_inside(path)) {
        int err = plat_find_sidecar(dir, spelling);

        if (err) {
            return err;
        }
    }
    if (fs_join(side, FS_PATH_N, dir, spelling)) {
        return ENAMETOOLONG;
    }
    return 0;
}

static int
local_read(const char *path, FsDescription *d, Reader *r, char *side, char *host)
{
    char name[FS_NAME_N], parent[FS_PATH_N];
    int attrs, e;

    memset(d, 0, sizeof(*d));
    e = side_path(path, side, name);
    if (e) {
        return e;
    }
    if (fs_parent(path, parent, sizeof(parent))
        || plat_host_path(parent, host, PLAT_PATH_N)) {
        return EINVAL;
    }
    d->editable = plat_local_drive(fs_volume_of(path)) && !plat_readonly(host);
    if (plat_host_path(side, host, PLAT_PATH_N)) {
        return FS_ERR_SANDBOX;
    }
    r->file = fopen(host, "rb");
    if (!r->file) {
        d->present = errno != ENOENT;
        return d->present ? errno : 0;
    }
    d->present = 1;
    if (plat_get_attrs(host, &attrs) || (attrs & PLAT_ATTR_RDONLY)) {
        d->editable = 0;
    }
    return scan(r, name, d, 0);
}

int
desc_load(const char *path, FsDescription *d)
{
    char side[FS_PATH_N], host[PLAT_PATH_N], name[FS_NAME_N];
    Reader r = {0};
    struct stat st;
    int e;

    memset(d, 0, sizeof(*d));
    if (fs_zip_is_inside(path)) {
        unsigned long size, len;
        unsigned char *buf;
        int dir;

        e = side_path(path, side, name);
        if (e) {
            return e;
        }
        e = fs_zip_stat(side, &dir, &size, NULL);
        if (e || dir) {
            return e == ENOENT ? 0 : e;
        }
        d->present = 1;
        if (size > 1024UL * 1024) {
            return EFBIG;
        }
        buf = malloc(size + 1);
        if (!buf) {
            return ENOMEM;
        }
        e = fs_zip_read_into(side, buf, size, &len);
        if (!e) {
            r.data = buf;
            r.length = len;
            e = scan(&r, name, d, 0);
        }
        free(buf);
        return e;
    }
    if (plat_host_path(path, host, sizeof(host))) {
        return FS_ERR_SANDBOX;
    }
    if (stat(host, &st)) {
        return errno;
    }
    e = local_read(path, d, &r, side, host);
    if (r.file) {
        fclose(r.file);
    }
    d->serial = plat_floppy_serial(fs_volume_of(path));
    d->device = st.st_dev;
    d->inode = st.st_ino;
    d->modified = st.st_mtime;
    d->size = st.st_size;
    return e;
}

static int
copy_bytes(FILE *in, FILE *out, long count)
{
    char block[1024];

    while (count) {
        size_t want =
            count < 0 || count > (long)sizeof(block) ? sizeof(block) : (size_t)count;
        size_t got = fread(block, 1, want, in);

        if (got && fwrite(block, 1, got, out) != got) {
            return errno ? errno : EIO;
        }
        if (got < want) {
            return count < 0 && !ferror(in) ? 0 : EIO;
        }
        if (count > 0) {
            count -= (long)got;
        }
    }
    return 0;
}

static int
stage(Reader *r, FILE *out, const char *row)
{
    int e;

    if (r->file) {
        if (fseek(r->file, 0, SEEK_SET)) {
            return EIO;
        }
        e = copy_bytes(r->file, out, r->start);
        if (e) {
            return e;
        }
    }
    if (*row) {
        if ((r->separator && fputs("\r\n", out) == EOF) || fputs(row, out) == EOF
            || fputs("\r\n", out) == EOF) {
            return EIO;
        }
    }
    if (!r->file) {
        return 0;
    }
    if (fseek(r->file, r->end, SEEK_SET)) {
        return EIO;
    }
    return copy_bytes(r->file, out, -1);
}

/* Never truncate the original. DOS rename needs the target out of the
 * way, so retain a unique sibling backup until the new name is live. */
static int
commit(Reader *r, const char *side, const char *host, const char *row)
{
    char temp[PLAT_PATH_N], backup[PLAT_PATH_N], dir[FS_PATH_N], name[13],
        path[FS_PATH_N];
    int i, fd = -1, e = 0, attrs = PLAT_ATTR_HIDDEN, exists = r->file != NULL;
    FILE *out;
    struct stat st;

    if (!exists && !*row) {
        return 0;
    }
    if (strlen(row) + 2 > DESC_LIMIT) {
        return EFBIG;
    }
    if (exists && plat_get_attrs(host, &attrs)) {
        return EACCES;
    }
    if (fs_parent(side, dir, sizeof(dir))) {
        return EINVAL;
    }
    for (i = 0; i < 256; i++) {
        snprintf(name, sizeof(name), "~D%04X.BAK", i);
        if (fs_join(path, sizeof(path), dir, name)
            || plat_host_path(path, backup, sizeof(backup))) {
            return ENAMETOOLONG;
        }
        if (!stat(backup, &st) || errno != ENOENT) {
            continue;
        }
        snprintf(name, sizeof(name), "~D%04X.TMP", i);
        if (fs_join(path, sizeof(path), dir, name)
            || plat_host_path(path, temp, sizeof(temp))) {
            return ENAMETOOLONG;
        }
        fd = open(temp, O_WRONLY | O_CREAT | O_EXCL | O_BINARY, 0600);
        if (fd >= 0) {
            break;
        }
        if (errno != EEXIST) {
            return errno;
        }
    }
    if (fd < 0) {
        return EEXIST;
    }
    out = fdopen(fd, "wb");
    if (!out) {
        e = errno;
        close(fd);
    } else {
        e = stage(r, out, row);
        if (fclose(out) && !e) {
            e = errno ? errno : EIO;
        }
    }
    if (exists) {
        if (fclose(r->file) && !e) {
            e = EIO;
        }
        r->file = NULL;
    }
    if (!e && stat(temp, &st)) {
        e = errno;
    }
    if (!e && !*row && st.st_size <= 1) {
        int empty = st.st_size == 0;

        if (!empty) {
            FILE *check = fopen(temp, "rb");

            if (check) {
                empty = getc(check) == 26;
                fclose(check);
            }
        }
        if (empty) {
            unlink(temp);
            return unlink(host) ? errno : 0;
        }
    }
    if (!e && exists && rename(host, backup)) {
        e = errno;
    }
    if (!e) {
        /* Some DOS mounts associate attributes with the final name. */
        if (rename(temp, host)) {
            e = errno;
        } else {
            e = plat_set_attrs(host, attrs);
            if (e) {
                unlink(host);
            }
        }
        if (e && exists && rename(backup, host)) {
            plat_log("Description recovery file: %s", backup);
        } else if (!e && exists) {
            unlink(backup);
        }
    }
    if (e) {
        unlink(temp);
    }
    return e;
}

static int
build_row(char *row, const char *name, const FsDescription *d, const char *text)
{
    const char *s, *end;
    int multi = strchr(text, '\n') != NULL, n;

    if (d->row[0]) {
        n = d->offset;
        memcpy(row, d->row, n);
    } else {
        n = sprintf(row, strchr(name, ' ') ? "\"%s\" " : "%s ", name);
    }
    for (s = text; *s; s++) {
        if (*s == 4 || *s == 26 || *s == '\r') {
            return EINVAL;
        }
        if (n + 2 > DESC_LIMIT) {
            return EFBIG;
        }
        if (multi && (*s == '\\' || *s == '\n')) {
            row[n++] = '\\';
        }
        row[n++] = *s == '\n' ? 'n' : *s;
    }
    for (s = strchr(d->row, 4); s; s = end) {
        end = strchr(s + 2, 4);
        if ((unsigned char)s[1] != 194) {
            int len = end ? (int)(end - s) : (int)strlen(s);

            if (n + len > DESC_LIMIT) {
                return EFBIG;
            }
            memcpy(row + n, s, len);
            n += len;
        }
    }
    if (multi) {
        if (n + 2 > DESC_LIMIT) {
            return EFBIG;
        }
        row[n++] = 4;
        row[n++] = (char)194;
    }
    row[n] = 0;
    if (!*text && !strchr(row, 4)) {
        row[0] = 0;
    }
    return n + 2 > DESC_LIMIT ? EFBIG : 0;
}

int
desc_save(const char *path, FsDescription *d, const char *text)
{
    char side[FS_PATH_N], host[PLAT_PATH_N], name[FS_NAME_N], row[DESC_LIMIT + 1];
    FsDescription *now;
    Reader r = {0};
    struct stat st;
    int e;

    if (!d->editable) {
        return EACCES;
    }
    if (!strcmp(text, d->text)) {
        return 0;
    }
    if (plat_host_path(path, host, sizeof(host)) || stat(host, &st)) {
        return ENOENT;
    }
    if (d->serial != plat_floppy_serial(fs_volume_of(path))
        || d->device != (unsigned long)st.st_dev || d->inode != (unsigned long)st.st_ino
        || (!S_ISDIR(st.st_mode)
            && (d->modified != (unsigned long)st.st_mtime
                || d->size != (unsigned long)st.st_size))) {
        return EBUSY;
    }
    if (fs_basename(path, name, sizeof(name))) {
        return EINVAL;
    }
    e = build_row(row, name, d, text);
    if (e) {
        return e;
    }
    now = malloc(sizeof(*now));
    if (!now) {
        return ENOMEM;
    }
    e = local_read(path, now, &r, side, host);
    if (!e && !now->editable) {
        e = EACCES;
    }
    if (!e && strcmp(d->row, now->row)) {
        e = EBUSY;
    }
    if (!e) {
        e = commit(&r, side, host, row);
    }
    if (r.file) {
        fclose(r.file);
    }
    free(now);
    if (!e) {
        strcpy(d->row, row);
        strcpy(d->text, text);
        d->offset = 0;
        if (*row) {
            const char *end =
                row[0] == '"' ? strchr(row + 1, '"') + 1 : strpbrk(row, " \t");

            d->offset = (int)(end - row) + 1;
        }
        d->present = !access(host, F_OK);
        fs_note_change(side);
    }
    return e;
}

/* File operations carry the whole payload, including other programs' IDs. */
static int
transfer(const char *src, const char *dest, int remove_source, int prepare,
         FsHooks *hooks)
{
    char side[FS_PATH_N], host[PLAT_PATH_N], name[FS_NAME_N], row[DESC_LIMIT + 1];
    FsDescription *d;
    Reader r = {0};
    int e, n;
    long start, end;
    char original[FS_PATH_N];

    if (fs_basename(src, name, sizeof(name)) || !plat_pathcasecmp(name, DESC_NAME)) {
        return 0;
    }
    if (!dest && !plat_local_drive(fs_volume_of(src))) {
        return 0;
    }
    d = malloc(sizeof(*d));
    if (!d) {
        return ENOMEM;
    }
    e = local_read(src, d, &r, side, host);
    if (e == ENAMETOOLONG && !r.file) {
        e = 0;
    }
    if (e || !d->row[0]) {
        goto done;
    }
    if (r.encoding || (remove_source && !d->editable)) {
        e = EACCES;
        goto done;
    }
    if (!dest) {
        if (!prepare) {
            e = commit(&r, side, host, "");
        }
        goto done;
    }
    if (fs_basename(dest, name, sizeof(name)) || !plat_pathcasecmp(name, DESC_NAME)
        || !plat_local_drive(fs_volume_of(dest))) {
        goto done;
    }
    n = snprintf(row, sizeof(row), strchr(name, ' ') ? "\"%s\" %s" : "%s %s", name,
                 d->row + d->offset);
    if (n < 0 || n + 2 > DESC_LIMIT) {
        e = EFBIG;
        goto done;
    }
    if (!plat_pathcasecmp(src, dest)) {
        if (!prepare) {
            e = commit(&r, side, host, row);
        }
        goto done;
    }
    start = r.start;
    end = r.end;
    strcpy(original, side);
    fclose(r.file);
    memset(&r, 0, sizeof(r));
    e = local_read(dest, d, &r, side, host);
    if (!e && !d->editable) {
        e = EACCES;
    }
    if (e) {
        goto done;
    }
    if (prepare) {
        if (d->row[0] && strcmp(row, d->row)) {
            if (!hooks || !hooks->replace_description) {
                e = EEXIST;
            } else if (!hooks->replace_description(hooks->ctx, dest)) {
                e = FS_ERR_CANCEL;
            }
        }
        goto done;
    }
    if (remove_source && !d->row[0] && !plat_pathcasecmp(original, side)) {
        /* Same-folder rename changes only the key in one replacement. */
        r.start = start;
        r.end = end;
        r.separator = 0;
        e = commit(&r, side, host, row);
        goto done;
    }
    if (strcmp(row, d->row)) {
        e = commit(&r, side, host, row);
    }
    if (!e && remove_source) {
        if (r.file) {
            fclose(r.file);
        }
        r.file = NULL;
        e = desc_remove(src);
    }
done:
    if (r.file) {
        fclose(r.file);
    }
    free(d);
    return e;
}

int
desc_prepare(const char *src, const char *dest, int remove_source, FsHooks *hooks)
{
    return transfer(src, dest, remove_source, 1, hooks);
}

int
desc_copy(const char *src, const char *dest)
{
    return transfer(src, dest, 0, 0, NULL);
}

int
desc_remove(const char *path)
{
    return transfer(path, NULL, 1, 0, NULL);
}

int
desc_move(const char *src, const char *dest)
{
    return transfer(src, dest, 1, 0, NULL);
}
