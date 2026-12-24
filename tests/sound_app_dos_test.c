#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "apps/editor/editor.h"
#include "apps/sound/menu.h"
#include "apps/sound/provider.h"
#include "host/app_module.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "saver/saver.h"
#include "saver/view.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "dos_folder_menu.h"

static FILE *report;
static void (*finder_idle)(void);
static long (*finder_idle_wake)(long);
static long dismiss_at;
static int checks, failures, writes;
static int busy_alerts, watch_rejected_open, rate_alerts, followup_modal;

int __real_plat_audio_write(const void *pcm, int bytes);
int __wrap_plat_audio_write(const void *pcm, int bytes);

int
__wrap_plat_audio_write(const void *pcm, int bytes)
{
    int rc = __real_plat_audio_write(pcm, bytes);

    if (rc == 0) {
        writes++;
    }
    return rc;
}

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
    UiState *ui;

    finder_idle();
    if (watch_rejected_open) {
        ui = ui_get();
        if (ui->dialog_open) {
            if (strstr(ui->dialog.message,
                       "The sample rate is outside 8000 to 45454 Hz.")
                != NULL) {
                rate_alerts++;
            } else if (strstr(ui->dialog.message,
                              "Another application is using the sound card.")) {
                busy_alerts++;
            }
            ui->dialog_open = 0;
            return;
        }
        if (ui->modal.open) {
            followup_modal = 1;
        }
    }
    if (watch_rejected_open || (dismiss_at && GrMsecTime() >= dismiss_at)) {
        GrEventParEnqueue(GREV_KEY, GrKey_Escape, 0, 0, 0);
    }
}

static long
modal_wake(long until)
{
    long wake = finder_idle_wake(until);
    long dismiss = dismiss_at ? dismiss_at : GrMsecTime();

    return dismiss < wake ? dismiss : wake;
}

static void
normal_work(long duration)
{
    GrEvent ev;
    long end = GrMsecTime() + duration;

    do {
        app_module_idle();
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime());
        ui_wait_event(&ev, app_module_wake(DF_APP_WORK_NORMAL, end));
    } while (GrMsecTime() < end);
}

static void
assert_playback(int before, const char *label)
{
    fprintf(report, "PCM periods submitted: %d\n", writes - before);
    check(writes - before >= 4 && sound_is_playing(), label);
}

int
main(int argc, char **argv)
{
    FinderPrefs prefs;
    FinderSaver saver;
    GrEvent ev;
    UiState *ui;
    unsigned long long baseline;
    long end;
    int slot, folder, before, transition, owner;

    (void)argc;
    report = fopen("SNDAPP.OUT", "w");
    if (report == NULL) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("SNDAPP.LOG");
    if (plat_init() != 0 || !finder_try_mode_bpp(640, 480, 8)) return 1;
    prefs_load();
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) return 1;
    app_init();
    menus_init();
    ui = ui_get();
    finder_idle = ui->handlers.idle_tick;
    finder_idle_wake = ui->handlers.idle_wake;
    ui->handlers.idle_tick = modal_idle;
    ui->handlers.idle_wake = modal_wake;

    prefs_get(&prefs);
    prefs.menutitle = 1;
    prefs.soundbg = 1;
    prefs.saver = 1;
    prefs.savermin = 1;
    prefs_set(&prefs);
    baseline = plat_block_direct_bytes();
    check(app_catalog_cached("SOUND.APP", NULL, 0) && app_module_sound() == NULL,
          "startup catalogs Sound Player without loading it");
    watch_rejected_open = 1;
    check(editor_open_path("C:/RATE48.MP3") < 0 && rate_alerts == 1,
          "opening a 48 kHz MP3 shows Sound Player's sample-rate error once");
    watch_rejected_open = 0;
    check(!followup_modal, "the failed associated open does not show Open With");
    app_module_collect();
    check(app_module_sound() == NULL && plat_block_direct_bytes() == baseline,
          "failed MP3 open releases the Sound Player and decoder pages");

    dismiss_at = GrMsecTime() + 200;
    app_launch_id("SOUND.APP");
    app_module_collect();
    check(GrMsecTime() >= dismiss_at && app_module_sound() == NULL
              && plat_block_direct_bytes() == baseline,
          "launch from Applications opens the picker and cancellation unloads the app");
    dismiss_at = 0;
    slot = editor_open_path("C:/TONE.WAV");
    menus_apply_front();
    check(strcmp(ui_get()->menu_context, "Sound Player") == 0,
          "Sound Player uses its manifest menu title");
    check(slot >= 0 && sound_front_is() && app_module_sound() != NULL
              && plat_block_direct_bytes() > baseline,
          "opening a WAV loads the app and decoder");
    if (slot < 0 || !sound_is_playing()) {
        check(0, "Sound Blaster playback starts");
        goto done;
    }
    check(app_menu_owner() != 0 && ui->nmenus == 5 && ui->menus[0].glyph.draw
              && ui->menus[0].items[0].command == CMD_ABOUT
              && strcmp(ui->menus[2].title, "Controls") == 0
              && strcmp(ui->menus[2].items[0].label, "Pause") == 0,
          "Finder prepends DF to the Sound Player bundle menu");
    check(menus_shortcut_command(GrKey_Space) == CMD_SND_PLAY
              && menus_shortcut_command(GrKey_Control_S) == CMD_SND_STOP
              && menus_shortcut_command(GrKey_Alt_F7) == CMD_SEARCH,
          "bundle shortcuts and global Search are available");
    menus_handle_command(menus_shortcut_command(GrKey_Space));
    menus_apply_front();
    check(!sound_is_playing() && strcmp(ui->menus[2].items[0].label, "Play") == 0,
          "bundle command pauses and updates the Controls menu");
    check(app_open_bundle("PEER.APP") == 0,
          "paused player rejects a competing SDK app");
    app_module_collect();
    menus_handle_command(menus_shortcut_command(GrKey_Space));
    menus_apply_front();
    check(sound_is_playing() && strcmp(ui->menus[2].items[0].label, "Pause") == 0,
          "bundle command resumes and updates the Controls menu");
    check(app_menu_checked(CMD_SND_SOUNDBG) == 1,
          "the bundle menu shows the current background preference");
    menus_handle_command(CMD_SND_SOUNDBG);
    check(app_menu_checked(CMD_SND_SOUNDBG) == 0,
          "bundle command saves and unchecks the background preference");
    menus_handle_command(CMD_SND_SOUNDBG);
    check(app_menu_checked(CMD_SND_SOUNDBG) == 1,
          "bundle command restores the background preference");
    fprintf(report, "App and decoder DPMI bytes: %llu\n",
            plat_block_direct_bytes() - baseline);
    before = writes;
    normal_work(500);
    assert_playback(before, "PCM playback in the normal loop");

    folder = app_open_folder("C:/", -1, -1);
    if (select_folder_file(folder, "TONE.WAV")) {
        before = writes;
        check(folder_menu_responsive(report, folder),
              "folder File menu responds with Sound Player in the background");
        assert_playback(before, "PCM playback continues while the folder has focus");
    } else {
        check(0, "select the WAV in the folder window");
    }
    if (folder >= 0) {
        ui_close_window(folder);
    }
    ui_window_raise(slot);

    before = writes;
    dismiss_at = GrMsecTime() + 650;
    ui_alert("Sound Player modal playback check");
    assert_playback(before, "PCM playback during a Finder alert");

    before = writes;
    dismiss_at = GrMsecTime() + 650;
    menus_apply_front();
    menus_handle_command(CMD_OPEN);
    normal_work(0);
    assert_playback(before, "PCM playback inside Sound Player's deferred Open picker");

    before = writes;
    saver_view_init();
    end = GrMsecTime() + 650;
    saver_init(&saver, (unsigned long)GrMsecTime() - 60000ul);
    transition = saver_step(&saver, &prefs, (unsigned long)GrMsecTime(), 0, 0);
    check(saver.active && transition == SAVER_START, "screensaver starts");
    while (saver.active && GrMsecTime() < end) {
        app_screensaver_frame(prefs.saverstyle, transition, 0);
        ui_wait_event(&ev, app_module_wake(DF_APP_WORK_SCREENSAVER, end));
        transition = saver_step(&saver, &prefs, (unsigned long)GrMsecTime(), 0, 0);
    }
    assert_playback(before, "PCM playback during the active screensaver");
    check(saver_step(&saver, &prefs, (unsigned long)GrMsecTime(), 1, 0) == SAVER_WAKE
              && sound_is_playing(),
          "waking the screensaver preserves playback");

    prefs.soundbg = 0;
    prefs_set(&prefs);
    ui->active_win = -1;
    before = writes;
    normal_work(150);
    check(!sound_is_playing() && writes == before,
          "focus policy pauses background playback");
    ui_window_raise(slot);
    normal_work(250);
    check(sound_is_playing() && writes > before,
          "focusing the player resumes playback");

    check(finder_open_app("C:/TONES.ZIP/TONE.WAV", "SOUND.APP", 0) == slot
              && sound_is_playing(),
          "a ZIP sound replaces playback in the same window");
    before = writes;
    ui_close_window(slot);
    app_module_collect();
    normal_work(150);
    check(!sound_is_playing() && !plat_audio_ready() && writes == before,
          "closing stops the stream and cancels scheduled writes");
    check(app_module_sound() == NULL && plat_block_direct_bytes() == baseline,
          "closing releases the Sound Player and WAV decoder DPMI pages");
    ui_focus_desktop();
    menus_apply_front();
    check(app_menu_owner() == 0 && ui->menus[0].glyph.draw
              && strcmp(ui->menus[3].title, "View") == 0,
          "closing Sound Player restores the Finder bar and keeps DF");
    check(app_open_bundle("OWNER.APP") == 0, "SDK app acquires after player close");
    owner = ui->active_win;
    watch_rejected_open = 1;
    slot = editor_open_path("C:/TONE.WAV");
    check(slot >= 0 && !sound_is_playing() && busy_alerts == 1,
          "busy WAV stays stopped and shows the busy alert");
    check(editor_open_path("C:/TONE.MID") == slot && !sound_is_playing()
              && busy_alerts == 2,
          "direct MIDI also respects the SDK owner");
    watch_rejected_open = 0;
    check(ui_close_window(owner), "close SDK owner without audio_close");
    app_module_collect();
    check(!sound_is_playing(), "release does not start the waiting player");
    menus_apply_front();
    menus_handle_command(CMD_SND_PLAY);
    check(sound_is_playing(), "explicit MIDI retry acquires after owner unload");
    check(app_open_bundle("PEER.APP") == 0, "direct MIDI excludes PCM");
    app_module_collect();
    menus_handle_command(CMD_SND_STOP);
    check(editor_open_path("C:/TONE.WAV") == slot && sound_is_playing(),
          "stopping MIDI frees the card for PCM");

done:
    app_module_shutdown();
    check(!app_module_sound() && !plat_audio_ready()
              && plat_block_direct_bytes() == baseline,
          "host shutdown releases the stream and decoder");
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
