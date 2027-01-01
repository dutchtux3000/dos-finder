#ifndef KYU_PIXELS_H
#define KYU_PIXELS_H

#include <stddef.h>

/* Mapped display colors. Consecutive rows share a byte at odd widths.
 * 16- and 24-bit values use low byte first, without alignment or row padding.
 * 32-bit uses the original aligned RGBA allocation. */
typedef struct {
    unsigned char *data;
    int bits;
} KyuPixels;

static inline size_t
kyu_pixel_bytes(size_t count, int bits)
{
    if (bits == 4) return (count + 1) / 2;
    return count * (bits / 8);
}

static inline unsigned int
kyu_pixel_get(const KyuPixels *p, size_t at)
{
    if (p->bits == 4) {
        unsigned cell = p->data[at >> 1];

        return (at & 1) ? cell & 15 : cell >> 4;
    }
    if (p->bits == 8) return p->data[at];
    if (p->bits == 16 || p->bits == 24) {
        const unsigned char *cell = p->data + at * (p->bits / 8);
        unsigned color = cell[0] | (cell[1] << 8);

        return p->bits == 16 ? color : color | (cell[2] << 16);
    }
    return ((const unsigned int *)p->data)[at];
}

static inline void
kyu_pixel_set(KyuPixels *p, size_t at, unsigned int color)
{
    if (p->bits == 4) {
        unsigned char *cell = &p->data[at >> 1];

        if (at & 1) {
            *cell = (*cell & 0xf0) | (color & 15);
        } else {
            *cell = (*cell & 15) | (color << 4);
        }
    } else if (p->bits == 8) {
        p->data[at] = color;
    } else if (p->bits == 16 || p->bits == 24) {
        unsigned char *cell = p->data + at * (p->bits / 8);

        cell[0] = color;
        cell[1] = color >> 8;
        if (p->bits == 24) {
            cell[2] = color >> 16;
        }
    } else {
        ((unsigned int *)p->data)[at] = color;
    }
}

#endif
