#ifndef FINDER_SNDDXE_H
#define FINDER_SNDDXE_H

#include <stdio.h>

/* One table for every decoder. Each DOS module exports one of these.
 * Linux uses the linked table. DOS resolves it from MODULES\SND the
 * first time that format opens.
 *
 * open returns 0 and sets *song, 1 when the bytes are not this
 * format, or 2 when memory runs out. It does not fclose.
 * PCM supplies read. MIDI supplies render and notes_off.
 * title, artist, and album are optional. */

typedef void (*SndOplWrite)(void *ud, unsigned reg, unsigned char val);

typedef struct SndCodec {
    int (*open)(FILE *fp, void **song);
    const char *(*fail_text)(void);
    void (*close)(void *song);
    void (*rewind)(void *song);
    unsigned long (*ms)(const void *song);
    unsigned long (*ms_total)(const void *song);
    void (*seek_ms)(void *song, unsigned long ms);
    int (*rate)(const void *song);
    int (*channels)(const void *song);
    int (*bits)(const void *song);
    int (*read)(void *song, void *dst, int max_frames);
    int (*render)(void *song, int rate, int frames, SndOplWrite write, void *ud);
    void (*notes_off)(void *song, SndOplWrite write, void *ud);
    const char *(*title)(const void *song);
    const char *(*artist)(const void *song);
    const char *(*album)(const void *song);
} SndCodec;

/* One exported table per module. A new decoder adds its table in
 * the decoder source, an id here, and a row in snddxe.c. */
extern const SndCodec wav_api;
extern const SndCodec mp3_api;
extern const SndCodec mod_api;
extern const SndCodec midi_api;

enum {
    SND_MODULE_WAV,
    SND_MODULE_MP3,
    SND_MODULE_MOD,
    SND_MODULE_MIDI,
    SND_MODULE_COUNT
};

/* Copy a decoder sentence into the program. On DOS the text is
 * inside the module, and the alert reads it after that module
 * unloads. */
const char *snd_keep_why(const char *text);

/* 0 and *codec set. 2 when memory runs out. 3 when the module is
 * missing, unreadable, or not loadable; *why is one sentence.
 * Each successful use pairs with one release of the same id. The
 * module unloads when the last use is released. */
int snd_module_acquire(int id, const SndCodec **codec, const char **why);
void snd_module_release(int id);

#endif
