#include <string.h>
#include "platform/plat.h"
#include "apps/sound/clip.h"
#include "apps/sound/snddxe.h"

static int
match_mod(const char *logical)
{
    const char *dot;

    if (logical == NULL) {
        return 0;
    }
    dot = strrchr(logical, '.');
    if (dot == NULL) {
        return 0;
    }
    return plat_pathcasecmp(dot, ".MOD") == 0 || plat_pathcasecmp(dot, ".S3M") == 0
           || plat_pathcasecmp(dot, ".XM") == 0;
}

static int
open_mod(FILE *fp, SndClip **out, const char **why)
{
    return snd_pcm_open(SND_MODULE_MOD, fp, out, why);
}

const SndFormat g_fmt_mod = {"Module", match_mod, open_mod};
