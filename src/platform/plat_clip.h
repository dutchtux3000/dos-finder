#ifndef FINDER_PLAT_CLIP_H
#define FINDER_PLAT_CLIP_H

#define PLAT_CLIP_MAX_CHARS 32000

void plat_clip_init(void);
int plat_clip_put(const char *buf, int len);
int plat_clip_get(char *out, int maxlen);

#endif
