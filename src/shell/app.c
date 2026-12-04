#include "shell/connections.h"
#include "fileui/fileui.h"
#include "shell/window.h"
#include <string.h>
#include "apps/help/window.h"
#include <mgrx.h>
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/session.h"
#include "shell/prefs.h"
#include "shell/menus.h"
#include "platform/plat.h"
#include "platform/perf.h"
#include "platform/plat_clip.h"
#include "apps/editor/editor.h"
#include "apps/picture/picture.h"
#include "apps/sound/sound.h"
#include "apps/cd/cdplay.h"
#include "apps/mixer/mixer.h"
#include "shell/selection.h"

static int g_quit;

static int
filter_event(GrEvent *ev)
{
    app_selection_observe_event(ev);
    return help_route(ev);
}

static void
prepare_frame(void)
{
    app_connection_files_update();
    picture_sync_palette();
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
app_players_tick(void)
{
    perf_clear(PERF_PLAYERS);
    perf_begin(PERF_PLAYERS);
    sound_tick();
    cdplay_tick();
    perf_end(PERF_PLAYERS);
}

long
app_players_wake(long until)
{
    until = sound_wake_ms(until);
    return cdplay_wake_ms(until);
}

void
app_players_shutdown(void)
{
    sound_shutdown();
    cdplay_shutdown();
}

static int
front_cd(void)
{
    FolderView *m;
    int letter;

    m = app_selection_front_folder();
    if (m != NULL && m->path != NULL) {
        letter = fs_volume_of(m->path);
        if (letter != 0 && plat_drive_kind(letter) == PLAT_DRIVE_CDROM) {
            return letter;
        }
    }
    return 0;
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
    handlers.idle_tick = app_players_tick;
    handlers.idle_wake = app_players_wake;
    handlers.zoom_close = app_arm_zoom_close;
    ui_set_handlers(&handlers);
    g_quit = 0;
    fs_init();
    app_connections_init();
    session_transient_paths(app_connection_copy_path);
    plat_clip_init();
}

void
app_cd_player(void)
{
    cdplay_show(front_cd());
}

void
app_request_quit(void)
{
    UiState *ui;
    int i;
    ui = ui_get();
    if (ui->dialog_open) {
        return;
    }
    if (ui_confirm("Are you sure you want to quit?", "Cancel", "Quit") != 2) {
        return;
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_DOCUMENT) {
            if (!editor_confirm_close(&ui->windows[i])) {
                return;
            }
        }
    }
    if (session_save_windows() != 0) {
        if (ui_confirm("Cannot save open windows. Quit anyway?",
                       "Cancel", "Quit") != 2) {
            return;
        }
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) continue;
        if (ui->windows[i].kind == UI_WK_DOCUMENT) {
            editor_dispose(&ui->windows[i]);
            ui_window_destroy(i);
        } else if (ui->windows[i].kind == UI_WK_FOLDER
                   && ui->windows[i].close_query != NULL
                   && ui->windows[i].close_query(&ui->windows[i])) {
            ui_window_destroy(i);
        }
    }
    mixer_save_on_quit();
    g_quit = 1;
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
                picture_rebind();
                return -1;
            }
            ui_clamp_windows();
            desktop_rebuild();
        }
        picture_rebind();
        ui_mark_dirty();
        return FINDER_FALSE;
    }
    if (!ui_recreate_backbuffer()) {
        GrMouseEraseCursor();
        GrEventUnInit();
#ifdef __DJGPP__
        GrSetMode(GR_default_text);
#endif
        if (!finder_try_mode_bpp(oldw, oldh, oldbpp)
            || !ui_recreate_backbuffer()) {
            finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H);
            ui_recreate_backbuffer();
        }
        finder_init_input();
        finder_restore_gfx();
        prefs_apply();
        picture_rebind();
        return -1;
    }
    finder_init_input();
    finder_restore_gfx();
    prefs_apply();
    ui_clamp_windows();
    desktop_rebuild();
    picture_rebind();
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
                  result == 1 ? "not needed" :
                  (GrScreenX() == oldw && GrScreenY() == oldh
                   && finder_screen_bpp() == oldbpp ? "yes" : "no"));
    return result;
}
