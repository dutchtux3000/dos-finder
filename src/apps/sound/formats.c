#include "apps/sound/clip.h"

/* To play another kind of file, add a SndFormat in its own
 * source file, name it here, and list that file in APP_SRCS.
 * Open it through a module id from snddxe.h. The player does
 * not mention the format. */

extern const SndFormat g_fmt_wav;
extern const SndFormat g_fmt_mp3;
extern const SndFormat g_fmt_mod;
extern const SndFormat g_fmt_midi;

static const SndFormat *const g_formats[] = {&g_fmt_wav, &g_fmt_mp3, &g_fmt_mod,
                                             &g_fmt_midi};

int
snd_clip_open(FILE *fp, const char *logical, SndClip **out, const char **why)
{
    int i, n, rc;

    if (out != NULL) {
        *out = NULL;
    }
    if (why != NULL) {
        *why = NULL;
    }
    if (fp == NULL || out == NULL) {
        if (why != NULL) {
            *why = "The name is not a sound.";
        }
        return 1;
    }
    n = (int)(sizeof(g_formats) / sizeof(g_formats[0]));
    for (i = 0; i < n; i++) {
        if (g_formats[i]->match == NULL || !g_formats[i]->match(logical)) {
            continue;
        }
        if (g_formats[i]->open == NULL) {
            break;
        }
        rc = g_formats[i]->open(fp, out, why);
        if (rc != 0 && why != NULL && *why == NULL) {
            *why = "The sound data could not be read.";
        }
        return rc;
    }
    if (why != NULL) {
        *why = "The name is not a sound.";
    }
    return 1;
}
