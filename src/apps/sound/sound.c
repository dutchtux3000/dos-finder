#include "res/resources.h"
#include "shell/app.h"
#include "shell/window.h"
#include "fileui/fileui.h"
#include "apps/help/topics.h"
/* One modeless window for a WAV, MP3, MIDI, or tracker module.
 * The format lives behind SndClip. This file owns the window,
 * the PCM device, and the out-of-focus pause. An audio CD is
 * a different window. The content is optional metadata, a
 * position slider, Play/Pause, Stop, a status word in PC6x8,
 * and the elapsed time over the length in PC8x8. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <mgrxkeys.h>
#include "shell/prefs.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "apps/sound/clip.h"
#include "apps/sound/sound.h"
#include "apps/mixer/mixer.h"
#include "ui/finderui.h"

#define SND_PAD 8
#define SND_GAP 8
#define SND_THUMB UI_SLIDER_THUMB
#define SND_ROW 20
#define SND_TAG_ROW 10
#define SND_TAG_GAP 4
#define SND_GLYPH_PAD 6
#define SND_W 320
#define SND_H (UI_FRAME * 2 + UI_TITLEBAR_H + SND_PAD \
    + SND_ROW + SND_PAD + UI_BTN_H + SND_PAD)
#define SND_WANT 512
#define SND_MAX 2048

#define LOAD_OK  0
#define LOAD_BAD 1
#define LOAD_MEM 2
#define LOAD_SYS 3

typedef struct SndLoad {
    int code;
    int sys;
    FILE *fp;
    SndClip *clip;
    char logical[FS_PATH_N];
    char temp[FS_PATH_N];
    char title[UI_TITLE_N];
    const char *why;
} SndLoad;

typedef struct SndLay {
    int track_x;
    int tags_y;
    int track_y;
    int track_w;
    int play_x;
    int play_y;
    int play_w;
    int stop_x;
    int stop_y;
    int stop_w;
    int text_y;
    int label_x;
} SndLay;

typedef struct PcmTrace {
    int active;
    int pumped;
    unsigned long started;
    unsigned long last_pump;
    unsigned long max_pump_gap;
    unsigned long max_read;
    unsigned long max_submit;
    unsigned long periods;
    unsigned long skipped_periods;
} PcmTrace;

static int g_win = -1;
static int g_playing;
static int g_paused;
/* Paused because this window is not front and soundbg is off. */
static int g_focus_held;
static int g_played;
static int g_down;
static int g_focus;
static int g_over;
static int g_dragging;
static unsigned long g_drag_ms;
static unsigned long g_paint_bucket;
static int g_period;
static int g_pcm_on;
static int g_direct_armed;
static int g_wrote;
static int g_eof_wait;
static unsigned long g_midi_ms;
static unsigned long g_eof_at;
static FILE *g_fp;
static SndClip *g_clip;
static char g_logical[FS_PATH_N];
static char g_temp[FS_PATH_N];
static char g_title[UI_TITLE_N];
static short g_pcm[SND_MAX * 2];
static PcmTrace g_trace;

static void draw_sound(UiWindow *w);
static int sound_event(UiWindow *w, GrEvent *ev);
static int sound_capture(UiWindow *w, GrEvent *ev);
static int sound_close(UiWindow *w);
static void hardware_quiet(void);
static void rewind_media(void);
static void release_current(void);
static int start_play(int from_start);
static unsigned long media_ms(void);
static unsigned long media_total_ms(void);

static void
unlink_logical(const char *logical)
{
    char host[PLAT_PATH_N];

    if (logical == NULL || logical[0] == '\0') {
        return;
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return;
    }
    unlink(host);
}

static void
copy_text(char *dst, int n, const char *src)
{
    int i;

    if (dst == NULL || n < 1) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static void
invalidate_sound(void)
{
    UiWindow *w;

    if (g_win < 0 || g_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui_get()->windows[g_win];
    if (w->in_use && w->draw_content == draw_sound) {
        ui_invalidate_window(w);
    }
}

static void
rewind_media(void)
{
    if (g_clip != NULL && g_clip->ops->rewind != NULL) {
        g_clip->ops->rewind(g_clip);
    }
}

static void
silence_notes(void)
{
    if (g_clip != NULL && g_clip->ops->silence != NULL) {
        g_clip->ops->silence(g_clip);
    }
}

static void
hardware_quiet(void)
{
    if (g_playing || g_pcm_on || g_direct_armed) {
        silence_notes();
        if (g_pcm_on) {
            plat_audio_silence();
            if (g_trace.active) {
                plat_log_step(g_trace.started,
                              "sound PCM %s: periods=%lu, skipped periods=%lu, "
                              "max pump gap=%lu ms, max source read/decode=%lu ms, "
                              "max mix/device write=%lu ms",
                              g_logical, g_trace.periods, g_trace.skipped_periods,
                              g_trace.max_pump_gap, g_trace.max_read,
                              g_trace.max_submit);
                g_trace.active = 0;
            }
            g_pcm_on = 0;
        }
    }
    g_playing = 0;
    g_paused = 0;
    g_focus_held = 0;
    g_eof_wait = 0;
    g_direct_armed = 0;
    g_wrote = 0;
}

static void
release_current(void)
{
    hardware_quiet();
    if (g_clip != NULL) {
        g_clip->ops->close(g_clip);
        g_clip = NULL;
    }
    if (g_fp != NULL) {
        fclose(g_fp);
        g_fp = NULL;
    }
    if (g_temp[0] != '\0') {
        unlink_logical(g_temp);
        g_temp[0] = '\0';
    }
    g_logical[0] = '\0';
    g_period = 0;
    g_dragging = 0;
    g_paint_bucket = 0;
}

static void
abandon(SndLoad *load)
{
    if (load == NULL) {
        return;
    }
    if (load->clip != NULL) {
        load->clip->ops->close(load->clip);
        load->clip = NULL;
    }
    if (load->fp != NULL) {
        fclose(load->fp);
        load->fp = NULL;
    }
    if (load->temp[0] != '\0') {
        unlink_logical(load->temp);
        load->temp[0] = '\0';
    }
}

static void
adopt(SndLoad *load)
{
    g_fp = load->fp;
    load->fp = NULL;
    g_clip = load->clip;
    load->clip = NULL;
    copy_text(g_logical, (int)sizeof(g_logical), load->logical);
    copy_text(g_temp, (int)sizeof(g_temp), load->temp);
    copy_text(g_title, (int)sizeof(g_title), load->title);
    load->temp[0] = '\0';
}

static int
bad(SndLoad *load, const char *why)
{
    load->code = LOAD_BAD;
    load->why = why;
    return LOAD_BAD;
}

static int
clip_limits(const SndClip *clip, const char **why)
{
    if (clip->rate < 8000 || clip->rate > 45454) {
        *why = "The sample rate is outside 8000 to 45454 Hz.";
        return 0;
    }
    if (clip->channels != 1 && clip->channels != 2) {
        *why = "It is not mono or stereo.";
        return 0;
    }
    if (clip->bits != 8 && clip->bits != 16) {
        *why = "It is not 8-bit or 16-bit.";
        return 0;
    }
    return 1;
}

static int
load_file(const char *logical, SndLoad *load)
{
    char host[PLAT_PATH_N];
    const char *open_path;
    const char *why;
    unsigned long started;
    int logging;
    int rc;

    memset(load, 0, sizeof(*load));
    load->code = LOAD_BAD;
    if (logical == NULL || logical[0] == '\0') {
        return bad(load, "The name is not a sound.");
    }
    if (fs_is_dir(logical)) {
        load->code = LOAD_SYS;
        load->sys = EISDIR;
        return LOAD_SYS;
    }
    copy_text(load->logical, (int)sizeof(load->logical), logical);
    if (fs_basename(logical, load->title, (int)sizeof(load->title)) != 0
        || load->title[0] == '\0') {
        copy_text(load->title, (int)sizeof(load->title), "Sound");
    }
    open_path = logical;
    if (fs_zip_is_inside(logical)) {
        rc = fs_zip_extract_temp(logical, load->temp, (int)sizeof(load->temp));
        if (rc != 0) {
            load->temp[0] = '\0';
            load->code = LOAD_SYS;
            load->sys = rc;
            return LOAD_SYS;
        }
        open_path = load->temp;
    }
    if (plat_host_path(open_path, host, (int)sizeof(host)) != 0) {
        load->code = LOAD_SYS;
        load->sys = ENOENT;
        return LOAD_SYS;
    }
    load->fp = fopen(host, "rb");
    if (load->fp == NULL) {
        if (errno == ENOMEM) {
            load->code = LOAD_MEM;
            return LOAD_MEM;
        }
        load->code = LOAD_SYS;
        load->sys = errno != 0 ? errno : ENOENT;
        return LOAD_SYS;
    }
    why = NULL;
    logging = plat_log_active();
    started = logging ? plat_msec() : 0;
    rc = snd_clip_open(load->fp, logical, &load->clip, &why);
    if (logging) {
        plat_log_step(started, "sound load clip %s: result %d%s%s",
                      logical, rc, why != NULL ? ": " : "",
                      why != NULL ? why : "");
    }
    if (rc == 2) {
        load->code = LOAD_MEM;
        return LOAD_MEM;
    }
    if (rc != 0 || load->clip == NULL) {
        return bad(load, why != NULL ? why : "The name is not a sound.");
    }
    if (!clip_limits(load->clip, &why)) {
        load->clip->ops->close(load->clip);
        load->clip = NULL;
        return bad(load, why);
    }
    load->code = LOAD_OK;
    return LOAD_OK;
}

static void
alert_line(const char *head, const char *why)
{
    char msg[UI_MSG_N];
    int i, n;

    n = 0;
    if (head != NULL) {
        for (i = 0; head[i] != '\0' && n < UI_MSG_N - 2; i++) {
            msg[n++] = head[i];
        }
    }
    if (why != NULL && why[0] != '\0' && n < UI_MSG_N - 1) {
        msg[n++] = '\n';
        for (i = 0; why[i] != '\0' && n < UI_MSG_N - 1; i++) {
            msg[n++] = why[i];
        }
    }
    msg[n] = '\0';
    ui_error(msg);
}

static void
alert_load(const SndLoad *load)
{
    if (load->code == LOAD_MEM) {
        ui_error("There is not enough memory.");
    } else if (load->code == LOAD_SYS) {
        ui_error(fs_err_text(load->sys));
    } else if (load->why == NULL || load->why[0] == '\0') {
        alert_line("This file is not a sound.",
                   "The sound data could not be read.");
    } else {
        alert_line("This file is not a sound.", load->why);
    }
}

static void
alert_device(int rc)
{
    if (rc == PLAT_AUDIO_NOCARD) {
        ui_error("There is no sound card.");
    } else if (rc == PLAT_AUDIO_NOMEM) {
        ui_error("There is not enough memory.");
    } else if (rc != PLAT_AUDIO_OK) {
        ui_error("This file is not a sound.");
    }
}

static unsigned long
period_ms(void)
{
    unsigned long ms;
    int frames, rate;

    frames = g_period > 0 ? g_period : SND_WANT;
    rate = SND_WANT;
    if (g_clip != NULL && g_clip->rate > 0) {
        rate = g_clip->rate;
    }
    ms = (unsigned long)frames * 1000ul / (unsigned long)rate;
    if (ms < 1) {
        ms = 1;
    }
    return ms;
}

static int
start_play(int from_start)
{
    unsigned long started;
    int got, rc;

    hardware_quiet();
    if (from_start) {
        rewind_media();
    }
    g_played = 1;
    g_period = 0;
    g_pcm_on = 0;
    g_direct_armed = 0;
    if (g_clip == NULL || g_fp == NULL) {
        return PLAT_AUDIO_NOCARD;
    }
    if (g_clip->direct_opl) {
        if (!plat_opl_present()) {
            return PLAT_AUDIO_NOCARD;
        }
        g_playing = 1;
        g_midi_ms = plat_msec();
        return PLAT_AUDIO_OK;
    }
    memset(&g_trace, 0, sizeof(g_trace));
    g_trace.active = plat_log_active();
    started = g_trace.active ? plat_msec() : 0;
    got = 0;
    rc = plat_audio_open(g_clip->rate, g_clip->channels, g_clip->bits,
                         SND_WANT, &got);
    if (g_trace.active) {
        plat_log_step(started,
                      "sound PCM open %s: result=%d, %d Hz, %d channels, "
                      "%d bits, period=%d frames (requested %d)",
                      g_logical, rc, g_clip->rate, g_clip->channels,
                      g_clip->bits, got, SND_WANT);
        g_trace.started = plat_msec();
    }
    if (rc != PLAT_AUDIO_OK) {
        return rc;
    }
    if (got < 1 || got > SND_MAX) {
        plat_audio_close();
        return PLAT_AUDIO_NOCARD;
    }
    g_period = got;
    g_pcm_on = 1;
    g_playing = 1;
    return PLAT_AUDIO_OK;
}

static void
finish_eof(void)
{
    hardware_quiet();
    rewind_media();
    invalidate_sound();
}

static void
pad_to(int got, int full)
{
    unsigned char *p;
    int i;

    if (got >= full || g_clip == NULL) {
        return;
    }
    p = (unsigned char *)g_pcm;
    if (g_clip->bits == 8) {
        for (i = got; i < full; i++) {
            p[i] = 128;
        }
    } else {
        memset(p + got, 0, (size_t)(full - got));
    }
}

static void
arm_eof(void)
{
    g_eof_wait = 1;
    if (!g_pcm_on) {
        g_eof_at = plat_msec() + period_ms();
    }
    g_wrote = 0;
}

static void
direct_tick(void)
{
    unsigned long now, dt;
    int frames, last, n;

    if (g_clip == NULL || g_clip->ops->read == NULL) {
        plat_log("sound stop %s", g_logical);
        finish_eof();
        return;
    }
    if (!g_direct_armed) {
        n = g_clip->ops->read(g_clip, NULL, 1, &last);
        g_direct_armed = 1;
        g_midi_ms = plat_msec();
        if (n <= 0 || last) {
            arm_eof();
        }
        return;
    }
    now = plat_msec();
    if (now == g_midi_ms) {
        return;
    }
    dt = now - g_midi_ms;
    if (dt > 200ul) {
        dt = 200ul;
    }
    g_midi_ms = now;
    frames = (int)(dt * (unsigned long)g_clip->rate / 1000ul);
    if (frames < 1) {
        frames = 1;
    }
    n = g_clip->ops->read(g_clip, NULL, frames, &last);
    if (n <= 0 || last) {
        arm_eof();
    }
}

static void
pump_peak(unsigned long *peak, unsigned long start, unsigned long end)
{
    long elapsed;

    elapsed = (long)(end - start);
    if (elapsed >= 0 && (unsigned long)elapsed > *peak) {
        *peak = (unsigned long)elapsed;
    }
}

static void
pump(void)
{
    unsigned long now, read_at, submit_at;
    int i, last, n, full, wr, frame;

    if (!g_playing || g_clip == NULL || g_clip->ops->read == NULL) {
        return;
    }
    if (g_eof_wait) {
        if (g_pcm_on) {
            wr = plat_audio_drain();
            if (wr > 0) {
                return;
            }
            finish_eof();
            if (wr < 0) {
                plat_log("sound PCM %s: drain failed", g_logical);
            }
        } else if ((long)(plat_msec() - g_eof_at) >= 0) {
            finish_eof();
        } else {
            return;
        }
        plat_log("sound stop %s", g_logical);
        return;
    }
    if (g_clip->direct_opl) {
        direct_tick();
        return;
    }
    if (g_trace.active) {
        now = plat_msec();
        if (g_trace.pumped) {
            pump_peak(&g_trace.max_pump_gap, g_trace.last_pump, now);
        }
        g_trace.last_pump = now;
        g_trace.pumped = 1;
    }
    frame = g_clip->channels * (g_clip->bits / 8);
    full = g_period * frame;
    if (full < 1 || full > (int)sizeof(g_pcm)) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (!plat_audio_ready()) {
            return;
        }
        last = 0;
        read_at = g_trace.active ? plat_msec() : 0;
        n = g_clip->ops->read(g_clip, g_pcm, g_period, &last);
        submit_at = g_trace.active ? plat_msec() : 0;
        if (g_trace.active) {
            pump_peak(&g_trace.max_read, read_at, submit_at);
        }
        if (n <= 0) {
            if (g_wrote) {
                arm_eof();
            } else {
                plat_log("sound stop %s", g_logical);
                finish_eof();
            }
            return;
        }
        if (n < g_period) {
            pad_to(n * frame, full);
        }
        plat_mixer_scale(g_pcm, full, g_clip->bits, g_clip->midi);
        wr = plat_audio_write(g_pcm, full);
        if (g_trace.active) {
            pump_peak(&g_trace.max_submit, submit_at, plat_msec());
        }
        if (wr > 0) {
            if (g_trace.active) {
                g_trace.skipped_periods++;
            }
            return;
        }
        if (wr < 0) {
            plat_log("sound play %s: write failed", g_logical);
            hardware_quiet();
            rewind_media();
            invalidate_sound();
            return;
        }
        if (g_trace.active) {
            g_trace.periods++;
        }
        g_wrote = 1;
        if (last || n < g_period) {
            arm_eof();
            return;
        }
    }
}

static const char *
sound_location(UiWindow *w)
{
    (void)w;
    if (g_logical[0] == '\0') {
        return NULL;
    }
    return g_logical;
}

static int
has_tag(const char *text)
{
    return text != NULL && text[0] != '\0';
}

static int
tags_height(void)
{
    int rows;

    if (g_clip == NULL) {
        return 0;
    }
    rows = has_tag(g_clip->title) + has_tag(g_clip->artist)
        + has_tag(g_clip->album);
    return rows > 0 ? rows * SND_TAG_ROW + SND_TAG_GAP : 0;
}

static int
ensure_window(void)
{
    UiWindow *w;
    int x, y, height;

    height = SND_H + tags_height();
    if (g_win >= 0 && g_win < UI_MAX_WINDOWS) {
        w = &ui_get()->windows[g_win];
        if (w->in_use && w->draw_content == draw_sound) {
            copy_text(w->title, UI_TITLE_N, g_title);
            ui_zoom_cancel();
            y = w->y;
            if (y + height + UI_SHADOW > UI_SCREEN_H) {
                y = UI_SCREEN_H - height - UI_SHADOW;
            }
            w->min_h = height;
            ui_window_set_frame(w, w->x, y, w->w, height);
            ui_window_raise(g_win);
            ui_invalidate_window(w);
            return g_win;
        }
    }
    x = (UI_SCREEN_W - SND_W) / 2;
    y = (UI_SCREEN_H - height) / 2;
    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    g_win = app_window_create(UI_WK_DIALOG, g_title, x, y, SND_W, height);
    if (g_win < 0) {
        return -1;
    }
    w = &ui_get()->windows[g_win];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = SND_W;
    w->min_h = height;
    w->context_tag = HELP_SOUND;
    w->draw_content = draw_sound;
    w->event_content = sound_event;
    w->capture_key = sound_capture;
    g_focus = 3;
    w->close_query = sound_close;
    w->location = sound_location;
    ui_invalidate_window(w);
    return g_win;
}

static unsigned long
media_total_ms(void)
{
    if (g_clip == NULL || g_clip->ops->ms_total == NULL) {
        return 0;
    }
    return g_clip->ops->ms_total(g_clip);
}

static unsigned long
media_pos_ms(void)
{
    unsigned long ms, total;

    if (g_clip == NULL || g_clip->ops->ms == NULL) {
        ms = 0;
    } else {
        ms = g_clip->ops->ms(g_clip);
    }
    total = media_total_ms();
    if (total > 0 && ms > total) {
        ms = total;
    }
    return ms;
}

static unsigned long
media_ms(void)
{
    if (g_dragging) {
        return g_drag_ms;
    }
    return media_pos_ms();
}

static void
media_seek(unsigned long ms)
{
    unsigned long total;

    total = media_total_ms();
    if (total > 0 && ms > total) {
        ms = total;
    }
    if (g_clip != NULL && g_clip->ops->seek_ms != NULL) {
        g_clip->ops->seek_ms(g_clip, ms);
    }
    if (g_playing) {
        silence_notes();
    }
    g_eof_wait = 0;
    g_midi_ms = plat_msec();
    g_paint_bucket = ms / 200ul;
    plat_log("sound seek %s %lums", g_logical, ms);
}

static const char *
status_label(void)
{
    if (g_paused) {
        return "Paused";
    }
    if (g_playing) {
        return "Playing";
    }
    if (g_played) {
        return "Stopped";
    }
    return "Sound";
}

static void
fmt_one(char *dst, unsigned long ms)
{
    unsigned long m, sec;

    sec = ms / 1000ul;
    m = sec / 60ul;
    sec = sec % 60ul;
    if (m > 999ul) {
        m = 999ul;
    }
    sprintf(dst, "%02lu:%02lu", m, sec);
}

static void
fmt_clock(char *dst, int n, unsigned long left, unsigned long right)
{
    char a[16], b[16];
    int i, j;

    if (dst == NULL || n < 1) {
        return;
    }
    fmt_one(a, left);
    fmt_one(b, right);
    i = 0;
    for (j = 0; a[j] != '\0' && i < n - 1; j++) {
        dst[i++] = a[j];
    }
    if (i < n - 1) {
        dst[i++] = '/';
    }
    for (j = 0; b[j] != '\0' && i < n - 1; j++) {
        dst[i++] = b[j];
    }
    dst[i] = '\0';
}

static int
wider_glyph(int a, int b)
{
    if (b > a) {
        return b;
    }
    return a;
}

static void
sound_layout(const UiWindow *w, SndLay *lay)
{
    int cx, cy, cw, ch, mark, inner;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    inner = cw - SND_PAD * 2;
    if (inner < SND_THUMB + 1) {
        inner = SND_THUMB + 1;
    }
    lay->track_x = cx + SND_PAD;
    lay->tags_y = cy + SND_PAD;
    lay->track_y = lay->tags_y + tags_height();
    lay->track_w = inner;
    lay->play_y = lay->track_y + SND_ROW + SND_PAD;
    mark = wider_glyph(ui_play_glyph_w(), ui_pause_glyph_w());
    lay->play_w = mark + SND_GLYPH_PAD * 2;
    lay->stop_w = ui_stop_glyph_w() + SND_GLYPH_PAD * 2;
    lay->stop_y = lay->play_y;
    lay->play_x = cx + SND_PAD;
    lay->stop_x = lay->play_x + lay->play_w + SND_GAP;
    lay->label_x = lay->stop_x + lay->stop_w + SND_GAP * 2 - 4;
    lay->text_y = lay->play_y + (UI_BTN_H - 8) / 2;
}

static void
draw_pos_slider(int x, int y, int w, unsigned long ms, unsigned long total)
{
    ui_draw_slider(x, y, w, 0, ms, total);
}

static int
hit_control(const UiWindow *w, int mx, int my)
{
    SndLay lay;

    sound_layout(w, &lay);
    if (ui_in_rect(mx, my, lay.play_x, lay.play_y, lay.play_w, UI_BTN_H)) {
        return 1;
    }
    if (ui_in_rect(mx, my, lay.stop_x, lay.stop_y, lay.stop_w, UI_BTN_H)) {
        return 2;
    }
    if (ui_in_rect(mx, my, lay.track_x, lay.track_y, lay.track_w, SND_ROW)) {
        return 3;
    }
    return 0;
}

static unsigned long
drag_ms(const UiWindow *w, int mx)
{
    SndLay lay;

    sound_layout(w, &lay);
    return ui_slider_value_at(mx - lay.track_x, lay.track_w, media_total_ms(), 0);
}

static void
draw_glyph_button(int x, int y, int w, int h, int gw, int gh,
                  int pressed, int mark, int focused)
{
    UiGlyphDraw draw;

    draw = ui_draw_play_glyph;
    if (mark == 1) draw = ui_draw_pause_glyph;
    else if (mark == 2) draw = ui_draw_stop_glyph;
    ui_draw_glyph_button(x, y, w, h, draw, gw, gh, pressed, 0, focused);
}

static void
draw_tag(const SndLay *lay, int *y, const char *prefix, const char *value,
         GrFont *font)
{
    char line[UI_TITLE_N];
    int n;

    if (!has_tag(value)) {
        return;
    }
    snprintf(line, sizeof(line), "%s%s", prefix, value);
    n = (int)strlen(line);
    while (n > 3 && GrFontStringWidth(font, line, n, GR_BYTE_TEXT) > lay->track_w) {
        n--;
        memcpy(line + n - 3, "...", 4);
    }
    ui_text_font(font, lay->track_x, *y, line, GrBlack(), GrWhite());
    *y += SND_TAG_ROW;
}

static void
draw_sound(UiWindow *w)
{
    SndLay lay;
    char clock[24];
    const char *label;
    int tw, gw, gh, mark, clock_x, y;

    sound_layout(w, &lay);
    if (g_clip != NULL) {
        y = lay.tags_y;
        draw_tag(&lay, &y, "", g_clip->title, &GrFont_PC8x8);
        draw_tag(&lay, &y, "by ", g_clip->artist, &GrFont_PC6x8);
        draw_tag(&lay, &y, "from ", g_clip->album, &GrFont_PC6x8);
    }
    if (g_focus == 3 && ui_window_front() == g_win)
        ui_draw_focus_outline(lay.track_x, lay.track_y, lay.track_w, SND_ROW, 3);
    draw_pos_slider(lay.track_x, lay.track_y, lay.track_w,
                    media_ms(), media_total_ms());
    if (g_playing && !g_paused) {
        gw = ui_pause_glyph_w();
        gh = ui_pause_glyph_h();
        mark = 1;
    } else {
        gw = ui_play_glyph_w();
        gh = ui_play_glyph_h();
        mark = 0;
    }
    draw_glyph_button(lay.play_x, lay.play_y, lay.play_w, UI_BTN_H,
                      gw, gh, g_down == 1 && g_over, mark, g_focus == 1 && ui_window_front() == g_win);
    draw_glyph_button(lay.stop_x, lay.stop_y, lay.stop_w, UI_BTN_H,
                      ui_stop_glyph_w(), ui_stop_glyph_h(),
                      g_down == 2 && g_over, 2, g_focus == 2 && ui_window_front() == g_win);
    label = status_label();
    fmt_clock(clock, (int)sizeof(clock), media_ms(), media_total_ms());
    tw = GrFontStringWidth(&GrFont_PC8x8, clock, (int)strlen(clock), GR_BYTE_TEXT);
    clock_x = lay.track_x + lay.track_w - tw;
    if (clock_x > lay.label_x + SND_GAP) {
        ui_clip_push(lay.label_x, lay.text_y, clock_x - SND_GAP - 1,
                     lay.text_y + 7);
        ui_text_font(&GrFont_PC6x8, lay.label_x, lay.text_y, label,
                     GrBlack(), GrWhite());
        ui_clip_pop();
    }
    ui_text_font(&GrFont_PC8x8, clock_x, lay.text_y, clock,
                 GrBlack(), GrWhite());
}

static void
press_play(void)
{
    unsigned long started;
    int rc;

    if (g_playing && g_paused) {
        sound_resume();
        return;
    }
    if (g_playing) {
        sound_pause();
        return;
    }
    started = plat_msec();
    rc = start_play(0);
    plat_log_step(started, "sound play %s: result %d", g_logical, rc);
    alert_device(rc);
    invalidate_sound();
}

static void
press_stop(void)
{
    plat_log("sound stop %s", g_logical);
    hardware_quiet();
    rewind_media();
    invalidate_sound();
}

void
sound_press_play(void)
{
    press_play();
}

void
sound_press_stop(void)
{
    press_stop();
}

static int
sound_capture(UiWindow *w, GrEvent *ev)
{
    if (ev->p1 == ' ' && (g_focus == 1 || g_focus == 2)) {
        return sound_event(w, ev);
    }
    return 0;
}

static int
sound_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    static const int order[] = {3, 1, 2};
    int hit, mx, my, step;
    unsigned long ms;

    if (ev->type == GREV_KEY) {
        step = ui_tab_direction(ev);
        ms = media_ms();
        if (step != 0) {
            g_focus = ui_focus_next(order, 3, g_focus, step);
        } else if ((ev->p1 == GrKey_Return || ev->p1 == ' ') && g_focus == 1) {
            press_play();
        } else if ((ev->p1 == GrKey_Return || ev->p1 == ' ') && g_focus == 2) {
            press_stop();
        } else if (g_focus == 3 && media_total_ms() != 0
                   && ui_slider_key(ev->p1, media_total_ms(), 5000, &ms)) {
            media_seek(ms);
        } else {
            return 0;
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type != GREV_MOUSE && ev->type != GREV_MMOVE) {
        return 0;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    hit = hit_control(w, mx, my);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        g_down = hit;
        if (hit != 0) g_focus = hit;
        g_over = (hit == 1 || hit == 2);
        g_dragging = 0;
        if (hit == 3) {
            g_dragging = 1;
            g_drag_ms = drag_ms(w, mx);
            g_over = 0;
        }
        if (hit != 0) {
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = (int)(w - ui->windows);
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MMOVE && g_down != 0) {
        if (g_down == 3) {
            g_drag_ms = drag_ms(w, mx);
        } else {
            g_over = hit == g_down;
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        if (g_down == 3) {
            g_drag_ms = drag_ms(w, mx);
            g_dragging = 0;
            media_seek(g_drag_ms);
        } else if (g_down != 0 && hit == g_down) {
            if (g_down == 1) {
                press_play();
            } else if (g_down == 2) {
                press_stop();
            }
        }
        g_down = 0;
        g_over = 0;
        g_dragging = 0;
        ui_invalidate_window(w);
        return 1;
    }
    return 1;
}

static int
sound_close(UiWindow *w)
{
    (void)w;
    if (g_logical[0] != '\0') {
        plat_log("sound close %s", g_logical);
    }
    release_current();
    g_win = -1;
    g_down = 0;
    g_over = 0;
    g_played = 0;
    return 1;
}

int
sound_open_path(const char *logical)
{
    SndLoad load;
    unsigned long started;
    int rc, idx;

    started = plat_msec();
    ui_cursor_begin_wait();
    rc = load_file(logical, &load);
    if (rc != LOAD_OK) {
        abandon(&load);
        ui_cursor_end_wait();
        ui_zoom_cancel();
        alert_load(&load);
        if (load.why != NULL && load.why[0] != '\0') {
            plat_log_step(started, "sound open %s: result %d: %s",
                          logical != NULL ? logical : "(null)", -1, load.why);
        } else {
            plat_log_step(started, "sound open %s: result %d",
                          logical != NULL ? logical : "(null)", -1);
        }
        return -1;
    }
    release_current();
    adopt(&load);
    ui_cursor_end_wait();
    idx = ensure_window();
    if (idx < 0) {
        release_current();
        ui_zoom_cancel();
        plat_log_step(started, "sound open %s: result %d",
                      logical != NULL ? logical : "(null)", -1);
        return -1;
    }
    rc = start_play(1);
    plat_log_step(started, "sound open %s: result %d", g_logical, idx);
    if (rc != PLAT_AUDIO_OK) {
        plat_log("sound play %s: result %d", g_logical, rc);
        alert_device(rc);
    }
    invalidate_sound();
    return idx;
}

void
sound_open_another(void)
{
    char dest[FS_PATH_N];

    if (!fileui_pick_file(dest, (int)sizeof(dest))) {
        return;
    }
    if (!fs_is_sound_name(dest)) {
        ui_error("This file is not a sound.");
        return;
    }
    sound_open_path(dest);
}

void
sound_show_info(void)
{
    if (g_logical[0] == '\0') {
        plat_beep();
        return;
    }
    app_info_show(g_logical);
}

int
sound_front_is(void)
{
    UiState *ui;
    UiWindow *w;

    if (g_win < 0 || g_win >= UI_MAX_WINDOWS) {
        return 0;
    }
    ui = ui_get();
    w = &ui->windows[g_win];
    if (!w->in_use || w->draw_content != draw_sound) {
        return 0;
    }
    return ui->active_win == g_win;
}

/* soundbg 0 pauses a file while another window or the desktop
 * is front, except for Mixer so volume can change during playback.
 * The pause ends when this window or Mixer is front again.
 * A modal alert leaves the front window alone, so a file keeps
 * playing through it. The CD player is not part of this. */
static void
apply_focus_hold(void)
{
    FinderPrefs prefs;
    int hold;

    if (!g_playing) {
        g_focus_held = 0;
        return;
    }
    prefs_get(&prefs);
    hold = !prefs.soundbg && !sound_front_is() && !mixer_is_front();
    if (!hold) {
        if (g_focus_held) {
            g_focus_held = 0;
            sound_resume();
        }
        return;
    }
    if (!g_paused) {
        sound_pause();
        if (g_paused) {
            g_focus_held = 1;
        }
    }
}

void
sound_tick(void)
{
    unsigned long bucket;

    apply_focus_hold();
    if (g_paused) {
        return;
    }
    pump();
    if (!g_playing || g_dragging) {
        return;
    }
    bucket = media_ms() / 200ul;
    if (bucket != g_paint_bucket) {
        g_paint_bucket = bucket;
        invalidate_sound();
    }
}

int
sound_is_playing(void)
{
    return g_playing && !g_paused;
}

void
sound_pause(void)
{
    if (!g_playing || g_paused) {
        return;
    }
    silence_notes();
    if (g_pcm_on) {
        plat_audio_pause();
        g_trace.pumped = 0;
    }
    g_paused = 1;
    plat_log("sound pause %s", g_logical);
    invalidate_sound();
}

void
sound_resume(void)
{
    if (!g_paused) {
        return;
    }
    g_paused = 0;
    if (g_pcm_on) {
        plat_audio_resume();
    }
    g_midi_ms = plat_msec();
    if (g_eof_wait && !g_pcm_on) {
        g_eof_at = plat_msec() + period_ms();
    }
    plat_log("sound resume %s", g_logical);
    invalidate_sound();
}

long
sound_wake_ms(long until)
{
    long soon;

    if (!g_playing || g_paused) {
        return until;
    }
    soon = GrMsecTime() + 10;
    if ((long)(soon - until) < 0) {
        return soon;
    }
    return until;
}

void
sound_shutdown(void)
{
    if (g_clip == NULL && g_fp == NULL && g_win < 0 && !g_playing) {
        return;
    }
    plat_log("sound shutdown");
    release_current();
    g_win = -1;
    g_down = 0;
    g_over = 0;
    g_played = 0;
}
