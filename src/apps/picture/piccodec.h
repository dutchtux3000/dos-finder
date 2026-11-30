#ifndef PICCODEC_H
#define PICCODEC_H

/* Native decoders. picload.c is the only caller. Same contract as
 * pic_decode: 0, -1, or -2, and *rgba from pic_block_alloc. */
#include "apps/picture/picload.h"

#define PIC_MAX_EDGE 16000

int pic_decode_jpeg(const unsigned char *data, long n,
                     int *w, int *h, unsigned char **rgba);
int pic_decode_pcx(const unsigned char *data, long n,
                    int *w, int *h, unsigned char **rgba);
int pic_decode_pcd(const unsigned char *data, long n,
                    int *w, int *h, unsigned char **rgba);
int pic_decode_tiff(const unsigned char *data, long n,
                     int *w, int *h, unsigned char **rgba);
int pic_decode_tiff_view(const unsigned char *data, long n,
                          int *w, int *h, unsigned char **rgba,
                          unsigned char **mono);

#endif
