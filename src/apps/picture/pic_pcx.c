/* ZSoft PCX, encoding 1. 1-bit, 16-color planar, 8-bit with the
 * 0x0C palette, and 24-bit. No fopen. Output is pic_block_alloc. */
#include <stdlib.h>
#include <string.h>
#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"

typedef struct {
    const unsigned char *p;
    long n;
    long i;
    int run;
    unsigned char val;
} PcxRle;

static int
u16le(const unsigned char *p)
{
    return (int)p[0] | ((int)p[1] << 8);
}

static int
pcx_fail(const char *why)
{
    pic_fail_set(why);
    return -1;
}

static int
edge_ok(int w, int h)
{
    if (w <= 0 || h <= 0 || w > PIC_MAX_EDGE || h > PIC_MAX_EDGE) {
        return 0;
    }
    return 1;
}

static int
rle_byte(PcxRle *r, unsigned char *out)
{
    unsigned char b;
    int count;

    if (r->run > 0) {
        r->run--;
        *out = r->val;
        return 1;
    }
    if (r->i >= r->n) {
        return 0;
    }
    b = r->p[r->i++];
    if ((b & 0xC0) == 0xC0) {
        count = b & 0x3F;
        if (count <= 0 || r->i >= r->n) {
            return 0;
        }
        r->val = r->p[r->i++];
        r->run = count - 1;
        *out = r->val;
        return 1;
    }
    *out = b;
    return 1;
}

static int
decode(const unsigned char *data, long n, int fmt, int *w, int *h, unsigned char **rgba,
       unsigned char **mono)
{
    int xmin, ymin, xmax, ymax, bpp, planes, bpl, width, height, kind;
    int y, x, p, need, byte, bit, idx;
    long limit, rowbytes;
    unsigned char *pixels, *row, *dst, sample;
    const unsigned char *pal, *pal256;
    PcxRle rle;

    (void)fmt;
    (void)mono;

    if (n < 128 || data[0] != 0x0A || data[2] != 1) {
        return pcx_fail("It does not start with a PCX header.");
    }
    bpp = data[3];
    xmin = u16le(data + 4);
    ymin = u16le(data + 6);
    xmax = u16le(data + 8);
    ymax = u16le(data + 10);
    planes = data[65];
    bpl = u16le(data + 66);
    if (xmax < xmin || ymax < ymin || bpl <= 0) {
        return pcx_fail("The PCX header is damaged.");
    }
    width = xmax - xmin + 1;
    height = ymax - ymin + 1;
    if (!edge_ok(width, height)) {
        return -2;
    }
    if (bpp == 1 && planes == 1) {
        kind = 1;
        need = (width + 7) / 8;
    } else if (bpp == 1 && planes == 4) {
        kind = 4;
        need = (width + 7) / 8;
    } else if (bpp == 8 && planes == 1) {
        kind = 8;
        need = width;
    } else if (bpp == 8 && planes == 3) {
        kind = 24;
        need = width;
    } else {
        return pcx_fail("This PCX encoding is not supported.");
    }
    if (bpl < need || bpl > PIC_MAX_EDGE) {
        return pcx_fail("The PCX header is damaged.");
    }
    limit = n;
    pal256 = NULL;
    if (kind == 8) {
        if (n < 128 + 769 || data[n - 769] != 0x0C) {
            return pcx_fail("The PCX palette is missing.");
        }
        pal256 = data + (n - 768);
        limit = n - 769;
    }
    if (limit < 128) {
        return pcx_fail("The PCX data is damaged.");
    }
    rowbytes = (long)bpl * (long)planes;
    row = (unsigned char *)malloc((size_t)rowbytes);
    pixels = (unsigned char *)pic_block_alloc((unsigned long)width
                                              * (unsigned long)height * 4ul);
    if (row == NULL || pixels == NULL) {
        free(row);
        pic_block_free(pixels);
        return -2;
    }
    pal = data + 16;
    rle.p = data + 128;
    rle.n = limit - 128;
    rle.i = 0;
    rle.run = 0;
    rle.val = 0;
    pic_load_set_cancelable(1);
    for (y = 0; y < height; y++) {
        if ((y & 7) == 0 || y + 1 == height) {
            if (pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                                    (unsigned long)(y + 1), (unsigned long)height)) {
                pic_load_set_cancelable(0);
                free(row);
                pic_block_free(pixels);
                return -1;
            }
        }
        for (p = 0; p < planes; p++) {
            for (x = 0; x < bpl; x++) {
                if (!rle_byte(&rle, &sample)) {
                    pic_load_set_cancelable(0);
                    free(row);
                    pic_block_free(pixels);
                    return pcx_fail("The PCX data is damaged.");
                }
                row[p * bpl + x] = sample;
            }
        }
        for (x = 0; x < width; x++) {
            dst = pixels + ((long)y * width + x) * 4;
            if (kind == 1 || kind == 4) {
                byte = x >> 3;
                bit = 7 - (x & 7);
                idx = 0;
                if (kind == 1) {
                    idx = (row[byte] >> bit) & 1;
                } else {
                    for (p = 0; p < 4; p++) {
                        if ((row[p * bpl + byte] >> bit) & 1) {
                            idx |= 1 << p;
                        }
                    }
                }
                dst[0] = pal[idx * 3];
                dst[1] = pal[idx * 3 + 1];
                dst[2] = pal[idx * 3 + 2];
            } else if (kind == 8) {
                idx = row[x];
                dst[0] = pal256[idx * 3];
                dst[1] = pal256[idx * 3 + 1];
                dst[2] = pal256[idx * 3 + 2];
            } else {
                dst[0] = row[x];
                dst[1] = row[bpl + x];
                dst[2] = row[2 * bpl + x];
            }
            dst[3] = 255;
        }
    }
    pic_load_set_cancelable(0);
    free(row);
    *w = width;
    *h = height;
    *rgba = pixels;
    return 0;
}

const PicCodec pic_codec_pcx = {decode, NULL, NULL, NULL};
