#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include "fs/fs.h"
#include "fs/description.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "shell/types.h"

static int fail_block_growth;
static unsigned long fail_arena_bytes;
static int track_copy_buffer, copy_allocations;
static void *copy_buffer;
void *__real_plat_block_alloc(unsigned long bytes);
void *__wrap_plat_block_alloc(unsigned long bytes);
void __real_plat_block_free(void *block);
void __wrap_plat_block_free(void *block);

void *
__wrap_plat_block_alloc(unsigned long bytes)
{
    void *block;

    if (fail_arena_bytes > 0 && bytes == fail_arena_bytes) {
        return NULL;
    }
    block = __real_plat_block_alloc(bytes);
    if (track_copy_buffer && bytes == 32768 && block != NULL) {
        copy_allocations++;
        copy_buffer = block;
    }
    return block;
}

void
__wrap_plat_block_free(void *block)
{
    if (block == copy_buffer) {
        copy_buffer = NULL;
    }
    __real_plat_block_free(block);
}

void *__real_plat_block_realloc(void *p, unsigned long n);
void *__wrap_plat_block_realloc(void *p, unsigned long n);

void *
__wrap_plat_block_realloc(void *p, unsigned long n)
{
    if (fail_block_growth && p != NULL) {
        return NULL;
    }
    return __real_plat_block_realloc(p, n);
}

static int g_short_names;
static int g_component_limit = 255, g_path_limit = 260;
int __real_plat_name_limits(const char *dir, int *component, int *path);
int __wrap_plat_name_limits(const char *dir, int *component, int *path);

int
__wrap_plat_name_limits(const char *dir, int *component, int *path)
{
    if (g_short_names && dir != NULL && dir[0] == 'C') {
        *component = 12;
        *path = 260;
        return 0;
    }
    __real_plat_name_limits(dir, component, path);
    *component = g_component_limit;
    *path = g_path_limit;
    return 1;
}

/* Route the LFN operation regressions through the real DOS translator
 * before resolving them inside the Linux sandbox. */
static int g_dos_paths;
int __real_plat_host_path(const char *path, char *out, int n);
int __wrap_plat_host_path(const char *path, char *out, int n);

int
__wrap_plat_host_path(const char *path, char *out, int n)
{
    char dospath[FS_PATH_N];
    int e;

    if (g_dos_paths) {
        e = plat_dos_path(path, dospath, sizeof(dospath));
        if (e != 0) {
            return e;
        }
        return __real_plat_host_path(dospath, out, n);
    }
    return __real_plat_host_path(path, out, n);
}

static int g_fail;

static int g_disc_calls;
static int g_begin_calls;
static int g_end_calls;
static int g_bad_order;
static int g_end_before_begin;
static int g_cancel_at;
static int g_cancel_after_begin;
static unsigned long g_files, g_dirs, g_begin_total;
static char g_title[16];
static char g_disc_path[FS_PATH_N];
static int g_disc_with_path;
static int g_saw_tree;
static int g_saw_tree_file;
static char g_upd_src[FS_PATH_N];
static char g_upd_dest[FS_PATH_N];
static int g_upd_both;
static int g_upd_src_only;
static int g_ow_calls;
static int g_ow_many;
static int g_ow_n;
static int g_ow_script[4];
static char g_ow_name[32];
static char g_ow_first[32];
static const char *g_io_dest;
static int g_io_p1;
static int g_io_p0;
static unsigned long g_io_n;
static int g_io_empty;
static int g_io_full;
static int g_byte_updates;
static int g_byte_mid;
static int g_byte_back;
static unsigned long g_byte_hi;
static unsigned long g_byte_last_done;
static unsigned long g_byte_last_total;
static unsigned long g_byte_expect;

static void
hook_reset(int cancel_at, int cancel_after_begin)
{
    g_disc_calls = 0;
    g_begin_calls = 0;
    g_end_calls = 0;
    g_bad_order = 0;
    g_end_before_begin = 0;
    g_cancel_at = cancel_at;
    g_cancel_after_begin = cancel_after_begin;
    g_files = 0;
    g_dirs = 0;
    g_begin_total = 0;
    g_title[0] = '\0';
    g_disc_path[0] = '\0';
    g_disc_with_path = 0;
    g_saw_tree = 0;
    g_saw_tree_file = 0;
    g_upd_src[0] = '\0';
    g_upd_dest[0] = '\0';
    g_upd_both = 0;
    g_upd_src_only = 0;
    g_byte_updates = 0;
    g_byte_mid = 0;
    g_byte_back = 0;
    g_byte_hi = 0;
    g_byte_last_done = 0;
    g_byte_last_total = 0;
    g_byte_expect = 0;
}

/* Simulate DOS ending a search without an error, in either pass. */
static int truncate_pass;
struct dirent *__real_readdir(DIR *dir);
struct dirent *__wrap_readdir(DIR *dir);

struct dirent *
__wrap_readdir(DIR *dir)
{
    struct dirent *entry;

    entry = __real_readdir(dir);
    if (truncate_pass == 1 + g_begin_calls && entry != NULL
        && entry->d_name[0] != '.') {
        truncate_pass = 0;
        errno = 0;
        return NULL;
    }
    return entry;
}

static int
hook_pump(void *ctx)
{
    (void)ctx;
    if (g_cancel_at > 0 && g_disc_calls >= g_cancel_at) {
        return 1;
    }
    if (g_cancel_after_begin && g_begin_calls > 0) {
        return 1;
    }
    return 0;
}

static void
remember_path(char *dst, const char *src)
{
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, FS_PATH_N - 1);
    dst[FS_PATH_N - 1] = '\0';
}

static void
hook_discover(void *ctx, const char *title, const char *path, unsigned long nfiles,
              unsigned long ndirs)
{
    (void)ctx;
    if (g_begin_calls > 0) {
        g_bad_order = 1;
    }
    if (g_disc_calls > 0 && (nfiles < g_files || ndirs < g_dirs)) {
        g_bad_order = 1;
    }
    if (g_disc_calls == 0) {
        if (nfiles != 0 || ndirs != 0) {
            g_bad_order = 1;
        }
        if (path != NULL && path[0] != '\0') {
            g_bad_order = 1;
        }
        if (title) {
            strncpy(g_title, title, sizeof(g_title) - 1);
            g_title[sizeof(g_title) - 1] = '\0';
        }
    }
    if (path != NULL && path[0] != '\0') {
        g_disc_with_path++;
        remember_path(g_disc_path, path);
        if (strcmp(path, "C:/TREE") == 0) {
            g_saw_tree = 1;
        }
        if (strcmp(path, "C:/TREE/A.TXT") == 0
            || strcmp(path, "C:/TREE/SUB/B.TXT") == 0) {
            g_saw_tree_file = 1;
        }
    }
    g_disc_calls++;
    g_files = nfiles;
    g_dirs = ndirs;
}

static void
hook_update(void *ctx, const char *src, const char *dest, unsigned long done,
            unsigned long total, unsigned long n_done, unsigned long n_total)
{
    (void)ctx;
    (void)n_done;
    (void)n_total;
    if (g_byte_updates > 0 && total == g_byte_last_total && done < g_byte_last_done) {
        g_byte_back = 1;
    }
    if (g_byte_expect > 0 && done > 0 && done < g_byte_expect) {
        g_byte_mid = 1;
    }
    if (done > g_byte_hi) {
        g_byte_hi = done;
    }
    g_byte_last_done = done;
    g_byte_last_total = total;
    g_byte_updates++;
    remember_path(g_upd_src, src);
    if (dest != NULL) {
        remember_path(g_upd_dest, dest);
        g_upd_both++;
    } else {
        g_upd_dest[0] = '\0';
        g_upd_src_only++;
    }
}

static void
hook_begin(void *ctx, const char *title, unsigned long total)
{
    (void)ctx;
    (void)title;
    g_begin_calls++;
    g_begin_total = total;
}

static void
hook_end(void *ctx)
{
    (void)ctx;
    if (g_begin_calls == 0) {
        g_end_before_begin = 1;
    }
    g_end_calls++;
}

static FsHooks
test_hooks(void)
{
    FsHooks h;
    memset(&h, 0, sizeof(h));
    h.pump = hook_pump;
    h.discover = hook_discover;
    h.begin = hook_begin;
    h.update = hook_update;
    h.end = hook_end;
    return h;
}

static void
ow_set(int a, int b, int n)
{
    g_ow_calls = 0;
    g_ow_many = -1;
    g_ow_n = n;
    g_ow_script[0] = a;
    g_ow_script[1] = b;
    g_ow_script[2] = FS_OW_CANCEL;
    g_ow_script[3] = FS_OW_CANCEL;
    g_ow_name[0] = '\0';
    g_ow_first[0] = '\0';
}

static int
hook_ow(void *ctx, const char *name, int many)
{
    int r;
    (void)ctx;
    g_ow_many = many;
    fs_basename(name, g_ow_name, (int)sizeof(g_ow_name));
    if (g_ow_calls == 0) {
        strncpy(g_ow_first, g_ow_name, sizeof(g_ow_first) - 1);
        g_ow_first[sizeof(g_ow_first) - 1] = '\0';
    }
    r = FS_OW_CANCEL;
    if (g_ow_calls < g_ow_n && g_ow_calls < 4) {
        r = g_ow_script[g_ow_calls];
    }
    g_ow_calls++;
    return r;
}

static FsHooks
ow_hooks(void)
{
    FsHooks h;
    h = test_hooks();
    h.overwrite = hook_ow;
    return h;
}

static const FolderEntry *
find_listed(const FolderEntry *ents, int n, const char *name)
{
    int i;

    for (i = 0; i < n; i++) {
        if (strcmp(ents[i].label, name) == 0) {
            return &ents[i];
        }
    }
    return NULL;
}

static const FolderRecord *
find_record(const FolderListing *listing, const char *name)
{
    int i;

    for (i = 0; i < listing->n; i++) {
        if (strcmp(listing->ents[i].label, name) == 0) {
            return &listing->ents[i];
        }
    }
    return NULL;
}

static void
make_dir(const char *logical)
{
    char host[PLAT_PATH_N];
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        g_fail = 1;
        fprintf(stderr, "FAIL: host_path %s\n", logical);
        return;
    }
    if (mkdir(host, 0755) != 0 && errno != EEXIST) {
        g_fail = 1;
        fprintf(stderr, "FAIL: mkdir %s\n", logical);
    }
}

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

static void
expect_fmt(const char *want, const char *got, const char *label)
{
    char msg[80];
    sprintf(msg, "%s is %s", label, got);
    expect(strcmp(got, want) == 0, msg);
}

static void
test_fat_mtime(void)
{
    expect(fs_fat_mtime(0, 0) == 0, "blank FAT date stays unknown");
    expect(fs_fat_mtime(33, 0) == 315532800ul, "1980-01-01");
    expect(fs_fat_mtime(33, 1) == 315532802ul, "1980-01-01 00:00:02");
    expect(fs_fat_mtime(93, 0) == 320630400ul, "1980-02-29");
    expect(fs_fat_mtime(605, 0) == 0, "1981-02-29 is not a day");
    expect(fs_fat_mtime(10333, 0) == 951782400ul, "2000-02-29");
    expect(fs_fat_mtime(61533, 0) == 0, "2100-02-29 is not a day");
    expect(fs_fat_mtime(159, 0) == 0, "1980-04-31 is not a day");
    expect(fs_fat_mtime(1, 0) == 0, "month 0 is not a date");
    expect(fs_fat_mtime(33, 63488u) == 0, "hour 31 is not a time");
    expect(fs_fat_mtime(22062, 31936u) == 1673710680ul, "2023-01-14 15:38");
    expect(fs_fat_mtime(10143, 49021u) == 946684798ul, "1999-12-31 23:59:58");
}

static void
test_fit_path(void)
{
    char buf[64];

    fs_fit_path(buf, (int)sizeof(buf), "C:/A.TXT", 40);
    expect(strcmp(buf, "C:/A.TXT") == 0, "short path unchanged");
    fs_fit_path(buf, (int)sizeof(buf), "C:/A.TXT", 8);
    expect(strcmp(buf, "C:/A.TXT") == 0, "path that fits exactly stays");
    fs_fit_path(buf, (int)sizeof(buf), "C:/FOLDER/SUB/FILE.TXT", 16);
    expect(strcmp(buf, "C:/FO...FILE.TXT") == 0, "ellipsis keeps the file name");
    fs_fit_path(buf, (int)sizeof(buf), "C:/FOLDER/SUB/FILE.TXT", 12);
    expect(strcmp(buf, "C...FILE.TXT") == 0, "ellipsis keeps the location start");
    fs_fit_path(buf, (int)sizeof(buf), "C:/A.TXT", 7);
    expect(strcmp(buf, "C...TXT") == 0, "tiny width still keeps both ends");
    fs_fit_path(buf, (int)sizeof(buf), "ABCDEFGHIJKLMNOP", 10);
    expect(strcmp(buf, "AB...LMNOP") == 0, "middle ellipsis without a slash");
    fs_fit_path(buf, (int)sizeof(buf), "C:\\FOLDER\\SUB\\FILE.TXT", 16);
    expect(strcmp(buf, "C:\\FO...FILE.TXT") == 0, "backslash path ellipsis");
}

static void
test_format_size(void)
{
    char buf[32];
    unsigned long b;

    fs_format_memory(0, FINDER_FALSE, buf, sizeof(buf));
    expect_fmt("0 B", buf, "empty memory");
    fs_format_memory(1023, FINDER_FALSE, buf, sizeof(buf));
    expect_fmt("1023 B", buf, "whole bytes of memory");
    fs_format_memory(2000, FINDER_FALSE, buf, sizeof(buf));
    expect_fmt("1.95 KB", buf, "memory truncates hundredths");
    fs_format_memory(1024, FINDER_TRUE, buf, sizeof(buf));
    expect_fmt("1.00 MB", buf, "memory supplied in kilobytes");
    fs_format_memory(4294967295ul, FINDER_TRUE, buf, sizeof(buf));
    expect_fmt("3.99 TB", buf, "large memory total avoids byte overflow");

    fs_format_list_size(FS_ATTR_DIR, 1024, buf, (int)sizeof(buf));
    expect_fmt("-", buf, "folder list size");
    fs_format_list_size(0, 1024, buf, (int)sizeof(buf));
    expect_fmt("1.00KB", buf, "file list size");
    expect_fmt("Folder", fs_kind_label("CLIP.MOV", FS_ATTR_DIR),
               "folder with movie suffix");
    expect_fmt("AVI movie", fs_kind_label("clip.avi", 0), "movie kind");
    expect_fmt("Document", fs_kind_label("CLIP.XYZ", 0), "unknown kind");
    fs_format_size(0, buf, (int)sizeof(buf));
    expect_fmt("0B", buf, "0 bytes");
    fs_format_size(1023, buf, (int)sizeof(buf));
    expect_fmt("1023B", buf, "1023 bytes");
    fs_format_size(1024, buf, (int)sizeof(buf));
    expect_fmt("1.00KB", buf, "1.00KB");
    fs_format_size(1536, buf, (int)sizeof(buf));
    expect_fmt("1.50KB", buf, "1.50KB");
    fs_format_size(2000, buf, (int)sizeof(buf));
    expect_fmt("1.95KB", buf, "1.95KB truncates");
    fs_format_size(1024ul * 1024ul - 1ul, buf, (int)sizeof(buf));
    expect_fmt("1023.99KB", buf, "just under 1MB");
    fs_format_size(1024ul * 1024ul, buf, (int)sizeof(buf));
    expect_fmt("1.00MB", buf, "1.00MB");
    fs_format_size(1536ul * 1024ul, buf, (int)sizeof(buf));
    expect_fmt("1.50MB", buf, "1.50MB");
    fs_format_size(1024ul * 1024ul * 1024ul - 1ul, buf, (int)sizeof(buf));
    expect_fmt("1023.99MB", buf, "just under 1GB");
    fs_format_size(1024ul * 1024ul * 1024ul, buf, (int)sizeof(buf));
    expect_fmt("1.00GB", buf, "1.00GB");
    b = 1024ul * 1024ul * 1024ul;
    b *= 1024ul;
    if (b != 0) {
        fs_format_size(b - 1ul, buf, (int)sizeof(buf));
        expect_fmt("1023.99GB", buf, "just under 1TB");
        fs_format_size(b, buf, (int)sizeof(buf));
        expect_fmt("1.00TB", buf, "1.00TB");
        fs_format_size(b + b, buf, (int)sizeof(buf));
        expect_fmt("2.00TB", buf, "2.00TB");
    }
    fs_format_size(4294967295ul, buf, (int)sizeof(buf));
    expect_fmt("3.99GB", buf, "4GB-1 is 3.99GB");

    expect(plat_k_from_clusters(512, 2880) == 1440ul, "1.44MB floppy is 1440KB");
    expect(plat_k_from_clusters(512, 1440) == 720ul, "720KB floppy is 720KB");
    expect(plat_k_from_clusters(1024, 1440) == 1440ul, "1024-byte clusters");
    expect(plat_k_from_clusters(2048, 100) == 200ul, "2048-byte sectors");
    expect(plat_k_from_clusters(4096, 100) == 400ul, "4096-byte clusters");
    expect(plat_k_from_clusters(512, 1) == 0ul, "one 512-byte cluster is under 1KB");
    expect(plat_k_from_clusters(512, 0) == 0ul, "no clusters");
    expect(plat_k_from_clusters(0, 10) == 0ul, "no cluster size");

    fs_format_k(0, buf, (int)sizeof(buf));
    expect_fmt("0.00KB", buf, "0.00KB");
    fs_format_k(1023, buf, (int)sizeof(buf));
    expect_fmt("1023.00KB", buf, "1023.00KB");
    fs_format_k(1024, buf, (int)sizeof(buf));
    expect_fmt("1.00MB", buf, "1024KB is 1.00MB");
    fs_format_k(999999ul, buf, (int)sizeof(buf));
    expect_fmt("976.56MB", buf, "999999KB is 976.56MB");
    fs_format_k(1000000ul, buf, (int)sizeof(buf));
    expect_fmt("976.56MB", buf, "1000000KB is 976.56MB");
    fs_format_k(1024ul * 1024ul, buf, (int)sizeof(buf));
    expect_fmt("1.00GB", buf, "1.00GB of kilobytes");
    fs_format_k(1024ul * 1024ul * 1024ul, buf, (int)sizeof(buf));
    expect_fmt("1.00TB", buf, "1.00TB of kilobytes");

    fs_format_size(2048, buf, 1);
    expect_fmt("", buf, "short buffer stays empty");
    fs_format_size(2048, buf, 7);
    expect_fmt("2.00KB", buf, "2.00KB fits in 7");
    fs_format_size(5ul * 1024ul * 1024ul, buf, 7);
    expect_fmt("5.00MB", buf, "5.00MB fits in 7");
}

static void
write_file(const char *logical, const char *text)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        g_fail = 1;
        fprintf(stderr, "FAIL: host_path %s\n", logical);
        return;
    }
    fp = fopen(host, "wb");
    if (fp == NULL) {
        g_fail = 1;
        return;
    }
    fputs(text, fp);
    fclose(fp);
}

static int
file_is(const char *logical, const char *text)
{
    char host[PLAT_PATH_N];
    char buf[64];
    FILE *fp;
    size_t n, want;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    want = strlen(text);
    n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    if (n != want) {
        return 0;
    }
    buf[n] = '\0';
    return strcmp(buf, text) == 0;
}

static void
remove_file(const char *logical)
{
    char host[PLAT_PATH_N];
    if (plat_host_path(logical, host, (int)sizeof(host)) == 0) {
        unlink(host);
    }
}

static void
test_incomplete_copy(void)
{
    FsHooks hooks;
    char *sources[] = {"C:/SCAN/NOTE.TXT", "C:/SCAN/SUB"};
    int pass, err;

    make_dir("C:/SCAN");
    make_dir("C:/SCAN/SUB");
    make_dir("C:/FIRST");
    make_dir("C:/SECOND");
    write_file("C:/SCAN/NOTE.TXT", "note");
    write_file("C:/SCAN/SUB/ZERO.TXT", "");
    for (pass = 1; pass <= 2; pass++) {
        hook_reset(0, 0);
        hooks = test_hooks();
        truncate_pass = pass;
        err = fs_copy(sources, 2, pass == 1 ? "C:/FIRST" : "C:/SECOND", 0, &hooks);
        expect(!truncate_pass && err == FS_ERR_INCOMPLETE && g_end_calls == 1,
               pass == 1 ? "truncated prescan cannot report success"
                         : "truncated transfer cannot report success");
        truncate_pass = 0;
    }
    expect(file_is("C:/SCAN/SUB/ZERO.TXT", "") && file_is("C:/SECOND/NOTE.TXT", "note")
               && !fs_exists("C:/SECOND/SUB/ZERO.TXT"),
           "missing empty file detected even when byte totals match");
}

static void
test_overwrite(void)
{
    FsHooks h;
    char *one[1];
    char *two[2];
    char *three[3];
    int e;

    make_dir("C:/OWSRC");
    make_dir("C:/OWDST");
    write_file("C:/OWSRC/A.TXT", "new-a");
    write_file("C:/OWSRC/B.TXT", "new-b");
    write_file("C:/OWSRC/D.TXT", "new-d");
    write_file("C:/OWDST/A.TXT", "old-a");
    write_file("C:/OWDST/B.TXT", "old-b");

    one[0] = "C:/OWSRC/A.TXT";
    hook_reset(0, 0);
    ow_set(FS_OW_CANCEL, 0, 1);
    h = ow_hooks();
    e = fs_copy(one, 1, "C:/OWDST", 0, &h);
    expect(e == FS_ERR_CANCEL && g_ow_calls == 1 && g_ow_many == 0
               && strcmp(g_ow_name, "A.TXT") == 0,
           "single file cancel asks once");
    expect(file_is("C:/OWDST/A.TXT", "old-a") && fs_exists("C:/OWSRC/A.TXT"),
           "single file cancel leaves both");

    hook_reset(0, 0);
    ow_set(FS_OW_REPLACE, 0, 1);
    h = ow_hooks();
    e = fs_copy(one, 1, "C:/OWDST", 0, &h);
    expect(e == 0 && g_ow_calls == 1 && g_ow_many == 0, "single file replace");
    expect(file_is("C:/OWDST/A.TXT", "new-a") && fs_exists("C:/OWSRC/A.TXT"),
           "single file replace keeps source");

    write_file("C:/OWDST/A.TXT", "old-a");
    three[0] = "C:/OWSRC/A.TXT";
    three[1] = "C:/OWSRC/D.TXT";
    hook_reset(0, 0);
    ow_set(FS_OW_CANCEL, 0, 1);
    h = ow_hooks();
    e = fs_copy(three, 2, "C:/OWDST", 0, &h);
    expect(e == FS_ERR_CANCEL && g_ow_calls == 1 && g_ow_many == 1,
           "cancel aborts a multi-file copy");
    expect(file_is("C:/OWDST/A.TXT", "old-a") && !fs_exists("C:/OWDST/D.TXT"),
           "cancel copies nothing after the conflict");

    two[0] = "C:/OWSRC/A.TXT";
    two[1] = "C:/OWSRC/B.TXT";
    hook_reset(0, 0);
    ow_set(FS_OW_REPLACE, FS_OW_REPLACE, 2);
    h = ow_hooks();
    e = fs_copy(two, 2, "C:/OWDST", 0, &h);
    expect(e == 0 && g_ow_calls == 2 && g_ow_many == 1, "ok asks for each name");
    expect(file_is("C:/OWDST/A.TXT", "new-a") && file_is("C:/OWDST/B.TXT", "new-b"),
           "each ok replaces that name");

    write_file("C:/OWDST/A.TXT", "old-a");
    write_file("C:/OWDST/B.TXT", "old-b");
    hook_reset(0, 0);
    ow_set(FS_OW_YES_ALL, 0, 1);
    h = ow_hooks();
    e = fs_copy(two, 2, "C:/OWDST", 0, &h);
    expect(e == 0 && g_ow_calls == 1 && g_ow_many == 1
               && strcmp(g_ow_first, "A.TXT") == 0,
           "yes to all asks once");
    expect(file_is("C:/OWDST/A.TXT", "new-a") && file_is("C:/OWDST/B.TXT", "new-b"),
           "yes to all replaces later names");

    write_file("C:/OWDST/A.TXT", "old-a");
    write_file("C:/OWDST/B.TXT", "old-b");
    remove_file("C:/OWDST/D.TXT");
    three[0] = "C:/OWSRC/A.TXT";
    three[1] = "C:/OWSRC/B.TXT";
    three[2] = "C:/OWSRC/D.TXT";
    hook_reset(0, 0);
    ow_set(FS_OW_NO_ALL, 0, 1);
    h = ow_hooks();
    e = fs_copy(three, 3, "C:/OWDST", 0, &h);
    expect(e == 0 && g_ow_calls == 1 && g_ow_many == 1, "no to all asks once");
    expect(file_is("C:/OWDST/A.TXT", "old-a") && file_is("C:/OWDST/B.TXT", "old-b"),
           "no to all leaves conflicting names");
    expect(file_is("C:/OWDST/D.TXT", "new-d") && fs_exists("C:/OWSRC/A.TXT")
               && fs_exists("C:/OWSRC/B.TXT"),
           "no to all still copies new names");

    write_file("C:/OWDST/A.TXT", "old-a");
    hook_reset(0, 0);
    ow_set(FS_OW_YES_ALL, 0, 1);
    h = test_hooks();
    e = fs_copy(one, 1, "C:/OWDST", 0, &h);
    expect(e == 0 && g_ow_calls == 0 && file_is("C:/OWDST/A.TXT", "new-a"),
           "missing overwrite hook still replaces");

    make_dir("C:/OWSRC/TREE");
    make_dir("C:/OWDST/TREE");
    write_file("C:/OWSRC/TREE/A.TXT", "new-ta");
    write_file("C:/OWSRC/TREE/B.TXT", "new-tb");
    write_file("C:/OWSRC/TREE/N.TXT", "new-n");
    write_file("C:/OWDST/TREE/A.TXT", "old-ta");
    write_file("C:/OWDST/TREE/B.TXT", "old-tb");
    one[0] = "C:/OWSRC/TREE";
    hook_reset(0, 0);
    ow_set(FS_OW_YES_ALL, 0, 1);
    h = ow_hooks();
    e = fs_copy(one, 1, "C:/OWDST", 0, &h);
    expect(e == 0 && g_ow_calls == 1 && g_ow_many == 1, "directory yes to all");
    expect(file_is("C:/OWDST/TREE/A.TXT", "new-ta")
               && file_is("C:/OWDST/TREE/B.TXT", "new-tb")
               && file_is("C:/OWDST/TREE/N.TXT", "new-n"),
           "directory yes to all replaces and copies");
    expect(fs_exists("C:/OWSRC/TREE/A.TXT"), "directory copy keeps the source");

    write_file("C:/OWDST/TREE/A.TXT", "old-ta");
    write_file("C:/OWDST/TREE/B.TXT", "old-tb");
    remove_file("C:/OWDST/TREE/N.TXT");
    hook_reset(0, 0);
    ow_set(FS_OW_NO_ALL, 0, 1);
    h = ow_hooks();
    e = fs_copy(one, 1, "C:/OWDST", 0, &h);
    expect(e == 0 && g_ow_calls == 1 && g_ow_many == 1, "directory no to all");
    expect(file_is("C:/OWDST/TREE/A.TXT", "old-ta")
               && file_is("C:/OWDST/TREE/B.TXT", "old-tb")
               && file_is("C:/OWDST/TREE/N.TXT", "new-n"),
           "directory no to all skips conflicts and copies new files");
    expect(fs_exists("C:/OWSRC/TREE/A.TXT") && fs_exists("C:/OWSRC/TREE/N.TXT"),
           "directory no to all keeps sources");

    make_dir("C:/OWMSRC");
    make_dir("C:/OWMOVE");
    write_file("C:/OWMSRC/S.TXT", "new-s");
    write_file("C:/OWMOVE/S.TXT", "old-s");
    one[0] = "C:/OWMSRC/S.TXT";
    hook_reset(0, 0);
    ow_set(FS_OW_REPLACE, 0, 1);
    h = ow_hooks();
    e = fs_copy(one, 1, "C:/OWMOVE", 1, &h);
    expect(e == 0 && g_ow_calls == 1 && g_ow_many == 0, "single file move replace");
    expect(file_is("C:/OWMOVE/S.TXT", "new-s") && !fs_exists("C:/OWMSRC/S.TXT"),
           "single file move removes the source");

    write_file("C:/OWMSRC/A.TXT", "new-a");
    write_file("C:/OWMSRC/B.TXT", "new-b");
    write_file("C:/OWMOVE/A.TXT", "old-a");
    write_file("C:/OWMOVE/B.TXT", "old-b");
    two[0] = "C:/OWMSRC/A.TXT";
    two[1] = "C:/OWMSRC/B.TXT";
    hook_reset(0, 0);
    ow_set(FS_OW_CANCEL, 0, 1);
    h = ow_hooks();
    e = fs_copy(two, 2, "C:/OWMOVE", 1, &h);
    expect(e == FS_ERR_CANCEL && g_ow_many == 1, "multi move cancel");
    expect(file_is("C:/OWMOVE/A.TXT", "old-a") && fs_exists("C:/OWMSRC/A.TXT")
               && fs_exists("C:/OWMSRC/B.TXT") && file_is("C:/OWMOVE/B.TXT", "old-b"),
           "multi move cancel keeps every file");

    hook_reset(0, 0);
    ow_set(FS_OW_NO_ALL, 0, 1);
    h = ow_hooks();
    e = fs_copy(two, 2, "C:/OWMOVE", 1, &h);
    expect(e == 0 && g_ow_calls == 1 && g_ow_many == 1, "multi move no to all");
    expect(file_is("C:/OWMOVE/A.TXT", "old-a") && file_is("C:/OWMOVE/B.TXT", "old-b")
               && fs_exists("C:/OWMSRC/A.TXT") && fs_exists("C:/OWMSRC/B.TXT"),
           "multi move no to all leaves sources and dests");

    hook_reset(0, 0);
    ow_set(FS_OW_YES_ALL, 0, 1);
    h = ow_hooks();
    e = fs_copy(two, 2, "C:/OWMOVE", 1, &h);
    expect(e == 0 && g_ow_calls == 1, "multi move yes to all");
    expect(file_is("C:/OWMOVE/A.TXT", "new-a") && file_is("C:/OWMOVE/B.TXT", "new-b")
               && !fs_exists("C:/OWMSRC/A.TXT") && !fs_exists("C:/OWMSRC/B.TXT"),
           "multi move yes to all replaces and removes sources");

    make_dir("C:/OWMSRC/SUB");
    make_dir("C:/OWMDST");
    make_dir("C:/OWMDST/SUB");
    write_file("C:/OWMSRC/SUB/A.TXT", "new-ta");
    write_file("C:/OWMSRC/SUB/B.TXT", "new-tb");
    write_file("C:/OWMSRC/SUB/N.TXT", "new-n");
    write_file("C:/OWMDST/SUB/A.TXT", "old-ta");
    write_file("C:/OWMDST/SUB/B.TXT", "old-tb");
    one[0] = "C:/OWMSRC/SUB";
    hook_reset(0, 0);
    ow_set(FS_OW_NO_ALL, 0, 1);
    h = ow_hooks();
    e = fs_copy(one, 1, "C:/OWMDST", 1, &h);
    expect(e == 0 && g_ow_calls == 1 && g_ow_many == 1
               && strcmp(g_ow_first, "SUB") == 0,
           "move folder no to all asks once");
    expect(file_is("C:/OWMDST/SUB/A.TXT", "old-ta") && !fs_exists("C:/OWMDST/SUB/N.TXT")
               && fs_exists("C:/OWMSRC/SUB/A.TXT") && fs_exists("C:/OWMSRC/SUB/N.TXT"),
           "move folder no to all skips the whole folder");

    hook_reset(0, 0);
    ow_set(FS_OW_YES_ALL, 0, 1);
    h = ow_hooks();
    e = fs_copy(one, 1, "C:/OWMDST", 1, &h);
    expect(e == 0 && g_ow_calls == 1 && strcmp(g_ow_first, "SUB") == 0,
           "move folder yes to all asks once");
    expect(file_is("C:/OWMDST/SUB/A.TXT", "new-ta")
               && file_is("C:/OWMDST/SUB/B.TXT", "new-tb")
               && file_is("C:/OWMDST/SUB/N.TXT", "new-n")
               && !fs_exists("C:/OWMSRC/SUB"),
           "move folder yes to all merges and removes the source");

    make_dir("C:/OWMSRC/NEST");
    make_dir("C:/OWMDST/NEST");
    write_file("C:/OWMSRC/NEST/A.TXT", "new-ta");
    write_file("C:/OWMSRC/NEST/B.TXT", "new-tb");
    write_file("C:/OWMSRC/NEST/N.TXT", "new-n");
    write_file("C:/OWMDST/NEST/A.TXT", "old-ta");
    write_file("C:/OWMDST/NEST/B.TXT", "old-tb");
    one[0] = "C:/OWMSRC/NEST";
    hook_reset(0, 0);
    ow_set(FS_OW_REPLACE, FS_OW_NO_ALL, 2);
    h = ow_hooks();
    e = fs_copy(one, 1, "C:/OWMDST", 1, &h);
    expect(e == 0 && g_ow_calls == 2 && g_ow_many == 1
               && strcmp(g_ow_first, "NEST") == 0,
           "ok on a folder then no to all on files");
    expect(file_is("C:/OWMDST/NEST/A.TXT", "old-ta")
               && file_is("C:/OWMDST/NEST/B.TXT", "old-tb")
               && file_is("C:/OWMDST/NEST/N.TXT", "new-n"),
           "folder merge no to all skips conflicts and moves new files");
    expect(fs_exists("C:/OWMSRC/NEST/A.TXT") && fs_exists("C:/OWMSRC/NEST/B.TXT")
               && !fs_exists("C:/OWMSRC/NEST/N.TXT"),
           "skipped move files stay in the source");
}

static void
test_attrs(void)
{
    char host[PLAT_PATH_N];
    struct stat st;
    int attrs, e;
    int extra;

    extra = PLAT_ATTR_HIDDEN | PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH;
    write_file("C:/ATTR.TXT", "attr");
    expect(plat_host_path("C:/ATTR.TXT", host, (int)sizeof(host)) == 0,
           "attr host path");
    e = plat_get_attrs(host, &attrs);
    expect(e == 0 && (attrs & PLAT_ATTR_RDONLY) == 0, "new file is writable");

    e = plat_set_attrs(host, extra);
    expect(e == 0, "set hidden, system, and archive");
    attrs = 0;
    e = plat_get_attrs(host, &attrs);
    expect(e == 0 && attrs == extra, "read hidden, system, and archive");
    expect(access(host, W_OK) == 0, "those bits leave the file writable");

    e = plat_set_attrs(host, PLAT_ATTR_RDONLY | PLAT_ATTR_ARCH);
    expect(e == 0, "set read only and archive");
    attrs = 0;
    e = plat_get_attrs(host, &attrs);
    expect(e == 0 && attrs == (PLAT_ATTR_RDONLY | PLAT_ATTR_ARCH),
           "read only kept, hidden and system cleared");
    expect(stat(host, &st) == 0 && (st.st_mode & S_IWUSR) == 0,
           "read only clears the user write bit");

    e = plat_set_attrs(host, PLAT_ATTR_RDONLY | PLAT_ATTR_HIDDEN);
    expect(e == 0, "set hidden while read only");
    attrs = 0;
    e = plat_get_attrs(host, &attrs);
    expect(e == 0 && attrs == (PLAT_ATTR_RDONLY | PLAT_ATTR_HIDDEN),
           "read only and hidden together");

    e = plat_set_readonly(host, 0);
    expect(e == 0, "clear read only");
    attrs = 0;
    e = plat_get_attrs(host, &attrs);
    expect(e == 0 && attrs == PLAT_ATTR_HIDDEN, "clearing read only keeps hidden");
    expect(access(host, W_OK) == 0, "file is writable again");

    e = plat_readonly(host);
    expect(e == 0, "plat_readonly follows the cleared bit");
    e = plat_set_readonly(host, 1);
    expect(e == 0 && plat_readonly(host) == 1, "plat_readonly sets the bit");
    attrs = 0;
    e = plat_get_attrs(host, &attrs);
    expect(e == 0 && attrs == (PLAT_ATTR_RDONLY | PLAT_ATTR_HIDDEN),
           "plat_set_readonly keeps hidden");
    plat_set_readonly(host, 0);

    make_dir("C:/ATTRDIR");
    expect(plat_host_path("C:/ATTRDIR", host, (int)sizeof(host)) == 0,
           "attr dir host path");
    e = plat_set_attrs(host, PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH);
    expect(e == 0, "directory system and archive");
    attrs = 0;
    e = plat_get_attrs(host, &attrs);
    expect(e == 0
               && (attrs & (PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH))
                      == (PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH)
               && (attrs & PLAT_ATTR_RDONLY) == 0,
           "directory attributes round trip");
    expect(stat(host, &st) == 0 && S_ISDIR(st.st_mode), "directory stays a directory");
    plat_set_attrs(host, 0);

    make_dir("C:/LOCKS");
    make_dir("C:/LOCKS/RODIR");
    make_dir("C:/LOCKS/RWDIR");
    write_file("C:/LOCKS/RO.TXT", "x");
    expect(plat_host_path("C:/LOCKS/RODIR", host, (int)sizeof(host)) == 0
               && plat_set_readonly(host, 1) == 0,
           "lock the folder");
    expect(plat_host_path("C:/LOCKS/RO.TXT", host, (int)sizeof(host)) == 0
               && plat_set_readonly(host, 1) == 0,
           "lock the file");
    {
        FolderEntry ents[8];
        const FolderEntry *ro, *rw, *file;
        int nlist;

        expect(fs_list_dir("C:/LOCKS", ents, 8, &nlist) == 0 && nlist == 3,
               "list locked names");
        ro = find_listed(ents, nlist, "RODIR");
        rw = find_listed(ents, nlist, "RWDIR");
        file = find_listed(ents, nlist, "RO.TXT");
        expect(ro != NULL && (ro->attr & FS_ATTR_DIR) != 0
                   && (ro->attr & FS_ATTR_RDONLY) != 0,
               "read-only folder keeps the bit");
        expect(rw != NULL && (rw->attr & FS_ATTR_DIR) != 0
                   && (rw->attr & FS_ATTR_RDONLY) == 0,
               "writable folder has no read-only bit");
        expect(file != NULL && (file->attr & FS_ATTR_DIR) == 0
                   && (file->attr & FS_ATTR_RDONLY) != 0,
               "read-only file keeps the bit");
    }
}

static long
file_size(const char *logical)
{
    char host[PLAT_PATH_N];
    struct stat st;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    if (stat(host, &st) != 0) {
        return -1;
    }
    return (long)st.st_size;
}

static void
hook_blocking(void *ctx, int phase, unsigned long nbytes)
{
    long sz;

    (void)ctx;
    g_io_n = nbytes;
    sz = file_size(g_io_dest);
    if (phase) {
        g_io_p1++;
        g_io_empty = (sz == 0);
    } else {
        g_io_p0++;
        g_io_full = (sz >= 0 && (unsigned long)sz == nbytes);
    }
}

static void
io_reset(void)
{
    g_io_p1 = 0;
    g_io_p0 = 0;
    g_io_n = 0;
    g_io_empty = 0;
    g_io_full = 0;
}

static FsHooks
io_hooks(void)
{
    FsHooks h;

    h = test_hooks();
    h.blocking = hook_blocking;
    return h;
}

static void
write_n(const char *logical, int n)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    int i;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        g_fail = 1;
        return;
    }
    fp = fopen(host, "wb");
    if (fp == NULL) {
        g_fail = 1;
        return;
    }
    for (i = 0; i < n; i++) {
        if (fputc('A' + (i % 26), fp) == EOF) {
            g_fail = 1;
            break;
        }
    }
    fclose(fp);
}

static void
test_io_notify(void)
{
    FsHooks h;
    char *srcs[1];
    int e;

    make_dir("C:/IOSRC");
    make_dir("C:/IODST");
    write_file("C:/IOSRC/S.TXT", "hi");
    io_reset();
    g_io_dest = "C:/IODST/S.TXT";
    h = io_hooks();
    srcs[0] = "C:/IOSRC/S.TXT";
    e = fs_copy(srcs, 1, "C:/IODST", 0, &h);
    expect(e == 0 && g_io_p1 == 1 && g_io_p0 == 1 && g_io_n == 2 && g_io_empty
               && g_io_full,
           "short copy reports its size before writing");

    write_n("C:/IOSRC/BIG.DAT", 9000);
    io_reset();
    g_io_dest = "C:/IODST/BIG.DAT";
    h = io_hooks();
    srcs[0] = "C:/IOSRC/BIG.DAT";
    e = fs_copy(srcs, 1, "C:/IODST", 0, &h);
    expect(e == 0 && g_io_p1 == 1 && g_io_p0 == 1 && g_io_n == 9000ul && g_io_empty
               && g_io_full,
           "long copy reports its size before writing");
}

static int
cancel_after_copy_alloc(void *ctx)
{
    (void)ctx;
    return copy_buffer != NULL;
}

static void
test_copy_buffer(void)
{
    char *srcs[2] = {"C:/BUFSRC/A.TXT", "C:/BUFSRC/B.DAT"};
    FsHooks hooks = {0};
    int err;

    make_dir("C:/BUFSRC");
    make_dir("C:/BUFDST");
    write_file(srcs[0], "hi");
    write_n(srcs[1], 32769);
    write_file("C:/BUFDST/A.TXT", "keep");
    fail_arena_bytes = 32768;
    err = fs_copy(srcs, 2, "C:/BUFDST", 0, NULL);
    fail_arena_bytes = 0;
    expect(err == ENOMEM && file_size("C:/BUFDST/A.TXT") == 4,
           "copy buffer allocation failure preserves the destination");

    track_copy_buffer = 1;
    err = fs_copy(srcs, 2, "C:/BUFDST", 0, NULL);
    expect(err == 0 && copy_allocations == 1 && copy_buffer == NULL
               && file_size("C:/BUFDST/B.DAT") == 32769,
           "a multi-file copy allocates one buffer and releases it");

    hooks.pump = cancel_after_copy_alloc;
    err = fs_copy(srcs, 2, "C:/BUFDST", 0, &hooks);
    expect(err == FS_ERR_CANCEL && copy_allocations == 2 && copy_buffer == NULL
               && !fs_exists("C:/BUFDST/A.TXT") && fs_exists(srcs[0]),
           "cancelling a transfer releases its buffer and removes the partial file");

    err = fs_copy(srcs, 1, "C:/BUFDST", 1, NULL);
    expect(err == 0 && copy_allocations == 2 && fs_exists("C:/BUFDST/A.TXT"),
           "a same-volume move uses no copy buffer");
    track_copy_buffer = 0;
}

static void
write_side(const char *name, const char *text)
{
    char path[64];
    FILE *fp;

    sprintf(path, "dosroot/%s", name);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        g_fail = 1;
        fprintf(stderr, "FAIL: write %s\n", path);
        return;
    }
    if (text != NULL) {
        fputs(text, fp);
    }
    fclose(fp);
}

static int
cd_has(const char *letters, int n, int letter)
{
    int i;

    for (i = 0; i < n; i++) {
        if (letters[i] == letter) {
            return 1;
        }
    }
    return 0;
}

static void
test_cd_audio(void)
{
    FolderEntry ents[8];
    FsCdTrack audio[4];
    FolderModel *model;
    const FolderEntry *ent;
    char letters[8];
    char label[32];
    char line[256];
    char loghost[PLAT_PATH_N];
    FILE *log;
    unsigned long bytes, frame;
    int n, na, nd, e, saw_e, saw_c, saw_pos, saw_store;
    int playing, paused;

    make_dir("E:/");
    make_dir("F:/");
    make_dir("G:/");
    make_dir("G:/SUB");
    make_dir("H:/");
    write_side("E.CD", "");
    write_side("E.VOL", "AUDIO\n");
    write_side("E.CDA", "# comment\n"
                        "\n"
                        "01 02:00:00\n"
                        "01 01:00:00\n"
                        "02 05:00:00\n"
                        "03 00:00:80\n"
                        "lead 08:00:00\n");
    write_side("F.CD", "");
    write_side("F.CDA", "01 00:00:00\nlead 00:03:00\n");
    write_side("G.CD", "");
    write_side("G.CDA", "01 00:02:00\n"
                        "02 data 00:05:00\n"
                        "lead 00:08:00\n");
    write_file("G:/NOTE.TXT", "disc");
    write_file("G:/Track 01", "not a track");
    write_file("G:/SUB/INSIDE.TXT", "in");
    write_side("H.CD", "");
    write_file("H:/README.TXT", "data");
    write_side("Z.CD", "");
    write_side("Z.CDA", "01 00:02:00\n02 00:05:00\nlead 00:08:00\n");
    write_side("Y.CD", "");
    write_side("Y.CDA", "01 00:02:00\n"
                        "02 data 00:05:00\n"
                        "lead 00:08:00\n");
    expect(fs_refresh_volumes() >= 1, "volumes after audio CDs");
    expect(!fs_cd_cached_audio('E'), "audio cache starts empty");
    fs_cd_drive_label('E', label, (int)sizeof(label));
    expect(strcmp(label, "E:") == 0, "known label stays hidden until media is read");

    plat_log_open("FS-CD.LOG");
    n = 0;
    e = fs_list_dir("C:/", ents, 8, &n);
    expect(e == 0 || e == FS_ERR_TOOMANY, "hard disk list");
    bytes = 13500ul * 2352ul;
    n = 0;
    expect(fs_list_dir("E:/", ents, 8, &n) == 0 && n == 2, "audio CD lists two tracks");
    ent = find_listed(ents, n, "Track 01");
    expect(ent != NULL && ent->mtime == 0 && (ent->attr & FS_ATTR_TRACK) != 0
               && (ent->attr & FS_ATTR_RDONLY) != 0 && ent->size == bytes
               && fs_kind(ent) == 5,
           "Track 01 is a sound row with Red Book size");
    ent = find_listed(ents, n, "Track 02");
    expect(ent != NULL && ent->size == bytes && strcmp(ents[0].label, "Track 01") == 0
               && strcmp(ents[1].label, "Track 02") == 0,
           "Track 02 follows Track 01");
    expect(find_listed(ents, n, "Track 03") == NULL,
           "bad frame and duplicate are ignored");
    na = 0;
    expect(fs_cd_audio('E', audio, 4, &na) == 0 && na == 2 && audio[0].number == 1
               && audio[0].start_frame == 9000ul && audio[0].frames == 13500ul
               && audio[0].bytes == bytes && audio[1].number == 2
               && audio[1].start_frame == 22500ul && audio[1].frames == 13500ul,
           "track length is the next start minus this start");
    {
        int tletter, tnumber;
        char clock[16];
        expect(fs_cd_track_path("E:/Track 01", &tletter, &tnumber) && tletter == 'E'
                   && tnumber == 1,
               "track path keeps the letter and number");
        expect(fs_cd_track_path("e:/track 2", &tletter, &tnumber) && tletter == 'E'
                   && tnumber == 2,
               "track path accepts a short number");
        expect(!fs_cd_track_path("E:/NOTE.TXT", &tletter, &tnumber),
               "a file is not a track path");
        expect(!fs_cd_track_path("E:/SUB/Track 01", &tletter, &tnumber),
               "a nested name is not a track path");
        expect(!fs_cd_track_path("E:/Track 00", &tletter, &tnumber),
               "track 0 is rejected");
        expect(!fs_cd_track_path("E:/Track 100", &tletter, &tnumber),
               "track 100 is rejected");
        fs_cd_format_time(75, clock, (int)sizeof(clock));
        expect(strcmp(clock, "00:01") == 0, "75 frames is one second");
        fs_cd_format_time(13500, clock, (int)sizeof(clock));
        expect(strcmp(clock, "03:00") == 0, "13500 frames is three minutes");
        fs_cd_format_time(9000, clock, (int)sizeof(clock));
        expect(strcmp(clock, "02:00") == 0, "9000 frames is two minutes");
    }
    expect(fs_cd_cached_audio('E'), "listing an audio CD remembers it");
    fs_volume_read_media('E');
    fs_cd_drive_label('E', label, (int)sizeof(label));
    expect(strcmp(label, "E: (AUDIO)") == 0, "drive label uses the stored volume name");

    n = 0;
    expect(fs_list_dir("F:/", ents, 8, &n) == 0 && n == 1
               && strcmp(ents[0].label, "Track 01") == 0,
           "second audio CD lists its track");
    n = 0;
    expect(fs_list_dir("G:/", ents, 8, &n) == 0, "hybrid list");
    expect(find_listed(ents, n, "NOTE.TXT") != NULL
               && find_listed(ents, n, "Track 02") == NULL,
           "hybrid lists files and no generated tracks");
    ent = find_listed(ents, n, "Track 01");
    expect(ent != NULL && (ent->attr & FS_ATTR_TRACK) == 0 && fs_kind(ent) != 5,
           "a file named Track 01 on a hybrid is not a track");
    expect(fs_cd_cached_audio('G'), "hybrid audio is remembered for the player");
    n = 0;
    expect(fs_list_dir("G:/SUB", ents, 8, &n) == 0
               && find_listed(ents, n, "INSIDE.TXT") != NULL
               && find_listed(ents, n, "Track 01") == NULL,
           "a folder on the hybrid does not list tracks");
    n = 0;
    na = 0;
    expect(fs_list_dir("H:/", ents, 8, &n) == 0 && n == 1
               && strcmp(ents[0].label, "README.TXT") == 0,
           "data CD lists its file");
    expect(fs_cd_tracks('H', ents, 8, &na) == 0 && na == 0,
           "data CD has no audio tracks");
    expect(!fs_cd_cached_audio('H'), "data CD is not an audio drive");

    n = 0;
    expect(fs_list_dir("Z:/", ents, 8, &n) == 0 && n == 2
               && find_listed(ents, n, "Track 01") != NULL,
           "failed directory of an audio CD still lists tracks");
    n = 99;
    e = fs_list_dir("Y:/", ents, 8, &n);
    expect(e != 0 && n == 0, "hybrid with no directory keeps the directory error");

    nd = fs_cd_drives(letters, 8);
    expect(nd == 5 && cd_has(letters, nd, 'D') && cd_has(letters, nd, 'E')
               && cd_has(letters, nd, 'F') && cd_has(letters, nd, 'G')
               && cd_has(letters, nd, 'H') && !cd_has(letters, nd, 'C')
               && !cd_has(letters, nd, 'Z') && !cd_has(letters, nd, 'Y'),
           "drive list is the CD-ROM letters that have directories");
    na = 0;
    expect(fs_cd_tracks(letters[2], ents, 8, &na) == 0 && na == 1 && letters[2] == 'F'
               && strcmp(ents[0].label, "Track 01") == 0,
           "the second audio CD-ROM loads that disc's tracks");

    frame = 0;
    playing = 0;
    paused = 0;
    expect(plat_cd_play('C', 0, 10) == ENODEV, "a hard disk is not a CD player");
    expect(plat_cd_play('E', 0, 100000ul) == 0 && plat_cd_busy('E'),
           "play marks the drive busy");
    expect(plat_cd_stop('E') == 0 && plat_cd_busy('E'),
           "one stop pauses and stays busy");
    expect(plat_cd_resume('E') == 0, "resume continues");
    usleep(100000);
    expect(plat_cd_position('E', &frame, &playing, &paused) == 0 && frame > 0 && playing
               && !paused,
           "Linux playback advances the Red Book clock");
    expect(plat_cd_stop('E') == 0 && plat_cd_stop('E') == 0 && !plat_cd_busy('E'),
           "a second stop leaves the drive idle");
    plat_cd_keep_playing('C');
    expect(!plat_cd_busy('E') && !plat_cd_busy('C'),
           "keep playing ignores a drive that is not the current disc");
    plat_cd_keep_playing('E');
    expect(plat_cd_busy('E'),
           "keep playing restores the flag without a device command");
    expect(plat_cd_stop('E') == 0 && plat_cd_stop('E') == 0 && !plat_cd_busy('E'),
           "a second stop after the restore leaves the drive idle");
    plat_log_close();
    saw_e = 0;
    saw_c = 0;
    saw_pos = 0;
    plat_host_path("C:/FS-CD.LOG", loghost, (int)sizeof(loghost));
    log = fopen(loghost, "rb");
    expect(log != NULL, "CD log opens");
    if (log != NULL) {
        while (fgets(line, (int)sizeof(line), log) != NULL) {
            if (strstr(line, "cd toc E:") != NULL) {
                saw_e = 1;
            }
            if (strstr(line, "cd toc C:") != NULL) {
                saw_c = 1;
            }
            if (strstr(line, "position") != NULL) {
                saw_pos = 1;
            }
        }
        fclose(log);
    }
    expect(saw_e && !saw_c && !saw_pos,
           "TOC is logged once per read and position is not");

    model = fs_model_acquire("E:/");
    expect(model != NULL && find_record(&model->listing, "Track 01") != NULL,
           "folder model lists Track 01");
    expect(plat_cd_play('E', 0, 200000ul) == 0, "play while the folder is open");
    plat_log_open("FS-CD-BUSY.LOG");
    expect(fs_is_dir("E:/") == 1 && fs_exists("E:/") == 1,
           "a playing CD root is a folder without a directory lookup");
    expect(fs_is_dir("E:/Track 01") == 0 && fs_exists("E:/Track 01") == 0
               && plat_cd_busy('E'),
           "a playing track is not looked up on the disc");
    n = 0;
    expect(fs_list_dir("E:/", ents, 8, &n) == 0
               && find_listed(ents, n, "Track 01") != NULL,
           "a new list during playback shows the audio tracks");
    na = 0;
    expect(fs_cd_audio('E', audio, 4, &na) == 0 && na == 2 && audio[0].number == 1
               && audio[0].frames == 13500ul,
           "track info during playback uses the stored table");
    plat_log_close();
    saw_e = 0;
    saw_store = 0;
    plat_host_path("C:/FS-CD-BUSY.LOG", loghost, (int)sizeof(loghost));
    log = fopen(loghost, "rb");
    expect(log != NULL, "busy CD log opens");
    if (log != NULL) {
        while (fgets(line, (int)sizeof(line), log) != NULL) {
            if (strstr(line, "cd toc") != NULL && strstr(line, "called") != NULL) {
                saw_e = 1;
            }
            if (strstr(line, "stored table") != NULL) {
                saw_store = 1;
            }
        }
        fclose(log);
    }
    expect(!saw_e && saw_store,
           "playback reuses the stored table and does not read the drive");
    saw_store = 0;
    plat_host_path("C:/FS-CD-BUSY.LOG", loghost, (int)sizeof(loghost));
    log = fopen(loghost, "rb");
    if (log != NULL) {
        while (fgets(line, (int)sizeof(line), log) != NULL) {
            if (strstr(line, "skipped directory lookup") != NULL) {
                saw_store++;
            }
        }
        fclose(log);
    }
    expect(saw_store >= 2, "playing track and root skip the directory lookup");
    unlink("dosroot/E.CDA");
    expect(model != NULL && fs_model_reload(model) == 0
               && find_record(&model->listing, "Track 01") != NULL,
           "reload during playback keeps the stored tracks");
    n = 7;
    expect(fs_list_dir("E:/", ents, 8, &n) == 0 && n == 2
               && find_listed(ents, n, "Track 01") != NULL,
           "a new list during playback keeps the stored tracks");
    expect(plat_cd_stop('E') == 0 && plat_cd_stop('E') == 0,
           "stop after the busy list");
    expect(model != NULL && fs_model_reload(model) == 0
               && find_record(&model->listing, "Track 01") == NULL,
           "reload after stop reads the disc again");
    fs_model_release(model);
    expect(plat_cd_play('F', 0, 100000ul) == 0, "play the second audio CD");
    model = fs_model_acquire("F:/");
    expect(model != NULL && find_record(&model->listing, "Track 01") != NULL,
           "opening a playing audio CD lists its tracks");
    fs_model_release(model);
    expect(plat_cd_stop('F') == 0 && plat_cd_stop('F') == 0,
           "stop the second audio CD");
}

static int g_srch_disc;
static int g_srch_cancel_at;
static int g_srch_ends;
static unsigned long g_srch_hits;
static unsigned long g_srch_seen;

static void
srch_discover(void *ctx, const char *title, const char *path, unsigned long nfiles,
              unsigned long ndirs)
{
    (void)ctx;
    (void)title;
    (void)path;
    g_srch_disc++;
    g_srch_hits = nfiles;
    g_srch_seen = ndirs;
}

static int
srch_pump(void *ctx)
{
    (void)ctx;
    if (g_srch_cancel_at > 0 && g_srch_disc >= g_srch_cancel_at) {
        return 1;
    }
    return 0;
}

static void
srch_end(void *ctx)
{
    (void)ctx;
    g_srch_ends++;
}

static FsHooks
srch_hooks(void)
{
    FsHooks h;

    memset(&h, 0, sizeof(h));
    h.discover = srch_discover;
    h.pump = srch_pump;
    h.end = srch_end;
    return h;
}

static void
srch_reset(int cancel_at)
{
    g_srch_disc = 0;
    g_srch_cancel_at = cancel_at;
    g_srch_ends = 0;
    g_srch_hits = 0;
    g_srch_seen = 0;
}

static int
hit_has(const FsSearchHit *hits, int n, const char *path)
{
    int i;

    for (i = 0; i < n; i++) {
        if (strcmp(hits[i].path, path) == 0) {
            return 1;
        }
    }
    return 0;
}

static int
log_has(const char *logical, const char *needle)
{
    char host[PLAT_PATH_N];
    char line[512];
    FILE *fp;
    int saw;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    saw = 0;
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (strstr(line, needle) != NULL) {
            saw = 1;
            break;
        }
    }
    fclose(fp);
    return saw;
}

static int
log_empty(const char *logical)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    int c;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    c = fgetc(fp);
    fclose(fp);
    return c == EOF;
}

static void
test_search(void)
{
    FsSearchHit hits[16];
    FsSearchHit cap[2];
    FsHooks h;
    char loc[FS_PATH_N];
    char host[PLAT_PATH_N];
    char *zsrc[2];
    unsigned char raw[8];
    FILE *fp;
    int n, trunc, e;

    make_dir("C:/SRCH");
    make_dir("C:/SRCH/IN");
    make_dir("C:/SRCH/IN/NEST");
    make_dir("C:/SRCH/OUT");
    write_file("C:/SRCH/IN/HIT.TXT", "Alpha Body");
    write_file("C:/SRCH/IN/NEST/DEEP.TXT", "alpha body");
    write_file("C:/SRCH/IN/NAMEONLY.TXT", "beta");
    write_file("C:/SRCH/IN/NOTE.TXT.BAK", "keep");
    write_file("C:/SRCH/OUT/HIT.TXT", "Alpha Body");
    write_file("C:/SRCH/MISS.TXT", "other");
    raw[0] = 'a';
    raw[1] = 0;
    raw[2] = 'Z';
    raw[3] = 'e';
    raw[4] = 'b';
    raw[5] = 'r';
    raw[6] = 'a';
    raw[7] = 'Q';
    if (plat_host_path("C:/SRCH/IN/NUL.BIN", host, (int)sizeof(host)) == 0) {
        fp = fopen(host, "wb");
        if (fp != NULL) {
            fwrite(raw, 1, sizeof(raw), fp);
            fclose(fp);
        }
    }

    srch_reset(0);
    h = srch_hooks();
    n = 7;
    trunc = 1;
    e = fs_search("", "C:/SRCH/IN", "", hits, 16, &n, &trunc, &h);
    expect(e == EINVAL && n == 0 && trunc == 0 && g_srch_disc == 0 && g_srch_ends == 0,
           "empty search does not walk");
    plat_log_open("SRCH-EMPTY.LOG");
    e = fs_search(NULL, "C:/SRCH/IN", NULL, hits, 16, &n, &trunc, NULL);
    plat_log_close();
    expect(e == EINVAL && log_empty("C:/SRCH-EMPTY.LOG"),
           "empty search does not log the patterns");

    srch_reset(0);
    h = srch_hooks();
    e = fs_search("hit", "C:/NO/SUCH", "", hits, 16, &n, &trunc, &h);
    expect(e == ENOENT && n == 0 && g_srch_disc == 0 && g_srch_ends == 0,
           "missing location does not discover");
    e = fs_search("hit", "C:/SRCH/IN/HIT.TXT", "", hits, 16, &n, &trunc, NULL);
    expect(e == ENOENT && n == 0, "a file is not a search location");

    srch_reset(0);
    h = srch_hooks();
    n = 0;
    trunc = 0;
    e = fs_search("HiT", "C:/SRCH/IN", "", hits, 16, &n, &trunc, &h);
    expect(e == 0 && trunc == 0 && g_srch_ends == 1
               && hit_has(hits, n, "C:/SRCH/IN/HIT.TXT")
               && !hit_has(hits, n, "C:/SRCH/OUT/HIT.TXT")
               && !hit_has(hits, n, "C:/SRCH/IN/NEST/DEEP.TXT")
               && !hit_has(hits, n, "C:/SRCH/MISS.TXT"),
           "name match stays inside the location");
    expect(g_srch_hits == 1 && g_srch_seen == 6,
           "search discover reports one hit in six entries");
    expect(hit_has(hits, n, "C:/SRCH/IN/NEST") == 0, "folder name needs the pattern");

    n = 0;
    e = fs_search("*.txt", "C:/SRCH/IN", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 3 && hit_has(hits, n, "C:/SRCH/IN/HIT.TXT")
               && hit_has(hits, n, "C:/SRCH/IN/NEST/DEEP.TXT")
               && hit_has(hits, n, "C:/SRCH/IN/NAMEONLY.TXT")
               && !hit_has(hits, n, "C:/SRCH/IN/NUL.BIN")
               && !hit_has(hits, n, "C:/SRCH/IN/NOTE.TXT.BAK")
               && !hit_has(hits, n, "C:/SRCH/IN/NEST")
               && !hit_has(hits, n, "C:/SRCH/OUT/HIT.TXT"),
           "a *.txt pattern lists names ending in .txt");
    n = 0;
    e = fs_search("H?T.TXT", "C:/SRCH/IN", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 1 && hit_has(hits, n, "C:/SRCH/IN/HIT.TXT"),
           "a question mark matches one character");
    n = 0;
    e = fs_search("*.txt", "C:/SRCH/IN", "alpha", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 2 && hit_has(hits, n, "C:/SRCH/IN/HIT.TXT")
               && hit_has(hits, n, "C:/SRCH/IN/NEST/DEEP.TXT")
               && !hit_has(hits, n, "C:/SRCH/IN/NAMEONLY.TXT"),
           "a wildcard name still has to match the text");

    n = 0;
    e = fs_search("nest", "C:/SRCH/IN", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCH/IN/NEST")
               && !hit_has(hits, n, "C:/SRCH/IN/NEST/DEEP.TXT"),
           "a folder matches by name");

    n = 0;
    e = fs_search("", "C:/SRCH/IN", "AlPhA", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCH/IN/HIT.TXT")
               && hit_has(hits, n, "C:/SRCH/IN/NEST/DEEP.TXT")
               && !hit_has(hits, n, "C:/SRCH/IN/NAMEONLY.TXT")
               && !hit_has(hits, n, "C:/SRCH/IN/NEST")
               && !hit_has(hits, n, "C:/SRCH/OUT/HIT.TXT")
               && !hit_has(hits, n, "C:/SRCH/MISS.TXT"),
           "text match skips folders and stays inside the location");

    n = 0;
    e = fs_search("deep", "C:/SRCH/IN", "alpha", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 1 && hit_has(hits, n, "C:/SRCH/IN/NEST/DEEP.TXT"),
           "a hit has to match the name and the text");
    n = 0;
    e = fs_search("nest", "C:/SRCH/IN", "alpha", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "filled text does not accept a folder name");
    n = 0;
    e = fs_search("hit", "C:/SRCH/IN", "nope", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "name without the text is not a hit");

    n = 0;
    e = fs_search("nul", "C:/SRCH/IN", "zebra", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCH/IN/NUL.BIN"),
           "text match reads past a NUL byte");
    n = 0;
    e = fs_search("nul", "C:/SRCH/IN", "aze", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "a NUL byte breaks the text span");

    make_dir("C:/SRCHCAN");
    write_file("C:/SRCHCAN/A.TXT", "a");
    write_file("C:/SRCHCAN/B.TXT", "b");
    write_file("C:/SRCHCAN/C.TXT", "c");
    write_file("C:/SRCHCAN/D.TXT", "d");
    write_file("C:/SRCHCAN/E.TXT", "e");
    srch_reset(3);
    h = srch_hooks();
    n = 0;
    e = fs_search("TXT", "C:/SRCHCAN", "", hits, 16, &n, &trunc, &h);
    expect(e == FS_ERR_CANCEL && n == 2 && n < 5 && g_srch_ends == 1,
           "cancel keeps the hits found earlier");

    make_dir("C:/SRCHCAP");
    write_file("C:/SRCHCAP/A.TXT", "a");
    write_file("C:/SRCHCAP/B.TXT", "b");
    write_file("C:/SRCHCAP/C.TXT", "c");
    n = 0;
    trunc = 0;
    e = fs_search("TXT", "C:/SRCHCAP", "", cap, 2, &n, &trunc, NULL);
    expect(e == FS_ERR_TOOMANY && n == 2 && trunc == 1,
           "the hit list stops at the caller's cap");

    make_dir("C:/SRCHZIP");
    make_dir("C:/SRCHZIP/SUB");
    write_file("C:/SRCHZIP/NOTE.TXT", "hello zip");
    write_file("C:/SRCHZIP/SUB/IN.TXT", "inner word");
    zsrc[0] = "C:/SRCHZIP/NOTE.TXT";
    zsrc[1] = "C:/SRCHZIP/SUB";
    expect(fs_zip_compress_at(zsrc, 2, "C:/SRCHZIP/PACK.ZIP", 1, NULL) == 0,
           "search archive");
    remove_file("C:/SRCHZIP/NOTE.TXT");
    n = 0;
    e = fs_search("note", "C:/SRCHZIP", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "a zip file is not walked from its parent");
    n = 0;
    e = fs_search("pack", "C:/SRCHZIP", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHZIP/PACK.ZIP"),
           "a zip file matches by name");
    n = 0;
    e = fs_search("", "C:/SRCHZIP", "NOTE.TXT", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHZIP/PACK.ZIP"),
           "a zip file matches its own bytes");
    n = 0;
    e = fs_search("note", "C:/SRCHZIP/PACK.ZIP", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHZIP/PACK.ZIP/NOTE.TXT"),
           "zip entries are searched when the location is the zip");
    n = 0;
    e = fs_search("", "C:/SRCHZIP/PACK.ZIP", "inner", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHZIP/PACK.ZIP/SUB/IN.TXT")
               && !hit_has(hits, n, "C:/SRCHZIP/PACK.ZIP/SUB"),
           "a folder inside a zip is not a text hit");
    n = 0;
    e = fs_search("sub", "C:/SRCHZIP/PACK.ZIP", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHZIP/PACK.ZIP/SUB"),
           "a folder inside a zip matches by name");

    make_dir("A:/");
    expect(fs_refresh_volumes() >= 1 && fs_volume_is_removable('A'),
           "floppy A is mounted again");
    write_file("A:/FLOPNOTE.TXT", "secretphrase");
    plat_log_open("SRCH-A.LOG");
    n = 0;
    e = fs_search("flopnote", "A:/", "secretphrase", hits, 16, &n, &trunc, NULL);
    plat_log_close();
    expect(e == 0 && hit_has(hits, n, "A:/FLOPNOTE.TXT")
               && log_has("C:/SRCH-A.LOG", "search drive A: query")
               && log_has("C:/SRCH-A.LOG", "search A:/:")
               && !log_has("C:/SRCH-A.LOG", "secretphrase")
               && !log_has("C:/SRCH-A.LOG", "media A:"),
           "a floppy search is logged before the read");

    plat_log_open("SRCH-C.LOG");
    n = 0;
    e = fs_search("hit", "C:/SRCH", "", hits, 16, &n, &trunc, NULL);
    plat_log_close();
    expect(e == 0 && log_has("C:/SRCH-C.LOG", "search C:/SRCH:")
               && !log_has("C:/SRCH-C.LOG", "search drive"),
           "a hard disk search does not log a removable query");

    expect(
        fs_search_default_location("C:/DOCS", "C:/OTHER", "C:/", loc, (int)sizeof(loc))
                == 0
            && strcmp(loc, "C:/DOCS") == 0,
        "the front files window is the default location");
    expect(
        fs_search_default_location("", "c:/docs/", "D:/FINDER", loc, (int)sizeof(loc))
                == 0
            && strcmp(loc, "C:/docs") == 0,
        "an empty front path uses the top files window");
    expect(fs_search_default_location(NULL, NULL, "D:/FINDER", loc, (int)sizeof(loc))
                   == 0
               && strcmp(loc, "D:/") == 0,
           "no files window uses the install drive");
    expect(fs_search_default_location(NULL, NULL, "C:/", loc, (int)sizeof(loc)) == 0
               && strcmp(loc, "C:/") == 0,
           "an install at C:/ stays at C:/");
    expect(
        fs_search_default_location(NULL, NULL, "d:\\finder\\bin", loc, (int)sizeof(loc))
                == 0
            && strcmp(loc, "D:/") == 0,
        "a DOS install path uses that drive root");
}

static void
test_search_comments(void)
{
    FsSearchHit hits[16];
    FsHooks h;
    char host[PLAT_PATH_N];
    char *zsrc[2];
    const char *row;
    int n, trunc, e;

    make_dir("C:/SRCHCMT");
    make_dir("C:/SRCHCMT/NEST");
    write_file("C:/SRCHCMT/HIT.TXT", "Alpha Body");
    write_file("C:/SRCHCMT/NAMEONLY.TXT", "beta");
    write_file("C:/SRCHCMT/My Notes.txt", "body");
    write_file("C:/SRCHCMT/QUIET.TXT", "plain");
    write_file("C:/SRCHCMT/DUPE.TXT", "d");
    write_file("C:/SRCHCMT/TAB.TXT", "t");
    write_file("C:/SRCHCMT/A.TXT", "a");
    write_file("C:/SRCHCMT/WIDGET.DOC", "plain");
    write_file("C:/SRCHCMT/NEST/DEEP.TXT", "alpha body");
    write_file("C:/SRCHCMT/descript.ion", "HIT.TXT also alpha\r\n"
                                          "NAMEONLY.TXT Sunset ridge\004Aextra\r\n"
                                          "\"My Notes.txt\" Trip notes\r\n"
                                          "QUIET.TXT First\\nSecond\004\302\r\n"
                                          "NEST Vacation photos\r\n"
                                          "GONE.TXT orphan row\r\n"
                                          "DUPE.TXT red\r\n"
                                          "DUPE.TXT blue\r\n"
                                          "TAB.TXT\tgap word\r\n"
                                          "WIDGET.DOC special *.TXT token\r\n");
    write_file("C:/SRCHCMT/NEST/DESCRIPT.ION", "DEEP.TXT buried treasure\r\n");
    expect(plat_host_path("C:/SRCHCMT/descript.ion", host, (int)sizeof(host)) == 0
               && plat_set_attrs(host, PLAT_ATTR_HIDDEN) == 0,
           "hide the comment file");

    n = 0;
    e = fs_search("", "C:/SRCHCMT", "SUNSET", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/NAMEONLY.TXT")
               && hit_has(hits, n, "C:/SRCHCMT/descript.ion"),
           "a comment match is case insensitive");
    n = 0;
    e = fs_search("SUNSET", "C:/SRCHCMT", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "a filename search does not match comments");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "extra", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/descript.ion")
               && !hit_has(hits, n, "C:/SRCHCMT/NAMEONLY.TXT"),
           "application data after the comment is not searched");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "trip", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/My Notes.txt"),
           "a quoted name's comment matches");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "second", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/QUIET.TXT"),
           "a second comment line matches");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "first", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/QUIET.TXT"),
           "the first comment line matches");
    n = 0;
    e = fs_search("nest", "C:/SRCHCMT", "vacation", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 1 && hit_has(hits, n, "C:/SRCHCMT/NEST")
               && !hit_has(hits, n, "C:/SRCHCMT/NEST/DEEP.TXT"),
           "a folder matches its own comment");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "treasure", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/NEST/DEEP.TXT")
               && !hit_has(hits, n, "C:/SRCHCMT/NEST"),
           "a nested folder has its own comments");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "orphan", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && !hit_has(hits, n, "C:/SRCHCMT/GONE.TXT"),
           "a comment for a missing file is not a hit");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "blue", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/DUPE.TXT"),
           "a later comment row still matches");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "red", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/DUPE.TXT"),
           "the first of two comment rows matches");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "gap", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/TAB.TXT"),
           "a tab separates a name from its comment");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "alpha", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/HIT.TXT")
               && hit_has(hits, n, "C:/SRCHCMT/NEST/DEEP.TXT"),
           "text search matches a comment and file bytes");
    n = 0;
    e = fs_search("hit", "C:/SRCHCMT", "alpha", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 1 && hit_has(hits, n, "C:/SRCHCMT/HIT.TXT"),
           "a name and a comment produce one hit");
    n = 0;
    e = fs_search("name", "C:/SRCHCMT", "sunset", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 1 && hit_has(hits, n, "C:/SRCHCMT/NAMEONLY.TXT"),
           "a comment can satisfy the text when the name also matches");
    n = 0;
    e = fs_search("name", "C:/SRCHCMT", "nope", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "a comment has to contain the text");
    n = 0;
    e = fs_search("nest", "C:/SRCHCMT", "alpha", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "a folder matches text only through its comment");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "beta", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHCMT/NAMEONLY.TXT")
               && !hit_has(hits, n, "C:/SRCHCMT/NEST"),
           "text search still reads file bytes");
    n = 0;
    e = fs_search("", "C:/SRCHCMT/NEST", "sunset", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "a comment stays in its own folder");
    n = 0;
    e = fs_search("*.txt", "C:/SRCHCMT", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 8 && hit_has(hits, n, "C:/SRCHCMT/A.TXT")
               && hit_has(hits, n, "C:/SRCHCMT/NEST/DEEP.TXT")
               && hit_has(hits, n, "C:/SRCHCMT/My Notes.txt")
               && !hit_has(hits, n, "C:/SRCHCMT/WIDGET.DOC")
               && !hit_has(hits, n, "C:/SRCHCMT/NEST"),
           "a filename search does not read comments");
    n = 0;
    e = fs_search("*.txt", "C:/SRCHCMT", "sunset", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 1 && hit_has(hits, n, "C:/SRCHCMT/NAMEONLY.TXT"),
           "a wildcard name still requires the text, including a comment");

    plat_log_open("SRCH-CMT.LOG");
    n = 0;
    e = fs_search("", "C:/SRCHCMT", "sunset", hits, 16, &n, &trunc, NULL);
    plat_log_close();
    expect(e == 0 && n >= 1 && !log_has("C:/SRCH-CMT.LOG", "sunset")
               && !log_has("C:/SRCH-CMT.LOG", "Sunset"),
           "a comment search does not log the pattern or the comment");

    make_dir("C:/SRCHBOM");
    write_file("C:/SRCHBOM/BOM.TXT", "plain");
    write_file("C:/SRCHBOM/DESCRIPT.ION", "\357\273\277BOM.TXT Cafe\r\n");
    n = 0;
    e = fs_search("", "C:/SRCHBOM", "cafe", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHBOM/BOM.TXT"),
           "a UTF-8 comment file still matches ASCII text");

    make_dir("C:/SRCHZ");
    make_dir("C:/SRCHZ/SUB");
    write_file("C:/SRCHZ/NOTE.TXT", "hello zip");
    write_file("C:/SRCHZ/SUB/IN.TXT", "inner word");
    zsrc[0] = "C:/SRCHZ/NOTE.TXT";
    zsrc[1] = "C:/SRCHZ/SUB";
    expect(fs_zip_compress_at(zsrc, 2, "C:/SRCHZ/PACK.ZIP", 1, NULL) == 0,
           "comment search archive");
    remove_file("C:/SRCHZ/NOTE.TXT");
    row = "NOTE.TXT packed note\r\nSUB inner folder\r\n";
    expect(
        fs_zip_write("C:/SRCHZ/PACK.ZIP/DESCRIPT.ION", row, (unsigned long)strlen(row))
            == 0,
        "zip comment file");
    row = "IN.TXT buried line\r\n";
    expect(fs_zip_write("C:/SRCHZ/PACK.ZIP/SUB/DESCRIPT.ION", row,
                        (unsigned long)strlen(row))
               == 0,
           "nested zip comment file");
    write_file("C:/SRCHZ/DESCRIPT.ION", "PACK.ZIP archive of notes\r\n");
    n = 0;
    e = fs_search("", "C:/SRCHZ", "archive", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHZ/PACK.ZIP"),
           "a zip file matches the comment beside it");
    n = 0;
    e = fs_search("", "C:/SRCHZ", "packed", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && !hit_has(hits, n, "C:/SRCHZ/PACK.ZIP/NOTE.TXT"),
           "a parent search does not read comments inside a zip");
    n = 0;
    e = fs_search("", "C:/SRCHZ/PACK.ZIP", "packed", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHZ/PACK.ZIP/NOTE.TXT"),
           "a zip comment includes the named entry");
    n = 0;
    e = fs_search("", "C:/SRCHZ/PACK.ZIP", "buried", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHZ/PACK.ZIP/SUB/IN.TXT"),
           "a folder inside a zip has its own comments");
    n = 0;
    e = fs_search("sub", "C:/SRCHZ/PACK.ZIP", "inner", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 1 && hit_has(hits, n, "C:/SRCHZ/PACK.ZIP/SUB"),
           "a zip folder matches its comment");
    n = 0;
    e = fs_search("", "C:/SRCHZ/PACK.ZIP", "archive", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 0, "a zip search does not use the parent's comments");

    make_dir("C:/SRCHBAD");
    write_file("C:/SRCHBAD/KEEP.TXT", "k");
    write_file("C:/SRCHBAD/LATER.TXT", "l");
    write_file("C:/SRCHBAD/A.TXT", "a");
    write_file("C:/SRCHBAD/DESCRIPT.ION",
               "KEEP.TXT visible\r\n\"broken\r\nLATER.TXT sunrise\r\n");
    plat_log_open("SRCH-BAD.LOG");
    n = 0;
    e = fs_search("", "C:/SRCHBAD", "visible", hits, 16, &n, &trunc, NULL);
    plat_log_close();
    expect(e == 0 && hit_has(hits, n, "C:/SRCHBAD/KEEP.TXT")
               && log_has("C:/SRCH-BAD.LOG", "search read C:/SRCHBAD/DESCRIPT.ION")
               && !log_has("C:/SRCH-BAD.LOG", "visible")
               && !log_has("C:/SRCH-BAD.LOG", "sunrise"),
           "a broken comment file keeps earlier matches and logs the read");
    n = 0;
    e = fs_search("", "C:/SRCHBAD", "sunrise", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && !hit_has(hits, n, "C:/SRCHBAD/LATER.TXT"),
           "rows after a broken comment are not searched");
    n = 0;
    e = fs_search("later", "C:/SRCHBAD", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && hit_has(hits, n, "C:/SRCHBAD/LATER.TXT"),
           "a broken comment file still matches names");
    plat_log_open("SRCH-WILD.LOG");
    n = 0;
    e = fs_search("*.txt", "C:/SRCHBAD", "", hits, 16, &n, &trunc, NULL);
    plat_log_close();
    expect(e == 0 && n == 3 && !log_has("C:/SRCH-WILD.LOG", "search read"),
           "a wildcard search does not read comments");

    make_dir("C:/SRCHLOCK");
    write_file("C:/SRCHLOCK/KEEP.TXT", "k");
    write_file("C:/SRCHLOCK/DESCRIPT.ION", "KEEP.TXT secret word\r\n");
    expect(plat_host_path("C:/SRCHLOCK/DESCRIPT.ION", host, (int)sizeof(host)) == 0
               && chmod(host, 0) == 0,
           "lock the comment file");
    plat_log_open("SRCH-LOCK.LOG");
    n = 0;
    e = fs_search("keep", "C:/SRCHLOCK", "", hits, 16, &n, &trunc, NULL);
    expect(e == 0 && n == 1 && hit_has(hits, n, "C:/SRCHLOCK/KEEP.TXT"),
           "an unreadable comment file still matches names");
    n = 0;
    e = fs_search("", "C:/SRCHLOCK", "secret", hits, 16, &n, &trunc, NULL);
    plat_log_close();
    chmod(host, 0644);
    expect(e == 0 && n == 0 && log_has("C:/SRCH-LOCK.LOG", "search read")
               && !log_has("C:/SRCH-LOCK.LOG", "secret"),
           "an unreadable comment is skipped and is not logged");

    make_dir("C:/SRCHCAN2");
    write_file("C:/SRCHCAN2/QUIET.TXT", "q");
    write_file("C:/SRCHCAN2/DESCRIPT.ION", "QUIET.TXT hidden gem\r\n");
    srch_reset(1);
    h = srch_hooks();
    n = 0;
    e = fs_search("", "C:/SRCHCAN2", "gem", hits, 16, &n, &trunc, &h);
    expect(e == FS_ERR_CANCEL && n == 0 && g_srch_ends == 1,
           "cancel before comment matching adds no hit");
}

struct DynamicSearchTest {
    FsSearchHit **hits;
    int *capacity;
    int last, end_calls, fail_at, cancel_at;
};

static int
dynamic_compare(const void *a, const void *b)
{
    return strcmp(((const FsSearchHit *)b)->path, ((const FsSearchHit *)a)->path);
}

static void
dynamic_discover(void *ctx, const char *title, const char *path, unsigned long hits,
                 unsigned long seen)
{
    struct DynamicSearchTest *test;
    int i;

    (void)title;
    (void)path;
    (void)seen;
    test = (struct DynamicSearchTest *)ctx;
    expect((int)hits <= *test->capacity, "live hit pointer grows before publication");
    for (i = 0; i < (int)hits; i++) {
        expect((*test->hits)[i].name[0] == 'F'
                   && strstr((*test->hits)[i].path, (*test->hits)[i].name) != NULL,
               "live hits survive growth and sorting");
    }
    if (hits > 1) {
        qsort(*test->hits, (size_t)hits, sizeof(**test->hits), dynamic_compare);
    }
    test->last = (int)hits;
    if (test->fail_at > 0 && test->last >= test->fail_at) {
        fail_block_growth = 1;
    }
}

static int
dynamic_cancel(void *ctx)
{
    struct DynamicSearchTest *test;

    test = (struct DynamicSearchTest *)ctx;
    return test->cancel_at > 0 && test->last >= test->cancel_at;
}

static void
dynamic_end(void *ctx)
{
    ((struct DynamicSearchTest *)ctx)->end_calls++;
}

static void
test_dynamic_search(void)
{
    struct DynamicSearchTest test;
    FsSearchHit *hits;
    FsHooks hooks;
    char path[FS_PATH_N];
    int i, n, cap, truncated, err;

    make_dir("C:/DYNSEARCH");
    for (i = 0; i < 70; i++) {
        snprintf(path, sizeof(path), "C:/DYNSEARCH/F%04d.TXT", i);
        write_file(path, "x");
    }
    hits = NULL;
    cap = 0;
    err = fs_search_dynamic("NO_MATCH", "C:/DYNSEARCH", "", &hits, &cap, FS_MAX_ENTRIES,
                            &n, &truncated, NULL);
    expect(err == 0 && n == 0 && hits == NULL && cap == 0,
           "no matches allocate no result array");
    memset(&test, 0, sizeof(test));
    test.hits = &hits;
    test.capacity = &cap;
    memset(&hooks, 0, sizeof(hooks));
    hooks.ctx = &test;
    hooks.discover = dynamic_discover;
    hooks.pump = dynamic_cancel;
    hooks.end = dynamic_end;
    err = fs_search_dynamic("*.TXT", "C:/DYNSEARCH", "", &hits, &cap, FS_MAX_ENTRIES,
                            &n, &truncated, &hooks);
    expect(err == 0 && n == 70 && cap >= n && cap < 140 && !truncated
               && test.end_calls == 1 && test.last == n,
           "results grow with matches while callbacks sort the live array");
    plat_block_free(hits);
    hits = NULL;
    cap = 0;
    test.fail_at = 16;
    test.last = test.end_calls = 0;
    plat_log_open("DYNAMIC.LOG");
    err = fs_search_dynamic("*.TXT", "C:/DYNSEARCH", "", &hits, &cap, FS_MAX_ENTRIES,
                            &n, &truncated, &hooks);
    fail_block_growth = 0;
    plat_log_close();
    expect(err == ENOMEM && n == 16 && cap == 16 && test.end_calls == 1,
           "failed result growth preserves partial hits and closes progress");
    expect(log_has("C:/DYNAMIC.LOG", "16 hits, error "),
           "failed search growth records partial count and numeric error");
    plat_block_free(hits);
    hits = NULL;
    cap = 0;
    test.fail_at = 0;
    test.cancel_at = 17;
    test.last = test.end_calls = 0;
    err = fs_search_dynamic("*.TXT", "C:/DYNSEARCH", "", &hits, &cap, FS_MAX_ENTRIES,
                            &n, &truncated, &hooks);
    expect(err == FS_ERR_CANCEL && n == 17 && cap == 32 && test.end_calls == 1,
           "Cancel preserves matches across a result-buffer relocation");
    test.cancel_at = 0;
    err = fs_search_dynamic("*.TXT", "C:/DYNSEARCH", "", &hits, &cap, 32, &n,
                            &truncated, NULL);
    expect(err == FS_ERR_TOOMANY && n == 32 && truncated,
           "dynamic results retain the caller's hit limit");
    plat_block_free(hits);
}

static void
test_model_storage(void)
{
    FolderModel *m, *shared, *pool[FS_MAX_MODELS];
    char host[PLAT_PATH_N], logical[FS_PATH_N];
    int i;

    plat_host_path("C:/MEMPOOL", host, (int)sizeof(host));
    expect(mkdir(host, 0755) == 0, "create memory listing directory");
    m = fs_model_acquire("C:/MEMPOOL");
    expect(m != NULL && m->listing.n == 0 && m->listing.ents == NULL
               && m->listing.capacity == 0,
           "empty listing keeps no entry buffer");
    fs_model_release(m);
    for (i = 0; i <= FS_MAX_ENTRIES; i++) {
        snprintf(logical, sizeof(logical), "C:/MEMPOOL/F%04d.TXT", i);
        write_file(logical, "x");
    }
    fail_block_growth = 1;
    m = fs_model_acquire("C:/MEMPOOL");
    expect(m != NULL && m->load_err == ENOMEM && m->listing.n == 0
               && m->listing.ents == NULL && m->listing.capacity == 0,
           "growth failure clears partial listing and frees storage");
    fail_block_growth = 0;
    fail_arena_bytes = 512;
    expect(fs_model_reload(m) == ENOMEM && m->listing.n == 0 && m->listing.names == NULL
               && m->listing.ents == NULL,
           "arena relocation failure clears owned records and name storage");
    fail_arena_bytes = 0;
    expect(fs_model_reload(m) == FS_ERR_TOOMANY && m->listing.n == FS_MAX_ENTRIES
               && m->listing.capacity == FS_MAX_ENTRIES && m->listing.truncated,
           "reload after failed growth retains the 2048 entry limit");
    expect(m->listing.names_used == (unsigned long)FS_MAX_ENTRIES * 10ul
               && m->listing.names_capacity < (unsigned long)FS_MAX_ENTRIES * FS_NAME_N,
           "full short-name listing stores actual name bytes, not 256-byte slots");
    expect(sizeof(FolderRecord) < sizeof(FolderEntry),
           "owned records omit filename arrays");
    shared = fs_model_acquire("C:/MEMPOOL");
    expect(shared == m && m->refs == 2, "same listing shares its allocation");
    fs_model_release(shared);
    expect(m->refs == 1 && m->listing.ents != NULL,
           "one remaining reference keeps rows");
    for (i = 1; i <= FS_MAX_ENTRIES; i++) {
        snprintf(logical, sizeof(logical), "C:/MEMPOOL/F%04d.TXT", i);
        plat_host_path(logical, host, (int)sizeof(host));
        expect(unlink(host) == 0, "remove listing fixture");
    }
    expect(fs_model_reload(m) == 0 && m->listing.n == 1
               && m->listing.capacity < FS_MAX_ENTRIES && !m->listing.truncated
               && strcmp(m->listing.ents[0].label, "F0000.TXT") == 0,
           "refresh shrinks oversized storage and keeps remaining entry");
    fs_model_release(m);
    expect(m->listing.ents == NULL && m->listing.capacity == 0 && !m->in_use,
           "last reference releases all entry storage");
    for (i = 0; i < FS_MAX_MODELS; i++) {
        snprintf(logical, sizeof(logical), "C:/MEMPOOL/P%d", i);
        plat_host_path(logical, host, (int)sizeof(host));
        expect(mkdir(host, 0755) == 0, "create pool fixture");
        pool[i] = fs_model_acquire(logical);
        expect(pool[i] != NULL, "all listing slots remain available");
    }
    expect(fs_model_acquire("C:/MEMPOOL") == NULL, "extra listing is rejected");
    for (i = 0; i < FS_MAX_MODELS; i++) {
        fs_model_release(pool[i]);
    }
}

static int
trash_map_has(const char *map, const char *name, const char *origin)
{
    char host[PLAT_PATH_N];
    char line[FS_NAME_N + FS_PATH_N + 8];
    FILE *fp;
    char *tab;
    int nread, found;

    found = 0;
    if (map == NULL || plat_host_path(map, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        nread = (int)strlen(line);
        while (nread > 0 && (line[nread - 1] == '\n' || line[nread - 1] == '\r')) {
            nread--;
            line[nread] = '\0';
        }
        tab = strchr(line, '\t');
        if (tab == NULL) {
            continue;
        }
        *tab = '\0';
        if (plat_pathcasecmp(line, name) == 0
            && plat_pathcasecmp(tab + 1, origin) == 0) {
            found = 1;
            break;
        }
    }
    fclose(fp);
    return found;
}

static int
trash_map_exists(const char *map)
{
    char host[PLAT_PATH_N];
    struct stat st;

    if (map == NULL || plat_host_path(map, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    return stat(host, &st) == 0 && S_ISREG(st.st_mode);
}

static void
test_trash(void)
{
    char path[FS_PATH_N];
    char dup[FS_NAME_N];
    char landed[FS_PATH_N];
    char host[PLAT_PATH_N];
    char *one[1];
    char *two[2];
    int e, before;

    expect(fs_trash_path(path, (int)sizeof(path)) == 0 && strcmp(path, "C:/TRASH") == 0,
           "trash path is the root of the program's hard disk");
    expect(fs_in_trash("C:/TRASH") && fs_in_trash("c:/trash/box")
               && fs_in_trash("C:/TRASH/BOX/DEEP"),
           "Trash and every path inside it count as Trash");
    expect(!fs_in_trash("C:/TRASHCAN") && !fs_in_trash("C:/BOX") && !fs_in_trash(NULL),
           "a name that only begins with TRASH is not inside Trash");
    expect(!fs_exists("C:/TRASH") && fs_trash_count() == 0,
           "a Trash folder is not created before a file is thrown away");

    make_dir("C:/BOX");
    make_dir("C:/OTHER");
    make_dir("C:/TREE");
    make_dir("C:/TREE/SUB");
    make_dir("C:/GONE");
    make_dir("C:/KEEP");
    make_dir("C:/HOLD");
    write_file("C:/BOX/NOTE.TXT", "note");
    write_file("C:/OTHER/NOTE.TXT", "other");
    write_file("C:/TREE/SUB/IN.TXT", "in");
    write_file("C:/GONE/LEFT.TXT", "left");
    write_file("C:/BOX/COPY.TXT", "copy");
    write_file("C:/HOLD/STAY.TXT", "stay");

    write_file("C:/BOX/DESCRIPT.ION", "NOTE.TXT Keep me\004Aextra\r\n");
    plat_log_open("TRASH.LOG");
    one[0] = "C:/BOX/NOTE.TXT";
    e = fs_trash_move(one, 1, NULL);
    plat_log_close();
    expect(e == 0 && !fs_exists("C:/BOX/NOTE.TXT") && fs_is_dir("C:/TRASH")
               && fs_exists("C:/TRASH/NOTE.TXT"),
           "throw away creates Trash and moves the file into it");
    expect(trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/BOX/NOTE.TXT"),
           "the map records the original path");
    expect(!trash_map_exists("C:/TRASH.MAP") && !trash_map_exists("C:/TRASH.TMP"),
           "the map is not written at the disk root");
    expect(file_is("C:/TRASH/DESCRIPT.ION", "NOTE.TXT Keep me\004Aextra\r\n"),
           "Trash carries whole comment record");
    {
        FsSearchHit shits[4];
        int sn, strunc;

        sn = 0;
        strunc = 0;
        e = fs_search("", "C:/TRASH", "keep", shits, 4, &sn, &strunc, NULL);
        expect(e == 0 && sn == 1 && hit_has(shits, sn, "C:/TRASH/NOTE.TXT"),
               "search matches a comment hidden in Trash");
        sn = 0;
        e = fs_search("", "C:/TRASH", "extra", shits, 4, &sn, &strunc, NULL);
        expect(e == 0 && sn == 0, "search ignores application data in a Trash comment");
    }
    expect(fs_trash_count() == 1, "Trash count is the child that was thrown away");
    {
        FolderEntry ents[4];
        char from[PLAT_PATH_N], to[PLAT_PATH_N];
        int ln;

        expect(fs_list_dir("C:/TRASH", ents, 4, &ln) == 0 && ln == 1
                   && strcmp(ents[0].label, "NOTE.TXT") == 0,
               "Trash lists the thrown-away file and not the map");
        expect(plat_host_path("C:/TRASH/TRASH.MAP", from, (int)sizeof(from)) == 0
                   && plat_host_path("C:/TRASH.MAP", to, (int)sizeof(to)) == 0
                   && rename(from, to) == 0,
               "park the map at the disk root");
        fs_trash_invalidate();
        expect(
            fs_trash_count() == 1 && trash_map_exists("C:/TRASH/TRASH.MAP")
                && !trash_map_exists("C:/TRASH.MAP")
                && trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/BOX/NOTE.TXT"),
            "a map left at the disk root moves into Trash");
    }
    expect(log_has("C:/TRASH.LOG", "trash source C:/BOX/NOTE.TXT")
               && log_has("C:/TRASH.LOG", "trash batch: 1 sources, error 0"),
           "throw away logs the source and the result");
    one[0] = "C:/TRASH/NOTE.TXT";
    e = fs_trash_put_away(one, 1, NULL);
    expect(e == 0 && fs_exists("C:/BOX/NOTE.TXT") && !fs_exists("C:/TRASH/NOTE.TXT"),
           "Put Away restores the original file");
    expect(!trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/BOX/NOTE.TXT"),
           "Put Away drops the map line");
    expect(file_is("C:/BOX/DESCRIPT.ION", "NOTE.TXT Keep me\004Aextra\r\n")
               && !fs_exists("C:/TRASH/DESCRIPT.ION"),
           "Put Away restores comment");
    {
        char *index = "C:/BOX/DESCRIPT.ION";

        expect(!fs_delete(&index, 1, NULL), "remove comment fixture");
    }
    expect(fs_trash_count() == 0, "Put Away leaves Trash empty");
    write_file("C:/BOX/TRASH.MAP", "mine");
    one[0] = "C:/BOX/TRASH.MAP";
    e = fs_trash_move(one, 1, NULL);
    expect(
        e == 0 && !fs_exists("C:/BOX/TRASH.MAP") && fs_exists("C:/TRASH/TRASH (1).MAP")
            && trash_map_has("C:/TRASH/TRASH.MAP", "TRASH (1).MAP", "C:/BOX/TRASH.MAP")
            && fs_trash_count() == 1,
        "a file named TRASH.MAP is kept under another name");
    {
        char body[8];
        FILE *fp;

        expect(plat_host_path("C:/TRASH/TRASH (1).MAP", host, (int)sizeof(host)) == 0,
               "host path of the kept file");
        fp = fopen(host, "rb");
        expect(fp != NULL && fread(body, 1, 4, fp) == 4 && memcmp(body, "mine", 4) == 0,
               "the thrown-away file keeps its bytes");
        if (fp != NULL) {
            fclose(fp);
        }
    }
    one[0] = "C:/TRASH/TRASH (1).MAP";
    e = fs_trash_put_away(one, 1, NULL);
    expect(e == 0 && fs_exists("C:/BOX/TRASH.MAP")
               && !fs_exists("C:/TRASH/TRASH (1).MAP") && fs_trash_count() == 0,
           "Put Away restores a file that used the map name");
    expect(plat_host_path("C:/BOX/TRASH.MAP", host, (int)sizeof(host)) == 0
               && unlink(host) == 0,
           "remove the restored TRASH.MAP");

    two[0] = "C:/BOX/NOTE.TXT";
    two[1] = "C:/OTHER/NOTE.TXT";
    e = fs_trash_move(two, 2, NULL);
    expect(fs_duplicate_candidate("C:/TRASH", "NOTE.TXT", 1, dup, (int)sizeof(dup)) == 0
               && fs_join(landed, (int)sizeof(landed), "C:/TRASH", dup) == 0,
           "duplicate name for the second note");
    expect(e == 0 && !fs_exists("C:/BOX/NOTE.TXT") && !fs_exists("C:/OTHER/NOTE.TXT")
               && fs_exists("C:/TRASH/NOTE.TXT") && fs_exists(landed),
           "a shared name is kept under another name");
    expect(trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/BOX/NOTE.TXT")
               && trash_map_has("C:/TRASH/TRASH.MAP", dup, "C:/OTHER/NOTE.TXT"),
           "each thrown-away name keeps its own origin");
    two[0] = "C:/TRASH/NOTE.TXT";
    two[1] = landed;
    e = fs_trash_put_away(two, 2, NULL);
    expect(e == 0 && fs_exists("C:/BOX/NOTE.TXT") && fs_exists("C:/OTHER/NOTE.TXT")
               && !fs_exists("C:/TRASH/NOTE.TXT") && !fs_exists(landed),
           "Put Away restores both original names");

    one[0] = "C:/TREE/SUB";
    e = fs_trash_move(one, 1, NULL);
    expect(e == 0 && !fs_exists("C:/TREE/SUB") && fs_exists("C:/TRASH/SUB/IN.TXT"),
           "a folder moves into Trash with its contents");
    expect(trash_map_has("C:/TRASH/TRASH.MAP", "SUB", "C:/TREE/SUB"),
           "the folder origin is the folder path");
    one[0] = "C:/TRASH/SUB";
    e = fs_trash_put_away(one, 1, NULL);
    expect(e == 0 && fs_exists("C:/TREE/SUB/IN.TXT") && !fs_exists("C:/TRASH/SUB"),
           "Put Away restores the folder");

    one[0] = "C:/GONE/LEFT.TXT";
    e = fs_trash_move(one, 1, NULL);
    expect(e == 0 && fs_exists("C:/TRASH/LEFT.TXT") && !fs_exists("C:/GONE/LEFT.TXT"),
           "LEFT.TXT is in Trash");
    expect(plat_host_path("C:/GONE", host, (int)sizeof(host)) == 0 && rmdir(host) == 0,
           "the original folder is removed");
    one[0] = "C:/TRASH/LEFT.TXT";
    e = fs_trash_put_away(one, 1, NULL);
    expect(e == FS_ERR_HOME && fs_exists("C:/TRASH/LEFT.TXT"),
           "a missing original folder leaves the file in Trash");
    expect(trash_map_has("C:/TRASH/TRASH.MAP", "LEFT.TXT", "C:/GONE/LEFT.TXT"),
           "a missing original folder keeps the origin");

    write_file("C:/TRASH/PLAIN.TXT", "plain");
    one[0] = "C:/TRASH/PLAIN.TXT";
    e = fs_trash_put_away(one, 1, NULL);
    expect(e == FS_ERR_ORIGIN && fs_exists("C:/TRASH/PLAIN.TXT"),
           "a file with no origin stays in Trash");
    one[0] = "C:/BOX/COPY.TXT";
    e = fs_copy(one, 1, "C:/TRASH", 0, NULL);
    expect(e == 0 && fs_exists("C:/BOX/COPY.TXT") && fs_exists("C:/TRASH/COPY.TXT"),
           "a copy into Trash leaves the source");
    expect(!trash_map_has("C:/TRASH/TRASH.MAP", "COPY.TXT", "C:/BOX/COPY.TXT"),
           "a copy into Trash records no origin");
    one[0] = "C:/TRASH/COPY.TXT";
    e = fs_trash_put_away(one, 1, NULL);
    expect(e == FS_ERR_ORIGIN && fs_exists("C:/TRASH/COPY.TXT"),
           "Put Away refuses a copy that has no origin");

    one[0] = "C:/BOX/NOTE.TXT";
    e = fs_trash_move(one, 1, NULL);
    expect(e == 0 && fs_exists("C:/TRASH/NOTE.TXT"), "NOTE.TXT is in Trash again");
    e = fs_rename("C:/TRASH/NOTE.TXT", "MOVED.TXT");
    expect(e == 0 && fs_exists("C:/TRASH/MOVED.TXT") && !fs_exists("C:/TRASH/NOTE.TXT"),
           "rename inside Trash changes the file name");
    expect(trash_map_has("C:/TRASH/TRASH.MAP", "MOVED.TXT", "C:/BOX/NOTE.TXT")
               && !trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/BOX/NOTE.TXT"),
           "rename inside Trash updates the map key");
    one[0] = "C:/TRASH/MOVED.TXT";
    e = fs_trash_put_away(one, 1, NULL);
    expect(e == 0 && fs_exists("C:/BOX/NOTE.TXT") && !fs_exists("C:/TRASH/MOVED.TXT"),
           "Put Away restores the original name after a rename");

    one[0] = "C:/BOX/NOTE.TXT";
    e = fs_trash_move(one, 1, NULL);
    expect(e == 0 && trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/BOX/NOTE.TXT"),
           "NOTE.TXT returns to Trash");
    one[0] = "C:/TRASH/NOTE.TXT";
    e = fs_copy(one, 1, "C:/KEEP", 1, NULL);
    expect(e == 0 && fs_exists("C:/KEEP/NOTE.TXT") && !fs_exists("C:/TRASH/NOTE.TXT"),
           "moving a file out of Trash takes it out of the folder");
    expect(!trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/BOX/NOTE.TXT"),
           "moving out of Trash drops the map line");
    one[0] = "C:/OTHER/NOTE.TXT";
    e = fs_trash_move(one, 1, NULL);
    expect(e == 0 && fs_exists("C:/TRASH/NOTE.TXT")
               && trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/OTHER/NOTE.TXT")
               && !trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/BOX/NOTE.TXT"),
           "a later file does not inherit the old origin");

    one[0] = "C:/TRASH/NOTE.TXT";
    e = fs_delete(one, 1, NULL);
    expect(e == 0 && !fs_exists("C:/TRASH/NOTE.TXT")
               && !trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "C:/OTHER/NOTE.TXT"),
           "deleting a Trash file drops its map line");

    one[0] = "C:/HOLD/STAY.TXT";
    e = fs_trash_move(one, 1, NULL);
    expect(e == 0 && fs_exists("C:/TRASH/STAY.TXT"), "STAY.TXT is in Trash");
    before = fs_trash_count();
    one[0] = "C:/TRASH/STAY.TXT";
    e = fs_trash_move(one, 1, NULL);
    expect(e == 0 && fs_trash_count() == before && fs_exists("C:/TRASH/STAY.TXT")
               && !fs_exists("C:/HOLD/STAY.TXT"),
           "an item already in Trash stays where it is");

    one[0] = "C:/TRASH";
    e = fs_trash_move(one, 1, NULL);
    expect(e == FS_ERR_SELF && fs_is_dir("C:/TRASH") && fs_exists("C:/TRASH/STAY.TXT"),
           "the Trash folder cannot be thrown away");
    one[0] = "C:/";
    e = fs_trash_move(one, 1, NULL);
    expect(e == EINVAL && fs_is_dir("C:/") && fs_is_dir("C:/TRASH"),
           "a volume root cannot be thrown away");

    e = fs_trash_empty(NULL);
    expect(e == 0 && fs_is_dir("C:/TRASH") && !fs_exists("C:/TRASH/PLAIN.TXT")
               && !fs_exists("C:/TRASH/LEFT.TXT") && !fs_exists("C:/TRASH/STAY.TXT")
               && !fs_exists("C:/TRASH/COPY.TXT") && fs_trash_count() == 0
               && !trash_map_exists("C:/TRASH/TRASH.MAP")
               && !trash_map_exists("C:/TRASH.MAP"),
           "Empty Trash removes the children and the map");
    write_file("C:/TRASH/AGAIN.TXT", "a");
    expect(fs_rename("C:/TRASH/AGAIN.TXT", "TRASH.MAP") == EEXIST
               && fs_exists("C:/TRASH/AGAIN.TXT")
               && !trash_map_exists("C:/TRASH/TRASH.MAP"),
           "the map name stays reserved in Trash");
    expect(fs_mkdir("C:/TRASH", "TRASH.TMP") == EEXIST
               && !fs_exists("C:/TRASH/TRASH.TMP"),
           "New Folder cannot use the map's temporary name");
    one[0] = "C:/TRASH/AGAIN.TXT";
    expect(fs_delete(one, 1, NULL) == 0 && !fs_exists("C:/TRASH/AGAIN.TXT"),
           "remove the reserved-name probe");

    expect(plat_host_path("C:/TRASH", host, (int)sizeof(host)) == 0 && rmdir(host) == 0,
           "remove the empty Trash folder");
    write_file("C:/TRASH", "file");
    expect(fs_ensure_trash() == ENOTDIR, "a file named TRASH is not a folder");
    expect(unlink(host) == 0, "remove the file named TRASH");
    expect(fs_ensure_trash() == 0 && fs_is_dir("C:/TRASH"), "Trash is a folder again");

    {
        char drive[PLAT_PATH_N];
        char marker[PLAT_PATH_N];
        FILE *fp;
        const Volume *vd;
        const Volume *va;
        const Volume *ve;

        /* D: is already a CD-ROM (dosroot/D.CD). I: is a second hard disk. */
        snprintf(drive, sizeof(drive), "%s/I", plat_sandbox());
        expect(mkdir(drive, 0755) == 0 || errno == EEXIST, "create hard disk I");
        snprintf(drive, sizeof(drive), "%s/A", plat_sandbox());
        expect(mkdir(drive, 0755) == 0 || errno == EEXIST, "create floppy A");
        snprintf(drive, sizeof(drive), "%s/E", plat_sandbox());
        expect(mkdir(drive, 0755) == 0 || errno == EEXIST, "create CD-ROM E");
        snprintf(marker, sizeof(marker), "%s/E.CD", plat_sandbox());
        fp = fopen(marker, "wb");
        expect(fp != NULL, "mark E as a CD-ROM");
        if (fp != NULL) {
            fclose(fp);
        }
        expect(fs_refresh_volumes() >= 3, "refresh drives for Trash");
        vd = fs_volume_letter('I');
        va = fs_volume_letter('A');
        ve = fs_volume_letter('E');
        expect(vd != NULL && vd->drive == PLAT_DRIVE_HARD, "I is a hard disk");
        expect(fs_volume_letter('D') != NULL
                   && fs_volume_letter('D')->drive == PLAT_DRIVE_CDROM,
               "D stays a CD-ROM");
        expect(va != NULL && va->drive == PLAT_DRIVE_FLOPPY, "A is a floppy");
        expect(ve != NULL && ve->drive == PLAT_DRIVE_CDROM, "E is a CD-ROM");
        expect(fs_trash_for('I', path, (int)sizeof(path)) == 0
                   && strcmp(path, "I:/TRASH") == 0,
               "I Trash is at the root of I");
        expect(fs_trash_for('A', path, (int)sizeof(path)) != 0
                   && fs_trash_for('D', path, (int)sizeof(path)) != 0
                   && fs_trash_for('E', path, (int)sizeof(path)) != 0,
               "a floppy and a CD-ROM have no Trash path");
        expect(!fs_exists("I:/TRASH") && !fs_exists("A:/TRASH")
                   && !fs_exists("D:/TRASH") && !fs_exists("E:/TRASH"),
               "a hard disk has no Trash folder before a file is thrown away");

        make_dir("I:/BOX");
        write_file("I:/BOX/NOTE.TXT", "from-i");
        write_file("A:/FLOPPY.TXT", "from-a");
        write_file("D:/NOTE.TXT", "disc");
        one[0] = "I:/BOX/NOTE.TXT";
        e = fs_trash_move(one, 1, NULL);
        expect(e == 0 && fs_is_dir("I:/TRASH") && fs_exists("I:/TRASH/NOTE.TXT")
                   && !fs_exists("C:/TRASH/NOTE.TXT") && !fs_exists("I:/BOX/NOTE.TXT")
                   && !fs_exists("A:/TRASH") && !fs_exists("D:/TRASH")
                   && !fs_exists("E:/TRASH"),
               "a file on I moves into I Trash");
        expect(
            trash_map_has("I:/TRASH/TRASH.MAP", "NOTE.TXT", "I:/BOX/NOTE.TXT")
                && !trash_map_has("C:/TRASH/TRASH.MAP", "NOTE.TXT", "I:/BOX/NOTE.TXT")
                && !trash_map_exists("I:/TRASH.MAP")
                && !trash_map_exists("C:/TRASH.MAP"),
            "I records the origin on its own map");
        one[0] = "I:/TRASH/NOTE.TXT";
        e = fs_trash_put_away(one, 1, NULL);
        expect(e == 0 && fs_exists("I:/BOX/NOTE.TXT")
                   && !fs_exists("I:/TRASH/NOTE.TXT"),
               "Put Away restores a file onto its own disk");

        one[0] = "A:/FLOPPY.TXT";
        e = fs_trash_move(one, 1, NULL);
        expect(e == FS_ERR_NOTRASH && fs_exists("A:/FLOPPY.TXT")
                   && !fs_exists("A:/TRASH"),
               "a floppy file is not thrown away");
        one[0] = "D:/NOTE.TXT";
        e = fs_trash_move(one, 1, NULL);
        expect(e == FS_ERR_NOTRASH && fs_exists("D:/NOTE.TXT")
                   && !fs_exists("D:/TRASH"),
               "a file on a CD-ROM stays on the disc");
        one[0] = "E:/DISC.TXT";
        e = fs_trash_move(one, 1, NULL);
        expect(e == FS_ERR_NOTRASH && !fs_exists("E:/TRASH"),
               "a CD-ROM has no Trash folder");

        write_file("C:/BOX/SIDE.TXT", "from-c");
        write_file("I:/BOX/SIDE.TXT", "from-i2");
        two[0] = "C:/BOX/SIDE.TXT";
        two[1] = "I:/BOX/SIDE.TXT";
        e = fs_trash_move(two, 2, NULL);
        expect(e == 0 && fs_exists("C:/TRASH/SIDE.TXT")
                   && fs_exists("I:/TRASH/SIDE.TXT") && !fs_exists("C:/TRASH/I")
                   && !fs_exists("I:/TRASH/C"),
               "each file stays on the disk it came from");
        expect(fs_trash_count() == 2, "Trash count adds every hard disk");
        e = fs_trash_empty(NULL);
        expect(e == 0 && fs_is_dir("C:/TRASH") && fs_is_dir("I:/TRASH")
                   && !fs_exists("C:/TRASH/SIDE.TXT") && !fs_exists("I:/TRASH/SIDE.TXT")
                   && fs_trash_count() == 0 && !trash_map_exists("C:/TRASH/TRASH.MAP")
                   && !trash_map_exists("I:/TRASH/TRASH.MAP")
                   && !trash_map_exists("C:/TRASH.MAP")
                   && !trash_map_exists("I:/TRASH.MAP"),
               "Empty Trash clears every hard disk and leaves the folders");
    }
}

static void
test_dir_usage(void)
{
    char host[PLAT_PATH_N], linkhost[PLAT_PATH_N];
    char *zsrc[2];
    unsigned long bytes;
    int n, files, e;

    make_dir("C:/USAGE");
    n = -1;
    files = -1;
    bytes = 1;
    e = fs_dir_usage("C:/USAGE", &n, &bytes, &files);
    expect(e == 0 && n == 0 && files == 0 && bytes == 0ul,
           "empty folder is no items and no files");

    make_dir("C:/USAGE/ONLY");
    e = fs_dir_usage("C:/USAGE", &n, &bytes, &files);
    expect(e == 0 && n == 1 && files == 0 && bytes == 0ul,
           "a folder with no files reports no files");
    write_file("C:/USAGE/ZERO.TXT", "");
    e = fs_dir_usage("C:/USAGE", &n, &bytes, &files);
    expect(e == 0 && n == 2 && files == 1 && bytes == 0ul,
           "an empty file still counts as a file");

    write_file("C:/USAGE/A.TXT", "abcd");
    write_file("C:/USAGE/B.TXT", "xyz");
    make_dir("C:/USAGE/SUB");
    write_file("C:/USAGE/SUB/C.TXT", "hello");
    make_dir("C:/USAGE/EMPTY");
    e = fs_dir_usage("C:/USAGE", &n, &bytes, &files);
    expect(e == 0 && n == 6 && files == 4 && bytes == 12ul,
           "folder total counts its items and nested file bytes");
    e = fs_dir_usage("C:/USAGE/SUB", &n, &bytes, &files);
    expect(e == 0 && n == 1 && files == 1 && bytes == 5ul,
           "a nested folder reports its own total");
    e = fs_dir_usage("C:/USAGE/EMPTY", &n, &bytes, &files);
    expect(e == 0 && n == 0 && files == 0 && bytes == 0ul,
           "an empty nested folder is zero");

    n = 7;
    files = 3;
    bytes = 9;
    e = fs_dir_usage("C:/NO-SUCH-USAGE", &n, &bytes, &files);
    expect(e != 0 && n == 0 && files == 0 && bytes == 0ul,
           "a missing folder keeps a zero total");

    make_dir("C:/USAGECY");
    write_file("C:/USAGECY/A.TXT", "ab");
    expect(plat_host_path("C:/USAGECY", host, (int)sizeof(host)) == 0,
           "cycle folder host path");
    expect(plat_host_path("C:/USAGECY/LOOP", linkhost, (int)sizeof(linkhost)) == 0,
           "cycle link host path");
    expect(symlink(host, linkhost) == 0, "folder link");
    e = fs_dir_usage("C:/USAGECY", &n, &bytes, &files);
    expect(e == 0 && n == 2 && files == 1 && bytes == 2ul,
           "a folder link is not added twice");

    make_dir("C:/USAGEZIP");
    make_dir("C:/USAGEZIP/SUB");
    write_file("C:/USAGEZIP/NOTE.TXT", "hello");
    write_file("C:/USAGEZIP/SUB/IN.TXT", "abcdef");
    zsrc[0] = "C:/USAGEZIP/NOTE.TXT";
    zsrc[1] = "C:/USAGEZIP/SUB";
    expect(fs_zip_compress_at(zsrc, 2, "C:/USAGEZIP/PACK.ZIP", 1, NULL) == 0,
           "usage archive");
    e = fs_dir_usage("C:/USAGEZIP/PACK.ZIP", &n, &bytes, &files);
    expect(e == 0 && n == 2 && files == 2 && bytes == 11ul,
           "zip total includes nested files");
    e = fs_dir_usage("C:/USAGEZIP/PACK.ZIP/SUB", &n, &bytes, &files);
    expect(e == 0 && n == 1 && files == 1 && bytes == 6ul,
           "zip subfolder total is its files");
}

static int
replace_description(void *ctx, const char *path)
{
    expect(!strcmp(path, "C:/DCOPY/NEW.TXT"), "confirm actual destination");
    return *(int *)ctx;
}

static void
test_descriptions(void)
{
    FsDescription d, old;
    char host[PLAT_PATH_N], data[DESC_LIMIT + 1];
    const char *item = "C:/DESC/Trip notes.txt";
    const char *side = "C:/DESC/descript.ion";
    int attrs;
    FILE *f;

    expect(fs_mkdir("C:/", "DESC") == 0, "comment folder");
    write_file(item, "file");
    expect(!desc_load(item, &d) && d.editable && !d.present, "new comment");
    expect(!desc_save(item, &d, "One\nTwo C:\\new\n"), "save multiline");
    plat_host_path("C:/DESC/DESCRIPT.ION", host, sizeof(host));
    expect(!plat_get_attrs(host, &attrs) && (attrs & PLAT_ATTR_HIDDEN),
           "hidden on creation");
    f = fopen(host, "rb");
    if (f) {
        data[fread(data, 1, DESC_LIMIT, f)] = 0;
        fclose(f);
        expect(!strcmp(data, "\"Trip notes.txt\" One\\nTwo C:\\\\new\\n\004\302\r\n"),
               "TC bytes");
    }
    expect(!desc_load(item, &d) && !strcmp(d.text, "One\nTwo C:\\new\n"), "decode TC");
    expect(!desc_save(item, &d, "") && access(host, F_OK) != 0, "remove last row");
    write_file(side,
               "X foo\r\"TRIP NOTES.TXT\" C:\\new\004Adata\004Bmore\nZ z\032tail");
    expect(!desc_load(item, &d) && !strcmp(d.text, "C:\\new"), "literal path");
    old = d;
    expect(!desc_save(item, &d, "changed"), "update with extensions");
    expect(desc_save(item, &old, "stale") != 0, "reject stale write");
    expect(!desc_save(item, &d, ""), "clear text");
    plat_host_path(side, host, sizeof(host));
    f = fopen(host, "rb");
    expect(f != NULL, "keep foreign data");
    if (f) {
        data[fread(data, 1, DESC_LIMIT, f)] = 0;
        fclose(f);
        expect(!strcmp(data,
                       "X foo\r\"TRIP NOTES.TXT\" \004Adata\004Bmore\r\nZ z\032tail"),
               "preserve other bytes");
    }
    memset(data, 'a', sizeof(data));
    data[DESC_LIMIT] = 0;
    expect(desc_save(item, &d, data) != 0, "reject oversized comment");
    expect(!desc_save(item, &d, "retry"), "retry after overflow");
    expect(!fs_rename(item, "NEW.TXT") && !desc_load("C:/DESC/NEW.TXT", &d)
               && !strcmp(d.text, "retry"),
           "rename comment");
    {
        char *src = "C:/DESC/NEW.TXT", *copy = "C:/DCOPY/NEW.TXT";
        char *folder = "C:/DESC";
        const char *notes = "C:/DCOPY/DESCRIPT.ION";
        int max = DESC_LIMIT - 2 - 8, allow = 0;
        FsHooks hooks = {0};

        make_dir("C:/DCOPY");
        write_file(notes, "OTHER one\r\n");
        expect(
            !fs_copy(&src, 1, "C:/DCOPY", 0, NULL)
                && file_is(notes, "OTHER one\r\nNEW.TXT retry\004Adata\004Bmore\r\n"),
            "copy appends comment and extensions");
        hooks.ctx = &allow;
        hooks.replace_description = replace_description;
        write_file(copy, "old file");
        write_file(notes, "OTHER one\r\nNEW.TXT old comment\r\n");
        expect(fs_copy(&src, 1, "C:/DCOPY", 0, &hooks) == FS_ERR_CANCEL
                   && file_is(copy, "old file")
                   && file_is(notes, "OTHER one\r\nNEW.TXT old comment\r\n"),
               "declining replacement preserves the destination and its comment");
        allow = 1;
        expect(
            !fs_copy(&src, 1, "C:/DCOPY", 0, &hooks) && file_is(copy, "file")
                && file_is(notes, "OTHER one\r\nNEW.TXT retry\004Adata\004Bmore\r\n"),
            "confirmed replacement carries extensions");
        expect(!fs_delete(&copy, 1, NULL) && file_is(notes, "OTHER one\r\n"),
               "delete removes only the target record");
        expect(!fs_copy(&folder, 1, "C:/DCOPY", 0, NULL)
                   && file_is("C:/DCOPY/DESC/descript.ion",
                              "X foo\rNEW.TXT retry\004Adata\004Bmore\r\nZ z\032tail")
                   && !desc_load("C:/DCOPY/DESC/NEW.TXT", &d)
                   && !strcmp(d.text, "retry"),
               "folder copy includes descriptions");
        write_file("C:/DCOPY/NEW.TXT", "x");
        expect(!desc_load(copy, &d), "load second item");
        data[max] = 0;
        expect(!desc_save(copy, &d, data), "4096 byte record");
        data[max] = 'a';
        data[max + 1] = 0;
        expect(desc_save(copy, &d, data) == EFBIG, "4097 byte record rejected");
        expect(!desc_save(copy, &d, "ok"), "shorten after rejection");
        plat_host_path(notes, host, sizeof(host));
        expect(!plat_get_attrs(host, &attrs) && !(attrs & PLAT_ATTR_HIDDEN),
               "leave unhidden sidecar visible");
        expect(!plat_set_readonly(host, 1) && desc_save(copy, &d, "no") == EACCES,
               "write protection after open");
        expect(!plat_set_readonly(host, 0) && !desc_save(copy, &d, "yes"),
               "retry after unlocking");
        write_file(notes, "NEW.TXT a\nnew.txt b");
        expect(desc_load(copy, &d) == EEXIST, "duplicate rows refused");
        write_file(notes, "\357\273\277NEW.TXT One\\nTwo\004\303\202");
        expect(!desc_load(copy, &d) && !d.editable && !strcmp(d.text, "One\nTwo"),
               "UTF-8 BOM multiline is read only");
    }
}

int
main(void)
{
    char tmpl[64];
    char *dir;
    char created[16], dup[16], dest[64];
    char *srcs[2];
    int e;
    FolderModel *m;

    strcpy(tmpl, "/tmp/finder-fstest-XXXXXX");
    dir = mkdtemp(tmpl);
    if (dir == NULL) {
        perror("mkdtemp");
        return 1;
    }
    if (chdir(dir) != 0) {
        perror("chdir");
        return 1;
    }

    expect(plat_init_ex("dosroot") == 0, "plat_init_ex");
    /* The install guide sits beside the program. Creating DESKTOP must not copy it. */
    write_file("C:/README.TXT", "Read me\r\n");
    test_model_storage();
    test_descriptions();
    expect(fs_refresh_volumes() >= 1, "volumes");
    expect(fs_volume_letter('C') != NULL, "volume C");
    {
        const Volume *vc;
        char lab[16];
        vc = fs_volume_letter('C');
        expect(vc != NULL && strcmp(vc->label, "MS-DOS") == 0, "C label from drive");
        expect(vc != NULL && vc->media == 1 && vc->total_k > 0,
               "hard disk size is read at scan");
        expect(plat_volume_label('C', lab, (int)sizeof(lab)) == 0
                   && strcmp(lab, "MS-DOS") == 0,
               "plat C.VOL MS-DOS");
    }
    {
        char apath[PLAT_PATH_N];
        char lab[16];
        FILE *fp;
        const Volume *va;
        FolderModel *ma;
        FolderModel *miss;
        FolderEntry ents[4];
        int nlist;

        expect(plat_host_path("A:/", apath, (int)sizeof(apath)) == 0, "A host path");
        mkdir(apath, 0755);
        fp = fopen("dosroot/A.VOL", "wb");
        expect(fp != NULL, "write A.VOL");
        if (fp != NULL) {
            fputs("ONE\n", fp);
            fclose(fp);
        }
        expect(fs_refresh_volumes() >= 1 && fs_volume_letter('A') != NULL
                   && fs_volume_letter('A')->drive == PLAT_DRIVE_FLOPPY,
               "volume A is a floppy");
        va = fs_volume_letter('A');
        expect(va != NULL && va->media == 0 && va->label[0] == '\0' && va->total_k == 0
                   && va->free_k == 0,
               "floppy scan leaves size and label empty");
        expect(plat_volume_label('A', lab, (int)sizeof(lab)) == 0
                   && strcmp(lab, "ONE") == 0,
               "A.VOL is readable and the scan did not copy it");
        expect(fs_list_dir("A:/", ents, 4, &nlist) == 0,
               "list A without reading its size");
        va = fs_volume_letter('A');
        expect(va != NULL && va->media == 0, "listing alone does not read floppy size");
        expect(fs_volume_mount('A') == 0, "Get Info lists the floppy");
        va = fs_volume_letter('A');
        expect(va != NULL && va->media == 1 && strcmp(va->label, "ONE") == 0
                   && va->total_k > 0 && va->free_k > 0,
               "Get Info stores floppy size and label");
        ma = fs_model_acquire("A:/");
        va = fs_volume_letter('A');
        expect(ma != NULL && va != NULL && va->media == 1
                   && strcmp(va->label, "ONE") == 0 && va->total_k > 0
                   && ma->disk_total_k == va->total_k && ma->disk_free_k == va->free_k,
               "opening A reads size and label");
        fp = fopen("dosroot/A.VOL", "wb");
        if (fp != NULL) {
            fputs("TWO\n", fp);
            fclose(fp);
        }
        expect(fs_refresh_volumes() >= 1, "refresh after A label change");
        va = fs_volume_letter('A');
        expect(va != NULL && va->media == 1 && strcmp(va->label, "ONE") == 0,
               "scan keeps the floppy label already read");
        expect(fs_model_reload(ma) == 0, "reopen A");
        va = fs_volume_letter('A');
        expect(va != NULL && va->media == 1 && strcmp(va->label, "TWO") == 0
                   && ma->disk_total_k == va->total_k,
               "a later open refreshes the floppy label");
        miss = fs_model_acquire("A:/NOSUCH");
        va = fs_volume_letter('A');
        expect(miss != NULL && va != NULL && va->media == 1
                   && strcmp(va->label, "TWO") == 0,
               "a missing folder does not clear the disc");
        fs_model_release(miss);
        {
            FsDescription d;
            char *path = "A:/FLOPPY.TXT";

            write_file(path, "file");
            expect(!desc_load(path, &d) && d.editable && !desc_save(path, &d, "floppy"),
                   "floppy comments are writable");
            expect(!rename("dosroot/A", "dosroot/OLD") && !mkdir("dosroot/A", 0755),
                   "swap floppy");
            write_file(path, "file");
            expect(desc_save(path, &d, "wrong disk") == EBUSY
                       && !fs_exists("A:/DESCRIPT.ION"),
                   "swapped floppy blocks save");
            expect(!fs_delete(&path, 1, NULL) && !rmdir(apath)
                       && !rename("dosroot/OLD", "dosroot/A")
                       && !fs_delete(&path, 1, NULL),
                   "clear floppy fixture");
        }
        expect(rmdir(apath) == 0, "remove floppy root");
        expect(fs_model_reload(ma) != 0, "open with no floppy media fails");
        va = fs_volume_letter('A');
        expect(va != NULL && va->media == 0 && va->label[0] == '\0' && va->total_k == 0
                   && va->free_k == 0,
               "no media clears the floppy size and label");
        expect(fs_volume_mount('A') != 0, "Get Info with no floppy fails");
        va = fs_volume_letter('A');
        expect(va != NULL && va->media == 0 && va->total_k == 0 && va->free_k == 0,
               "failed Get Info leaves the floppy empty");
        fs_model_release(ma);
    }
    expect(fs_volume_letter('C') != NULL
               && fs_volume_letter('C')->drive == PLAT_DRIVE_HARD,
           "C is a hard disk");
    {
        char dpath[PLAT_PATH_N];
        char sub[PLAT_PATH_N];
        char lab[16];
        FILE *fp;
        const Volume *vd;
        FolderModel *md;
        FolderEntry dents[8];
        const FolderEntry *ent;
        const FolderEntry *file;
        int nlist;
        if (plat_host_path("D:/", dpath, (int)sizeof(dpath)) == 0) {
            mkdir(dpath, 0755);
        }
        fp = fopen("dosroot/D.CD", "wb");
        expect(fp != NULL, "write D.CD");
        if (fp != NULL) {
            fclose(fp);
        }
        fp = fopen("dosroot/D.VOL", "wb");
        expect(fp != NULL, "write D.VOL");
        if (fp != NULL) {
            fputs("DISC\n", fp);
            fclose(fp);
        }
        if (plat_host_path("D:/SUB", sub, (int)sizeof(sub)) == 0) {
            mkdir(sub, 0755);
        }
        write_file("D:/NOTE.TXT", "disc");
        expect(fs_refresh_volumes() >= 1, "volumes after D.CD");
        vd = fs_volume_letter('D');
        expect(vd != NULL && vd->drive == PLAT_DRIVE_CDROM, "D.CD is a CD-ROM");
        {
            FsDescription d;

            expect(!desc_load("D:/NOTE.TXT", &d) && !d.present && !d.editable,
                   "no CD comment without index");
            write_file("D:/Descript.ion", "SUB Folder");
            expect(!desc_load("D:/NOTE.TXT", &d) && d.present && !d.editable
                       && !*d.text,
                   "unmatched CD comment is blank");
            expect(!desc_load("D:/SUB", &d) && !strcmp(d.text, "Folder") && !d.editable
                       && desc_save("D:/SUB", &d, "changed") == EACCES,
                   "read-only CD folder comment");
            unlink("dosroot/D/Descript.ion");
        }
        expect(fs_list_dir("D:/", dents, 8, &nlist) == 0, "list the CD-ROM");
        file = find_listed(dents, nlist, "NOTE.TXT");
        ent = find_listed(dents, nlist, "SUB");
        expect(file != NULL && (file->attr & FS_ATTR_DIR) == 0
                   && (file->attr & FS_ATTR_RDONLY) == 0,
               "a file on a CD-ROM has no lock bit");
        expect(ent != NULL && (ent->attr & FS_ATTR_DIR) != 0
                   && (ent->attr & FS_ATTR_RDONLY) != 0 && access(sub, W_OK) == 0,
               "a folder on a CD-ROM is read-only");
        expect(vd != NULL && vd->media == 0 && vd->label[0] == '\0' && vd->total_k == 0,
               "CD-ROM scan leaves size and label empty");
        expect(plat_volume_label('D', lab, (int)sizeof(lab)) == 0
                   && strcmp(lab, "DISC") == 0,
               "D.VOL is readable and the scan did not copy it");
        md = fs_model_acquire("D:/");
        vd = fs_volume_letter('D');
        expect(md != NULL && vd != NULL && vd->media == 1
                   && strcmp(vd->label, "DISC") == 0 && vd->total_k > 0
                   && md->disk_total_k == vd->total_k,
               "opening D reads the CD-ROM size and label");
        fs_model_release(md);
        expect(plat_eject('C') != 0, "hard disk does not eject");
        expect(plat_eject('D') == 0, "eject CD");
        expect(fs_refresh_volumes() >= 1, "volumes after eject");
        expect(fs_volume_letter('D') != NULL, "tray open keeps CD drive listed");
        expect(plat_eject('D') == 0, "tray open can be requested again");
        expect(fs_volume_letter('C') != NULL, "C remains after eject");
    }

    e = plat_host_path("C:/../../etc/passwd", dest, (int)sizeof(dest));
    expect(e == PLAT_ERR_SANDBOX || e == FS_ERR_SANDBOX, "reject .. escape");

    e = plat_host_path("C:/SYSTOOLS/../../etc/passwd", dest, (int)sizeof(dest));
    expect(e == PLAT_ERR_SANDBOX || e == FS_ERR_SANDBOX, "reject nested ..");

    expect(fs_is_dir("C:/SYSTOOLS"), "SYSTOOLS exists");
    expect(fs_exists("C:/README.TXT"), "README.TXT exists");

    {
        char inst[FS_PATH_N], desk[FS_PATH_N];
        FolderEntry ents[16];
        int nlist;

        expect(plat_install_dir(inst, (int)sizeof(inst)) == 0
                   && strcmp(inst, "C:/") == 0,
               "install dir C:/");
        expect(fs_desktop_path(desk, (int)sizeof(desk)) == 0
                   && strcmp(desk, "C:/DESKTOP") == 0,
               "desktop path");
        expect(fs_ensure_desktop() == 0, "ensure desktop");
        expect(fs_is_dir("C:/DESKTOP"), "DESKTOP is dir");
        expect(!fs_exists("C:/DESKTOP/README.TXT"), "readme stays off the desktop");
        expect(!fs_exists("C:/DESKTOP/WELCOME.TXT"), "welcome is not seeded");
        expect(fs_list_dir("C:/DESKTOP", ents, 16, &nlist) == 0 && nlist == 0,
               "new desktop is empty");
        expect(fs_exists("C:/README.TXT"), "readme stays in the install dir");
        expect(fs_ensure_desktop() == 0, "ensure desktop again");
        expect(!fs_exists("C:/DESKTOP/README.TXT"), "readme is still not copied");
        write_file("C:/DESKTOP/NOTE.TXT", "desk");
        expect(fs_list_dir("C:/DESKTOP", ents, 16, &nlist) == 0 && nlist >= 1,
               "list desktop after copy");
    }

    {
        char name[FS_NAME_N], other[FS_NAME_N], path[FS_PATH_N];
        char target[FS_PATH_N], copy[FS_PATH_N], dupname[FS_NAME_N];
        FolderEntry entries[4];
        FolderModel *long_model;
        char *one[1];
        int count;
        const char *bad[] = {"",    ".",   "..",   "a.",  "a ",  "a/b", "a\\b", "a:b",
                             "a*b", "a?b", "a\"b", "a<b", "a>b", "a|b", "a\tb"};
        int j;

        g_dos_paths = 1;
        write_file("C:/Long filename.TXT", "exact saved name");
        expect(file_is("C:/Long filename.TXT", "exact saved name")
                   && !fs_exists("C:/Long filenam"),
               "DOS save writes the full filename, never its twelve-byte prefix");
        expect(fs_mkdir("C:/", "Long filename tests") == 0,
               "create LFN folder with spaces");
        memset(name, 'a', 100);
        strcpy(name + 100, " first.txt");
        strcpy(other, name);
        strcpy(other + 100, " second.txt");
        fs_join(path, sizeof(path), "C:/Long filename tests", name);
        fs_join(target, sizeof(target), "C:/Long filename tests", other);
        write_file(path, "full long contents");
        write_file(target, "other");
        count = 0;
        expect(fs_list_dir("C:/Long filename tests", entries, 4, &count) == 0
                   && count == 2,
               "list names distinct beyond 31 and 63 bytes");
        expect((strcmp(entries[0].label, name) == 0
                && strcmp(entries[1].label, other) == 0)
                   || (strcmp(entries[1].label, name) == 0
                       && strcmp(entries[0].label, other) == 0),
               "listing preserves both complete names");
        expect(fs_rename(path, other) == EEXIST,
               "LFN rename detects existing full name");
        expect(
            fs_duplicate_name("C:/Long filename tests", name, dupname, sizeof(dupname))
                    == 0
                && strstr(dupname, " first (1).txt") != NULL,
            "LFN duplicate preserves stem and extension");
        fs_join(copy, sizeof(copy), "C:/Long filename tests", dupname);
        write_file(copy, "occupied");
        expect(
            fs_duplicate_name("C:/Long filename tests", name, dupname, sizeof(dupname))
                    == 0
                && strstr(dupname, " first (2).txt") != NULL,
            "LFN duplicate skips collisions");
        expect(fs_mkdir("C:/", "Long copy destination") == 0, "LFN copy destination");
        one[0] = path;
        expect(fs_copy(one, 1, "C:/Long copy destination", 0, NULL) == 0,
               "copy full long name");
        fs_join(copy, sizeof(copy), "C:/Long copy destination", name);
        expect(fs_exists(copy), "copied long name exists");
        expect(fs_rename(copy, other) == 0, "rename full long name");
        fs_join(copy, sizeof(copy), "C:/Long copy destination", other);
        one[0] = copy;
        expect(fs_delete(one, 1, NULL) == 0 && !fs_exists(copy),
               "delete full long name");
        expect(fs_copy(one, 1, "C:/", 0, NULL) != 0,
               "missing long source reports error");
        one[0] = target;
        expect(fs_copy(one, 1, "C:/Long copy destination", 1, NULL) == 0
                   && !fs_exists(target),
               "move full long name");
        for (j = 0; j < (int)(sizeof(bad) / sizeof(bad[0])); j++) {
            expect(!fs_valid_name("C:/", bad[j])
                       && fs_mkdir("C:/", bad[j]) == FS_ERR_BADNAME,
                   "reject illegal LFN component");
        }
        memset(name, 'b', 255);
        name[255] = '\0';
        expect(fs_valid_name("C:/", name), "255-byte component fits at drive root");
        expect(fs_mkdir("C:/", name) == 0, "create maximum-length LFN on host");
        fs_join(path, sizeof(path), "C:/", name);
        long_model = fs_model_acquire(path);
        expect(long_model != NULL && strcmp(long_model->path, path) == 0,
               "folder model preserves maximum component in its path");
        fs_model_release(long_model);
        expect(!fs_valid_name("C:/LONG", name), "reject joined path overflow");
        expect(fs_duplicate_name("C:/", name, dupname, sizeof(dupname)) == 0
                   && strlen(dupname) == 255,
               "duplicate shortens stem only to fit limit");
        expect(fs_duplicate_candidate("C:/", name, 10, dupname, sizeof(dupname)) == 0
                   && strlen(dupname) == 255 && strcmp(dupname + 250, " (10)") == 0,
               "LFN duplicate accounts for two-digit suffix at component limit");
        expect(fs_duplicate_candidate("C:/", name, 999, dupname, sizeof(dupname)) == 0
                   && strlen(dupname) == 255 && strcmp(dupname + 249, " (999)") == 0,
               "LFN duplicate accounts for three-digit suffix at component limit");
        expect(fs_duplicate_candidate("C:/", "Long filename.TXT", 1, dupname,
                                      sizeof(dupname))
                       == 0
                   && strcmp(dupname, "Long filename (1).TXT") == 0,
               "LFN duplicate adds parenthesized number before extension");
        expect(fs_duplicate_candidate("C:/", "Long folder name", 2, dupname,
                                      sizeof(dupname))
                       == 0
                   && strcmp(dupname, "Long folder name (2)") == 0,
               "LFN duplicate without extension adds parenthesized number");
        expect(fs_duplicate_candidate("C:/", "Long filename.TXT", 10, dupname, 10)
                   == ENAMETOOLONG,
               "LFN duplicate refuses a small output buffer");
        expect(fs_valid_name("C:/", "caf\303\251.txt"),
               "Linux LFN validation accepts UTF-8 bytes");
        expect(fs_mkdir("C:/", "X") == 0, "create path-limit parent");
        memset(name, 'p', 254);
        name[254] = '\0';
        expect(fs_valid_name("C:/X", name) && fs_mkdir("C:/X", name) == 0,
               "259-character joined path fits exactly");
        name[254] = 'p';
        name[255] = '\0';
        expect(!fs_valid_name("C:/X", name) && fs_mkdir("C:/X", name) == FS_ERR_BADNAME,
               "260-character joined path is rejected without truncation");
        g_component_limit = 20;
        expect(!fs_valid_name("C:/", name), "respect volume component limit");
        g_component_limit = 255;
        g_path_limit = 30;
        expect(!fs_valid_name("C:/Long filename tests", "another long name"),
               "respect volume path limit");
        g_path_limit = 260;
        g_short_names = 1;
        expect(!fs_valid_name("C:/", "Long name.txt")
                   && fs_valid_name("C:/", "SHORT.TXT"),
               "no-LFN volume retains 8.3 validation");
        expect(fs_valid_name("D:/", "Long name.txt"),
               "LFN capability is per destination");
        expect(fs_mkdir("C:/", "Long name") == FS_ERR_BADNAME,
               "no-LFN mkdir rejects long name");
        expect(fs_rename("C:/NEWFOLDR", "Long name") == FS_ERR_BADNAME,
               "no-LFN rename rejects long name before touching disk");
        expect(fs_duplicate_name("C:/", "SHORT.TXT", dupname, sizeof(dupname)) == 0
                   && strcmp(dupname, "SHORT.001") == 0,
               "no-LFN duplicate keeps NAME.001");
        g_short_names = 0;
        {
            char loghost[PLAT_PATH_N], logged[4096];
            FILE *fp;
            size_t nr;

            plat_log_open("LFN.LOG");
            expect(fs_mkdir("C:/", "Logged long folder") == 0, "logged LFN mkdir");
            expect(fs_rename("C:/Logged long folder", "Renamed logged folder") == 0,
                   "logged LFN rename");
            expect(fs_rename("C:/Renamed logged folder", "bad?") == FS_ERR_BADNAME,
                   "logging preserves failed rename");
            plat_log_close();
            plat_host_path("C:/LFN.LOG", loghost, sizeof(loghost));
            fp = fopen(loghost, "rb");
            nr = fp != NULL ? fread(logged, 1, sizeof(logged) - 1, fp) : 0;
            logged[nr] = '\0';
            if (fp != NULL) {
                fclose(fp);
            }
            expect(
                strstr(logged, "New folder: C:/ / Logged long folder") != NULL
                    && strstr(logged,
                              "Rename: C:/Logged long folder -> Renamed logged folder")
                           != NULL
                    && strstr(logged, "error 1004") != NULL
                    && strstr(logged, "error 0 (ok) (") != NULL,
                "LFN logs contain paths, results, numeric error and elapsed time");
        }
    }

    g_dos_paths = 0;

    e = fs_mkdir_newfolder("C:/", created, (int)sizeof(created));
    expect(e == 0, "mkdir NEWFOLDR");
    expect(strcmp(created, "NEWFOLDR") == 0, "name NEWFOLDR");
    expect(fs_is_dir("C:/NEWFOLDR"), "NEWFOLDR is dir");

    e = fs_mkdir_newfolder("C:/", created, (int)sizeof(created));
    expect(e == 0 && strcmp(created, "NEWFOLD1") == 0, "second folder NEWFOLD1");

    e = fs_mkdir("C:/", "NAMED");
    expect(e == 0 && fs_is_dir("C:/NAMED"), "mkdir named folder");
    e = fs_mkdir("C:/", "named");
    expect(e == EEXIST && fs_is_dir("C:/NAMED") && !fs_is_dir("C:/named"),
           "mkdir rejects the same name in another case");
    e = fs_mkdir("C:/", "NAMED");
    expect(e == EEXIST && fs_is_dir("C:/NAMED"), "mkdir does not replace");
    e = fs_mkdir("C:/", "");
    expect(e == FS_ERR_BADNAME, "mkdir rejects empty name");
    e = fs_mkdir("C:/", "BAD*NAME");
    expect(e == FS_ERR_BADNAME && !fs_exists("C:/BAD*NAME"),
           "mkdir rejects invalid name");
    write_file("C:/TAKEN.TXT", "x");
    e = fs_mkdir("C:/", "TAKEN.TXT");
    expect(e == EEXIST && !fs_is_dir("C:/TAKEN.TXT"),
           "mkdir rejects an existing file name");
    expect(!fs_exists("C:/NEWFOLD2"), "named mkdir does not invent NEWFOLD2");

    write_file("C:/A.TXT", "hello");
    e = fs_duplicate_name("C:/", "A.TXT", dup, (int)sizeof(dup));
    expect(e == 0 && strcmp(dup, "A (1).TXT") == 0, "LFN duplicate name A (1).TXT");
    {
        char *nm[1];

        srcs[0] = "C:/A.TXT";
        nm[0] = "A/B";
        e = fs_copy_as(srcs, 1, "C:/", nm, 0, NULL);
        expect(e == FS_ERR_BADNAME && !fs_exists("C:/A/B"),
               "copy-as rejects a slash in the name");
        nm[0] = "A.TXT";
        e = fs_copy_as(srcs, 1, "C:/", nm, 0, NULL);
        expect(e == FS_ERR_SELF && fs_exists("C:/A.TXT"),
               "copy-as onto the same path is refused");
        nm[0] = dup;
        e = fs_copy_as(srcs, 1, "C:/", nm, 0, NULL);
        expect(e == 0 && fs_exists("C:/A (1).TXT") && fs_exists("C:/A.TXT"),
               "copy-as keeps the source and writes the new name");
        srcs[0] = "C:/NEWFOLD1";
        nm[0] = "NF.001";
        e = fs_copy_as(srcs, 1, "C:/", nm, 0, NULL);
        expect(e == 0 && fs_is_dir("C:/NF.001") && fs_is_dir("C:/NEWFOLD1"),
               "copy-as a folder beside itself");
        srcs[0] = "C:/NEWFOLDR";
        nm[0] = "X.001";
        e = fs_copy_as(srcs, 1, "C:/NEWFOLDR", nm, 0, NULL);
        expect(e == FS_ERR_SELF && !fs_exists("C:/NEWFOLDR/X.001"),
               "copy-as into the folder itself is refused");
    }
    srcs[0] = "C:/A.TXT";
    e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, NULL);
    expect(e == 0, "copy A.TXT into NEWFOLDR");
    expect(fs_exists("C:/NEWFOLDR/A.TXT"), "copied file exists");
    expect(fs_exists("C:/A.TXT"), "source remains after copy");

    /* empty dir copy */
    srcs[0] = "C:/NEWFOLD1";
    e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, NULL);
    expect(e == 0, "copy empty dir");
    expect(fs_is_dir("C:/NEWFOLDR/NEWFOLD1"), "empty dir arrived");

    srcs[0] = "C:/NEWFOLDR/A.TXT";
    e = fs_delete(srcs, 1, NULL);
    expect(e == 0 && !fs_exists("C:/NEWFOLDR/A.TXT"), "delete file");

    m = fs_model_acquire("C:/");
    expect(m != NULL && m->listing.n >= 2, "list C:/");
    fs_model_release(m);

    expect(fs_valid_83("A.TXT") && fs_valid_83("NEWFOLDR") && fs_valid_83("HELLO.C"),
           "valid 8.3 names");
    expect(!fs_valid_83("") && !fs_valid_83("ABCDEFGHI") && !fs_valid_83("A.BCDE")
               && !fs_valid_83("A.") && !fs_valid_83(".A") && !fs_valid_83("A B")
               && !fs_valid_83("A/B"),
           "reject bad 8.3 names");

    e = fs_rename("C:/A.TXT", "B.TXT");
    expect(e == 0 && fs_exists("C:/B.TXT") && !fs_exists("C:/A.TXT"),
           "rename file A.TXT to B.TXT");
    e = fs_rename("C:/B.TXT", "NEWFOLDR");
    expect(e == EEXIST, "rename onto existing name fails");
    e = fs_rename("C:/B.TXT", "not?valid");
    expect(e == FS_ERR_BADNAME, "rename rejects invalid name");
    e = fs_rename("C:/NEWFOLD1", "RENAMED");
    expect(e == 0 && fs_is_dir("C:/RENAMED") && !fs_is_dir("C:/NEWFOLD1"),
           "rename folder");

    srcs[0] = "C:/NEWFOLDR";
    e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, NULL);
    expect(e == FS_ERR_SELF, "copy into self");

    {
        FsHooks h;
        char *two[2];

        make_dir("C:/TREE");
        make_dir("C:/TREE/SUB");
        write_file("C:/TREE/A.TXT", "hello");
        write_file("C:/TREE/SUB/B.TXT", "xy");
        make_dir("C:/CANCELME");
        write_file("C:/CANCELME/F.TXT", "z");

        hook_reset(0, 0);
        h = test_hooks();
        srcs[0] = "C:/TREE";
        e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, &h);
        expect(e == 0, "discovering copy of tree");
        expect(g_disc_calls == 5 && g_files == 2 && g_dirs == 2,
               "discover counts files and folders");
        expect(g_bad_order == 0 && g_begin_calls == 1 && g_end_calls == 1
                   && g_end_before_begin == 0,
               "discover then determinate copy");
        expect(strcmp(g_title, "Copy") == 0 && g_begin_total == 7,
               "copy title and byte total");
        expect(g_disc_with_path == 4 && g_saw_tree && g_saw_tree_file,
               "discover reports each path");
        expect(g_upd_both >= 1 && strstr(g_upd_dest, "/NEWFOLDR/") != NULL
                   && g_upd_src[0] != '\0',
               "copy reports source and destination");
        expect(fs_exists("C:/NEWFOLDR/TREE/A.TXT")
                   && fs_exists("C:/NEWFOLDR/TREE/SUB/B.TXT")
                   && fs_exists("C:/TREE/A.TXT"),
               "tree copied, source remains");

        hook_reset(0, 0);
        h = test_hooks();
        e = fs_copy(srcs, 1, "C:/TREE", 0, &h);
        expect(e == FS_ERR_SELF && g_disc_calls == 0 && g_begin_calls == 0
                   && g_end_calls == 0,
               "self-copy never opens progress");

        hook_reset(0, 0);
        h = test_hooks();
        two[0] = "C:/B.TXT";
        two[1] = "C:/NEWFOLDR";
        e = fs_copy(two, 2, "C:/NEWFOLDR", 0, &h);
        expect(e == FS_ERR_SELF && g_begin_calls == 0 && g_end_calls == 1
                   && g_end_before_begin == 1,
               "later self-copy closes progress");
        expect(!fs_exists("C:/NEWFOLDR/B.TXT"), "self-copy copied nothing");

        hook_reset(1, 0);
        h = test_hooks();
        srcs[0] = "C:/CANCELME";
        e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, &h);
        expect(e == FS_ERR_CANCEL && g_begin_calls == 0 && g_end_calls == 1,
               "cancel during discovery");
        expect(fs_exists("C:/CANCELME/F.TXT") && !fs_exists("C:/NEWFOLDR/CANCELME"),
               "discovery cancel copies nothing");

        hook_reset(0, 1);
        h = test_hooks();
        srcs[0] = "C:/B.TXT";
        e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, &h);
        expect(e == FS_ERR_CANCEL && g_begin_calls == 1 && g_end_calls == 1
                   && g_disc_calls >= 1,
               "cancel during copy after discovery");
        expect(fs_exists("C:/B.TXT") && !fs_exists("C:/NEWFOLDR/B.TXT"),
               "copy cancel leaves source");

        hook_reset(0, 0);
        memset(&h, 0, sizeof(h));
        h.pump = hook_pump;
        h.begin = hook_begin;
        h.end = hook_end;
        e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, &h);
        expect(e == 0 && g_disc_calls == 0 && g_begin_calls == 1 && g_end_calls == 1,
               "hooks without discover still copy");
        expect(fs_exists("C:/NEWFOLDR/B.TXT") && fs_exists("C:/B.TXT"),
               "plain copy arrived");

        hook_reset(0, 0);
        h = test_hooks();
        srcs[0] = "C:/TREE/A.TXT";
        e = fs_copy(srcs, 1, "C:/NEWFOLDR", 1, &h);
        expect(e == 0 && strcmp(g_title, "Move") == 0 && g_files == 1 && g_dirs == 0
                   && g_begin_total == 5 && g_begin_calls == 1,
               "move discovers then renames");
        expect(fs_exists("C:/NEWFOLDR/A.TXT") && !fs_exists("C:/TREE/A.TXT"),
               "same-volume move");
        expect(g_upd_both == 1 && strcmp(g_upd_src, "C:/TREE/A.TXT") == 0
                   && strcmp(g_upd_dest, "C:/NEWFOLDR/A.TXT") == 0,
               "move reports from and to");

        hook_reset(1, 0);
        h = test_hooks();
        srcs[0] = "C:/TREE";
        e = fs_delete(srcs, 1, &h);
        expect(e == FS_ERR_CANCEL && strcmp(g_title, "Delete") == 0
                   && g_begin_calls == 0 && g_end_calls == 1,
               "cancel during delete discovery");
        expect(fs_exists("C:/TREE/SUB/B.TXT"), "delete discovery cancel keeps files");

        hook_reset(0, 0);
        h = test_hooks();
        e = fs_delete(srcs, 1, &h);
        expect(e == 0 && g_begin_calls == 1 && g_end_calls == 1 && g_files == 1
                   && g_dirs == 2 && g_begin_total == 3 && g_bad_order == 0
                   && strcmp(g_title, "Delete") == 0,
               "delete discovers then removes");
        expect(!fs_exists("C:/TREE") && !fs_exists("C:/TREE/SUB/B.TXT"),
               "tree deleted");
        expect(g_upd_src_only == 3 && g_upd_both == 0 && g_upd_src[0] != '\0',
               "delete reports the path being removed");

        srcs[0] = "C:/CANCELME";
        hook_reset(0, 0);
        h = test_hooks();
        e = fs_delete(srcs, 1, &h);
        expect(e == 0 && !fs_exists("C:/CANCELME"), "delete cancelme");

        /* Files that sit after a subdirectory in directory order must all
         * arrive. DOS FindNext used to end the listing when the copy created
         * the subdirectory. */
        {
            int fi;
            char name[16], path[FS_PATH_N];
            make_dir("C:/WIDE");
            make_dir("C:/WIDE/SUB");
            write_file("C:/WIDE/SUB/IN.TXT", "in");
            for (fi = 0; fi < 40; fi++) {
                sprintf(name, "F%02d.TXT", fi);
                if (fs_join(path, (int)sizeof(path), "C:/WIDE", name) != 0) {
                    g_fail = 1;
                    break;
                }
                write_file(path, "x");
            }
            srcs[0] = "C:/WIDE";
            e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, NULL);
            expect(e == 0, "wide directory copy");
            expect(fs_exists("C:/NEWFOLDR/WIDE/F00.TXT")
                       && fs_exists("C:/NEWFOLDR/WIDE/F39.TXT")
                       && fs_exists("C:/NEWFOLDR/WIDE/SUB/IN.TXT")
                       && fs_exists("C:/WIDE/F39.TXT"),
                   "wide copy keeps files around the subdirectory");
        }
        {
            char host[PLAT_PATH_N], copyh[PLAT_PATH_N];
            unsigned char raw[8];
            unsigned char got[8];
            FILE *fp;
            size_t n;
            int same;
            raw[0] = 'A';
            raw[1] = '\r';
            raw[2] = '\n';
            raw[3] = 0x1a;
            raw[4] = 'B';
            raw[5] = 0;
            raw[6] = '\n';
            raw[7] = 'C';
            expect(plat_host_path("C:/BIN.DAT", host, (int)sizeof(host)) == 0,
                   "host path for binary sample");
            fp = fopen(host, "wb");
            expect(fp != NULL, "write binary sample");
            if (fp != NULL) {
                fwrite(raw, 1, sizeof(raw), fp);
                fclose(fp);
            }
            srcs[0] = "C:/BIN.DAT";
            e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, NULL);
            same = 0;
            if (e == 0
                && plat_host_path("C:/NEWFOLDR/BIN.DAT", copyh, (int)sizeof(copyh))
                       == 0) {
                fp = fopen(copyh, "rb");
                if (fp != NULL) {
                    n = fread(got, 1, sizeof(got), fp);
                    fclose(fp);
                    same = (n == sizeof(raw) && memcmp(got, raw, sizeof(raw)) == 0);
                }
            }
            expect(e == 0 && same, "copy keeps Ctrl-Z and CRLF bytes");
        }
        {
            char host[PLAT_PATH_N];
            unsigned char *raw;
            FILE *fp;
            unsigned long i;
            int wrote;

            raw = (unsigned char *)malloc(70000);
            expect(raw != NULL, "allocate the long copy");
            wrote = 0;
            if (raw != NULL) {
                for (i = 0; i < 70000UL; i++) {
                    raw[i] = (unsigned char)(i * 3);
                }
                expect(plat_host_path("C:/BIG.BIN", host, (int)sizeof(host)) == 0,
                       "host path for the long copy");
                fp = fopen(host, "wb");
                if (fp != NULL) {
                    wrote = fwrite(raw, 1, 70000, fp) == 70000;
                    fclose(fp);
                }
                free(raw);
            }
            expect(wrote, "write the long copy");
            hook_reset(0, 0);
            g_byte_expect = 70000;
            h = test_hooks();
            srcs[0] = "C:/BIG.BIN";
            e = fs_copy(srcs, 1, "C:/NEWFOLDR", 0, &h);
            expect(e == 0 && g_begin_calls == 1 && g_end_calls == 1
                       && g_begin_total == 70000,
                   "long copy opens one bar");
            expect(g_byte_hi == 70000 && g_byte_mid && !g_byte_back,
                   "long copy bar follows destination bytes");
            expect(fs_exists("C:/NEWFOLDR/BIG.BIN") && fs_exists("C:/BIG.BIN"),
                   "long copy keeps both files");
        }
    }

    test_fit_path();
    test_format_size();
    test_fat_mtime();
    test_overwrite();
    test_attrs();
    test_io_notify();
    test_incomplete_copy();
    test_copy_buffer();
    test_cd_audio();
    test_search();
    test_search_comments();
    test_dynamic_search();
    test_trash();
    test_dir_usage();

    if (g_fail) {
        fprintf(stderr, "fs_test failed (dir %s)\n", dir);
        return 1;
    }
    printf("fs_test passed\n");
    return 0;
}
