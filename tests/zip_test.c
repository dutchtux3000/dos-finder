#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fs/fs.h"
#include "fs/description.h"
#include "platform/plat.h"
#include "zip/zipio.h"

static int fake_limits, fake_lfn = 1, fake_component = 255, fake_path = 260;
int __real_plat_name_limits(const char *dir, int *component, int *path);
int __wrap_plat_name_limits(const char *dir, int *component, int *path);

int
__wrap_plat_name_limits(const char *dir, int *component, int *path)
{
    if (fake_limits) {
        (void)dir;
        *component = fake_lfn ? fake_component : 12;
        *path = fake_path;
        return fake_lfn;
    }
    return __real_plat_name_limits(dir, component, path);
}

static int g_fail;

static const char k_long_full[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
static const char k_long_cut[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ01234";

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        g_fail = 1;
    } else {
        printf("ok: %s\n", msg);
    }
}

static int
name_eq(const char *a, const char *b)
{
    unsigned char ca, cb;

    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a != '\0' && *b != '\0') {
        ca = (unsigned char)tolower((unsigned char)*a);
        cb = (unsigned char)tolower((unsigned char)*b);
        if (ca != cb) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int
host_of(const char *logical, char *host, int n)
{
    if (plat_host_path(logical, host, n) != 0) {
        fprintf(stderr, "FAIL: host path %s\n", logical);
        g_fail = 1;
        return -1;
    }
    return 0;
}

static void
make_dir(const char *logical)
{
    char host[PLAT_PATH_N];

    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return;
    }
    if (mkdir(host, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "FAIL: mkdir %s\n", logical);
        g_fail = 1;
    }
}

static void
write_file(const char *logical, const void *data, unsigned long len)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return;
    }
    fp = fopen(host, "wb");
    if (fp == NULL) {
        fprintf(stderr, "FAIL: create %s\n", logical);
        g_fail = 1;
        return;
    }
    if (len > 0 && fwrite(data, 1, (size_t)len, fp) != (size_t)len) {
        fprintf(stderr, "FAIL: write %s\n", logical);
        g_fail = 1;
    }
    fclose(fp);
}

static int
read_file(const char *logical, char *buf, int n)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    size_t got;

    buf[0] = '\0';
    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return -1;
    }
    got = fread(buf, 1, (size_t)(n - 1), fp);
    fclose(fp);
    buf[got] = '\0';
    return (int)got;
}

static int
slurp(const char *logical, unsigned char **out, long *n)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    long sz;
    unsigned char *b;

    *out = NULL;
    *n = 0;
    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return -1;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    sz = ftell(fp);
    if (sz < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }
    b = (unsigned char *)malloc(sz > 0 ? (size_t)sz : 1);
    if (b == NULL) {
        fclose(fp);
        return -1;
    }
    if (sz > 0 && fread(b, 1, (size_t)sz, fp) != (size_t)sz) {
        free(b);
        fclose(fp);
        return -1;
    }
    fclose(fp);
    *out = b;
    *n = sz;
    return 0;
}

static int
file_same(const char *logical, const unsigned char *before, long n)
{
    unsigned char *now;
    long n2;
    int ok;

    now = NULL;
    n2 = 0;
    if (slurp(logical, &now, &n2) != 0) {
        return 0;
    }
    ok = (n2 == n && (n == 0 || memcmp(before, now, (size_t)n) == 0));
    free(now);
    return ok;
}

static int
find_label(const char *dir, const char *name, FolderEntry *out)
{
    FolderEntry ents[64];
    int n, i, e;

    n = 0;
    e = fs_list_dir(dir, ents, 64, &n);
    if (e != 0 && e != FS_ERR_TOOMANY) {
        return e;
    }
    for (i = 0; i < n; i++) {
        if (name_eq(ents[i].label, name)) {
            if (out != NULL) {
                *out = ents[i];
            }
            return 0;
        }
    }
    return ENOENT;
}

static int
copy_one(const char *src, const char *dest, int move)
{
    char buf[FS_PATH_N];
    char *srcs[1];

    strncpy(buf, src, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    srcs[0] = buf;
    return fs_copy(srcs, 1, dest, move, NULL);
}

static int
delete_one(const char *src)
{
    char buf[FS_PATH_N];
    char *srcs[1];

    strncpy(buf, src, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    srcs[0] = buf;
    return fs_delete(srcs, 1, NULL);
}

static int
zip_new(const char *logical, const char *password)
{
    char host[PLAT_PATH_N];

    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    return zipio_create(host, password);
}

static int
zip_add(const char *logical, const char *password, const char *entry, const char *text)
{
    char host[PLAT_PATH_N];
    unsigned long len;

    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    len = text != NULL ? (unsigned long)strlen(text) : 0;
    return zipio_write(host, password, entry, text != NULL ? text : "", len);
}

static unsigned long
crc32_of(const char *data, unsigned long len)
{
    static unsigned long table[256];
    static int ready;
    unsigned long crc, i, c, k;
    const unsigned char *p;

    if (!ready) {
        for (i = 0; i < 256; i++) {
            c = i;
            for (k = 0; k < 8; k++) {
                if (c & 1UL) {
                    c = 0xEDB88320UL ^ (c >> 1);
                } else {
                    c >>= 1;
                }
            }
            table[i] = c;
        }
        ready = 1;
    }
    crc = 0xFFFFFFFFUL;
    p = (const unsigned char *)(data != NULL ? data : "");
    for (i = 0; i < len; i++) {
        crc = table[(crc ^ p[i]) & 0xffUL] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFUL;
}

static void
wr16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v & 0xff);
    p[1] = (unsigned char)((v >> 8) & 0xff);
}

static void
wr32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xff);
    p[1] = (unsigned char)((v >> 8) & 0xff);
    p[2] = (unsigned char)((v >> 16) & 0xff);
    p[3] = (unsigned char)((v >> 24) & 0xff);
}

struct RawEnt {
    const char *name;
    const char *data;
    unsigned long len;
    unsigned method;
    unsigned flags;
    unsigned ver_made;
    unsigned long ext_attr;
    unsigned long cd_local;
    int force_local;
    unsigned dos_time;
    unsigned dos_date;
    const unsigned char *raw;
    unsigned long raw_len;
    unsigned long uncomp_len;
    int use_raw;
};

static int
build_zip(const char *logical, const struct RawEnt *ents, int nent)
{
    unsigned char buf[8192];
    unsigned long local_at[16];
    unsigned long crc, cd_off, len, clen, ulen;
    const unsigned char *bytes;
    unsigned char *p;
    char host[PLAT_PATH_N];
    FILE *fp;
    int i, namelen, ver;

    if (nent < 0 || nent > 16) {
        return -1;
    }
    len = 0;
    for (i = 0; i < nent; i++) {
        namelen = (int)strlen(ents[i].name);
        if (ents[i].use_raw) {
            bytes = ents[i].raw != NULL ? ents[i].raw : (const unsigned char *)"";
            clen = ents[i].raw_len;
            ulen = ents[i].uncomp_len;
        } else {
            bytes = (const unsigned char *)(ents[i].data != NULL ? ents[i].data : "");
            clen = ents[i].len;
            ulen = ents[i].len;
        }
        if (len + 30UL + (unsigned long)namelen + clen + 64UL > sizeof(buf)) {
            return -1;
        }
        local_at[i] = len;
        crc = crc32_of(ents[i].use_raw ? ents[i].data : (const char *)bytes, ulen);
        p = buf + len;
        wr32(p, 0x04034b50UL);
        wr16(p + 4, 20);
        wr16(p + 6, ents[i].flags);
        wr16(p + 8, ents[i].method);
        wr16(p + 10, ents[i].dos_time);
        wr16(p + 12, ents[i].dos_date);
        wr32(p + 14, crc);
        wr32(p + 18, clen);
        wr32(p + 22, ulen);
        wr16(p + 26, (unsigned)namelen);
        wr16(p + 28, 0);
        memcpy(p + 30, ents[i].name, (size_t)namelen);
        if (clen > 0) {
            memcpy(p + 30 + namelen, bytes, (size_t)clen);
        }
        len += 30UL + (unsigned long)namelen + clen;
    }
    cd_off = len;
    for (i = 0; i < nent; i++) {
        namelen = (int)strlen(ents[i].name);
        if (ents[i].use_raw) {
            bytes = ents[i].raw != NULL ? ents[i].raw : (const unsigned char *)"";
            clen = ents[i].raw_len;
            ulen = ents[i].uncomp_len;
        } else {
            bytes = (const unsigned char *)(ents[i].data != NULL ? ents[i].data : "");
            clen = ents[i].len;
            ulen = ents[i].len;
        }
        if (len + 46UL + (unsigned long)namelen + 22UL > sizeof(buf)) {
            return -1;
        }
        crc = crc32_of(ents[i].use_raw ? ents[i].data : (const char *)bytes, ulen);
        ver = ents[i].ver_made != 0 ? (int)ents[i].ver_made : 20;
        p = buf + len;
        wr32(p, 0x02014b50UL);
        wr16(p + 4, (unsigned)ver);
        wr16(p + 6, 20);
        wr16(p + 8, ents[i].flags);
        wr16(p + 10, ents[i].method);
        wr16(p + 12, ents[i].dos_time);
        wr16(p + 14, ents[i].dos_date);
        wr32(p + 16, crc);
        wr32(p + 20, clen);
        wr32(p + 24, ulen);
        wr16(p + 28, (unsigned)namelen);
        wr16(p + 30, 0);
        wr16(p + 32, 0);
        wr16(p + 34, 0);
        wr16(p + 36, 0);
        wr32(p + 38, ents[i].ext_attr);
        if (ents[i].force_local) {
            wr32(p + 42, ents[i].cd_local);
        } else {
            wr32(p + 42, local_at[i]);
        }
        memcpy(p + 46, ents[i].name, (size_t)namelen);
        len += 46UL + (unsigned long)namelen;
    }
    if (len + 22 > sizeof(buf)) {
        return -1;
    }
    p = buf + len;
    wr32(p, 0x06054b50UL);
    wr16(p + 4, 0);
    wr16(p + 6, 0);
    wr16(p + 8, (unsigned)nent);
    wr16(p + 10, (unsigned)nent);
    wr32(p + 12, len - cd_off);
    wr32(p + 16, cd_off);
    wr16(p + 20, 0);
    len += 22;
    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "wb");
    if (fp == NULL) {
        return -1;
    }
    if (fwrite(buf, 1, (size_t)len, fp) != (size_t)len) {
        fclose(fp);
        return -1;
    }
    fclose(fp);
    return 0;
}

static void
raw_set(struct RawEnt *e, const char *name, const char *data)
{
    memset(e, 0, sizeof(*e));
    e->name = name;
    e->data = data;
    e->len = data != NULL ? (unsigned long)strlen(data) : 0;
}

static int
read_entry(const char *logical, char *buf, int n, unsigned long *len)
{
    void *p;
    unsigned char *direct;
    unsigned long direct_len;
    unsigned long got;
    int e;

    p = NULL;
    got = 0;
    e = fs_zip_read(logical, &p, &got);
    if (e != 0) {
        return e;
    }
    direct = (unsigned char *)malloc((size_t)got + 2u);
    expect(direct != NULL, "allocate guarded ZIP destination");
    if (direct != NULL) {
        memset(direct, 0x5a, (size_t)got + 2u);
        direct_len = 99;
        expect(
            fs_zip_read_into(logical, direct, got, &direct_len) == 0
                && direct_len == got
                && (got == 0 || memcmp(direct, p, (size_t)got) == 0)
                && direct[got] == 0x5a && direct[got + 1ul] == 0x5a,
            "caller-buffer ZIP read matches allocating read without touching guards");
        if (got > 0) {
            memset(direct, 0x5a, (size_t)got + 2u);
            direct_len = 99;
            expect(fs_zip_read_into(logical, direct, got - 1ul, &direct_len) == EFBIG
                       && direct_len == 0 && direct[0] == 0x5a && direct[got] == 0x5a,
                   "too-small ZIP destination fails without writes");
        }
        free(direct);
    }
    if (got >= (unsigned long)n) {
        free(p);
        return -1;
    }
    if (p != NULL && got > 0) {
        memcpy(buf, p, (size_t)got);
    }
    buf[got] = '\0';
    if (len != NULL) {
        *len = got;
    }
    free(p);
    return 0;
}

static void
test_archive(void)
{
    FolderEntry ent;
    char title[64];
    char text[32];
    char *srcs[1];
    char *names[1];
    char src[FS_PATH_N];
    char destname[16];
    unsigned long len;
    int e, is_dir;

    expect(zip_new("C:/A.ZIP", NULL) == 0, "create A.ZIP");
    expect(zip_add("C:/A.ZIP", NULL, "dir/file.txt", "hello") == 0, "add dir/file.txt");
    expect(zip_add("C:/A.ZIP", NULL, "safe.txt", "safe!") == 0, "add safe.txt");
    expect(zip_add("C:/A.ZIP", NULL, "inner.zip", "nested") == 0,
           "add nested zip entry");

    expect(fs_zip_is_file("C:/A.ZIP") == 1, "A.ZIP is an archive file");
    expect(fs_zip_is_inside("C:/A.ZIP") == 0, "archive root is not an entry");
    expect(fs_zip_contains("C:/A.ZIP") == 1, "archive path is a zip path");
    expect(fs_is_dir("C:/A.ZIP") == 0, "archive file is not a host directory");
    expect(fs_zip_title("C:/A.ZIP", title, (int)sizeof(title)) == 0
               && strcmp(title, "A.ZIP") == 0,
           "title is the archive name");
    expect(fs_zip_title("C:/A.ZIP/dir", title, (int)sizeof(title)) == 0
               && strcmp(title, "A.ZIP/dir") == 0,
           "title adds the inner path");
    expect(fs_zip_writable("C:/A.ZIP/safe.txt") == 1, "entry is writable");

    expect(find_label("C:/A.ZIP", "dir", &ent) == 0 && (ent.attr & FS_ATTR_DIR) != 0,
           "implicit dir is a folder");
    expect(find_label("C:/A.ZIP", "file.txt", NULL) == ENOENT,
           "inner file is not at the root");
    expect(find_label("C:/A.ZIP", "safe.txt", &ent) == 0
               && (ent.attr & FS_ATTR_DIR) == 0 && ent.size == 5,
           "safe.txt is a 5-byte file");
    expect(find_label("C:/A.ZIP/dir", "file.txt", &ent) == 0
               && (ent.attr & FS_ATTR_DIR) == 0 && ent.size == 5,
           "next level shows file.txt");
    expect(fs_is_dir("C:/A.ZIP/dir") == 1, "inner folder is a directory");
    expect(read_entry("C:/A.ZIP/dir/file.txt", text, (int)sizeof(text), &len) == 0
               && len == 5 && strcmp(text, "hello") == 0,
           "read file.txt");

    expect(find_label("C:/A.ZIP", "inner.zip", &ent) == 0
               && (ent.attr & FS_ATTR_DIR) == 0 && ent.size == 6,
           "nested zip is a file");
    expect(fs_zip_is_file("C:/A.ZIP/inner.zip") == 0, "nested zip is not an archive");
    expect(fs_zip_is_inside("C:/A.ZIP/inner.zip") == 1, "nested zip is an entry");
    expect(fs_is_dir("C:/A.ZIP/inner.zip") == 0, "nested zip is not a folder");

    expect(copy_one("C:/A.ZIP/dir", "C:/A.ZIP/dir", 0) == FS_ERR_SELF,
           "copy a folder into itself");
    expect(read_entry("C:/A.ZIP/dir/file.txt", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "hello") == 0,
           "self-copy leaves the entry");

    make_dir("C:/OUT");
    expect(copy_one("C:/A.ZIP", "C:/OUT", 0) == 0, "copy the archive file out");
    expect(fs_zip_is_file("C:/OUT/A.ZIP") == 1, "copied archive is still a zip");
    expect(copy_one("C:/A.ZIP/safe.txt", "C:/OUT", 0) == 0, "copy a file out");
    expect(read_file("C:/OUT/safe.txt", text, (int)sizeof(text)) == 5
               && strcmp(text, "safe!") == 0,
           "extracted safe.txt");
    expect(copy_one("C:/A.ZIP/dir", "C:/OUT", 0) == 0, "copy a folder out");
    expect(read_file("C:/OUT/dir/file.txt", text, (int)sizeof(text)) == 5
               && strcmp(text, "hello") == 0,
           "extracted dir/file.txt");

    write_file("C:/HI.TXT", "hi-there", 8);
    make_dir("C:/TREE");
    write_file("C:/TREE/B.TXT", "bee", 3);
    expect(copy_one("C:/HI.TXT", "C:/A.ZIP", 0) == 0, "copy a file in");
    expect(copy_one("C:/TREE", "C:/A.ZIP", 0) == 0, "copy a folder in");
    expect(read_entry("C:/A.ZIP/HI.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "hi-there") == 0,
           "archive has HI.TXT");
    expect(fs_is_dir("C:/A.ZIP/TREE") == 1, "copied folder is a directory");
    expect(read_entry("C:/A.ZIP/TREE/B.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "bee") == 0,
           "archive has TREE/B.TXT");

    expect(delete_one("C:/A.ZIP/safe.txt") == 0, "delete an entry");
    expect(fs_exists("C:/A.ZIP/safe.txt") == 0, "deleted entry is gone");
    expect(read_file("C:/OUT/safe.txt", text, (int)sizeof(text)) == 5,
           "copy out is independent of the archive");
    expect(find_label("C:/OUT/A.ZIP", "safe.txt", NULL) == 0,
           "copied archive still has safe.txt");

    expect(fs_rename("C:/A.ZIP/dir/file.txt", "NEWER.TXT") == 0, "rename an entry");
    expect(fs_exists("C:/A.ZIP/dir/file.txt") == 0, "old entry name is gone");
    expect(read_entry("C:/A.ZIP/dir/NEWER.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "hello") == 0,
           "renamed entry keeps its bytes");
    expect(fs_zip_write("C:/A.ZIP/dir/NEWER.TXT", "a\r\nb", 4) == 0, "write an entry");
    expect(read_entry("C:/A.ZIP/dir/NEWER.TXT", text, (int)sizeof(text), &len) == 0
               && len == 4 && memcmp(text, "a\r\nb", 4) == 0,
           "CRLF bytes round-trip");

    {
        FsDescription d;
        const char *path = "C:/A.ZIP/dir/NEWER.TXT";
        char *side = "C:/A.ZIP/dir/descript.ion";
        const char *row = "NEWER.TXT A\\nB\004\302\r\n";

        expect(!desc_load(path, &d) && !d.present && !d.editable, "no ZIP sidecar");
        expect(!fs_zip_write(side, row, strlen(row)) && !desc_load(path, &d)
                   && d.present && !d.editable && !strcmp(d.text, "A\nB"),
               "ZIP comment is read only");
        expect(desc_save(path, &d, "change") == EACCES, "ZIP comment cannot be saved");
        expect(!fs_delete(&side, 1, NULL), "remove ZIP comment fixture");
    }
    expect(fs_mkdir("C:/A.ZIP", "SUB") == 0, "new folder inside the archive");
    expect(fs_is_dir("C:/A.ZIP/SUB") == 1, "new folder is a directory");
    expect(fs_mkdir("C:/A.ZIP", "SUB") == EEXIST, "new folder refuses a duplicate");

    is_dir = 0;
    expect(fs_zip_stat("C:/A.ZIP/SUB", &is_dir, &len, NULL) == 0 && is_dir == 1,
           "stat of a folder");
    {
        void *folder_buf;
        folder_buf = (void *)1;
        expect(fs_zip_read("C:/A.ZIP/SUB", &folder_buf, &len) == EISDIR
                   && folder_buf == NULL,
               "reading a folder is EISDIR");
    }
    expect(fs_zip_write("C:/A.ZIP", "x", 1) == EISDIR,
           "writing the archive root is EISDIR");

    expect(copy_one("C:/A.ZIP/HI.TXT", "C:/OUT", 1) == 0, "move a file out");
    expect(fs_exists("C:/A.ZIP/HI.TXT") == 0, "moved entry is gone");
    expect(read_file("C:/OUT/HI.TXT", text, (int)sizeof(text)) == 8
               && strcmp(text, "hi-there") == 0,
           "moved file has its bytes");

    strncpy(src, "C:/A.ZIP", sizeof(src) - 1);
    src[sizeof(src) - 1] = '\0';
    strncpy(destname, "COPY.ZIP", sizeof(destname) - 1);
    destname[sizeof(destname) - 1] = '\0';
    srcs[0] = src;
    names[0] = destname;
    e = fs_copy_as(srcs, 1, "C:/", names, 0, NULL);
    expect(e == 0 && fs_zip_is_file("C:/COPY.ZIP") == 1,
           "copy the archive under a new name");
    (void)is_dir;
}

static void
test_real_dir_and_rejects(void)
{
    FolderModel *m;
    FolderEntry ent;
    char text[32];
    unsigned char *before;
    long nbefore;
    int enc, e;

    make_dir("C:/REAL.ZIP");
    write_file("C:/REAL.ZIP/CHILD.TXT", "x", 1);
    expect(fs_zip_is_file("C:/REAL.ZIP") == 0,
           "directory named .ZIP is not an archive");
    expect(fs_zip_contains("C:/REAL.ZIP") == 0,
           "directory named .ZIP is a real folder");
    expect(fs_is_dir("C:/REAL.ZIP") == 1, "REAL.ZIP is a directory");
    expect(find_label("C:/REAL.ZIP", "CHILD.TXT", &ent) == 0
               && (ent.attr & FS_ATTR_DIR) == 0,
           "real directory lists its child");
    expect(fs_zip_title("C:/REAL.ZIP", text, (int)sizeof(text)) != 0,
           "a real directory has no zip title");

    write_file("C:/NO.ZIP", "hello", 5);
    enc = 1;
    expect(fs_zip_probe("C:/NO.ZIP", &enc) == FS_ERR_NOTZIP && enc == 0,
           "plain file is not a zip");
    expect(strstr(fs_err_text(FS_ERR_NOTZIP), "not a zip") != NULL,
           "not-a-zip alert text");
    e = fs_list_dir("C:/NO.ZIP", &ent, 1, &enc);
    expect(e == FS_ERR_NOTZIP, "listing a non-zip does not succeed empty");
    m = fs_model_acquire("C:/NO.ZIP");
    expect(m != NULL && m->load_err == FS_ERR_NOTZIP && m->listing.n == 0,
           "model records that the file is not a zip");
    fs_model_release(m);
    expect(read_file("C:/NO.ZIP", text, (int)sizeof(text)) == 5
               && strcmp(text, "hello") == 0,
           "rejected file is unchanged");

    before = NULL;
    nbefore = 0;
    write_file("C:/EMPTY.ZIP",
               "PK\x05\x06"
               "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0",
               22);
    expect(fs_zip_is_file("C:/EMPTY.ZIP") == 1, "empty archive is a zip file");
    m = fs_model_acquire("C:/EMPTY.ZIP");
    expect(m != NULL && m->load_err == 0 && m->listing.n == 0,
           "empty archive is an empty folder");
    fs_model_release(m);
    expect(slurp("C:/EMPTY.ZIP", &before, &nbefore) == 0, "read empty archive");
    free(before);
}

static void
test_unsafe_long_and_trunc(void)
{
    struct RawEnt ents[6];
    ZipioEnt zents[4];
    FolderEntry ent;
    char host[PLAT_PATH_N];
    char dest[PLAT_PATH_N];
    char path[FS_PATH_N];
    char entry[80];
    char text[32];
    int n, trunc;
    unsigned long len;

    raw_set(&ents[0], "../x", "no");
    raw_set(&ents[1], "/abs", "no");
    raw_set(&ents[2], "C:/x", "no");
    raw_set(&ents[3], "foo/../../x", "no");
    raw_set(&ents[4], "dir/file.txt", "hello");
    raw_set(&ents[5], "safe.txt", "SAFE");
    expect(build_zip("C:/BAD.ZIP", ents, 6) == 0, "build archive with unsafe names");
    expect(find_label("C:/BAD.ZIP", "dir", &ent) == 0 && (ent.attr & FS_ATTR_DIR) != 0,
           "safe folder is listed");
    expect(find_label("C:/BAD.ZIP", "safe.txt", &ent) == 0 && ent.size == 4,
           "safe file is listed");
    expect(find_label("C:/BAD.ZIP", "foo", NULL) == ENOENT, "dotdot parent is skipped");
    expect(find_label("C:/BAD.ZIP", "x", NULL) == ENOENT, "dotdot name is skipped");
    expect(find_label("C:/BAD.ZIP", "abs", NULL) == ENOENT, "absolute name is skipped");
    {
        FolderEntry all[8];
        int count;
        count = 0;
        expect(fs_list_dir("C:/BAD.ZIP", all, 8, &count) == 0 && count == 2,
               "only the two safe names are listed");
    }
    expect(read_entry("C:/BAD.ZIP/dir/file.txt", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "hello") == 0,
           "safe entry can be read");
    expect(host_of("C:/BAD.ZIP", host, (int)sizeof(host)) == 0, "bad zip host");
    expect(host_of("C:/OUT/LEAK.TXT", dest, (int)sizeof(dest)) == 0, "leak dest");
    expect(zipio_extract(host, NULL, "../x", dest) == ZIPIO_BADNAME,
           "extract rejects ..");
    expect(zipio_extract(host, NULL, "/abs", dest) == ZIPIO_BADNAME,
           "extract rejects an absolute name");
    expect(zipio_extract(host, NULL, "C:/x", dest) == ZIPIO_BADNAME,
           "extract rejects a drive letter");
    expect(read_file("C:/OUT/LEAK.TXT", text, (int)sizeof(text)) < 0,
           "rejected extract writes nothing");

    sprintf(entry, "%s/CHILD.TXT", k_long_full);
    expect(zip_new("C:/LONG.ZIP", NULL) == 0, "create LONG.ZIP");
    expect(zip_add("C:/LONG.ZIP", NULL, entry, "kid") == 0, "add a long component");
    sprintf(entry, "%s other/OTHER.TXT", k_long_full);
    expect(zip_add("C:/LONG.ZIP", NULL, entry, "two") == 0,
           "add same-prefix long component");
    {
        FolderEntry longrows[4];
        int rows;
        rows = 0;
        expect(fs_list_dir("C:/LONG.ZIP", longrows, 4, &rows) == 0 && rows == 2,
               "zip names differing after 31 bytes stay distinct");
        expect(find_label("C:/LONG.ZIP", k_long_cut, NULL) == ENOENT,
               "cut zip component never aliases a full name");
        sprintf(path, "C:/LONG.ZIP/%s", k_long_cut);
        expect(!fs_is_dir(path), "zip path lookup rejects a truncated component alias");
    }
    expect((int)strlen(k_long_cut) == 31, "cut label is 31 characters");
    expect(find_label("C:/LONG.ZIP", k_long_full, &ent) == 0
               && (ent.attr & FS_ATTR_DIR) != 0,
           "long component is a folder label");
    sprintf(path, "C:/LONG.ZIP/%s", k_long_full);
    expect(find_label(path, "CHILD.TXT", &ent) == 0 && ent.size == 3,
           "full long path opens the child");

    expect(zip_new("C:/MANY.ZIP", NULL) == 0, "create MANY.ZIP");
    expect(zip_add("C:/MANY.ZIP", NULL, "A.TXT", "a") == 0, "add A.TXT");
    expect(zip_add("C:/MANY.ZIP", NULL, "B.TXT", "b") == 0, "add B.TXT");
    expect(zip_add("C:/MANY.ZIP", NULL, "C.TXT", "c") == 0, "add C.TXT");
    expect(host_of("C:/MANY.ZIP", host, (int)sizeof(host)) == 0, "many host");
    n = 0;
    trunc = 0;
    expect(zipio_list(host, NULL, "", zents, 2, &n, &trunc) == 0 && n == 2
               && trunc == 1,
           "list stops at max and sets truncated");
    expect(strcmp(zents[0].name, "A.TXT") == 0 && strcmp(zents[1].name, "B.TXT") == 0,
           "truncated list keeps the first names");
    {
        FolderEntry few[2];
        int got;
        got = 0;
        expect(fs_zip_list("C:/MANY.ZIP", few, 2, &got) == FS_ERR_TOOMANY && got == 2,
               "folder list reports too many names");
    }
}

static void
test_password(void)
{
    char host[PLAT_PATH_N];
    char name[16];
    char *names[1];
    void *buf;
    unsigned long len;
    FolderEntry ent;
    int enc, e;

    expect(zip_new("C:/PASS.ZIP", "secret") == 0, "create encrypted archive");
    expect(zip_add("C:/PASS.ZIP", "secret", "a.txt", "alpha") == 0, "add a.txt");
    expect(zip_add("C:/PASS.ZIP", "secret", "b.txt", "bravo") == 0, "add b.txt");
    expect(host_of("C:/PASS.ZIP", host, (int)sizeof(host)) == 0, "pass host");
    expect(zipio_password_ok(host, "nope") == 0, "wrong password fails");
    expect(zipio_password_ok(host, "secret") == 1, "right password opens");
    enc = 0;
    expect(fs_zip_probe("C:/PASS.ZIP", &enc) == 0 && enc == 1,
           "probe reports traditional encryption");
    expect(fs_zip_have_password("C:/PASS.ZIP") == 0, "probe does not cache a password");
    e = fs_list_dir("C:/PASS.ZIP", &ent, 1, &enc);
    expect(e == FS_ERR_ZIPPASS, "list without a password is refused");
    expect(strstr(fs_err_text(FS_ERR_ZIPPASS), "password") != NULL,
           "password alert text");
    fs_zip_set_password("C:/PASS.ZIP", "secret");
    expect(find_label("C:/PASS.ZIP", "a.txt", NULL) == 0
               && find_label("C:/PASS.ZIP", "b.txt", NULL) == 0,
           "right password lists both files");
    strcpy(name, "a.txt");
    names[0] = name;
    expect(zipio_delete(host, "secret", names, 1) == 0, "delete one encrypted entry");
    buf = NULL;
    len = 0;
    expect(zipio_read(host, "secret", "b.txt", &buf, &len) == 0 && len == 5
               && buf != NULL && memcmp(buf, "bravo", 5) == 0,
           "the other encrypted entry is unchanged");
    free(buf);
    expect(fs_rename("C:/PASS.ZIP", "PASS2.ZIP") == 0, "rename the archive file");
    expect(fs_zip_have_password("C:/PASS2.ZIP") == 1, "password follows the archive");
    expect(find_label("C:/PASS2.ZIP", "b.txt", NULL) == 0,
           "renamed archive still lists");
    expect(fs_exists("C:/PASS.ZIP") == 0, "old archive name is gone");
}

static void
test_aes_seek_symlink_case(void)
{
    struct RawEnt ent;
    unsigned char *before;
    long nbefore;
    FolderEntry found;
    char host[PLAT_PATH_N];
    char dest[PLAT_PATH_N];
    char text[32];
    struct stat st;
    int enc;

    raw_set(&ent, "a.txt", "secret!!");
    ent.method = 99;
    expect(build_zip("C:/AES.ZIP", &ent, 1) == 0, "build AES archive");
    expect(slurp("C:/AES.ZIP", &before, &nbefore) == 0, "snapshot AES archive");
    enc = 0;
    expect(fs_zip_probe("C:/AES.ZIP", &enc) == FS_ERR_ZIPAES && enc == 0,
           "AES is refused");
    expect(strstr(fs_err_text(FS_ERR_ZIPAES), "encryption") != NULL, "AES alert text");
    expect(fs_list_dir("C:/AES.ZIP", &found, 1, &enc) == FS_ERR_ZIPAES,
           "AES does not open as an empty folder");
    expect(file_same("C:/AES.ZIP", before, nbefore), "AES archive is unchanged");
    free(before);

    raw_set(&ent, "a.txt", "big");
    ent.force_local = 1;
    ent.cd_local = 0x80000000UL;
    expect(build_zip("C:/BIG.ZIP", &ent, 1) == 0, "build archive with a huge offset");
    expect(slurp("C:/BIG.ZIP", &before, &nbefore) == 0, "snapshot huge archive");
    expect(fs_zip_probe("C:/BIG.ZIP", &enc) == FS_ERR_ZIPSEEK,
           "offset past signed 32-bit is refused");
    expect(strstr(fs_err_text(FS_ERR_ZIPSEEK), "too large") != NULL, "seek alert text");
    expect(file_same("C:/BIG.ZIP", before, nbefore), "huge archive is unchanged");
    free(before);

    raw_set(&ent, "LINK", "target");
    ent.ver_made = 0x0314;
    ent.ext_attr = 0xA0000000UL;
    expect(build_zip("C:/LINK.ZIP", &ent, 1) == 0, "build symlink entry");
    expect(find_label("C:/LINK.ZIP", "LINK", &found) == 0
               && (found.attr & FS_ATTR_DIR) == 0 && found.size == 6,
           "symlink entry is shown as a file");
    make_dir("C:/OUT");
    expect(copy_one("C:/LINK.ZIP/LINK", "C:/OUT", 0) == 0, "copy symlink entry out");
    expect(host_of("C:/OUT/LINK", dest, (int)sizeof(dest)) == 0, "link host");
    expect(lstat(dest, &st) == 0 && S_ISREG(st.st_mode) && !S_ISLNK(st.st_mode),
           "extracted symlink is a regular file");
    expect(read_file("C:/OUT/LINK", text, (int)sizeof(text)) == 6
               && strcmp(text, "target") == 0,
           "symlink payload is the file bytes");
    expect(host_of("C:/LINK.ZIP", host, (int)sizeof(host)) == 0, "link zip host");
    expect(zipio_extract(host, NULL, "LINK", dest) == 0, "extract symlink again");
    expect(lstat(dest, &st) == 0 && S_ISREG(st.st_mode),
           "second extract is still a regular file");

    expect(zip_new("C:/case.ZiP", NULL) == 0, "create mixed-case extension");
    expect(zip_add("C:/case.ZiP", NULL, "note.txt", "n") == 0, "add note.txt");
    expect(fs_zip_is_file("C:/case.ZiP") == 1, ".ZiP is an archive");
    expect(find_label("C:/case.ZiP", "note.txt", NULL) == 0, ".ZiP lists its entry");
    expect(zip_new("C:/a.zip", NULL) == 0, "create lowercase .zip");
    expect(zip_add("C:/a.zip", NULL, "note.txt", "n") == 0, "add lowercase entry");
    expect(fs_zip_is_file("C:/a.zip") == 1, ".zip is an archive");
}

/* PKZIP implode streams. unzip -t accepts the same bytes. */
static const unsigned char k_imp_a[] = {
    3,   245, 245, 245, 245, 3,   245, 245, 245, 245, 145, 150, 101,
    203, 246, 45,  72,  179, 114, 223, 182, 5,   73,  244, 233, 84,
    144, 70,  211, 186, 37,  91,  86,  174, 203, 134, 10};
static const unsigned char k_imp_b[] = {3,   245, 245, 245, 245, 3,   245, 245,
                                        245, 245, 195, 138, 9,   254, 29};
static const unsigned char k_imp_c[] = {15,  247, 247, 247, 247, 247, 247, 247, 247,
                                        247, 247, 247, 247, 247, 247, 247, 247, 3,
                                        245, 245, 245, 245, 3,   245, 245, 245, 245,
                                        203, 151, 45,  93,  7,   240, 3,   13};
static const unsigned char k_imp_d[] = {3,   245, 245, 245, 245, 3,  245, 245,
                                        245, 245, 181, 0,   63,  64, 0};

/* PKZIP shrink streams. unzip -t accepts the same bytes. */
static const unsigned char k_shr_hi[] = {104, 210, 0};
static const unsigned char k_shr_z[] = {90, 2, 10, 28, 72, 176, 160, 193, 131, 3, 1};

static void
raw_implode(struct RawEnt *e, const char *name, const char *text,
            const unsigned char *raw, unsigned long raw_len, unsigned flags)
{
    memset(e, 0, sizeof(*e));
    e->name = name;
    e->data = text;
    e->method = 6;
    e->flags = flags;
    e->raw = raw;
    e->raw_len = raw_len;
    e->uncomp_len = (unsigned long)strlen(text);
    e->use_raw = 1;
}

static int
copy_host(const char *src_host, const char *logical)
{
    char host[PLAT_PATH_N];
    char buf[4096];
    FILE *in, *out;
    size_t n;

    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    in = fopen(src_host, "rb");
    if (in == NULL) {
        return -1;
    }
    out = fopen(host, "wb");
    if (out == NULL) {
        fclose(in);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            return -1;
        }
    }
    fclose(in);
    if (fclose(out) != 0) {
        return -1;
    }
    return 0;
}

static void
test_implode(const char *repo)
{
    struct RawEnt ents[4];
    char text[128];
    char text3[84];
    char text4[72];
    char path[512];
    char got[8192];
    unsigned long len;
    void *p;
    int e;

    raw_implode(&ents[0], "A.TXT", "Hello from DOS Finder.\r\n", k_imp_a,
                (unsigned long)sizeof(k_imp_a), 0);
    raw_implode(&ents[1], "B.TXT", "abababababab", k_imp_b,
                (unsigned long)sizeof(k_imp_b), 0);
    memcpy(text3, "XYZQ", 4);
    memset(text3 + 4, 'Q', 79);
    text3[83] = '\0';
    raw_implode(&ents[2], "C.TXT", text3, k_imp_c, (unsigned long)sizeof(k_imp_c), 6);
    memset(text4, 'Z', 70);
    text4[70] = '\0';
    raw_implode(&ents[3], "D.TXT", text4, k_imp_d, (unsigned long)sizeof(k_imp_d), 0);
    expect(build_zip("C:/IMP.ZIP", ents, 4) == 0, "build implode archive");
    expect(read_entry("C:/IMP.ZIP/A.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "Hello from DOS Finder.\r\n") == 0,
           "implode literals");
    expect(read_entry("C:/IMP.ZIP/B.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "abababababab") == 0,
           "implode overlap match");
    expect(read_entry("C:/IMP.ZIP/C.TXT", text, (int)sizeof(text), &len) == 0
               && len == 83 && text[0] == 'X' && text[3] == 'Q' && text[82] == 'Q',
           "implode 8K literal tree");
    expect(read_entry("C:/IMP.ZIP/D.TXT", text, (int)sizeof(text), &len) == 0
               && len == 70 && text[0] == 'Z' && text[69] == 'Z',
           "implode long match");
    make_dir("C:/IMPOUT");
    expect(copy_one("C:/IMP.ZIP/A.TXT", "C:/IMPOUT", 0) == 0, "copy implode text out");
    expect(read_file("C:/IMPOUT/A.TXT", text, (int)sizeof(text)) == 24
               && strcmp(text, "Hello from DOS Finder.\r\n") == 0,
           "copied implode text");

    raw_set(&ents[0], "EMPTY.TXT", "");
    ents[0].method = 0;
    expect(build_zip("C:/EMPTYF.ZIP", ents, 1) == 0, "build empty entry");
    p = (void *)1;
    len = 9;
    e = fs_zip_read("C:/EMPTYF.ZIP/EMPTY.TXT", &p, &len);
    expect(e == 0 && len == 0 && p != NULL, "empty zip entry is not out of memory");
    free(p);

    raw_set(&ents[0], "HI.TXT", "hi");
    ents[0].method = 1;
    ents[0].raw = k_shr_hi;
    ents[0].raw_len = (unsigned long)sizeof(k_shr_hi);
    ents[0].uncomp_len = 2;
    ents[0].use_raw = 1;
    expect(build_zip("C:/SHRINK.ZIP", ents, 1) == 0, "build shrink archive");
    expect(read_entry("C:/SHRINK.ZIP/HI.TXT", text, (int)sizeof(text), &len) == 0
               && len == 2 && strcmp(text, "hi") == 0,
           "shrink literal");
    memset(text4, 'Z', 40);
    text4[40] = '\0';
    raw_set(&ents[0], "Z.TXT", text4);
    ents[0].method = 1;
    ents[0].raw = k_shr_z;
    ents[0].raw_len = (unsigned long)sizeof(k_shr_z);
    ents[0].uncomp_len = 40;
    ents[0].use_raw = 1;
    expect(build_zip("C:/SHRINK.ZIP", ents, 1) == 0, "build repeated shrink");
    expect(read_entry("C:/SHRINK.ZIP/Z.TXT", text, (int)sizeof(text), &len) == 0
               && len == 40 && text[0] == 'Z' && text[39] == 'Z',
           "shrink repeated byte");
    make_dir("C:/SHROUT");
    expect(copy_one("C:/SHRINK.ZIP/Z.TXT", "C:/SHROUT", 0) == 0,
           "copy shrink text out");
    expect(read_file("C:/SHROUT/Z.TXT", text, (int)sizeof(text)) == 40 && text[0] == 'Z'
               && text[39] == 'Z',
           "copied shrink text");

    raw_set(&ents[0], "OLD.TXT", "hi");
    ents[0].method = 2;
    expect(build_zip("C:/REDUCE.ZIP", ents, 1) == 0, "build reduce entry");
    p = NULL;
    e = fs_zip_read("C:/REDUCE.ZIP/OLD.TXT", &p, &len);
    expect(e == FS_ERR_ZIPMETHOD && p == NULL, "reduce is not out of memory");
    len = 99;
    expect(fs_zip_read_into("C:/REDUCE.ZIP/OLD.TXT", got, sizeof(got), &len)
                   == FS_ERR_ZIPMETHOD
               && len == 0,
           "caller-buffer read preserves unsupported-method errors");
    expect(strstr(fs_err_text(e), "compression") != NULL, "compression error text");
    free(p);

    snprintf(path, sizeof(path), "%s/dosroot/C/unreal.zip", repo);
    if (access(path, R_OK) == 0) {
        expect(copy_host(path, "C:/UNREAL.ZIP") == 0, "copy unreal.zip");
        e = read_entry("C:/UNREAL.ZIP/README.NOW", got, (int)sizeof(got), &len);
        expect(e == 0 && len == 4521 && strstr(got, "Unreal requires") != NULL,
               "README.NOW from unreal.zip");
    }
    snprintf(path, sizeof(path), "%s/dosroot/C/wildwest.zip", repo);
    if (access(path, R_OK) == 0) {
        expect(copy_host(path, "C:/WILD.ZIP") == 0, "copy wildwest.zip");
        e = read_entry("C:/WILD.ZIP/HELPME.TXT", got, (int)sizeof(got), &len);
        expect(e == 0 && len == 7241 && strstr(got, "Copysoft") != NULL,
               "HELPME.TXT from wildwest.zip");
        e = read_entry("C:/WILD.ZIP/WEST.GAM", got, (int)sizeof(got), &len);
        expect(e == 0 && len == 284 && got[0] == '0' && got[46] == 1 && got[52] == 2,
               "WEST.GAM from wildwest.zip");
        make_dir("C:/WILDOUT");
        expect(copy_one("C:/WILD.ZIP/WEST.GAM", "C:/WILDOUT", 0) == 0,
               "copy shrink file out of wildwest.zip");
        expect(read_file("C:/WILDOUT/WEST.GAM", got, (int)sizeof(got)) == 284
                   && got[0] == '0' && got[52] == 2,
               "copied WEST.GAM");
        {
            FolderEntry items[64];
            char src[FS_PATH_N];
            int n, i, bad;

            n = 0;
            expect(fs_zip_list("C:/WILD.ZIP", items, 64, &n) == 0 && n == 22,
                   "list wildwest.zip");
            bad = 0;
            for (i = 0; i < n; i++) {
                if ((items[i].attr & FS_ATTR_DIR) != 0) {
                    continue;
                }
                if (fs_join(src, (int)sizeof(src), "C:/WILD.ZIP", items[i].label) != 0
                    || copy_one(src, "C:/WILDOUT", 0) != 0) {
                    bad = 1;
                }
            }
            expect(bad == 0, "copy every file out of wildwest.zip");
        }
    }
}

/* 1992-08-05 18:48:40, 1993-12-28, and 1994-01-02 00:00:00. */
#define DOS_NOTE_TIME 0x9614u
#define DOS_NOTE_DATE 0x1905u
#define DOS_DIR_DATE  0x1b9cu
#define DOS_KID_DATE  0x1c22u

static void
test_zip_dates(void)
{
    struct RawEnt ents[4];
    FolderEntry ent;
    unsigned long expect_note, expect_dir, expect_kid, got;
    int is_dir;

    raw_set(&ents[0], "NOTE.TXT", "hi");
    ents[0].dos_time = DOS_NOTE_TIME;
    ents[0].dos_date = DOS_NOTE_DATE;
    raw_set(&ents[1], "dir/", "");
    ents[1].dos_date = DOS_DIR_DATE;
    raw_set(&ents[2], "dir/file.txt", "kid");
    ents[2].dos_date = DOS_KID_DATE;
    raw_set(&ents[3], "OTHER/x.txt", "x");
    ents[3].dos_date = DOS_KID_DATE;
    expect(build_zip("C:/WHEN.ZIP", ents, 4) == 0, "build dated archive");
    /* Local header of NOTE.TXT is at offset 0. Zero its time so a reader
     * that trusts the local stamp cannot match the central date. */
    {
        char host[PLAT_PATH_N];
        FILE *fp;
        unsigned char z[2];

        z[0] = 0;
        z[1] = 0;
        fp = NULL;
        if (host_of("C:/WHEN.ZIP", host, (int)sizeof(host)) == 0) {
            fp = fopen(host, "r+b");
        }
        expect(fp != NULL && fseek(fp, 10, SEEK_SET) == 0 && fwrite(z, 1, 2, fp) == 2,
               "local header time differs from the central stamp");
        if (fp != NULL) {
            fclose(fp);
        }
    }

    expect_note = fs_fat_mtime(DOS_NOTE_DATE, DOS_NOTE_TIME);
    expect_dir = fs_fat_mtime(DOS_DIR_DATE, 0);
    expect_kid = fs_fat_mtime(DOS_KID_DATE, 0);
    expect(expect_note != 0 && expect_dir != 0 && expect_kid != 0,
           "sample DOS dates convert");

    expect(find_label("C:/WHEN.ZIP", "NOTE.TXT", &ent) == 0 && ent.mtime == expect_note,
           "file keeps its DOS date");
    expect(find_label("C:/WHEN.ZIP", "dir", &ent) == 0 && (ent.attr & FS_ATTR_DIR) != 0
               && ent.mtime == expect_dir,
           "directory entry keeps its DOS date");
    expect(find_label("C:/WHEN.ZIP", "OTHER", &ent) == 0
               && (ent.attr & FS_ATTR_DIR) != 0 && ent.mtime == 0,
           "implied folder has no date");
    expect(find_label("C:/WHEN.ZIP/dir", "file.txt", &ent) == 0
               && ent.mtime == expect_kid,
           "nested file keeps its DOS date");

    got = 1;
    is_dir = 1;
    expect(fs_zip_stat("C:/WHEN.ZIP/NOTE.TXT", &is_dir, NULL, &got) == 0 && is_dir == 0
               && got == expect_note,
           "info uses the file date");
    got = 1;
    expect(fs_zip_stat("C:/WHEN.ZIP/dir", &is_dir, NULL, &got) == 0 && is_dir == 1
               && got == expect_dir,
           "info uses the folder date");
    got = 1;
    expect(fs_zip_stat("C:/WHEN.ZIP/OTHER", &is_dir, NULL, &got) == 0 && is_dir == 1
               && got == 0,
           "info leaves an implied folder undated");
}

static void
test_drag_leaves(void)
{
    char path[FS_PATH_N];
    char *srcs[1];

    strcpy(path, "C:/A.ZIP/dir/NEWER.TXT");
    srcs[0] = path;
    expect(fs_zip_drag_leaves(srcs, 1, "C:/OUT") == 1,
           "drag out of a zip leaves the archive");
    expect(fs_zip_drag_leaves(srcs, 1, "C:/A.ZIP") == 0,
           "drag onto the archive root stays inside");
    expect(fs_zip_drag_leaves(srcs, 1, "C:/A.ZIP/SUB") == 0,
           "drag to a folder in the archive stays inside");
    strcpy(path, "C:/A.ZIP");
    expect(fs_zip_drag_leaves(srcs, 1, "C:/OUT") == 0,
           "dragging the zip file is not an entry");
    strcpy(path, "C:/HI.TXT");
    expect(fs_zip_drag_leaves(srcs, 1, "C:/A.ZIP") == 0,
           "dragging a host file in does not leave a zip");
    expect(zip_new("C:/B.ZIP", NULL) == 0, "create B.ZIP");
    strcpy(path, "C:/A.ZIP/SUB");
    expect(fs_zip_drag_leaves(srcs, 1, "C:/B.ZIP") == 1,
           "drag into another zip leaves the first");
    expect(fs_zip_drag_leaves(NULL, 0, "C:/OUT") == 0, "empty drag does not leave");
}

struct RenameQuestion {
    int calls, answer, open;
    const char *root;
};

static void
rename_discover(void *ctx, const char *title, const char *path, unsigned long files,
                unsigned long dirs)
{
    struct RenameQuestion *q;
    (void)title;
    (void)path;
    (void)files;
    (void)dirs;
    q = (struct RenameQuestion *)ctx;
    q->open = 1;
}

static void
rename_end(void *ctx)
{
    ((struct RenameQuestion *)ctx)->open = 0;
}

static int
rename_question(void *ctx)
{
    struct RenameQuestion *q;
    q = (struct RenameQuestion *)ctx;
    q->calls++;
    expect(!q->open, "rename confirmation is outside the progress dialog");
    if (q->root != NULL) {
        expect(!fs_exists(q->root),
               "rename confirmation precedes destination creation");
    }
    return q->answer;
}

static void
test_extract_renaming(void)
{
    struct RawEnt raw[6];
    struct RenameQuestion q;
    FsHooks hk;
    FolderEntry entries[8];
    char text[32], rawname[512], path[FS_PATH_N], nested[FS_PATH_N];
    int n, e;

    make_dir("C:/RENAMES");
    raw_set(&raw[0], "this is a long filename.txt", "one");
    raw_set(&raw[1], "this is a long filenames.txt", "two");
    raw_set(&raw[2], "THIS_IS_.TXT", "reserved");
    raw_set(&raw[3], "Long folder name/First long filename.txt", "nested");
    raw_set(&raw[4], "LONG_FOL/KEEP.TXT", "keep");
    expect(build_zip("C:/RENAMES/NAMES.ZIP", raw, 5) == 0,
           "build long-name extraction archive");
    memset(&q, 0, sizeof(q));
    q.root = "C:/RENAMES/NAMES";
    memset(&hk, 0, sizeof(hk));
    hk.ctx = &q;
    hk.discover = rename_discover;
    hk.end = rename_end;
    hk.rename_names = rename_question;
    fake_limits = 1;
    fake_lfn = 0;
    expect(fs_zip_extract("C:/RENAMES/NAMES.ZIP", "C:/RENAMES", NULL) == FS_ERR_BADNAME
               && !fs_exists(q.root),
           "no implicit permission to rename extraction entries");
    e = fs_zip_extract("C:/RENAMES/NAMES.ZIP", "C:/RENAMES", &hk);
    expect(e == FS_ERR_CANCEL && q.calls == 1 && !fs_exists(q.root),
           "Cancel on 8.3 rename warning writes nothing");
    q.answer = 1;
    q.calls = 0;
    e = fs_zip_extract("C:/RENAMES/NAMES.ZIP", "C:/RENAMES", &hk);
    expect(e == 0 && q.calls == 1 && !q.open,
           "Continue confirms once and extracts with 8.3 names");
    expect(read_file("C:/RENAMES/NAMES/THIS_I~1.TXT", text, sizeof(text)) == 3
               && strcmp(text, "one") == 0,
           "shortened entry avoids a later unchanged filename");
    expect(read_file("C:/RENAMES/NAMES/THIS_I~2.TXT", text, sizeof(text)) == 3
               && strcmp(text, "two") == 0,
           "shortened entries do not overwrite one another");
    expect(read_file("C:/RENAMES/NAMES/THIS_IS_.TXT", text, sizeof(text)) == 8
               && strcmp(text, "reserved") == 0,
           "unchanged entry retains its own contents");
    expect(read_file("C:/RENAMES/NAMES/LONG_F~1/FIRST_LO.TXT", text, sizeof(text)) == 6
               && strcmp(text, "nested") == 0,
           "renamed folder preserves its child mapping");
    expect(read_file("C:/RENAMES/NAMES/LONG_FOL/KEEP.TXT", text, sizeof(text)) == 4,
           "unchanged folder remains separate from shortened folder");

    write_file("C:/RENAMES/NAMES/THIS_I~1.TXT", "prior", 5);
    q.root = NULL;
    q.calls = 0;
    q.answer = 0;
    expect(fs_zip_extract("C:/RENAMES/NAMES.ZIP", "C:/RENAMES", &hk) == FS_ERR_CANCEL
               && q.calls == 1
               && read_file("C:/RENAMES/NAMES/THIS_I~1.TXT", text, sizeof(text)) == 5
               && strcmp(text, "prior") == 0,
           "Cancel preserves an existing extraction tree");
    q.calls = 0;
    q.answer = 1;
    expect(fs_zip_extract("C:/RENAMES/NAMES.ZIP", "C:/RENAMES", &hk) == 0
               && q.calls == 1,
           "repeat extraction chooses unused replacement names");
    expect(read_file("C:/RENAMES/NAMES/THIS_I~1.TXT", text, sizeof(text)) == 5
               && strcmp(text, "prior") == 0
               && read_file("C:/RENAMES/NAMES/THIS_I~3.TXT", text, sizeof(text)) == 3
               && strcmp(text, "one") == 0,
           "renamed entries never overwrite existing replacement names");

    fake_lfn = 1;
    fake_component = 20;
    raw_set(&raw[0], "abcdefghijklmnopqrstUVWX.txt", "first");
    raw_set(&raw[1], "abcdefghijklmnopqrstZZZZ.txt", "second");
    raw_set(&raw[2], "abcdefghijklmnop.txt", "original");
    raw_set(&raw[3], "bad?name.txt", "invalid");
    expect(build_zip("C:/RENAMES/LIMIT.ZIP", raw, 4) == 0,
           "build component-limit archive");
    q.root = "C:/RENAMES/LIMIT";
    q.calls = 0;
    expect(fs_zip_extract("C:/RENAMES/LIMIT.ZIP", "C:/RENAMES", &hk) == 0
               && q.calls == 1,
           "LFN volume component limit prompts and shortens names");
    expect(read_file("C:/RENAMES/LIMIT/abcdefghijkl (1).txt", text, sizeof(text)) == 5
               && strcmp(text, "first") == 0,
           "LFN shortening retains extension and uses a unique suffix");
    expect(read_file("C:/RENAMES/LIMIT/abcdefghijkl (2).txt", text, sizeof(text)) == 6,
           "LFN shortening reserves all planned names");
    expect(read_file("C:/RENAMES/LIMIT/abcdefghijklmnop.txt", text, sizeof(text)) == 8,
           "valid component is unchanged");
    expect(read_file("C:/RENAMES/LIMIT/bad_name.txt", text, sizeof(text)) == 7,
           "unsupported component characters are converted after approval");

    raw_set(&raw[0], "A component longer than allowed/child.txt", "child");
    expect(build_zip("C:/RENAMES/A long archive filename.ZIP", raw, 1) == 0,
           "build archive whose extraction folder needs shortening");
    q.root = NULL;
    q.calls = 0;
    expect(fs_zip_extract("C:/RENAMES/A long archive filename.ZIP", "C:/RENAMES", &hk)
                   == 0
               && q.calls == 1,
           "extraction root and nested folder are planned together");
    expect(read_file("C:/RENAMES/A long archive filen/A component longer t/child.txt",
                     text, sizeof(text))
               == 5,
           "renamed extraction root keeps nested entries");

    fake_component = 255;
    memset(rawname, 'x', 300);
    strcpy(rawname + 300, ".txt");
    raw_set(&raw[0], rawname, "wide");
    expect(build_zip("C:/RENAMES/WIDE.ZIP", raw, 1) == 0,
           "build entry longer than a DOS component");
    q.root = "C:/RENAMES/WIDE";
    q.calls = 0;
    expect(
        fs_zip_extract("C:/RENAMES/WIDE.ZIP", "C:/RENAMES", &hk) == 0 && q.calls == 1,
        "entry beyond the virtual source-path limit extracts using its full archive name");
    n = 0;
    expect(fs_list_dir(q.root, entries, 8, &n) == 0 && n == 1,
           "one shortened wide entry extracted");
    fs_join(path, sizeof(path), q.root, entries[0].label);
    expect(strlen(path) < FS_PATH_N && strlen(entries[0].label) == 63
               && strstr(entries[0].label, ".txt") != NULL
               && read_file(path, text, sizeof(text)) == 4 && strcmp(text, "wide") == 0,
           "wide entry gets a compact name with its extension and original data");

    fake_path = 60;
    memset(rawname, 'd', 90);
    rawname[90] = '/';
    memset(rawname + 91, 'f', 90);
    strcpy(rawname + 181, ".txt");
    raw_set(&raw[0], rawname, "deep");
    expect(build_zip("C:/RENAMES/DEEP.ZIP", raw, 1) == 0,
           "build nested path-limit archive");
    q.root = "C:/RENAMES/DEEP";
    q.calls = 0;
    expect(fs_zip_extract("C:/RENAMES/DEEP.ZIP", "C:/RENAMES", &hk) == 0
               && q.calls == 1,
           "directory shortening reserves room for descendants");
    n = 0;
    expect(fs_list_dir(q.root, entries, 8, &n) == 0 && n == 1
               && (entries[0].attr & FS_ATTR_DIR),
           "mapped long directory exists");
    fs_join(nested, sizeof(nested), q.root, entries[0].label);
    n = 0;
    expect(fs_list_dir(nested, entries, 8, &n) == 0 && n == 1,
           "mapped descendant exists");
    fs_join(path, sizeof(path), nested, entries[0].label);
    expect(strlen(path) < 60 && strstr(entries[0].label, ".txt") != NULL
               && read_file(path, text, sizeof(text)) == 4 && strcmp(text, "deep") == 0,
           "mapped nested path fits the limit and retains the extension");

    fake_path = 260;
    fake_limits = 0;
    expect(zip_new("C:/RENAMES/VALID.ZIP", NULL) == 0
               && zip_add("C:/RENAMES/VALID.ZIP", NULL, "A valid long name.txt", "ok")
                      == 0,
           "build valid LFN archive");
    q.answer = 0;
    q.calls = 0;
    q.root = "C:/RENAMES/VALID";
    expect(fs_zip_extract("C:/RENAMES/VALID.ZIP", "C:/RENAMES", &hk) == 0
               && q.calls == 0,
           "names that fit extract unchanged without a warning");
    expect(read_file("C:/RENAMES/VALID/A valid long name.txt", text, sizeof(text)) == 2,
           "valid LFN is retained exactly");
}

static void
test_drop_renaming(void)
{
    struct RawEnt raw[7];
    struct RenameQuestion q;
    FsHooks hk;
    char *srcs[4];
    char text[32];
    unsigned char *before;
    long nbefore;
    unsigned long size;
    FolderEntry rows[8];
    int e, n;

    raw_set(&raw[0], "Long filename.txt", "one");
    raw_set(&raw[1], "Long filenames.txt", "two");
    raw_set(&raw[2], "LONG_FIL.TXT", "reserved");
    raw_set(&raw[3], "Long folder/Long child name.txt", "nested");
    raw_set(&raw[4], "Unselected long name.txt", "leave");
    raw_set(&raw[5], "DROP.ZIP", "must not replace source");
    raw_set(&raw[6], "DIR/Long child name.txt", "firstdir");
    expect(build_zip("C:/DROP.ZIP", raw, 7) == 0, "build ZIP drag selection");
    before = NULL;
    nbefore = 0;
    expect(slurp("C:/DROP.ZIP", &before, &nbefore) == 0,
           "snapshot drag source archive");
    make_dir("C:/DROPOUT");
    memset(&q, 0, sizeof(q));
    memset(&hk, 0, sizeof(hk));
    hk.ctx = &q;
    hk.rename_names = rename_question;
    hk.discover = rename_discover;
    hk.end = rename_end;
    q.root = "C:/DROPOUT/LONG_FIL.TXT";
    srcs[0] = "C:/DROP.ZIP/LONG_FIL.TXT";
    srcs[1] = "C:/DROP.ZIP/Long filename.txt";
    srcs[2] = "C:/DROP.ZIP/Long filenames.txt";
    srcs[3] = "C:/DROP.ZIP/Long folder";
    fake_limits = 1;
    fake_lfn = 0;
    e = fs_copy(srcs, 4, "C:/DROPOUT", 0, &hk);
    n = -1;
    expect(e == FS_ERR_CANCEL && q.calls == 1
               && fs_list_dir("C:/DROPOUT", rows, 8, &n) == 0 && n == 0,
           "drop Cancel writes nothing, including valid items before a long name");
    expect(file_same("C:/DROP.ZIP", before, nbefore),
           "cancelled drop leaves source archive intact");
    q.answer = 1;
    q.calls = 0;
    e = fs_copy(srcs, 4, "C:/DROPOUT", 0, &hk);
    expect(e == 0 && q.calls == 1 && !q.open,
           "drop Continue asks once for the whole ZIP selection");
    expect(read_file("C:/DROPOUT/LONG_FIL.TXT", text, sizeof(text)) == 8
               && strcmp(text, "reserved") == 0,
           "drop retains an unchanged selected name");
    expect(read_file("C:/DROPOUT/LONG_F~1.TXT", text, sizeof(text)) == 3
               && strcmp(text, "one") == 0,
           "drop avoids a selected unchanged name");
    expect(read_file("C:/DROPOUT/LONG_F~2.TXT", text, sizeof(text)) == 3
               && strcmp(text, "two") == 0,
           "drop resolves shortening collisions across selections");
    expect(read_file("C:/DROPOUT/LONG_FOL/LONG_CHI.TXT", text, sizeof(text)) == 6
               && strcmp(text, "nested") == 0,
           "drop maps a selected folder and its descendants together");
    expect(!fs_exists("C:/DROPOUT/UNSELECT.TXT") && !fs_exists("C:/DROPOUT/DROP"),
           "drop copies only the selection without an archive wrapper folder");
    expect(file_same("C:/DROP.ZIP", before, nbefore),
           "approved ZIP drop copies and leaves the archive unchanged");

    raw_set(&raw[0], "Long filename.txt", "other");
    raw_set(&raw[1], "DIR/LONG_CHI.TXT", "seconddir");
    expect(build_zip("C:/OTHERDROP.ZIP", raw, 2) == 0,
           "build second drop source archive");
    make_dir("C:/MULTIDRP");
    srcs[0] = "C:/DROP.ZIP/Long filename.txt";
    srcs[1] = "C:/OTHERDROP.ZIP/Long filename.txt";
    q.root = "C:/MULTIDRP/LONG_FIL.TXT";
    q.calls = 0;
    expect(fs_copy(srcs, 2, "C:/MULTIDRP", 0, &hk) == 0 && q.calls == 1,
           "drop plans names from multiple archives in one namespace");
    expect(read_file("C:/MULTIDRP/LONG_FIL.TXT", text, sizeof(text)) == 3
               && strcmp(text, "one") == 0
               && read_file("C:/MULTIDRP/LONG_F~1.TXT", text, sizeof(text)) == 5
               && strcmp(text, "other") == 0,
           "same entry name in separate archives retains both payloads");

    make_dir("C:/MERGEDRP");
    srcs[0] = "C:/DROP.ZIP/DIR";
    srcs[1] = "C:/OTHERDROP.ZIP/DIR";
    q.root = "C:/MERGEDRP/DIR";
    q.calls = 0;
    expect(fs_copy(srcs, 2, "C:/MERGEDRP", 0, &hk) == 0 && q.calls == 1,
           "drop plans descendants of merged destination folders together");
    expect(read_file("C:/MERGEDRP/DIR/LONG_C~1.TXT", text, sizeof(text)) == 8
               && strcmp(text, "firstdir") == 0
               && read_file("C:/MERGEDRP/DIR/LONG_CHI.TXT", text, sizeof(text)) == 9
               && strcmp(text, "seconddir") == 0,
           "shortened child reserves unchanged names in other selected trees");

    fake_lfn = 1;
    fake_component = 20;
    raw_set(&raw[0], "abcdefghijklmnopqrstUVWX.txt", "first");
    raw_set(&raw[1], "abcdefghijklmnopqrstZZZZ.txt", "second");
    expect(build_zip("C:/DLFN.ZIP", raw, 2) == 0, "build LFN-limited drag archive");
    make_dir("C:/DROPLFN");
    srcs[0] = "C:/DLFN.ZIP/abcdefghijklmnopqrstUVWX.txt";
    srcs[1] = "C:/DLFN.ZIP/abcdefghijklmnopqrstZZZZ.txt";
    q.root = "C:/DROPLFN/abcdefghijklmnop.txt";
    q.calls = 0;
    q.answer = 0;
    expect(fs_copy(srcs, 2, "C:/DROPLFN", 0, &hk) == FS_ERR_CANCEL && q.calls == 1,
           "drop warns when names exceed an LFN volume limit");
    q.calls = 0;
    q.answer = 1;
    expect(fs_copy(srcs, 2, "C:/DROPLFN", 0, &hk) == 0 && q.calls == 1,
           "LFN drop Continue uses the extraction naming rules");
    expect(read_file("C:/DROPLFN/abcdefghijklmnop.txt", text, sizeof(text)) == 5
               && read_file("C:/DROPLFN/abcdefghijkl (1).txt", text, sizeof(text)) == 6,
           "LFN drop retains extensions and generates unique numbered names");

    fake_limits = 0;
    fake_lfn = 1;
    fake_component = 255;
    make_dir("C:/VALIDROP");
    srcs[0] = "C:/DROP.ZIP/Long filename.txt";
    q.root = NULL;
    q.answer = 0;
    q.calls = 0;
    expect(fs_copy(srcs, 1, "C:/VALIDROP", 0, &hk) == 0 && q.calls == 0,
           "drop does not warn or rename when the original LFN fits");
    expect(read_file("C:/VALIDROP/Long filename.txt", text, sizeof(text)) == 3,
           "normal ZIP drop preserves the original long name");
    srcs[0] = "C:/DROP.ZIP/DROP.ZIP";
    q.answer = 1;
    q.calls = 0;
    expect(fs_copy(srcs, 1, "C:/", 0, &hk) == FS_ERR_SELF
               && file_same("C:/DROP.ZIP", before, nbefore),
           "drop never overwrites its source archive");
    expect(fs_zip_stat("C:/DROP.ZIP/Long filename.txt", NULL, &size, NULL) == 0
               && size == 3,
           "source entry remains readable after drop");
    free(before);
}

static void
test_extract(void)
{
    struct RawEnt bad[6];
    unsigned char *before;
    char entry[80];
    char path[FS_PATH_N];
    char text[32];
    unsigned long len;
    long nbefore;

    make_dir("C:/HOLD");
    expect(zip_new("C:/HOLD/PACK.ZIP", NULL) == 0, "create PACK.ZIP");
    expect(zip_add("C:/HOLD/PACK.ZIP", NULL, "safe.txt", "safe!") == 0,
           "pack safe.txt");
    expect(zip_add("C:/HOLD/PACK.ZIP", NULL, "dir/file.txt", "hello") == 0,
           "pack dir/file.txt");
    expect(zip_add("C:/HOLD/PACK.ZIP", NULL, "inner.zip", "nested") == 0,
           "pack nested zip");
    expect(zip_add("C:/HOLD/PACK.ZIP", NULL, "A.TXT", "a") == 0, "pack A.TXT");
    expect(zip_add("C:/HOLD/PACK.ZIP", NULL, "B.TXT", "b") == 0, "pack B.TXT");
    expect(zip_add("C:/HOLD/PACK.ZIP", NULL, "C.TXT", "c") == 0, "pack C.TXT");
    expect(fs_zip_extract(NULL, "C:/HOLD", NULL) == EINVAL, "extract needs an archive");
    expect(fs_zip_extract("C:/HOLD/PACK.ZIP", NULL, NULL) == EINVAL,
           "extract needs a folder");
    expect(fs_zip_extract("C:/HOLD/PACK.ZIP", "C:/HOLD", NULL) == 0,
           "extract into a new folder beside the zip");
    expect(fs_is_dir("C:/HOLD/PACK") == 1, "folder uses the zip name");
    expect(read_file("C:/HOLD/safe.txt", text, (int)sizeof(text)) < 0,
           "files do not land beside the zip");
    expect(read_file("C:/HOLD/PACK/safe.txt", text, (int)sizeof(text)) == 5
               && strcmp(text, "safe!") == 0,
           "root file lands in the new folder");
    expect(read_file("C:/HOLD/PACK/dir/file.txt", text, (int)sizeof(text)) == 5
               && strcmp(text, "hello") == 0,
           "inner folder lands in the new folder");
    expect(read_file("C:/HOLD/PACK/inner.zip", text, (int)sizeof(text)) == 6
               && strcmp(text, "nested") == 0,
           "nested zip is extracted as a file");
    expect(fs_is_dir("C:/HOLD/PACK/inner.zip") == 0, "nested zip is not a folder");
    expect(read_file("C:/HOLD/PACK/A.TXT", text, (int)sizeof(text)) == 1
               && text[0] == 'a',
           "extract writes A.TXT");
    expect(read_file("C:/HOLD/PACK/B.TXT", text, (int)sizeof(text)) == 1
               && text[0] == 'b',
           "extract writes B.TXT");
    expect(read_file("C:/HOLD/PACK/C.TXT", text, (int)sizeof(text)) == 1
               && text[0] == 'c',
           "extract writes C.TXT");
    expect(fs_is_dir("C:/HOLD/PACK.ZIP") == 0
               && fs_zip_is_file("C:/HOLD/PACK.ZIP") == 1,
           "the zip file remains a zip");
    expect(read_entry("C:/HOLD/PACK.ZIP/safe.txt", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "safe!") == 0,
           "extract leaves the archive entry");
    expect(fs_zip_extract("C:/HOLD/PACK.ZIP/dir", "C:/HOLD", NULL) == EINVAL,
           "an entry is not an archive to extract");
    expect(read_file("C:/HOLD/PACK/dir/file.txt", text, (int)sizeof(text)) == 5
               && strcmp(text, "hello") == 0,
           "refusing an entry writes nothing new");

    write_file("C:/HOLD/PACK/safe.txt", "OLD", 3);
    expect(fs_zip_extract("C:/HOLD/PACK.ZIP", "C:/HOLD", NULL) == 0,
           "extract again reuses the folder");
    expect(read_file("C:/HOLD/PACK/safe.txt", text, (int)sizeof(text)) == 5
               && strcmp(text, "safe!") == 0,
           "replaced file matches the archive");

    expect(zip_new("C:/HOLD/EMPTY.ZIP", NULL) == 0, "create empty archive");
    expect(fs_zip_extract("C:/HOLD/EMPTY.ZIP", "C:/HOLD", NULL) == 0,
           "empty archive still creates a folder");
    expect(fs_is_dir("C:/HOLD/EMPTY") == 1, "empty extract folder exists");
    expect(fs_zip_is_file("C:/HOLD/EMPTY.ZIP") == 1, "empty zip file remains");

    write_file("C:/HOLD/NO.ZIP", "hello", 5);
    expect(fs_zip_extract("C:/HOLD/NO.ZIP", "C:/HOLD", NULL) == FS_ERR_NOTZIP,
           "a plain file is not extracted");
    expect(read_file("C:/HOLD/NO.ZIP", text, (int)sizeof(text)) == 5
               && strcmp(text, "hello") == 0,
           "plain file is unchanged");
    expect(fs_is_dir("C:/HOLD/NO") == 0, "a plain file creates no folder");

    make_dir("C:/HOLD/DIR.ZIP");
    write_file("C:/HOLD/DIR.ZIP/X.TXT", "x", 1);
    expect(fs_zip_extract("C:/HOLD/DIR.ZIP", "C:/HOLD", NULL) == FS_ERR_NOTZIP,
           "a directory named .ZIP is not extracted");
    expect(read_file("C:/HOLD/DIR.ZIP/X.TXT", text, (int)sizeof(text)) == 1,
           "directory named .ZIP is unchanged");

    expect(zip_new("C:/HOLD/SELF.ZIP", NULL) == 0, "create SELF.ZIP");
    expect(zip_add("C:/HOLD/SELF.ZIP", NULL, "self.zip", "boom") == 0,
           "add an entry spelled like the archive");
    expect(zip_add("C:/HOLD/SELF.ZIP", NULL, "OK.TXT", "ok") == 0, "add OK.TXT");
    before = NULL;
    nbefore = 0;
    expect(slurp("C:/HOLD/SELF.ZIP", &before, &nbefore) == 0, "read SELF.ZIP");
    expect(fs_zip_extract("C:/HOLD/SELF.ZIP", "C:/HOLD", NULL) == 0,
           "extract does not replace the zip");
    expect(read_file("C:/HOLD/SELF/OK.TXT", text, (int)sizeof(text)) == 2
               && strcmp(text, "ok") == 0,
           "entry lands in the new folder");
    expect(read_file("C:/HOLD/SELF/self.zip", text, (int)sizeof(text)) == 4
               && strcmp(text, "boom") == 0,
           "same spelling is a file in the folder");
    expect(fs_is_dir("C:/HOLD/SELF.ZIP") == 0, "the zip file is not the folder");
    expect(file_same("C:/HOLD/SELF.ZIP", before, nbefore) == 1,
           "extract leaves the zip bytes");
    free(before);
    expect(read_entry("C:/HOLD/SELF.ZIP/OK.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "ok") == 0,
           "extract leaves the entry");

    make_dir("C:/LDIR");
    sprintf(entry, "%s/CHILD.TXT", k_long_full);
    expect(zip_new("C:/LDIR/LONG.ZIP", NULL) == 0, "create long-name archive");
    expect(zip_add("C:/LDIR/LONG.ZIP", NULL, entry, "kid") == 0, "add long child");
    expect(fs_zip_extract("C:/LDIR/LONG.ZIP", "C:/LDIR", NULL) == 0,
           "extract uses the stored name");
    sprintf(path, "C:/LDIR/LONG/%s/CHILD.TXT", k_long_full);
    expect(read_file(path, text, (int)sizeof(text)) == 3 && strcmp(text, "kid") == 0,
           "long folder keeps every character");
    sprintf(path, "C:/LDIR/LONG/%s", k_long_cut);
    expect(fs_is_dir(path) == 0, "extract does not stop at 31 characters");

    make_dir("C:/BDIR");
    raw_set(&bad[0], "../x", "no");
    raw_set(&bad[1], "/abs", "no");
    raw_set(&bad[2], "C:/x", "no");
    raw_set(&bad[3], "foo/../../x", "no");
    raw_set(&bad[4], "dir/file.txt", "hello");
    raw_set(&bad[5], "safe.txt", "SAFE");
    expect(build_zip("C:/BDIR/BAD.ZIP", bad, 6) == 0, "build unsafe archive");
    expect(fs_zip_extract("C:/BDIR/BAD.ZIP", "C:/BDIR", NULL) == 0,
           "extract skips unsafe names");
    expect(fs_is_dir("C:/BDIR/BAD") == 1, "unsafe archive still gets a folder");
    expect(read_file("C:/BDIR/BAD/safe.txt", text, (int)sizeof(text)) == 4
               && strcmp(text, "SAFE") == 0,
           "safe name is extracted");
    expect(read_file("C:/BDIR/BAD/dir/file.txt", text, (int)sizeof(text)) == 5
               && strcmp(text, "hello") == 0,
           "safe folder is extracted");
    expect(read_file("C:/x", text, (int)sizeof(text)) < 0, "dotdot does not escape");
    expect(read_file("C:/BDIR/x", text, (int)sizeof(text)) < 0,
           "unsafe name is not written");

    expect(zip_new("C:/HOLD/ENC.ZIP", "secret") == 0, "create encrypted archive");
    expect(zip_add("C:/HOLD/ENC.ZIP", "secret", "secret.txt", "alpha") == 0,
           "add encrypted entry");
    expect(fs_zip_extract("C:/HOLD/ENC.ZIP", "C:/HOLD", NULL) == FS_ERR_ZIPPASS,
           "extract asks for the password first");
    expect(fs_is_dir("C:/HOLD/ENC") == 0, "locked extract creates no folder");
    expect(read_file("C:/HOLD/secret.txt", text, (int)sizeof(text)) < 0,
           "locked extract writes nothing");
    fs_zip_set_password("C:/HOLD/ENC.ZIP", "secret");
    expect(fs_zip_extract("C:/HOLD/ENC.ZIP", "C:/HOLD", NULL) == 0,
           "extract uses the saved password");
    expect(read_file("C:/HOLD/ENC/secret.txt", text, (int)sizeof(text)) == 5
               && strcmp(text, "alpha") == 0,
           "encrypted entry is extracted");

    expect(zip_new("C:/HOLD/BLOCK.ZIP", NULL) == 0, "create BLOCK.ZIP");
    expect(zip_add("C:/HOLD/BLOCK.ZIP", NULL, "a.txt", "a") == 0, "add a.txt");
    write_file("C:/HOLD/BLOCK", "x", 1);
    expect(fs_zip_extract("C:/HOLD/BLOCK.ZIP", "C:/HOLD", NULL) == EEXIST,
           "a file blocks the new folder");
    expect(read_file("C:/HOLD/BLOCK", text, (int)sizeof(text)) == 1 && text[0] == 'x',
           "blocking file is unchanged");
    expect(fs_is_dir("C:/HOLD/BLOCK") == 0, "blocking file is not a folder");

    make_dir("C:/AWAY");
    expect(zip_new("C:/HOLD/DISC.ZIP", NULL) == 0, "create DISC.ZIP");
    expect(zip_add("C:/HOLD/DISC.ZIP", NULL, "ONE.TXT", "one") == 0, "pack ONE.TXT");
    expect(fs_zip_extract("C:/HOLD/DISC.ZIP", "C:/AWAY", NULL) == 0,
           "extract into a chosen folder");
    expect(fs_is_dir("C:/AWAY/DISC") == 1, "chosen folder keeps the archive name");
    expect(read_file("C:/AWAY/DISC/ONE.TXT", text, (int)sizeof(text)) == 3
               && strcmp(text, "one") == 0,
           "the entry lands in the chosen folder");
    expect(fs_exists("C:/HOLD/DISC") == 0, "nothing is written beside the archive");
}

static char g_comp_title[32];
static int g_comp_pumps;

static int
comp_cancel_pump(void *ctx)
{
    (void)ctx;
    g_comp_pumps++;
    return 1;
}

static void
comp_see_title(void *ctx, const char *title, const char *path, unsigned long nfiles,
               unsigned long ndirs)
{
    (void)ctx;
    (void)path;
    (void)nfiles;
    (void)ndirs;
    g_comp_title[0] = '\0';
    if (title != NULL) {
        strncpy(g_comp_title, title, sizeof(g_comp_title) - 1);
        g_comp_title[sizeof(g_comp_title) - 1] = '\0';
    }
}

static int
comp_one(const char *path, int replace)
{
    char buf[FS_PATH_N];
    char *srcs[1];

    strncpy(buf, path, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    srcs[0] = buf;
    return fs_zip_compress(srcs, 1, replace, NULL);
}

static int
comp_two(const char *a, const char *b, int replace)
{
    char ba[FS_PATH_N], bb[FS_PATH_N];
    char *srcs[2];

    strncpy(ba, a, sizeof(ba) - 1);
    ba[sizeof(ba) - 1] = '\0';
    strncpy(bb, b, sizeof(bb) - 1);
    bb[sizeof(bb) - 1] = '\0';
    srcs[0] = ba;
    srcs[1] = bb;
    return fs_zip_compress(srcs, 2, replace, NULL);
}

static char g_place_temp[FS_PATH_N];
static int g_place_saw_temp;
static int g_place_saw_file;
static int g_place_copied;
static int g_place_on_c;

static void
place_reset(void)
{
    g_place_temp[0] = '\0';
    g_place_saw_temp = 0;
    g_place_saw_file = 0;
    g_place_copied = 0;
    g_place_on_c = 0;
}

static int
temp_zip_left(const char *dir)
{
    char path[FS_PATH_N];
    char name[16];
    int i;

    for (i = 0; i < 8; i++) {
        sprintf(name, "~Z%05d.ZIP", i);
        if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
            return 1;
        }
        if (fs_exists(path)) {
            return 1;
        }
    }
    return 0;
}

static void
place_update(void *ctx, const char *src, const char *dest, unsigned long done,
             unsigned long total, unsigned long n_done, unsigned long n_total)
{
    char arch[FS_PATH_N];
    const char *slash;
    int n;

    (void)ctx;
    (void)src;
    (void)done;
    (void)total;
    (void)n_done;
    (void)n_total;
    if (dest == NULL || dest[0] == '\0') {
        return;
    }
    if (strcmp(dest, "D:/PACK/OUT.ZIP") == 0) {
        g_place_copied = 1;
    }
    if (strncmp(dest, "C:/~Z", 5) == 0) {
        g_place_on_c = 1;
    }
    slash = strrchr(dest, '/');
    if (slash == NULL || slash <= dest) {
        return;
    }
    n = (int)(slash - dest);
    if (n <= 0 || n >= (int)sizeof(arch)) {
        return;
    }
    memcpy(arch, dest, (size_t)n);
    arch[n] = '\0';
    if (strncmp(arch, "D:/PACK/~Z", 10) != 0) {
        return;
    }
    g_place_saw_temp = 1;
    if (g_place_temp[0] == '\0') {
        strncpy(g_place_temp, arch, sizeof(g_place_temp) - 1);
        g_place_temp[sizeof(g_place_temp) - 1] = '\0';
    }
    if (fs_exists(arch)) {
        g_place_saw_file = 1;
    }
}

static void
test_compress(void)
{
    FolderEntry ent;
    FsHooks hk;
    char dest[FS_PATH_N];
    char text[32];
    void *raw;
    unsigned long len, got;
    char *none;

    make_dir("C:/CMP");
    write_file("C:/CMP/NOTE.TXT", "one", 3);
    expect(fs_zip_compress(NULL, 0, 0, NULL) == EINVAL, "compress needs items");
    none = NULL;
    expect(fs_zip_compress(&none, 1, 0, NULL) == EINVAL,
           "compress skips an empty list");
    expect(fs_zip_compress_dest(NULL, dest, (int)sizeof(dest)) == EINVAL,
           "compress dest needs an item");
    expect(fs_zip_compress_dest("C:/CMP/NOTE.TXT", dest, (int)sizeof(dest)) == 0
               && strcmp(dest, "C:/CMP/NOTE.ZIP") == 0,
           "a file names the zip from its stem");
    expect(fs_zip_compress_dest("C:/CMP/DOCS", dest, (int)sizeof(dest)) == 0
               && strcmp(dest, "C:/CMP/DOCS.ZIP") == 0,
           "a folder names the zip from the folder");
    expect(comp_one("C:/CMP/NOTE.TXT", 0) == 0, "compress a file");
    expect(fs_zip_is_file("C:/CMP/NOTE.ZIP") == 1, "the new file is a zip");
    expect(read_entry("C:/CMP/NOTE.ZIP/NOTE.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "one") == 0,
           "the file is stored under its name");
    expect(read_file("C:/CMP/NOTE.TXT", text, (int)sizeof(text)) == 3
               && strcmp(text, "one") == 0,
           "compress leaves the source file");

    expect(zip_add("C:/CMP/NOTE.ZIP", NULL, "KEEP.TXT", "keep") == 0, "seed KEEP.TXT");
    write_file("C:/CMP/NOTE.TXT", "two", 3);
    write_file("C:/CMP/EXTRA.TXT", "ex", 2);
    expect(comp_two("C:/CMP/NOTE.TXT", "C:/CMP/EXTRA.TXT", 0) == 0,
           "merge into the existing zip");
    expect(read_entry("C:/CMP/NOTE.ZIP/NOTE.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "two") == 0,
           "merge replaces the same name");
    expect(read_entry("C:/CMP/NOTE.ZIP/EXTRA.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "ex") == 0,
           "merge adds the other file");
    expect(read_entry("C:/CMP/NOTE.ZIP/KEEP.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "keep") == 0,
           "merge keeps an entry that was not selected");
    expect(read_file("C:/CMP/EXTRA.TXT", text, (int)sizeof(text)) == 2,
           "merge leaves the second source");

    expect(comp_one("C:/CMP/NOTE.TXT", 1) == 0, "replace the existing zip");
    expect(read_entry("C:/CMP/NOTE.ZIP/NOTE.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "two") == 0,
           "replace writes the selected file");
    expect(read_entry("C:/CMP/NOTE.ZIP/KEEP.TXT", text, (int)sizeof(text), &len) != 0,
           "replace drops entries that were not selected");
    expect(read_entry("C:/CMP/NOTE.ZIP/EXTRA.TXT", text, (int)sizeof(text), &len) != 0,
           "replace drops the file that was not selected this time");

    write_file("C:/CMP/B.TXT", "b", 1);
    write_file("C:/CMP/A.TXT", "a", 1);
    expect(comp_two("C:/CMP/B.TXT", "C:/CMP/A.TXT", 0) == 0,
           "the first item names the zip");
    expect(fs_exists("C:/CMP/A.ZIP") == 0, "the second name is not a second zip");
    expect(read_entry("C:/CMP/B.ZIP/B.TXT", text, (int)sizeof(text), &len) == 0
               && text[0] == 'b',
           "first file is in the zip");
    expect(read_entry("C:/CMP/B.ZIP/A.TXT", text, (int)sizeof(text), &len) == 0
               && text[0] == 'a',
           "second file is in the same zip");

    make_dir("C:/CMP/DOCS");
    write_file("C:/CMP/DOCS/A.TXT", "aa", 2);
    expect(comp_one("C:/CMP/DOCS", 0) == 0, "compress a folder");
    expect(find_label("C:/CMP/DOCS.ZIP", "DOCS", &ent) == 0
               && (ent.attr & FS_ATTR_DIR) != 0,
           "the folder name is the top entry");
    expect(read_entry("C:/CMP/DOCS.ZIP/DOCS/A.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "aa") == 0,
           "folder contents are stored under that name");
    expect(read_file("C:/CMP/DOCS/A.TXT", text, (int)sizeof(text)) == 2,
           "the folder stays on disk");

    make_dir("C:/CMP/EMPTY");
    expect(comp_one("C:/CMP/EMPTY", 0) == 0, "compress an empty folder");
    expect(find_label("C:/CMP/EMPTY.ZIP", "EMPTY", &ent) == 0
               && (ent.attr & FS_ATTR_DIR) != 0,
           "an empty folder is a directory entry");

    write_file("C:/CMP/PLAIN.TXT", "p", 1);
    write_file("C:/CMP/PLAIN.ZIP", "hello", 5);
    expect(comp_one("C:/CMP/PLAIN.TXT", 0) == FS_ERR_NOTZIP,
           "merge refuses a file that is not a zip");
    expect(read_file("C:/CMP/PLAIN.ZIP", text, (int)sizeof(text)) == 5
               && strcmp(text, "hello") == 0,
           "a plain file is unchanged");
    expect(comp_one("C:/CMP/PLAIN.TXT", 1) == 0, "replace a plain file with a zip");
    expect(read_entry("C:/CMP/PLAIN.ZIP/PLAIN.TXT", text, (int)sizeof(text), &len) == 0
               && text[0] == 'p',
           "the replaced file holds the selection");

    expect(comp_one("C:/CMP/PLAIN.ZIP", 0) == FS_ERR_SELF,
           "compressing only the zip itself writes nothing");
    expect(read_entry("C:/CMP/PLAIN.ZIP/PLAIN.TXT", text, (int)sizeof(text), &len) == 0
               && text[0] == 'p',
           "the zip bytes stay when the only source is itself");

    make_dir("C:/CMP/DIRN.ZIP");
    write_file("C:/CMP/DIRN.ZIP/X.TXT", "x", 1);
    write_file("C:/CMP/DIRN.TXT", "d", 1);
    expect(comp_one("C:/CMP/DIRN.TXT", 1) == EISDIR,
           "a directory named .ZIP is not replaced");
    expect(read_file("C:/CMP/DIRN.ZIP/X.TXT", text, (int)sizeof(text)) == 1
               && text[0] == 'x',
           "the directory stays");

    write_file("C:/CMP/TOOLONGNAME.TXT", "z", 1);
    expect(comp_one("C:/CMP/TOOLONGNAME.TXT", 0) == 0,
           "LFN compression preserves a stem longer than 8 characters");
    expect(fs_exists("C:/CMP/TOOLONGNAME.ZIP"), "long stem writes the named zip");

    write_file("C:/CMP/STOP.TXT", "s", 1);
    memset(&hk, 0, sizeof(hk));
    hk.pump = comp_cancel_pump;
    hk.discover = comp_see_title;
    g_comp_pumps = 0;
    g_comp_title[0] = '\0';
    {
        char buf[FS_PATH_N];
        char *srcs[1];
        strncpy(buf, "C:/CMP/STOP.TXT", sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        srcs[0] = buf;
        expect(fs_zip_compress(srcs, 1, 0, &hk) == FS_ERR_CANCEL,
               "cancel during the scan writes nothing");
    }
    expect(strcmp(g_comp_title, "Compress") == 0, "progress title is Compress");
    expect(g_comp_pumps > 0, "cancel saw the scan");
    expect(fs_exists("C:/CMP/STOP.ZIP") == 0, "a cancelled compress leaves no zip");
    expect(!temp_zip_left("C:/CMP") && !temp_zip_left("C:/"),
           "cancel removes the temporary zip");
    expect(read_file("C:/CMP/STOP.TXT", text, (int)sizeof(text)) == 1,
           "cancel leaves the source");

    expect(zip_new("C:/CMP/OUTER.ZIP", NULL) == 0, "create OUTER.ZIP");
    expect(zip_add("C:/CMP/OUTER.ZIP", NULL, "A.TXT", "alpha") == 0, "pack A.TXT");
    expect(comp_one("C:/CMP/OUTER.ZIP/A.TXT", 0) == 0,
           "compress an entry into that zip");
    expect(find_label("C:/CMP/OUTER.ZIP", "A.ZIP", &ent) == 0
               && (ent.attr & FS_ATTR_DIR) == 0,
           "the new zip is an entry");
    expect(read_entry("C:/CMP/OUTER.ZIP/A.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "alpha") == 0,
           "the source entry stays");
    raw = NULL;
    got = 0;
    expect(fs_zip_read("C:/CMP/OUTER.ZIP/A.ZIP", &raw, &got) == 0 && got > 0,
           "read the nested zip bytes");
    write_file("C:/CMP/GOT.ZIP", raw, got);
    free(raw);
    expect(read_entry("C:/CMP/GOT.ZIP/A.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "alpha") == 0,
           "the nested zip holds A.TXT");

    expect(zip_add("C:/CMP/OUTER.ZIP", NULL, "B.TXT", "beta") == 0, "pack B.TXT");
    expect(comp_two("C:/CMP/OUTER.ZIP/A.TXT", "C:/CMP/OUTER.ZIP/B.TXT", 0) == 0,
           "merge into the nested zip");
    raw = NULL;
    got = 0;
    expect(fs_zip_read("C:/CMP/OUTER.ZIP/A.ZIP", &raw, &got) == 0,
           "read merged nested zip");
    write_file("C:/CMP/GOT.ZIP", raw, got);
    free(raw);
    expect(read_entry("C:/CMP/GOT.ZIP/A.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "alpha") == 0,
           "nested merge keeps A.TXT");
    expect(read_entry("C:/CMP/GOT.ZIP/B.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "beta") == 0,
           "nested merge adds B.TXT");

    expect(comp_one("C:/CMP/OUTER.ZIP/A.TXT", 1) == 0, "replace the nested zip");
    raw = NULL;
    got = 0;
    expect(fs_zip_read("C:/CMP/OUTER.ZIP/A.ZIP", &raw, &got) == 0,
           "read replaced nested zip");
    write_file("C:/CMP/GOT.ZIP", raw, got);
    free(raw);
    expect(read_entry("C:/CMP/GOT.ZIP/A.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "alpha") == 0,
           "replaced nested zip holds the selection");
    expect(read_entry("C:/CMP/GOT.ZIP/B.TXT", text, (int)sizeof(text), &len) != 0,
           "replaced nested zip drops the old entry");

    expect(zip_new("C:/CMP/SEC.ZIP", "secret") == 0, "create encrypted SEC.ZIP");
    expect(zip_add("C:/CMP/SEC.ZIP", "secret", "OLD.TXT", "old") == 0, "add OLD.TXT");
    write_file("C:/CMP/SEC.TXT", "sec", 3);
    expect(comp_one("C:/CMP/SEC.TXT", 0) == FS_ERR_ZIPPASS,
           "merge asks for the password first");
    fs_zip_set_password("C:/CMP/SEC.ZIP", "secret");
    expect(read_entry("C:/CMP/SEC.ZIP/OLD.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "old") == 0,
           "a refused merge leaves the old entry");
    expect(read_entry("C:/CMP/SEC.ZIP/SEC.TXT", text, (int)sizeof(text), &len) != 0,
           "a refused merge adds nothing");
    expect(comp_one("C:/CMP/SEC.TXT", 0) == 0, "merge uses the saved password");
    expect(read_entry("C:/CMP/SEC.ZIP/SEC.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "sec") == 0,
           "encrypted merge stores the file");
    expect(read_entry("C:/CMP/SEC.ZIP/OLD.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "old") == 0,
           "encrypted merge keeps the old entry");
    expect(fs_zip_have_password("C:/CMP/SEC.ZIP") == 1,
           "merge keeps the session password");

    make_dir("C:/CMPOUT");
    write_file("C:/CMP/SIDE.TXT", "side", 4);
    {
        char buf[FS_PATH_N];
        char *srcs[1];
        strncpy(buf, "C:/CMP/SIDE.TXT", sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        srcs[0] = buf;
        expect(fs_zip_compress_at(NULL, 1, "C:/CMPOUT/SIDE.ZIP", 0, NULL) == EINVAL,
               "compress at needs items");
        expect(fs_zip_compress_at(srcs, 1, NULL, 0, NULL) == EINVAL,
               "compress at needs a path");
        expect(fs_zip_compress_at(srcs, 1, "C:/CMPOUT/SIDE.ZIP", 0, NULL) == 0,
               "compress into a chosen folder");
    }
    expect(fs_exists("C:/CMP/SIDE.ZIP") == 0,
           "a chosen folder does not write beside the source");
    expect(read_entry("C:/CMPOUT/SIDE.ZIP/SIDE.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "side") == 0,
           "the stem is stored in the chosen zip");
    expect(read_file("C:/CMP/SIDE.TXT", text, (int)sizeof(text)) == 4
               && strcmp(text, "side") == 0,
           "compress into another folder leaves the source");

    write_file("C:/CMP/LOCK.TXT", "lock", 4);
    {
        char buf[FS_PATH_N];
        char *srcs[1];
        int enc, n, e;

        strncpy(buf, "C:/CMP/LOCK.TXT", sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        srcs[0] = buf;
        expect(fs_zip_compress_password(srcs, 1, "C:/CMP/LOCK.ZIP", 0, "secret", NULL)
                   == 0,
               "compress with a password");
        enc = 0;
        expect(fs_zip_probe("C:/CMP/LOCK.ZIP", &enc) == 0 && enc == 1,
               "the new zip is encrypted");
        expect(fs_zip_password_ok("C:/CMP/LOCK.ZIP", "secret") == 1,
               "the chosen password opens the new zip");
        expect(fs_zip_password_ok("C:/CMP/LOCK.ZIP", "wrong") == 0,
               "a wrong password does not open the new zip");
        expect(fs_zip_have_password("C:/CMP/LOCK.ZIP") == 0,
               "compress does not cache the new password");
        n = 0;
        e = fs_list_dir("C:/CMP/LOCK.ZIP", &ent, 1, &n);
        expect(e == FS_ERR_ZIPPASS, "opening the new zip asks for the password");

        fs_zip_set_password("C:/CMP/LOCK.ZIP", "");
        expect(fs_zip_have_password("C:/CMP/LOCK.ZIP") == 1,
               "an earlier open can cache an empty password");
        expect(fs_zip_compress_password(srcs, 1, "C:/CMP/LOCK.ZIP", 1, "next", NULL)
                   == 0,
               "replace with another password");
        expect(fs_zip_have_password("C:/CMP/LOCK.ZIP") == 0,
               "replace drops the cached password");
        enc = 0;
        expect(fs_zip_probe("C:/CMP/LOCK.ZIP", &enc) == 0 && enc == 1,
               "the replaced zip stays encrypted");
        expect(fs_zip_password_ok("C:/CMP/LOCK.ZIP", "next") == 1
                   && fs_zip_password_ok("C:/CMP/LOCK.ZIP", "secret") == 0,
               "replace uses the new password");
        n = 0;
        e = fs_list_dir("C:/CMP/LOCK.ZIP", &ent, 1, &n);
        expect(e == FS_ERR_ZIPPASS, "opening the replaced zip asks again");
    }

    make_dir("D:/");
    make_dir("D:/PACK");
    write_file("D:/PACK/NOTE.TXT", "one", 3);
    {
        char buf[FS_PATH_N], extra[FS_PATH_N];
        char *srcs[2];

        strncpy(buf, "D:/PACK/NOTE.TXT", sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        srcs[0] = buf;
        place_reset();
        memset(&hk, 0, sizeof(hk));
        hk.update = place_update;
        expect(fs_zip_compress_at(srcs, 1, "D:/PACK/OUT.ZIP", 1, &hk) == 0,
               "compress onto drive D");
        expect(g_place_saw_temp && g_place_saw_file
                   && strncmp(g_place_temp, "D:/PACK/~Z", 10) == 0,
               "the temporary zip is created in D:/PACK");
        expect(!g_place_copied && !g_place_on_c,
               "drive D does not copy the finished zip from C:");
        expect(!temp_zip_left("D:/PACK") && !temp_zip_left("C:/"),
               "drive D leaves no temporary zip");
        expect(read_entry("D:/PACK/OUT.ZIP/NOTE.TXT", text, (int)sizeof(text), &len)
                       == 0
                   && strcmp(text, "one") == 0,
               "the zip on D holds the file");

        write_file("D:/PACK/NOTE.TXT", "two", 3);
        place_reset();
        expect(fs_zip_compress_at(srcs, 1, "D:/PACK/OUT.ZIP", 1, &hk) == 0,
               "replace the zip on drive D");
        expect(g_place_saw_temp && !g_place_copied && !g_place_on_c,
               "replace builds the new zip in D:/PACK");
        expect(!temp_zip_left("D:/PACK") && !temp_zip_left("C:/"),
               "replace removes the temporary zip");
        expect(read_entry("D:/PACK/OUT.ZIP/NOTE.TXT", text, (int)sizeof(text), &len)
                       == 0
                   && strcmp(text, "two") == 0,
               "replace on D writes the new contents");

        write_file("D:/PACK/EXTRA.TXT", "ex", 2);
        strncpy(extra, "D:/PACK/EXTRA.TXT", sizeof(extra) - 1);
        extra[sizeof(extra) - 1] = '\0';
        srcs[1] = extra;
        place_reset();
        expect(fs_zip_compress_at(srcs, 2, "D:/PACK/OUT.ZIP", 0, &hk) == 0,
               "merge into the zip on drive D");
        expect(g_place_saw_temp && !g_place_on_c && !temp_zip_left("D:/PACK"),
               "merge keeps its temporary zip on D:");
        expect(read_entry("D:/PACK/OUT.ZIP/NOTE.TXT", text, (int)sizeof(text), &len)
                       == 0
                   && strcmp(text, "two") == 0,
               "merge on D keeps the earlier entry");
        expect(read_entry("D:/PACK/OUT.ZIP/EXTRA.TXT", text, (int)sizeof(text), &len)
                       == 0
                   && strcmp(text, "ex") == 0,
               "merge on D adds the new file");

        expect(zip_new("D:/PACK/OUTER.ZIP", NULL) == 0, "create a zip on D");
        expect(zip_add("D:/PACK/OUTER.ZIP", NULL, "A.TXT", "alpha") == 0,
               "store A.TXT on D");
        strncpy(buf, "D:/PACK/OUTER.ZIP/A.TXT", sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        place_reset();
        expect(fs_zip_compress_at(srcs, 1, "D:/PACK/OUTER.ZIP/IN.ZIP", 1, &hk) == 0,
               "compress an entry into a zip on D");
        expect(g_place_saw_temp && g_place_saw_file && !g_place_on_c,
               "a nested zip is built beside the archive on D");
        expect(!temp_zip_left("D:/PACK") && !temp_zip_left("C:/"),
               "the nested temporary zip is removed");
        raw = NULL;
        got = 0;
        expect(fs_zip_read("D:/PACK/OUTER.ZIP/IN.ZIP", &raw, &got) == 0 && got > 0,
               "read the nested zip on D");
        write_file("D:/PACK/GOT.ZIP", raw, got);
        free(raw);
        expect(read_entry("D:/PACK/GOT.ZIP/A.TXT", text, (int)sizeof(text), &len) == 0
                   && strcmp(text, "alpha") == 0,
               "the nested zip on D holds A.TXT");
    }
}

static int
has_ext(const char *path, const char *ext)
{
    size_t np, ne;

    if (path == NULL || ext == NULL) {
        return 0;
    }
    np = strlen(path);
    ne = strlen(ext);
    if (np < ne) {
        return 0;
    }
    return name_eq(path + (np - ne), ext);
}

static void
remove_logical(const char *logical)
{
    char host[PLAT_PATH_N];

    if (logical == NULL || logical[0] == '\0') {
        return;
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return;
    }
    unlink(host);
}

static void
remove_dir(const char *logical)
{
    char host[PLAT_PATH_N];

    if (logical == NULL || logical[0] == '\0') {
        return;
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return;
    }
    rmdir(host);
}

/* path is dir/~Z#####.ext */
static int
spilled_in(const char *path, const char *dir)
{
    char prefix[FS_PATH_N];
    size_t n;

    if (path == NULL || dir == NULL) {
        return 0;
    }
    if (fs_join(prefix, (int)sizeof(prefix), dir, "~Z") != 0) {
        return 0;
    }
    n = strlen(prefix);
    if (strncmp(path, prefix, n) != 0) {
        return 0;
    }
    return path[n] >= '0' && path[n] <= '9';
}

static void
clear_temp_env(void)
{
    unsetenv("TEMP");
    unsetenv("TMP");
}

static int
touch_rel(const char *path)
{
    FILE *fp;

    fp = fopen(path, "wb");
    if (fp == NULL) {
        return -1;
    }
    fclose(fp);
    return 0;
}

static void
test_picture_temp(void)
{
    unsigned char *before;
    char temp[FS_PATH_N];
    char temp2[FS_PATH_N];
    char text[32];
    long nbefore;

    before = NULL;
    nbefore = 0;
    temp[0] = '\0';
    temp2[0] = '\0';
    clear_temp_env();
    expect(zip_new("C:/PICS.ZIP", NULL) == 0, "create PICS.ZIP");
    expect(zip_add("C:/PICS.ZIP", NULL, "SHOT.BMP", "bmp-bytes") == 0, "add SHOT.BMP");
    expect(zip_add("C:/PICS.ZIP", NULL, "dir/ICON.PCX", "pcx-bytes") == 0,
           "add ICON.PCX");
    expect(zip_add("C:/PICS.ZIP", NULL, "PHOTO.JPEG", "jpeg-bytes") == 0,
           "add PHOTO.JPEG");
    expect(zip_add("C:/PICS.ZIP", NULL, "SCAN.TIFF", "tiff-bytes") == 0,
           "add SCAN.TIFF");
    expect(slurp("C:/PICS.ZIP", &before, &nbefore) == 0, "read PICS.ZIP");

    temp[0] = 'x';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/NO.BMP", temp, (int)sizeof(temp)) == ENOENT,
           "missing picture is not extracted");
    expect(temp[0] == '\0', "missing picture leaves no temp path");
    expect(fs_exists("C:/~Z00000.BMP") == 0, "missing picture leaves no temp file");
    expect(fs_is_dir("C:/TEMP") == 0, "a missing picture does not create TEMP");

    temp[0] = 'x';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/dir", temp, (int)sizeof(temp)) == EISDIR,
           "a folder is not spilled");
    expect(temp[0] == '\0', "a folder leaves no temp path");
    expect(fs_is_dir("C:/TEMP") == 0, "a folder does not create TEMP");

    make_dir("D:/");
    make_dir("D:/TEMP");
    expect(fs_is_dir("D:/TEMP") == 1, "D:/TEMP exists");
    expect(fs_zip_extract_temp("C:/PICS.ZIP/SHOT.BMP", temp, (int)sizeof(temp)) == 0,
           "extract SHOT.BMP");
    expect(has_ext(temp, ".BMP") == 1 && spilled_in(temp, "D:/TEMP"),
           "existing hard-disk TEMP is used");
    expect(fs_is_dir("C:/TEMP") == 0, "install TEMP is not created when one exists");
    expect(read_file(temp, text, (int)sizeof(text)) == 9
               && strcmp(text, "bmp-bytes") == 0,
           "temp matches the entry");
    expect(fs_zip_extract_temp("C:/PICS.ZIP/SHOT.BMP", temp2, (int)sizeof(temp2)) == 0,
           "second extract gets another temp");
    expect(strcmp(temp, temp2) != 0 && has_ext(temp2, ".BMP") == 1
               && spilled_in(temp2, "D:/TEMP"),
           "temps do not share a name");
    remove_logical(temp);
    remove_logical(temp2);
    remove_dir("D:/TEMP");

    make_dir("A:/");
    make_dir("A:/TEMP");
    expect(plat_drive_kind('A') == PLAT_DRIVE_FLOPPY, "A is a floppy");
    temp[0] = '\0';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/PHOTO.JPEG", temp, (int)sizeof(temp)) == 0,
           "extract PHOTO.JPEG");
    expect(has_ext(temp, ".JPG") == 1 && has_ext(temp, ".JPEG") == 0
               && spilled_in(temp, "C:/TEMP"),
           "hard-disk install gets a TEMP folder");
    expect(spilled_in(temp, "A:/TEMP") == 0, "floppy TEMP is not used");
    expect(read_file(temp, text, (int)sizeof(text)) == 10
               && strcmp(text, "jpeg-bytes") == 0,
           "jpeg temp matches");
    remove_logical(temp);
    temp[0] = '\0';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/SCAN.TIFF", temp, (int)sizeof(temp)) == 0,
           "extract SCAN.TIFF");
    expect(has_ext(temp, ".TIF") == 1 && has_ext(temp, ".TIFF") == 0
               && spilled_in(temp, "C:/TEMP"),
           "tiff temp is .TIF");
    expect(read_file(temp, text, (int)sizeof(text)) == 10
               && strcmp(text, "tiff-bytes") == 0,
           "tiff temp matches");
    remove_logical(temp);

    make_dir("D:/TEMP");
    temp[0] = '\0';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/dir/ICON.PCX", temp, (int)sizeof(temp))
               == 0,
           "extract nested ICON.PCX");
    expect(has_ext(temp, ".PCX") == 1 && spilled_in(temp, "C:/TEMP"),
           "C:/TEMP wins over another hard disk");
    expect(read_file(temp, text, (int)sizeof(text)) == 9
               && strcmp(text, "pcx-bytes") == 0,
           "pcx temp matches");
    remove_logical(temp);
    remove_dir("D:/TEMP");

    make_dir("D:/HOLD");
    expect(setenv("TEMP", "D:\\HOLD", 1) == 0, "set TEMP");
    temp[0] = '\0';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/SHOT.BMP", temp, (int)sizeof(temp)) == 0,
           "extract into TEMP");
    expect(spilled_in(temp, "D:/HOLD") && has_ext(temp, ".BMP"),
           "TEMP env names the folder");
    remove_logical(temp);
    clear_temp_env();

    expect(setenv("TEMP", "/tmp", 1) == 0, "set Unix TEMP");
    expect(setenv("TMP", "D:/HOLD", 1) == 0, "set TMP");
    temp[0] = '\0';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/PHOTO.JPEG", temp, (int)sizeof(temp)) == 0,
           "extract into TMP");
    expect(spilled_in(temp, "D:/HOLD") && has_ext(temp, ".JPG"),
           "a Unix TEMP is ignored and TMP is used");
    remove_logical(temp);
    clear_temp_env();
    remove_dir("D:/HOLD");

    expect(setenv("TEMP", "A:/TEMP", 1) == 0, "set floppy TEMP");
    temp[0] = '\0';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/dir/ICON.PCX", temp, (int)sizeof(temp))
               == 0,
           "extract past a floppy TEMP");
    expect(spilled_in(temp, "C:/TEMP") && spilled_in(temp, "A:/TEMP") == 0,
           "TEMP on a floppy is ignored");
    remove_logical(temp);
    clear_temp_env();

    remove_dir("C:/TEMP");
    write_file("C:/TEMP", "x", 1);
    expect(fs_is_dir("C:/TEMP") == 0 && fs_exists("C:/TEMP") == 1, "TEMP is a file");
    temp[0] = '\0';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/SHOT.BMP", temp, (int)sizeof(temp)) == 0,
           "extract when TEMP cannot be created");
    expect(spilled_in(temp, "C:/") && has_ext(temp, ".BMP")
               && spilled_in(temp, "C:/TEMP") == 0,
           "a blocked TEMP falls back to C:/");
    expect(fs_exists("C:/TEMP") == 1 && fs_is_dir("C:/TEMP") == 0,
           "the TEMP file is left in place");
    remove_logical(temp);
    remove_logical("C:/TEMP");

    expect(touch_rel("dosroot/C.CD") == 0, "mark C as CD-ROM");
    expect(plat_drive_kind('C') == PLAT_DRIVE_CDROM, "C is a CD-ROM");
    temp[0] = '\0';
    expect(fs_zip_extract_temp("C:/PICS.ZIP/PHOTO.JPEG", temp, (int)sizeof(temp)) == 0,
           "extract when install is not a hard disk");
    expect(spilled_in(temp, "C:/") && has_ext(temp, ".JPG")
               && fs_is_dir("C:/TEMP") == 0,
           "CD-ROM install puts the file in C:/");
    remove_logical(temp);
    unlink("dosroot/C.CD");
    expect(plat_drive_kind('C') == PLAT_DRIVE_HARD, "C is a hard disk again");

    expect(file_same("C:/PICS.ZIP", before, nbefore) == 1,
           "picture extract leaves the zip bytes");
    free(before);
    before = NULL;

    expect(zip_new("C:/SECPIC.ZIP", "secret") == 0, "create encrypted pictures");
    expect(zip_add("C:/SECPIC.ZIP", "secret", "LOCK.GIF", "gif-bytes") == 0,
           "add LOCK.GIF");
    expect(slurp("C:/SECPIC.ZIP", &before, &nbefore) == 0, "read locked zip");
    temp[0] = 'x';
    expect(fs_zip_extract_temp("C:/SECPIC.ZIP/LOCK.GIF", temp, (int)sizeof(temp))
               == FS_ERR_ZIPPASS,
           "locked picture needs the session password");
    expect(temp[0] == '\0', "locked picture leaves no temp path");
    expect(fs_exists("C:/~Z00000.GIF") == 0, "locked picture leaves no C: file");
    expect(fs_exists("C:/TEMP/~Z00000.GIF") == 0, "locked picture leaves no TEMP file");
    expect(fs_is_dir("C:/TEMP") == 0, "a locked picture does not create TEMP");
    expect(file_same("C:/SECPIC.ZIP", before, nbefore) == 1,
           "a refused picture extract leaves the zip");
    fs_zip_set_password("C:/SECPIC.ZIP", "secret");
    expect(fs_zip_extract_temp("C:/SECPIC.ZIP/LOCK.GIF", temp, (int)sizeof(temp)) == 0,
           "session password extracts the picture");
    expect(has_ext(temp, ".GIF") == 1 && spilled_in(temp, "C:/TEMP"),
           "locked temp keeps .GIF in TEMP");
    expect(read_file(temp, text, (int)sizeof(text)) == 9
               && strcmp(text, "gif-bytes") == 0,
           "locked temp matches");
    expect(file_same("C:/SECPIC.ZIP", before, nbefore) == 1,
           "password extract leaves the zip");
    free(before);
    remove_logical(temp);
    clear_temp_env();
}

#define BAR_CAP 512

static unsigned long g_bar_done[BAR_CAP];
static unsigned long g_bar_total[BAR_CAP];
static int g_bar_n;
static int g_bar_drop;
static int g_bar_begins;
static int g_bar_ends;
static int g_bar_end_at;
static unsigned long g_bar_begin_total;
static int g_bar_arm;

static void
bar_reset(void)
{
    g_bar_n = 0;
    g_bar_drop = 0;
    g_bar_begins = 0;
    g_bar_ends = 0;
    g_bar_end_at = -1;
    g_bar_begin_total = 0;
    g_bar_arm = 0;
}

static int
bar_pump(void *ctx)
{
    (void)ctx;
    if (g_bar_arm && g_bar_n > 0) {
        return 1;
    }
    return 0;
}

static void
bar_begin(void *ctx, const char *title, unsigned long total)
{
    (void)ctx;
    (void)title;
    g_bar_begins++;
    g_bar_begin_total = total;
}

static void
bar_end(void *ctx)
{
    (void)ctx;
    if (g_bar_ends == 0) {
        g_bar_end_at = g_bar_n;
    }
    g_bar_ends++;
}

static void
bar_update(void *ctx, const char *src, const char *dest, unsigned long done,
           unsigned long total, unsigned long n_done, unsigned long n_total)
{
    (void)ctx;
    (void)src;
    (void)dest;
    (void)n_done;
    (void)n_total;
    if (g_bar_n < BAR_CAP) {
        g_bar_done[g_bar_n] = done;
        g_bar_total[g_bar_n] = total;
        g_bar_n++;
    } else {
        g_bar_drop++;
    }
}

static FsHooks
bar_hooks(void)
{
    FsHooks h;

    memset(&h, 0, sizeof(h));
    h.pump = bar_pump;
    h.begin = bar_begin;
    h.update = bar_update;
    h.end = bar_end;
    return h;
}

static int
saw_mid(unsigned long tot)
{
    int i;

    for (i = 0; i < g_bar_n; i++) {
        if (g_bar_total[i] == tot && g_bar_done[i] > 0 && g_bar_done[i] < tot) {
            return 1;
        }
    }
    return 0;
}

static int
saw_full(unsigned long tot)
{
    int i;

    for (i = 0; i < g_bar_n; i++) {
        if (g_bar_total[i] == tot && g_bar_done[i] == tot) {
            return 1;
        }
    }
    return 0;
}

/* One contiguous run of tot never moves backward. */
static int
climbs(unsigned long tot)
{
    int i, in;
    unsigned long prev;

    in = 0;
    prev = 0;
    for (i = 0; i < g_bar_n; i++) {
        if (g_bar_total[i] != tot) {
            in = 0;
            continue;
        }
        if (in && g_bar_done[i] < prev) {
            return 0;
        }
        prev = g_bar_done[i];
        in = 1;
    }
    return 1;
}

static int
full_before_end(unsigned long tot)
{
    int i;

    if (g_bar_end_at < 0) {
        return 0;
    }
    for (i = 0; i < g_bar_end_at && i < g_bar_n; i++) {
        if (g_bar_total[i] == tot && g_bar_done[i] == tot) {
            return 1;
        }
    }
    return 0;
}

/* After an item fills, a later sample of the same size starts lower. */
static int
saw_restart(unsigned long tot)
{
    int i, full;

    full = 0;
    for (i = 0; i < g_bar_n; i++) {
        if (g_bar_total[i] == tot && g_bar_done[i] == tot) {
            full = 1;
        } else if (full && g_bar_total[i] == tot && g_bar_done[i] < tot) {
            return 1;
        }
    }
    return 0;
}

static void
fill_lcg(unsigned char *p, unsigned long n)
{
    unsigned long i;
    unsigned int s;

    s = 1u;
    for (i = 0; i < n; i++) {
        s = s * 1103515245u + 12345u;
        p[i] = (unsigned char)(s >> 16);
    }
}

static int
entry_match(const char *logical, const unsigned char *want, unsigned long n)
{
    void *got;
    unsigned long glen;
    int ok;

    got = NULL;
    glen = 0;
    if (fs_zip_read(logical, &got, &glen) != 0) {
        return 0;
    }
    ok = (glen == n && (n == 0 || memcmp(got, want, (size_t)n) == 0));
    free(got);
    return ok;
}

static int
host_match(const char *logical, const unsigned char *want, unsigned long n)
{
    unsigned char *got;
    long glen;
    int ok;

    got = NULL;
    glen = 0;
    if (slurp(logical, &got, &glen) != 0) {
        return 0;
    }
    ok = (glen == (long)n && (n == 0 || memcmp(got, want, (size_t)n) == 0));
    free(got);
    return ok;
}

static int
compress_at(const char *src, const char *dest, FsHooks *hk)
{
    char buf[FS_PATH_N];
    char *srcs[1];

    strncpy(buf, src, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    srcs[0] = buf;
    if (dest == NULL) {
        return fs_zip_compress(srcs, 1, 0, hk);
    }
    return fs_zip_compress_at(srcs, 1, dest, 0, hk);
}

static void
test_byte_bar(void)
{
    FsHooks hk;
    unsigned char *buf;
    unsigned char *zipbytes;
    char ba[FS_PATH_N], bb[FS_PATH_N];
    char *two[2];
    long zlen, nest_n;
    void *nest;
    unsigned long nest_len;
    int e;

    make_dir("C:/BAR");
    buf = (unsigned char *)malloc(200000);
    expect(buf != NULL, "allocate the byte-bar sample");
    if (buf == NULL) {
        return;
    }
    fill_lcg(buf, 80000);
    write_file("C:/BAR/BIG.BIN", buf, 80000);
    expect(compress_at("C:/BAR/BIG.BIN", "C:/BAR/PACK.ZIP", NULL) == 0,
           "pack the extract sample");
    bar_reset();
    hk = bar_hooks();
    e = fs_zip_extract("C:/BAR/PACK.ZIP", "C:/BAR", &hk);
    expect(e == 0 && g_bar_begins == 1 && g_bar_ends == 1 && g_bar_begin_total == 80000
               && g_bar_drop == 0,
           "extract keeps one bar for 80000 bytes");
    expect(saw_mid(80000) && climbs(80000) && saw_full(80000),
           "extract bar climbs through destination bytes");
    expect(host_match("C:/BAR/PACK/BIG.BIN", buf, 80000), "extracted bytes match");

    expect(compress_at("C:/BAR/BIG.BIN", "C:/BAR/STOP.ZIP", NULL) == 0,
           "pack the cancel sample");
    bar_reset();
    g_bar_arm = 1;
    hk = bar_hooks();
    e = fs_zip_extract("C:/BAR/STOP.ZIP", "C:/BAR", &hk);
    expect(e == FS_ERR_CANCEL && g_bar_begins == 1 && g_bar_ends == 1,
           "extract cancel stops the one bar");
    expect(fs_exists("C:/BAR/STOP/BIG.BIN") == 0,
           "extract cancel leaves no partial file");

    fill_lcg(buf, 200000);
    write_file("C:/BAR/WIDE.BIN", buf, 200000);
    bar_reset();
    hk = bar_hooks();
    e = compress_at("C:/BAR/WIDE.BIN", NULL, &hk);
    zipbytes = NULL;
    zlen = 0;
    if (slurp("C:/BAR/WIDE.ZIP", &zipbytes, &zlen) != 0) {
        zlen = -1;
    }
    free(zipbytes);
    expect(e == 0 && g_bar_begins == 1 && g_bar_ends == 1 && g_bar_begin_total == 200000
               && g_bar_drop == 0,
           "compress keeps one bar");
    expect(saw_mid(200000) && climbs(200000),
           "compress fill is per item while the zip size is unknown");
    expect(zlen > 4096 && zlen != 200000, "destination zip is its own length");
    expect(!saw_mid((unsigned long)zlen) && !saw_full((unsigned long)zlen),
           "the finished zip is renamed in place");
    expect(!temp_zip_left("C:/BAR") && !temp_zip_left("C:/"),
           "compress leaves the temporary zip out of C:");
    expect(entry_match("C:/BAR/WIDE.ZIP/WIDE.BIN", buf, 200000),
           "compressed bytes match");

    fill_lcg(buf, 70000);
    write_file("C:/BAR/A.BIN", buf, 70000);
    fill_lcg(buf + 1, 70000);
    buf[0] = 1;
    write_file("C:/BAR/B.BIN", buf, 70000);
    expect(zip_new("C:/BAR/INTO.ZIP", NULL) == 0, "create the copy target");
    strncpy(ba, "C:/BAR/A.BIN", sizeof(ba) - 1);
    ba[sizeof(ba) - 1] = '\0';
    strncpy(bb, "C:/BAR/B.BIN", sizeof(bb) - 1);
    bb[sizeof(bb) - 1] = '\0';
    two[0] = ba;
    two[1] = bb;
    bar_reset();
    hk = bar_hooks();
    e = fs_copy(two, 2, "C:/BAR/INTO.ZIP", 0, &hk);
    expect(e == 0 && g_bar_begins == 1 && g_bar_ends == 1 && g_bar_drop == 0,
           "zip copy keeps one bar");
    expect(g_bar_begin_total == 140000 && saw_mid(70000) && saw_full(70000)
               && saw_restart(70000),
           "zip copy fills each item on its own");
    expect(entry_match("C:/BAR/INTO.ZIP/A.BIN", buf, 70000) == 0,
           "first zip-copy entry is the other file");
    /* A.BIN was the first LCG block. Rebuild it and check both entries. */
    fill_lcg(buf, 70000);
    expect(entry_match("C:/BAR/INTO.ZIP/A.BIN", buf, 70000),
           "first file landed in the zip");
    fill_lcg(buf + 1, 70000);
    buf[0] = 1;
    expect(entry_match("C:/BAR/INTO.ZIP/B.BIN", buf, 70000),
           "second file landed in the zip");

    expect(zip_new("C:/BAR/NEST.ZIP", NULL) == 0, "create the nested archive");
    fill_lcg(buf, 70000);
    write_file("C:/BAR/IN.BIN", buf, 70000);
    bar_reset();
    hk = bar_hooks();
    e = compress_at("C:/BAR/IN.BIN", "C:/BAR/NEST.ZIP/IN.ZIP", &hk);
    nest = NULL;
    nest_len = 0;
    nest_n = 0;
    if (fs_zip_read("C:/BAR/NEST.ZIP/IN.ZIP", &nest, &nest_len) == 0) {
        nest_n = (long)nest_len;
    }
    free(nest);
    expect(e == 0 && g_bar_begins == 1 && g_bar_ends == 1 && g_bar_drop == 0,
           "nested compress keeps one bar through the entry write");
    expect(saw_mid(70000) && climbs(70000), "nested fill is per item");
    expect(nest_n > 4096 && nest_n != 70000 && saw_mid((unsigned long)nest_n)
               && climbs((unsigned long)nest_n) && saw_full((unsigned long)nest_n)
               && full_before_end((unsigned long)nest_n),
           "nested bar stays open while the temp zip is written");
    free(buf);
}

static void
test_move_inside(void)
{
    char text[32];
    unsigned long len;

    expect(zip_new("C:/INSIDE.ZIP", NULL) == 0, "create the same-archive move zip");
    expect(zip_add("C:/INSIDE.ZIP", NULL, "KEEP.TXT", "keep") == 0,
           "add the file that stays");
    expect(zip_add("C:/INSIDE.ZIP", NULL, "dir/MOVE.TXT", "moved") == 0,
           "add the file to move");
    expect(fs_mkdir("C:/INSIDE.ZIP", "DEST") == 0, "folder inside the move zip");
    expect(copy_one("C:/INSIDE.ZIP/dir/MOVE.TXT", "C:/INSIDE.ZIP/DEST", 1) == 0,
           "move a file inside the same zip");
    expect(fs_exists("C:/INSIDE.ZIP/dir/MOVE.TXT") == 0,
           "moved entry left its old folder");
    expect(read_entry("C:/INSIDE.ZIP/DEST/MOVE.TXT", text, (int)sizeof(text), &len) == 0
               && len == 5 && strcmp(text, "moved") == 0,
           "moved entry keeps its bytes");
    expect(read_entry("C:/INSIDE.ZIP/KEEP.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "keep") == 0,
           "same-archive move leaves the other file");
}

static long
zip_bytes(const char *logical)
{
    char host[PLAT_PATH_N];
    struct stat st;

    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    if (stat(host, &st) != 0) {
        return -1;
    }
    return (long)st.st_size;
}

static long
log_end(void)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    long n;

    if (host_of("C:/FINDER.LOG", host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return -1;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    n = ftell(fp);
    fclose(fp);
    return n;
}

static int
log_has(long mark, const char *needle)
{
    char host[PLAT_PATH_N];
    char line[2048];
    FILE *fp;

    if (mark < 0 || needle == NULL
        || host_of("C:/FINDER.LOG", host, (int)sizeof(host)) != 0) {
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    if (fseek(fp, mark, SEEK_SET) != 0) {
        fclose(fp);
        return 0;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (strstr(line, needle) != NULL) {
            fclose(fp);
            return 1;
        }
    }
    fclose(fp);
    return 0;
}

/* The last 98 bytes are a 56-byte Zip64 end record, a locator aimed at it,
 * and a classic end record whose central-directory size matches. */
static int
zip64_tail_ok(const char *logical)
{
    char host[PLAT_PATH_N];
    unsigned char buf[98];
    FILE *fp;
    long size;
    unsigned long cd_off, cd_size, z64_cd, z64_off;

    if (host_of(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return 0;
    }
    size = ftell(fp);
    if (size < 98 || fseek(fp, size - 98, SEEK_SET) != 0
        || fread(buf, 1, 98, fp) != 98) {
        fclose(fp);
        return 0;
    }
    fclose(fp);
    if (buf[0] != 0x50 || buf[1] != 0x4b || buf[2] != 0x06 || buf[3] != 0x06
        || buf[56] != 0x50 || buf[57] != 0x4b || buf[58] != 0x06 || buf[59] != 0x07
        || buf[76] != 0x50 || buf[77] != 0x4b || buf[78] != 0x05 || buf[79] != 0x06) {
        return 0;
    }
    z64_cd = (unsigned long)buf[40] | ((unsigned long)buf[41] << 8)
             | ((unsigned long)buf[42] << 16) | ((unsigned long)buf[43] << 24);
    z64_off = (unsigned long)buf[64] | ((unsigned long)buf[65] << 8)
              | ((unsigned long)buf[66] << 16) | ((unsigned long)buf[67] << 24);
    cd_size = (unsigned long)buf[88] | ((unsigned long)buf[89] << 8)
              | ((unsigned long)buf[90] << 16) | ((unsigned long)buf[91] << 24);
    cd_off = (unsigned long)buf[92] | ((unsigned long)buf[93] << 8)
             | ((unsigned long)buf[94] << 16) | ((unsigned long)buf[95] << 24);
    if (buf[44] != 0 || buf[45] != 0 || buf[46] != 0 || buf[47] != 0 || buf[68] != 0
        || buf[69] != 0 || buf[70] != 0 || buf[71] != 0) {
        return 0;
    }
    return cd_size == z64_cd && z64_off == (unsigned long)(size - 98)
           && cd_off + cd_size == z64_off;
}

static void
test_rename_inplace(void)
{
    struct RawEnt raw[4];
    FolderEntry ent;
    char text[32];
    unsigned long len, want_kid, want_note, want_dir;
    long before, after, mark;

    raw_set(&raw[0], "KEEP.TXT", "keep");
    raw[0].dos_date = DOS_NOTE_DATE;
    raw[0].dos_time = DOS_NOTE_TIME;
    raw_set(&raw[1], "dir/MOVE.TXT", "moved");
    raw[1].dos_date = DOS_KID_DATE;
    raw_set(&raw[2], "dir/STAY.TXT", "stay");
    raw[2].dos_date = DOS_KID_DATE;
    expect(build_zip("C:/FAST.ZIP", raw, 3) == 0, "build the in-place move archive");
    want_note = fs_fat_mtime(DOS_NOTE_DATE, DOS_NOTE_TIME);
    want_kid = fs_fat_mtime(DOS_KID_DATE, 0);
    before = zip_bytes("C:/FAST.ZIP");
    mark = log_end();
    expect(copy_one("C:/FAST.ZIP/dir/MOVE.TXT", "C:/FAST.ZIP", 1) == 0,
           "move a shorter name inside the same zip");
    after = zip_bytes("C:/FAST.ZIP");
    expect(before > 0 && after == before - 4,
           "in-place move only shrinks the central name");
    expect(log_has(mark, "entries, zip status 0"), "in-place move logs a rename");
    expect(!log_has(mark, "zip delete rewrite "),
           "in-place move does not rewrite the archive");
    expect(fs_exists("C:/FAST.ZIP/dir/MOVE.TXT") == 0,
           "shorter name left the old folder");
    expect(read_entry("C:/FAST.ZIP/MOVE.TXT", text, (int)sizeof(text), &len) == 0
               && len == 5 && strcmp(text, "moved") == 0,
           "shorter name keeps its bytes");
    expect(read_entry("C:/FAST.ZIP/dir/STAY.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "stay") == 0,
           "in-place move leaves the sibling");
    expect(read_entry("C:/FAST.ZIP/KEEP.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "keep") == 0,
           "in-place move leaves the other root file");
    expect(find_label("C:/FAST.ZIP", "MOVE.TXT", &ent) == 0 && ent.mtime == want_kid,
           "in-place move keeps the DOS date");
    expect(find_label("C:/FAST.ZIP", "KEEP.TXT", &ent) == 0 && ent.mtime == want_note,
           "in-place move leaves the other DOS date");

    before = after;
    mark = log_end();
    expect(copy_one("C:/FAST.ZIP/MOVE.TXT", "C:/FAST.ZIP/SUB", 1) == 0,
           "move the name back onto a longer path");
    after = zip_bytes("C:/FAST.ZIP");
    expect(after == before + 4, "longer name spends the pad");
    expect(log_has(mark, "entries, zip status 0"), "pad spend logs a rename");
    expect(!log_has(mark, "zip delete rewrite "),
           "pad spend does not rewrite the archive");
    expect(fs_exists("C:/FAST.ZIP/MOVE.TXT") == 0, "longer name left the zip root");
    expect(read_entry("C:/FAST.ZIP/SUB/MOVE.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "moved") == 0,
           "longer name keeps its bytes");
    expect(find_label("C:/FAST.ZIP/SUB", "MOVE.TXT", &ent) == 0
               && ent.mtime == want_kid,
           "pad spend keeps the DOS date");
    expect(read_entry("C:/FAST.ZIP/KEEP.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "keep") == 0,
           "pad spend leaves the other root file");

    raw_set(&raw[0], "files/", "");
    raw[0].dos_date = DOS_DIR_DATE;
    raw_set(&raw[1], "files/A.TXT", "aaa");
    raw[1].dos_date = DOS_KID_DATE;
    raw_set(&raw[2], "files/B.TXT", "bbb");
    raw[2].dos_date = DOS_KID_DATE;
    raw_set(&raw[3], "other/C.TXT", "ccc");
    raw[3].dos_date = DOS_NOTE_DATE;
    raw[3].dos_time = DOS_NOTE_TIME;
    expect(build_zip("C:/FOLD.ZIP", raw, 4) == 0, "build the in-place folder archive");
    want_dir = fs_fat_mtime(DOS_DIR_DATE, 0);
    before = zip_bytes("C:/FOLD.ZIP");
    mark = log_end();
    expect(fs_rename("C:/FOLD.ZIP/files", "a") == 0, "rename a folder inside the zip");
    after = zip_bytes("C:/FOLD.ZIP");
    expect(before > 0 && after == before - 12,
           "folder rename only shrinks the three central names");
    expect(log_has(mark, "entries, zip status 0"), "folder rename logs a rename");
    expect(!log_has(mark, "zip delete rewrite "),
           "folder rename does not rewrite the archive");
    expect(fs_exists("C:/FOLD.ZIP/files") == 0, "old folder name is gone");
    expect(find_label("C:/FOLD.ZIP", "a", &ent) == 0 && (ent.attr & FS_ATTR_DIR) != 0
               && ent.mtime == want_dir,
           "renamed folder keeps its DOS date");
    expect(read_entry("C:/FOLD.ZIP/a/A.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "aaa") == 0,
           "renamed folder keeps the first child");
    expect(read_entry("C:/FOLD.ZIP/a/B.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "bbb") == 0,
           "renamed folder keeps the second child");
    expect(find_label("C:/FOLD.ZIP/a", "A.TXT", &ent) == 0 && ent.mtime == want_kid,
           "renamed child keeps its DOS date");
    expect(read_entry("C:/FOLD.ZIP/other/C.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "ccc") == 0,
           "folder rename leaves the other folder");

    expect(zip_new("C:/SLOW.ZIP", NULL) == 0, "create the fallback rename zip");
    expect(zip_add("C:/SLOW.ZIP", NULL, "A.TXT", "alpha") == 0, "add the short name");
    expect(zip_add("C:/SLOW.ZIP", NULL, "KEEP.TXT", "keep") == 0,
           "add the fallback sibling");
    mark = log_end();
    expect(fs_rename("C:/SLOW.ZIP/A.TXT", "AB.TXT") == 0,
           "a one-byte longer name still renames");
    expect(log_has(mark, "zip rename keep copy "),
           "a one-byte growth keeps the copy path");
    expect(fs_exists("C:/SLOW.ZIP/A.TXT") == 0, "the short name was replaced");
    expect(read_entry("C:/SLOW.ZIP/AB.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "alpha") == 0,
           "the fallback rename keeps its bytes");
    expect(read_entry("C:/SLOW.ZIP/KEEP.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "keep") == 0,
           "the fallback rename leaves the sibling");

    expect(zip_new("C:/CLASH.ZIP", NULL) == 0, "create the collision zip");
    expect(zip_add("C:/CLASH.ZIP", NULL, "ONE.TXT", "old") == 0,
           "add the name in the way");
    expect(zip_add("C:/CLASH.ZIP", NULL, "dir/ONE.TXT", "new") == 0, "add the mover");
    expect(copy_one("C:/CLASH.ZIP/dir/ONE.TXT", "C:/CLASH.ZIP", 1) == 0,
           "a colliding name still moves");
    expect(fs_exists("C:/CLASH.ZIP/dir/ONE.TXT") == 0, "the colliding source is gone");
    expect(read_entry("C:/CLASH.ZIP/ONE.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "new") == 0,
           "the colliding move replaces the old bytes");

    expect(zip_new("C:/CRYPT.ZIP", "secret") == 0, "create the encrypted rename zip");
    expect(zip_add("C:/CRYPT.ZIP", "secret", "secretname.txt", "hidden") == 0,
           "add the encrypted name");
    expect(zip_add("C:/CRYPT.ZIP", "secret", "KEEP.TXT", "keep") == 0,
           "add the encrypted sibling");
    fs_zip_set_password("C:/CRYPT.ZIP", "secret");
    before = zip_bytes("C:/CRYPT.ZIP");
    mark = log_end();
    expect(fs_rename("C:/CRYPT.ZIP/secretname.txt", "a.txt") == 0,
           "rename an encrypted entry in place");
    after = zip_bytes("C:/CRYPT.ZIP");
    expect(before > 0 && after == before - 9,
           "encrypted rename only shrinks the central name");
    expect(zip64_tail_ok("C:/CRYPT.ZIP"),
           "encrypted rename keeps the zip64 end record");
    expect(log_has(mark, "entries, zip status 0"), "encrypted rename logs a rename");
    expect(!log_has(mark, "zip delete rewrite "),
           "encrypted rename does not rewrite the archive");
    expect(read_entry("C:/CRYPT.ZIP/a.txt", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "hidden") == 0,
           "encrypted rename keeps the ciphertext readable");
    expect(read_entry("C:/CRYPT.ZIP/KEEP.TXT", text, (int)sizeof(text), &len) == 0
               && strcmp(text, "keep") == 0,
           "encrypted rename leaves the other entry");
}

static void
test_operation_log(void)
{
    static const char *markers[] = {"folder C:/GROW.ZIP: 260 names, ",
                                    "folder release C:/GROW.ZIP: 260 names, ",
                                    "folder C:/NO.ZIP: 0 names, 0 bytes, error ",
                                    "zip extract: error 0 (ok) (",
                                    "zip extract temporary: error 0 (ok) (",
                                    "zip copy: ",
                                    "zip move: ",
                                    "zip delete: ",
                                    "copy batch: ",
                                    "move batch: ",
                                    "delete batch: ",
                                    "zip compress: error 0 (ok) (",
                                    "zip compress files ",
                                    "zip extract files ",
                                    "zip drop name preflight:",
                                    "zip compress file ",
                                    "zip extract file ",
                                    "zip move count: ",
                                    "zip move entry ",
                                    "zip move extract ",
                                    "zip move write ",
                                    "same archive 1",
                                    "zip remove list ",
                                    "zip remove delete ",
                                    "zip remove done ",
                                    "zip delete resolve ",
                                    "zip delete open ",
                                    "zip delete rewrite ",
                                    "zip delete close ",
                                    "zip delete entries ",
                                    "zip entry lookup ",
                                    "zip entry open ",
                                    "zip entry body ",
                                    "zip entry close ",
                                    "entries, zip status 0",
                                    "zip rename keep copy ",
                                    "plat_list_drives called",
                                    "plat_drive_kind C: called",
                                    "plat_disk_space C: called",
                                    "plat_volume_label C: called"};
    enum { LOG_MARKER_N = sizeof(markers) / sizeof(markers[0]) };
    int seen[LOG_MARKER_N];
    int i;
    FILE *fp;
    char line[2048], host[PLAT_PATH_N];

    memset(seen, 0, sizeof(seen));
    plat_log_close();
    expect(plat_host_path("C:/FINDER.LOG", host, (int)sizeof(host)) == 0,
           "operation log path");
    fp = fopen(host, "r");
    expect(fp != NULL, "operation log exists");
    if (fp == NULL) {
        return;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        for (i = 0; i < LOG_MARKER_N; i++) {
            if (strstr(line, markers[i]) != NULL) {
                if (strncmp(markers[i], "plat_", 5) == 0
                    || strncmp(markers[i], "folder release ", 15) == 0
                    || strstr(line, " ms)") != NULL) {
                    seen[i] = 1;
                }
            }
        }
    }
    fclose(fp);
    for (i = 0; i < LOG_MARKER_N; i++) {
        expect(seen[i], markers[i]);
    }
}

static void
check_compact_listing(const char *path)
{
    FolderEntry rows[64];
    FolderListing listing;
    int i, j, n, err;

    memset(&listing, 0, sizeof(listing));
    err = fs_list_dir(path, rows, 64, &n);
    expect(err == 0 && fs_listing_read(&listing, path) == 0 && listing.n == n,
           "compact ZIP listing has the fixed-span row count");
    for (i = 0; i < n; i++) {
        for (j = 0; j < listing.n; j++) {
            if (strcmp(rows[i].label, listing.ents[j].label) == 0) {
                break;
            }
        }
        expect(j < listing.n, "compact ZIP listing preserves child names");
        if (j < listing.n) {
            expect(rows[i].size == listing.ents[j].size
                       && rows[i].mtime == listing.ents[j].mtime
                       && rows[i].attr == listing.ents[j].attr,
                   "compact ZIP listing preserves dates, directory merges, and sizes");
        }
    }
    fs_listing_clear(&listing);
}

static void
test_read_into_errors(void)
{
    struct RawEnt row;
    char host[PLAT_PATH_N];
    unsigned char buffer[4];
    unsigned long length;
    FILE *fp;

    raw_set(&row, "BAD.TXT", "abc");
    expect(build_zip("C:/READBAD.ZIP", &row, 1) == 0, "create ZIP CRC fixture");
    expect(host_of("C:/READBAD.ZIP", host, (int)sizeof(host)) == 0, "CRC fixture host");
    fp = fopen(host, "r+b");
    expect(fp != NULL, "open CRC fixture");
    if (fp != NULL) {
        expect(fseek(fp, 37, SEEK_SET) == 0 && fputc('z', fp) != EOF,
               "corrupt stored ZIP payload without changing CRC");
        fclose(fp);
    }
    memset(buffer, 0x5a, sizeof(buffer));
    length = 99;
    expect(fs_zip_read_into("C:/READBAD.ZIP/BAD.TXT", buffer, 3, &length) != 0
               && length == 0 && buffer[3] == 0x5a,
           "caller-buffer read rejects CRC failures and preserves bounds");
    length = 99;
    expect(fs_zip_read_into("C:/READBAD.ZIP/MISSING.TXT", buffer, 3, &length) == ENOENT
               && length == 0,
           "caller-buffer read preserves missing-entry errors");
}

static void
test_compact_semantics(void)
{
    struct RawEnt raw[6];
    char longname[310];

    raw_set(&raw[0], "parent/child.txt", "x");
    raw_set(&raw[1], "PARENT/", NULL);
    raw[1].dos_date = (44u << 9) | (3u << 5) | 7u;
    raw_set(&raw[2], "mixed", "file");
    raw_set(&raw[3], "MIXED/child.txt", "child");
    memset(longname, 'x', 300);
    strcpy(longname + 300, ".txt");
    raw_set(&raw[4], longname, "long");
    raw_set(&raw[5], "../unsafe.txt", "skip");
    expect(build_zip("C:/COMPACT.ZIP", raw, 6) == 0,
           "create compact semantics archive");
    check_compact_listing("C:/COMPACT.ZIP");
    check_compact_listing("C:/COMPACT.ZIP/parent");
}

static void
test_model_growth(void)
{
    FolderModel *m;
    char name[32];
    int i;

    expect(zip_new("C:/GROW.ZIP", NULL) == 0, "create growing ZIP listing");
    for (i = 0; i < 260; i++) {
        snprintf(name, sizeof(name), "F%04d.TXT", i);
        expect(zip_add("C:/GROW.ZIP", NULL, name, "x") == 0,
               "add growing ZIP listing entry");
    }
    m = fs_model_acquire("C:/GROW.ZIP");
    expect(m != NULL && m->load_err == 0 && m->listing.n == 260
               && !m->listing.truncated,
           "ZIP model grows without truncating rows");
    if (m != NULL && m->listing.n == 260) {
        expect(strcmp(m->listing.ents[0].label, "F0000.TXT") == 0
                   && strcmp(m->listing.ents[259].label, "F0259.TXT") == 0,
               "grown ZIP listing keeps first and last rows");
    }
    fs_model_release(m);
    expect(m != NULL && m->listing.ents == NULL && m->listing.capacity == 0,
           "ZIP listing releases its entry block");
}

int
main(void)
{
    char tmpl[64];
    char repo[512];
    char *dir;

    if (getcwd(repo, sizeof(repo)) == NULL) {
        perror("getcwd");
        return 1;
    }
    strcpy(tmpl, "/tmp/finder-ziptest-XXXXXX");
    dir = mkdtemp(tmpl);
    if (dir == NULL) {
        perror("mkdtemp");
        return 1;
    }
    if (chdir(dir) != 0) {
        perror("chdir");
        return 1;
    }
    printf("zip sandbox %s\n", dir);
    expect(plat_init_ex("dosroot") == 0, "plat_init_ex");
    plat_log_open("FINDER.LOG");
    expect(fs_refresh_volumes() >= 1, "volumes");

    test_read_into_errors();
    test_compact_semantics();
    test_model_growth();
    test_archive();
    test_zip_dates();
    test_drag_leaves();
    test_extract();
    test_extract_renaming();
    test_drop_renaming();
    test_compress();
    test_real_dir_and_rejects();
    test_unsafe_long_and_trunc();
    test_password();
    test_aes_seek_symlink_case();
    test_implode(repo);
    test_picture_temp();
    test_byte_bar();
    test_move_inside();
    test_rename_inplace();
    test_operation_log();

    if (g_fail) {
        fprintf(stderr, "zip tests failed\n");
        return 1;
    }
    printf("zip tests passed\n");
    return 0;
}
