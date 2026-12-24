#ifndef FINDER_VIDEO_STATS_H
#define FINDER_VIDEO_STATS_H

#include "apps/video/decoder.h"

typedef struct {
    uint32_t decoded, presented, dropped, decode_ms, draw_ms;
    uint32_t fps100, late_audio;
    unsigned long player, decoder, shared;
} VideoStats;

void stats_reset(const VideoInfo *info);
void stats_sample(uint32_t now, int restart);
void stats_decoded(uint32_t elapsed, int late);
void stats_presented(uint32_t elapsed);
void stats_audio_late(void);
void stats_seek(void);
void stats_open(int player);
int stats_slot(void);
void stats_detach(void);

#endif
