/* Kodak Photo CD, base resolution only (768x512 stored).
 * "PCD_IPI" is at offset 2048. The base block starts at 0x030000.
 * Each pair of rows is 768 Y, 768 Y, 384 C1, 384 C2. 4Base and
 * 16Base Huffman data is not read. Chroma is point-sampled from
 * the caller's buffer; the planes are not copied.
 * Byte 0x0E02, low two bits, is the orientation: 0 upright,
 * 1 rotate 90 degrees counter-clockwise (512x768), 2 rotate 180,
 * 3 rotate 90 degrees clockwise (512x768). The other bits of
 * that byte are not orientation.
 * PhotoYCC in 16.16 fixed point. C1's zero is 156 and C2's is 137:
 *   R = Y + 1.340762*(C2-137)
 *   G = Y - 0.317038*(C1-156) - 0.682243*(C2-137)
 *   B = Y + 1.632639*(C1-156)
 * No fopen and no floating point. */
#include <string.h>
#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"

#define PCD_W 768
#define PCD_H 512
#define PCD_CW 384
#define PCD_MAGIC_OFF 2048
#define PCD_ROT_OFF 0x0E02
#define PCD_BASE_OFF 0x30000L
/* 256 row pairs, 2304 bytes each. */
#define PCD_BASE_N 589824L
#define PCD_KR  87868L  /* 1.340762 * 65536 */
#define PCD_KG1 20777L  /* 0.317038 * 65536 */
#define PCD_KG2 44711L  /* 0.682243 * 65536 */
#define PCD_KB  106997L /* 1.632639 * 65536 */

static int
pcd_u8(long acc)
{
    if (acc >= 0) {
        acc = (acc + 32768L) >> 16;
    } else {
        acc = -(((-acc) + 32768L) >> 16);
    }
    if (acc < 0) {
        return 0;
    }
    if (acc > 255) {
        return 255;
    }
    return (int)acc;
}

/* Place one stored pixel. rot is the low two bits of the
 * orientation byte. The buffer is always PCD_W*PCD_H pixels. */
static void
pcd_put(unsigned char *px, int rot, int x, int y, int r, int g, int b)
{
    int dx, dy, dw;
    unsigned char *dst;

    if (rot == 1) {
        dx = y;
        dy = PCD_W - 1 - x;
        dw = PCD_H;
    } else if (rot == 2) {
        dx = PCD_W - 1 - x;
        dy = PCD_H - 1 - y;
        dw = PCD_W;
    } else if (rot == 3) {
        dx = PCD_H - 1 - y;
        dy = x;
        dw = PCD_H;
    } else {
        dx = x;
        dy = y;
        dw = PCD_W;
    }
    dst = px + ((long)dy * (long)dw + dx) * 4;
    dst[0] = (unsigned char)r;
    dst[1] = (unsigned char)g;
    dst[2] = (unsigned char)b;
    dst[3] = 255;
}

static void
pcd_row(unsigned char *px, int rot, int y, const unsigned char *yrow,
        const unsigned char *c1, const unsigned char *c2)
{
    int x, d1, d2, r, g, b;
    unsigned char yy;

    for (x = 0; x < PCD_W; x++) {
        yy = yrow[x];
        d1 = (int)c1[x >> 1] - 156;
        d2 = (int)c2[x >> 1] - 137;
        r = pcd_u8(((long)yy << 16) + PCD_KR * (long)d2);
        g = pcd_u8(((long)yy << 16) - PCD_KG1 * (long)d1 - PCD_KG2 * (long)d2);
        b = pcd_u8(((long)yy << 16) + PCD_KB * (long)d1);
        pcd_put(px, rot, x, y, r, g, b);
    }
}

static int
decode(const unsigned char *data, long n, int fmt, int *w, int *h, unsigned char **rgba,
       unsigned char **mono)
{
    const unsigned char *p, *y0, *y1, *c1, *c2;
    unsigned char *px;
    int y, rot;

    (void)fmt;
    (void)mono;

    if (n < PCD_MAGIC_OFF + 7 || memcmp(data + PCD_MAGIC_OFF, "PCD_IPI", 7) != 0) {
        pic_fail_set("It does not start with a Photo CD header.");
        return -1;
    }
    if (n < PCD_BASE_OFF + PCD_BASE_N) {
        pic_fail_set("The Photo CD image is incomplete.");
        return -1;
    }
    px = (unsigned char *)pic_block_alloc((unsigned long)PCD_W * (unsigned long)PCD_H
                                          * 4ul);
    if (px == NULL) {
        return -2;
    }
    rot = data[PCD_ROT_OFF] & 3;
    p = data + PCD_BASE_OFF;
    pic_load_set_cancelable(1);
    for (y = 0; y < PCD_H; y += 2) {
        if ((y & 14) == 0 || y + 2 >= PCD_H) {
            if (pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                                    (unsigned long)(y + 2), (unsigned long)PCD_H)) {
                pic_load_set_cancelable(0);
                pic_block_free(px);
                return -1;
            }
        }
        y0 = p;
        p += PCD_W;
        y1 = p;
        p += PCD_W;
        c1 = p;
        p += PCD_CW;
        c2 = p;
        p += PCD_CW;
        pcd_row(px, rot, y, y0, c1, c2);
        pcd_row(px, rot, y + 1, y1, c1, c2);
    }
    pic_load_set_cancelable(0);
    if (rot == 1 || rot == 3) {
        *w = PCD_H;
        *h = PCD_W;
    } else {
        *w = PCD_W;
        *h = PCD_H;
    }
    *rgba = px;
    return 0;
}

const PicCodec pic_codec_pcd = {decode, NULL, NULL, NULL};
