#ifndef PICLOAD_H
#define PICLOAD_H

/* Formats pic_decode accepts. The caller picks one from the file name.
 * This header stays C89. The decoder is the only file that includes
 * stb_image.h, and it is compiled as gnu11. */
#define PIC_FMT_BMP  1
#define PIC_FMT_PCX  2
#define PIC_FMT_JPG  3
#define PIC_FMT_PNG  4
#define PIC_FMT_GIF  5
#define PIC_FMT_TGA  6

/* 0 on success. -1 when the bytes are not that format. -2 when the
 * picture cannot be stored. *rgba is w*h*4 bytes, straight alpha,
 * from pic_block_alloc. Free it with pic_rgba_free. GIF is the first
 * frame. TGA is true-color, gray, or color-mapped, plain or RLE. */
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
