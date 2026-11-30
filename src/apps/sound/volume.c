/* Pure mixer arithmetic, shared with the headless audio checks. */
#include "apps/sound/volume.h"

int
snd_volume_clamp(int level)
{
    return level < 0 ? 0 : (level > 31 ? 31 : level);
}

unsigned char
snd_volume_byte(int level)
{
    return (unsigned char)(snd_volume_clamp(level) << 3);
}

void
snd_volume_scale(void *pcm, int bytes, int bits, int master, int level)
{
    unsigned char *u;
    short *s;
    int i, gain;

    gain = snd_volume_clamp(master) * snd_volume_clamp(level);
    if (pcm == 0 || bytes <= 0 || gain == 961) {
        return;
    }
    if (bits == 8) {
        u = (unsigned char *)pcm;
        for (i = 0; i < bytes; i++) {
            u[i] = (unsigned char)(((int)u[i] - 128) * gain / 961 + 128);
        }
    } else if (bits == 16) {
        s = (short *)pcm;
        for (i = 0; i < bytes / 2; i++) {
            s[i] = (short)((int)s[i] * gain / 961);
        }
    }
}
