#include <stdlib.h>
#include <string.h>
#include "platform/plat.h"
#include "host/app_module.h"
#include "apps/sound/clip.h"
#include "apps/sound/snddxe.h"

typedef struct MidiClip {
    SndClip base;
    const SndCodec *codec;
    void *song;
} MidiClip;

static void
opl_write(void *ud, unsigned reg, unsigned char val)
{
    (void)ud;
    plat_opl_write(reg, val);
}

static void
midi_clip_close(SndClip *clip)
{
    MidiClip *m;

    m = (MidiClip *)clip;
    m->codec->close(m->song);
    snd_module_release(SND_MODULE_MIDI);
    free(m);
}

static void
midi_clip_rewind(SndClip *clip)
{
    MidiClip *m;

    m = (MidiClip *)clip;
    m->codec->rewind(m->song);
}

static unsigned long
midi_clip_ms(const SndClip *clip)
{
    const MidiClip *m;

    m = (const MidiClip *)clip;
    return m->codec->ms(m->song);
}

static unsigned long
midi_clip_ms_total(const SndClip *clip)
{
    const MidiClip *m;

    m = (const MidiClip *)clip;
    return m->codec->ms_total(m->song);
}

static void
midi_clip_seek(SndClip *clip, unsigned long ms)
{
    MidiClip *m;

    m = (MidiClip *)clip;
    m->codec->seek_ms(m->song, ms);
}

static void
midi_clip_silence(SndClip *clip)
{
    MidiClip *m;

    m = (MidiClip *)clip;
    if (clip->direct_opl && !app_module_owns_opl(clip)) return;
    if (m->song != NULL) {
        m->codec->notes_off(m->song, opl_write, NULL);
    }
    plat_opl_notes_off();
}

static int
midi_clip_read(SndClip *clip, void *dst, int max_frames, int *last)
{
    MidiClip *m;
    int alive;

    m = (MidiClip *)clip;
    if (m->song == NULL || max_frames < 1
        || (clip->direct_opl && !app_module_owns_opl(clip))) {
        *last = 1;
        return 0;
    }
    alive = m->codec->render(m->song, clip->rate, max_frames, opl_write, NULL);
    if (clip->direct_opl) {
        *last = !alive;
        return max_frames;
    }
    if (dst == NULL || !plat_opl_render((short *)dst, max_frames)) {
        *last = 1;
        return 0;
    }
    *last = !alive;
    return max_frames;
}

static const SndClipOps g_ops = {midi_clip_close,    midi_clip_rewind, midi_clip_ms,
                                 midi_clip_ms_total, midi_clip_seek,   midi_clip_read,
                                 midi_clip_silence};

static int
match_midi(const char *logical)
{
    const char *dot;

    if (logical == NULL) {
        return 0;
    }
    dot = strrchr(logical, '.');
    if (dot == NULL) {
        return 0;
    }
    return plat_pathcasecmp(dot, ".MID") == 0 || plat_pathcasecmp(dot, ".MIDI") == 0;
}

static int
open_midi(FILE *fp, SndClip **out, const char **why)
{
    const SndCodec *codec;
    MidiClip *c;
    void *song;
    int rc;

    rc = snd_module_acquire(SND_MODULE_MIDI, &codec, why);
    if (rc != 0) {
        return rc;
    }
    if (codec == NULL || codec->open == NULL || codec->close == NULL
        || codec->rewind == NULL || codec->ms == NULL || codec->ms_total == NULL
        || codec->seek_ms == NULL || codec->render == NULL || codec->notes_off == NULL
        || codec->rate == NULL || codec->channels == NULL || codec->bits == NULL) {
        if (why != NULL) {
            *why = "The sound module could not be loaded.";
        }
        snd_module_release(SND_MODULE_MIDI);
        return 3;
    }
    song = NULL;
    rc = codec->open(fp, &song);
    if (rc == 2) {
        snd_module_release(SND_MODULE_MIDI);
        return 2;
    }
    if (rc != 0 || song == NULL) {
        if (why != NULL) {
            *why = snd_keep_why(codec->fail_text != NULL ? codec->fail_text() : NULL);
        }
        snd_module_release(SND_MODULE_MIDI);
        return 1;
    }
    c = (MidiClip *)malloc(sizeof(*c));
    if (c == NULL) {
        codec->close(song);
        snd_module_release(SND_MODULE_MIDI);
        return 2;
    }
    memset(c, 0, sizeof(*c));
    c->codec = codec;
    c->song = song;
    c->base.ops = &g_ops;
    c->base.rate = codec->rate(song);
    c->base.channels = codec->channels(song);
    c->base.bits = codec->bits(song);
    c->base.midi = 1;
    c->base.direct_opl = !plat_opl_renders_pcm();
    *out = &c->base;
    return 0;
}

const SndFormat g_fmt_midi = {"MIDI", match_midi, open_midi};
