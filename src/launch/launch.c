/* Small DOS supervisor. The UI process exits completely before a program
 * runs. Only this libc/DPMI shell remains; no MGRX or application objects. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#include <conio.h>
#include <process.h>
#include <dpmi.h>
#include "launch/request.h"
#include "launch/usage.h"
#include "platform/plat.h"
#include "platform/power_dos.h"

/* The launcher link wraps DJGPP's command-line wildcard expander. */
char **__real___crt0_glob_function(char *arg);
char **__wrap___crt0_glob_function(char *arg);

char **
__wrap___crt0_glob_function(char *arg)
{
    /* Preserve /? even when a one-character name matches it. */
    if (strcmp(arg, "/?") == 0) return NULL;
    return __real___crt0_glob_function(arg);
}

static int
scratch(const char *base, char *out)
{
    int error;
    unsigned long started;

    if (base == NULL || base[0] == '\0' || strlen(base) > PLAT_PATH_N - 24
        || snprintf(out, PLAT_PATH_N, "%s/FDXXXXXX", base) >= PLAT_PATH_N) {
        return -1;
    }
    started = plat_msec();
    plat_log("launcher temporary directory begin path=%s", out);
    error = mkdtemp(out) == NULL ? errno : 0;
    plat_log_step(started,
                  "launcher temporary directory path=%s result=%s error=%d (%s)", out,
                  error ? "failed" : "ok", error, error ? strerror(error) : "none");
    errno = error;
    return error ? -1 : 0;
}

static void
text_mode(void)
{
    __dpmi_regs regs;
    int mode;

    memset(&regs, 0, sizeof(regs));
    regs.h.ah = 0x0f;
    if (__dpmi_int(0x10, &regs) != 0) return;
    mode = regs.h.al & 0x7f;
    if (mode == 2 || mode == 3 || mode == 7) return;
    memset(&regs, 0, sizeof(regs));
    regs.x.ax = 3;
    __dpmi_int(0x10, &regs);
}

static void
wait_key(void)
{
    /* Discard typeahead left by the child; require a fresh key. */
    while (kbhit()) {
        getch();
    }
    fputs("\nPress any key to return to DOS-finder...", stdout);
    fflush(stdout);
    if (getch() == 0) {
        getch();
    }
}

static int
cleanup_launch(const char *dir, int preserve_session)
{
    const char *files[] = {"RUN.REQ", "FINDER.WIN", "FINDER.WNT", "FINDER.WNB"};
    char path[PLAT_PATH_N];
    int i, failed;

    failed = 0;
    for (i = 0; i < (preserve_session ? 1 : (int)(sizeof(files) / sizeof(files[0])));
         i++) {
        if (snprintf(path, sizeof(path), "%s/%s", dir, files[i]) >= (int)sizeof(path)
            || (remove(path) != 0 && errno != ENOENT)) {
            failed = 1;
        }
    }
    if (rmdir(dir) != 0 && errno != ENOENT && !preserve_session) failed = 1;
    return failed ? -1 : 0;
}

static int
finish_power(char *worker, const char *dir, const char *install, const char *mode,
             int reboot)
{
    char helper[PLAT_PATH_N];
    char *args[] = {worker, NULL};
    const char *acpi, *state;
    int result;

    acpi = NULL;
    if (snprintf(helper, sizeof(helper), "%s/FDAPM.COM", install) < (int)sizeof(helper)
        && access(helper, R_OK) == 0) {
        acpi = helper;
    }
    plat_log("power request %s, ACPI helper=%s", reboot ? "reboot" : "shutdown",
             acpi != NULL ? acpi : "unavailable");
    plat_log_close();
    if (setenv("FINDER_LAUNCH_MODE", mode, 1) != 0) return 1;
    for (;;) {
        if (cleanup_launch(dir, 0) != 0) {
            state = LAUNCH_POWER_CLEANUP_FAILED;
        } else {
            result = reboot ? plat_power_reboot() : plat_power_off(acpi);
            if (result != 0 || (!reboot && plat_power_flush() != 0)) {
                state = LAUNCH_POWER_FLUSH_FAILED;
            } else {
                state = reboot ? LAUNCH_POWER_RESET_FAILED : LAUNCH_POWER_SAFE;
            }
        }
        if (setenv("FINDER_LAUNCH_POWER", state, 1) != 0
            || spawnv(P_WAIT, worker, args) != LAUNCH_POWER_RETRY) {
            return 1;
        }
        reboot = 1;
    }
}

int
main(int argc, char **argv)
{
    char exe[PLAT_PATH_N], install[PLAT_PATH_N], dir[PLAT_PATH_N];
    char worker[PLAT_PATH_N], request[PLAT_PATH_N], target[PLAT_PATH_N];
    char cwd[PLAT_PATH_N], parent[PLAT_PATH_N], mode[80];
    char *child_argv[2], **ui_argv, *program, *slash;
    FILE *fp;
    int i, result, error, logging, resumed, shell;
    unsigned long started;

    if (help_requested(argc, argv)) {
        print_help();
        return 0;
    }
    _fixpath(argv[0], exe);
    plat_set_exe(exe);
    plat_install_dir(install, sizeof(install));
    logging = plat_log_requested(argc, argv);
    resumed = 0;
    if (logging) {
        plat_log_open("FINDER.LOG");
    }
    if (getcwd(cwd, sizeof(cwd)) == NULL) return 1;
    puts("Loading DOS Finder...");
    fflush(stdout);
    started = plat_msec();
    error = 0;
    if (snprintf(worker, sizeof(worker), "%s/FINDUI.EXE", install)
        >= (int)sizeof(worker)) {
        error = ENAMETOOLONG;
    } else {
        plat_log("launcher UI check begin path=%s", worker);
        if (access(worker, R_OK) != 0) {
            error = errno;
        }
    }
    plat_log_step(started, "launcher UI check path=%s result=%s error=%d (%s)", worker,
                  error ? "failed" : "ok", error, error ? strerror(error) : "none");
    if (error) {
        puts("FINDUI.EXE was not found beside FINDER.EXE.");
        return 1;
    }
    if (scratch(getenv("TEMP"), dir) != 0 && scratch(getenv("TMP"), dir) != 0
        && scratch(install, dir) != 0 && scratch("C:/TEMP", dir) != 0
        && scratch("C:/", dir) != 0) {
        puts("DOS Finder needs a writable temporary directory (TEMP or TMP).");
        return 1;
    }
    _fixpath(dir, parent);
    strcpy(dir, parent);
    snprintf(request, sizeof(request), "%s/RUN.REQ", dir);
    result = 1;
    ui_argv = (char **)calloc((size_t)argc + 1, sizeof(char *));
    if (ui_argv == NULL) {
        goto cleanup;
    }
    ui_argv[0] = worker;
    for (i = 1; i < argc; i++) {
        ui_argv[i] = argv[i];
    }
    setenv("FINDER_LAUNCH_DIR", dir, 1);
    setenv("FINDER_LAUNCH_EXE", exe, 1);
    unsetenv("FINDER_LAUNCH_RESUME");
    unsetenv("FINDER_LAUNCH_MODE");
    unsetenv("FINDER_LAUNCH_POWER");
    signal(SIGINT, SIG_IGN);
    resumed = 0;
    for (;;) {
        puts(resumed ? "\nRestoring DOS Finder..." : "Starting DOS Finder...");
        fflush(stdout);
        plat_log_close();
        result = spawnv(P_WAIT, worker, ui_argv);
        error = errno;
        if (logging) {
            plat_log_append("FINDER.LOG");
        }
        plat_log("launcher UI exit result=%d error=%d (%s)", result,
                 result < 0 ? error : 0, result < 0 ? strerror(error) : "none");
        if (result != LAUNCH_RUN_EXIT) break;
        fp = fopen(request, "r");
        if (fp == NULL) {
            result = 1;
            break;
        }
        target[0] = mode[0] = '\0';
        if (fgets(target, sizeof(target), fp) == NULL
            || fgets(mode, sizeof(mode), fp) == NULL) {
            fclose(fp);
            result = 1;
            break;
        }
        fclose(fp);
        target[strcspn(target, "\r\n")] = '\0';
        mode[strcspn(mode, "\r\n")] = '\0';
        if (strcmp(target, LAUNCH_REBOOT_REQUEST) == 0
            || strcmp(target, LAUNCH_SHUTDOWN_REQUEST) == 0) {
            free(ui_argv);
            result = finish_power(worker, dir, install, mode,
                                  strcmp(target, LAUNCH_REBOOT_REQUEST) == 0);
            text_mode();
            return result;
        }
        remove(request);
        resumed = 1;
        shell = strcmp(target, LAUNCH_SHELL_REQUEST) == 0;
        started = plat_msec();
        error = 0;
        program = target;
        if (shell) {
            program = getenv("COMSPEC");
            if (program == NULL || program[0] == '\0') {
                program = target;
                error = ENOENT;
            }
            strcpy(parent, cwd);
        } else {
            strcpy(parent, target);
            slash = strrchr(parent, '/');
            if (slash == NULL) {
                slash = strrchr(parent, '\\');
            }
            if (slash != NULL) {
                if (slash == parent + 2) {
                    slash[1] = '\0';
                } else {
                    *slash = '\0';
                }
            }
        }
        plat_log("run begin path=%s directory=%s", program, parent);
        if (!shell && (slash == NULL || chdir(parent) != 0)) {
            error = slash == NULL ? EINVAL : errno;
        }
        result = -1;
        if (!error) {
            if (shell) {
                puts("Type EXIT to return to DOS Finder.");
                fflush(stdout);
            }
            child_argv[0] = program;
            child_argv[1] = NULL;
            result = spawnv(P_WAIT, program, child_argv);
            if (result < 0) {
                error = errno;
            }
        }
        plat_log_step(started, "run end path=%s result=%d error=%d (%s)", program,
                      result, error, error ? strerror(error) : "none");
        text_mode();
        if (shell && result < 0) {
            printf("Cannot open the DOS Command Shell (COMSPEC): %s\n",
                   strerror(error));
        }
        if (!shell || result < 0) {
            wait_key();
        }
        if (chdir(cwd) != 0) {
            error = errno;
            plat_log(
                "run restore directory path=%s error=%d (%s); trying install directory",
                cwd, error, strerror(error));
            if (chdir(install) != 0) {
                result = 1;
                break;
            }
        }
        setenv("FINDER_LAUNCH_RESUME", "1", 1);
        setenv("FINDER_LAUNCH_MODE", mode, 1);
    }
    if (result < 0) {
        printf("Cannot start DOS Finder: %s\n", strerror(error));
    }
    if (resumed && result != 0) {
        printf("Saved windows remain in %s/FINDER.WIN\n", dir);
    }
    free(ui_argv);
cleanup:
    cleanup_launch(dir, resumed && result != 0);
    plat_log_close();
    return result < 0 ? 1 : result;
}
