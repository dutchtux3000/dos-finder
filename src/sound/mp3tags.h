#ifndef FINDER_MP3TAGS_H
#define FINDER_MP3TAGS_H

#include <stdio.h>

#define MP3_TAG_TEXT_N 64
#define MP3_XING_TOC_N 100

typedef struct Mp3Tags {
    char title[MP3_TAG_TEXT_N];
    char artist[MP3_TAG_TEXT_N];
    char album[MP3_TAG_TEXT_N];
} Mp3Tags;

/* Read optional tags and return the byte offset of the audio. */
long mp3_read_tags(FILE *fp, long *end, Mp3Tags *tags);

/* Read the sample count from the first MPEG frame's Xing/Info tag.
 * If supplied, toc receives the optional seek table (all zero if absent). */
unsigned long long mp3_xing_samples(const unsigned char *frame, int len,
                                    unsigned char *toc);

#endif
