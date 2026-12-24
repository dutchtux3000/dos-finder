/* Linux playback. ALSA for PCM, Nuked OPL3 for MIDI.
 * Finder does not include asoundlib.h or opl3.h outside this file
 * and src/apps/sound/opl3.c. */
#include <errno.h>
#include <string.h>
#include <alsa/asoundlib.h>
#include "platform/plat.h"
#include "apps/sound/oplwrap.h"
#include "apps/sound/volume.h"

static int g_volume[4] = {31, 31, 31, 31};

int
plat_mixer_set(int path, int level, int muted)
{
    if (path < 0 || path > 3) return -1;
    g_volume[path] = muted ? 0 : snd_volume_clamp(level);
    return 1;
}

void
plat_mixer_scale(void *pcm, int bytes, int bits, int midi)
{
    snd_volume_scale(pcm, bytes, bits, g_volume[0], g_volume[midi ? 2 : 1]);
}

static snd_pcm_t *g_pcm;
static int g_open;
static int g_held;
static int g_frames, g_rate;
static unsigned long long g_submitted, g_played;
static int g_channels;
static int g_bits;
static int g_logged;

static struct {
    int active;
    unsigned long started;
    long first_underrun;
    unsigned long underruns;
    unsigned long would_block;
    unsigned long short_writes;
    unsigned long missing_frames;
    unsigned long avail_errors;
    int avail_error;
    int prepare_error;
} g_trace;

static const int k_car[18] = {3, 4, 5, 9, 10, 11, 15, 16, 17};
static const int k_op[18] = {0,  1,  2,  3,  4,  5,  8,  9,  10,
                             11, 12, 13, 16, 17, 18, 19, 20, 21};

static void
log_alsa(int err)
{
    if (g_logged) {
        return;
    }
    g_logged = 1;
    plat_log("sound ALSA: error %d (%s)", err, snd_strerror(err));
}

static void
recover_underrun(void)
{
    int err;

    err = snd_pcm_prepare(g_pcm);
    if (g_trace.active) {
        if (g_trace.underruns == 0) {
            g_trace.first_underrun = (long)(plat_msec() - g_trace.started);
        }
        g_trace.underruns++;
        if (err < 0) {
            g_trace.prepare_error = err;
        }
    }
}

int
plat_audio_open(int rate, int channels, int bits, int frames, int *got_frames)
{
    snd_pcm_t *pcm;
    snd_pcm_hw_params_t *hw;
    snd_pcm_sw_params_t *sw;
    snd_pcm_format_t format;
    snd_pcm_uframes_t period, buffer;
    unsigned int rate_u, ch;
    int err, dir;

    plat_audio_close();
    g_logged = 0;
    if (got_frames != NULL) {
        *got_frames = 0;
    }
    if ((channels != 1 && channels != 2) || (bits != 8 && bits != 16) || rate < 8000
        || frames < 1) {
        return PLAT_AUDIO_NOCARD;
    }
    pcm = NULL;
    err = snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK);
    if (err < 0 || pcm == NULL) {
        log_alsa(err);
        return PLAT_AUDIO_NOCARD;
    }
    snd_pcm_hw_params_alloca(&hw);
    err = snd_pcm_hw_params_any(pcm, hw);
    if (err < 0) {
        log_alsa(err);
        snd_pcm_close(pcm);
        return PLAT_AUDIO_NOCARD;
    }
    format = bits == 8 ? SND_PCM_FORMAT_U8 : SND_PCM_FORMAT_S16_LE;
    err = snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
    if (err >= 0) {
        err = snd_pcm_hw_params_set_format(pcm, hw, format);
    }
    if (err >= 0) {
        ch = (unsigned int)channels;
        err = snd_pcm_hw_params_set_channels(pcm, hw, ch);
    }
    if (err >= 0) {
        rate_u = (unsigned int)rate;
        dir = 0;
        err = snd_pcm_hw_params_set_rate(pcm, hw, rate_u, dir);
    }
    if (err >= 0) {
        period = (snd_pcm_uframes_t)frames;
        dir = 0;
        err = snd_pcm_hw_params_set_period_size_near(pcm, hw, &period, &dir);
    }
    if (err >= 0) {
        buffer = period * 8;
        err = snd_pcm_hw_params_set_buffer_size_near(pcm, hw, &buffer);
    }
    if (err >= 0) {
        err = snd_pcm_hw_params(pcm, hw);
    }
    if (err < 0) {
        log_alsa(err);
        snd_pcm_close(pcm);
        return PLAT_AUDIO_NOCARD;
    }
    dir = 0;
    err = snd_pcm_hw_params_get_period_size(hw, &period, &dir);
    if (err < 0 || period < 1) {
        snd_pcm_close(pcm);
        return PLAT_AUDIO_NOCARD;
    }
    snd_pcm_sw_params_alloca(&sw);
    err = snd_pcm_sw_params_current(pcm, sw);
    if (err >= 0) {
        err = snd_pcm_sw_params_set_start_threshold(pcm, sw, period);
    }
    if (err >= 0) {
        err = snd_pcm_sw_params_set_avail_min(pcm, sw, period);
    }
    if (err >= 0) {
        err = snd_pcm_sw_params(pcm, sw);
    }
    if (err < 0) {
        log_alsa(err);
        snd_pcm_close(pcm);
        return PLAT_AUDIO_NOCARD;
    }
    err = snd_pcm_prepare(pcm);
    if (err < 0) {
        log_alsa(err);
        snd_pcm_close(pcm);
        return PLAT_AUDIO_NOCARD;
    }
    g_pcm = pcm;
    g_open = 1;
    g_frames = (int)period;
    g_rate = rate;
    g_played = g_submitted = 0;
    g_channels = channels;
    g_bits = bits;
    memset(&g_trace, 0, sizeof(g_trace));
    g_trace.active = plat_log_active();
    if (g_trace.active) {
        if (snd_pcm_hw_params_get_buffer_size(hw, &buffer) == 0) {
            plat_log("sound ALSA default: period=%lu frames, buffer=%lu frames, "
                     "start threshold=%lu frames",
                     (unsigned long)period, (unsigned long)buffer,
                     (unsigned long)period);
        }
        g_trace.started = plat_msec();
    }
    if (got_frames != NULL) {
        *got_frames = g_frames;
    }
    return PLAT_AUDIO_OK;
}

void
plat_audio_close(void)
{
    if (g_pcm != NULL) {
        snd_pcm_drop(g_pcm);
        snd_pcm_close(g_pcm);
        g_pcm = NULL;
        if (g_trace.active) {
            plat_log("sound ALSA summary: underruns=%lu, would block=%lu, "
                     "short writes=%lu, frames missing from short writes=%lu, "
                     "availability errors=%lu",
                     g_trace.underruns, g_trace.would_block, g_trace.short_writes,
                     g_trace.missing_frames, g_trace.avail_errors);
            if (g_trace.underruns != 0) {
                plat_log("sound ALSA: first underrun %ld ms after device open",
                         g_trace.first_underrun);
            }
            if (g_trace.avail_errors != 0) {
                plat_log("sound ALSA availability: last error %d (%s)",
                         g_trace.avail_error, snd_strerror(g_trace.avail_error));
            }
            if (g_trace.prepare_error != 0) {
                plat_log("sound ALSA underrun recovery: error %d (%s)",
                         g_trace.prepare_error, snd_strerror(g_trace.prepare_error));
            }
        }
    }
    g_open = 0;
    g_frames = 0;
    g_held = 0;
}

int
plat_audio_ready(void)
{
    snd_pcm_sframes_t avail;

    if (!g_open || g_pcm == NULL || g_frames < 1 || g_held) {
        return 0;
    }
    avail = snd_pcm_avail_update(g_pcm);
    if (avail == -EPIPE) {
        recover_underrun();
        return 1;
    }
    if (avail < 0) {
        if (g_trace.active) {
            g_trace.avail_errors++;
            g_trace.avail_error = (int)avail;
        }
        return 0;
    }
    return avail >= g_frames;
}

int
plat_audio_write(const void *pcm, int bytes)
{
    snd_pcm_sframes_t n;
    int bpf, frames;

    if (g_held) {
        return 1;
    }
    if (!g_open || g_pcm == NULL || pcm == NULL || bytes <= 0) {
        return -1;
    }
    bpf = g_channels * (g_bits / 8);
    if (bpf < 1) {
        return -1;
    }
    frames = bytes / bpf;
    if (frames < 1) {
        return -1;
    }
    n = snd_pcm_writei(g_pcm, pcm, (snd_pcm_uframes_t)frames);
    if (n == -EAGAIN) {
        if (g_trace.active) {
            g_trace.would_block++;
        }
        return 1;
    }
    if (n == -EPIPE) {
        recover_underrun();
        return 1;
    }
    if (n < 0) {
        log_alsa((int)n);
        return -1;
    }
    g_submitted += n;
    if (g_trace.active && n < frames) {
        g_trace.short_writes++;
        g_trace.missing_frames += (unsigned long)(frames - n);
    }
    return 0;
}

long
plat_audio_position_ms(void)
{
    snd_pcm_sframes_t delay;
    int err;

    if (!g_open || !g_pcm) return -1;
    if (!g_held) {
        err = snd_pcm_delay(g_pcm, &delay);
        if (err == -EPIPE) {
            delay = 0;
        } else if (err < 0) {
            return -1;
        }
        if (delay < 0) {
            delay = 0;
        }
        if ((unsigned long long)delay < g_submitted - g_played) {
            g_played = g_submitted - delay;
        }
    }
    return (long)(g_played * 1000 / g_rate);
}

void
plat_audio_pause(void)
{
    if (!g_open || g_pcm == NULL || g_held) {
        return;
    }
    (void)plat_audio_position_ms();
    snd_pcm_drop(g_pcm);
    g_held = 1;
}

int
plat_audio_drain(void)
{
    snd_pcm_sframes_t delay;
    int err;

    if (!g_open || g_pcm == NULL) {
        return 0;
    }
    if (g_held) {
        return 1;
    }
    err = snd_pcm_delay(g_pcm, &delay);
    if (err == 0 && delay > 0 && snd_pcm_state(g_pcm) == SND_PCM_STATE_PREPARED) {
        /* A short first write can leave data below the start threshold. */
        err = snd_pcm_start(g_pcm);
    }
    if (err == -EPIPE) {
        return 0;
    }
    if (err < 0) {
        log_alsa(err);
        return -1;
    }
    return delay > 0;
}

void
plat_audio_resume(void)
{
    int err;

    if (!g_held) {
        return;
    }
    g_held = 0;
    if (!g_open || g_pcm == NULL) {
        return;
    }
    err = snd_pcm_prepare(g_pcm);
    if (err < 0) {
        log_alsa(err);
    }
}

void
plat_audio_silence(void)
{
    plat_audio_close();
}

int
plat_opl_present(void)
{
    return 1;
}

void
plat_opl_write(unsigned reg, unsigned char val)
{
    opl3_chip_write(reg, val);
}

void
plat_opl_reset(void)
{
    opl3_chip_open(44100);
}

int
plat_opl_render(short *dst, int frames)
{
    if (dst == NULL || frames <= 0) {
        return 0;
    }
    opl3_chip_render(dst, frames);
    return 1;
}

void
plat_opl_notes_off(void)
{
    int i, ch, bank, op;

    for (i = 0; i < 18; i++) {
        bank = i >= 9 ? 0x100 : 0;
        ch = i >= 9 ? i - 9 : i;
        op = k_op[k_car[i]];
        plat_opl_write((unsigned)(0xB0 + ch + bank), 0);
        plat_opl_write((unsigned)(0x40 + op + bank), 0x3F);
    }
}

int
plat_opl_renders_pcm(void)
{
    return 1;
}
