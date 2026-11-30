#ifndef FINDER_WAV_H
#define FINDER_WAV_H

#include <stdio.h>

typedef struct WavFile {
    FILE *fp;
    int rate;
    int channels;
    int bits;
    long data_off;
    unsigned long data_bytes;
    unsigned long pos;
} WavFile;

/* 0 on success. Does not fclose. Rejects anything that is not PCM
 * format 1, 8-bit unsigned or 16-bit little-endian, mono or stereo,
 * 8000 through 45454 Hz. After a failure, wav_fail_text is one
 * sentence saying why. */
int  wav_open(FILE *fp, WavFile *w);
const char *wav_fail_text(void);
int  wav_read(WavFile *w, void *dst, int max_bytes);
void wav_rewind(WavFile *w);
/* Position and length in milliseconds. Seeking aligns to a frame. */
unsigned long wav_ms(const WavFile *w);
unsigned long wav_ms_total(const WavFile *w);
void wav_seek_ms(WavFile *w, unsigned long ms);

#endif
