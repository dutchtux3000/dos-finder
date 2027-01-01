#include "shell/connections.h"
/*
 * DOS Finder — entry point.
 *
 * Default video is 640x480; optional VESA 800x600 and 1024x768.
 */

#include <stdio.h>
#include <stdlib.h>

#include <mgrx.h>

#include "shell/types.h"
#include "shell/switches.h"
#include "shell/app.h"
#include "finder_app.h"
#include "host/app_module.h"
#include "apps/settings/settings.h"
#include "shell/prefs.h"
#include "shell/first_use.h"
#include "shell/session.h"
#include "shell/menus.h"
#include "ui/finderui.h"
#include "platform/plat.h"
#include "platform/plat_input.h"
#include "platform/perf.h"
#include "platform/memmeter.h"
#include "apps/editor/editor.h"
#include "apps/mixer/mixer.h"
#include "saver/saver.h"
#include "saver/view.h"
#include "launch/request.h"
#ifdef __DJGPP__
#include <conio.h>
#include <signal.h>
#include <string.h>
#include "platform/power_dos.h"
#else
#include "launch/usage.h"
#endif

/* An open menu retitles while Shift is held. Do not wait out the clock. */
static long
menu_shift_wake(long wake)
{
    long soon;

    if (ui_get()->menu_open < 0) {
        return wake;
    }
    soon = GrMsecTime() + 50;
    if ((long)(wake - soon) > 0) {
        return soon;
    }
    return wake;
}

static void
pick_startup_mode(int argc, char **argv, int *width, int *height,
                  const char **open_path, int *show_about, int *video_override)
{
    int i;
    const char *env;

    *width = FINDER_RES_VGA_W;
    *height = FINDER_RES_VGA_H;
    *open_path = NULL;
    *show_about = 0;
    if (video_override != NULL) {
        *video_override = 0;
    }

    env = getenv("FINDER_RES");
    if (env != NULL && env[0] != '\0' && finder_parse_geometry(env, width, height)) {
        if (video_override != NULL) {
            *video_override = 1;
        }
    }

    for (i = 1; i < argc; i++) {
        if (argv[i] == NULL || argv[i][0] == '\0') {
            continue;
        }
        if (debug_redraw_switch(argv[i])) {
            continue;
        }
        if (plat_log_switch(argv[i])) {
            continue;
        }
        if (perf_switch(argv[i]) || mem_switch(argv[i])) {
            continue;
        }
        if (about_switch(argv[i])) {
            *show_about = 1;
            continue;
        }
        if (finder_parse_geometry(argv[i], width, height)) {
            if (video_override != NULL) {
                *video_override = 1;
            }
            continue;
        }
        if (*open_path == NULL) {
            *open_path = argv[i];
        }
    }
}

#ifdef __DJGPP__
static int
power_screen(const char *state, const char *mode)
{
    const char *message;
    int width, height, bpp, key;

    if (strcmp(state, LAUNCH_POWER_SAFE) == 0) {
        message = "It is now safe to turn off your computer.";
    } else if (strcmp(state, LAUNCH_POWER_RESET_FAILED) == 0) {
        message = "Automatic reboot failed.";
    } else if (strcmp(state, LAUNCH_POWER_FLUSH_FAILED) == 0) {
        message = "Cannot flush disk buffers.";
    } else {
        message = "Cannot finish closing Finder.";
    }
    if ((mode == NULL || sscanf(mode, "%d %d %d", &width, &height, &bpp) != 3
         || !finder_try_mode_bpp(width, height, bpp))
        && !finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H)) {
        return 1;
    }
    GrSetModeRestore(0);
    finder_restore_gfx();
    signal(SIGINT, SIG_IGN);
    if (strcmp(state, LAUNCH_POWER_SAFE) == 0 && plat_power_flush() != 0) {
        message = "Cannot flush disk buffers.";
    }
    boot_power_result(message, FINDER_TRUE);
    while (kbhit()) {
        if (getch() == 0) getch();
    }
    for (;;) {
        key = getch();
        if (key == 0) {
            getch();
        } else if (key == 'r' || key == 'R') {
            boot_power_result("Rebooting...", FINDER_FALSE);
            return LAUNCH_POWER_RETRY;
        }
    }
}
#endif

static void
finish_phase(int phase, unsigned long *start)
{
    unsigned long now = (unsigned long)GrMsecTime();

    perf_pass_record(phase, *start, now);
    *start = now;
}

int
main(int argc, char **argv)
{
    GrEvent ev;
    UiState *ui;
    FinderPrefs saved;
    FinderSaver saver;
    int input, transition, i;
    int show_perf, show_mem, trace;
    int width, height, show_about, video_override, result, resolved;
    unsigned long started;
    const char *open_path;
    char logical[FS_PATH_N];
    const char *launch_dir, *resume, *mode;
    int run_bpp;

#ifdef __DJGPP__
    const char *power_state;

    if (getenv("FINDER_LAUNCH_DIR") == NULL || getenv("FINDER_LAUNCH_EXE") == NULL) {
        puts("Start DOS Finder with FINDER.EXE, not FINDUI.EXE.");
        return 1;
    }
    power_state = getenv("FINDER_LAUNCH_POWER");
    if (power_state != NULL) {
        return power_screen(power_state, getenv("FINDER_LAUNCH_MODE"));
    }
#else
    if (help_requested(argc, argv)) {
        print_help();
        return 0;
    }
#endif
    launch_dir = getenv("FINDER_LAUNCH_DIR");
    resume = getenv("FINDER_LAUNCH_RESUME");
    plat_set_exe(getenv("FINDER_LAUNCH_EXE") != NULL ? getenv("FINDER_LAUNCH_EXE")
                                                     : argv[0]);
    if (plat_log_requested(argc, argv)) {
        if (launch_dir != NULL) {
            plat_log_append("FINDER.LOG");
        } else {
            plat_log_open("FINDER.LOG");
        }
        atexit(plat_log_close);
    }
    started = plat_msec();
    result = plat_init();
    plat_log_step(started, "plat_init: %d", result);
    if (result != 0) {
        plat_log("DOS Finder: plat_init failed");
        return 1;
    }
    started = plat_msec();
    prefs_load();
    mixer_apply_startup();
    session_load();
    if (resume != NULL && launch_dir != NULL) {
        session_load_run(launch_dir);
    }
    plat_log_step(started, "loading prefs");
    pick_startup_mode(argc, argv, &width, &height, &open_path, &show_about,
                      &video_override);
    mode = getenv("FINDER_LAUNCH_MODE");
    if (resume != NULL && mode != NULL
        && sscanf(mode, "%d %d %d", &width, &height, &run_bpp) == 3) {
        if (!finder_try_mode_bpp(width, height, run_bpp)
            && !finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H)) {
            return 1;
        }
    } else if (video_override) {
        if (!finder_set_mode(width, height)) {
            return 1;
        }
    } else {
        prefs_get(&saved);
        /* Older INIs used 32 for both true-color depths. */
        if (!finder_try_mode_bpp(saved.width, saved.height, saved.bpp)
            && !(saved.bpp == 32
                 && finder_try_mode_bpp(saved.width, saved.height, 24))) {
            if (saved.width != FINDER_RES_VGA_W || saved.height != FINDER_RES_VGA_H) {
                plat_log("DOS Finder: saved %dx%d %d-bit failed, trying %dx%d",
                         saved.width, saved.height, saved.bpp, FINDER_RES_VGA_W,
                         FINDER_RES_VGA_H);
            }
            if (!finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H)) {
                return 1;
            }
        }
    }

    finder_init_input();
    finder_restore_gfx();
    /* After GrEventInit, which resets mouse speed to 1:1. */
    prefs_apply();

    boot_begin();
    boot_step("Setting video mode...", 1, 6);
    boot_step("Starting sandbox...", 2, 6);

    started = plat_msec();
    result = ui_init();
    plat_log_step(started, "ui_init: %s", result ? "ok" : "failed (backbuffer)");
    if (!result) {
        boot_end();
        GrEventUnInit();
        GrSetMode(GR_default_text);
        return 1;
    }
    show_perf = show_mem = 0;
    for (i = 1; i < argc; i++) {
        if (debug_redraw_switch(argv[i])) {
            ui_redraw_debug_set(1);
        }
        if (perf_switch(argv[i])) {
            show_perf = 1;
        }
        if (mem_switch(argv[i])) {
            show_mem = 1;
        }
    }
    ui_meters_configure(show_perf, show_mem);
    boot_step("Loading icons and cursors...", 3, 6);
    started = plat_msec();
    app_init();
    plat_log_step(started, "app_init");
    boot_step("Scanning Desktop folder...", 4, 6);
    started = plat_msec();
    desktop_init();
    plat_log_step(started, "desktop scan");
    boot_step("Scanning Applications folder...", 5, 6);
    started = plat_msec();
    menus_init();
    app_sync_menus();
    plat_log_step(started, "menus");
    boot_step("Building desktop...", 6, 6);
    if (session_enabled() || resume != NULL) {
        boot_step("Restoring windows...", 6, 6);
        if (session_has_remote_windows()) {
            boot_end();
            ui_mark_dirty();
            ui_frame();
        }
        session_restore();
    }
    boot_end();
    if (resume != NULL) {
        /* The original startup path must not run again on return. */
    } else if (show_about) {
        app_about();
    } else if (open_path != NULL) {
        resolved = plat_user_path(open_path, logical, (int)sizeof(logical));
        if (resolved != 0) {
            plat_log("startup path %s: error %d (%s)", open_path, resolved,
                     fs_err_text(resolved));
            ui_error(fs_err_text(resolved));
        } else {
            plat_log("startup path %s -> %s", open_path, logical);
            editor_open_path(logical);
        }
    }
    if (resume == NULL) {
        first_use_show();
    }
    ui_frame();

    ui = ui_get();
    trace = plat_log_active();
    saver_view_init();
    saver_init(&saver, (unsigned long)GrMsecTime());
    for (;;) {
        unsigned long phase = trace ? (unsigned long)GrMsecTime() : 0;
        long wake = 0;
        int poll = FINDER_FALSE;

        perf_loop_begin();
        if (app_should_quit() || app_run_pending()) {
            perf_loop_end();
            break;
        }
        app_module_collect();
        prefs_get(&saved);
        if (saver.active || ui->dirty || ui_is_tracking()) {
            long horizon, soon;
            horizon = GrMsecTime() + 60000L;
            soon = app_module_wake(
                saver.active ? DF_APP_WORK_SCREENSAVER : DF_APP_WORK_NORMAL, horizon);
            soon = menu_shift_wake(soon);
            soon = app_connections_wake(soon);
            if (soon != horizon) {
                if (saver.active) {
                    soon = saver_wake_ms(&saver, &saved, (unsigned long)GrMsecTime(),
                                         soon);
                }
                wake = soon;
            } else {
                poll = FINDER_TRUE;
            }
        } else {
            long rep;
            wake = ui_clock_wake_ms();
            rep = ui_scroll_repeat_ms();
            if (rep >= 0 && (long)(rep - wake) < 0) {
                wake = rep;
            }
            wake = app_module_wake(DF_APP_WORK_NORMAL, wake);
            wake = saver_wake_ms(&saver, &saved, (unsigned long)GrMsecTime(), wake);
            wake = menu_shift_wake(wake);
            wake = app_connections_wake(wake);
            wake = app_about_wake(wake);
        }
        if (trace) {
            finish_phase(PASS_SETUP, &phase);
        }
        if (poll) {
            GrEventRead(&ev);
        } else {
            ui_wait_event(&ev, wake);
        }
        if (trace) {
            int due = poll || (long)(phase - (unsigned long)wake) >= 0;

            finish_phase(due ? PASS_POLL : PASS_WAIT, &phase);
        }
        input = ev.type == GREV_KEY || ev.type == GREV_MOUSE || ev.type == GREV_MMOVE;
        transition = saver_step(&saver, &saved, (unsigned long)GrMsecTime(),
                                input || ev.type == GREV_WMEND,
                                saver_view_busy(ui) || app_module_inhibits_saver());
        if (saver.active) {
            app_screensaver_frame(saved.saverstyle, transition, ev.type == GREV_EXPOSE);
            if (app_module_wake(DF_APP_WORK_SCREENSAVER, 0x7fffffffL) == 0x7fffffffL) {
                perf_loop_pause();
                plat_pause_ms(10);
                perf_loop_resume();
            }
            perf_loop_end();
            continue;
        }
        if (transition == SAVER_WAKE) {
            if (ev.type == GREV_MOUSE || ev.type == GREV_MMOVE) {
                ui->mouse_x = (int)ev.p2;
                ui->mouse_y = (int)ev.p3;
            }
            ui_keyboard_activity();
            ui_mark_dirty();
            ui_frame();
            ui_cursor_blank(0);
            ui_cursor_update(ui->mouse_x, ui->mouse_y);
            if (input) {
                perf_loop_end();
                continue;
            }
        }
        if (ev.type != GREV_NULL) {
            perf_clear(PERF_DISPATCH);
            perf_begin(PERF_DISPATCH);
            ui_dispatch(&ev);
            perf_end(PERF_DISPATCH);
        }
        if (app_power_pending()) {
            perf_loop_end();
            break;
        }
        menus_poll_shift();
        ui_scroll_repeat_tick();
        if (trace) {
            finish_phase(PASS_INPUT, &phase);
        }
        app_module_tick(DF_APP_WORK_NORMAL,
                        trace ? phase : (unsigned long)GrMsecTime());
        if (trace) {
            finish_phase(PASS_WORK, &phase);
        }
        app_settings_tick();
        app_connections_tick();
        app_about_tick(GrMsecTime());
        app_module_idle();
        if (trace) {
            finish_phase(PASS_IDLE, &phase);
        }
        if (ui->dirty || ui_is_tracking()) {
            ui_frame();
        }
        perf_loop_end();
        if (trace) {
            finish_phase(PASS_FRAME, &phase);
        }
        ui_clock_refresh();
        if (trace) {
            finish_phase(PASS_CLOCK, &phase);
        }
    }

    plat_log(app_power_pending() ? "Power request: closing Finder" : "Quit");
    app_module_shutdown();
    mixer_save_on_quit();
    app_connection_files_close();
    if (app_power_pending()) {
        boot_step("Flushing disk buffers...", 3, 4);
        GrSetModeRestore(0);
    }
    saver_view_shutdown();
    ui_shutdown();
    GrMouseEraseCursor();
    GrEventUnInit();
    if (!app_power_pending()) GrSetMode(GR_default_text);
    app_connections_close();
    plat_shutdown();
    return app_run_pending() ? LAUNCH_RUN_EXIT : 0;
}
