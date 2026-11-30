#ifndef FINDER_SNDINFO_H
#define FINDER_SNDINFO_H

#include "apps/sound/sndmeta.h"

/* Fill *info from a logical path, including an entry inside a zip.
 * A zip entry is copied out and that copy is removed before return.
 * Does not decode samples, synthesize MIDI, or open the sound window. */
void sound_get_info(const char *logical, SndInfo *info);

#endif
