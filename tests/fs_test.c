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

    e = plat_host_path("C:/../../etc/passwd", dest, (int)sizeof(dest));
    expect(e == PLAT_ERR_SANDBOX || e == FS_ERR_SANDBOX, "reject .. escape");

    e = plat_host_path("C:/SYSTOOLS/../../etc/passwd", dest, (int)sizeof(dest));
    expect(e == PLAT_ERR_SANDBOX || e == FS_ERR_SANDBOX, "reject nested ..");

    expect(fs_is_dir("C:/SYSTOOLS"), "SYSTOOLS exists");
    expect(fs_exists("C:/WELCOME.TXT"), "WELCOME.TXT exists");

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
