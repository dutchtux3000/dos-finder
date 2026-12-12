#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "host/document.h"
#include "platform/plat.h"
#include "zip/zipio.h"

static int g_fetch_calls;
static int g_fetch_cancel;
static char g_fetch_src[FS_PATH_N];
static char g_fetch_logical[FS_PATH_N];

static void
write_local(const char *name, const char *bytes, unsigned long length)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    assert(plat_host_path(name, host, (int)sizeof(host)) == 0);
    fp = fopen(host, "wb");
    assert(fp != NULL);
    assert(fwrite(bytes, 1, (size_t)length, fp) == length);
    assert(fclose(fp) == 0);
}

static void
add_zip(const char *archive, const char *entry, const char *bytes, unsigned long length,
        const char *password)
{
    char host[PLAT_PATH_N];

    assert(plat_host_path(archive, host, (int)sizeof(host)) == 0);
    if (access(host, F_OK) != 0) {
        assert(zipio_create(host, password) == ZIPIO_OK);
    }
    assert(zipio_write(host, password, entry, bytes, length) == ZIPIO_OK);
    if (password != NULL) {
        fs_zip_set_password(archive, password);
    }
}

static int
count_prefix(const char *logical_dir, const char *prefix)
{
    char host[PLAT_PATH_N];
    DIR *dir;
    struct dirent *ent;
    int n, len;

    n = 0;
    assert(plat_host_path(logical_dir, host, (int)sizeof(host)) == 0);
    dir = opendir(host);
    if (dir == NULL) {
        return 0;
    }
    len = (int)strlen(prefix);
    while ((ent = readdir(dir)) != NULL) {
        if (strncmp(ent->d_name, prefix, (size_t)len) == 0) {
            n++;
        }
    }
    closedir(dir);
    return n;
}

static int
fetch_bytes(const char *folder, const char *remote, unsigned long size,
            const char *logical, FILE *file, FsHooks *hooks)
{
    char host[PLAT_PATH_N];
    char buf[512];
    FILE *in;
    size_t n;

    (void)folder;
    (void)remote;
    (void)size;
    (void)hooks;
    g_fetch_calls++;
    assert(logical != NULL && logical[0] != '\0');
    snprintf(g_fetch_logical, sizeof(g_fetch_logical), "%s", logical);
    if (g_fetch_cancel) {
        assert(fwrite("PARTIAL", 1, 7, file) == 7);
        return FS_ERR_CANCEL;
    }
    assert(plat_host_path(g_fetch_src, host, (int)sizeof(host)) == 0);
    in = fopen(host, "rb");
    assert(in != NULL);
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        assert(fwrite(buf, 1, n, file) == n);
    }
    assert(ferror(in) == 0);
    assert(fclose(in) == 0);
    return 0;
}

static void
read_exact(uint32_t reader, const char *want)
{
    char buf[64];
    int n;

    n = finder_document_read(reader, buf, (uint32_t)strlen(want));
    assert(n == (int)strlen(want));
    assert(memcmp(buf, want, (size_t)n) == 0);
}

static void
test_local(void)
{
    DfAppDocumentInfo info;
    char path[FS_PATH_N];
    char buf[8];
    uint32_t doc, a, b;
    int temps, spills;
    char host[PLAT_PATH_N];

    temps = count_prefix("C:/TEMP", "~F");
    spills = count_prefix("C:/TEMP", "~Z");
    write_local("C:/NOTE.TXT", "abcdefghij", 10);
    doc = finder_document_open("C:/NOTE.TXT");
    assert(doc != 0);
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    assert(finder_document_info(doc, &info) == 0);
    assert(info.source == DF_APP_SOURCE_LOCAL);
    assert(strcmp(info.name, "NOTE.TXT") == 0);
    assert(strcmp(info.extension, "TXT") == 0);
    assert(strcmp(info.location, "C:/NOTE.TXT") == 0);
    assert(info.size_bytes == 10);
    assert((info.flags & DF_APP_DOC_SAVE) != 0);
    assert((info.flags & DF_APP_DOC_SAVE_AS) != 0);
    assert(count_prefix("C:/TEMP", "~F") == temps);
    assert(count_prefix("C:/TEMP", "~Z") == spills);
    assert(finder_document_prepare(doc, NULL) == 0);
    assert(!finder_document_is_snapshot(doc));
    assert(finder_document_read_path(doc, path, (int)sizeof(path)) == 0);
    assert(strcmp(path, "C:/NOTE.TXT") == 0);
    a = finder_document_open_read(doc);
    b = finder_document_open_read(doc);
    assert(a != 0 && b != 0 && a != b);
    assert(finder_document_seek(a, 2, DF_APP_SEEK_SET) == 0);
    read_exact(a, "cde");
    read_exact(b, "abc");
    assert(finder_document_seek(a, -3, DF_APP_SEEK_END) == 0);
    read_exact(a, "hij");
    assert(finder_document_seek(b, 1, DF_APP_SEEK_CUR) == 0);
    read_exact(b, "e");
    finder_document_close(a);
    assert(finder_document_seek(b, 0, DF_APP_SEEK_SET) == 0);
    read_exact(b, "ab");
    finder_document_close(b);
    a = finder_document_open_read(doc);
    assert(a != 0);
    read_exact(a, "abcd");
    finder_document_close(a);
    assert(finder_document_release(doc) == 0);
    assert(fs_exists("C:/NOTE.TXT"));
    assert(count_prefix("C:/TEMP", "~F") == temps);
    assert(finder_document_release(doc) != 0);

    assert(plat_host_path("C:/NOTE.TXT", host, (int)sizeof(host)) == 0);
    assert(chmod(host, 0444) == 0);
    doc = finder_document_open("C:/NOTE.TXT");
    assert(doc != 0);
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    assert(finder_document_info(doc, &info) == 0);
    assert((info.flags & DF_APP_DOC_SAVE) == 0);
    assert((info.flags & DF_APP_DOC_SAVE_AS) != 0);
    assert(finder_document_release(doc) == 0);
    assert(chmod(host, 0644) == 0);
    assert(finder_document_read(0, buf, 1) < 0);
}

static void
test_zip(void)
{
    DfAppDocumentInfo info;
    char buf[16];
    uint32_t one, two, reader, other;
    int spills, before;

    spills = count_prefix("C:/TEMP", "~Z");
    add_zip("C:/PACK.ZIP", "NOTE.TXT", "zip-bytes", 9, NULL);
    one = finder_document_open("C:/PACK.ZIP/NOTE.TXT");
    assert(one != 0);
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    assert(finder_document_info(one, &info) == 0);
    assert(info.source == DF_APP_SOURCE_ZIP);
    assert(strcmp(info.name, "NOTE.TXT") == 0);
    assert(strcmp(info.extension, "TXT") == 0);
    assert(info.size_bytes == 9);
    assert((info.flags & DF_APP_DOC_SAVE) != 0);
    assert(count_prefix("C:/TEMP", "~Z") == spills);

    reader = finder_document_open_read(one);
    other = finder_document_open_read(one);
    assert(reader != 0 && other != 0);
    assert(finder_document_is_snapshot(one));
    assert(count_prefix("C:/TEMP", "~Z") == spills + 1);
    read_exact(reader, "zip-bytes");
    assert(finder_document_seek(other, 4, SEEK_SET) == 0);
    assert(finder_document_read(other, buf, 5) == 5);
    assert(memcmp(buf, "bytes", 5) == 0);
    finder_document_close(reader);
    finder_document_close(other);
    assert(count_prefix("C:/TEMP", "~Z") == spills + 1);
    assert(fs_exists("C:/PACK.ZIP"));

    two = finder_document_open("C:/PACK.ZIP/NOTE.TXT");
    assert(two != 0 && two != one);
    before = count_prefix("C:/TEMP", "~Z");
    reader = finder_document_open_read(two);
    assert(reader != 0);
    assert(count_prefix("C:/TEMP", "~Z") == before + 1);
    read_exact(reader, "zip-byte");
    finder_document_close(reader);
    assert(finder_document_release(two) == 0);
    assert(count_prefix("C:/TEMP", "~Z") == spills + 1);
    assert(finder_document_release(one) == 0);
    assert(count_prefix("C:/TEMP", "~Z") == spills);
    assert(fs_exists("C:/PACK.ZIP"));
}

static void
test_encrypted(void)
{
    uint32_t doc, reader;
    int spills;

    spills = count_prefix("C:/TEMP", "~Z");
    add_zip("C:/LOCK.ZIP", "NOTE.TXT", "hidden", 6, "secret");
    doc = finder_document_open("C:/LOCK.ZIP/NOTE.TXT");
    assert(doc != 0);
    reader = finder_document_open_read(doc);
    assert(reader != 0);
    read_exact(reader, "hidden");
    finder_document_close(reader);
    assert(finder_document_release(doc) == 0);
    assert(count_prefix("C:/TEMP", "~Z") == spills);

    fs_zip_set_password("C:/LOCK.ZIP", "wrong");
    doc = finder_document_open("C:/LOCK.ZIP/NOTE.TXT");
    assert(doc != 0);
    assert(finder_document_open_read(doc) == 0);
    assert(finder_document_error(doc) != 0);
    assert(finder_document_release(doc) == 0);
    assert(count_prefix("C:/TEMP", "~Z") == spills);
    assert(fs_exists("C:/LOCK.ZIP"));
}

static void
test_cancel(void)
{
    uint32_t doc;
    int temps;
    char saved[FS_PATH_N];

    temps = count_prefix("C:/TEMP", "~F");
    g_fetch_calls = 0;
    g_fetch_cancel = 1;
    g_fetch_logical[0] = '\0';
    finder_document_set_fetch(fetch_bytes);
    doc = finder_document_open_remote("@1:/pub/GONE.TXT", "@1:/pub", "/pub/GONE.TXT",
                                      "GONE.TXT", 7, 0);
    assert(doc != 0);
    assert(finder_document_prepare(doc, NULL) == FS_ERR_CANCEL);
    assert(g_fetch_calls == 1);
    assert(g_fetch_logical[0] != '\0');
    snprintf(saved, sizeof(saved), "%s", g_fetch_logical);
    assert(!fs_exists(saved));
    assert(!finder_document_is_snapshot(doc));
    assert(finder_document_read_path(doc, saved, (int)sizeof(saved)) != 0);
    assert(finder_document_release(doc) == 0);
    assert(count_prefix("C:/TEMP", "~F") == temps);
    g_fetch_cancel = 0;
}

static void
test_remote_member(void)
{
    DfAppDocumentInfo info;
    char snap[FS_PATH_N];
    char member[FS_PATH_N];
    uint32_t parent, child, reader;
    int calls, temps, spills;

    add_zip("C:/SRC.ZIP", "NOTE.TXT", "from-remote", 11, NULL);
    snprintf(g_fetch_src, sizeof(g_fetch_src), "C:/SRC.ZIP");
    g_fetch_calls = 0;
    g_fetch_cancel = 0;
    finder_document_set_fetch(fetch_bytes);
    temps = count_prefix("C:/TEMP", "~F");
    spills = count_prefix("C:/TEMP", "~Z");
    parent = finder_document_open_remote("@1:/pub/SRC.ZIP", "@1:/pub", "/pub/SRC.ZIP",
                                         "SRC.ZIP", 20, 0);
    assert(parent != 0);
    assert(finder_document_prepare(parent, NULL) == 0);
    assert(g_fetch_calls == 1);
    calls = g_fetch_calls;
    assert(finder_document_prepare(parent, NULL) == 0);
    assert(g_fetch_calls == calls);
    assert(finder_document_is_snapshot(parent));
    assert(finder_document_read_path(parent, snap, (int)sizeof(snap)) == 0);
    assert(fs_exists(snap));
    assert(count_prefix("C:/TEMP", "~F") == temps + 1);

    assert(fs_join(member, (int)sizeof(member), snap, "NOTE.TXT") == 0);
    finder_document_set_fetch(NULL);
    child = finder_document_open(member);
    assert(child != 0);
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    assert(finder_document_info(child, &info) == 0);
    assert(info.source == DF_APP_SOURCE_REMOTE_ZIP);
    assert(strcmp(info.name, "NOTE.TXT") == 0);
    assert(strcmp(info.extension, "TXT") == 0);
    assert(strcmp(info.location, "@1:/pub/SRC.ZIP/NOTE.TXT") == 0);
    assert(info.size_bytes == 11);
    assert((info.flags & DF_APP_DOC_SAVE) == 0);
    assert((info.flags & DF_APP_DOC_SAVE_AS) != 0);
    reader = finder_document_open_read(child);
    assert(reader != 0);
    read_exact(reader, "from-remote");
    finder_document_close(reader);
    assert(count_prefix("C:/TEMP", "~Z") == spills + 1);
    assert(finder_document_release(child) == 0);
    assert(count_prefix("C:/TEMP", "~Z") == spills);
    assert(fs_exists(snap));
    assert(finder_document_release(parent) == 0);
    assert(!fs_exists(snap));
    assert(count_prefix("C:/TEMP", "~F") == temps);
    assert(fs_exists("C:/SRC.ZIP"));
}

static void
test_app_refs(void)
{
    uint32_t doc, reader;

    doc = finder_document_open("C:/NOTE.TXT");
    assert(doc != 0);
    assert(finder_document_retain_app(doc, 7, 42) == 0);
    reader = finder_document_open_read(doc);
    assert(reader != 0);
    finder_document_tag_reader(reader, 7, 42);
    finder_document_fail_open(42);
    assert(finder_document_read_path(doc, g_fetch_logical, (int)sizeof(g_fetch_logical))
           == 0);
    assert(finder_document_release(doc) == 0);
    assert(finder_document_release(doc) != 0);

    doc = finder_document_open("C:/NOTE.TXT");
    assert(doc != 0);
    assert(finder_document_retain_app(doc, 9, 3) == 0);
    assert(finder_document_release(doc) == 0);
    finder_document_release_app(9);
    assert(finder_document_release(doc) != 0);
}

int
main(void)
{
    char root[] = "/tmp/finder-document-XXXXXX";

    assert(DF_APP_SEEK_SET == SEEK_SET);
    assert(DF_APP_SEEK_CUR == SEEK_CUR);
    assert(DF_APP_SEEK_END == SEEK_END);
    assert(mkdtemp(root) != NULL);
    assert(plat_init_ex(root) == 0);
    assert(fs_refresh_volumes() > 0);
    assert(fs_mkdir("C:/", "TEMP") == 0);
    assert(setenv("TEMP", "C:/TEMP", 1) == 0);
    test_local();
    test_zip();
    test_encrypted();
    test_cancel();
    test_remote_member();
    test_app_refs();
    plat_shutdown();
    puts(
        "Document readers: in-place reads, shared snapshots, cancellation, and cleanup passed");
    return 0;
}
