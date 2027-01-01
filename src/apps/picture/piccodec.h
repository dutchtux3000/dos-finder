#ifndef PICCODEC_H
#define PICCODEC_H

#include <stdio.h>
#include "apps/picture/picload.h"

#define PIC_MAX_EDGE 16000

#define PIC_JPEG_REUSABLE 1
#define PIC_JPEG_RETRY_STREAM (-3)

typedef int (*PicJpegRow)(void *user, int y, int width, int height,
                          const unsigned char *rgba);

/* Each DXE exports one table. Only JPEG supplies the JPEG row API.
 * A NULL mono output requests RGBA even for monochrome TIFF. */
typedef struct {
    int (*decode)(const unsigned char *data, long n, int fmt, int *w, int *h,
                  unsigned char **rgba, unsigned char **mono);
    /* Borrow fp or data through the first emit. Return original dimensions.
     * A PIC_JPEG_REUSABLE result from emit permits another pass at a
     * strictly larger scale/8 without the source. Otherwise 0 is final
     * success, negative is failure. Close in all cases. */
    int (*jpeg_decode)(FILE *fp, const unsigned char *data, long n, int *w, int *h,
                       void **session);
    /* If optional baseline buffering fails, PIC_JPEG_RETRY_STREAM asks
     * the caller to discard partial rows and reopen without buffering. */
    int (*jpeg_emit)(void *session, int scale, int cache_baseline, PicJpegRow row,
                     void *user);
    void (*jpeg_close)(void *session);
    /* After a reusable pass, read a rectangle at any scale.
     * Row coordinates are relative to the rectangle. Close on error. */
    int (*jpeg_region)(void *session, int scale, int x, int y, int w, int h,
                       PicJpegRow row, void *user);
} PicCodec;

extern const PicCodec pic_codec_stb;
extern const PicCodec pic_codec_jpeg;
extern const PicCodec pic_codec_tiff;
extern const PicCodec pic_codec_pcx;
extern const PicCodec pic_codec_pcd;

/* 0 on success, -1 with pic_fail_text, or -2 for memory. Keep the
 * reference while calling the table and until JPEG sessions close. */
int pic_codec_acquire(int fmt, const PicCodec **codec);
void pic_codec_release(int fmt);

#endif
