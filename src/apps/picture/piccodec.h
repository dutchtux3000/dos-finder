#ifndef PICCODEC_H
#define PICCODEC_H

#include "apps/picture/picload.h"

#define PIC_MAX_EDGE 16000

typedef int (*PicJpegRow)(void *user, int y, int width, int height,
                          const unsigned char *rgba);

/* Each DXE exports one table. Only STB supplies the JPEG row API.
 * A NULL mono output requests RGBA even for monochrome TIFF. */
typedef struct {
    int (*decode)(const unsigned char *data, long n, int fmt, int *w, int *h,
                  unsigned char **rgba, unsigned char **mono);
    int (*jpeg_decode)(const unsigned char *data, long n, int *w, int *h,
                       unsigned long *planes, void **session);
    int (*jpeg_emit)(void *session, PicJpegRow row, void *user);
    void (*jpeg_close)(void *session);
} PicCodec;

extern const PicCodec pic_codec_stb;
extern const PicCodec pic_codec_tiff;
extern const PicCodec pic_codec_pcx;
extern const PicCodec pic_codec_pcd;

/* 0 on success, -1 with pic_fail_text, or -2 for memory. Keep the
 * reference while calling the table and until JPEG sessions close. */
int pic_codec_acquire(int fmt, const PicCodec **codec);
void pic_codec_release(int fmt);

/* JPEG without a full RGBA raster. pic_jpeg_decode leaves YCbCr planes
 * in *session and releases the progressive coefficient image. *planes
 * is that YCbCr byte count and may be NULL. pic_jpeg_emit calls row
 * once per scanline with width*4 opaque RGBA, then releases the planes.
 * Close the session after emit, and also when emit is not called.
 * Same 0, -1, and -2 results as pic_decode. */
int pic_jpeg_decode(const unsigned char *data, long n, int *w, int *h,
                    unsigned long *planes, void **session);
int pic_jpeg_emit(void *session, PicJpegRow row, void *user);
void pic_jpeg_close(void *session);

int pic_decode_jpeg(const unsigned char *data, long n, int *w, int *h,
                    unsigned char **rgba);

#endif
