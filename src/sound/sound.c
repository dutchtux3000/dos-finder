/* One modeless sound window. WAV and MP3 stream a period at a time.
 * MIDI writes OPL3. Linux mixes that into the same PCM device.
 * An audio CD asks the drive to play. The host only keeps the
 * position. A file shows a position slider, Play/Pause, Stop, a
 * status word, and the elapsed time over the length. The
 * status uses PC6x8. The time uses PC8x8. CD-Player and
 * a loaded track add one row: a CD-ROM list a quarter of the
 * row wide beside the track list, and Prev and Next as icon
 * buttons. The closed window is 320 px wide. A file hides those
 * four controls and the window is shorter. Play/Pause shows
 * pause.png while playing and play.png otherwise. The title bar is
 * the file name, or the track number while a disc is loaded. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <mgrxkeys.h>
#include "app/prefs.h"
#include "app/selection.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "sound/midi.h"
#include "sound/mp3dec.h"
#include "sound/sound.h"
#include "sound/wav.h"
#include "ui/finderui.h"

#define SND_PAD 8
#define SND_GAP 8
#define SND_THUMB 11
#define SND_ROW 20
/* Clear space on each side of a transport glyph. */
#define SND_GLYPH_PAD 6
#define SND_W 320
/* File player: slider, then transport. CD mode adds one pulldown
 * row above the slider. Both fit on 640x480. */
#define SND_FILE_H (UI_FRAME * 2 + UI_TITLEBAR_H + SND_PAD \
    + SND_ROW + SND_PAD + UI_BTN_H + SND_PAD)
#define SND_CD_H (UI_FRAME * 2 + UI_TITLEBAR_H + SND_PAD \
    + UI_BTN_H + SND_GAP \
    + SND_ROW + SND_PAD + UI_BTN_H + SND_PAD)
#define SND_POP_ROW 16
#define POP_NONE  0
#define POP_DRIVE 1
#define POP_TRACK 2
#define SND_WANT 512
#define SND_MAX 2048
#define SND_MIDI_RATE 44100

#define KIND_NONE 0
#define KIND_WAV  1
#define KIND_MP3  2
#define KIND_MID  3
#define KIND_CD   4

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
static int g_cd_letter;
static int g_cd_n;
static int g_cd_i;
static unsigned long g_cd_off;
static int g_cd_ndrives;
static char g_cd_letters[26];
static char g_drive_label[26][32];
static char g_track_label[PLAT_CD_MAX][12];
static FsCdTrack g_cd_tracks[PLAT_CD_MAX];
static int g_pop;
static int g_pop_hilite;
static int g_pop_scroll;
static int g_pop_skip;
static int g_pop_arm;

static void draw_sound(UiWindow *w);
static int sound_event(UiWindow *w, GrEvent *ev);
static int sound_close(UiWindow *w);
static void hardware_quiet(void);
static void rewind_media(void);
static void release_current(void);
static int start_play(int from_start);
static unsigned long media_ms(void);
static unsigned long media_total_ms(void);
static void cd_apply_title(void);
static int cd_play_from(unsigned long off);
static void cd_enter(int letter);
static void sound_pop_dismiss(UiWindow *w);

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
    if (g_kind == KIND_CD && g_cd_letter != 0) {
        plat_cd_stop(g_cd_letter);
        plat_cd_stop(g_cd_letter);
    }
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
    sound_pop_dismiss(NULL);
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
    g_cd_letter = 0;
    g_cd_n = 0;
    g_cd_i = 0;
    g_cd_off = 0;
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

    if (g_kind == KIND_CD) {
        return;
    }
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
closed_h(void)
{
    if (g_kind == KIND_CD) {
        return SND_CD_H;
    }
    return SND_FILE_H;
}

/* Top stays put. An open pulldown keeps the height it grew to. */
static void
fit_closed_size(UiWindow *w)
{
    int h, old_h, cover;

    if (w == NULL) {
        return;
    }
    h = closed_h();
    w->min_w = SND_W;
    w->min_h = h;
    if (w->pop_open) {
        return;
    }
    if (w->h == h) {
        return;
    }
    old_h = w->h;
    cover = old_h;
    if (h > cover) {
        cover = h;
    }
    ui_invalidate(w->x, w->y, w->w + UI_SHADOW, cover + UI_SHADOW);
    w->h = h;
    ui_invalidate_window(w);
}

static int
ensure_window(void)
{
    UiWindow *w;
    int x, y, h;

    h = closed_h();
    if (g_win >= 0 && g_win < UI_MAX_WINDOWS) {
        w = &ui_get()->windows[g_win];
        if (w->in_use && w->draw_content == draw_sound) {
            copy_text(w->title, UI_TITLE_N, g_title);
            w->pop_dismiss = sound_pop_dismiss;
            fit_closed_size(w);
            ui_window_raise(g_win);
            ui_invalidate_window(w);
            return g_win;
        }
    }
    x = (UI_SCREEN_W - SND_W) / 2;
    y = (UI_SCREEN_H - h) / 2;
    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    g_win = ui_window_create(UI_WK_DIALOG, g_title, x, y, SND_W, h);
    if (g_win < 0) {
        return -1;
    }
    w = &ui_get()->windows[g_win];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = SND_W;
    w->min_h = h;
    w->draw_content = draw_sound;
    w->event_content = sound_event;
    w->close_query = sound_close;
    w->pop_dismiss = sound_pop_dismiss;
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
    if (g_kind == KIND_CD && g_cd_n > 0 && g_cd_i >= 0 && g_cd_i < g_cd_n) {
        return g_cd_tracks[g_cd_i].frames * 1000ul / 75ul;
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
    } else if (g_kind == KIND_CD) {
        ms = g_cd_off * 1000ul / 75ul;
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
    if (g_kind == KIND_CD && g_cd_n < 1) {
        return "No audio CD";
    }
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
status_text_w(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC8x8, s, (int)strlen(s), GR_BYTE_TEXT);
}

typedef struct SndLay {
    int drive_x;
    int drive_y;
    int drive_w;
    int tpop_x;
    int tpop_y;
    int tpop_w;
    int track_x;
    int track_y;
    int track_w;
    int prev_x;
    int prev_w;
    int play_x;
    int play_y;
    int play_w;
    int stop_x;
    int stop_y;
    int stop_w;
    int next_x;
    int next_w;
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
    int cx, cy, cw, ch, mark, inner, span;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    inner = cw - SND_PAD * 2;
    if (inner < SND_THUMB + 1) {
        inner = SND_THUMB + 1;
    }
    lay->track_x = cx + SND_PAD;
    lay->track_w = inner;
    if (g_kind == KIND_CD) {
        lay->drive_x = cx + SND_PAD;
        lay->drive_y = cy + SND_PAD;
        span = inner - SND_GAP;
        if (span < 80) {
            span = 80;
        }
        /* CD-ROM takes one quarter. The track list takes the rest. */
        lay->drive_w = span / 4;
        if (lay->drive_w < 48) {
            lay->drive_w = 48;
        }
        lay->tpop_w = span - lay->drive_w;
        if (lay->tpop_w < 40) {
            lay->tpop_w = 40;
        }
        lay->tpop_x = lay->drive_x + lay->drive_w + SND_GAP;
        lay->tpop_y = lay->drive_y;
        lay->track_y = lay->drive_y + UI_BTN_H + SND_GAP;
    } else {
        lay->drive_x = 0;
        lay->drive_y = 0;
        lay->drive_w = 0;
        lay->tpop_x = 0;
        lay->tpop_y = 0;
        lay->tpop_w = 0;
        lay->track_y = cy + SND_PAD;
    }
    lay->play_y = lay->track_y + SND_ROW + SND_PAD;
    /* Same width in both play states, so the row does not jump. */
    mark = wider_glyph(ui_play_glyph_w(), ui_pause_glyph_w());
    lay->play_w = mark + SND_GLYPH_PAD * 2;
    lay->stop_w = ui_stop_glyph_w() + SND_GLYPH_PAD * 2;
    lay->stop_y = lay->play_y;
    if (g_kind == KIND_CD) {
        lay->prev_w = ui_prev_glyph_w() + SND_GLYPH_PAD * 2;
        lay->next_w = ui_next_glyph_w() + SND_GLYPH_PAD * 2;
        lay->prev_x = cx + SND_PAD;
        lay->play_x = lay->prev_x + lay->prev_w + SND_GAP;
        lay->stop_x = lay->play_x + lay->play_w + SND_GAP;
        lay->next_x = lay->stop_x + lay->stop_w + SND_GAP;
        lay->label_x = lay->next_x + lay->next_w + SND_GAP * 2 - 4;
    } else {
        lay->prev_x = 0;
        lay->prev_w = 0;
        lay->next_x = 0;
        lay->next_w = 0;
        lay->play_x = cx + SND_PAD;
        lay->stop_x = lay->play_x + lay->play_w + SND_GAP;
        lay->label_x = lay->stop_x + lay->stop_w + SND_GAP * 2 - 4;
    }
    /* Status is PC6x8. The clock is PC8x8. Both sit on the transport row. */
    lay->text_y = lay->play_y + (UI_BTN_H - 8) / 2;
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

/* 1 for a file, or a disc that has a track to play. */
static int
transport_ready(void)
{
    if (g_kind != KIND_CD) {
        return 1;
    }
    return g_cd_letter != 0 && g_cd_n > 0
        && g_cd_i >= 0 && g_cd_i < g_cd_n;
}

/* 1 when that direction has another track. The buttons stay
 * visible either way. */
static int
cd_can_step(int dir)
{
    int next;

    if (g_kind != KIND_CD || g_cd_n < 1 || g_cd_i < 0 || g_cd_i >= g_cd_n) {
        return 0;
    }
    next = g_cd_i + dir;
    return next >= 0 && next < g_cd_n;
}

static int
hit_control(const UiWindow *w, int mx, int my)
{
    SndLay lay;

    sound_layout(w, &lay);
    if (g_kind == KIND_CD && cd_can_step(-1)
        && ui_in_rect(mx, my, lay.prev_x, lay.play_y, lay.prev_w, UI_BTN_H)) {
        return 4;
    }
    if (transport_ready()
        && ui_in_rect(mx, my, lay.play_x, lay.play_y, lay.play_w, UI_BTN_H)) {
        return 1;
    }
    if (transport_ready()
        && ui_in_rect(mx, my, lay.stop_x, lay.stop_y, lay.stop_w, UI_BTN_H)) {
        return 2;
    }
    if (g_kind == KIND_CD && cd_can_step(1)
        && ui_in_rect(mx, my, lay.next_x, lay.play_y, lay.next_w, UI_BTN_H)) {
        return 5;
    }
    if (g_kind == KIND_CD
        && ui_in_rect(mx, my, lay.drive_x, lay.drive_y, lay.drive_w,
                      UI_BTN_H)) {
        return 6;
    }
    if (g_kind == KIND_CD
        && ui_in_rect(mx, my, lay.tpop_x, lay.tpop_y, lay.tpop_w, UI_BTN_H)) {
        return 7;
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

/* Same 50% white dither as a disabled menu item. */
static void
dither_box(int x, int y, int w, int h)
{
    int i, j;

    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            if (((i + j) & 1) == 0) {
                GrPlot(x + i, y + j, GrWhite());
            }
        }
    }
}

/* Pulldown face. An empty list stays dotted. A click does nothing. */
static void
draw_cd_popup(int x, int y, int w, int h, const char *label,
              int pressed, int disabled)
{
    if (disabled) {
        pressed = 0;
    }
    ui_draw_popup(x, y, w, h, label, pressed, 0);
    if (disabled) {
        dither_box(x + 1, y + 1, w - 2, h - 2);
    }
}

/* mark: 0 play, 1 pause, 2 stop, 3 prev, 4 next.
 * Pressed inverts the glyph. The caption stays empty.
 * A disabled mark is dotted and does not press. */
static void
draw_glyph_button(int x, int y, int w, int h, int gw, int gh,
                  int pressed, int mark, int disabled)
{
    int gx, gy;

    if (disabled) {
        pressed = 0;
    }
    ui_draw_button(x, y, w, h, "", pressed, 0);
    gx = x + (w - gw) / 2;
    gy = y + (h - gh) / 2;
    if (mark == 1) {
        ui_draw_pause_glyph(gx, gy, pressed);
    } else if (mark == 2) {
        ui_draw_stop_glyph(gx, gy, pressed);
    } else if (mark == 3) {
        ui_draw_prev_glyph(gx, gy, pressed);
    } else if (mark == 4) {
        ui_draw_next_glyph(gx, gy, pressed);
    } else {
        ui_draw_play_glyph(gx, gy, pressed);
    }
    if (disabled) {
        dither_box(gx, gy, gw, gh);
    }
}

static void
cd_remember_drives(void)
{
    int i;

    g_cd_ndrives = fs_cd_drives(g_cd_letters, 26);
    for (i = 0; i < g_cd_ndrives; i++) {
        fs_cd_drive_label(g_cd_letters[i], g_drive_label[i], 32);
    }
}

static void
cd_remember_tracks(void)
{
    int i;

    for (i = 0; i < g_cd_n && i < PLAT_CD_MAX; i++) {
        sprintf(g_track_label[i], "Track %02d", g_cd_tracks[i].number);
    }
}

static void
cd_set_names(void)
{
    if (g_cd_n > 0 && g_cd_i >= 0 && g_cd_i < g_cd_n && g_cd_letter != 0) {
        sprintf(g_title, "Track %02d", g_cd_tracks[g_cd_i].number);
        sprintf(g_logical, "%c:/Track %02d", g_cd_letter,
                g_cd_tracks[g_cd_i].number);
    } else if (g_cd_letter != 0) {
        copy_text(g_title, UI_TITLE_N, "CD-Player");
        sprintf(g_logical, "%c:/CD-Player", g_cd_letter);
    } else {
        copy_text(g_title, UI_TITLE_N, "CD-Player");
        copy_text(g_logical, FS_PATH_N, "CD-Player");
    }
}

static void
cd_apply_title(void)
{
    UiWindow *w;

    cd_set_names();
    if (g_win < 0 || g_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui_get()->windows[g_win];
    if (w->in_use && w->draw_content == draw_sound) {
        copy_text(w->title, UI_TITLE_N, g_title);
    }
}

static const char *
cd_drive_caption(void)
{
    static char buf[32];

    if (g_cd_letter == 0) {
        return "CD-ROM";
    }
    fs_cd_drive_label(g_cd_letter, buf, (int)sizeof(buf));
    if (buf[0] == '\0') {
        return "CD-ROM";
    }
    return buf;
}

static const char *
cd_track_caption(void)
{
    static char buf[16];

    if (g_cd_n < 1 || g_cd_i < 0 || g_cd_i >= g_cd_n) {
        return "Track";
    }
    sprintf(buf, "Track %02d", g_cd_tracks[g_cd_i].number);
    return buf;
}

static void
cd_enter(int letter)
{
    int n, rc;

    if (g_kind == KIND_CD) {
        hardware_quiet();
    } else if (g_kind != KIND_NONE) {
        release_current();
    }
    g_kind = KIND_CD;
    g_cd_letter = letter;
    g_cd_n = 0;
    g_cd_i = 0;
    g_cd_off = 0;
    g_playing = 0;
    g_paused = 0;
    g_played = 0;
    n = 0;
    if (letter != 0) {
        rc = fs_cd_audio(letter, g_cd_tracks, PLAT_CD_MAX, &n);
        if (rc != 0) {
            n = 0;
        }
    }
    g_cd_n = n;
    if (n > 0) {
        g_played = 1;
    }
    cd_remember_tracks();
    cd_set_names();
}

static int
cd_play_from(unsigned long off)
{
    unsigned long total, nframes, start;
    int rc;

    if (g_kind != KIND_CD || g_cd_letter == 0 || g_cd_n < 1
        || g_cd_i < 0 || g_cd_i >= g_cd_n) {
        plat_beep();
        return -1;
    }
    total = g_cd_tracks[g_cd_i].frames;
    if (off > total) {
        off = total;
    }
    nframes = total - off;
    if (nframes == 0) {
        if (g_playing || g_paused) {
            plat_cd_stop(g_cd_letter);
            plat_cd_stop(g_cd_letter);
            g_playing = 0;
            g_paused = 0;
            g_played = 1;
        }
        g_cd_off = off;
        return 0;
    }
    /* A paused drive ignores a new range until it is fully stopped. */
    plat_cd_stop(g_cd_letter);
    plat_cd_stop(g_cd_letter);
    start = g_cd_tracks[g_cd_i].start_frame + off;
    rc = plat_cd_play(g_cd_letter, start, nframes);
    g_cd_off = off;
    if (rc != 0) {
        return rc;
    }
    g_playing = 1;
    g_paused = 0;
    g_played = 1;
    g_focus_held = 0;
    g_paint_bucket = (off * 1000ul / 75ul) / 200ul;
    return 0;
}

/* Front folder on a CD-ROM, else a drive that already listed audio,
 * else the first CD-ROM. The caller reads that one disc. */
static int
cd_initial_drive(void)
{
    FolderView *m;
    int i, letter;

    m = app_selection_front_folder();
    if (m != NULL && m->path != NULL) {
        letter = fs_volume_of(m->path);
        if (letter != 0 && plat_drive_kind(letter) == PLAT_DRIVE_CDROM) {
            return letter;
        }
    }
    for (i = 0; i < g_cd_ndrives; i++) {
        if (fs_cd_cached_audio(g_cd_letters[i])) {
            return g_cd_letters[i];
        }
    }
    if (g_cd_ndrives > 0) {
        return g_cd_letters[0];
    }
    return 0;
}

void
sound_show_player(void)
{
    int idx;

    if (g_kind == KIND_CD && g_win >= 0 && g_win < UI_MAX_WINDOWS) {
        idx = g_win;
        if (ui_get()->windows[idx].in_use
            && ui_get()->windows[idx].draw_content == draw_sound) {
            ensure_window();
            return;
        }
    }
    cd_remember_drives();
    cd_enter(cd_initial_drive());
    idx = ensure_window();
    if (idx < 0) {
        release_current();
        plat_log("sound open %s: result %d", g_logical, -1);
        return;
    }
    plat_log("sound open %s: result %d", g_logical, idx);
    invalidate_sound();
}

int
sound_open_track(int letter, int number)
{
    int i, idx, rc;

    cd_remember_drives();
    cd_enter(letter);
    for (i = 0; i < g_cd_n; i++) {
        if (g_cd_tracks[i].number == number) {
            g_cd_i = i;
            break;
        }
    }
    cd_apply_title();
    idx = ensure_window();
    if (idx < 0) {
        release_current();
        plat_log("sound open %s: result %d", g_logical, -1);
        return -1;
    }
    if (i >= g_cd_n || g_cd_n < 1) {
        plat_beep();
        plat_log("sound open %s: result %d", g_logical, idx);
        invalidate_sound();
        return idx;
    }
    g_cd_off = 0;
    rc = cd_play_from(0);
    if (rc > 0) {
        ui_error("This CD cannot be played.");
    }
    plat_log("sound open %s: result %d", g_logical, idx);
    invalidate_sound();
    return idx;
}

static void
cd_step(int dir)
{
    int rc;

    if (!cd_can_step(dir)) {
        return;
    }
    g_cd_i += dir;
    g_cd_off = 0;
    cd_apply_title();
    rc = cd_play_from(0);
    if (rc > 0) {
        ui_error("This CD cannot be played.");
    }
    invalidate_sound();
}

static void
cd_poll(void)
{
    unsigned long frame, ms, bucket;
    int playing, paused, rc;

    if (g_kind != KIND_CD || g_cd_letter == 0) {
        return;
    }
    if ((!g_playing && !g_paused) || g_dragging) {
        return;
    }
    frame = 0;
    playing = 0;
    paused = 0;
    plat_cd_position(g_cd_letter, &frame, &playing, &paused);
    /* The drive stopped on its own. Play the next track when the
     * disc has one. The last track rewinds and stays stopped. */
    if (g_playing && !g_paused && !playing && !paused) {
        if (g_cd_n > 0 && g_cd_i >= 0 && g_cd_i + 1 < g_cd_n) {
            g_playing = 0;
            g_paused = 0;
            g_played = 1;
            g_cd_i++;
            g_cd_off = 0;
            cd_apply_title();
            rc = cd_play_from(0);
            if (rc > 0) {
                ui_error("This CD cannot be played.");
            }
            plat_log("sound play %s: result %d", g_logical, rc);
            invalidate_sound();
            return;
        }
        g_cd_off = 0;
        g_playing = 0;
        g_paused = 0;
        g_played = 1;
        plat_log("sound stop %s", g_logical);
        invalidate_sound();
        return;
    }
    if (g_cd_n > 0 && g_cd_i >= 0 && g_cd_i < g_cd_n
        && frame >= g_cd_tracks[g_cd_i].start_frame) {
        g_cd_off = frame - g_cd_tracks[g_cd_i].start_frame;
        if (g_cd_off > g_cd_tracks[g_cd_i].frames) {
            g_cd_off = g_cd_tracks[g_cd_i].frames;
        }
    }
    ms = g_cd_off * 1000ul / 75ul;
    bucket = ms / 200ul;
    if (bucket != g_paint_bucket) {
        g_paint_bucket = bucket;
        invalidate_sound();
    }
}

static int
pop_count(void)
{
    if (g_pop == POP_DRIVE) {
        return g_cd_ndrives;
    }
    if (g_pop == POP_TRACK) {
        return g_cd_n;
    }
    return 0;
}

static int
pop_rows_fit(const UiWindow *w, int *btn_y)
{
    SndLay lay;
    int room, rows, n;

    sound_layout(w, &lay);
    if (g_pop == POP_TRACK) {
        *btn_y = lay.tpop_y;
    } else {
        *btn_y = lay.drive_y;
    }
    n = pop_count();
    room = UI_SCREEN_H - UI_FRAME - *btn_y - 2;
    rows = room / SND_POP_ROW;
    if (rows < 1) {
        rows = 1;
    }
    if (n > 0 && rows > n) {
        rows = n;
    }
    return rows;
}

static void
pop_rect(const UiWindow *w, int *x, int *y, int *pw, int *ph)
{
    SndLay lay;
    int rows, by;

    sound_layout(w, &lay);
    rows = pop_rows_fit(w, &by);
    if (g_pop == POP_TRACK) {
        *x = lay.tpop_x;
        *pw = lay.tpop_w;
    } else {
        *x = lay.drive_x;
        *pw = lay.drive_w;
    }
    *y = by;
    *ph = rows * SND_POP_ROW + 2;
}

static void
pop_grow(UiWindow *w)
{
    int by, rows, need, limit;

    rows = pop_rows_fit(w, &by);
    need = (by + rows * SND_POP_ROW + 2) - w->y + UI_FRAME;
    if (need < closed_h()) {
        need = closed_h();
    }
    limit = UI_SCREEN_H - w->y;
    if (limit < closed_h()) {
        limit = closed_h();
    }
    if (need > limit) {
        need = limit;
    }
    w->h = need;
    w->pop_open = 1;
    w->pop_dismiss = sound_pop_dismiss;
    ui_invalidate_window(w);
}

static void
sound_pop_dismiss(UiWindow *w)
{
    int old_h, h;

    if (w == NULL && g_win >= 0 && g_win < UI_MAX_WINDOWS) {
        w = &ui_get()->windows[g_win];
        if (!w->in_use || w->draw_content != draw_sound) {
            w = NULL;
        }
    }
    g_pop = POP_NONE;
    g_pop_hilite = -1;
    g_pop_scroll = 0;
    g_pop_skip = 0;
    g_pop_arm = 0;
    if (w == NULL) {
        return;
    }
    w->pop_open = 0;
    h = closed_h();
    old_h = w->h;
    if (old_h != h) {
        ui_invalidate(w->x, w->y, w->w + UI_SHADOW, old_h + UI_SHADOW);
        w->h = h;
    }
    ui_invalidate_window(w);
}

static void
pop_reveal(const UiWindow *w, int index)
{
    int by, vis;

    if (index < 0) {
        return;
    }
    vis = pop_rows_fit(w, &by);
    if (index < g_pop_scroll) {
        g_pop_scroll = index;
    }
    if (index >= g_pop_scroll + vis) {
        g_pop_scroll = index - vis + 1;
    }
    if (g_pop_scroll < 0) {
        g_pop_scroll = 0;
    }
}

static int
pop_selected(void)
{
    int i;

    if (g_pop == POP_DRIVE) {
        for (i = 0; i < g_cd_ndrives; i++) {
            if (g_cd_letters[i] == g_cd_letter) {
                return i;
            }
        }
        return -1;
    }
    return g_cd_i;
}

static const char *
pop_text(int i)
{
    if (g_pop == POP_DRIVE) {
        if (i < 0 || i >= g_cd_ndrives) {
            return "";
        }
        return g_drive_label[i];
    }
    if (i < 0 || i >= g_cd_n) {
        return "";
    }
    return g_track_label[i];
}

static int
pop_row_at(const UiWindow *w, int mx, int my)
{
    int x, y, pw, ph, local, n, by, vis;

    n = pop_count();
    if (n < 1) {
        return -1;
    }
    pop_rect(w, &x, &y, &pw, &ph);
    if (!ui_in_rect(mx, my, x, y, pw, ph)) {
        return -1;
    }
    local = (my - (y + 1)) / SND_POP_ROW;
    vis = pop_rows_fit(w, &by);
    if (local < 0 || local >= vis) {
        return -1;
    }
    local += g_pop_scroll;
    if (local < 0 || local >= n) {
        return -1;
    }
    return local;
}

static void
pop_edge(UiWindow *w, int row)
{
    int by, vis, n;

    n = pop_count();
    vis = pop_rows_fit(w, &by);
    if (row >= 0 && row == g_pop_scroll && g_pop_scroll > 0) {
        g_pop_scroll--;
    } else if (row >= 0 && vis > 0 && row == g_pop_scroll + vis - 1
               && g_pop_scroll + vis < n) {
        g_pop_scroll++;
    }
}

static void
pop_choose(UiWindow *w, int row)
{
    int letter, rc;

    if (g_pop == POP_DRIVE) {
        if (row < 0 || row >= g_cd_ndrives) {
            sound_pop_dismiss(w);
            return;
        }
        letter = g_cd_letters[row];
        sound_pop_dismiss(w);
        cd_enter(letter);
        cd_apply_title();
        invalidate_sound();
        return;
    }
    if (row < 0 || row >= g_cd_n) {
        sound_pop_dismiss(w);
        return;
    }
    g_cd_i = row;
    g_cd_off = 0;
    sound_pop_dismiss(w);
    cd_apply_title();
    rc = cd_play_from(0);
    if (rc > 0) {
        ui_error("This CD cannot be played.");
    }
    invalidate_sound();
}

static void
open_pop(UiWindow *w, int which)
{
    UiState *ui;
    int n, cur;

    if (which == POP_DRIVE) {
        cd_remember_drives();
        n = g_cd_ndrives;
    } else {
        cd_remember_tracks();
        n = g_cd_n;
    }
    if (n < 1) {
        return;
    }
    g_pop = which;
    g_pop_scroll = 0;
    g_pop_skip = 1;
    g_pop_arm = 1;
    g_down = 0;
    g_over = 0;
    cur = pop_selected();
    g_pop_hilite = cur;
    w->pop_dismiss = sound_pop_dismiss;
    pop_grow(w);
    pop_reveal(w, g_pop_hilite);
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = g_win;
    ui_invalidate_window(w);
}

static void
pop_key(UiWindow *w, long k)
{
    int n, next;

    g_pop_arm = 0;
    g_pop_skip = 0;
    n = pop_count();
    if (k == GrKey_Escape || k == 27) {
        sound_pop_dismiss(w);
        return;
    }
    if (k == GrKey_Up || k == GrKey_Down || k == GrKey_Home || k == GrKey_End) {
        if (n < 1) {
            return;
        }
        if (k == GrKey_Home) {
            next = 0;
        } else if (k == GrKey_End) {
            next = n - 1;
        } else if (k == GrKey_Up) {
            next = (g_pop_hilite < 0) ? n - 1 : g_pop_hilite - 1;
        } else {
            next = (g_pop_hilite < 0) ? 0 : g_pop_hilite + 1;
        }
        if (next < 0) {
            next = 0;
        }
        if (next >= n) {
            next = n - 1;
        }
        g_pop_hilite = next;
        pop_reveal(w, next);
        ui_invalidate_window(w);
        return;
    }
    if ((k == GrKey_Return || k == '\n' || k == '\r') && g_pop_hilite >= 0) {
        pop_choose(w, g_pop_hilite);
    }
}

static int
pop_on_button(const UiWindow *w, int mx, int my)
{
    int hit;

    hit = hit_control(w, mx, my);
    if (g_pop == POP_DRIVE) {
        return hit == 6;
    }
    if (g_pop == POP_TRACK) {
        return hit == 7;
    }
    return 0;
}

static int
pop_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int row, mx, my;

    mx = (int)ev->p2;
    my = (int)ev->p3;
    if (ev->type == GREV_KEY) {
        pop_key(w, (long)ev->p1);
        return 1;
    }
    if (ev->type == GREV_MMOVE) {
        row = pop_row_at(w, mx, my);
        pop_edge(w, row);
        row = pop_row_at(w, mx, my);
        if (row != g_pop_hilite) {
            g_pop_hilite = row;
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        row = pop_row_at(w, mx, my);
        g_pop_arm = 1;
        g_pop_skip = 0;
        if (row >= 0) {
            g_pop_hilite = row;
        }
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = g_win;
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        row = pop_row_at(w, mx, my);
        g_pop_arm = 0;
        if (g_pop_skip) {
            g_pop_skip = 0;
            if (row < 0 && !pop_on_button(w, mx, my)) {
                sound_pop_dismiss(w);
            }
            return 1;
        }
        if (row >= 0) {
            pop_choose(w, row);
        } else {
            sound_pop_dismiss(w);
        }
        return 1;
    }
    return 1;
}

static void
draw_pop_list(const UiWindow *w)
{
    int x, y, pw, ph, i, iy, n, vis, by, gh, lx, sel, shown;
    GrColor fg, bg;

    n = pop_count();
    if (n < 1) {
        return;
    }
    pop_rect(w, &x, &y, &pw, &ph);
    vis = pop_rows_fit(w, &by);
    ui_drop_shadow(x, y, pw, ph);
    ui_fill_white(x, y, x + pw - 1, y + ph - 1);
    GrBox(x, y, x + pw - 1, y + ph - 1, GrBlack());
    sel = pop_selected();
    gh = ui_check_glyph_h();
    lx = x + 2 + ui_check_glyph_w() + 2;
    shown = 0;
    for (i = g_pop_scroll; i < n && shown < vis; i++, shown++) {
        iy = y + 1 + shown * SND_POP_ROW;
        if (i == g_pop_hilite) {
            ui_fill_black(x + 1, iy, x + pw - 2, iy + SND_POP_ROW - 1);
            fg = GrWhite();
            bg = GrBlack();
        } else {
            fg = GrBlack();
            bg = GrWhite();
        }
        ui_text(lx, iy + 1, pop_text(i), fg, bg);
        if (i == sel) {
            ui_draw_check_glyph(x + 2, iy + (SND_POP_ROW - gh) / 2,
                                i == g_pop_hilite);
        }
    }
}

static void
draw_sound(UiWindow *w)
{
    SndLay lay;
    char clock[24];
    const char *label;
    int cx, cy, cw, ch, tw, gw, gh, mark, clock_x;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    (void)ch;
    sound_layout(w, &lay);
    if (g_kind == KIND_CD && g_pop != POP_DRIVE) {
        draw_cd_popup(lay.drive_x, lay.drive_y, lay.drive_w, UI_BTN_H,
                      cd_drive_caption(), g_down == 6 && g_over,
                      g_cd_ndrives < 1);
    }
    if (g_kind == KIND_CD && g_pop != POP_TRACK) {
        draw_cd_popup(lay.tpop_x, lay.tpop_y, lay.tpop_w, UI_BTN_H,
                      cd_track_caption(), g_down == 7 && g_over,
                      g_cd_n < 1);
    }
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
    if (g_kind == KIND_CD) {
        draw_glyph_button(lay.prev_x, lay.play_y, lay.prev_w, UI_BTN_H,
                          ui_prev_glyph_w(), ui_prev_glyph_h(),
                          g_down == 4 && g_over, 3, !cd_can_step(-1));
    }
    draw_glyph_button(lay.play_x, lay.play_y, lay.play_w, UI_BTN_H,
                      gw, gh, g_down == 1 && g_over, mark, !transport_ready());
    draw_glyph_button(lay.stop_x, lay.stop_y, lay.stop_w, UI_BTN_H,
                      ui_stop_glyph_w(), ui_stop_glyph_h(),
                      g_down == 2 && g_over, 2, !transport_ready());
    if (g_kind == KIND_CD) {
        draw_glyph_button(lay.next_x, lay.play_y, lay.next_w, UI_BTN_H,
                          ui_next_glyph_w(), ui_next_glyph_h(),
                          g_down == 5 && g_over, 4, !cd_can_step(1));
    }
    label = status_label();
    fmt_clock(clock, (int)sizeof(clock), media_ms(), media_total_ms());
    tw = status_text_w(clock);
    clock_x = cx + cw - SND_PAD - tw;
    if (clock_x > lay.label_x + SND_GAP) {
        ui_clip_push(lay.label_x, lay.text_y, clock_x - SND_GAP - 1,
                     lay.text_y + 7);
        ui_text_font(&GrFont_PC6x8, lay.label_x, lay.text_y, label,
                     GrBlack(), GrWhite());
        ui_clip_pop();
    }
    ui_text_font(&GrFont_PC8x8, clock_x, lay.text_y, clock,
                 GrBlack(), GrWhite());
    if (g_kind == KIND_CD && g_pop != POP_NONE) {
        draw_pop_list(w);
    }
}

static void
press_play(void)
{
    unsigned long started;
    int rc;

    if (g_kind == KIND_CD) {
        if (!transport_ready()) {
            return;
        }
        if (g_playing && g_paused) {
            rc = plat_cd_resume(g_cd_letter);
            if (rc != 0) {
                ui_error("This CD cannot be played.");
            } else {
                g_paused = 0;
                plat_log("sound resume %s", g_logical);
            }
        } else if (g_playing) {
            rc = plat_cd_stop(g_cd_letter);
            if (rc != 0) {
                ui_error("This CD cannot be played.");
            } else {
                g_paused = 1;
                plat_log("sound pause %s", g_logical);
            }
        } else {
            rc = cd_play_from(g_cd_off);
            if (rc > 0) {
                ui_error("This CD cannot be played.");
            }
        }
        invalidate_sound();
        return;
    }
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
    int rc, rc2;

    if (g_kind == KIND_CD) {
        if (!transport_ready()) {
            return;
        }
        rc = 0;
        rc2 = 0;
        if (g_cd_letter != 0) {
            rc = plat_cd_stop(g_cd_letter);
            rc2 = plat_cd_stop(g_cd_letter);
        }
        g_playing = 0;
        g_paused = 0;
        g_focus_held = 0;
        g_cd_off = 0;
        g_played = 1;
        plat_log("sound stop %s", g_logical);
        if (rc != 0 || rc2 != 0) {
            ui_error("This CD cannot be played.");
        }
        invalidate_sound();
        return;
    }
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
        if (g_pop != POP_NONE) {
            pop_key(w, (long)ev->p1);
            return 1;
        }
        return 0;
    }
    if (ev->type != GREV_MOUSE && ev->type != GREV_MMOVE) {
        return 0;
    }
    if (g_pop != POP_NONE) {
        return pop_event(w, ev);
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    hit = hit_control(w, mx, my);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        if (hit == 6) {
            open_pop(w, POP_DRIVE);
            return 1;
        }
        if (hit == 7) {
            open_pop(w, POP_TRACK);
            return 1;
        }
        g_down = hit;
        g_over = (hit == 1 || hit == 2 || hit == 4 || hit == 5);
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
            if (g_kind == KIND_CD && transport_ready()) {
                cd_play_from(g_drag_ms * 75ul / 1000ul);
            } else {
                media_seek(g_drag_ms);
            }
        } else if (g_down != 0 && hit == g_down) {
            if (g_down == 1) {
                press_play();
            } else if (g_down == 2) {
                press_stop();
            } else if (g_down == 4) {
                cd_step(-1);
            } else if (g_down == 5) {
                cd_step(1);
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

/* soundbg 0 pauses a file while another window or the desktop
 * is front. The pause ends when this window is front again.
 * A disc keeps playing either way. A modal alert leaves the
 * front window alone, so a file keeps playing through it.
 * A copy leaves a playing disc running unless the files are read
 * from that disc. A paused disc stays paused. Move and Delete
 * still pause the disc. */
static void
apply_focus_hold(void)
{
    FinderPrefs prefs;
    int hold;

    if (!g_playing) {
        g_focus_held = 0;
        return;
    }
    if (g_kind == KIND_CD) {
        if (g_focus_held) {
            g_focus_held = 0;
            sound_resume();
        }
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
    if (g_kind == KIND_CD) {
        cd_poll();
        return;
    }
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
sound_cd_drive(void)
{
    if (g_kind != KIND_CD || g_cd_letter == 0 || !g_playing || g_paused) {
        return 0;
    }
    return g_cd_letter;
}

int
sound_cd_loaded(void)
{
    if (g_kind != KIND_CD || g_cd_letter == 0) {
        return 0;
    }
    return g_cd_letter;
}

void
sound_pause(void)
{
    int rc;

    if (!g_playing || g_paused) {
        return;
    }
    if (g_kind == KIND_CD) {
        rc = 0;
        if (g_cd_letter != 0) {
            rc = plat_cd_stop(g_cd_letter);
        }
        if (rc != 0) {
            plat_log("sound pause %s: result %d", g_logical, rc);
            return;
        }
        g_paused = 1;
        plat_log("sound pause %s", g_logical);
        invalidate_sound();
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
    int rc;

    if (!g_paused) {
        return;
    }
    if (g_kind == KIND_CD) {
        rc = 0;
        if (g_cd_letter != 0) {
            rc = plat_cd_resume(g_cd_letter);
        }
        g_focus_held = 0;
        if (rc != 0) {
            plat_log("sound resume %s: result %d", g_logical, rc);
            return;
        }
        g_paused = 0;
        plat_log("sound resume %s", g_logical);
        invalidate_sound();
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
