#ifndef FINDER_MODDEC_H
#define FINDER_MODDEC_H

#include <stdio.h>

typedef struct ModFile ModFile;

/* 0 and *out set. 1 when the bytes are not a MOD, S3M, or XM
 * (*why is the library message, one line). 2 when memory runs
 * out, including a file larger than 8 MB. Does not fclose.
 * After 1, mod_fail_text is that message. */
int   mod_open(FILE *fp, ModFile **out);
const char *mod_fail_text(void);
int   mod_rate(const ModFile *m);
int   mod_channels(const ModFile *m);
const char *mod_title(const ModFile *m);
/* Interleaved signed 16-bit stereo frames. Returns frames
 * written, 0 when the song has played once to its length. */
int   mod_read(ModFile *m, short *dst, int max_frames);
void  mod_rewind(ModFile *m);
unsigned long mod_ms(const ModFile *m);
unsigned long mod_ms_total(const ModFile *m);
void  mod_seek_ms(ModFile *m, unsigned long ms);
void  mod_close(ModFile *m);

#endif
