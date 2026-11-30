#ifndef FINDER_VOLUME_H
#define FINDER_VOLUME_H

int snd_volume_clamp(int level);
unsigned char snd_volume_byte(int level);
void snd_volume_scale(void *pcm, int bytes, int bits, int master, int level);

#endif
