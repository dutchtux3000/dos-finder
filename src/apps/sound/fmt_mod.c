#include <stdlib.h>
#include <string.h>
#include "platform/plat.h"
#include "apps/sound/clip.h"
#include "apps/sound/moddec.h"

typedef struct ModClip {
    SndClip base;
    ModFile *song;
} ModClip;

static void
mod_clip_close(SndClip *clip)
{
    ModClip *m;

    m = (ModClip *)clip;
    mod_close(m->song);
    free(m);
}

static void
mod_clip_rewind(SndClip *clip)
{
    ModClip *m;

    m = (ModClip *)clip;
    mod_rewind(m->song);
}

static unsigned long
mod_clip_ms(const SndClip *clip)
{
    const ModClip *m;

    m = (const ModClip *)clip;
    return mod_ms(m->song);
}

static unsigned long
mod_clip_ms_total(const SndClip *clip)
{
    const ModClip *m;

    m = (const ModClip *)clip;
    return mod_ms_total(m->song);
}

static void
mod_clip_seek(SndClip *clip, unsigned long ms)
{
    ModClip *m;

    m = (ModClip *)clip;
    mod_seek_ms(m->song, ms);
}

static int
mod_clip_read(SndClip *clip, void *dst, int max_frames, int *last)
{
    ModClip *m;
    short *p;
    int got, n;

    m = (ModClip *)clip;
    if (dst == NULL || max_frames < 1 || m->song == NULL) {
        *last = 1;
        return 0;
    }
    p = (short *)dst;
    got = 0;
    while (got < max_frames) {
        n = mod_read(m->song, p + got * clip->channels, max_frames - got);
        if (n <= 0) {
            break;
        }
        got += n;
    }
    *last = got < max_frames;
    return got;
}

static const SndClipOps g_ops = {
    mod_clip_close,
    mod_clip_rewind,
    mod_clip_ms,
    mod_clip_ms_total,
    mod_clip_seek,
    mod_clip_read,
    NULL
};

static int
match_mod(const char *logical)
{
    const char *dot;

    if (logical == NULL) {
        return 0;
    }
    dot = strrchr(logical, '.');
    if (dot == NULL) {
        return 0;
    }
    return plat_pathcasecmp(dot, ".MOD") == 0
        || plat_pathcasecmp(dot, ".S3M") == 0
        || plat_pathcasecmp(dot, ".XM") == 0;
}

static int
open_mod(FILE *fp, SndClip **out, const char **why)
{
    ModClip *c;
    ModFile *song;
    int rc;

    rc = mod_open(fp, &song);
    if (rc == 2) {
        return 2;
    }
    if (rc != 0 || song == NULL) {
        if (why != NULL) {
            *why = mod_fail_text();
        }
        return 1;
    }
    c = (ModClip *)malloc(sizeof(*c));
    if (c == NULL) {
        mod_close(song);
        return 2;
    }
    memset(c, 0, sizeof(*c));
    c->song = song;
    c->base.ops = &g_ops;
    c->base.rate = mod_rate(song);
    c->base.channels = mod_channels(song);
    c->base.bits = 16;
    c->base.title = mod_title(song);
    *out = &c->base;
    return 0;
}

const SndFormat g_fmt_mod = {
    "Module",
    match_mod,
    open_mod
};
