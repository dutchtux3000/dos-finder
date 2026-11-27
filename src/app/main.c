#include "app/connections.h"
/*
 * DOS Finder — entry point.
 *
 * Default video is 640x480; optional VESA 800x600 and 1024x768.
 */

#include <stdio.h>
#include <stdlib.h>

#include <mgrx.h>

#include "app/types.h"
#include "app/switches.h"
#include "app/app.h"
#include "app/prefs.h"
#include "app/first_use.h"
#include "app/saver.h"
#include "app/session.h"
#include "app/menus.h"
#include "ui/finderui.h"
#include "platform/plat.h"
#include "platform/perf.h"
#include "platform/memmeter.h"
#include "editor/editor.h"
#include "sound/mixer.h"
#include "picture/picture.h"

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

static int
arg_eq(const char *a, const char *b)
{
    unsigned char ca, cb;

    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a || *b) {
        ca = (unsigned char)*a;
        cb = (unsigned char)*b;
        if (ca >= 'a' && ca <= 'z') {
            ca = (unsigned char)(ca - 'a' + 'A');
        }
        if (cb >= 'a' && cb <= 'z') {
            cb = (unsigned char)(cb - 'a' + 'A');
        }
        if (ca != cb) {
            return 0;
        }
        if (*a) {
            a++;
        }
        if (*b) {
            b++;
        }
    }
    return 1;
}

/* Help exits before plat_init and before any video mode. */
static int
is_help_switch(const char *s)
{
    if (arg_eq(s, "--help") || arg_eq(s, "-h")) {
        return 1;
    }
#ifdef __DJGPP__
    if (arg_eq(s, "/help") || arg_eq(s, "/?")) {
        return 1;
    }
#endif
    return 0;
}

static int
help_requested(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        if (is_help_switch(argv[i])) {
            return 1;
        }
    }
    return 0;
}

static void
print_help(void)
{
    fputs(
        "DOS Finder\n"
        "\n"
        "Usage: finder [options] [path]\n"
        "\n"
        "  --640x480, --800x600, --1024x768\n"
        "      Screen size for this session. Also --640, --800, --1024.\n"
        "      Falls back to 640x480 if the mode fails.\n"
        "  --log\n"
        "      Write FINDER.LOG for this run.\n"
        "  --debug-redraw\n"
        "      Show repaint regions and timings. F12 forces a full redraw.\n"
        "  --perf\n"
        "      Show task timings. F11 turns the meter on and off.\n"
        "      This mode draws no borders.\n"
        "  --mem\n"
        "      Show memory used by DOS Finder. F10 turns the meter on and off.\n"
        "      This mode draws no borders.\n"
        "  --about\n"
        "      Open the About window.\n"
        "  path\n"
        "      Open that file or folder. A full path includes the drive\n"
        "      (C:\\DIR\\FILE). An absolute path starts at the current\n"
        "      drive (\\DIR\\FILE). A relative path starts in the current\n"
        "      directory. A folder opens a folder window.\n"
        "  --help, -h\n"
        "      Print this text and exit.\n"
        "\n"
        "FINDER_RES is the same size override from the environment.\n"
        "On DOS, -- can also be /.\n",
        stdout);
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
    if (env != NULL && env[0] != '\0'
        && finder_parse_geometry(env, width, height)) {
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

/* Draw directly on the current screen, leaving the desktop buffer intact. */
static void
blank_screen(void)
{
    GrContext saved;
    int x1, y1, x2, y2;

    GrSaveContext(&saved);
    GrSetContext(GrScreenContext());
    GrGetClipBox(&x1, &y1, &x2, &y2);
    GrResetClipBox();
    GrFilledBox(0, 0, GrMaxX(), GrMaxY(), GrBlack());
    GrSetClipBox(x1, y1, x2, y2);
    GrSetContext(&saved);
    GrSleep(0);
}

static int
saver_busy(const UiState *ui)
{
    int i;

    if (ui_is_tracking() || ui->menu_open >= 0) return 1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].pop_open) return 1;
    }
    return 0;
}

int
main(int argc, char **argv)
{
    GrEvent ev;
    UiState *ui;
    FinderPrefs saved;
    FinderSaver saver;
    long remaining;
    int input, transition, i;
    int width, height, show_about, video_override, result, resolved;
    unsigned long started;
    const char *open_path;
    char logical[FS_PATH_N];
    const char *launch_dir, *resume, *mode;
    int run_bpp;

#ifdef __DJGPP__
    if (getenv("FINDER_LAUNCH_DIR") == NULL || getenv("FINDER_LAUNCH_EXE") == NULL) {
        puts("Start DOS Finder with FINDER.EXE, not FINDUI.EXE.");
        return 1;
    }
#endif
    if (help_requested(argc, argv)) {
        print_help();
        return 0;
    }
    launch_dir = getenv("FINDER_LAUNCH_DIR");
    resume = getenv("FINDER_LAUNCH_RESUME");
    plat_set_exe(getenv("FINDER_LAUNCH_EXE") != NULL
                 ? getenv("FINDER_LAUNCH_EXE") : argv[0]);
    if (plat_log_requested(argc, argv)) {
        if (launch_dir != NULL) plat_log_append("FINDER.LOG");
        else plat_log_open("FINDER.LOG");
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
    if (resume != NULL && launch_dir != NULL) session_load_run(launch_dir);
    plat_log_step(started, "loading prefs");
    pick_startup_mode(argc, argv, &width, &height, &open_path, &show_about,
                      &video_override);
    mode = getenv("FINDER_LAUNCH_MODE");
    if (resume != NULL && mode != NULL
        && sscanf(mode, "%d %d %d", &width, &height, &run_bpp) == 3) {
        if (!finder_try_mode_bpp(width, height, run_bpp)
            && !finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H)) return 1;
    } else if (video_override) {
        if (!finder_set_mode(width, height)) {
            return 1;
        }
    } else {
        prefs_get(&saved);
        if (!finder_try_mode_bpp(saved.width, saved.height, saved.bpp)) {
            if (saved.width != FINDER_RES_VGA_W
                || saved.height != FINDER_RES_VGA_H) {
                plat_log(
                        "DOS Finder: saved %dx%d %d-bit failed, trying %dx%d",
                        saved.width, saved.height, saved.bpp,
                        FINDER_RES_VGA_W, FINDER_RES_VGA_H);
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
    boot_step("Setting video mode...", 1, 5);
    boot_step("Starting sandbox...", 2, 5);

    started = plat_msec();
    result = ui_init();
    plat_log_step(started, "ui_init: %s", result ? "ok" : "failed (backbuffer)");
    if (!result) {
        boot_end();
        GrEventUnInit();
        GrSetMode(GR_default_text);
        return 1;
    }
    for (i = 1; i < argc; i++) {
        if (debug_redraw_switch(argv[i])) ui_redraw_debug_set(1);
        if (perf_switch(argv[i])) perf_set(1);
        if (mem_switch(argv[i])) mem_set(1);
    }
    boot_step("Loading icons and cursors...", 3, 5);
    started = plat_msec();
    app_init();
    plat_log_step(started, "app_init");
    boot_step("Scanning Desktop folder...", 4, 5);
    started = plat_msec();
    desktop_init();
    plat_log_step(started, "desktop scan");
    started = plat_msec();
    menus_init();
    app_sync_menus();
    plat_log_step(started, "menus");
    boot_step("Building desktop...", 5, 5);
    if (session_enabled() || resume != NULL) {
        boot_step("Restoring windows...", 5, 5);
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
    if (resume == NULL) first_use_show();
    ui_frame();

    ui = ui_get();
    saver_init(&saver, (unsigned long)GrMsecTime());
    for (;;) {
        if (app_should_quit() || app_run_pending()) {
            break;
        }
        if (saver.active || ui->dirty || ui_is_tracking()) {
            long horizon, soon;
            horizon = GrMsecTime() + 60000L;
            soon = app_players_wake(horizon);
            soon = menu_shift_wake(soon);
            if (soon != horizon) {
                ui_wait_event(&ev, soon);
            } else {
                GrEventRead(&ev);
            }
        } else {
            long wake, rep;
            wake = ui_clock_wake_ms();
            rep = ui_scroll_repeat_ms();
            if (rep >= 0 && (long)(rep - wake) < 0) {
                wake = rep;
            }
            wake = app_calc_wake_ms(wake);
            wake = app_players_wake(wake);
            prefs_get(&saved);
            remaining = saver_remaining(&saver, &saved,
                                         (unsigned long)GrMsecTime());
            if (remaining >= 0 && (long)(wake - GrMsecTime()) > remaining) {
                wake = GrMsecTime() + remaining;
            }
            wake = menu_shift_wake(wake);
            ui_wait_event(&ev, wake);
        }
        prefs_get(&saved);
        input = ev.type == GREV_KEY || ev.type == GREV_MOUSE
                || ev.type == GREV_MMOVE;
        transition = saver_step(&saver, &saved, (unsigned long)GrMsecTime(),
                                input || ev.type == GREV_WMEND,
                                saver_busy(ui));
        if (transition > 0) {
            ui_cursor_blank(1);
            blank_screen();
        }
        if (saver.active) {
            app_players_tick();
            if (ev.type == GREV_EXPOSE) blank_screen();
            if (app_players_wake(0x7fffffffL) == 0x7fffffffL) {
                GrSleep(10);
            }
            continue;
        }
        if (transition < 0) {
            if (ev.type == GREV_MOUSE || ev.type == GREV_MMOVE) {
                ui->mouse_x = (int)ev.p2;
                ui->mouse_y = (int)ev.p3;
            }
            ui_keyboard_activity();
            ui_mark_dirty();
            ui_frame();
            ui_cursor_blank(0);
            ui_cursor_update(ui->mouse_x, ui->mouse_y);
            if (input) continue;
        }
        if (ev.type != GREV_NULL) {
            perf_clear(PERF_DISPATCH);
            perf_begin(PERF_DISPATCH);
            ui_dispatch(&ev);
            perf_end(PERF_DISPATCH);
        }
        menus_poll_shift();
        ui_scroll_repeat_tick();
        app_calc_tick();
        app_settings_tick();
        app_players_tick();
        if (ui->dirty || ui_is_tracking()) {
            ui_frame();
        }
        ui_clock_refresh();
    }

    plat_log("Quit");
    app_players_shutdown();
    picture_shutdown();
    app_connection_files_close();
    ui_shutdown();
    GrMouseEraseCursor();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    app_connections_close();
    plat_shutdown();
    return app_run_pending() ? 77 : 0;
}
