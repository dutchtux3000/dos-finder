#include <string.h>
#include "platform/plat.h"
#include "apps/sound/clip.h"
#include "apps/sound/snddxe.h"

static int
match_wav(const char *logical)
{
    const char *dot;

    if (logical == NULL) {
        return 0;
    }
    dot = strrchr(logical, '.');
    if (dot == NULL) {
        return 0;
    }
    return plat_pathcasecmp(dot, ".WAV") == 0;
}

static int
open_wav(FILE *fp, SndClip **out, const char **why)
{
    return snd_pcm_open(SND_MODULE_WAV, fp, out, why);
}

const SndFormat g_fmt_wav = {"WAV", match_wav, open_wav};
