#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shell/window.h"
#include "shell/app.h"
#include "shell/session.h"
#include "apps/editor/editor.h"
#include "launch/request.h"
#include "platform/plat.h"
#include "ui/finderui.h"

static int g_pending;
static int g_power;

int
app_run_pending(void)
{
    return g_pending;
}

int
app_power_pending(void)
{
    return g_power;
}

static int
write_request(const char *target, const char *dir)
{
    char request[PLAT_PATH_N];
    FILE *fp;
    int error;
    unsigned long started;

    if (snprintf(request, sizeof(request), "%s/RUN.REQ", dir) >= (int)sizeof(request)) {
        return ENAMETOOLONG;
    }
    started = plat_msec();
    fp = fopen(request, "w");
    error = fp == NULL ? errno : 0;
    if (fp != NULL) {
        if (fprintf(fp, "%s\n%d %d %d\n", target, GrScreenX(), GrScreenY(),
                    finder_screen_bpp())
            < 0) {
            error = errno ? errno : EIO;
        }
        if (fclose(fp) != 0 && !error) {
            error = errno ? errno : EIO;
        }
    }
    plat_log_step(started, "run prepare path=%s result=%s error=%d (%s)", target,
                  error ? "failed" : "ok", error, error ? strerror(error) : "none");
    if (error) {
        remove(request);
    }
    return error;
}

int
app_queue_power(int reboot)
{
    const char *dir;

    dir = getenv("FINDER_LAUNCH_DIR");
    if (dir == NULL || dir[0] == '\0'
        || write_request(reboot ? LAUNCH_REBOOT_REQUEST : LAUNCH_SHUTDOWN_REQUEST,
                         dir)) {
        return FINDER_FALSE;
    }
    g_power = FINDER_TRUE;
    g_pending = FINDER_TRUE;
    return FINDER_TRUE;
}

static void
queue_launch(const char *target, const char *dir)
{
    if (strlen(dir) >= PLAT_PATH_N - sizeof("/RUN.REQ") + 1) {
        ui_error("The launcher directory path is too long.");
        return;
    }
    if (!app_confirm_exit()) return;
    plat_log("run prepare begin path=%s", target);
    if (session_save_run(dir) != 0) {
        ui_error("Cannot save windows for the return to Finder.");
        return;
    }
    if (write_request(target, dir)) {
        ui_error("Cannot write the program launch request.");
        return;
    }
    g_pending = 1;
}

void
app_run_shell(void)
{
    const char *dir;

    if (g_pending || !plat_is_dos()) return;
    dir = getenv("FINDER_LAUNCH_DIR");
    if (dir == NULL || dir[0] == '\0') {
        ui_error("The DOS Command Shell requires the DOS FINDER.EXE launcher.");
        return;
    }
    ui_zoom_cancel();
    queue_launch(LAUNCH_SHELL_REQUEST, dir);
}

int
app_run_program(const char *logical)
{
    const char *dot, *dir;
    char host[PLAT_PATH_N], msg[UI_MSG_N];
    int bat, answer;

    if (g_pending || logical == NULL || !fs_is_app_name(logical)) return -1;
    dot = strrchr(logical, '.');
    bat = dot != NULL && plat_pathcasecmp(dot, ".BAT") == 0;
    snprintf(msg, sizeof(msg), "Run \"%s\"? Finder will close and return afterward.",
             logical);
    answer = bat ? ui_confirm3(msg, "Edit", "Cancel", "Run")
                 : ui_confirm(msg, "Cancel", "Run");
    if (bat && answer == 1) return editor_open_text(logical);
    ui_zoom_cancel();
    if (answer != 2) return -1;
    if (fs_zip_is_inside(logical)) {
        ui_error("Extract the program and its files before running it.");
        return -1;
    }
    dir = getenv("FINDER_LAUNCH_DIR");
    if (!plat_is_dos() || dir == NULL || dir[0] == '\0') {
        ui_error("Running DOS programs requires the DOS FINDER.EXE launcher.");
        return -1;
    }
    if (plat_host_path(logical, host, sizeof(host)) != 0) {
        ui_error("The program path is too long.");
        return -1;
    }
    queue_launch(host, dir);
    return -1;
}
