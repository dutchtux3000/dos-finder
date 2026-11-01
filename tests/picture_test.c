#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "picture/picload.h"
#include "picture/picfmt.h"

#ifndef PCD_EXAMPLE
#define PCD_EXAMPLE "docs/references/formats/example.pcd"
#endif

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
tga_put16(unsigned char *h, int off, int v)
{
    h[off] = (unsigned char)(v & 255);
    h[off + 1] = (unsigned char)((v >> 8) & 255);
}

static void
tga_hdr(unsigned char *h, int cmap, int type, int w, int hgt,
        int bpp, int desc)
{
    memset(h, 0, 18);
    h[1] = (unsigned char)cmap;
    h[2] = (unsigned char)type;
    tga_put16(h, 12, w);
    tga_put16(h, 14, hgt);
    h[16] = (unsigned char)bpp;
    h[17] = (unsigned char)desc;
}

static void
test_tga(void)
{
    unsigned char file[64];
    unsigned char *rgba;
    int w, h, rc;

    /* 24-bit bottom-up. File order is BGR: blue, then green. */
    memset(file, 0, sizeof(file));
    tga_hdr(file, 0, 2, 2, 1, 24, 0);
    file[18] = 255;
    file[19] = 0;
    file[20] = 0;
    file[21] = 0;
    file[22] = 255;
    file[23] = 0;
    rgba = NULL;
    rc = pic_decode(file, 24, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "tga 24-bit opens");
    if (rgba != NULL) {
        expect(rgba[0] == 0 && rgba[1] == 0 && rgba[2] == 255 && rgba[3] == 255,
               "tga blue");
        expect(rgba[4] == 0 && rgba[5] == 255 && rgba[6] == 0 && rgba[7] == 255,
               "tga green");
        pic_rgba_free(rgba);
    }

    tga_hdr(file, 0, 2, 1, 1, 32, 8);
    file[18] = 0;
    file[19] = 0;
    file[20] = 255;
    file[21] = 128;
    rgba = NULL;
    rc = pic_decode(file, 22, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "tga 32-bit opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 128,
               "tga straight alpha");
        pic_over_white(rgba, w, h);
        expect(rgba[0] == 255 && rgba[1] == 127 && rgba[2] == 127
               && rgba[3] == 255, "tga composited on white");
        pic_rgba_free(rgba);
    }

    /* 32-bit with no attribute bits. The extra byte is not alpha. */
    tga_hdr(file, 0, 2, 1, 1, 32, 0);
    file[18] = 0;
    file[19] = 0;
    file[20] = 255;
    file[21] = 0;
    rgba = NULL;
    rc = pic_decode(file, 22, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "tga 32-bit without alpha opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255,
               "tga 32-bit without alpha stays opaque");
        pic_rgba_free(rgba);
    }

    /* RLE packet: repeat the next pixel twice. */
    tga_hdr(file, 0, 10, 2, 1, 24, 0);
    file[18] = 0x81;
    file[19] = 0;
    file[20] = 0;
    file[21] = 255;
    rgba = NULL;
    rc = pic_decode(file, 22, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "tga rle opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0, "tga rle first");
        expect(rgba[4] == 255 && rgba[5] == 0 && rgba[6] == 0, "tga rle second");
        pic_rgba_free(rgba);
    }

    /* File row 0 is the bottom pixel when the origin bit is clear. */
    tga_hdr(file, 0, 2, 1, 2, 24, 0);
    file[18] = 255;
    file[19] = 0;
    file[20] = 0;
    file[21] = 0;
    file[22] = 0;
    file[23] = 255;
    rgba = NULL;
    rc = pic_decode(file, 24, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 2 && rgba != NULL, "tga bottom origin");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0, "tga top is red");
        expect(rgba[4] == 0 && rgba[5] == 0 && rgba[6] == 255, "tga bottom is blue");
        pic_rgba_free(rgba);
    }
    file[17] = 0x20;
    rgba = NULL;
    rc = pic_decode(file, 24, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "tga top origin");
    if (rgba != NULL) {
        expect(rgba[0] == 0 && rgba[1] == 0 && rgba[2] == 255,
               "tga top-origin first row");
        expect(rgba[4] == 255 && rgba[5] == 0 && rgba[6] == 0,
               "tga top-origin second row");
        pic_rgba_free(rgba);
    }

    memset(file, 0, sizeof(file));
    tga_hdr(file, 1, 1, 1, 1, 8, 0);
    tga_put16(file, 5, 2);
    file[7] = 24;
    file[18] = 0;
    file[19] = 0;
    file[20] = 0;
    file[21] = 0;
    file[22] = 0;
    file[23] = 255;
    file[24] = 1;
    rgba = NULL;
    rc = pic_decode(file, 25, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "tga indexed opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0, "tga indexed red");
        pic_rgba_free(rgba);
    }

    tga_hdr(file, 0, 2, 1, 1, 16, 0);
    file[18] = 0x00;
    file[19] = 0x7C;
    rgba = NULL;
    rc = pic_decode(file, 20, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "tga 16-bit opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255,
               "tga 16-bit red");
        pic_rgba_free(rgba);
    }

    tga_hdr(file, 0, 3, 1, 1, 8, 0);
    file[18] = 128;
    rgba = NULL;
    rc = pic_decode(file, 19, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "tga gray opens");
    if (rgba != NULL) {
        expect(rgba[0] == 128 && rgba[1] == 128 && rgba[2] == 128
               && rgba[3] == 255, "tga gray");
        pic_rgba_free(rgba);
    }

    file[2] = 0;
    rgba = NULL;
    rc = pic_decode(file, 19, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == -1 && rgba == NULL, "tga bad type");

    tga_hdr(file, 0, 2, 0, 1, 24, 0);
    rgba = NULL;
    rc = pic_decode(file, 18, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == -1 && rgba == NULL, "tga zero width");

    rgba = NULL;
    rc = pic_decode(file, 17, PIC_FMT_TGA, &w, &h, &rgba);
    expect(rc == -1 && rgba == NULL, "tga short header");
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

static void
test_names(void)
{
    expect(pic_fmt_from_name("C:/PHOTO.PCD") == PIC_FMT_PCD, "pcd path");
    expect(pic_fmt_from_name("shot.pcd") == PIC_FMT_PCD, "pcd lower");
    expect(pic_fmt_from_name("a.PCX") == PIC_FMT_PCX, "pcx name");
    expect(pic_fmt_from_name("a.jpeg") == PIC_FMT_JPG, "jpeg name");
    expect(pic_fmt_from_name("a.tga") == PIC_FMT_TGA, "tga name");
    expect(pic_fmt_from_name("a.txt") == 0, "text is not a picture");
    expect(pic_fmt_from_name("nopcd") == 0, "name without a dot");
}

static unsigned char *
pcd_file(long *n)
{
    unsigned char *f;
    long need;

    need = 0x30000L + 589824L;
    f = (unsigned char *)malloc((size_t)need);
    if (f == NULL) {
        return NULL;
    }
    memset(f, 0, (size_t)need);
    memcpy(f + 2048, "PCD_IPI", 7);
    *n = need;
    return f;
}

static void
expect_rgb(const unsigned char *px, int r, int g, int b, const char *msg)
{
    expect(px[0] == r && px[1] == g && px[2] == b && px[3] == 255, msg);
}

/* rotbyte is written to offset 0x0E02. off00, off20, and off01 are
 * the byte offsets of stored (0,0), (2,0), and (0,1). */
static void
expect_pcd_rot(unsigned char *file, long n, int rotbyte,
               int ew, int eh, long off00, long off20, long off01,
               const char *tag)
{
    unsigned char *rgba;
    char msg[64];
    int w, h, rc;

    file[0x0E02] = (unsigned char)rotbyte;
    rgba = NULL;
    rc = pic_decode(file, n, PIC_FMT_PCD, &w, &h, &rgba);
    sprintf(msg, "%s size", tag);
    expect(rc == 0 && w == ew && h == eh && rgba != NULL, msg);
    if (rgba == NULL) {
        return;
    }
    sprintf(msg, "%s stored (0,0)", tag);
    expect_rgb(rgba + off00, 30, 98, 119, msg);
    sprintf(msg, "%s stored (2,0)", tag);
    expect_rgb(rgba + off20, 80, 80, 80, msg);
    sprintf(msg, "%s stored (0,1)", tag);
    expect_rgb(rgba + off01, 30, 98, 119, msg);
    if ((rotbyte & 3) != 0) {
        sprintf(msg, "%s moved off the origin", tag);
        expect(!(rgba[0] == 30 && rgba[1] == 98 && rgba[2] == 119), msg);
    }
    pic_rgba_free(rgba);
}

static int
rgb_is(const unsigned char *px, const unsigned char rgb[3])
{
    return px[0] == rgb[0] && px[1] == rgb[1] && px[2] == rgb[2]
        && px[3] == 255;
}

static void
test_pcd(void)
{
    unsigned char *file, *rgba, *base, tiny[32];
    unsigned char tl[3], tr[3], bl[3], br[3];
    long n, got;
    int w, h, rc;
    FILE *fp;

    memset(tiny, 0, sizeof(tiny));
    memcpy(tiny, "PCD_IPI", 7);
    rgba = NULL;
    rc = pic_decode(tiny, (long)sizeof(tiny), PIC_FMT_PCD, &w, &h, &rgba);
    expect(rc == -1 && rgba == NULL, "pcd magic at the wrong offset");

    file = (unsigned char *)malloc(3000);
    expect(file != NULL, "pcd short alloc");
    if (file != NULL) {
        memset(file, 0, 3000);
        memcpy(file + 2048, "PCD_IPI", 7);
        rgba = NULL;
        rc = pic_decode(file, 3000, PIC_FMT_PCD, &w, &h, &rgba);
        expect(rc == -1 && rgba == NULL, "pcd truncated before the base");
        free(file);
    }

    file = pcd_file(&n);
    expect(file != NULL, "pcd buffer");
    if (file != NULL) {
        /* Row pair 0. x=0 is Y 80, C1 180, C2 100. x=2 is neutral chroma. */
        base = file + 0x30000;
        base[0] = 80;
        base[2] = 80;
        base[768] = 80;
        base[1536] = 180;
        base[1537] = 156;
        base[1920] = 100;
        base[1921] = 137;
        rgba = NULL;
        rc = pic_decode(file, n, PIC_FMT_PCD, &w, &h, &rgba);
        expect(rc == 0 && w == 768 && h == 512 && rgba != NULL,
               "pcd base opens");
        if (rgba != NULL) {
            expect_rgb(rgba, 30, 98, 119, "pcd ycc at (0,0)");
            expect_rgb(rgba + 8, 80, 80, 80, "pcd neutral chroma at x=2");
            expect_rgb(rgba + 768 * 4, 30, 98, 119, "pcd second row shares chroma");
            pic_rgba_free(rgba);
        }
        /* 90 degrees counter-clockwise, 512 wide.
         * (0,0)->(0,767), (2,0)->(0,765), (0,1)->(1,767). */
        expect_pcd_rot(file, n, 1, 512, 768,
                       (767L * 512 + 0) * 4,
                       (765L * 512 + 0) * 4,
                       (767L * 512 + 1) * 4,
                       "pcd rot 1");
        /* 180 degrees, 768 wide.
         * (0,0)->(767,511), (2,0)->(765,511), (0,1)->(767,510). */
        expect_pcd_rot(file, n, 2, 768, 512,
                       (511L * 768 + 767) * 4,
                       (511L * 768 + 765) * 4,
                       (510L * 768 + 767) * 4,
                       "pcd rot 2");
        /* 90 degrees clockwise, 512 wide.
         * (0,0)->(511,0), (2,0)->(511,2), (0,1)->(510,0). */
        expect_pcd_rot(file, n, 3, 512, 768,
                       (0L * 512 + 511) * 4,
                       (2L * 512 + 511) * 4,
                       (0L * 512 + 510) * 4,
                       "pcd rot 3");
        /* 0x60 is the compression class. It must not change the turn. */
        expect_pcd_rot(file, n, 0x61, 512, 768,
                       (767L * 512 + 0) * 4,
                       (765L * 512 + 0) * 4,
                       (767L * 512 + 1) * 4,
                       "pcd rot masked");
        file[2048] = 'X';
        rgba = NULL;
        rc = pic_decode(file, n, PIC_FMT_PCD, &w, &h, &rgba);
        expect(rc == -1 && rgba == NULL, "pcd bad magic");
        free(file);
    }

    fp = fopen(PCD_EXAMPLE, "rb");
    expect(fp != NULL, "example.pcd opens");
    if (fp == NULL) {
        return;
    }
    expect(fseek(fp, 0, SEEK_END) == 0, "example.pcd seek");
    n = ftell(fp);
    expect(n >= 0x30000L + 589824L, "example.pcd holds the base block");
    rewind(fp);
    file = (unsigned char *)malloc((size_t)n);
    expect(file != NULL, "example.pcd buffer");
    if (file == NULL) {
        fclose(fp);
        return;
    }
    got = (long)fread(file, 1, (size_t)n, fp);
    fclose(fp);
    expect(got == n, "example.pcd read");
    if (got == n) {
        expect((file[0x0E02] & 3) == 0, "example.pcd is stored upright");
    }
    rgba = NULL;
    rc = pic_decode(file, n, PIC_FMT_PCD, &w, &h, &rgba);
    expect(rc == 0 && w == 768 && h == 512 && rgba != NULL, "example.pcd decodes");
    if (rgba != NULL) {
        expect_rgb(rgba, 141, 103, 114, "example.pcd (0,0)");
        expect_rgb(rgba + (100 * 768 + 100) * 4, 109, 77, 97,
                   "example.pcd (100,100)");
        expect_rgb(rgba + (511 * 768 + 767) * 4, 94, 97, 46,
                   "example.pcd (767,511)");
        memcpy(tl, rgba, 3);
        memcpy(tr, rgba + 767 * 4, 3);
        memcpy(bl, rgba + (511L * 768) * 4, 3);
        memcpy(br, rgba + (511L * 768 + 767) * 4, 3);
        pic_rgba_free(rgba);
        rgba = NULL;

        /* 90 CCW: top left was the stored top right. */
        file[0x0E02] = 1;
        rc = pic_decode(file, n, PIC_FMT_PCD, &w, &h, &rgba);
        expect(rc == 0 && w == 512 && h == 768 && rgba != NULL,
               "example.pcd rot 1 size");
        if (rgba != NULL) {
            expect(rgb_is(rgba, tr), "example rot 1 top left");
            expect(rgb_is(rgba + 511 * 4, br), "example rot 1 top right");
            expect(rgb_is(rgba + (767L * 512) * 4, tl),
                   "example rot 1 bottom left");
            expect(rgb_is(rgba + (767L * 512 + 511) * 4, bl),
                   "example rot 1 bottom right");
            pic_rgba_free(rgba);
            rgba = NULL;
        }
        /* 180: top left was the stored bottom right. */
        file[0x0E02] = 2;
        rc = pic_decode(file, n, PIC_FMT_PCD, &w, &h, &rgba);
        expect(rc == 0 && w == 768 && h == 512 && rgba != NULL,
               "example.pcd rot 2 size");
        if (rgba != NULL) {
            expect(rgb_is(rgba, br), "example rot 2 top left");
            expect(rgb_is(rgba + 767 * 4, bl), "example rot 2 top right");
            expect(rgb_is(rgba + (511L * 768) * 4, tr),
                   "example rot 2 bottom left");
            expect(rgb_is(rgba + (511L * 768 + 767) * 4, tl),
                   "example rot 2 bottom right");
            pic_rgba_free(rgba);
            rgba = NULL;
        }
        /* 90 CW: top left was the stored bottom left. */
        file[0x0E02] = 3;
        rc = pic_decode(file, n, PIC_FMT_PCD, &w, &h, &rgba);
        expect(rc == 0 && w == 512 && h == 768 && rgba != NULL,
               "example.pcd rot 3 size");
        if (rgba != NULL) {
            expect(rgb_is(rgba, bl), "example rot 3 top left");
            expect(rgb_is(rgba + 511 * 4, tl), "example rot 3 top right");
            expect(rgb_is(rgba + (767L * 512) * 4, br),
                   "example rot 3 bottom left");
            expect(rgb_is(rgba + (767L * 512 + 511) * 4, tr),
                   "example rot 3 bottom right");
            pic_rgba_free(rgba);
        }
    }
    free(file);
}

int
main(void)
{
    test_over_white();
    test_pcx();
    test_tga();
    test_stb();
    test_names();
    test_pcd();
    if (g_fail) {
        fprintf(stderr, "%d failed\n", g_fail);
        return 1;
    }
    printf("picture_test ok\n");
    return 0;
}
