#ifndef FINDER_SOUND_CLIP_H
#define FINDER_SOUND_CLIP_H

#include <stdio.h>

/* One open sound. The window and the device code talk to this
 * and do not name a format. A new PCM format implements SndFormat,
 * calls snd_pcm_open with its module id, and is added to the table
 * in formats.c. A format that writes its own synth keeps its own
 * clip. Its decoder exports one SndCodec and has a module row in
 * snddxe.c. */

typedef struct SndClip SndClip;

typedef struct SndClipOps {
    void (*close)(SndClip *clip);
    void (*rewind)(SndClip *clip);
    unsigned long (*ms)(const SndClip *clip);
    unsigned long (*ms_total)(const SndClip *clip);
    void (*seek_ms)(SndClip *clip, unsigned long ms);
    /* Fill dst with up to max_frames of interleaved PCM.
     * dst is NULL when direct_opl is set: read advances the
     * synth and writes it itself. Returns the frames produced.
     * *last is 1 on the final block. 0 means nothing was produced. */
    int (*read)(SndClip *clip, void *dst, int max_frames, int *last);
    /* Release notes that are still sounding. NULL when the
     * format has none. */
    void (*silence)(SndClip *clip);
} SndClipOps;

struct SndClip {
    const SndClipOps *ops;
    int rate;
    int channels;
    int bits;
    /* 1 when read() writes a synth and the player does not
     * open the PCM device. */
    int direct_opl;
    int midi; /* Synthesized PCM uses the MIDI mixer path. */
    /* Optional single-line text, owned by the clip and encoded in CP437. */
    const char *title;
    const char *artist;
    const char *album;
};

typedef struct SndFormat {
    const char *name;
    int (*match)(const char *logical);
    /* 0 and *out set. 1 when this file is not the format (*why
     * is one sentence). 2 when memory runs out. 3 when that
     * format's module is missing, unreadable, or could not be
     * loaded (*why is one sentence). Does not fclose. */
    int (*open)(FILE *fp, SndClip **out, const char **why);
} SndFormat;

/* Match the name and open that format. 0, 1, 2, or 3 as above.
 * Does not fclose. */
int snd_clip_open(FILE *fp, const char *logical, SndClip **out, const char **why);

/* Open a PCM decoder module into one clip. id is a SND_MODULE_*
 * value. Results match SndFormat.open. Does not fclose. */
int snd_pcm_open(int id, FILE *fp, SndClip **out, const char **why);

#endif
