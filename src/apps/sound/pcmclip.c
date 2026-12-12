#include <stdlib.h>
#include <string.h>
#include "apps/sound/clip.h"
#include "apps/sound/snddxe.h"

/* Shared clip for decoders that fill interleaved PCM. */

typedef struct PcmClip {
    SndClip base;
    const SndCodec *codec;
    void *song;
    int module;
} PcmClip;

static void
pcm_close(SndClip *clip)
{
    PcmClip *c;

    c = (PcmClip *)clip;
    if (c->codec != NULL && c->codec->close != NULL) {
        c->codec->close(c->song);
    }
    snd_module_release(c->module);
    free(c);
}

static void
pcm_rewind(SndClip *clip)
{
    PcmClip *c;

    c = (PcmClip *)clip;
    c->codec->rewind(c->song);
}

static unsigned long
pcm_ms(const SndClip *clip)
{
    const PcmClip *c;

    c = (const PcmClip *)clip;
    return c->codec->ms(c->song);
}

static unsigned long
pcm_ms_total(const SndClip *clip)
{
    const PcmClip *c;

    c = (const PcmClip *)clip;
    return c->codec->ms_total(c->song);
}

static void
pcm_seek(SndClip *clip, unsigned long ms)
{
    PcmClip *c;

    c = (PcmClip *)clip;
    c->codec->seek_ms(c->song, ms);
}

static int
pcm_read(SndClip *clip, void *dst, int max_frames, int *last)
{
    PcmClip *c;
    unsigned char *p;
    int frame, got, n;

    c = (PcmClip *)clip;
    frame = clip->channels * (clip->bits / 8);
    if (dst == NULL || max_frames < 1 || frame < 1 || c->song == NULL) {
        *last = 1;
        return 0;
    }
    p = (unsigned char *)dst;
    got = 0;
    while (got < max_frames) {
        n = c->codec->read(c->song, p + (got * frame), max_frames - got);
        if (n <= 0) {
            break;
        }
        got += n;
    }
    *last = got < max_frames;
    return got;
}

static const SndClipOps g_ops = {pcm_close, pcm_rewind, pcm_ms, pcm_ms_total,
                                 pcm_seek,  pcm_read,   NULL};

int
snd_pcm_open(int id, FILE *fp, SndClip **out, const char **why)
{
    const SndCodec *codec;
    PcmClip *c;
    void *song;
    int rc;

    rc = snd_module_acquire(id, &codec, why);
    if (rc != 0) {
        return rc;
    }
    if (codec == NULL || codec->open == NULL || codec->read == NULL
        || codec->close == NULL || codec->rewind == NULL || codec->ms == NULL
        || codec->ms_total == NULL || codec->seek_ms == NULL || codec->rate == NULL
        || codec->channels == NULL || codec->bits == NULL) {
        if (why != NULL) {
            *why = "The sound module could not be loaded.";
        }
        snd_module_release(id);
        return 3;
    }
    song = NULL;
    rc = codec->open(fp, &song);
    if (rc == 2) {
        snd_module_release(id);
        return 2;
    }
    if (rc != 0 || song == NULL) {
        if (why != NULL) {
            *why = snd_keep_why(codec->fail_text != NULL ? codec->fail_text() : NULL);
        }
        snd_module_release(id);
        return 1;
    }
    c = (PcmClip *)malloc(sizeof(*c));
    if (c == NULL) {
        codec->close(song);
        snd_module_release(id);
        return 2;
    }
    memset(c, 0, sizeof(*c));
    c->codec = codec;
    c->song = song;
    c->module = id;
    c->base.ops = &g_ops;
    c->base.rate = codec->rate(song);
    c->base.channels = codec->channels(song);
    c->base.bits = codec->bits(song);
    if (codec->title != NULL) {
        c->base.title = codec->title(song);
    }
    if (codec->artist != NULL) {
        c->base.artist = codec->artist(song);
    }
    if (codec->album != NULL) {
        c->base.album = codec->album(song);
    }
    *out = &c->base;
    return 0;
}
