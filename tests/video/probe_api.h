#ifndef VIDEO_PROBE_API_H
#define VIDEO_PROBE_API_H
#include <stdint.h>

/* Test-only interface, not the planned public RGB24/PAL8 video API. */
typedef struct VideoProbeResult {
    int frames, width, height, audio, monotonic;
    char pixel_format[16];
    uint32_t first_hash, last_hash, hash;
    double first_pts, last_pts;
} VideoProbeResult;

typedef struct VideoProbeApi {
    uint32_t size, version;
    int (*decode)(const char *path, VideoProbeResult *result);
} VideoProbeApi;

extern const VideoProbeApi video_probe_api;
#endif
