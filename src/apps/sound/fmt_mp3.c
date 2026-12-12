#include <string.h>
#include "platform/plat.h"
#include "apps/sound/clip.h"
#include "apps/sound/snddxe.h"

static int
match_mp3(const char *logical)
{
    const char *dot;

    if (logical == NULL) {
        return 0;
    }
    dot = strrchr(logical, '.');
    if (dot == NULL) {
        return 0;
    }
    return plat_pathcasecmp(dot, ".MP3") == 0;
}

static int
open_mp3(FILE *fp, SndClip **out, const char **why)
{
    return snd_pcm_open(SND_MODULE_MP3, fp, out, why);
}

const SndFormat g_fmt_mp3 = {"MP3", match_mp3, open_mp3};
