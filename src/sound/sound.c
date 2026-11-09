/* One modeless sound window. WAV and MP3 stream a period at a time.
 * MIDI writes OPL3. Linux mixes that into the same PCM device.
 * The content is a position slider, Play/Pause and Stop glyphs,
 * a status word, and the elapsed time over the length.
 * Play/Pause shows pause.png while playing and play.png otherwise.
 * The title bar is the file name. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "app/prefs.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "sound/midi.h"
#include "sound/mp3dec.h"
#include "sound/sound.h"
#include "sound/wav.h"
#include "ui/finderui.h"

#define SND_PAD 16
#define SND_GAP 8
#define SND_THUMB 11
#define SND_ROW 20
/* Clear space on each side of a transport glyph. */
#define SND_GLYPH_PAD 10
#define SND_W 432
#define SND_H (UI_FRAME * 2 + UI_TITLEBAR_H + SND_PAD + SND_ROW + SND_PAD + UI_BTN_H + SND_PAD)
#define SND_WANT 512
#define SND_MAX 2048
#define SND_MIDI_RATE 44100

#define KIND_NONE 0
#define KIND_WAV  1
#define KIND_MP3  2
#define KIND_MID  3

#define LOAD_OK  0
#define LOAD_BAD 1
#define LOAD_MEM 2
#define LOAD_SYS 3

typedef struct SndLoad {
    int kind;
    int code;
    int sys;
    FILE *fp;
    WavFile wav;
    Mp3File *mp3;
    MidiSong *midi;
    int rate;
    int channels;
    int bits;
    char logical[FS_PATH_N];
    char temp[FS_PATH_N];
    char title[UI_TITLE_N];
    const char *why;
} SndLoad;

static int g_win = -1;
static int g_playing;
static int g_paused;
/* Paused because the sound window is not front and soundbg is off. */
static int g_focus_held;
static int g_played;
static int g_kind;
static int g_down;
static int g_over;
static int g_dragging;
static unsigned long g_drag_ms;
static unsigned long g_paint_bucket;
static int g_rate;
static int g_channels;
static int g_bits;
static int g_period;
static int g_pcm_on;
static int g_midi_hw;
static int g_midi_armed;
static int g_wrote;
static int g_eof_wait;
static unsigned long g_midi_ms;
static unsigned long g_eof_at;
static FILE *g_fp;
static WavFile g_wav;
static Mp3File *g_mp3;
static MidiSong *g_midi;
static char g_logical[FS_PATH_N];
static char g_temp[FS_PATH_N];
static char g_title[UI_TITLE_N];
static short g_pcm[SND_MAX * 2];

static void draw_sound(UiWindow *w);
static int sound_event(UiWindow *w, GrEvent *ev);
static int sound_close(UiWindow *w);
static void hardware_quiet(void);
static void rewind_media(void);
static void release_current(void);
static int start_play(int from_start);
static unsigned long media_ms(void);
static unsigned long media_total_ms(void);

static void
opl_cb(void *ud, unsigned reg, unsigned char val)
{
    (void)ud;
    plat_opl_write(reg, val);
}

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

static int
kind_of(const char *logical)
{
    const char *dot;

    if (logical == NULL) {
        return KIND_NONE;
    }
    dot = strrchr(logical, '.');
    if (dot == NULL) {
        return KIND_NONE;
    }
    if (plat_pathcasecmp(dot, ".WAV") == 0) {
        return KIND_WAV;
    }
    if (plat_pathcasecmp(dot, ".MP3") == 0) {
        return KIND_MP3;
    }
    if (plat_pathcasecmp(dot, ".MID") == 0
        || plat_pathcasecmp(dot, ".MIDI") == 0) {
        return KIND_MID;
    }
    return KIND_NONE;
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
    if (g_kind == KIND_WAV) {
        wav_rewind(&g_wav);
    } else if (g_kind == KIND_MP3 && g_mp3 != NULL) {
        mp3_rewind(g_mp3);
    } else if (g_kind == KIND_MID && g_midi != NULL) {
        midi_rewind(g_midi);
    }
}

static void
hardware_quiet(void)
{
    if (g_playing || g_pcm_on || g_midi_armed) {
        if (g_kind == KIND_MID) {
            if (g_midi != NULL) {
                midi_notes_off(g_midi, opl_cb, NULL);
            }
            plat_opl_notes_off();
        }
        if (g_pcm_on) {
            plat_audio_silence();
            g_pcm_on = 0;
        }
    }
    g_playing = 0;
    g_paused = 0;
    g_focus_held = 0;
    g_eof_wait = 0;
    g_midi_armed = 0;
    g_midi_hw = 0;
    g_wrote = 0;
}

static void
release_current(void)
{
    hardware_quiet();
    if (g_mp3 != NULL) {
        mp3_close(g_mp3);
        g_mp3 = NULL;
    }
    if (g_midi != NULL) {
        midi_close(g_midi);
        g_midi = NULL;
    }
    if (g_fp != NULL) {
        fclose(g_fp);
        g_fp = NULL;
    }
    memset(&g_wav, 0, sizeof(g_wav));
    if (g_temp[0] != '\0') {
        unlink_logical(g_temp);
        g_temp[0] = '\0';
    }
    g_kind = KIND_NONE;
    g_logical[0] = '\0';
    g_rate = 0;
    g_channels = 0;
    g_bits = 0;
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
    if (load->mp3 != NULL) {
        mp3_close(load->mp3);
        load->mp3 = NULL;
    }
    if (load->midi != NULL) {
        midi_close(load->midi);
        load->midi = NULL;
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
    g_kind = load->kind;
    g_fp = load->fp;
    load->fp = NULL;
    g_wav = load->wav;
    g_mp3 = load->mp3;
    load->mp3 = NULL;
    g_midi = load->midi;
    load->midi = NULL;
    g_rate = load->rate;
    g_channels = load->channels;
    g_bits = load->bits;
    copy_text(g_logical, (int)sizeof(g_logical), load->logical);
    copy_text(g_temp, (int)sizeof(g_temp), load->temp);
    copy_text(g_title, (int)sizeof(g_title), load->title);
    load->temp[0] = '\0';
    g_wav.fp = g_fp;
}

static int
bad(SndLoad *load, const char *why)
{
    load->code = LOAD_BAD;
    load->why = why;
    return LOAD_BAD;
}

static int
load_file(const char *logical, SndLoad *load)
{
    char host[PLAT_PATH_N];
    const char *open_path;
    int kind, rc;

    memset(load, 0, sizeof(*load));
    load->code = LOAD_BAD;
    if (logical == NULL || logical[0] == '\0') {
        return bad(load, "The name is not a sound.");
    }
    kind = kind_of(logical);
    if (kind == KIND_NONE) {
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
    load->kind = kind;
    if (kind == KIND_WAV) {
        if (wav_open(load->fp, &load->wav) != 0) {
            return bad(load, wav_fail_text());
        }
        load->rate = load->wav.rate;
        load->channels = load->wav.channels;
        load->bits = load->wav.bits;
    } else if (kind == KIND_MP3) {
        rc = mp3_open(load->fp, &load->mp3);
        if (rc == 2) {
            load->code = LOAD_MEM;
            return LOAD_MEM;
        }
        if (rc != 0 || load->mp3 == NULL) {
            return bad(load, mp3_fail_text());
        }
        load->rate = mp3_rate(load->mp3);
        load->channels = mp3_channels(load->mp3);
        load->bits = 16;
    } else {
        rc = midi_open(load->fp, &load->midi);
        if (rc == 2) {
            load->code = LOAD_MEM;
            return LOAD_MEM;
        }
        if (rc != 0 || load->midi == NULL) {
            return bad(load, midi_fail_text());
        }
        load->rate = SND_MIDI_RATE;
        load->channels = 2;
        load->bits = 16;
    }
    if (load->rate < 8000 || load->rate > 45454) {
        return bad(load, "The sample rate is outside 8000 to 45454 Hz.");
    }
    if (load->channels != 1 && load->channels != 2) {
        return bad(load, "It is not mono or stereo.");
    }
    if (load->bits != 8 && load->bits != 16) {
        return bad(load, "It is not 8-bit or 16-bit.");
    }
    load->code = LOAD_OK;
    return LOAD_OK;
}

/* Headline, then one sentence on the next line. */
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
    } else {
        if (load->why == NULL || load->why[0] == '\0') {
            alert_line("This file is not a sound.",
                       "The sound data could not be read.");
        } else {
            alert_line("This file is not a sound.", load->why);
        }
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
    rate = g_rate > 0 ? g_rate : SND_MIDI_RATE;
    ms = (unsigned long)frames * 1000ul / (unsigned long)rate;
    if (ms < 1) {
        ms = 1;
    }
    return ms;
}

static int
start_play(int from_start)
{
    int got, rc;

    hardware_quiet();
    if (from_start) {
        rewind_media();
    }
    g_played = 1;
    g_period = 0;
    g_pcm_on = 0;
    g_midi_hw = 0;
    g_midi_armed = 0;
    if (g_kind == KIND_NONE || g_fp == NULL) {
        return PLAT_AUDIO_NOCARD;
    }
    if (g_kind == KIND_MID && !plat_opl_renders_pcm()) {
        if (!plat_opl_present()) {
            return PLAT_AUDIO_NOCARD;
        }
        g_midi_hw = 1;
        g_playing = 1;
        g_midi_ms = plat_msec();
        return PLAT_AUDIO_OK;
    }
    rc = plat_audio_open(g_rate, g_channels, g_bits, SND_WANT, &got);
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

    if (got >= full) {
        return;
    }
    p = (unsigned char *)g_pcm;
    if (g_bits == 8) {
        for (i = got; i < full; i++) {
            p[i] = 128;
        }
    } else {
        memset(p + got, 0, (size_t)(full - got));
    }
}

/* 0 at EOF with nothing new. 1 a full period. 2 the last, short period. */
static int
produce(int *nbytes)
{
    int n, got, frame, alive;

    *nbytes = 0;
    frame = g_channels * (g_bits / 8);
    if (frame < 1 || g_period < 1) {
        return 0;
    }
    if (g_kind == KIND_WAV) {
        n = wav_read(&g_wav, g_pcm, g_period * frame);
        if (n <= 0) {
            return 0;
        }
        n -= n % frame;
        if (n <= 0) {
            return 0;
        }
        *nbytes = n;
        return n < g_period * frame ? 2 : 1;
    }
    if (g_kind == KIND_MP3) {
        got = 0;
        while (got < g_period) {
            n = mp3_read(g_mp3, g_pcm + got * g_channels, g_period - got);
            if (n <= 0) {
                break;
            }
            got += n;
        }
        if (got <= 0) {
            return 0;
        }
        *nbytes = got * frame;
        return got < g_period ? 2 : 1;
    }
    if (g_kind == KIND_MID) {
        alive = midi_render(g_midi, g_rate, g_period, opl_cb, NULL);
        if (!plat_opl_render(g_pcm, g_period)) {
            return 0;
        }
        *nbytes = g_period * frame;
        return alive ? 1 : 2;
    }
    return 0;
}

static void
arm_eof(void)
{
    g_eof_wait = 1;
    g_eof_at = plat_msec() + period_ms();
    g_wrote = 0;
}

static void
dos_midi_tick(void)
{
    unsigned long now, dt;
    int frames, alive;

    if (g_midi == NULL) {
        plat_log("sound stop %s", g_logical);
        finish_eof();
        return;
    }
    if (!g_midi_armed) {
        alive = midi_render(g_midi, SND_MIDI_RATE, 1, opl_cb, NULL);
        g_midi_armed = 1;
        g_midi_ms = plat_msec();
        if (!alive) {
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
    frames = (int)(dt * (unsigned long)SND_MIDI_RATE / 1000ul);
    if (frames < 1) {
        frames = 1;
    }
    alive = midi_render(g_midi, SND_MIDI_RATE, frames, opl_cb, NULL);
    if (!alive) {
        arm_eof();
    }
}

static void
pump(void)
{
    int i, kind, n, full, wr;

    if (!g_playing) {
        return;
    }
    if (g_eof_wait) {
        if ((long)(plat_msec() - g_eof_at) >= 0) {
            plat_log("sound stop %s", g_logical);
            finish_eof();
        }
        return;
    }
    if (g_midi_hw) {
        dos_midi_tick();
        return;
    }
    full = g_period * g_channels * (g_bits / 8);
    if (full < 1 || full > (int)sizeof(g_pcm)) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (!plat_audio_ready()) {
            return;
        }
        kind = produce(&n);
        if (kind == 0) {
            if (g_wrote) {
                arm_eof();
            } else {
                plat_log("sound stop %s", g_logical);
                finish_eof();
            }
            return;
        }
        if (n < full) {
            pad_to(n, full);
        }
        wr = plat_audio_write(g_pcm, full);
        if (wr > 0) {
            return;
        }
        if (wr < 0) {
            plat_log("sound play %s: write failed", g_logical);
            hardware_quiet();
            rewind_media();
            invalidate_sound();
            return;
        }
        g_wrote = 1;
        if (kind == 2) {
            arm_eof();
            return;
        }
    }
}

static int
ensure_window(void)
{
    UiWindow *w;
    int x, y;

    if (g_win >= 0 && g_win < UI_MAX_WINDOWS) {
        w = &ui_get()->windows[g_win];
        if (w->in_use && w->draw_content == draw_sound) {
            copy_text(w->title, UI_TITLE_N, g_title);
            ui_window_raise(g_win);
            ui_invalidate_window(w);
            return g_win;
        }
    }
    x = (UI_SCREEN_W - SND_W) / 2;
    y = (UI_SCREEN_H - SND_H) / 2;
    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    g_win = ui_window_create(UI_WK_DIALOG, g_title, x, y, SND_W, SND_H);
    if (g_win < 0) {
        return -1;
    }
    w = &ui_get()->windows[g_win];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = SND_W;
    w->min_h = SND_H;
    w->draw_content = draw_sound;
    w->event_content = sound_event;
    w->close_query = sound_close;
    ui_invalidate_window(w);
    return g_win;
}

static unsigned long
media_total_ms(void)
{
    if (g_kind == KIND_WAV) {
        return wav_ms_total(&g_wav);
    }
    if (g_kind == KIND_MP3 && g_mp3 != NULL) {
        return mp3_ms_total(g_mp3);
    }
    if (g_kind == KIND_MID && g_midi != NULL) {
        return midi_ms_total(g_midi);
    }
    return 0;
}

static unsigned long
media_pos_ms(void)
{
    unsigned long ms, total;

    if (g_kind == KIND_WAV) {
        ms = wav_ms(&g_wav);
    } else if (g_kind == KIND_MP3 && g_mp3 != NULL) {
        ms = mp3_ms(g_mp3);
    } else if (g_kind == KIND_MID && g_midi != NULL) {
        ms = midi_ms(g_midi);
    } else {
        ms = 0;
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
    if (g_kind == KIND_WAV) {
        wav_seek_ms(&g_wav, ms);
    } else if (g_kind == KIND_MP3 && g_mp3 != NULL) {
        mp3_seek_ms(g_mp3, ms);
    } else if (g_kind == KIND_MID && g_midi != NULL) {
        midi_seek_ms(g_midi, ms);
        if (g_playing) {
            midi_notes_off(g_midi, opl_cb, NULL);
            plat_opl_notes_off();
        }
    } else {
        return;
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

typedef struct SndLay {
    int track_x;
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
    int cx, cy, cw, ch, mark;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    lay->track_x = cx + SND_PAD;
    lay->track_y = cy + SND_PAD;
    lay->track_w = cw - SND_PAD * 2;
    if (lay->track_w < SND_THUMB + 1) {
        lay->track_w = SND_THUMB + 1;
    }
    lay->play_y = lay->track_y + SND_ROW + SND_PAD;
    lay->play_x = cx + SND_PAD;
    /* Same width in both states, so the row does not jump. */
    mark = wider_glyph(ui_play_glyph_w(), ui_pause_glyph_w());
    lay->play_w = mark + SND_GLYPH_PAD * 2;
    lay->stop_x = lay->play_x + lay->play_w + SND_GAP;
    lay->stop_y = lay->play_y;
    lay->stop_w = ui_stop_glyph_w() + SND_GLYPH_PAD * 2;
    lay->text_y = lay->play_y + (UI_BTN_H - ui_text_height()) / 2;
    lay->label_x = lay->stop_x + lay->stop_w + SND_GAP * 2;
}

static void
draw_pos_slider(int x, int y, int w, unsigned long ms, unsigned long total)
{
    int span, tx;

    GrLine(x, y + 10, x + w - 1, y + 10, GrBlack());
    span = w - SND_THUMB;
    if (span < 1) {
        span = 1;
    }
    tx = x;
    if (total > 0) {
        tx = x + (int)((unsigned long long)ms * (unsigned long long)span
                       / (unsigned long long)total);
    }
    ui_fill_white(tx, y + 2, tx + SND_THUMB - 1, y + 17);
    GrBox(tx, y + 2, tx + SND_THUMB - 1, y + 17, GrBlack());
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
    int span, v;
    unsigned long total;

    sound_layout(w, &lay);
    total = media_total_ms();
    span = lay.track_w - SND_THUMB;
    if (span < 1 || total == 0) {
        return 0;
    }
    v = mx - lay.track_x - SND_THUMB / 2;
    if (v < 0) {
        v = 0;
    }
    if (v > span) {
        v = span;
    }
    return (unsigned long)((unsigned long long)v * (unsigned long long)total
                            / (unsigned long long)span);
}

/* mark: 0 play.png, 1 pause.png, 2 stop.png. Pressed inverts the glyph. */
static void
draw_glyph_button(int x, int y, int w, int h, int gw, int gh,
                  int pressed, int mark)
{
    ui_draw_button(x, y, w, h, "", pressed, 0);
    x += (w - gw) / 2;
    y += (h - gh) / 2;
    if (mark == 1) {
        ui_draw_pause_glyph(x, y, pressed);
    } else if (mark == 2) {
        ui_draw_stop_glyph(x, y, pressed);
    } else {
        ui_draw_play_glyph(x, y, pressed);
    }
}

static void
draw_sound(UiWindow *w)
{
    SndLay lay;
    char clock[24];
    const char *label;
    int cx, cy, cw, ch, tw, gw, gh, mark;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    (void)ch;
    sound_layout(w, &lay);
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
                      gw, gh, g_down == 1 && g_over, mark);
    draw_glyph_button(lay.stop_x, lay.stop_y, lay.stop_w, UI_BTN_H,
                      ui_stop_glyph_w(), ui_stop_glyph_h(),
                      g_down == 2 && g_over, 2);
    label = status_label();
    ui_text(lay.label_x, lay.text_y, label, GrBlack(), GrWhite());
    fmt_clock(clock, (int)sizeof(clock), media_ms(), media_total_ms());
    tw = ui_text_width(clock);
    ui_text(cx + cw - SND_PAD - tw, lay.text_y, clock, GrBlack(), GrWhite());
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

static int
sound_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int hit, mx, my;

    if (ev->type == GREV_KEY) {
        return 0;
    }
    if (ev->type != GREV_MOUSE && ev->type != GREV_MMOVE) {
        return 0;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    hit = hit_control(w, mx, my);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        g_down = hit;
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

static int
sound_is_front(void)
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

/* soundbg 0 pauses while another window or the desktop is front.
 * The pause ends when this window is front again. A modal alert
 * leaves the front window alone, so the sound keeps playing. */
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
    hold = !prefs.soundbg && !sound_is_front();
    if (!hold) {
        if (g_focus_held) {
            g_focus_held = 0;
            sound_resume();
        }
        return;
    }
    if (!g_paused) {
        sound_pause();
        g_focus_held = 1;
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

void
sound_pause(void)
{
    if (!g_playing || g_paused) {
        return;
    }
    if (g_kind == KIND_MID) {
        if (g_midi != NULL) {
            midi_notes_off(g_midi, opl_cb, NULL);
        }
        plat_opl_notes_off();
    }
    if (g_pcm_on) {
        plat_audio_pause();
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
    if (g_eof_wait) {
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
    if (g_kind == KIND_NONE && g_fp == NULL && g_win < 0 && !g_playing) {
        return;
    }
    plat_log("sound shutdown");
    release_current();
    g_win = -1;
    g_down = 0;
    g_over = 0;
    g_played = 0;
}
