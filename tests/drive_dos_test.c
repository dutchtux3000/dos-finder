#include <stdio.h>
#include <string.h>
#include <bios.h>
#include <dpmi.h>
#include <mntent.h>
#include "platform/plat.h"

static FILE *out;
static int failures, equipment, queries, native, scanning;
static const char *valid = "CFM";
static const char *cdroms = "DJ";

int __wrap_biosequip(void);
int __wrap__is_cdrom_drive(int drive);
struct mntent *__wrap_getmntent(FILE *fp);
int __wrap___dpmi_int(int vector, __dpmi_regs *r);
int __real___dpmi_int(int vector, __dpmi_regs *r);

int
__wrap_biosequip(void)
{
    return equipment;
}

int
__wrap__is_cdrom_drive(int drive)
{
    return strchr(cdroms, 'A' + drive - 1) != NULL;
}

struct mntent *
__wrap_getmntent(FILE *fp)
{
    (void)fp;
    failures++;
    return NULL;
}

int
__wrap___dpmi_int(int vector, __dpmi_regs *r)
{
    int letter;

    if (!scanning) return __real___dpmi_int(vector, r);
    if (vector == 0x21 && r->x.ax == 0x4409) {
        letter = 'A' + r->h.bl - 1;
        queries++;
        if (letter < 'C' || letter > 'Z') {
            failures++;
        }
        if (native) return __real___dpmi_int(vector, r);
        if (letter == 'E') {
            __dpmi_error = 0x8001;
            return -1;
        }
        r->x.flags = strchr(valid, letter) != NULL ? 0 : 1;
        r->x.ax = (r->x.flags & 1) ? 15 : 0;
        r->x.dx = letter == 'M' ? 0x1000 : letter == 'F' ? 0x8000 : 0;
        return 0;
    }
    if (vector == 0x2f && r->x.ax == 0x1500) {
        r->x.bx = cdroms[0] != '\0' ? 1 : 0;
        r->x.cx = cdroms[0] != '\0' ? cdroms[0] - 'A' : 0;
        return 0;
    }
    /* Leave clock and log I/O working; reject media queries in a scan. */
    if (vector == 0x13
        || (vector == 0x21
            && (r->h.ah == 0x36 || r->h.ah == 0x4e || r->x.ax == 0x7303))) {
        failures++;
        return -1;
    }
    return __real___dpmi_int(vector, r);
}

static void
expect(int ok, const char *name)
{
    fprintf(out, "%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static void
scan(const char *expected, int max)
{
    char letters[28];
    int n;

    memset(letters, '?', sizeof(letters));
    queries = 0;
    scanning = 1;
    n = plat_list_drives(letters, max);
    scanning = 0;
    expect(n == (int)strlen(expected) && memcmp(letters, expected, n) == 0,
           expected[0] != '\0' ? expected : "empty capacity");
    expect(letters[n] == '?', "drive list respects capacity");
}

int
main(void)
{
    FILE *log;
    char letters[26];
    char text[4096];
    int n;
    size_t len;

    out = fopen("DRIVE.OUT", "w");
    if (out == NULL) return 1;
    equipment = 0;
    scan("CDFJM", 26);
    expect(queries == 24, "all C through Z drive slots queried");
    equipment = 1;
    scan("ACDFJM", 26);
    equipment = 0x41;
    scan("ABCDFJM", 26);
    scan("A", 1);
    scan("", 0);
    equipment = 0;
    scan("CF", 2);
    valid = cdroms = "";
    scan("C", 26);
    native = 1;
    scanning = 1;
    n = plat_list_drives(letters, sizeof(letters));
    scanning = 0;
    expect(n > 0 && memchr(letters, 'C', n) != NULL,
           "native DOS IOCTL finds mounted hard disk");
    native = 0;
    plat_set_exe("C:/DRIVTEST.EXE");
    plat_log_open("DRIVE.LOG");
    scan("C", 26);
    plat_log_close();
    log = fopen("DRIVE.LOG", "r");
    len = log != NULL ? fread(text, 1, sizeof(text) - 1, log) : 0;
    text[len] = '\0';
    if (log != NULL) {
        fclose(log);
    }
    expect(strstr(text, "plat_list_drives called") != NULL
               && strstr(text, "drive E: IOCTL transport error") != NULL
               && strstr(text, "plat_list_drives: 1 drives") != NULL,
           "drive log records entry, transport failure, and timed result");
    fprintf(out, "RESULT %s\n", failures ? "FAIL" : "OK");
    fclose(out);
    return failures ? 1 : 0;
}
