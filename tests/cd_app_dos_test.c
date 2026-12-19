#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "apps/cd/provider.h"
#include "host/activity.h"
#include "apps/cd/menu.h"
#include "host/app_module.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "saver/saver.h"
#include "saver/view.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"

static FILE *report;
static void (*finder_idle)(void);
static long (*finder_idle_wake)(long);
static long dismiss_at;
static int checks, failures;

static void
check(int ok, const char *label)
{
    checks++;
    if (!ok) {
        failures++;
    }
    fprintf(report, "%s %s\n", ok ? "OK" : "FAIL", label);
    fflush(report);
}

static void
modal_idle(void)
{
    finder_idle();
    if (ui_get()->dialog_open && GrMsecTime() >= dismiss_at) {
        GrEventParEnqueue(GREV_KEY, GrKey_Escape, 0, 0, 0);
    }
}

static long
modal_wake(long until)
{
    long wake = finder_idle_wake(until);
    long dismiss = dismiss_at ? dismiss_at : GrMsecTime();

    return ui_get()->dialog_open && dismiss < wake ? dismiss : wake;
}

static unsigned long
playing_frame(void)
{
    unsigned long frame;
    int playing, paused;

    if (plat_cd_position('D', &frame, &playing, &paused) != 0 || !playing || paused) {
        return 0;
    }
    return frame;
}

static void
run_normal_until(long deadline)
{
    GrEvent ev;

    do {
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime());
        ui_wait_event(&ev, app_module_wake(DF_APP_WORK_NORMAL, deadline));
    } while (GrMsecTime() < deadline);
}

int
main(int argc, char **argv)
{
    FinderPrefs prefs;
    FinderSaver saver;
    GrEvent ev;
    UiState *ui;
    unsigned long before, after;
    unsigned long long baseline;
    long end;
    uint32_t op;
    int folder, slot, transition;

    (void)argc;
    report = fopen("CDAPP.OUT", "w");
    if (report == NULL) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("CDAPP.LOG");
    if (plat_init() != 0 || !finder_try_mode_bpp(640, 480, 8)) return 1;
    prefs_load();
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) return 1;
    app_init();
    menus_init();
    prefs_get(&prefs);
    prefs.menutitle = 1;
    prefs_set(&prefs);
    ui = ui_get();
    finder_idle = ui->handlers.idle_tick;
    finder_idle_wake = ui->handlers.idle_wake;
    ui->handlers.idle_tick = modal_idle;
    ui->handlers.idle_wake = modal_wake;

    check(plat_drive_kind('D') == PLAT_DRIVE_CDROM,
          "DOSBox-X mounts the audio CD image");
    check(app_catalog_cached("CDPLAYER.APP", NULL, 0) && app_module_cd() == NULL,
          "startup catalogs CD Player without loading it");
    folder = app_open_folder("D:/", -1, -1);
    baseline = plat_block_direct_bytes();
    check(folder >= 0, "Finder opens the CD folder");
    app_launch_id("CDPLAYER.APP");
    slot = ui_window_front();
    menus_apply_front();
    check(strcmp(ui_get()->menu_context, "CD-Player") == 0,
          "CD-Player uses its manifest menu title");
    check(slot >= 0 && slot != folder && cdplay_front_is() && cdplay_track_count() == 2
              && app_module_cd() != NULL && plat_block_direct_bytes() > baseline,
          "launch from DF preserves the front CD folder's drive");
    if (slot < 0 || cdplay_track_count() != 2) {
        goto done;
    }

    check(app_menu_owner() != 0 && ui->menus[0].glyph.draw
              && ui->menus[0].items[0].command == CMD_ABOUT
              && strcmp(ui->menus[3].title, "Tracks") == 0 && ui->menus[3].more
              && ui->submenu.more,
          "Finder prepends DF to the bundle's Controls, Tracks and drive menus");
    check(menus_shortcut_command(GrKey_Space) == CMD_CD_PLAY
              && ui_menu_row(&ui->menus[3], 1)->command == CMD_CD_TRACK_BASE + 1,
          "CD shortcuts and extended track rows use the bundle command range");
    menus_handle_command(CMD_CD_TRACK_BASE);
    check(cdplay_track_selected() == 0 && app_menu_checked(CMD_CD_TRACK_BASE) == 1,
          "the bundle routes track commands and checks the playing track");

    check(finder_open_item("D:/Track 01", FS_ATTR_TRACK) >= 0 && cdplay_is_playing()
              && cdplay_track_selected() == 0,
          "opening a track from the CD folder starts track one");
    before = playing_frame();
    dismiss_at = GrMsecTime() + 3900;
    ui_alert("CD Player modal playback check");
    dismiss_at = 0;
    after = playing_frame();
    fprintf(report, "Modal playback frames: %lu to %lu\n", before, after);
    check(after > before + 75 && cdplay_is_playing(),
          "the disc continues playing during a Finder alert");
    check(cdplay_track_selected() == 1, "the modal scheduler advances to track two");

    prefs_get(&prefs);
    prefs.saver = 1;
    prefs.savermin = 1;
    prefs_set(&prefs);
    before = playing_frame();
    saver_view_init();
    end = GrMsecTime() + 900;
    saver_init(&saver, (unsigned long)GrMsecTime() - 60000ul);
    transition = saver_step(&saver, &prefs, (unsigned long)GrMsecTime(), 0, 0);
    check(saver.active && transition == SAVER_START, "screensaver starts");
    while (saver.active && GrMsecTime() < end) {
        app_screensaver_frame(prefs.saverstyle, transition, 0);
        ui_wait_event(&ev, app_module_wake(DF_APP_WORK_SCREENSAVER, end));
        transition = saver_step(&saver, &prefs, (unsigned long)GrMsecTime(), 0, 0);
    }
    after = playing_frame();
    fprintf(report, "Screensaver playback frames: %lu to %lu\n", before, after);
    check(before > 0 && after > before && cdplay_track_selected() == 1,
          "the disc continues playing during the active screensaver");
    check(saver_step(&saver, &prefs, (unsigned long)GrMsecTime(), 1, 0) == SAVER_WAKE
              && cdplay_is_playing(),
          "waking the screensaver preserves playback");

    ui->active_win = -1;
    before = playing_frame();
    run_normal_until(GrMsecTime() + 350);
    check(playing_frame() > before && cdplay_is_playing(),
          "audio CD keeps playing without window focus");
    end = GrMsecTime() + 6500;
    while (cdplay_is_playing() && GrMsecTime() < end) {
        run_normal_until(GrMsecTime() + 100);
    }
    after = playing_frame();
    fprintf(report, "Last track: frame %lu, app playing %d, drive busy %d\n", after,
            cdplay_is_playing(), plat_cd_busy('D'));
    check(!cdplay_is_playing() && !plat_cd_busy('D') && cdplay_track_selected() == 1,
          "the last track stops without wrapping");

    check(cdplay_open_track('D', 1) == slot && cdplay_is_playing(),
          "selecting another track restarts the disc in the same window");
    op = 0;
    check(app_file_hold_begin("Copy", "C:/", &op) == 0 && cdplay_is_playing(),
          "copy from another drive leaves the disc playing");
    app_activity_release_op(op);
    op = 0;
    check(app_file_hold_begin("Copy", "D:/", &op) == 0 && !cdplay_is_playing(),
          "copy from the playing drive holds the disc");
    app_activity_release_op(op);
    check(cdplay_is_playing(), "releasing the copy hold resumes the disc");
    fprintf(report, "CD Player DPMI bytes: %llu\n",
            plat_block_direct_bytes() - baseline);
    ui_window_raise(slot);
    menus_apply_front();
    ui_close_window(slot);
    check(ui->menus[3].more == NULL && ui->submenu.more == NULL,
          "closing CD Player drops extended menu rows before bundle unload");
    app_module_collect();
    run_normal_until(GrMsecTime() + 450);
    check(!plat_cd_busy('D') && !cdplay_is_playing(),
          "close stops the drive and scheduled playback");
    check(app_module_cd() == NULL && plat_block_direct_bytes() == baseline,
          "closing releases the CD Player DPMI pages");
    slot = cdplay_open_track('D', 2);
    check(slot >= 0 && cdplay_is_playing() && cdplay_track_selected() == 1,
          "CD Player reopens after unload");

done:
    app_module_shutdown();
    check(!app_module_cd() && !plat_cd_busy('D')
              && plat_block_direct_bytes() == baseline,
          "host shutdown releases the disc and app pages");
    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    plat_log_close();
    fprintf(report, "%d checks, %d failures\nRESULT %s\n", checks, failures,
            failures ? "FAIL" : "OK");
    fclose(report);
    return failures != 0;
}
