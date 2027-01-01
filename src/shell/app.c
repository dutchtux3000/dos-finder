#include "saver/view.h"
#include "shell/connections.h"
#include "fileui/fileui.h"
#include "shell/window.h"
#include <string.h>
#include "apps/help/window.h"
#include "host/app_module.h"
#include "finder_app.h"
#include <mgrx.h>
#include "ui/finderui.h"
#include "ui/input_backend.h"
#include "shell/app.h"
#include "shell/session.h"
#include "shell/prefs.h"
#include "shell/menus.h"
#include "platform/plat.h"
#include "platform/perf.h"
#include "platform/memmeter.h"
#include "platform/plat_clip.h"
#include "apps/editor/editor.h"
#include "apps/mixer/mixer.h"
#include "shell/selection.h"

static int g_quit;
static unsigned g_display_generation;

static void
fill_display(DfAppDisplayInfo *info)
{
    int h;

    memset(info, 0, sizeof(*info));
    info->size = sizeof(*info);
    info->x = 0;
    info->y = UI_MENUBAR_H;
    info->w = GrScreenX();
    h = GrScreenY() - UI_MENUBAR_H;
    if (h < 0) {
        h = 0;
    }
    info->h = h;
    info->depth = (uint32_t)finder_screen_bpp();
    info->indexed = (GrColorInfo != NULL && !GrColorInfo->RGBmode) ? 1u : 0u;
    info->generation = g_display_generation;
}

static void
display_will(void)
{
    DfAppDisplayInfo info;

    fill_display(&info);
    app_module_display(&info, DF_APP_EVENT_DISPLAY_WILL_CHANGE, 0);
}

static int
display_matches(int oldw, int oldh, int oldbpp)
{
    int now;

    now = finder_bpp_label(finder_screen_bpp());
    if (now == 0) {
        now = finder_screen_bpp();
    }
    return GrScreenX() == oldw && GrScreenY() == oldh && now == oldbpp;
}

static void
display_did(int outcome)
{
    DfAppDisplayInfo info;

    g_display_generation++;
    if (g_display_generation == 0) {
        g_display_generation = 1;
    }
    fill_display(&info);
    app_module_display(&info, DF_APP_EVENT_DISPLAY_DID_CHANGE, outcome);
}

static int
filter_event(GrEvent *ev)
{
    UiInputEvent input = ui_input_from_event(ev);

    app_selection_observe_event(ev);
    return help_route(&input);
}

static void
prepare_frame(void)
{
    app_connection_files_update();
    app_module_prepare_frame();
    menus_apply_front();
}

static void
window_pressed(UiWindow *w)
{
    if (w->kind == UI_WK_FOLDER) {
        app_deselect_desktop();
    }
}

static void
media_changed(int volume)
{
    desktop_rebuild();
    app_info_refresh_volume(volume);
}

void
app_screensaver_frame(int style, int transition, int exposed)
{
    perf_loop_pause();
    saver_view_draw(style, transition, exposed);
    perf_loop_resume();
    app_module_idle();
    app_module_tick(DF_APP_WORK_SCREENSAVER, (unsigned long)GrMsecTime());
}

static void
modal_idle_tick(void)
{
    app_module_idle();
    app_module_tick(DF_APP_WORK_MODAL, (unsigned long)GrMsecTime());
}

static long
modal_idle_wake(long until)
{
    return app_module_wake(DF_APP_WORK_MODAL, until);
}

void
app_init(void)
{
    UiHandlers handlers;

    memset(&handlers, 0, sizeof(handlers));
    handlers.prepare_frame = prepare_frame;
    handlers.event_filter = filter_event;
    handlers.shortcut_command = menus_shortcut_command;
    handlers.command = menus_handle_command;
    handlers.command_checked = app_view_checked;
    handlers.request_quit = app_request_quit;
    handlers.window_pressed = window_pressed;
    handlers.desktop_selected = app_deselect_folders;
    handlers.desktop_open = app_open_desk_icon;
    handlers.drag_update = app_drag_update;
    handlers.drag_drop = app_drag_drop;
    handlers.drag_ghosts = app_drag_ghosts;
    handlers.marquee_update = app_marquee_update;
    handlers.marquee_end = app_marquee_end;
    handlers.key = app_handle_key;
    fileui_picker_media_handler(media_changed);
    fileui_picker_hidden_handler(prefs_show_hidden);
    handlers.idle_tick = modal_idle_tick;
    handlers.idle_wake = modal_idle_wake;
    handlers.menu_prepare = app_menu_prepare;
    handlers.window_destroyed = app_module_window_destroyed;
    handlers.zoom_close = app_arm_zoom_close;
    ui_set_handlers(&handlers);
    mem_set_app_reader(app_module_memory);
    g_quit = 0;
    fs_init();
    app_connections_init();
    session_transient_paths(app_connection_copy_path);
    plat_clip_init();
    g_display_generation = 1;
    {
        DfAppDisplayInfo info;

        fill_display(&info);
        app_module_display(&info, 0, 0);
    }
}

int
app_confirm_exit(void)
{
    return app_info_save_all() && app_module_confirm_shutdown();
}

static void
close_exit_folders(UiState *ui)
{
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_FOLDER
            && ui->windows[i].close_query != NULL
            && ui->windows[i].close_query(&ui->windows[i])) {
            ui_window_destroy(i);
        }
    }
}

void
app_request_quit(void)
{
    UiState *ui;

    ui = ui_get();
    if (ui->dialog_open) {
        return;
    }
    if (ui_confirm("Are you sure you want to quit?", "Cancel", "Quit") != 2) {
        return;
    }
    if (!app_confirm_exit()) {
        return;
    }
    if (session_save_windows() != 0) {
        if (ui_confirm("Cannot save open windows. Quit anyway?", "Cancel", "Quit")
            != 2) {
            return;
        }
    }
    close_exit_folders(ui);
    mixer_save_on_quit();
    g_quit = 1;
}

static void
restore_power_desktop(void)
{
    boot_end();
    ui_mark_dirty();
    ui_frame();
}

void
app_request_power(int reboot)
{
    UiState *ui;
    const char *action;

    if (!plat_is_dos() || app_run_pending() || g_quit) return;
    ui = ui_get();
    action = reboot ? "Reboot" : "Shut Down";
    if (ui->dialog_open
        || ui_confirm(reboot ? "Reboot the computer?" : "Shut down the computer?",
                      "Cancel", action)
               != 2
        || !app_confirm_exit()) {
        return;
    }
    mixer_save_on_quit();
    boot_power_begin(reboot);
    boot_step("Saving window state...", 1, 4);
    if (session_save_windows() != 0) {
        restore_power_desktop();
        if (ui_confirm(reboot ? "Cannot save open windows. Reboot anyway?"
                              : "Cannot save open windows. Shut down anyway?",
                       "Cancel", action)
            != 2) {
            return;
        }
        boot_power_begin(reboot);
    }
    if (!app_queue_power(reboot)) {
        restore_power_desktop();
        ui_error("Cannot send the power request to FINDER.EXE.");
        return;
    }
    boot_step("Closing Finder...", 2, 4);
    close_exit_folders(ui);
}

int
app_open_document(const char *logical)
{
    return editor_open_path(logical);
}

int
app_should_quit(void)
{
    return g_quit;
}

static int
app_set_video_impl(int width, int height, int bpp)
{
    int oldw, oldh, oldbpp, changed, now;

    oldw = GrScreenX();
    oldh = GrScreenY();
    /* 15-bit uses the 16-bit label. */
    oldbpp = finder_bpp_label(finder_screen_bpp());
    if (oldbpp == 0) {
        oldbpp = finder_screen_bpp();
    }
    if (oldw == width && oldh == height && oldbpp == bpp) {
        return FINDER_TRUE;
    }

    display_will();
    saver_view_shutdown();
    GrMouseEraseCursor();
    ui_cursors_shutdown();
    GrEventUnInit();
#ifdef __DJGPP__
    GrSetMode(GR_default_text);
#endif
    if (!finder_try_mode_bpp(width, height, bpp)) {
        if (!finder_try_mode_bpp(oldw, oldh, oldbpp)) {
            finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H);
        }
        finder_init_input();
        finder_restore_gfx();
        prefs_apply();
        now = finder_bpp_label(finder_screen_bpp());
        if (now == 0) {
            now = finder_screen_bpp();
        }
        changed = (GrScreenX() != oldw || GrScreenY() != oldh || now != oldbpp);
        if (changed) {
            /* Screen size or depth changed, so rebuild the backbuffer. */
            if (!ui_recreate_backbuffer()) {
                display_did(-1);
                return -1;
            }
            ui_clamp_windows();
            desktop_rebuild();
        }
        display_did(changed ? -1 : 0);
        ui_mark_dirty();
        return FINDER_FALSE;
    }
    if (!ui_recreate_backbuffer()) {
        GrMouseEraseCursor();
        GrEventUnInit();
#ifdef __DJGPP__
        GrSetMode(GR_default_text);
#endif
        if (!finder_try_mode_bpp(oldw, oldh, oldbpp) || !ui_recreate_backbuffer()) {
            finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H);
            ui_recreate_backbuffer();
        }
        finder_init_input();
        finder_restore_gfx();
        prefs_apply();
        display_did(display_matches(oldw, oldh, oldbpp) ? 0 : -1);
        return -1;
    }
    finder_init_input();
    finder_restore_gfx();
    prefs_apply();
    ui_clamp_windows();
    desktop_rebuild();
    display_did(1);
    ui_mark_dirty();
    return FINDER_TRUE;
}

int
app_set_video(int width, int height, int bpp)
{
    unsigned long started;
    int result, oldw, oldh, oldbpp;

    oldw = GrScreenX();
    oldh = GrScreenY();
    oldbpp = finder_screen_bpp();
    started = plat_msec();
    result = app_set_video_impl(width, height, bpp);
    plat_log_step(started,
                  "Settings mode %dx%d %d-bit: result %d, previous mode restored: %s",
                  width, height, bpp, result,
                  result == 1 ? "not needed"
                              : (GrScreenX() == oldw && GrScreenY() == oldh
                                         && finder_screen_bpp() == oldbpp
                                     ? "yes"
                                     : "no"));
    return result;
}
