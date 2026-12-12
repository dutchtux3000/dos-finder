/* GNU11 boundary. Finder does not include ibxm.h. */
#include "ibxm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform/plat_memory.h"
#include "apps/sound/moddec.h"
#include "apps/sound/snddxe.h"

#define MOD_RATE 22050
#define MOD_MAX  (8L * 1024L * 1024L)

struct ModFile {
    struct module *module;
    char title[sizeof(((struct module *)0)->name)];
    struct replay *replay;
    int *mix;
    int mix_frames;
    int mix_used;
    int duration;
    int pos;
    int rate;
};

static char g_msg[64];
static const char *g_why = "";

static short
clamp16(int ampl)
{
    if (ampl > 32767) {
        return 32767;
    }
    if (ampl < -32768) {
        return (short)-32768;
    }
    return (short)ampl;
}

static unsigned long
frames_ms(int frames, int rate)
{
    unsigned long f, r;

    if (frames <= 0 || rate <= 0) {
        return 0;
    }
    f = (unsigned long)frames;
    r = (unsigned long)rate;
    return (f / r) * 1000ul + (f % r) * 1000ul / r;
}

static int
mix_cap(int tempo)
{
    int cap, tick;

    cap = calculate_mix_buf_len(MOD_RATE);
    if (tempo > 0 && tempo < 32) {
        tick = (MOD_RATE * 5) / (tempo * 2);
        tick = (tick + 65) * 4;
        if (tick > cap) {
            cap = tick;
        }
    }
    return cap;
}

const char *
mod_fail_text(void)
{
    return g_why != NULL ? g_why : "";
}

int
mod_rate(const ModFile *m)
{
    return m != NULL ? m->rate : 0;
}

int
mod_channels(const ModFile *m)
{
    return m != NULL ? 2 : 0;
}

const char *
mod_title(const ModFile *m)
{
    return m != NULL ? m->title : "";
}

void
mod_close(ModFile *m)
{
    if (m == NULL) {
        return;
    }
    if (m->replay != NULL) {
        dispose_replay(m->replay);
    }
    if (m->module != NULL) {
        dispose_module(m->module);
    }
    plat_block_free(m->mix);
    free(m);
}

static int
read_all(FILE *fp, char **out, int *out_len)
{
    long len, nread;
    char *buf;

    *out = NULL;
    *out_len = 0;
    if (fseek(fp, 0L, SEEK_END) != 0) {
        return 1;
    }
    len = ftell(fp);
    if (len < 0) {
        return 1;
    }
    if (len > MOD_MAX) {
        return 2;
    }
    if (fseek(fp, 0L, SEEK_SET) != 0) {
        return 1;
    }
    if (len == 0) {
        return 0;
    }
    buf = (char *)plat_block_alloc((unsigned long)len);
    if (buf == NULL) {
        return 2;
    }
    nread = (long)fread(buf, 1, (size_t)len, fp);
    if (nread != len) {
        plat_block_free(buf);
        return 1;
    }
    *out = buf;
    *out_len = (int)len;
    return 0;
}

int
mod_open(FILE *fp, ModFile **out)
{
    char *buf;
    struct data data;
    struct module *module;
    struct replay *replay;
    ModFile *m;
    const char *title;
    size_t title_len;
    int len, rc, cap, duration;

    if (out != NULL) {
        *out = NULL;
    }
    g_why = "";
    memset(g_msg, 0, sizeof(g_msg));
    if (fp == NULL || out == NULL) {
        g_why = "The sound data could not be read.";
        return 1;
    }
    buf = NULL;
    len = 0;
    rc = read_all(fp, &buf, &len);
    if (rc != 0) {
        if (rc == 1) {
            g_why = "The sound data could not be read.";
        }
        return rc;
    }
    data.buffer = buf;
    data.length = len;
    module = module_load(&data, g_msg);
    plat_block_free(buf);
    if (module == NULL) {
        if (g_msg[0] == '\0') {
            return 2;
        }
        g_why = g_msg;
        return 1;
    }
    replay = new_replay(module, MOD_RATE, 0);
    if (replay == NULL) {
        dispose_module(module);
        return 2;
    }
    cap = mix_cap(module->default_tempo);
    m = (ModFile *)calloc(1, sizeof(*m));
    if (m == NULL) {
        dispose_replay(replay);
        dispose_module(module);
        return 2;
    }
    m->mix = (int *)plat_block_alloc((unsigned long)cap * sizeof(int));
    if (m->mix == NULL) {
        free(m);
        dispose_replay(replay);
        dispose_module(module);
        return 2;
    }
    m->module = module;
    title = module->name;
    while (*title == ' ') {
        title++;
    }
    title_len = strlen(title);
    while (title_len > 0 && title[title_len - 1] == ' ') {
        title_len--;
    }
    memcpy(m->title, title, title_len);
    m->replay = replay;
    m->rate = MOD_RATE;
    duration = replay_calculate_duration(replay);
    if (duration < 1) {
        mod_close(m);
        g_why = "Invalid module file!";
        return 1;
    }
    m->duration = duration;
    *out = m;
    return 0;
}

int
mod_read(ModFile *m, short *dst, int max_frames)
{
    int got, n, i, left;
    int *src;

    if (m == NULL || dst == NULL || max_frames < 1 || m->replay == NULL) {
        return 0;
    }
    got = 0;
    while (got < max_frames) {
        if (m->mix_used >= m->mix_frames) {
            if (m->pos >= m->duration) {
                break;
            }
            n = replay_get_audio(m->replay, m->mix, 0);
            if (n < 1) {
                break;
            }
            left = m->duration - m->pos;
            if (n > left) {
                n = left;
            }
            m->mix_frames = n;
            m->mix_used = 0;
            if (n < 1) {
                break;
            }
        }
        n = m->mix_frames - m->mix_used;
        if (n > max_frames - got) {
            n = max_frames - got;
        }
        src = m->mix + m->mix_used * 2;
        for (i = 0; i < n; i++) {
            dst[(got + i) * 2] = clamp16(src[i * 2]);
            dst[(got + i) * 2 + 1] = clamp16(src[i * 2 + 1]);
        }
        m->mix_used += n;
        m->pos += n;
        got += n;
    }
    return got;
}

unsigned long
mod_ms(const ModFile *m)
{
    if (m == NULL) {
        return 0;
    }
    return frames_ms(m->pos, m->rate);
}

unsigned long
mod_ms_total(const ModFile *m)
{
    if (m == NULL) {
        return 0;
    }
    return frames_ms(m->duration, m->rate);
}

void
mod_seek_ms(ModFile *m, unsigned long ms)
{
    unsigned long total, frames;
    int pos;

    if (m == NULL || m->replay == NULL || m->rate <= 0) {
        return;
    }
    total = mod_ms_total(m);
    if (ms > total) {
        ms = total;
    }
    frames = (ms / 1000ul) * (unsigned long)m->rate;
    frames += (ms % 1000ul) * (unsigned long)m->rate / 1000ul;
    if (frames > (unsigned long)m->duration) {
        frames = (unsigned long)m->duration;
    }
    pos = replay_seek(m->replay, (int)frames);
    if (pos < 0) {
        pos = 0;
    }
    if (pos > m->duration) {
        pos = m->duration;
    }
    m->pos = pos;
    m->mix_used = 0;
    m->mix_frames = 0;
}

void
mod_rewind(ModFile *m)
{
    mod_seek_ms(m, 0);
}

static int
mod_codec_open(FILE *fp, void **song)
{
    ModFile *m;
    int rc;

    if (song == NULL) {
        return 1;
    }
    *song = NULL;
    m = NULL;
    rc = mod_open(fp, &m);
    if (rc != 0) {
        return rc;
    }
    *song = m;
    return 0;
}

static void
mod_codec_close(void *song)
{
    mod_close((ModFile *)song);
}

static void
mod_codec_rewind(void *song)
{
    mod_rewind((ModFile *)song);
}

static unsigned long
mod_codec_ms(const void *song)
{
    return mod_ms((const ModFile *)song);
}

static unsigned long
mod_codec_ms_total(const void *song)
{
    return mod_ms_total((const ModFile *)song);
}

static void
mod_codec_seek(void *song, unsigned long ms)
{
    mod_seek_ms((ModFile *)song, ms);
}

static int
mod_codec_rate(const void *song)
{
    return mod_rate((const ModFile *)song);
}

static int
mod_codec_channels(const void *song)
{
    return mod_channels((const ModFile *)song);
}

static int
mod_codec_bits(const void *song)
{
    return song != NULL ? 16 : 0;
}

static int
mod_codec_read(void *song, void *dst, int max_frames)
{
    return mod_read((ModFile *)song, (short *)dst, max_frames);
}

static const char *
mod_codec_title(const void *song)
{
    return mod_title((const ModFile *)song);
}

const SndCodec mod_api = {.open = mod_codec_open,
                          .fail_text = mod_fail_text,
                          .close = mod_codec_close,
                          .rewind = mod_codec_rewind,
                          .ms = mod_codec_ms,
                          .ms_total = mod_codec_ms_total,
                          .seek_ms = mod_codec_seek,
                          .rate = mod_codec_rate,
                          .channels = mod_codec_channels,
                          .bits = mod_codec_bits,
                          .read = mod_codec_read,
                          .title = mod_codec_title};
