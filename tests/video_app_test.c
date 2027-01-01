#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mgrxkeys.h>
#ifdef __DJGPP__
#include <dpmi.h>
#include <go32.h>
#include <sys/farptr.h>
#endif
#include "apps/video/decoder.h"
#include "apps/video/menu.h"
#include "apps/video/stats.h"
#include "fs/fs.h"
#include "apps/editor/editor.h"
#include "host/activity.h"
#include "host/document.h"
#include "host/app_module.h"
#include "platform/plat.h"
#include "platform/plat_input.h"
#include "platform/plat_memory.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/session.h"
#include "shell/types.h"

#ifdef __DJGPP__
static int watch_waits, bios_waits, idle_yields;
void __real___dpmi_yield(void);
void __wrap___dpmi_yield(void);

void
__wrap___dpmi_yield(void)
{
    if (watch_waits) {
        idle_yields++;
    }
    __real___dpmi_yield();
}

int __real___dpmi_int(int vector, __dpmi_regs *regs);
int __wrap___dpmi_int(int vector, __dpmi_regs *regs);

int
__wrap___dpmi_int(int vector, __dpmi_regs *regs)
{
    if (watch_waits && vector == 0x15 && regs->h.ah == 0x86) {
        bios_waits++;
    }
    return __real___dpmi_int(vector, regs);
}
#else
/* The linked decoder reads through libc. Count bytes only during the
 * first open to catch synchronous read-ahead on the UI thread. */
static unsigned long startup_bytes;
static int measure_reads;
ssize_t __real_read(int fd, void *buf, size_t count);
ssize_t __wrap_read(int fd, void *buf, size_t count);

ssize_t
__wrap_read(int fd, void *buf, size_t count)
{
    ssize_t n = __real_read(fd, buf, count);

    if (measure_reads && n > 0) {
        startup_bytes += (unsigned long)n;
    }
    return n;
}

/* MGRX's memory screen has no separate core frame mode or X11 connection. */
GrContext *__real_GrCreateFrameContext(GrFrameMode, int, int, char *[4], GrContext *);
GrContext *__wrap_GrCreateFrameContext(GrFrameMode, int, int, char *[4], GrContext *);
void __wrap_GrSleep(int);
int __wrap_XSetSelectionOwner(void *, unsigned long, unsigned long, unsigned long);

/* Keep the MGRX clipboard conversion and storage on the memory driver. */
int
__wrap_XSetSelectionOwner(void *display, unsigned long selection, unsigned long owner,
                          unsigned long time)
{
    (void)display;
    (void)selection;
    (void)owner;
    (void)time;
    return 1;
}

GrContext *
__wrap_GrCreateFrameContext(GrFrameMode mode, int w, int h, char *memory[4],
                            GrContext *where)
{
    if (mode == GrCoreFrameMode()) {
        mode = GrScreenFrameMode();
    }
    return __real_GrCreateFrameContext(mode, w, h, memory, where);
}

void
__wrap_GrSleep(int msec)
{
    usleep(msec * 1000);
}
#endif

/* Keep the startup clock fixed. The escape limit makes an unbounded
 * animation wait fail the test instead of wedging the entire guest. */
static int freeze_clock, clock_reads;
static unsigned long frozen_at;
unsigned long __real_plat_msec(void);
unsigned long __wrap_plat_msec(void);

unsigned long
__wrap_plat_msec(void)
{
    if (!freeze_clock) return __real_plat_msec();
    return ++clock_reads > 128 ? frozen_at + 1000 : frozen_at;
}

static FILE *report;
static int checks, failures, audio_opens;
static int card_available, card_open, card_held, credits, writes, drains, bad_pcm;
static uint32_t pcm_hash;
static long device_ms = -1;
long __wrap_plat_audio_position_ms(void);

long
__wrap_plat_audio_position_ms(void)
{
    return card_open ? device_ms : -1;
}
static int expected_rate = 44100, expected_channels = 1, period = 1152, fail_write,
           retry_write;
int __wrap_plat_audio_open(int rate, int channels, int bits, int frames,
                           int *got_frames);
void __wrap_plat_audio_close(void);
int __wrap_plat_audio_ready(void);
int __wrap_plat_audio_write(const void *pcm, int bytes);
int __wrap_plat_audio_drain(void);
void __wrap_plat_audio_pause(void);
void __wrap_plat_audio_resume(void);

int
__wrap_plat_audio_open(int rate, int channels, int bits, int frames, int *got_frames)
{
    audio_opens++;
    if (!card_available) return PLAT_AUDIO_NOCARD;
    if (card_open || rate != expected_rate || channels != expected_channels
        || bits != 16 || frames <= 0) {
        bad_pcm++;
    }
    *got_frames = period;
    card_open = FINDER_TRUE;
    pcm_hash = UINT32_C(2166136261);
    writes = 0;
    return PLAT_AUDIO_OK;
}

void
__wrap_plat_audio_close(void)
{
    card_open = card_held = FINDER_FALSE;
}

int
__wrap_plat_audio_ready(void)
{
    return card_open && !card_held && credits > 0;
}

int
__wrap_plat_audio_write(const void *pcm, int bytes)
{
    const unsigned char *data = pcm;
    int i;

    if (!__wrap_plat_audio_ready() || bytes != period * expected_channels * 2) {
        bad_pcm++;
        return -1;
    }
    if (fail_write) return -1;
    if (retry_write) {
        retry_write = FINDER_FALSE;
        return 1;
    }
    for (i = 0; i < bytes; ++i) {
        pcm_hash = (pcm_hash ^ data[i]) * UINT32_C(16777619);
    }
    credits--;
    writes++;
    return 0;
}

int
__wrap_plat_audio_drain(void)
{
    drains++;
    return 0;
}

void
__wrap_plat_audio_pause(void)
{
    card_held = FINDER_TRUE;
}

void
__wrap_plat_audio_resume(void)
{
    card_held = FINDER_FALSE;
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
#ifdef __DJGPP__
    fsync(fileno(report));
#endif
}

static void (*modal_tick)(void);
static int quit_paused;

static void
cancel_quit(void)
{
    UiState *ui = ui_get();

    modal_tick();
    quit_paused = ui->dialog_open && card_open && card_held;
    ui->dialog.result = 1;
    ui->dialog_open = 0;
}

static void
dismiss_alert(void)
{
    ui_get()->dialog_open = 0;
}

static long
wake_now(long until)
{
    (void)until;
    return GrMsecTime();
}

static int
paused(void)
{
    menus_apply_front();
    return strcmp(ui_get()->menus[2].items[0].label, "Play") == 0;
}

static void
check_modal_pause(void)
{
    UiState *ui = ui_get();
    int opens = audio_opens;

    ui->handlers.idle_tick = cancel_quit;
    app_request_quit();
    check(quit_paused && paused(), "Quit to DOS holds video and PCM");
    app_module_idle();
    check(card_open && !card_held && !paused() && audio_opens == opens,
          "cancel quit resumes the same stream");

    menus_handle_command(CMD_VID_PLAY);
    quit_paused = FINDER_FALSE;
    app_request_quit();
    app_module_idle();
    check(quit_paused && card_held && paused(), "cancel quit preserves manual pause");
    menus_handle_command(CMD_VID_PLAY);
    ui->handlers.idle_tick = dismiss_alert;

    ui->modal.open = 1;
    modal_tick();
    check(card_held && paused(), "picker holds video and PCM");
    ui->progress_open = 1;
    ui->modal.open = 0;
    modal_tick();
    check(card_held && paused(), "progress keeps playback paused after picker");
    ui->progress_open = 0;
    app_module_idle();
    check(card_open && !card_held && !paused(),
          "closing last overlay resumes playback");
}

static int
fetch_movie(const char *folder, const char *remote, unsigned long size,
            const char *logical, FILE *file, FsHooks *hooks)
{
    char path[PLAT_PATH_N], bytes[2048];
    FILE *source;
    size_t n;
    int rc;

    (void)folder;
    (void)remote;
    (void)size;
    (void)logical;
    (void)hooks;
    if (plat_host_path("C:/AUDIO.MPG", path, sizeof(path))) return -1;
    source = fopen(path, "rb");
    if (!source) return -1;
    while ((n = fread(bytes, 1, sizeof(bytes), source)) > 0) {
        if (fwrite(bytes, 1, n, file) != n) break;
    }
    rc = ferror(source) || ferror(file);
    fclose(source);
    return rc;
}

static void
dispatch_ctrl(int code)
{
    GrEvent key = {0};

    key.type = GREV_KEY;
    key.kbstat = GRKBS_CTRL;
    key.p1 = code;
    key.p2 = GRKEY_KEYCODE;
    ui_dispatch(&key);
}

static void
pump_audio(void)
{
    int n;

    for (n = 0; n < 40 && card_open; ++n) {
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    }
}

static GrColor
preview_pixel(UiWindow *w, int x, int y)
{
    int i;

    for (i = 0; i < 24; i++) {
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 100);
    }
    w->draw_content(w);
    return GrPixel(x, y);
}

static void
check_flic_seek(const char *path)
{
    int slot = editor_open_path(path);
    UiWindow *w;
    GrEvent key = {0}, click = {0};
    GrColor first, last;
    int x, y, width, height;

    check(slot >= 0, path);
    if (slot < 0) return;
    w = &ui_get()->windows[slot];
    ui_window_content_rect(w, &x, &y, &width, &height);
    x += width / 2;
    y += 8 + (height - 80) / 2;
    menus_handle_command(CMD_VID_PLAY);
    w->draw_content(w);
    first = GrPixel(x, y);
    key.type = GREV_KEY;
    key.p2 = GRKEY_KEYCODE;
    key.p1 = GrKey_Right;
    w->event_content(w, &key);
    last = preview_pixel(w, x, y);
    check(last != first, "FLIC preview changes at five seconds");

    click.type = GREV_MOUSE;
    click.p1 = GRMOUSE_LB_PRESSED;
    click.p2 = x;
    click.p3 = w->y + w->h - UI_FRAME - UI_GROWBOX - UI_BTN_H - 8 - 10;
    ui_dispatch(&click);
    click.p1 = GRMOUSE_LB_RELEASED;
    ui_dispatch(&click);
    w->draw_content(w);
    check(GrPixel(x, y) == last, "FLIC yields without showing intermediate pictures");
    check(preview_pixel(w, x, y) == first && paused(), "paused FLIC reaches midpoint");
    key.p1 = GrKey_End;
    w->event_content(w, &key);
    ui_get()->active_win = -1;
    app_module_idle();
    check(preview_pixel(w, x, y) == first, "FLIC preview waits while unfocused");
    ui_get()->active_win = slot;
    app_module_idle();
    check(preview_pixel(w, x, y) == last && paused(), "FLIC reaches final picture");
    w->event_content(w, &key);
    menus_handle_command(CMD_VID_STOP);
    check(preview_pixel(w, x, y) == first && paused(), "Stop cancels FLIC preview");
    menus_handle_command(CMD_VID_PLAY);
    w->event_content(w, &key);
    key.p1 = GrKey_Home;
    w->event_content(w, &key);
    check(!paused(), "new FLIC seek preserves playback");
    key.p1 = GrKey_End;
    w->event_content(w, &key);
    ui_close_window(slot);
    app_module_collect();
    check(!app_module_loaded("VIDEO.APP"), "close releases a pending FLIC preview");
}

static void
check_raw_mpeg(void)
{
    const VideoApi *api = video_acquire_api(VIDEO_ABI);
    char path[PLAT_PATH_N];
    VideoInfo info;
    Video *v = NULL;
    uint32_t pos = 0;
    int n = 0;

    if (!api) {
        check(0, "load raw MPEG decoder");
        return;
    }
    if (plat_host_path("C:/RAW.M1V", path, sizeof(path))
        || api->open(path, &v, NULL, NULL)) {
        check(0, "open raw MPEG");
    } else {
        api->get_info(v, &info);
        check(info.duration == 6720, "M1V duration covers 168 pictures at 25 fps");
        while (api->decode_frame(v, &pos) == 1) {
            api->render(v, NULL);
            if (pos != n * 40u) break;
            n++;
        }
        check(n == 168, "M1V starts at zero and plays through the final picture");
        n = 0;
        if (!api->seek(v, 3480)) {
            while (n < 64 && api->decode_frame(v, &pos) == 1) {
                api->render(v, NULL);
                n++;
                if (pos >= 3480) break;
            }
        }
        check(n > 0 && pos == 3480, "M1V seek beyond the first 64 pictures");
        check(!api->seek(v, 0) && api->decode_frame(v, &pos) == 1 && !pos,
              "M1V rewind returns to zero");
        api->close(v);
    }
    video_release();
}

static void
check_mpeg_duration(void)
{
    const VideoApi *api = video_acquire_api(VIDEO_ABI);
    char path[PLAT_PATH_N];
    VideoInfo info;
    Video *v = NULL;
    uint32_t pos = 0;
    int frames = 0;

    if (!api) {
        check(0, "load MPEG decoder");
        return;
    }
    if (plat_host_path("C:/SPARSE.MPG", path, sizeof(path))
        || api->open(path, &v, NULL, NULL)) {
        check(0, "open sparsely timestamped MPEG");
    } else {
        api->get_info(v, &info);
        check(info.duration == 480, "MPEG duration includes pictures after last PTS");
        while (api->decode_frame(v, &pos) == 1) {
            api->render(v, NULL);
            frames++;
        }
        check(frames == 12 && pos == 440, "MPEG duration probe preserves all pictures");
        pos = 0;
        if (info.duration && !api->seek(v, info.duration - 1)) {
            while (api->decode_frame(v, &pos) == 1) {
                api->render(v, NULL);
                if (pos + info.interval >= info.duration) break;
            }
        }
        check(pos == 440, "MPEG slider can reach the last picture");
        api->close(v);
    }
    video_release();
}

static void
check_audio_seek(void)
{
    const VideoApi *api = video_acquire_api(VIDEO_ABI);
    char path[PLAT_PATH_N];
    VideoInfo info;
    Video *v = NULL;
    uint32_t pos = 0;
    short samples[256];
    int rc = -1;

    if (!api) {
        check(0, "load synchronized decoder");
        return;
    }
    if (!plat_host_path("C:/AUDIO.MPG", path, sizeof(path))
        && !api->open(path, &v, NULL, NULL)) {
        VideoFrame *frame;
        uint32_t hash = UINT32_C(2166136261);
        int i;

        api->get_info(v, &info);
        frame = malloc(video_frame_bytes(&info));
        check(info.duration == 496, "MPEG retains longer MP2 duration");
        if (frame && api->decode_frame(v, &pos) == 1 && api->render(v, frame) == 1) {
            for (i = 0; i < frame->w * frame->h * 4; ++i) {
                hash = (hash ^ frame->pixels[i]) * UINT32_C(16777619);
            }
        }
        free(frame);
        check(hash == UINT32_C(0xb187c6cb),
              "direct YUV conversion matches reference RGBA");
    }
    if (v && !api->seek(v, 240)) {
        while ((rc = api->decode_frame(v, &pos)) == 1) {
            api->render(v, NULL);
            if (pos >= 240) break;
        }
    }
    check(rc == 1 && pos == 240, "short MPEG seek includes the sequence header");
    if (rc == 1) {
        rc = api->audio_read(v, samples, 256);
        api->get_info(v, &info);
        check(rc == 256 && info.audio_origin == 240, "seek trims PCM to picture time");
    }
    api->close(v);
    video_release();
}

static void
check_sync(int player)
{
    VideoStats *stats;
    int panel;

    menus_handle_command(CMD_VID_STATS);
    panel = ui_window_front();
    if (panel < 0 || panel == player) {
        check(0, "open synchronized playback statistics");
        return;
    }
    stats = ui_get()->windows[panel].model;
    frozen_at = plat_msec();
    freeze_clock = FINDER_TRUE;
    clock_reads = 0;
    device_ms = 0;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(!stats->decoded, "queued PCM is not elapsed playback");
    device_ms = 52;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(stats->decoded == 1, "audio position releases the next picture");
    ui_get()->windows[player].draw_content(&ui_get()->windows[player]);
    frozen_at += 180;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(stats->decoded == 1, "video holds when wall time runs ahead of PCM");
    credits = 5;
    device_ms = 180;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(stats->decoded == 3 && stats->dropped == 1,
          "one callback skips the stale picture and presents its successor");
    menus_handle_command(CMD_VID_PLAY);
    frozen_at += 2000;
    menus_handle_command(CMD_VID_PLAY);
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(card_open && stats->decoded == 4, "pause time does not stall the PCM clock");
    /* After an underrun the SB16 can require six new periods before
     * it restarts. The clock stays fixed even as the host accepts PCM. */
    {
        int initial = writes, i;

        for (i = 0; i < 6; ++i) {
            frozen_at += 110;
            credits = 1;
            app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
        }
        check(card_open && writes == initial + 6 && stats->decoded == 4,
              "repriming across 500 ms retains card and pending frame");
    }
    device_ms = 220;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(card_open && stats->decoded == 5, "restarted PCM releases pending frame");
    frozen_at += 600;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(!card_open && stats->decoded == 6 && !paused(),
          "stalled device falls back to silent video");
    device_ms = -1;
    freeze_clock = FINDER_FALSE;
    ui_close_window(panel);
}

static void
check_slow_draw(int player)
{
    VideoStats *stats;
    int panel, i;

    menus_handle_command(CMD_VID_STATS);
    panel = ui_window_front();
    if (panel < 0 || panel == player) {
        check(0, "open catch-up statistics");
        return;
    }
    stats = ui_get()->windows[panel].model;
    credits = 3;
    device_ms = 250;
    for (i = 0; i < 7 && !stats->presented; ++i) {
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
        ui_get()->windows[player].draw_content(&ui_get()->windows[player]);
        if (!i) {
            check(stats->decoded >= 2 && stats->decoded <= 4,
                  "catch-up processes a bounded batch of late pictures");
        }
        device_ms = 400;
    }
    check(stats->decoded == 7 && stats->dropped == 6 && stats->presented == 1,
          "large audio lead skips consecutive pictures but bounds the run");
    device_ms = -1;
    credits = 30;
    ui_close_window(panel);
}

static uint32_t
control_pixels(UiWindow *w)
{
    uint32_t hash = 0;
    int x, y, left, top, width, height;

    ui_window_content_rect(w, &left, &top, &width, &height);
    for (y = top + 8 + 225; y < top + height; ++y) {
        for (x = left; x < left + width; ++x) {
            hash = hash * 31 + GrPixelC(ui_get()->back, x, y);
        }
    }
    return hash;
}

static void
view_key(int code)
{
    static long time;
    GrEvent ev = {0};

    /* Distinct key presses, outside the software repeat delay. */
    time += 2000;
    ev.time = time;

    ev.type = GREV_KEY;
    ev.p1 = code;
    ev.p2 = GRKEY_KEYCODE;
    ui_dispatch(&ev);
}

static void
check_video_views(void)
{
    int slot = editor_open_path("C:/TEST.FLI");
    UiState *ui = ui_get();
    UiWindow *w;
    int x, y, width, height;
    GrColor first;
    GrEvent ev = {0};

    check(slot >= 0, "open movie for resize");
    if (slot < 0) return;
    w = &ui->windows[slot];
    menus_apply_front();
    menus_handle_command(CMD_VID_PLAY);
    /* Leave room below the centered player for the full grow gesture. */
    ui_window_set_frame(w, w->x, 50, w->w, w->h);
    ui_window_content_rect(w, &x, &y, &width, &height);
    w->draw_content(w);
    first = GrPixel(x + width / 2, y + 100);
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = w->x + w->w - 6;
    ev.p3 = w->y + w->h - 6;
    ui_dispatch(&ev);
    ev.type = GREV_MMOVE;
    ev.p2 += 80;
    ev.p3 += 85;
    ui_dispatch(&ev);
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_RELEASED;
    ui_dispatch(&ev);
    check(w->w == 420 && w->h == 386, "grow box resizes the video window");
    w->draw_content(w);
    check(GrPixel(x + 10, y + 100) == first && GrPixel(x + 10, y + 10) == ui_hw_black()
              && GrPixel(x + 408, y + 274) == first && paused(),
          "resized picture fills width and preserves aspect");
    ui_window_set_frame(w, w->x, w->y, 320, 200);
    w->draw_content(w);
    check(GrPixel(x + 10, y + 50) == ui_hw_black() && GrPixel(x + 160, y + 50) == first
              && paused(),
          "minimum window centers paused frame between black side bars");
    ui_window_set_frame(w, w->x, w->y, 420, 386);
    ui_window_zoom_toggle(w);
    check(w->zoomed && w->w > 420, "zoom box expands video");
    ui_window_zoom_toggle(w);
    check(w->w == 420 && w->h == 386, "zoom box restores resized frame");
    ui_window_zoom_toggle(w);
    check(menus_shortcut_command(0x010b) == CMD_VID_HALF
              && menus_shortcut_command(0x0102) == CMD_VID_NORMAL
              && menus_shortcut_command(UI_KEY_CONTROL_AT) == CMD_VID_DOUBLE,
          "video size shortcuts");
    menus_handle_command(CMD_VID_HALF);
    ui_window_content_rect(w, &x, &y, &width, &height);
    w->draw_content(w);
    check(!w->zoomed && w->w == 320 && w->h == 201 && paused()
              && GrPixel(x + width / 2 - 81, y + 8) == ui_hw_black()
              && GrPixel(x + width / 2 - 80, y + 8) == first
              && GrPixel(x + width / 2 + 79, y + 107) == first
              && GrPixel(x + width / 2 + 80, y + 107) == ui_hw_black(),
          "half size centers 160 by 100 above full-width controls");
    view_key(GrKey_F4);
    menus_handle_command(CMD_VID_NORMAL);
    check(!ui->fullscreen && w->w == 340 && w->h == 301 && paused(),
          "normal leaves fullscreen at native size");
    menus_handle_command(CMD_VID_DOUBLE);
    check(w->x >= 0 && w->y >= UI_MENUBAR_H && w->x + w->w <= UI_SCREEN_W
              && w->y + w->h <= UI_SCREEN_H
              && (UI_SCREEN_W == 640 ? w->w == 594 && w->h == 460
                                     : w->w == 660 && w->h == 501),
          "double size fits the desktop and keeps controls visible");
    ui_window_set_frame(w, 10, 30, 420, 386);
    check(menus_shortcut_command(GrKey_F4) != CMD_NONE, "fullscreen shortcut");
    view_key(GrKey_F4);
    check(ui->fullscreen == w && paused(), "F4 enters fullscreen while paused");
    if (ui->fullscreen == w) {
        int top = (UI_SCREEN_H - UI_SCREEN_W * 200 / 320) / 2;
        int bottom = UI_SCREEN_H - top;

        w->draw_fullscreen(w);
        check(GrPixel(0, top - 1) == ui_hw_black() && GrPixel(0, top) == first
                  && GrPixel(UI_SCREEN_W - 1, bottom - 1) == first
                  && GrPixel(UI_SCREEN_W - 1, bottom) == ui_hw_black(),
              "fullscreen centers scaled picture on black");
        view_key(GrKey_Space);
        check(!paused() && app_module_inhibits_saver(),
              "fullscreen playback inhibits saver");
        view_key(GrKey_Escape);
        check(!ui->fullscreen && !paused() && w->w == 420 && w->h == 386,
              "Escape restores resized window during playback");
        view_key(GrKey_F4);
        check(ui->fullscreen == w, "F4 reenters fullscreen");
        view_key(GrKey_F4);
        check(!ui->fullscreen, "F4 toggles back to window");
        view_key(UI_KEY_CONTROL_AT);
        check(!paused() && w->w > 420, "double size shortcut keeps playing");
        view_key(GrKey_F4);
    }
    ui_close_window(slot);
    app_module_collect();
    check(!ui->fullscreen && !app_module_inhibits_saver(), "close releases fullscreen");
}

static void
check_frame_damage(void)
{
    UiPaintTotals before, after;
    int slot;
    UiWindow *w;
    uint32_t controls;

    /* Measure a presented frame. A slow initial repaint can otherwise
     * trigger a legitimate deadline skip before we inspect the damage. */
    frozen_at = plat_msec();
    clock_reads = 0;
    freeze_clock = FINDER_TRUE;
    slot = editor_open_path("C:/TEST.FLI");
    if (slot < 0) {
        freeze_clock = FINDER_FALSE;
        check(0, "open movie for repaint test");
        return;
    }
    w = &ui_get()->windows[slot];
    /* Exercise damage with black bars above and below the movie. */
    ui_window_set_frame(w, w->x, w->y, 320, 326);
    ui_frame();
    ui_paint_totals(&before);
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    freeze_clock = FINDER_FALSE;
    ui_frame();
    ui_paint_totals(&after);
    check(after.transfers > before.transfers && after.pixels - before.pixels >= 30000
              && after.pixels - before.pixels < 300 * 225,
          "frame and slider transfer less than the letterboxed port");
    controls = control_pixels(w);
    ui_invalidate_window(w);
    ui_frame();
    check(control_pixels(w) == controls, "partial slider repaint matches full redraw");
    ui_paint_totals(&before);
    menus_handle_command(CMD_VID_PLAY);
    ui_frame();
    ui_paint_totals(&after);
    check(paused() && after.transfers > before.transfers
              && after.pixels - before.pixels < 30000,
          "pause updates controls without copying the picture");
    controls = control_pixels(w);
    ui_invalidate_window(w);
    ui_frame();
    check(control_pixels(w) == controls, "paused controls match full redraw");
    ui_close_window(slot);
    app_module_collect();
}

/* Compare rendered rows with reference text outside the window. */
static int
matches_text(GrFont *font, int x, int y, const char *text, int cell)
{
    int row, col, width = (int)strlen(text) * cell;

    ui_text_font(font, 0, 0, text, GrBlack(), GrWhite());
    for (row = 0; row < 8; row++) {
        for (col = 0; col < width; col++) {
            if (GrPixel(x + col, y + row) != GrPixel(col, row)) return 0;
        }
    }
    return 1;
}

static void
check_stats_memory(UiWindow *panel)
{
    static const char *values[] = {"512 B", "1023.50 KB", "0 B", "1.00 MB"};
    VideoStats *s = panel->model;
    VideoStats saved = *s;
    int x, y, width, height, i;

    s->player = 512;
    s->decoder = 1024 * 1024 - 512;
    s->shared = 0;
    panel->draw_content(panel);
    ui_window_content_rect(panel, &x, &y, &width, &height);
    x += width - 18;
    y += 8 + 68 + 96 + 14;
    for (i = 0; i < 4; ++i) {
        if (!matches_text(&GrFont_PC6x8, x - 6 * (int)strlen(values[i]), y + i * 14,
                          values[i], 6)) {
            break;
        }
    }
    check(i == 4, "statistics memory matches About units, font and alignment");
    *s = saved;
}

static void
check_stats(void)
{
    UiWindow *player, *panel;
    VideoStats *s;
    VideoInfo info;
    GrEvent key = {0};
    unsigned long bytes, decoder, shared;
    int slot, idx;

    check(!video_acquire_api(VIDEO_ABI - 1), "reject incompatible video API");
    slot = editor_open_path("C:/TEST.FLI");
    check(slot >= 0, "open movie for statistics");
    if (slot < 0) return;
    player = &ui_get()->windows[slot];
    menus_apply_front();
    {
        UiMenu *file = &ui_get()->menus[1], *controls = &ui_get()->menus[2];
        int i;

        for (i = 0; i < controls->nitems; ++i) {
            if (controls->items[i].command == CMD_VID_STATS) break;
        }
        check(i == controls->nitems && !strcmp(file->title, "File") && file->nitems >= 2
                  && file->items[file->nitems - 2].command == CMD_VID_INFO
                  && file->items[file->nitems - 1].command == CMD_VID_STATS,
              "Playback statistics follows Video information in File only");
    }
    check(menus_shortcut_command(GrKey_Control_T) == CMD_VID_STATS,
          "statistics shortcut");
    dispatch_ctrl(GrKey_Control_T);
    idx = ui_window_front();
    check(idx >= 0 && idx != slot, "separate statistics window");
    if (idx < 0 || idx == slot) {
        ui_close_window(slot);
        return;
    }
    panel = &ui_get()->windows[idx];
    s = panel->model;
    check_stats_memory(panel);
    panel->draw_content(panel);
    menus_apply_front();
    dispatch_ctrl(GrKey_Control_T);
    app_module_idle();
    check(ui_window_front() == idx && !paused(), "single panel keeps playback running");
    check(video_current_info("C:/TEST.FLI", &info) && info.codec[0], "source codec");
    check(s->player >= video_frame_bytes(&info) && s->decoder > 0,
          "player and decoder memory");
#ifdef __DJGPP__
    check(s->shared > 0, "shared decoder image memory");
#endif
    menus_handle_command(CMD_VID_PLAY);
    check(paused(), "pause from statistics");
    frozen_at = plat_msec();
    clock_reads = 0;
    freeze_clock = FINDER_TRUE;
    menus_handle_command(CMD_VID_PLAY);
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    {
        int x, y, w, h;

        ui_window_content_rect(player, &x, &y, &w, &h);
        ui_clip_push(x, y + h - 24, x + w - 1, y + h - 1);
        player->draw_content(player);
        ui_clip_pop();
        check(!s->presented, "controls-only repaint leaves the picture pending");
    }
    player->draw_content(player);
    player->draw_content(player);
    check(s->decoded == 1 && s->presented == 1 && !s->dropped,
          "repaint does not count twice");
    frozen_at += 1000;
    app_module_idle();
    check(s->fps100 == 100, "one frame in one second");
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(s->decoded == 2 && s->dropped == 1, "late frame counted once");
    frozen_at += 1000;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    player->draw_content(player);
    freeze_clock = FINDER_FALSE;
    check(s->decoded == 3 && s->presented == 2 && s->dropped == 1,
          "successive slow ticks still present a new frame");
    key.type = GREV_KEY;
    key.p1 = GrKey_Return;
    key.p2 = GRKEY_KEYCODE;
    check(panel->event_content(panel, &key) && !s->decoded && !s->presented
              && !s->dropped && !s->fps100 && !paused(),
          "reset while playing");
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
    check(s->decoded && editor_open_path("C:/TEST.FLI") == slot && !s->decoded
              && panel->in_use,
          "replacement resets open statistics");
    ui_close_window(idx);
    check(player->in_use && !panel->in_use && !paused(),
          "close statistics independently");
    menus_handle_command(CMD_VID_STATS);
    idx = ui_window_front();
    ui_close_window(slot);
    app_module_collect();
    video_memory(&bytes, &decoder, &shared);
    check(idx >= 0 && idx != slot && !ui_get()->windows[idx].in_use
              && !app_module_loaded("VIDEO.APP") && !bytes && !decoder && !shared,
          "closing player releases statistics and memory");
}

static void
exercise(void)
{
    unsigned long baseline = plat_block_direct_bytes();
    uint32_t doc;
    char temp[FS_PATH_N];
    long until;
    int slot;
    UiWindow *w;
    VideoInfo info;
    uint32_t op = 0;
    UiColorMode mode;
    UiColor first;
    GrEvent key = {0};
    int x, y, cw, ch;
#ifdef __DJGPP__
    unsigned long int15;
#endif

    ui_get_color_mode(&mode);
    check(!app_module_loaded("VIDEO.APP"), "unloaded at startup");
    check(app_catalog_cached("VIDEO.APP", NULL, 0), "discovered Video Player");
#ifdef __DJGPP__
    check(!rename("APPS/VIDEO.APP/MAIN.APP", "APPS/VIDEO.APP/HIDE.APP"),
          "hide bundle image");
    check(editor_open_path("C:/TEST.FLI") < 0 && !app_module_loaded("VIDEO.APP"),
          "no fallback without MAIN.APP");
    check(!rename("APPS/VIDEO.APP/HIDE.APP", "APPS/VIDEO.APP/MAIN.APP"),
          "restore bundle image");
    check(rename("MODULES/VID/FFMPEG.DXE", "MODULES/VID/HIDE.DXE") == 0,
          "hide decoder");
    check(editor_open_path("C:/TEST.FLI") < 0, "reject missing decoder");
    app_module_collect();
    check(rename("MODULES/VID/HIDE.DXE", "MODULES/VID/FFMPEG.DXE") == 0,
          "restore decoder");
#else
    {
        Video *decoder = NULL;
        char path[PLAT_PATH_N];

        if (plat_host_path("C:/TEST.FLI", path, sizeof(path))) {
            check(0, "resolve FLIC fixture");
            return;
        }
        measure_reads = FINDER_TRUE;
        check(!video_api.open(path, &decoder, NULL, NULL), "open FLIC from header");
        measure_reads = FINDER_FALSE;
        fprintf(report, "FLIC header read %lu bytes\n", startup_bytes);
        check(startup_bytes >= 128 && startup_bytes <= 32768,
              "FLIC setup does not read a whole frame before playback");
        video_api.close(decoder);
    }
#endif
    ui_zoom_from(338, 185, 32, 32);
#ifdef __DJGPP__
    /* A damaged keyboard intercept can crash DOS on the next keypress. */
    int15 = _farpeekl(_dos_ds, 0x15 * 4);
#endif
    frozen_at = plat_msec();
    freeze_clock = FINDER_TRUE;
    slot = editor_open_path("C:/TEST.FLI");
    freeze_clock = FINDER_FALSE;
#ifdef __DJGPP__
    check(_farpeekl(_dos_ds, 0x15 * 4) == int15, "video open preserves INT 15h");
#endif
    check(clock_reads > 0 && clock_reads <= 128,
          "opening animation completes with a stalled clock");
    check(slot >= 0 && app_module_loaded("VIDEO.APP"), "open by extension");
    if (slot < 0) return;
    w = &ui_get()->windows[slot];
    check(w->w == 340 && w->h == 301 && w->has_zoom && w->has_grow,
          "player opens at Normal size");
    check(video_current_info("C:/TEST.FLI", &info) && info.duration > 0 && info.pal8
              && info.width == 320 && info.height == 200,
          "active file metadata");
    menus_apply_front();
    check(ui_get()->nmenus == 5 && menus_shortcut_command(GrKey_Space) == CMD_VID_PLAY
              && menus_shortcut_command(GrKey_Control_S) == CMD_VID_STOP && !paused(),
          "transport shortcuts and autoplay");
    ui_window_content_rect(w, &x, &y, &cw, &ch);
    w->draw_content(w);
    first = GrPixel(x + cw / 2, y + 80);
    check(GrPixel(x + 9, y + 8) == first && GrPixel(x + 328, y + 207) == first
              && first != ui_hw_black(),
          "first frame fills the native-size port");
#ifdef __DJGPP__
    /* Poll the real DOS input driver between two frames. A missed BIOS
     * timer interrupt must not block Finder, even on an overdue tick. */
    watch_waits = FINDER_TRUE;
    do {
        ui_wait_event(&key, GrMsecTime());
    } while (key.type != GREV_NULL);
    watch_waits = FINDER_FALSE;
    check(!bios_waits, "idle playback poll avoids blocking BIOS timer waits");
    check(!idle_yields, "overdue playback polls input without an idle yield");
    {
        unsigned char flags = _farpeekb(_dos_ds, 0x417);

        /* A lone Ctrl changes the BIOS flags without queuing a key. */
        _farpokeb(_dos_ds, 0x417, flags | 4);
        watch_waits = FINDER_TRUE;
        ui_wait_event(&key, GrMsecTime() + 50);
        watch_waits = FINDER_FALSE;
        check(idle_yields && !bios_waits,
              "future playback deadline keeps bounded idle yield");
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 100);
        _farpokeb(_dos_ds, 0x417, flags);
        check(key.type != GREV_KEY && !paused(),
              "holding Ctrl alone keeps playback active");
    }
#else
    plat_pause_ms(50);
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 100);
#endif
    w->draw_content(w);
    if (!mode.indexed) {
        check(GrPixel(x + cw / 2, y + 80) != first, "clock advances the visible frame");
    }
    ui_get()->active_win = -1;
    app_module_idle();
    until = GrMsecTime() + 500;
    check(app_module_wake(DF_APP_WORK_NORMAL, until) == until,
          "no playback deadline without focus");
    ui_get()->active_win = slot;
    app_module_idle();
    check(!paused(), "focus return resumes playback");
    ui_menu_set_blink(3);
    ui_menu_open(2);
    ui_menu_pulldown_rect(2, &x, &y, &cw, &ch);
#ifdef __DJGPP__
    bios_waits = 0;
    watch_waits = FINDER_TRUE;
#endif
    ui_menu_release(x + 5, y + 4);
#ifdef __DJGPP__
    watch_waits = FINDER_FALSE;
    check(!bios_waits, "menu blinks avoid blocking BIOS timer waits");
#endif
    check(ui_get()->menu_open < 0 && paused(),
          "blinking Controls menu pauses playback");
    ui_window_content_rect(w, &x, &y, &cw, &ch);
    app_file_hold_begin("Copy", "C:/TEST.FLI", &op);
    app_activity_release_op(op);
    check(paused(), "manual pause survives hold");
    menus_handle_command(CMD_VID_PLAY);
    op = 0;
    app_file_hold_begin("Copy", "C:/TEST.FLI", &op);
    check(paused(), "operation holds playback");
    app_activity_release_op(op);
    check(!paused(), "release resumes playback");
    dispatch_ctrl(GrKey_Control_S);
    check(paused(), "Ctrl+S stops playback");
#ifndef __DJGPP__
    startup_bytes = 0;
    measure_reads = FINDER_TRUE;
    menus_handle_command(CMD_VID_STOP);
    measure_reads = FINDER_FALSE;
    check(!startup_bytes, "repeated Stop does not read the file again");
#endif
    key.type = GREV_KEY;
    key.p1 = GrKey_End;
    key.p2 = GRKEY_KEYCODE;
    check(w->event_content(w, &key), "seek to end from the slider");
    w->draw_content(w);
    check(GrPixel(x + cw / 2, y + 80) != first, "seek changes the displayed frame");
    menus_handle_command(CMD_VID_STOP);
    w->draw_content(w);
    check(paused() && GrPixel(x + cw / 2, y + 80) == first, "stop rewinds");
    menus_handle_command(CMD_VID_PLAY);
    {
        int i;

        for (i = 0; i < 10; ++i) {
            app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
        }
    }
    w->draw_content(w);
    check(paused() && GrPixel(x + cw / 2, y + 80) == first,
          "end of file rewinds and stops");
    check(editor_open_path("C:/BAD.AVI") < 0 && editor_open_path("C:/BIG.FLI") < 0
              && video_current_info("C:/TEST.FLI", &info),
          "failed replacement preserves movie");
    check(strstr(ui_get()->dialog.message, "BIG.FLI")
              && strstr(ui_get()->dialog.message, "801 x 200 pixels")
              && strstr(ui_get()->dialog.message, "800 x 600 pixels"),
          "oversized video alert identifies file, source size and limit");
    check(editor_open_path("C:/TALL.FLI") < 0
              && strstr(ui_get()->dialog.message, "TALL.FLI")
              && strstr(ui_get()->dialog.message, "320 x 601 pixels")
              && strstr(ui_get()->dialog.message, "800 x 600 pixels")
              && video_current_info("C:/TEST.FLI", &info),
          "height limit reports the new dimensions and preserves the player");
    check(editor_open_path("C:/LIMIT.FLI") == slot
              && video_current_info("C:/LIMIT.FLI", &info) && info.width == 800
              && info.height == 600 && w->x >= 0 && w->y >= UI_MENUBAR_H
              && w->x + w->w <= UI_SCREEN_W && w->y + w->h <= UI_SCREEN_H,
          "800 by 600 movie opens on a 640 by 480 desktop after rejection");
    if (mode.indexed) {
        check(editor_open_path("C:/AUDIO.MPG") < 0, "indexed display rejects MPEG");
    } else {
        check(editor_open_path("C:/RAW.M1V") == slot
                  && video_current_info("C:/RAW.M1V", &info) && info.duration == 6720,
              "M1V player publishes full duration");
        check(w->event_content(w, &key), "M1V slider seeks to end");
        menus_handle_command(CMD_VID_STOP);
        check(paused() && !audio_opens, "M1V stops without opening the card");
        check(!audio_opens, "silent movie leaves card alone");
        check(editor_open_path("C:/AUDIO.MPG") == slot
                  && video_current_info("C:/AUDIO.MPG", &info) && info.has_audio
                  && audio_opens == 1 && !plat_audio_ready(),
              "no card keeps MPEG playing silently");
        check(w->w == 372 && w->h == 341, "replacement opens at Normal size");
        /* Run the independent decoder probe before starting the simulated
         * card. It can take longer than the stall timeout on DOS. */
        check_raw_mpeg();
        check_mpeg_duration();
        check_audio_seek();
        card_available = FINDER_TRUE;
        credits = 2;
        check(editor_open_path("C:/AUDIO.MPG") == slot && card_open && writes == 2,
              "MPEG primes negotiated host periods");
        menus_handle_command(CMD_VID_FULLSCREEN);
        check(ui_get()->fullscreen == w && card_open && !card_held && writes == 2,
              "fullscreen retains playing MPEG audio");
        if (ui_get()->fullscreen == w) {
            w->draw_fullscreen(w);
            menus_handle_command(CMD_VID_FULLSCREEN);
        }
        check(!ui_get()->fullscreen && card_open && !card_held && writes == 2,
              "window restores without restarting audio");
        menus_handle_command(CMD_VID_PLAY);
        check(card_open && card_held, "pause retains card");
        menus_handle_command(CMD_VID_PLAY);
        check(card_open && !card_held && writes == 2, "resume respects backpressure");
        check_sync(slot);
        menus_handle_command(CMD_VID_STOP);
        check(!card_open, "stop releases card");
        retry_write = FINDER_TRUE;
        credits = 30;
        menus_handle_command(CMD_VID_PLAY);
        pump_audio();
        check(!bad_pcm && writes == 19 && pcm_hash == UINT32_C(0x4ce98b7d) && drains
                  && !card_open,
              "complete MP2 matches PCM reference and drains");
        drains = 0;
        credits = 30;
        check(editor_open_path("C:/MP3.AVI") == slot && card_open, "open MP3 in AVI");
        pump_audio();
        check(!bad_pcm && writes == 11 && pcm_hash == UINT32_C(0x1bc89eb6) && drains
                  && !card_open,
              "complete MP3 matches PCM reference and drains");
        check(editor_open_path("C:/PCM24.AVI") == slot && !card_open && !paused(),
              "unsupported audio leaves the picture playing");
        expected_channels = 2;
        expected_rate = 22050;
        period = 1102;
        credits = 30;
        check(editor_open_path("C:/EXCESS.AVI") == slot && !card_open && !paused(),
              "excessive AVI preload falls back to silent video");
        drains = 0;
        check(editor_open_path("C:/LEAD.AVI") == slot && card_open && writes == 6,
              "720 ms of leading PCM primes the sound card");
        pump_audio();
        /* 22050 stereo frames plus zero padding to 21 device periods. */
        check(!bad_pcm && writes == 21 && pcm_hash == UINT32_C(0xa223c962) && drains
                  && !card_open,
              "AVI lead-in preserves every sample and drains");
        expected_rate = 44100;
        period = 2205;
        credits = 6;
        device_ms = 0;
        check(editor_open_path("C:/GAP.AVI") == slot && card_open && writes == 5,
              "five periods before a gap in interleaved audio");
        frozen_at = plat_msec() + 600;
        freeze_clock = FINDER_TRUE;
        {
            int pass;

            for (pass = 0; pass < 18 && card_open && credits; pass++) {
                clock_reads = 0;
                app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 1000);
                frozen_at += 40;
            }
        }
        check(card_open && writes == 6, "read-ahead limit cannot disable a ready card");
        freeze_clock = FINDER_FALSE;
        device_ms = -1;
        credits = 30;
        drains = 0;
        check(editor_open_path("C:/PCM.AVI") == slot && card_open, "open stereo AVI");
        check_slow_draw(slot);
        pump_audio();
        check(!bad_pcm && writes == 20 && pcm_hash == UINT32_C(0x0c4ad1a8) && drains
                  && !card_open,
              "48 kHz stereo converts to one second at 44.1 kHz");
        expected_channels = 1;
        period = 1152;
        fail_write = FINDER_TRUE;
        check(editor_open_path("C:/AUDIO.MPG") == slot && !card_open && !paused(),
              "failed write releases device and keeps playing");
        fail_write = FINDER_FALSE;
        credits = 2;
        check(editor_open_path("C:/AUDIO.MPG") == slot && card_open,
              "reopen with audio");
        op = 0;
        app_file_hold_begin("Copy", "C:/AUDIO.MPG", &op);
        check(card_open && card_held, "copy pauses PCM without releasing it");
        app_activity_release_op(op);
        check(card_open && !card_held, "copy completion resumes PCM");
        ui_get()->active_win = -1;
        app_module_idle();
        check(card_open && card_held, "focus loss holds PCM");
        ui_get()->active_win = slot;
        app_module_idle();
        check(card_open && !card_held, "focus return resumes PCM");
        menus_apply_front();
        check(app_menu_checked(CMD_VID_BACKGROUND) == 0,
              "background video defaults off");
        /* A file at the settings directory prevents the first save. */
        {
            char path[PLAT_PATH_N];
            FILE *blocker;

            if (!fs_exists("C:/APPDATA")) {
                check(!fs_mkdir("C:/", "APPDATA"), "create test app data");
            }
            blocker = plat_host_path("C:/APPDATA/VIDEO.APP", path, sizeof(path))
                          ? NULL
                          : fopen(path, "wb");
            check(blocker != NULL, "block video settings directory");
            if (blocker) {
                fclose(blocker);
                menus_handle_command(CMD_VID_BACKGROUND);
                check(app_menu_checked(CMD_VID_BACKGROUND) == 0,
                      "failed save preserves background setting");
                check(!remove(path), "restore access to video settings");
            }
        }
        menus_handle_command(CMD_VID_BACKGROUND);
        check(app_menu_checked(CMD_VID_BACKGROUND) == 1
                  && fs_exists("C:/APPDATA/VIDEO.APP/SETTINGS.INI"),
              "background video is checked and saved immediately");
        ui_get()->active_win = -1;
        app_module_idle();
        until = GrMsecTime() + 500;
        check(card_open && !card_held
                  && app_module_wake(DF_APP_WORK_NORMAL, until) < until,
              "background video keeps PCM and playback deadlines");
        op = 0;
        app_file_hold_begin("Copy", "C:/AUDIO.MPG", &op);
        check(card_held, "copy still holds background audio");
        app_activity_release_op(op);
        check(!card_held, "background playback resumes after copy");
        ui_get()->active_win = slot;
        app_module_idle();
        check_modal_pause();
        check(editor_open_path("C:/CINEPAK.AVI") == slot
                  && video_current_info("C:/CINEPAK.AVI", &info) && !info.pal8
                  && !card_open,
              "Cinepak replacement");
        card_available = FINDER_FALSE;
    }
    check(finder_open_app("C:/FILM.ZIP/TEST.FLI", "VIDEO.APP", 0) == slot,
          "archive playback");
    check(fs_exists("C:/TEMP/~Z00000.FLI"),
          "prepared ZIP member lives during playback");
    finder_document_set_fetch(fetch_movie);
    doc = finder_document_open_remote("@1:/pub/Film.MPEG", "@1:/pub", "/pub/Film.MPEG",
                                      "Film.MPEG", 0, 0);
    check(doc && app_open_bundle_document("VIDEO.APP", doc) == slot
              && strcmp(w->title, "Film.MPEG") == 0,
          "remote movie keeps original title");
    check(!finder_document_read_path(doc, temp, sizeof(temp)) && fs_exists(temp),
          "remote movie streams from prepared file");
    finder_document_release(doc);
    finder_document_set_fetch(NULL);
    ui_close_window(slot);
    app_module_collect();
    check(!fs_exists(temp), "download removed after close");
    check(!fs_exists("C:/TEMP/~Z00000.FLI"), "temporary member released");
    check(!app_module_loaded("VIDEO.APP")
              && !video_current_info("@1:/pub/Film.MPEG", &info)
              && plat_block_direct_bytes() == baseline,
          "close releases images, frames and metadata");
}

static void
check_background_setting(void)
{
    UiState *ui = ui_get();
    FinderPrefs prefs;
    int slot = editor_open_path("C:/TEST.FLI");
    UiMenu *controls;
    long until;

    check(slot >= 0, "reopen movie with saved background setting");
    if (slot < 0) return;
    menus_apply_front();
    controls = &ui->menus[2];
    prefs_get(&prefs);
    check(controls->nitems
              && !strcmp(controls->items[controls->nitems - 1].label,
                         "Always keep on playing")
              && app_menu_checked(CMD_VID_BACKGROUND) == 1 && !prefs.soundbg,
          "video menu restores its own setting after bundle reload");
    menus_handle_command(CMD_VID_PLAY);
    ui->active_win = -1;
    app_module_idle();
    until = GrMsecTime() + 500;
    check(app_module_wake(DF_APP_WORK_NORMAL, until) == until,
          "manual pause survives background playback");
    ui->active_win = slot;
    app_module_idle();
    menus_handle_command(CMD_VID_BACKGROUND);
    check(app_menu_checked(CMD_VID_BACKGROUND) == 0 && paused(),
          "disabling background playback preserves manual pause");
    ui_close_window(slot);
    app_module_collect();
}

static void
check_video_info(const char *path, const char *resolution, const char *duration,
                 const char *video, const char *audio, const char *fps)
{
    const char *labels[] = {
        "Resolution:", "Length:", "Video codec:", "Audio codec:", "FPS:"};
    const char *values[] = {resolution, duration, video, audio, fps};
    int player = editor_open_path(path);
    int slot, x, y, width, height, i;
    UiWindow *w;

    if (player < 0) {
        check(0, "open Video information fixture");
        return;
    }
    menus_apply_front();
    menus_handle_command(CMD_VID_INFO);
    slot = ui_window_front();
    if (slot < 0 || slot == player) {
        check(0, "open Video information");
    } else {
        w = &ui_get()->windows[slot];
        ui_window_content_rect(w, &x, &y, &width, &height);
        w->draw_content(w);
        /* Five Video rows above Comment and the 17 px bottom pad. */
        x += 16 + 14 + 12 * 8;
        {
            unsigned long created;
            char host[PLAT_PATH_N];
            int both = !plat_host_path(path, host, sizeof(host))
                       && plat_creation_time(host, &created) && created;

            y += 60 + (both ? 100 : 84) + 16 + 62 + 16 + 16;
        }
        for (i = 0; i < 5; i++, y += 16) {
            if (!matches_text(&GrFont_PC8x8, x - (int)strlen(labels[i]) * 8, y,
                              labels[i], 8)
                || !matches_text(&GrFont_PC6x8, x + 8, y, values[i], 6)) {
                break;
            }
        }
        check(i == 5 && w->y + w->h <= UI_SCREEN_H, "Video Info rows fit and match");
        ui_close_window(slot);
    }
    ui_close_window(player);
    app_module_collect();
}

/* Reopening an existing CD folder refreshes volume Info before the
 * player slot can be reused by another window. */
static void
check_cd_reopen(void)
{
    int folder, player, info;

    check(fs_volume_is_removable('D'), "test drive is removable");
    folder = app_open_folder("D:/", 20, 32);
    check(folder >= 0, "open CD folder");
    if (folder < 0) return;
    app_info_show("D:/MOVIE.MPG");
    info = ui_window_front();
    check(info >= 0 && info != folder, "open CD movie Info");
    player = editor_open_path("D:/MOVIE.MPG");
    check(player >= 0 && player != folder, "play movie from CD");
    if (player >= 0 && player != folder) {
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime() + 100);
        ui_close_window(player);
        check(!ui_get()->windows[player].model,
              "closed player detaches its model before unload");
        app_module_collect();
        check(!app_module_loaded("VIDEO.APP"), "unload Video Player after CD playback");
        check(app_open_folder("D:/", 20, 32) == folder,
              "refresh CD folder after unloading Video Player");
    }
    if (info >= 0 && info != folder) {
        app_info_show("D:/MOVIE.MPG");
        check(ui_window_front() == info, "refresh reuses the live Info window");
        ui_close_window(info);
    }
    ui_close_window(folder);
}

int
main(int argc, char **argv)
{
    FinderPrefs prefs;

#ifdef __DJGPP__
    (void)argc;
    report = fopen("VIDAPP.OUT", "w");
    if (!report) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("VIDAPP.LOG");
    if (plat_init() != 0 || !finder_try_mode_bpp(640, 480, 16)) return 1;
#else
    report = stdout;
    /* app_init() calls plat_init() again. Keep its default dosroot isolated. */
    if (argc != 2 || chdir(argv[1]) != 0 || plat_init() != 0) {
        fputs("Cannot initialize the Linux test sandbox.\n", stderr);
        return 1;
    }
    plat_log_open("VIDAPP.LOG");
    GrSetDriver("memory gw 640 gh 480 nc 64K");
    if (!GrSetMode(GR_width_height_bpp_graphics, 640, 480, 16)) {
        fputs("Cannot set the memory graphics mode.\n", stderr);
        return 1;
    }
#endif
    prefs_load();
    prefs_get(&prefs);
    prefs.menutitle = 1;
    prefs_set(&prefs);
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) {
        fputs("Cannot initialize Finder UI.\n", report);
        return 1;
    }
    app_init();
    menus_init();
    modal_tick = ui_get()->handlers.idle_tick;
    ui_get()->handlers.idle_tick = dismiss_alert;
    ui_get()->handlers.idle_wake = wake_now;
    exercise();
    check_background_setting();
    check_stats();
    check_frame_damage();
    check_video_views();
    check_flic_seek("C:/LONG.FLI");
    check_flic_seek("C:/LONG.FLC");
    check_flic_seek("C:/LONG.FLX");
    check_video_info("C:/AUDIO.MPG", "352 x 240", "0:00", "MPEG-1", "MP2", "25.00");
    check_video_info("C:/MP3.AVI", "4 x 4", "0:01", "Microsoft Video 1", "MP3",
                     "25.00");
    check_video_info("C:/PCM24.AVI", "4 x 4", "0:01", "Microsoft Video 1", "PCM 24-bit",
                     "25.00");
    check_video_info("C:/TEST.FLI", "320 x 200", "0:00", "FLIC", "None", "35.00");
    check_video_info("C:/RATE.FLC", "32 x 24", "0:04", "FLIC", "None", "33.33");
    check_video_info("C:/PCM.AVI", "4 x 4", "0:01", "Microsoft Video 1", "PCM 16-bit",
                     "25.00");
    check_cd_reopen();
#ifdef __DJGPP__
    check(app_set_video(800, 600, 16) > 0, "switch to 800 by 600");
    check_video_views();
    check(app_set_video(640, 480, 8) > 0, "switch to indexed mode");
    check(editor_open_path("C:/AUDIO.MPG") < 0, "reject MPEG at 8 bits");
    {
        int slot = editor_open_path("C:/TEST.FLI");
        check(slot >= 0, "indexed FLIC playback");
        if (slot >= 0) {
            UiWindow *w = &ui_get()->windows[slot];
            w->draw_content(w);
            check(GrPixel(w->x + 160, w->y + 100) != ui_hw_black(),
                  "indexed frame has a palette");
            menus_apply_front();
            menus_handle_command(CMD_VID_FULLSCREEN);
            check(ui_get()->fullscreen == w, "indexed fullscreen");
            if (ui_get()->fullscreen == w) {
                w->draw_fullscreen(w);
                check(GrPixel(639, 439) != ui_hw_black()
                          && GrPixel(639, 440) == ui_hw_black(),
                      "indexed fullscreen scales with black bars");
            }
            ui_close_window(slot);
        }
    }
    app_module_collect();
    check(app_set_video(640, 480, 4) > 0, "switch to 16 colors");
    check(editor_open_path("C:/TEST.FLI") < 0, "reject 16 colors");
    app_module_collect();
#endif
    app_module_shutdown();
    check(!card_open && !bad_pcm, "audio cleanup");
    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    plat_log_close();
    fprintf(report, "%d checks, %d failures\nRESULT %s\n", checks, failures,
            failures ? "FAIL" : "OK");
    if (report != stdout) {
        fclose(report);
    }
    return failures != 0;
}
