#ifndef FINDER_VIDEO_DECODER_H
#define FINDER_VIDEO_DECODER_H
#include <stdint.h>
#define VIDEO_ABI 7
#define VIDEO_MAX_WIDTH 800
#define VIDEO_MAX_HEIGHT 600
#define VIDEO_AUDIO_WAIT -2
#define VIDEO_TOO_LARGE -2
typedef struct Video Video;
typedef struct {
    int width, height, fps_num, fps_den, has_audio, pal8;
    uint32_t duration, interval;
    char codec[24];
    int rate, channels;
    int32_t audio_origin;
    char audio_codec[24];
} VideoInfo;
typedef struct {
    int w, h;
    uint32_t palette[256];
    unsigned char pixels[];
} VideoFrame;

/* One native-size frame, large enough for either RGBA or palette indices.
 * open has already checked the 800 by 600 source limit. */
static inline unsigned long
video_frame_bytes(const VideoInfo *info)
{
    return sizeof(VideoFrame) + 4ul * info->width * info->height;
}

typedef struct {
    int version;
    /* Optional info receives stream metadata on success and the source
     * dimensions on VIDEO_TOO_LARGE. No decoder is returned on failure. */
    int (*open)(const char *, Video **, VideoInfo *info,
                void (*log)(const char *, ...));
    void (*close)(Video *);
    void (*get_info)(Video *, VideoInfo *);
    /* Decode into the codec's frame. Render or discard it before advancing. */
    int (*decode_frame)(Video *, uint32_t *);
    int (*render)(Video *, VideoFrame *);
    int (*seek)(Video *, uint32_t);
    /* Signed 16-bit interleaved frames. Zero at EOF, VIDEO_AUDIO_WAIT
     * for bounded read-ahead, negative on failure. NULL disables the track. */
    int (*audio_read)(Video *, void *, int);
} VideoApi;
extern const VideoApi video_api;
const VideoApi *video_acquire_api(int version);
void video_release(void);
void video_memory(unsigned long *player, unsigned long *decoder, unsigned long *shared);
void video_publish(const char *path, const VideoInfo *info);
int video_current_info(const char *path, VideoInfo *info);
#endif
