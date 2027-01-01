#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fs/fs.h"
#include "fs/description.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"

static FILE *report;
static int failed;

struct copy_probe {
    int calls;
    int lookups;
    unsigned long done;
    unsigned long total;
};

static void
copy_progress(void *ctx, const char *src, const char *dest, unsigned long bytes,
              unsigned long total_bytes, unsigned long done, unsigned long total)
{
    struct copy_probe *probe = ctx;

    (void)src;
    (void)dest;
    (void)bytes;
    (void)total_bytes;
    probe->done = done;
    probe->total = total;
}

static int
copy_pump(void *ctx)
{
    struct copy_probe *probe = ctx;
    struct stat st;
    int i;

    /* After the destination root appears, the old loop pumped between
     * readdir calls. Exhaust DOSBox-X's 2048 search slots at that point. */
    if (probe->done == 1 && ++probe->calls == 2) {
        for (i = 0; i < 2200; i++) {
            if (stat("C:/ZIPLFN.EXE", &st) == 0) {
                probe->lookups++;
            }
        }
    }
    return 0;
}

static void
check(int ok, const char *name)
{
    fprintf(report, "%s %s\n", ok ? "OK" : "FAIL", name);
    if (!ok) {
        failed = 1;
    }
}

static void
test_copy_lookups(void)
{
    struct copy_probe probe = {0};
    FsHooks hooks = {0};
    char *source = "C:/SOURCE";
    int err;

    hooks.ctx = &probe;
    hooks.update = copy_progress;
    hooks.pump = copy_pump;
    err = fs_copy(&source, 1, "C:/DEST", 0, &hooks);
    fprintf(report, "recursive copy: error %d, %lu/%lu items, %d lookups\n", err,
            probe.done, probe.total, probe.lookups);
    check(probe.lookups == 2200, "progress callback performed all nested lookups");
    check(err == 0 && probe.done == 284 && probe.total == 284,
          "recursive copy survives nested lookups");
}

static int
pattern_matches(const char *path, unsigned long size)
{
    FILE *fp;
    unsigned long i;
    int c, ok;

    fp = fopen(path, "rb");
    if (fp == NULL) {
        return 0;
    }
    ok = 1;
    for (i = 0; i < size; i++) {
        c = fgetc(fp);
        if (c != 'a' + (int)(i % 26)) {
            ok = 0;
            break;
        }
    }
    if (ok && fgetc(fp) != EOF) {
        ok = 0;
    }
    fclose(fp);
    return ok;
}

static int rename_answer, rename_calls;
static const char *rename_root;

static int
confirm_names(void *ctx)
{
    (void)ctx;
    rename_calls++;
    check(!fs_exists(rename_root), "rename question precedes all extraction writes");
    return rename_answer;
}

static void
test_short_extraction(void)
{
    FsHooks hk;
    int e;

    memset(&hk, 0, sizeof(hk));
    hk.rename_names = confirm_names;
    check(fs_mkdir("C:/", "SFNOUT") == 0, "create 8.3 extraction destination");
    rename_root = "C:/SFNOUT/SFN";
    rename_answer = rename_calls = 0;
    e = fs_zip_extract("C:/SFN.ZIP", "C:/SFNOUT", &hk);
    check(e == FS_ERR_CANCEL && rename_calls == 1 && !fs_exists(rename_root),
          "8.3 Cancel leaves no extraction folder");
    rename_answer = 1;
    rename_calls = 0;
    e = fs_zip_extract("C:/SFN.ZIP", "C:/SFNOUT", &hk);
    fprintf(report, "8.3 extraction result %d (%s)\n", e, fs_err_text(e));
    check(e == 0 && rename_calls == 1, "8.3 Continue confirms once");
    check(pattern_matches("C:/SFNOUT/SFN/LONG_F~1.TXT", 20),
          "first 8.3 renamed file retains data");
    check(pattern_matches("C:/SFNOUT/SFN/LONG_F~2.TXT", 257),
          "8.3 name collision gets a unique name");
    check(pattern_matches("C:/SFNOUT/SFN/LONG_FIL.TXT", 31),
          "valid reserved 8.3 name remains unchanged");
    check(pattern_matches("C:/SFNOUT/SFN/LONG_FOL/LONG_CHI.TXT", 64),
          "8.3 renamed folder preserves children");
}

static void
test_long_extraction(void)
{
    FsHooks hk;
    FolderEntry entries[4];
    char path[FS_PATH_N];
    int e, n, i, small, large;

    memset(&hk, 0, sizeof(hk));
    hk.rename_names = confirm_names;
    rename_root = "C:/WIDE";
    rename_answer = rename_calls = 0;
    e = fs_zip_extract("C:/WIDE.ZIP", "C:/", &hk);
    check(e == FS_ERR_CANCEL && rename_calls == 1 && !fs_exists(rename_root),
          "LFN Cancel leaves no extraction folder");
    rename_answer = 1;
    rename_calls = 0;
    e = fs_zip_extract("C:/WIDE.ZIP", "C:/", &hk);
    fprintf(report, "wide extraction result %d (%s)\n", e, fs_err_text(e));
    check(e == 0 && rename_calls == 1, "LFN overlong names require one confirmation");
    n = 0;
    check(fs_list_dir(rename_root, entries, 4, &n) == 0 && n == 2,
          "both wide entries extract under distinct names");
    small = large = 0;
    for (i = 0; i < n; i++) {
        fs_join(path, sizeof(path), rename_root, entries[i].label);
        check(strlen(path) < FS_PATH_N && fs_valid_component(entries[i].label),
              "renamed LFN fits DOS path");
        if (pattern_matches(path, 20)) {
            small++;
        }
        if (pattern_matches(path, 257)) {
            large++;
        }
    }
    check(small == 1 && large == 1,
          "shortening collisions preserve both original payloads");
}

static void
test_short_drop(void)
{
    FsHooks hk;
    char *sources[4];
    unsigned long size;
    int e;

    memset(&hk, 0, sizeof(hk));
    hk.rename_names = confirm_names;
    check(fs_mkdir("C:/", "DROP") == 0, "create 8.3 drop destination");
    sources[0] = "C:/SFN.ZIP/LONG_FIL.TXT";
    sources[1] = "C:/SFN.ZIP/Long filename.txt";
    sources[2] = "C:/SFN.ZIP/Long filenames.txt";
    sources[3] = "C:/SFN.ZIP/Long folder";
    rename_root = "C:/DROP/LONG_FIL.TXT";
    rename_calls = rename_answer = 0;
    e = fs_copy(sources, 4, "C:/DROP", 0, &hk);
    check(e == FS_ERR_CANCEL && rename_calls == 1 && !fs_exists(rename_root),
          "8.3 drop Cancel writes none of the selection");
    rename_answer = 1;
    rename_calls = 0;
    e = fs_copy(sources, 4, "C:/DROP", 0, &hk);
    fprintf(report, "8.3 drop result %d (%s)\n", e, fs_err_text(e));
    check(e == 0 && rename_calls == 1, "8.3 drop Continue confirms the batch once");
    check(pattern_matches("C:/DROP/LONG_FIL.TXT", 31),
          "drop keeps a valid selected 8.3 name");
    check(pattern_matches("C:/DROP/LONG_F~1.TXT", 20),
          "drop preserves first shortened file");
    check(pattern_matches("C:/DROP/LONG_F~2.TXT", 257),
          "drop resolves selected file name collisions");
    check(pattern_matches("C:/DROP/LONG_FOL/LONG_CHI.TXT", 64),
          "drop maps selected folder descendants");
    check(fs_zip_stat(sources[1], NULL, &size, NULL) == 0 && size == 20,
          "dragging ZIP entries out retains the original archive entries");
}

static void
test_long_drop(void)
{
    FsHooks hk;
    FolderEntry rows[4];
    char *sources[1];
    char path[FS_PATH_N];
    int e, n, i, small, large;

    memset(&hk, 0, sizeof(hk));
    hk.rename_names = confirm_names;
    check(fs_mkdir("C:/", "DROPLFN") == 0, "create LFN drop destination");
    sources[0] = "C:/DRAG.ZIP/A selected folder";
    rename_root = "C:/DROPLFN/A selected folder";
    rename_calls = rename_answer = 0;
    e = fs_copy(sources, 1, "C:/DROPLFN", 0, &hk);
    check(e == FS_ERR_CANCEL && rename_calls == 1 && !fs_exists(rename_root),
          "LFN folder drop Cancel creates no destination folder");
    rename_answer = 1;
    rename_calls = 0;
    e = fs_copy(sources, 1, "C:/DROPLFN", 0, &hk);
    fprintf(report, "LFN folder drop result %d (%s)\n", e, fs_err_text(e));
    check(e == 0 && rename_calls == 1,
          "LFN folder drop confirms long descendants once");
    n = 0;
    check(fs_list_dir(rename_root, rows, 4, &n) == 0 && n == 2,
          "folder drop keeps only the selected subtree");
    small = large = 0;
    for (i = 0; i < n; i++) {
        fs_join(path, sizeof(path), rename_root, rows[i].label);
        if (pattern_matches(path, 20)) {
            small++;
        }
        if (pattern_matches(path, 257)) {
            large++;
        }
    }
    check(small == 1 && large == 1,
          "LFN folder drop preserves both colliding payloads");
    check(!fs_exists("C:/DROPLFN/Unselected.txt"),
          "drop leaves unselected archive files alone");
}

static void
test_listing_release(void)
{
    static const char *paths[] = {"C:/MEMDIR", "C:/MEMLIST.ZIP", "C:/MEMLONG.ZIP"};
    unsigned long long before, during;
    FolderModel *m;
    FsSearchHit *hits;
    char first[180], last[180];
    int i, n, capacity, truncated, err;

    for (i = 0; i < 3; i++) {
        before = plat_block_direct_bytes();
        m = fs_model_acquire(paths[i]);
        check(m != NULL && m->load_err == 0 && m->listing.n == 260,
              "native folder/ZIP listing grows past initial capacity");
        during = plat_block_direct_bytes();
        if (i == 2) {
            check(during > before, "large name arena uses independent DPMI storage");
        } else if (m != NULL) {
            check(m->listing.names_used == 2600ul
                      && m->listing.names_capacity <= 4096ul,
                  "short names occupy actual-length arena storage");
        }
        if (m != NULL && m->listing.n == 260) {
            first[0] = last[0] = '\0';
            if (i == 2) {
                memset(first, 'x', 160);
                memset(last, 'x', 160);
            }
            strcpy(first + (i == 2 ? 160 : 0), "F0000.TXT");
            strcpy(last + (i == 2 ? 160 : 0), "F0259.TXT");
            check(plat_pathcasecmp(m->listing.ents[0].label, first) == 0
                      && plat_pathcasecmp(m->listing.ents[259].label, last) == 0,
                  "native grown listing retains first and last names");
        }
        fs_model_release(m);
        check(plat_block_direct_bytes() == before,
              "closing native listing returns every independent page");
    }
    before = plat_block_direct_bytes();
    hits = NULL;
    capacity = 0;
    err = fs_search_dynamic("F*.TXT", "C:/MEMDIR", "", &hits, &capacity, FS_MAX_ENTRIES,
                            &n, &truncated, NULL);
    check(err == 0 && n == 260 && capacity >= n && capacity < 1024,
          "native search grows results with actual hit count");
    check(plat_block_direct_bytes() > before,
          "large native search results use independent DPMI storage");
    plat_block_free(hits);
    check(plat_block_direct_bytes() == before,
          "native search results return every independent page");
}

static void
test_read_into(void)
{
    unsigned char *buffer;
    unsigned long length;
    unsigned long long before;
    int err;

    before = plat_block_direct_bytes();
    buffer = (unsigned char *)plat_block_alloc(131073ul);
    check(buffer != NULL, "allocate caller-owned ZIP text buffer");
    if (buffer == NULL) {
        return;
    }
    buffer[131072ul] = 0x5a;
    err = fs_zip_read_into("C:/READIN.ZIP/BIG.TXT", buffer, 131072ul, &length);
    check(err == 0 && length == 131072ul && buffer[0] == 'x' && buffer[131071ul] == 'x'
              && buffer[131072ul] == 0x5a,
          "native ZIP read fills caller's DPMI buffer without touching terminator");
    buffer[0] = 0x5a;
    length = 99;
    err = fs_zip_read_into("C:/READIN.ZIP/BIG.TXT", buffer, 131071ul, &length);
    check(err == EFBIG && length == 0 && buffer[0] == 0x5a && buffer[131072ul] == 0x5a,
          "undersized native ZIP destination leaves guard bytes intact");
    err = fs_zip_read_into("C:/READIN.ZIP/EMPTY.TXT", buffer, 0, &length);
    check(err == 0 && length == 0 && buffer[0] == 0x5a,
          "empty native ZIP entry needs no payload space");
    plat_block_free(buffer);
    check(plat_block_direct_bytes() == before,
          "caller-owned ZIP buffer returns every independent page");
}

static void
test_dir_attrs(void)
{
    struct stat st;
    int attrs, kept;

    check(mkdir("C:/ATTRDIR", 0755) == 0, "create attribute folder");
    check(!plat_set_attrs("C:/ATTRDIR", PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH),
          "set folder system and archive");
    attrs = 0;
    kept = !plat_get_attrs("C:/ATTRDIR", &attrs)
           && (attrs & (PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH))
                  == (PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH)
           && (attrs & PLAT_ATTR_RDONLY) == 0;
    check(kept || !plat_get_attrs("C:/ATTRDIR", &attrs),
          kept ? "folder attributes round trip"
               : "folder attribute call left the folder readable");
    check(stat("C:/ATTRDIR", &st) == 0 && S_ISDIR(st.st_mode),
          "folder remains a folder after attribute change");
    check(!plat_set_attrs("C:/ATTRDIR", 0), "clear folder attributes");
    check(rmdir("C:/ATTRDIR") == 0, "remove attribute folder");
}

static void
test_comment_search(void)
{
    FsSearchHit hits[4];
    FsDescription d;
    FILE *fp;
    int i, n, trunc, err, found;

    /* Long-name and 8.3 runs share the guest. Clear a previous fixture. */
    plat_set_attrs("C:/CMTSRCH/DESCRIPT.ION", 0);
    unlink("C:/CMTSRCH/QUIET.TXT");
    unlink("C:/CMTSRCH/DESCRIPT.ION");
    rmdir("C:/CMTSRCH");
    check(mkdir("C:/CMTSRCH", 0755) == 0, "comment search folder");
    fp = fopen("C:/CMTSRCH/QUIET.TXT", "wb");
    check(fp != NULL, "comment search file");
    if (fp == NULL) {
        return;
    }
    fputs("beta", fp);
    check(fclose(fp) == 0, "close comment search file");
    check(!desc_load("C:/CMTSRCH/QUIET.TXT", &d) && !d.present
              && !desc_save("C:/CMTSRCH/QUIET.TXT", &d, "sunset ridge"),
          "save comment for search");
    n = 0;
    trunc = 0;
    found = 0;
    err = fs_search("", "C:/CMTSRCH", "SUNSET", hits, 4, &n, &trunc, NULL);
    for (i = 0; i < n; i++) {
        if (plat_pathcasecmp(hits[i].path, "C:/CMTSRCH/QUIET.TXT") == 0) {
            found = 1;
        }
    }
    check(err == 0 && found, "native search matches a comment");
    n = 0;
    err = fs_search("SUNSET", "C:/CMTSRCH", "", hits, 4, &n, &trunc, NULL);
    check(err == 0 && n == 0, "native filename search does not match comments");
    n = 0;
    found = 0;
    err = fs_search("", "C:/CMTSRCH", "beta", hits, 4, &n, &trunc, NULL);
    for (i = 0; i < n; i++) {
        if (plat_pathcasecmp(hits[i].path, "C:/CMTSRCH/QUIET.TXT") == 0) {
            found = 1;
        }
    }
    check(err == 0 && found, "native text search reads file bytes");
    n = 0;
    err = fs_search("*.TXT", "C:/CMTSRCH", "", hits, 4, &n, &trunc, NULL);
    check(err == 0 && n == 1
              && plat_pathcasecmp(hits[0].path, "C:/CMTSRCH/QUIET.TXT") == 0,
          "native wildcard search matches the name");
}

static void
test_comments(int short_mode)
{
    char *item = short_mode ? "C:/SHORT.TXT" : "C:/Trip notes.txt";
    char *renamed = "C:/MOVED.TXT";
    FsDescription d;
    FILE *f = fopen(item, "wb");
    int attrs, hidden;

    check(f != NULL, "create native description fixture");
    if (!f) return;
    fclose(f);
    /* A host directory mounted in DOSBox can accept the attribute
     * call without retaining the DOS hidden bit. Probe independently. */
    hidden = !plat_set_attrs(item, PLAT_ATTR_HIDDEN) && !plat_get_attrs(item, &attrs)
             && (attrs & PLAT_ATTR_HIDDEN);
    check(!plat_set_attrs(item, 0), "reset native attribute probe");
    check(!desc_load(item, &d) && d.editable && !desc_save(item, &d, "A\nC:\\new"),
          "create multiline description in drive root");
    check(!plat_get_attrs("C:/DESCRIPT.ION", &attrs)
              && (!hidden || (attrs & PLAT_ATTR_HIDDEN)),
          hidden ? "native description is hidden"
                 : "native description readable on mount without hidden attributes");
    check(!fs_rename(item, "MOVED.TXT") && !desc_load(renamed, &d)
              && !strcmp(d.text, "A\nC:\\new"),
          "native rename carries multiline description");
    check(!fs_delete(&renamed, 1, NULL) && !fs_exists("C:/DESCRIPT.ION"),
          "native delete removes last description");
}

int
main(int argc, char **argv)
{
    int component, path, e, short_mode;
    FILE *fp;
    const char *folder = "C:/Long archive filename";

    short_mode = argc > 1 && strcmp(argv[1], "--short") == 0;
    report = fopen(short_mode ? "C:/SFNTEST.OUT" : "C:/LFNTEST.OUT", "w");
    if (report == NULL) {
        return 2;
    }
    plat_set_exe(argv[0]);
    check(plat_init() == 0, "platform init");
    plat_log_open(short_mode ? "SFNTEST.LOG" : "LFNTEST.LOG");
    test_dir_attrs();
    test_listing_release();
    test_read_into();
    test_comments(short_mode);
    test_comment_search();
    if (short_mode) {
        check(!plat_name_limits("C:/", &component, &path),
              "8.3-only destination detected");
        test_short_extraction();
        test_short_drop();
        plat_log_close();
        fprintf(report, "RESULT %s\n", failed ? "FAIL" : "OK");
        fclose(report);
        return failed;
    }
    check(plat_name_limits("C:/", &component, &path), "LFN detected");
    test_long_extraction();
    test_long_drop();
    check(fs_mkdir("C:/", "New writable folder") == 0, "create long folder");
    check(plat_readonly("C:/New writable folder") == 0, "new folder is writable");
    fp = fopen("C:/New writable folder/Long filename.TXT", "wb");
    check(fp != NULL, "create long file in new folder");
    if (fp != NULL) {
        check(fwrite("saved", 1, 5, fp) == 5, "write file");
        check(fclose(fp) == 0, "close file");
    }
    e = fs_zip_extract("C:/Long archive filename.ZIP", "C:/", NULL);
    check(e == 0, "extract long-name archive");
    fprintf(report, "extract result %d (%s)\n", e, fs_err_text(e));
    check(plat_readonly(folder) == 0, "extraction folder is writable");
    check(pattern_matches("C:/Long archive filename/Long text filename.txt", 20),
          "long text file retains bytes and name");
    check(pattern_matches(
              "C:/Long archive filename/Long image filename with many characters.bmp",
              70000),
          "large long-name entry retains all bytes");
    check(pattern_matches(
              "C:/Long archive filename/Nested long folder/Another long filename.txt",
              257),
          "nested long-name entry retains all bytes");
    check(fs_is_dir("C:/Long archive filename/Empty long folder"),
          "empty long folder extracted");
    check(plat_set_readonly(folder, 1) == 0, "lock existing extraction folder");
    check(fs_zip_extract("C:/Long archive filename.ZIP", "C:/", NULL) == EACCES,
          "locked extraction folder reports permissions error");
    check(plat_set_readonly(folder, 0) == 0, "restore extraction folder permissions");
    test_copy_lookups();
    plat_log_close();
    fprintf(report, "RESULT %s\n", failed ? "FAIL" : "OK");
    fclose(report);
    return failed;
}
