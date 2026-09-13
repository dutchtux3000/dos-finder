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

    if (g_fail) {
        fprintf(stderr, "fs_test failed (dir %s)\n", dir);
        return 1;
    }
    printf("fs_test passed\n");
    return 0;
}
