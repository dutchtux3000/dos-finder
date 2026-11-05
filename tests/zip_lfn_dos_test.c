#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "fs/fs.h"
#include "platform/plat.h"

static FILE *report;
static int failed;

static void
check(int ok, const char *name)
{
    fprintf(report, "%s %s\n", ok ? "OK" : "FAIL", name);
    if (!ok) {
        failed = 1;
    }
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

int
main(int argc, char **argv)
{
    int component, path, e;
    FILE *fp;
    const char *folder = "C:/Long archive filename";

    (void)argc;
    report = fopen("C:/LFNTEST.OUT", "w");
    if (report == NULL) {
        return 2;
    }
    plat_set_exe(argv[0]);
    check(plat_init() == 0, "platform init");
    plat_log_open("LFNTEST.LOG");
    check(plat_name_limits("C:/", &component, &path), "LFN detected");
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
    check(pattern_matches("C:/Long archive filename/Long image filename with many characters.bmp", 70000),
          "large long-name entry retains all bytes");
    check(pattern_matches("C:/Long archive filename/Nested long folder/Another long filename.txt", 257),
          "nested long-name entry retains all bytes");
    check(fs_is_dir("C:/Long archive filename/Empty long folder"), "empty long folder extracted");
    check(plat_set_readonly(folder, 1) == 0, "lock existing extraction folder");
    check(fs_zip_extract("C:/Long archive filename.ZIP", "C:/", NULL) == EACCES,
          "locked extraction folder reports permissions error");
    check(plat_set_readonly(folder, 0) == 0, "restore extraction folder permissions");
    plat_log_close();
    fprintf(report, "RESULT %s\n", failed ? "FAIL" : "OK");
    fclose(report);
    return failed;
}
