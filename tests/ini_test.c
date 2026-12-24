#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fs/ini.h"

#define PRIMARY "TEST.INI"
#define BACKUP "TEST.BAK"

static FILE *report;
static int failures, fail_close, fail_rename, fail_rollback;

int __real_fclose(FILE *file);
int __wrap_fclose(FILE *file);
int __real_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to);

int
__wrap_fclose(FILE *file)
{
    int result;

    result = __real_fclose(file);
    if (fail_close) {
        fail_close = 0;
        errno = EIO;
        return EOF;
    }
    return result;
}

int
__wrap_rename(const char *from, const char *to)
{
    if (strcmp(to, PRIMARY) == 0
        && ((fail_rename && strcmp(from, BACKUP) != 0) || fail_rollback)) {
        errno = EACCES;
        return -1;
    }
    return __real_rename(from, to);
}

static void
expect(int condition, const char *message)
{
    if (!condition) {
        fprintf(report, "FAIL %s\n", message);
        failures++;
    }
}

static int
write_text(IniWriter *writer, void *context)
{
    ini_write_line(writer, context);
    return 0;
}

static int
fail_write(IniWriter *writer, void *context)
{
    ini_write_line(writer, context);
    return ENOSPC;
}

static int
write_fields(IniWriter *writer, void *context)
{
    const char *value;

    value = context;
    ini_write_line(writer, "; example");
    ini_write_line(writer, "");
    ini_write_section(writer, "Settings");
    ini_write_key_value(writer, "key", value);
    ini_write_key_value(writer, "empty", "");
    ini_write_int(writer, "offset", -123);
    return 0;
}

static void
test_write_fields(void)
{
    static const char expected[] =
        "; example\r\n\r\n[Settings]\r\nkey=a=b\r\nempty=\r\noffset=-123\r\n";
    char contents[sizeof(expected)];
    FILE *file;
    size_t count;

    expect(ini_save(PRIMARY, BACKUP, 1, write_fields, "a=b") == 0,
           "write a section and keys with DOS line endings");
    expect(ini_save(PRIMARY, BACKUP, 1, write_fields, "a\r\ninjected=1") == EINVAL,
           "reject multiline values even if the callback returns success");
    file = fopen(PRIMARY, "rb");
    expect(file != NULL, "open formatted settings");
    if (file == NULL) return;

    count = fread(contents, 1, sizeof(contents), file);
    expect(count == sizeof(expected) - 1 && memcmp(contents, expected, count) == 0,
           "keep exact formatted settings after a failed write");
    expect(fclose(file) == 0, "close formatted settings");
    expect(unlink(PRIMARY) == 0, "remove formatted settings fixture");
}

static void
check_contents(const char *expected)
{
    FILE *file;
    char line[64];
    int error;

    error = ini_open(PRIMARY, BACKUP, 0, &file);
    expect(error == 0, "open settings with backup recovery");
    if (error) return;

    expect(ini_read_line(file, line, sizeof(line)) == 1 && strcmp(line, expected) == 0,
           "expected settings value");
    expect(ini_read_line(file, line, sizeof(line)) == 0, "one settings line");
    expect(fclose(file) == 0, "close settings");
}

static void
test_lines(void)
{
    static const char fixture[] =
        "[App]\r\n1234567\r\n01234567fake=1\r\nabc\0def\nkey=a=b\nempty=\nlast=x";
    FILE *file;
    char line[8], *field;

    file = fopen(PRIMARY, "wb");
    expect(file != NULL, "create line fixture");
    if (file == NULL) return;

    expect(fwrite(fixture, 1, sizeof(fixture) - 1, file) == sizeof(fixture) - 1,
           "write line fixture");
    expect(fclose(file) == 0, "close line fixture");
    expect(ini_open(PRIMARY, NULL, 8, &file) == EINVAL && file == NULL,
           "reject oversized file");
    expect(ini_open(PRIMARY, NULL, 0, &file) == 0, "open line fixture");
    if (file == NULL) return;

    expect(ini_read_line(file, line, sizeof(line)) == 1, "read section");
    field = ini_section(line);
    expect(field != NULL && strcmp(field, "App") == 0, "split section");
    expect(ini_read_line(file, line, sizeof(line)) == 1 && strcmp(line, "1234567") == 0,
           "CRLF fits at exact line limit");
    expect(ini_read_line(file, line, sizeof(line)) == -ENAMETOOLONG,
           "skip whole overlong record");
    expect(ini_read_line(file, line, sizeof(line)) == -EINVAL,
           "consume record with embedded NUL");
    expect(ini_read_line(file, line, sizeof(line)) == 1, "read next real entry");
    field = ini_value(line);
    expect(field != NULL && strcmp(line, "key") == 0 && strcmp(field, "a=b") == 0,
           "split at first equals");
    expect(ini_read_line(file, line, sizeof(line)) == 1, "read empty value");
    field = ini_value(line);
    expect(field != NULL && field[0] == '\0', "preserve empty value");
    expect(ini_read_line(file, line, sizeof(line)) == 1 && strcmp(line, "last=x") == 0,
           "read final line without newline");
    expect(ini_read_line(file, line, sizeof(line)) == 0, "reach EOF");
    expect(fclose(file) == 0, "close line reader");
    expect(unlink(PRIMARY) == 0, "remove line fixture");
}

static void
test_save(void)
{
    DIR *dir;
    struct dirent *entry;
    FILE *file;

    expect(ini_open(PRIMARY, BACKUP, 0, &file) == ENOENT && file == NULL,
           "report missing primary and backup");
    expect(ini_save(PRIMARY, BACKUP, 0, write_text, "old=1") == 0, "save a new file");
    expect(ini_save(PRIMARY, BACKUP, 0, fail_write, "bad=1") == ENOSPC,
           "return writer error");
    check_contents("old=1");

    fail_close = 1;
    expect(ini_save(PRIMARY, BACKUP, 0, write_text, "bad=2") == EIO,
           "return close error before replacing live settings");
    check_contents("old=1");

    fail_rename = 1;
    expect(ini_save(PRIMARY, BACKUP, 0, write_text, "bad=3") == EACCES,
           "return install rename error");
    expect(access(PRIMARY, F_OK) == 0 && access(BACKUP, F_OK) != 0,
           "restore primary when rename fails");
    check_contents("old=1");

    fail_rollback = 1;
    expect(ini_save(PRIMARY, BACKUP, 0, write_text, "bad=4") == EACCES,
           "return error when rollback also fails");
    fail_rename = 0;
    fail_rollback = 0;
    expect(access(PRIMARY, F_OK) != 0 && access(BACKUP, F_OK) == 0,
           "keep backup available when primary cannot be restored");
    check_contents("old=1");

    expect(mkdir(PRIMARY, 0700) == 0, "create invalid primary");
    expect(ini_open(PRIMARY, BACKUP, 0, &file) == EINVAL && file == NULL,
           "reject invalid primary instead of falling back");
    expect(ini_save(PRIMARY, BACKUP, 0, write_text, "bad=5") == EINVAL,
           "leave nonregular primary in place");
    expect(rmdir(PRIMARY) == 0, "remove invalid primary");
    check_contents("old=1");

    expect(ini_save(PRIMARY, BACKUP, 1, write_text, "new=1") == 0,
           "save after backup recovery");
    check_contents("new=1");
    expect(access(BACKUP, F_OK) != 0, "remove backup after successful save");
    expect(unlink(PRIMARY) == 0, "remove saved file");

    dir = opendir(".");
    expect(dir != NULL, "open test directory");
    if (dir == NULL) return;
    while ((entry = readdir(dir)) != NULL) {
        expect(strncasecmp(entry->d_name, "~I", 2) != 0, "remove staged files");
    }
    closedir(dir);
}

int
main(void)
{
#ifdef __DJGPP__
    report = fopen("INI.OUT", "w");
    if (report == NULL) return 1;
#else
    report = stdout;
#endif
    test_lines();
    test_save();
    test_write_fields();
    if (!failures) {
        fputs("PASS INI parsing, save failures, and backup recovery\n", report);
    }
#ifdef __DJGPP__
    fputs(failures ? "RESULT FAIL\n" : "RESULT OK\n", report);
    if (fclose(report) != 0) return 1;
#endif
    return failures != 0;
}
