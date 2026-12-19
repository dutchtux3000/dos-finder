#ifndef FINDER_FS_TEXT_PROBE_H
#define FINDER_FS_TEXT_PROBE_H

#include <string.h>
#include "shell/types.h"

/* OLE compound files are binary Word documents. A NUL in the first 512
 * bytes is the other non-text signal. Plain-text .DOC files pass both. */
static inline int
fs_sample_is_text(const void *sample, unsigned n)
{
    static const unsigned char ole[] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
    const unsigned char *text = sample;
    unsigned i;

    if (n >= (unsigned)sizeof(ole) && memcmp(text, ole, sizeof(ole)) == 0) {
        return FINDER_FALSE;
    }
    if (n > 512u) {
        n = 512u;
    }
    for (i = 0; i < n; i++) {
        if (text[i] == '\0') {
            return FINDER_FALSE;
        }
    }
    return FINDER_TRUE;
}

#endif
