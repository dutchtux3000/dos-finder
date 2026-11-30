#include <stdlib.h>
#include <string.h>
#include "platform/plat.h"
#include "apps/sound/clip.h"
#include "apps/sound/wav.h"

typedef struct WavClip {
    SndClip base;
    WavFile wav;
} WavClip;

static void
wav_clip_close(SndClip *clip)
{
    free(clip);
}

static void
wav_clip_rewind(SndClip *clip)
{
    WavClip *w;

    w = (WavClip *)clip;
    wav_rewind(&w->wav);
}

static unsigned long
wav_clip_ms(const SndClip *clip)
{
    const WavClip *w;

    w = (const WavClip *)clip;
    return wav_ms(&w->wav);
}

static unsigned long
wav_clip_ms_total(const SndClip *clip)
{
    const WavClip *w;

    w = (const WavClip *)clip;
    return wav_ms_total(&w->wav);
}

static void
wav_clip_seek(SndClip *clip, unsigned long ms)
{
    WavClip *w;

    w = (WavClip *)clip;
    wav_seek_ms(&w->wav, ms);
}

static int
wav_clip_read(SndClip *clip, void *dst, int max_frames, int *last)
{
    WavClip *w;
    int frame, n;

    w = (WavClip *)clip;
    frame = clip->channels * (clip->bits / 8);
    if (dst == NULL || max_frames < 1 || frame < 1) {
        *last = 1;
        return 0;
    }
    n = wav_read(&w->wav, dst, max_frames * frame);
    if (n <= 0) {
        *last = 1;
        return 0;
    }
    n -= n % frame;
    if (n <= 0) {
        *last = 1;
        return 0;
    }
    *last = n < max_frames * frame;
    return n / frame;
}

static const SndClipOps g_ops = {
    wav_clip_close,
    wav_clip_rewind,
    wav_clip_ms,
    wav_clip_ms_total,
    wav_clip_seek,
    wav_clip_read,
    NULL
};

static int
match_wav(const char *logical)
{
    const char *dot;

    if (logical == NULL) {
        return 0;
    }
    dot = strrchr(logical, '.');
    if (dot == NULL) {
        return 0;
    }
    return plat_pathcasecmp(dot, ".WAV") == 0;
}

static int
open_wav(FILE *fp, SndClip **out, const char **why)
{
    WavClip *c;

    c = (WavClip *)malloc(sizeof(*c));
    if (c == NULL) {
        return 2;
    }
    memset(c, 0, sizeof(*c));
    if (wav_open(fp, &c->wav) != 0) {
        if (why != NULL) {
            *why = wav_fail_text();
        }
        free(c);
        return 1;
    }
    c->base.ops = &g_ops;
    c->base.rate = c->wav.rate;
    c->base.channels = c->wav.channels;
    c->base.bits = c->wav.bits;
    c->wav.fp = fp;
    *out = &c->base;
    return 0;
}

const SndFormat g_fmt_wav = {
    "WAV",
    match_wav,
    open_wav
};
