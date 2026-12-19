#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "launch/request.h"

static void
scratch_file(const char *file, char *path, size_t size)
{
    const char *dir;

    dir = getenv("FINDER_LAUNCH_DIR");
    assert(dir && *dir);
    assert(snprintf(path, size, "%s/%s", dir, file) < (int)size);
}

#ifdef POWER_TEST_WORKER
int
main(void)
{
    const char *state, *test, *request;
    char path[260];
    FILE *fp;

    test = getenv("POWER_TEST");
    assert(test);
    state = getenv("FINDER_LAUNCH_POWER");
    if (state != NULL) {
        assert(!strcmp(getenv("FINDER_LAUNCH_MODE"), "800 600 8"));
        assert(!strcmp(state, strcmp(test, "safe") == 0 ? LAUNCH_POWER_SAFE
                              : strcmp(test, "reboot") == 0
                                  ? LAUNCH_POWER_RESET_FAILED
                                  : LAUNCH_POWER_FLUSH_FAILED));
        fp = fopen("SCREEN.OK", "w");
        assert(fp && fclose(fp) == 0);
        return LAUNCH_POWER_RETRY;
    }

    request =
        strcmp(test, "reboot") == 0 ? LAUNCH_REBOOT_REQUEST : LAUNCH_SHUTDOWN_REQUEST;
    scratch_file("FINDER.WIN", path, sizeof(path));
    fp = fopen(path, "w");
    assert(fp && fclose(fp) == 0);
    scratch_file("RUN.REQ", path, sizeof(path));
    fp = fopen(path, "w");
    assert(fp);
    assert(fprintf(fp, "%s\n800 600 8\n", request) > 0);
    assert(fclose(fp) == 0);
    return LAUNCH_RUN_EXIT;
}
#else
int __wrap_plat_power_reboot(void);
int __wrap_plat_power_off(const char *helper);
int __wrap_plat_power_flush(void);

static void
assert_cleanup(void)
{
    const char *dir;
    char path[260];

    dir = getenv("FINDER_LAUNCH_DIR");
    assert(access(dir, F_OK) != 0);
    scratch_file("RUN.REQ", path, sizeof(path));
    assert(access(path, F_OK) != 0);
}

int
__wrap_plat_power_reboot(void)
{
    FILE *fp;

    assert_cleanup();
    if (access("SCREEN.OK", F_OK) != 0) {
        assert(!strcmp(getenv("POWER_TEST"), "reboot"));
        return 0;
    }
    fp = fopen("POWER.OUT", "w");
    assert(fp);
    fputs("Power handoff, cleanup, fallback, and reboot retry passed\nRESULT OK\n", fp);
    assert(fclose(fp) == 0);
    /* A real successful reboot would never return to Finder. */
    exit(0);
}

int
__wrap_plat_power_off(const char *helper)
{
    assert_cleanup();
    assert(helper != NULL && access(helper, R_OK) == 0);
    assert(access("SCREEN.OK", F_OK) != 0);
    return 0;
}

int
__wrap_plat_power_flush(void)
{
    assert_cleanup();
    return strcmp(getenv("POWER_TEST"), "flush") == 0 ? -1 : 0;
}
#endif
