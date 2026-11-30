#ifndef FINDER_SNDMETA_H
#define FINDER_SNDMETA_H

#include "apps/sound/mp3tags.h"

#define SND_INFO_NONE 0
#define SND_INFO_WAV  1
#define SND_INFO_MP3  2
#define SND_INFO_MOD  3
#define SND_INFO_S3M  4
#define SND_INFO_XM   5
#define SND_INFO_MIDI 6

/* Header facts for Get Info. Samples are not decoded, a module is
 * not replayed, and a MIDI file is not synthesized. A module has a
 * title instead of a length. MIDI length is the last event, using
 * the player's tempo rules. format and extra are empty when that
 * row is unknown. title_row selects the second label: Length, or
 * Title for MOD, S3M, and XM. rate is Hz, or MIDI ticks per quarter
 * note (0 when the division is SMPTE or missing). units is the
 * sample count, the instrument count, or the MIDI track count. */
typedef struct SndInfo {
    int known;
    int fmt;
    int title_row;
    int has_length;
    int rate;
    int channels;
    int bits;
    int bitrate_kbps;
    int units;
    unsigned long duration_ms;
    char format[80];
    char extra[32];
    Mp3Tags mp3_tags;
} SndInfo;

/* Extension of the last path component. SND_INFO_NONE for anything
 * that is not WAV, MP3, MIDI, MOD, S3M, or XM. */
int snd_fmt_from_name(const char *name);

/* Zero *info and set fmt and title_row from fmt. */
void snd_info_reset(SndInfo *info, int fmt);

/* Read source metadata only. Unknown fields stay empty or zero.
 * Reads a seekable binary stream. The stream position is not kept.
 * A header can describe a file the player will not open. */
void snd_read_info(FILE *fp, int fmt, SndInfo *info);

#endif
