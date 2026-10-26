#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "picture/picload.h"

static int g_fail;

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", msg);
        g_fail++;
    }
}

static int
rle_put(unsigned char *dst, int cap, int *n, unsigned char v, int count)
{
    int c;
    while (count > 0) {
        c = count > 63 ? 63 : count;
        if (c > 1 || v >= 0xC0) {
            if (*n + 2 > cap) {
                return 0;
            }
            dst[(*n)++] = (unsigned char)(0xC0 | c);
            dst[(*n)++] = v;
        } else {
            if (*n + 1 > cap) {
                return 0;
            }
            dst[(*n)++] = v;
        }
        count -= c;
    }
    return 1;
}

static void
pcx_hdr(unsigned char *h, int w, int hgt, int bpp, int planes, int bpl)
{
    memset(h, 0, 128);
    h[0] = 0x0A;
    h[1] = 5;
    h[2] = 1;
    h[3] = (unsigned char)bpp;
    h[8] = (unsigned char)((w - 1) & 255);
    h[9] = (unsigned char)(((w - 1) >> 8) & 255);
    h[10] = (unsigned char)((hgt - 1) & 255);
    h[11] = (unsigned char)(((hgt - 1) >> 8) & 255);
    h[65] = (unsigned char)planes;
    h[66] = (unsigned char)(bpl & 255);
    h[67] = (unsigned char)((bpl >> 8) & 255);
}

static void
test_over_white(void)
{
    unsigned char px[8];
    px[0] = 10;
    px[1] = 20;
    px[2] = 30;
    px[3] = 0;
    px[4] = 255;
    px[5] = 0;
    px[6] = 0;
    px[7] = 128;
    pic_over_white(px, 2, 1);
    expect(px[0] == 255 && px[1] == 255 && px[2] == 255 && px[3] == 255,
           "transparent pixel becomes white");
    expect(px[4] == 255 && px[5] == 127 && px[6] == 127 && px[7] == 255,
           "half red on white");
}

static void
test_pcx(void)
{
    unsigned char file[1024];
    unsigned char *rgba;
    int w, h, n, rc;
    unsigned char row[8];

    /* 1-bit, leftmost pixel white, second black. */
    memset(file, 0, sizeof(file));
    pcx_hdr(file, 2, 1, 1, 1, 1);
    file[16 + 3] = 255;
    file[16 + 4] = 255;
    file[16 + 5] = 255;
    n = 128;
    row[0] = 0x80;
    expect(rle_put(file, (int)sizeof(file), &n, row[0], 1), "rle 1bit");
    rgba = NULL;
    rc = pic_decode(file, n, PIC_FMT_PCX, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "pcx 1-bit opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 255 && rgba[2] == 255,
               "pcx 1-bit first pixel");
        expect(rgba[4] == 0 && rgba[5] == 0 && rgba[6] == 0,
               "pcx 1-bit second pixel");
        pic_rgba_free(rgba);
    }

    /* 16-color planar. Plane 0 bit 7 set => index 1, blue. */
    memset(file, 0, sizeof(file));
    pcx_hdr(file, 8, 1, 1, 4, 1);
    file[16 + 3] = 0;
    file[16 + 4] = 0;
    file[16 + 5] = 170;
    n = 128;
    expect(rle_put(file, (int)sizeof(file), &n, 0x80, 1), "rle p0");
    expect(rle_put(file, (int)sizeof(file), &n, 0x00, 1), "rle p1");
    expect(rle_put(file, (int)sizeof(file), &n, 0x00, 1), "rle p2");
    expect(rle_put(file, (int)sizeof(file), &n, 0x00, 1), "rle p3");
    rgba = NULL;
    rc = pic_decode(file, n, PIC_FMT_PCX, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "pcx 16-color opens");
    if (rgba != NULL) {
        expect(rgba[0] == 0 && rgba[1] == 0 && rgba[2] == 170,
               "pcx plane 0 is the low bit");
        expect(rgba[4] == 0 && rgba[5] == 0 && rgba[6] == 0,
               "pcx other pixels stay index 0");
        pic_rgba_free(rgba);
    }

    /* 8-bit, palette after 0x0C. Two pixels, one run. */
    memset(file, 0, sizeof(file));
    pcx_hdr(file, 2, 1, 8, 1, 2);
    n = 128;
    expect(rle_put(file, (int)sizeof(file), &n, 1, 2), "rle 8-bit run");
    file[n++] = 0x0C;
    file[n++] = 255;
    file[n++] = 0;
    file[n++] = 0; /* index 0 */
    file[n++] = 0;
    file[n++] = 255;
    file[n++] = 0; /* index 1 */
    memset(file + n, 0, (size_t)(256 - 2) * 3);
    n += (256 - 2) * 3;
    rgba = NULL;
    rc = pic_decode(file, n, PIC_FMT_PCX, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && rgba != NULL, "pcx 8-bit opens");
    if (rgba != NULL) {
        expect(rgba[0] == 0 && rgba[1] == 255 && rgba[2] == 0
               && rgba[4] == 0 && rgba[5] == 255 && rgba[6] == 0,
               "pcx 8-bit palette index 1");
        pic_rgba_free(rgba);
    }

    /* Same image without the marker is rejected. */
    rc = pic_decode(file, n - 769, PIC_FMT_PCX, &w, &h, &rgba);
    expect(rc == -1 && rgba == NULL, "pcx 8-bit without 0x0C");

    /* 24-bit, red then green. 255 must be escaped by the encoder. */
    memset(file, 0, sizeof(file));
    pcx_hdr(file, 2, 1, 8, 3, 2);
    n = 128;
    expect(rle_put(file, (int)sizeof(file), &n, 255, 1), "r");
    expect(rle_put(file, (int)sizeof(file), &n, 0, 1), "r2");
    expect(rle_put(file, (int)sizeof(file), &n, 0, 1), "g");
    expect(rle_put(file, (int)sizeof(file), &n, 255, 1), "g2");
    expect(rle_put(file, (int)sizeof(file), &n, 0, 1), "b");
    expect(rle_put(file, (int)sizeof(file), &n, 0, 1), "b2");
    rgba = NULL;
    rc = pic_decode(file, n, PIC_FMT_PCX, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "pcx 24-bit opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0, "pcx red");
        expect(rgba[4] == 0 && rgba[5] == 255 && rgba[6] == 0, "pcx green");
        pic_rgba_free(rgba);
    }

    file[2] = 0;
    rc = pic_decode(file, n, PIC_FMT_PCX, &w, &h, &rgba);
    expect(rc == -1, "pcx other encoding");
}

static void
test_stb(void)
{
    static const unsigned char png[] = {
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,
        8,6,0,0,0,31,21,196,137,0,0,0,13,73,68,65,84,120,156,99,248,207,
        192,208,0,0,4,129,1,128,44,85,206,176,0,0,0,0,73,69,78,68,174,66,
        96,130
    };
    static const unsigned char gif[] = {
        71,73,70,56,57,97,1,0,1,0,128,0,0,255,0,0,0,0,0,44,0,0,0,0,1,0,
        1,0,0,2,2,68,1,0,59
    };
    unsigned char bmp[62];
    unsigned char *rgba;
    int w, h, rc;

    rgba = NULL;
    rc = pic_decode(png, (long)sizeof(png), PIC_FMT_PNG, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "png opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 128,
               "png straight alpha");
        pic_over_white(rgba, w, h);
        expect(rgba[0] == 255 && rgba[1] == 127 && rgba[2] == 127
               && rgba[3] == 255, "png composited on white");
        pic_rgba_free(rgba);
    }
    rgba = NULL;
    rc = pic_decode(png, (long)sizeof(png), PIC_FMT_GIF, &w, &h, &rgba);
    expect(rc == -1 && rgba == NULL, "png bytes are not a gif");

    rgba = NULL;
    rc = pic_decode(gif, (long)sizeof(gif), PIC_FMT_GIF, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "gif first frame");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0, "gif red");
        pic_rgba_free(rgba);
    }

    memset(bmp, 0, sizeof(bmp));
    bmp[0] = 'B';
    bmp[1] = 'M';
    bmp[10] = 54;
    bmp[14] = 40;
    bmp[18] = 2;
    bmp[22] = 1;
    bmp[26] = 1;
    bmp[28] = 24;
    /* bottom-up BGR: blue, then green, then two pad bytes */
    bmp[54] = 255;
    bmp[55] = 0;
    bmp[56] = 0;
    bmp[57] = 0;
    bmp[58] = 255;
    bmp[59] = 0;
    rgba = NULL;
    rc = pic_decode(bmp, (long)sizeof(bmp), PIC_FMT_BMP, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "bmp opens");
    if (rgba != NULL) {
        expect(rgba[0] == 0 && rgba[1] == 0 && rgba[2] == 255, "bmp blue");
        expect(rgba[4] == 0 && rgba[5] == 255 && rgba[6] == 0, "bmp green");
        pic_rgba_free(rgba);
    }
    bmp[0] = 'X';
    rgba = NULL;
    rc = pic_decode(bmp, (long)sizeof(bmp), PIC_FMT_BMP, &w, &h, &rgba);
    expect(rc == -1 && rgba == NULL, "bmp bad magic");

    static const unsigned char jpg[] = {
        255,216,255,224,0,16,74,70,73,70,0,1,
        1,0,0,1,0,1,0,0,255,219,0,67,
        0,3,2,2,3,2,2,3,3,3,3,4,
        3,3,4,5,8,5,5,4,4,5,10,7,
        7,6,8,12,10,12,12,11,10,11,11,13,
        14,18,16,13,14,17,14,11,11,16,22,16,
        17,19,20,21,21,21,12,15,23,24,22,20,
        24,18,20,21,20,255,219,0,67,1,3,4,
        4,5,4,5,9,5,5,9,20,13,11,13,
        20,20,20,20,20,20,20,20,20,20,20,20,
        20,20,20,20,20,20,20,20,20,20,20,20,
        20,20,20,20,20,20,20,20,20,20,20,20,
        20,20,20,20,20,20,20,20,20,20,20,20,
        20,20,255,192,0,17,8,0,1,0,1,3,
        1,34,0,2,17,1,3,17,1,255,196,0,
        31,0,0,1,5,1,1,1,1,1,1,0,
        0,0,0,0,0,0,0,1,2,3,4,5,
        6,7,8,9,10,11,255,196,0,181,16,0,
        2,1,3,3,2,4,3,5,5,4,4,0,
        0,1,125,1,2,3,0,4,17,5,18,33,
        49,65,6,19,81,97,7,34,113,20,50,129,
        145,161,8,35,66,177,193,21,82,209,240,36,
        51,98,114,130,9,10,22,23,24,25,26,37,
        38,39,40,41,42,52,53,54,55,56,57,58,
        67,68,69,70,71,72,73,74,83,84,85,86,
        87,88,89,90,99,100,101,102,103,104,105,106,
        115,116,117,118,119,120,121,122,131,132,133,134,
        135,136,137,138,146,147,148,149,150,151,152,153,
        154,162,163,164,165,166,167,168,169,170,178,179,
        180,181,182,183,184,185,186,194,195,196,197,198,
        199,200,201,202,210,211,212,213,214,215,216,217,
        218,225,226,227,228,229,230,231,232,233,234,241,
        242,243,244,245,246,247,248,249,250,255,196,0,
        31,1,0,3,1,1,1,1,1,1,1,1,
        1,0,0,0,0,0,0,1,2,3,4,5,
        6,7,8,9,10,11,255,196,0,181,17,0,
        2,1,2,4,4,3,4,7,5,4,4,0,
        1,2,119,0,1,2,3,17,4,5,33,49,
        6,18,65,81,7,97,113,19,34,50,129,8,
        20,66,145,161,177,193,9,35,51,82,240,21,
        98,114,209,10,22,36,52,225,37,241,23,24,
        25,26,38,39,40,41,42,53,54,55,56,57,
        58,67,68,69,70,71,72,73,74,83,84,85,
        86,87,88,89,90,99,100,101,102,103,104,105,
        106,115,116,117,118,119,120,121,122,130,131,132,
        133,134,135,136,137,138,146,147,148,149,150,151,
        152,153,154,162,163,164,165,166,167,168,169,170,
        178,179,180,181,182,183,184,185,186,194,195,196,
        197,198,199,200,201,202,210,211,212,213,214,215,
        216,217,218,226,227,228,229,230,231,232,233,234,
        242,243,244,245,246,247,248,249,250,255,218,0,
        12,3,1,0,2,17,3,17,0,63,0,249,
        210,138,40,175,195,15,245,76,255,217
    };
    rgba = NULL;
    rc = pic_decode(jpg, (long)sizeof(jpg), PIC_FMT_JPG, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "jpeg opens");
    if (rgba != NULL) {
        expect(rgba[0] >= 250 && rgba[1] == 0 && rgba[2] == 0, "jpeg red");
        pic_rgba_free(rgba);
    }
    rgba = NULL;
    rc = pic_decode(png, (long)sizeof(png), PIC_FMT_JPG, &w, &h, &rgba);
    expect(rc == -1, "png is not jpeg");
}

int
main(void)
{
    test_over_white();
    test_pcx();
    test_stb();
    if (g_fail) {
        fprintf(stderr, "%d failed\n", g_fail);
        return 1;
    }
    printf("picture_test ok\n");
    return 0;
}
