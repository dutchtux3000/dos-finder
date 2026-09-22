#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include "fs/fs.h"
#include "platform/plat.h"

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
hook_discover(void *ctx, const char *title, unsigned long nfiles, unsigned long ndirs)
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
        if (title) {
            strncpy(g_title, title, sizeof(g_title) - 1);
            g_title[sizeof(g_title) - 1] = '\0';
        }
    }
    g_disc_calls++;
    g_files = nfiles;
    g_dirs = ndirs;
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
    h.end = hook_end;
    return h;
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
    expect(fs_refresh_volumes() >= 1, "volumes");
    expect(fs_volume_letter('C') != NULL, "volume C");
    {
        const Volume *vc;
        char lab[16];
        vc = fs_volume_letter('C');
        expect(vc != NULL && strcmp(vc->label, "MS-DOS") == 0,
               "C label from drive");
        expect(plat_volume_label('C', lab, (int)sizeof(lab)) == 0
               && strcmp(lab, "MS-DOS") == 0, "plat C.VOL MS-DOS");
    }
    {
        char apath[PLAT_PATH_N];
        if (plat_host_path("A:/", apath, (int)sizeof(apath)) == 0) {
            mkdir(apath, 0755);
        }
        expect(fs_refresh_volumes() >= 1 && fs_volume_letter('A') != NULL,
               "volume A if present");
    }

    e = plat_host_path("C:/../../etc/passwd", dest, (int)sizeof(dest));
    expect(e == PLAT_ERR_SANDBOX || e == FS_ERR_SANDBOX, "reject .. escape");

    e = plat_host_path("C:/SYSTOOLS/../../etc/passwd", dest, (int)sizeof(dest));
    expect(e == PLAT_ERR_SANDBOX || e == FS_ERR_SANDBOX, "reject nested ..");

    expect(fs_is_dir("C:/SYSTOOLS"), "SYSTOOLS exists");
    expect(fs_exists("C:/WELCOME.TXT"), "WELCOME.TXT exists");

    {
        char inst[FS_PATH_N], desk[FS_PATH_N], host[PLAT_PATH_N];
        FolderEntry ents[16];
        int nlist;

        expect(plat_install_dir(inst, (int)sizeof(inst)) == 0
               && strcmp(inst, "C:/") == 0, "install dir C:/");
        expect(fs_desktop_path(desk, (int)sizeof(desk)) == 0
               && strcmp(desk, "C:/DESKTOP") == 0, "desktop path");
        expect(fs_ensure_desktop() == 0, "ensure desktop");
        expect(fs_is_dir("C:/DESKTOP"), "DESKTOP is dir");
        expect(fs_exists("C:/DESKTOP/WELCOME.TXT"), "seeded WELCOME.TXT");
        expect(fs_list_dir("C:/DESKTOP", ents, 16, &nlist) == 0 && nlist >= 1,
               "list desktop seed");
        if (plat_host_path("C:/DESKTOP/WELCOME.TXT", host, (int)sizeof(host)) == 0) {
            unlink(host);
        }
        expect(!fs_exists("C:/DESKTOP/WELCOME.TXT"), "deleted desktop welcome");
        expect(fs_ensure_desktop() == 0, "ensure desktop again");
        expect(!fs_exists("C:/DESKTOP/WELCOME.TXT"), "no re-seed");
        write_file("C:/DESKTOP/NOTE.TXT", "desk");
        expect(fs_list_dir("C:/DESKTOP", ents, 16, &nlist) == 0 && nlist >= 1,
               "list desktop after copy");
    }

    e = fs_mkdir_newfolder("C:/", created, (int)sizeof(created));
    expect(e == 0, "mkdir NEWFOLDR");
    expect(strcmp(created, "NEWFOLDR") == 0, "name NEWFOLDR");
    expect(fs_is_dir("C:/NEWFOLDR"), "NEWFOLDR is dir");

    e = fs_mkdir_newfolder("C:/", created, (int)sizeof(created));
    expect(e == 0 && strcmp(created, "NEWFOLD1") == 0, "second folder NEWFOLD1");

    write_file("C:/A.TXT", "hello");
    e = fs_duplicate_name("C:/", "A.TXT", dup, (int)sizeof(dup));
    expect(e == 0 && strcmp(dup, "A.001") == 0, "duplicate name A.001");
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
    expect(m != NULL && m->n >= 2, "list C:/");
    fs_model_release(m);

    expect(fs_valid_83("A.TXT") && fs_valid_83("NEWFOLDR")
           && fs_valid_83("HELLO.C"), "valid 8.3 names");
    expect(!fs_valid_83("") && !fs_valid_83("ABCDEFGHI")
           && !fs_valid_83("A.BCDE") && !fs_valid_83("A.")
           && !fs_valid_83(".A") && !fs_valid_83("A B")
           && !fs_valid_83("A/B"), "reject bad 8.3 names");

    e = fs_rename("C:/A.TXT", "B.TXT");
    expect(e == 0 && fs_exists("C:/B.TXT") && !fs_exists("C:/A.TXT"),
           "rename file A.TXT to B.TXT");
    e = fs_rename("C:/B.TXT", "NEWFOLDR");
    expect(e == EEXIST, "rename onto existing name fails");
    e = fs_rename("C:/B.TXT", "not valid");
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
               && g_end_before_begin == 0, "discover then determinate copy");
        expect(strcmp(g_title, "Copy") == 0 && g_begin_total == 7,
               "copy title and byte total");
        expect(fs_exists("C:/NEWFOLDR/TREE/A.TXT")
               && fs_exists("C:/NEWFOLDR/TREE/SUB/B.TXT")
               && fs_exists("C:/TREE/A.TXT"), "tree copied, source remains");

        hook_reset(0, 0);
        h = test_hooks();
        e = fs_copy(srcs, 1, "C:/TREE", 0, &h);
        expect(e == FS_ERR_SELF && g_disc_calls == 0 && g_begin_calls == 0
               && g_end_calls == 0, "self-copy never opens progress");

        hook_reset(0, 0);
        h = test_hooks();
        two[0] = "C:/B.TXT";
        two[1] = "C:/NEWFOLDR";
        e = fs_copy(two, 2, "C:/NEWFOLDR", 0, &h);
        expect(e == FS_ERR_SELF && g_begin_calls == 0 && g_end_calls == 1
               && g_end_before_begin == 1, "later self-copy closes progress");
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
               && g_disc_calls >= 1, "cancel during copy after discovery");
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
        expect(e == 0 && strcmp(g_title, "Move") == 0 && g_files == 1
               && g_dirs == 0 && g_begin_total == 5 && g_begin_calls == 1,
               "move discovers then renames");
        expect(fs_exists("C:/NEWFOLDR/A.TXT") && !fs_exists("C:/TREE/A.TXT"),
               "same-volume move");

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
        expect(e == 0 && g_begin_calls == 1 && g_end_calls == 1
               && g_files == 1 && g_dirs == 2 && g_begin_total == 3
               && g_bad_order == 0 && strcmp(g_title, "Delete") == 0,
               "delete discovers then removes");
        expect(!fs_exists("C:/TREE") && !fs_exists("C:/TREE/SUB/B.TXT"),
               "tree deleted");

        srcs[0] = "C:/CANCELME";
        hook_reset(0, 0);
        h = test_hooks();
        e = fs_delete(srcs, 1, &h);
        expect(e == 0 && !fs_exists("C:/CANCELME"), "delete cancelme");
    }

    if (g_fail) {
        fprintf(stderr, "fs_test failed (dir %s)\n", dir);
        return 1;
    }
    printf("fs_test passed\n");
    return 0;
}
