#include <stdlib.h>
#include <string.h>
#include "platform/plat.h"
#include "apps/sound/clip.h"
#include "apps/sound/midi.h"

#define MIDI_RATE 44100

typedef struct MidiClip {
    SndClip base;
    MidiSong *song;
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
    midi_close(m->song);
    free(m);
}

static void
midi_clip_rewind(SndClip *clip)
{
    MidiClip *m;

    m = (MidiClip *)clip;
    midi_rewind(m->song);
}

static unsigned long
midi_clip_ms(const SndClip *clip)
{
    const MidiClip *m;

    m = (const MidiClip *)clip;
    return midi_ms(m->song);
}

static unsigned long
midi_clip_ms_total(const SndClip *clip)
{
    const MidiClip *m;

    m = (const MidiClip *)clip;
    return midi_ms_total(m->song);
}

static void
midi_clip_seek(SndClip *clip, unsigned long ms)
{
    MidiClip *m;

    m = (MidiClip *)clip;
    midi_seek_ms(m->song, ms);
}

static void
midi_clip_silence(SndClip *clip)
{
    MidiClip *m;

    m = (MidiClip *)clip;
    if (m->song != NULL) {
        midi_notes_off(m->song, opl_write, NULL);
    }
    plat_opl_notes_off();
}

static int
midi_clip_read(SndClip *clip, void *dst, int max_frames, int *last)
{
    MidiClip *m;
    int alive;

    m = (MidiClip *)clip;
    if (m->song == NULL || max_frames < 1) {
        *last = 1;
        return 0;
    }
    alive = midi_render(m->song, clip->rate, max_frames, opl_write, NULL);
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

static const SndClipOps g_ops = {
    midi_clip_close,
    midi_clip_rewind,
    midi_clip_ms,
    midi_clip_ms_total,
    midi_clip_seek,
    midi_clip_read,
    midi_clip_silence
};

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
    return plat_pathcasecmp(dot, ".MID") == 0
        || plat_pathcasecmp(dot, ".MIDI") == 0;
}

static int
open_midi(FILE *fp, SndClip **out, const char **why)
{
    MidiClip *c;
    MidiSong *song;
    int rc;

    rc = midi_open(fp, &song);
    if (rc == 2) {
        return 2;
    }
    if (rc != 0 || song == NULL) {
        if (why != NULL) {
            *why = midi_fail_text();
        }
        return 1;
    }
    c = (MidiClip *)malloc(sizeof(*c));
    if (c == NULL) {
        midi_close(song);
        return 2;
    }
    memset(c, 0, sizeof(*c));
    c->song = song;
    c->base.ops = &g_ops;
    c->base.rate = MIDI_RATE;
    c->base.channels = 2;
    c->base.bits = 16;
    c->base.midi = 1;
    c->base.direct_opl = !plat_opl_renders_pcm();
    *out = &c->base;
    return 0;
}

const SndFormat g_fmt_midi = {
    "MIDI",
    match_midi,
    open_midi
};
