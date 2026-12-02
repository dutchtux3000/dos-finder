#ifndef PICLOAD_H
#define PICLOAD_H

/* Formats pic_decode accepts. Names are matched in picfmt.h.
 * This header stays C89. picload.c and pic_jpeg.c include
 * stb_image.h and are compiled as gnu11. Native codecs are
 * separate files. */
#include "apps/picture/picext.h"

/* 0 on success. -1 when the bytes are not that format. -2 when the
 * picture cannot be stored. *rgba is w*h*4 bytes, straight alpha,
 * from pic_block_alloc. Free it with pic_rgba_free. GIF is the first
 * frame. TGA is true-color, gray, or color-mapped, plain or RLE.
 * PIC is Softimage PIC: 8-bit channels, uncompressed or RLE.
 * PCD is Kodak Photo CD base. Stored pixels are 768x512.
 * The orientation byte may turn that to 512x768, or 180 degrees.
 * TIF and TIFF are the first image, drawn upright.
 * After -1, pic_fail_text is one sentence saying why. After 0 or
 * -2 it is empty, unless -2 also stored a sentence. */
int  pic_decode(const unsigned char *data, long n, int fmt,
                int *w, int *h, unsigned char **rgba);
/* Viewer decode: either RGBA as above, or packed monochrome as described
 * by pic_pack_mono. Exactly one output is non-NULL on success. */
int  pic_decode_view(const unsigned char *data, long n, int fmt,
                     int *w, int *h, unsigned char **rgba, unsigned char **mono);
void pic_fail_clear(void);
void pic_fail_set(const char *text);
const char *pic_fail_text(void);
void pic_rgba_free(unsigned char *rgba);

/* Picture-facing wrappers over platform/plat_memory.h. On DOS large
 * blocks prefer independent DPMI storage so free returns their pages. */
void *pic_block_alloc(unsigned long n);
void *pic_block_realloc(void *p, unsigned long n);
void pic_block_free(void *p);
/* Kilobytes this program has allocated, the same figure as About.
 * 0 while logging is off, so a quiet load does not read memory. */
unsigned long pic_log_used_kb(void);

/* Straight alpha onto white. Opaque pixels stay. */
void pic_over_white(unsigned char *rgba, int w, int h);

/* Pack opaque black/white RGBA pixels, row-major with no row padding.
 * Bit 7 is the first pixel; 1 is white. 1 packed, 0 not monochrome,
 * -1 allocation/size failure. Free *bits with pic_block_free. */
int pic_pack_mono(const unsigned char *rgba, int w, int h,
                  unsigned char **bits);

/* JPEG without a full RGBA raster. pic_jpeg_decode leaves YCbCr planes
 * in *session and releases the progressive coefficient image. *planes
 * is that YCbCr byte count and may be NULL. pic_jpeg_emit calls row
 * once per scanline with width*4 opaque RGBA, then releases the planes.
 * Close the session after emit, and also when emit is not called.
 * Same 0, -1, and -2 results as pic_decode. */
typedef int (*PicJpegRow)(void *user, int y, int width, int height,
                          const unsigned char *rgba);
int pic_jpeg_decode(const unsigned char *data, long n,
                    int *w, int *h, unsigned long *planes, void **session);
int pic_jpeg_emit(void *session, PicJpegRow row, void *user);
void pic_jpeg_close(void *session);

#endif
