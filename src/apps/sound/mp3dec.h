#ifndef FINDER_MP3DEC_H
#define FINDER_MP3DEC_H

#include "apps/sound/mp3tags.h"

typedef struct Mp3File Mp3File;

/* 0 and *out set. 1 when the file has no Layer III frame in
 * 8000..45454 Hz. 2 when memory runs out. Does not fclose.
 * After 1, mp3_fail_text is one sentence saying why. */
int   mp3_open(FILE *fp, Mp3File **out);
const char *mp3_fail_text(void);
int   mp3_rate(const Mp3File *m);
int   mp3_channels(const Mp3File *m);
const Mp3Tags *mp3_tags(const Mp3File *m);
/* Interleaved signed 16-bit frames. Returns frames written, 0 at EOF. */
int   mp3_read(Mp3File *m, short *dst, int max_frames);
void  mp3_rewind(Mp3File *m);
/* Position and length in milliseconds. Use the Xing/Info frame count
 * and optional seek table, or estimate from the bitrate and audio size.
 * Seeking lands on a byte and lets the next read resync. */
unsigned long mp3_ms(const Mp3File *m);
unsigned long mp3_ms_total(const Mp3File *m);
void  mp3_seek_ms(Mp3File *m, unsigned long ms);
void  mp3_close(Mp3File *m);

#endif
