#include <stdlib.h>
#include <string.h>
#include "platform/plat.h"
#include "apps/sound/clip.h"
#include "apps/sound/mp3dec.h"

typedef struct Mp3Clip {
    SndClip base;
    Mp3File *song;
} Mp3Clip;

static void
mp3_clip_close(SndClip *clip)
{
    Mp3Clip *m;

    m = (Mp3Clip *)clip;
    mp3_close(m->song);
    free(m);
}

static void
mp3_clip_rewind(SndClip *clip)
{
    Mp3Clip *m;

    m = (Mp3Clip *)clip;
    mp3_rewind(m->song);
}

static unsigned long
mp3_clip_ms(const SndClip *clip)
{
    const Mp3Clip *m;

    m = (const Mp3Clip *)clip;
    return mp3_ms(m->song);
}

static unsigned long
mp3_clip_ms_total(const SndClip *clip)
{
    const Mp3Clip *m;

    m = (const Mp3Clip *)clip;
    return mp3_ms_total(m->song);
}

static void
mp3_clip_seek(SndClip *clip, unsigned long ms)
{
    Mp3Clip *m;

    m = (Mp3Clip *)clip;
    mp3_seek_ms(m->song, ms);
}

static int
mp3_clip_read(SndClip *clip, void *dst, int max_frames, int *last)
{
    Mp3Clip *m;
    short *p;
    int got, n;

    m = (Mp3Clip *)clip;
    if (dst == NULL || max_frames < 1 || m->song == NULL) {
        *last = 1;
        return 0;
    }
    p = (short *)dst;
    got = 0;
    while (got < max_frames) {
        n = mp3_read(m->song, p + got * clip->channels, max_frames - got);
        if (n <= 0) {
            break;
        }
        got += n;
    }
    *last = got < max_frames;
    return got;
}

static const SndClipOps g_ops = {
    mp3_clip_close,
    mp3_clip_rewind,
    mp3_clip_ms,
    mp3_clip_ms_total,
    mp3_clip_seek,
    mp3_clip_read,
    NULL
};

static int
match_mp3(const char *logical)
{
    const char *dot;

    if (logical == NULL) {
        return 0;
    }
    dot = strrchr(logical, '.');
    if (dot == NULL) {
        return 0;
    }
    return plat_pathcasecmp(dot, ".MP3") == 0;
}

static int
open_mp3(FILE *fp, SndClip **out, const char **why)
{
    Mp3Clip *c;
    Mp3File *song;
    const Mp3Tags *tags;
    int rc;

    rc = mp3_open(fp, &song);
    if (rc == 2) {
        return 2;
    }
    if (rc != 0 || song == NULL) {
        if (why != NULL) {
            *why = mp3_fail_text();
        }
        return 1;
    }
    c = (Mp3Clip *)malloc(sizeof(*c));
    if (c == NULL) {
        mp3_close(song);
        return 2;
    }
    memset(c, 0, sizeof(*c));
    c->song = song;
    c->base.ops = &g_ops;
    c->base.rate = mp3_rate(song);
    c->base.channels = mp3_channels(song);
    c->base.bits = 16;
    tags = mp3_tags(song);
    c->base.title = tags->title;
    c->base.artist = tags->artist;
    c->base.album = tags->album;
    *out = &c->base;
    return 0;
}

const SndFormat g_fmt_mp3 = {
    "MP3",
    match_mp3,
    open_mp3
};
