#ifndef PICLOAD_H
#define PICLOAD_H

/* Formats pic_decode accepts. Names are matched in picfmt.h.
 * This header stays C89. picload.c is the only file that includes
 * stb_image.h, and it is compiled as gnu11. Native codecs are
 * separate files. */
#include "picture/picext.h"

/* 0 on success. -1 when the bytes are not that format. -2 when the
 * picture cannot be stored. *rgba is w*h*4 bytes, straight alpha,
 * from pic_block_alloc. Free it with pic_rgba_free. GIF is the first
 * frame. TGA is true-color, gray, or color-mapped, plain or RLE.
 * PCD is Kodak Photo CD base. Stored pixels are 768x512.
 * The orientation byte may turn that to 512x768, or 180 degrees. */
int  pic_decode(const unsigned char *data, long n, int fmt,
                int *w, int *h, unsigned char **rgba);
void pic_rgba_free(unsigned char *rgba);

/* Picture bytes. On DOS a large block is its own DPMI allocation, so
 * pic_block_free returns the pages. Smaller blocks use malloc. */
void *pic_block_alloc(unsigned long n);
void *pic_block_realloc(void *p, unsigned long n);
void pic_block_free(void *p);

/* Straight alpha onto white. Opaque pixels stay. */
void pic_over_white(unsigned char *rgba, int w, int h);

#endif
