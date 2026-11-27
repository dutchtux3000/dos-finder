#include <stdio.h>
#include <string.h>
#include <dir.h>
#include <dirent.h>
#include <dos.h>
#include "platform/plat.h"

static FILE *out;
static int failures;

static void
expect(int ok, const char *name)
{
    fprintf(out, "%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static int
same_name(const char *a, const char *b)
{
    int ca, cb;

    while (*a != '\0' && *b != '\0') {
        ca = *a;
        cb = *b;
        if (ca >= 'a' && ca <= 'z') {
            ca = ca - 'a' + 'A';
        }
        if (cb >= 'a' && cb <= 'z') {
            cb = cb - 'a' + 'A';
        }
        if (ca != cb) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static void
close_find(struct ffblk *ff)
{
    if (memcmp(ff->lfn_magic, "LFN32", 5) == 0 && ff->lfn_handle != 0) {
        _lfn_find_close(ff->lfn_handle);
        ff->lfn_handle = 0;
    }
}

/* One directory listing, the same shape Finder uses. */
static int
dir_has(const char *name)
{
    struct ffblk ff;
    int n, found;

    found = 0;
    memset(&ff, 0, sizeof(ff));
    n = findfirst("C:\\*.*", &ff,
                  FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_DIREC | FA_ARCH);
    while (n == 0) {
        if (same_name(ff.ff_name, name)) {
            found = 1;
        }
        n = findnext(&ff);
    }
    close_find(&ff);
    return found;
}

static int
file_there(const char *path)
{
    struct ffblk ff;
    int n;

    memset(&ff, 0, sizeof(ff));
    n = findfirst(path, &ff, FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_ARCH);
    if (n == 0) {
        close_find(&ff);
    }
    return n == 0 && (ff.ff_attrib & FA_DIREC) == 0;
}

int
main(void)
{
    FILE *ready;
    int saw, early, late, ran, again, bad;

    out = fopen("RESCAN.OUT", "w");
    if (out == NULL) {
        return 1;
    }
    saw = file_there("Z:\\RESCAN.COM") || file_there("Z:\\SYSTEM\\RESCAN.COM");
    expect(saw, "RESCAN.COM is on drive Z:");
    expect(dir_has("RESCAN.EXE"), "the test program is listed");
    ready = fopen("READY", "w");
    if (ready != NULL) {
        fputs("ready\n", ready);
        fclose(ready);
    }
    expect(ready != NULL, "ready signal was written");
    /* The host adds HOSTNEW.TXT during this wait. A cached listing
     * still misses it until RESCAN. */
    delay(2000);
    early = dir_has("HOSTNEW.TXT");
    ran = plat_dosbox_rescan('c');
    late = dir_has("HOSTNEW.TXT");
    again = plat_dosbox_rescan('C');
    bad = plat_dosbox_rescan(0);
    fprintf(out, "NOTE cache_hid=%d\n", early ? 0 : 1);
    expect(ran == 1, "rescan runs for C:");
    expect(again == 1, "the saved path runs again");
    expect(bad == -1, "a missing drive does not run");
    expect(late, "the host file is visible after rescan");
    if (failures == 0) {
        fprintf(out, "RESULT OK\n");
    }
    fclose(out);
    return failures ? 1 : 0;
}
