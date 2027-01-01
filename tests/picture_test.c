#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "platform/plat.h"
#include "apps/picture/piccodec.h"
#include "apps/picture/picfmt.h"
#include "apps/picture/picmeta.h"
#include "apps/picture/picprog.h"

#ifndef PCD_EXAMPLE
#define PCD_EXAMPLE "docs/references/formats/example.pcd"
#endif

static int g_fail;
static unsigned long physical_k = 16384, allocated_k = 5120;
static unsigned long log_clock;
static int capture_log;
static char captured_log[4096];

#ifdef __DJGPP__
#include "platform/plat_memory.h"

static FILE *g_report;

/* The runner stages the executable and modules at the guest root. */
int
plat_sibling_path(const char *name, char *out, int n)
{
    int len;

    len = snprintf(out, (size_t)n, "C:/%s", name);
    return len < 0 || len >= n ? -1 : 0;
}
#endif

unsigned long
plat_msec(void)
{
    return ++log_clock;
}

static void
capture_line(const char *fmt, va_list args)
{
    size_t n;

    if (!capture_log) {
        return;
    }
    n = strlen(captured_log);
    if (n < sizeof(captured_log) - 2) {
        captured_log[n++] = '\n';
        vsnprintf(captured_log + n, sizeof(captured_log) - n, fmt, args);
    }
}

void
plat_log(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    capture_line(fmt, args);
    va_end(args);
}

void
plat_log_step(unsigned long started, const char *fmt, ...)
{
    va_list args;

    if (started == 0 || started > plat_msec()) {
        g_fail++;
    }
    va_start(args, fmt);
    capture_line(fmt, args);
    va_end(args);
}

int
plat_log_active(void)
{
    return capture_log;
}

static unsigned long
test_vm_kb(void)
{
#ifdef __DJGPP__
    return 1ul + plat_block_direct_bytes() / 1024ul;
#else
    FILE *fp;
    char line[128];
    char *p;
    unsigned long kb;

    fp = fopen("/proc/self/status", "r");
    if (fp == NULL) {
        return 0;
    }
    kb = 0;
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (strncmp(line, "VmSize:", 7) != 0) {
            continue;
        }
        p = line + 7;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        kb = 0;
        while (*p >= '0' && *p <= '9') {
            kb = kb * 10ul + (unsigned long)(*p - '0');
            p++;
        }
        break;
    }
    fclose(fp);
    return kb;
#endif
}

void
plat_mem_info(unsigned long *phys_k, unsigned long *used_k)
{
    if (phys_k != NULL) {
        *phys_k = physical_k;
    }
    if (used_k != NULL) {
        *used_k = phys_k ? allocated_k : test_vm_kb();
    }
}

static int
used_after(const char *log, const char *marker, unsigned long *used)
{
    const char *p;
    const char *u;
    unsigned long n;

    p = strstr(log, marker);
    if (p == NULL) {
        return 0;
    }
    u = strstr(p, "used=");
    if (u == NULL || u[5] < '0' || u[5] > '9') {
        return 0;
    }
    u += 5;
    n = 0;
    while (*u >= '0' && *u <= '9') {
        n = n * 10ul + (unsigned long)(*u - '0');
        u++;
    }
    if (u[0] != 'k' || u[1] != 'b') {
        return 0;
    }
    *used = n;
    return 1;
}

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", msg);
#ifdef __DJGPP__
        fprintf(g_report, "FAIL %s\n", msg);
        fflush(g_report);
#endif
        g_fail++;
    }
}

static void
expect_metadata(const unsigned char *data, long n, int fmt, unsigned long width,
                unsigned long height, int depth, int palette, const char *msg)
{
    FILE *fp;
    PicInfo info;

    fp = tmpfile();
    expect(fp != NULL, "metadata temp stream");
    if (fp == NULL) {
        return;
    }
    expect(fwrite(data, 1, (size_t)n, fp) == (size_t)n, "metadata fixture write");
    pic_read_info(fp, fmt, &info);
    expect(info.width == width && info.height == height && info.depth == depth
               && info.palette == palette,
           msg);
    fclose(fp);
}

static void
test_metadata(void)
{
    unsigned char h[256];
    int i;

    memset(h, 0, sizeof(h));
    for (i = PIC_FMT_BMP; i <= PIC_FMT_PSD; i++) {
        expect_metadata(h, 0, i, 0, 0, 0, 0, "empty metadata is unknown");
        expect_metadata(h, sizeof(h), i, 0, 0, 0, 0, "invalid metadata is unknown");
    }
    h[0] = 'B';
    h[1] = 'M';
    h[14] = 40;
    h[18] = 123;
    h[22] = 45;
    h[28] = 24;
    expect_metadata(h, 54, PIC_FMT_BMP, 123, 45, 24, 0, "BMP source RGB depth");
    h[22] = 0xd3;
    h[23] = h[24] = h[25] = 0xff;
    h[28] = 8;
    expect_metadata(h, 54, PIC_FMT_BMP, 123, 45, 8, 1, "top-down palette BMP");
    expect_metadata(h, 25, PIC_FMT_BMP, 0, 0, 0, 0, "truncated BMP");
    h[14] = 12;
    h[20] = 1;
    h[22] = 1;
    h[23] = 0;
    h[24] = 4;
    h[25] = 0;
    expect_metadata(h, 26, PIC_FMT_BMP, 123, 1, 4, 1, "OS/2 core BMP");

    memset(h, 0, sizeof(h));
    h[0] = 10;
    h[2] = 1;
    h[3] = 8;
    h[8] = 9;
    h[10] = 19;
    h[65] = 3;
    expect_metadata(h, 128, PIC_FMT_PCX, 10, 20, 24, 0, "PCX planes form depth");
    h[65] = 1;
    expect_metadata(h, 128, PIC_FMT_PCX, 10, 20, 8, 1, "palette PCX");
    h[68] = 2;
    expect_metadata(h, 128, PIC_FMT_PCX, 10, 20, 8, 0, "gray PCX");
    expect_metadata(h, 127, PIC_FMT_PCX, 0, 0, 0, 0, "truncated PCX");

    memset(h, 0, sizeof(h));
    memcpy(h, "\211PNG\r\n\032\n", 8);
    h[11] = 13;
    memcpy(h + 12, "IHDR", 4);
    h[19] = 7;
    h[23] = 9;
    h[24] = 8;
    h[25] = 6;
    expect_metadata(h, 33, PIC_FMT_PNG, 7, 9, 32, 0, "RGBA PNG source depth");
    h[25] = 2;
    expect_metadata(h, 33, PIC_FMT_PNG, 7, 9, 24, 0, "RGB PNG");
    h[25] = 3;
    expect_metadata(h, 33, PIC_FMT_PNG, 7, 9, 8, 1, "palette PNG");
    h[25] = 0;
    h[24] = 16;
    expect_metadata(h, 33, PIC_FMT_PNG, 7, 9, 16, 0, "16-bit gray PNG");
    h[24] = 0;
    expect_metadata(h, 33, PIC_FMT_PNG, 7, 9, 0, 0, "unknown PNG depth keeps size");
    expect_metadata(h, 24, PIC_FMT_PNG, 0, 0, 0, 0, "truncated PNG");

    memset(h, 0, sizeof(h));
    memcpy(h, "GIF89a", 6);
    h[6] = 3;
    h[8] = 4;
    expect_metadata(h, 13, PIC_FMT_GIF, 3, 4, 8, 1, "GIF palette depth");
    expect_metadata(h, 10, PIC_FMT_GIF, 0, 0, 0, 0, "truncated GIF");

    memset(h, 0, sizeof(h));
    h[2] = 2;
    h[12] = 3;
    h[14] = 4;
    h[16] = 24;
    expect_metadata(h, 18, PIC_FMT_TGA, 3, 4, 24, 0, "true-color TGA");
    h[2] = 10;
    h[16] = 32;
    expect_metadata(h, 18, PIC_FMT_TGA, 3, 4, 32, 0, "RLE RGBA TGA");
    h[2] = 1;
    h[1] = 1;
    h[16] = 8;
    expect_metadata(h, 18, PIC_FMT_TGA, 3, 4, 8, 1, "palette TGA");
    expect_metadata(h, 17, PIC_FMT_TGA, 0, 0, 0, 0, "truncated TGA");

    memset(h, 0, sizeof(h));
    h[0] = 0xff;
    h[1] = 0xd8;
    h[2] = 0xff;
    h[3] = 0xe1;
    h[5] = 20; /* Skip EXIF. */
    h[24] = 0xff;
    h[25] = 0xc2;
    h[27] = 17;
    h[28] = 8;
    h[30] = 5;
    h[32] = 6;
    h[33] = 3;
    expect_metadata(h, 43, PIC_FMT_JPG, 6, 5, 24, 0, "progressive JPEG with EXIF");
    h[27] = 11;
    h[33] = 1;
    expect_metadata(h, 37, PIC_FMT_JPG, 6, 5, 8, 0, "gray JPEG");
    expect_metadata(h, 31, PIC_FMT_JPG, 0, 0, 0, 0, "truncated JPEG SOF");
    h[5] = 1;
    expect_metadata(h, 43, PIC_FMT_JPG, 0, 0, 0, 0, "invalid JPEG segment length");

    memset(h, 0, sizeof(h));
    memcpy(h, "8BPS", 4);
    h[5] = 1;
    h[13] = 3;
    h[17] = 2;
    h[21] = 4;
    h[23] = 8;
    h[25] = 3;
    expect_metadata(h, 26, PIC_FMT_PSD, 4, 2, 24, 0, "RGB PSD depth");
    h[13] = 4;
    expect_metadata(h, 26, PIC_FMT_PSD, 4, 2, 32, 0, "RGBA PSD depth");
    h[13] = 3;
    h[23] = 16;
    expect_metadata(h, 26, PIC_FMT_PSD, 4, 2, 48, 0, "16-bit RGB PSD depth");
    h[13] = 1;
    h[23] = 8;
    h[25] = 2;
    expect_metadata(h, 26, PIC_FMT_PSD, 4, 2, 8, 1, "indexed PSD depth");
    h[25] = 4;
    expect_metadata(h, 26, PIC_FMT_PSD, 4, 2, 8, 0, "CMYK PSD depth");
    h[5] = 2;
    expect_metadata(h, 26, PIC_FMT_PSD, 4, 2, 8, 0, "PSB header still reports size");
    h[13] = 0;
    h[5] = 1;
    h[23] = 8;
    h[25] = 3;
    expect_metadata(h, 26, PIC_FMT_PSD, 4, 2, 0, 0, "PSD without channels keeps size");
    expect_metadata(h, 25, PIC_FMT_PSD, 0, 0, 0, 0, "truncated PSD");
    h[0] = 'X';
    expect_metadata(h, 26, PIC_FMT_PSD, 0, 0, 0, 0, "PSD bad signature");
    h[0] = '8';
    h[5] = 3;
    expect_metadata(h, 26, PIC_FMT_PSD, 0, 0, 0, 0, "PSD bad version");
}

static void
expect_fail(int rc, unsigned char *rgba, const char *why, const char *msg)
{
    if (rc == -1 && rgba == NULL && strcmp(pic_fail_text(), why) == 0) {
        return;
    }
    fprintf(stderr, "FAIL %s (rc %d, why \"%s\")\n", msg, rc, pic_fail_text());
    g_fail++;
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
        expect(rgba[4] == 0 && rgba[5] == 0 && rgba[6] == 0, "pcx 1-bit second pixel");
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
        expect(rgba[0] == 0 && rgba[1] == 255 && rgba[2] == 0 && rgba[4] == 0
                   && rgba[5] == 255 && rgba[6] == 0,
               "pcx 8-bit palette index 1");
        pic_rgba_free(rgba);
    }

    /* Same image without the marker is rejected. */
    rgba = NULL;
    rc = pic_decode(file, n - 769, PIC_FMT_PCX, &w, &h, &rgba);
    expect_fail(rc, rgba, "The PCX palette is missing.", "pcx 8-bit without 0x0C");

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
    rgba = NULL;
    rc = pic_decode(file, n, PIC_FMT_PCX, &w, &h, &rgba);
    expect_fail(rc, rgba, "It does not start with a PCX header.", "pcx other encoding");
}

static void
tga_put16(unsigned char *h, int off, int v)
{
    h[off] = (unsigned char)(v & 255);
    h[off + 1] = (unsigned char)((v >> 8) & 255);
}

static void
tga_hdr(unsigned char *h, int cmap, int type, int w, int hgt, int bpp, int desc)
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
        expect(rgba[0] == 255 && rgba[1] == 127 && rgba[2] == 127 && rgba[3] == 255,
               "tga composited on white");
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
        expect(rgba[0] == 128 && rgba[1] == 128 && rgba[2] == 128 && rgba[3] == 255,
               "tga gray");
        pic_rgba_free(rgba);
    }

    file[2] = 0;
    rgba = NULL;
    rc = pic_decode(file, 19, PIC_FMT_TGA, &w, &h, &rgba);
    expect_fail(rc, rgba, "It is not a TGA picture.", "tga bad type");

    tga_hdr(file, 0, 2, 0, 1, 24, 0);
    rgba = NULL;
    rc = pic_decode(file, 18, PIC_FMT_TGA, &w, &h, &rgba);
    expect_fail(rc, rgba, "It is not a TGA picture.", "tga zero width");

    rgba = NULL;
    rc = pic_decode(file, 17, PIC_FMT_TGA, &w, &h, &rgba);
    expect_fail(rc, rgba, "It is not a TGA picture.", "tga short header");
}

typedef struct {
    unsigned char *px;
    int w;
    int h;
    int bad;
} RowGrab;

static int
grab_jpeg_row(void *user, int y, int width, int height, const unsigned char *rgba)
{
    RowGrab *g;
    unsigned long n;

    g = (RowGrab *)user;
    if (g == NULL || rgba == NULL || width < 1 || height < 1 || y < 0 || y >= height) {
        return 0;
    }
    if (y == 0) {
        g->w = width;
        g->h = height;
        n = (unsigned long)width * (unsigned long)height;
        if (n > (unsigned long)-1 / 4ul) {
            g->bad = 1;
            return 0;
        }
        g->px = (unsigned char *)pic_block_alloc(n * 4ul);
        if (g->px == NULL) {
            g->bad = 1;
            return 0;
        }
    }
    if (g->px == NULL || width != g->w || height != g->h) {
        g->bad = 1;
        return 0;
    }
    memcpy(g->px + (unsigned long)y * (unsigned long)width * 4ul, rgba,
           (size_t)width * 4u);
    return 1;
}

static void
expect_jpeg_rows(const unsigned char *data, long n, const unsigned char *rgba, int w,
                 int h, const char *msg)
{
    RowGrab grab;
    const PicCodec *codec;
    void *session;
    unsigned long count;
    int rw, rh, rc;

    memset(&grab, 0, sizeof(grab));
    session = NULL;

    rw = 0;
    rh = 0;
    rc = pic_codec_acquire(PIC_FMT_JPG, &codec);
    expect(rc == 0, "JPEG row decoder available");
    if (rc != 0) {
        return;
    }
    rc = codec->jpeg_decode(NULL, data, n, &rw, &rh, &session);
    expect(rc == 0 && session != NULL && rw == w && rh == h, msg);
    if (rc == 0) {
        rc = codec->jpeg_emit(session, 8, 1, grab_jpeg_row, &grab);
        expect(rc == 0 && grab.bad == 0 && grab.px != NULL, msg);
        if (rc == 0 && grab.px != NULL && rgba != NULL) {
            count = (unsigned long)w * (unsigned long)h * 4ul;
            expect(memcmp(rgba, grab.px, (size_t)count) == 0, msg);
        }
    }
    codec->jpeg_close(session);
    pic_codec_release(PIC_FMT_JPG);
    pic_block_free(grab.px);
}

static void
test_stb(void)
{
    static const unsigned char png[] = {
        137, 80,  78,  71,  13,  10,  26, 10, 0,  0,   0,   13,  73, 72,
        68,  82,  0,   0,   0,   1,   0,  0,  0,  1,   8,   6,   0,  0,
        0,   31,  21,  196, 137, 0,   0,  0,  13, 73,  68,  65,  84, 120,
        156, 99,  248, 207, 192, 208, 0,  0,  4,  129, 1,   128, 44, 85,
        206, 176, 0,   0,   0,   0,   73, 69, 78, 68,  174, 66,  96, 130};
    static const unsigned char gif[] = {71, 73,  70, 56, 57, 97, 1, 0,  1, 0, 128, 0,
                                        0,  255, 0,  0,  0,  0,  0, 44, 0, 0, 0,   0,
                                        1,  0,   1,  0,  0,  2,  2, 68, 1, 0, 59};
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
        expect(rgba[0] == 255 && rgba[1] == 127 && rgba[2] == 127 && rgba[3] == 255,
               "png composited on white");
        pic_rgba_free(rgba);
    }
    rgba = NULL;
    rc = pic_decode(png, (long)sizeof(png), PIC_FMT_GIF, &w, &h, &rgba);
    expect_fail(rc, rgba, "It does not start with a GIF header.",
                "png bytes are not a gif");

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
    expect_fail(rc, rgba, "It does not start with a BMP header.", "bmp bad magic");
    bmp[0] = 'B';
    rgba = NULL;
    rc = pic_decode(bmp, 4, PIC_FMT_BMP, &w, &h, &rgba);
    expect_fail(rc, rgba, "The BMP data is damaged.", "bmp header only");

    static const unsigned char jpg[] = {
        255, 216, 255, 224, 0,   16,  74,  70,  73,  70,  0,   1,   1,   0,   0,   1,
        0,   1,   0,   0,   255, 219, 0,   67,  0,   3,   2,   2,   3,   2,   2,   3,
        3,   3,   3,   4,   3,   3,   4,   5,   8,   5,   5,   4,   4,   5,   10,  7,
        7,   6,   8,   12,  10,  12,  12,  11,  10,  11,  11,  13,  14,  18,  16,  13,
        14,  17,  14,  11,  11,  16,  22,  16,  17,  19,  20,  21,  21,  21,  12,  15,
        23,  24,  22,  20,  24,  18,  20,  21,  20,  255, 219, 0,   67,  1,   3,   4,
        4,   5,   4,   5,   9,   5,   5,   9,   20,  13,  11,  13,  20,  20,  20,  20,
        20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,
        20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,
        20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  20,  255, 192,
        0,   17,  8,   0,   1,   0,   1,   3,   1,   34,  0,   2,   17,  1,   3,   17,
        1,   255, 196, 0,   31,  0,   0,   1,   5,   1,   1,   1,   1,   1,   1,   0,
        0,   0,   0,   0,   0,   0,   0,   1,   2,   3,   4,   5,   6,   7,   8,   9,
        10,  11,  255, 196, 0,   181, 16,  0,   2,   1,   3,   3,   2,   4,   3,   5,
        5,   4,   4,   0,   0,   1,   125, 1,   2,   3,   0,   4,   17,  5,   18,  33,
        49,  65,  6,   19,  81,  97,  7,   34,  113, 20,  50,  129, 145, 161, 8,   35,
        66,  177, 193, 21,  82,  209, 240, 36,  51,  98,  114, 130, 9,   10,  22,  23,
        24,  25,  26,  37,  38,  39,  40,  41,  42,  52,  53,  54,  55,  56,  57,  58,
        67,  68,  69,  70,  71,  72,  73,  74,  83,  84,  85,  86,  87,  88,  89,  90,
        99,  100, 101, 102, 103, 104, 105, 106, 115, 116, 117, 118, 119, 120, 121, 122,
        131, 132, 133, 134, 135, 136, 137, 138, 146, 147, 148, 149, 150, 151, 152, 153,
        154, 162, 163, 164, 165, 166, 167, 168, 169, 170, 178, 179, 180, 181, 182, 183,
        184, 185, 186, 194, 195, 196, 197, 198, 199, 200, 201, 202, 210, 211, 212, 213,
        214, 215, 216, 217, 218, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 241,
        242, 243, 244, 245, 246, 247, 248, 249, 250, 255, 196, 0,   31,  1,   0,   3,
        1,   1,   1,   1,   1,   1,   1,   1,   1,   0,   0,   0,   0,   0,   0,   1,
        2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  255, 196, 0,   181, 17,  0,
        2,   1,   2,   4,   4,   3,   4,   7,   5,   4,   4,   0,   1,   2,   119, 0,
        1,   2,   3,   17,  4,   5,   33,  49,  6,   18,  65,  81,  7,   97,  113, 19,
        34,  50,  129, 8,   20,  66,  145, 161, 177, 193, 9,   35,  51,  82,  240, 21,
        98,  114, 209, 10,  22,  36,  52,  225, 37,  241, 23,  24,  25,  26,  38,  39,
        40,  41,  42,  53,  54,  55,  56,  57,  58,  67,  68,  69,  70,  71,  72,  73,
        74,  83,  84,  85,  86,  87,  88,  89,  90,  99,  100, 101, 102, 103, 104, 105,
        106, 115, 116, 117, 118, 119, 120, 121, 122, 130, 131, 132, 133, 134, 135, 136,
        137, 138, 146, 147, 148, 149, 150, 151, 152, 153, 154, 162, 163, 164, 165, 166,
        167, 168, 169, 170, 178, 179, 180, 181, 182, 183, 184, 185, 186, 194, 195, 196,
        197, 198, 199, 200, 201, 202, 210, 211, 212, 213, 214, 215, 216, 217, 218, 226,
        227, 228, 229, 230, 231, 232, 233, 234, 242, 243, 244, 245, 246, 247, 248, 249,
        250, 255, 218, 0,   12,  3,   1,   0,   2,   17,  3,   17,  0,   63,  0,   249,
        210, 138, 40,  175, 195, 15,  245, 76,  255, 217};
    rgba = NULL;
    rc = pic_decode(jpg, (long)sizeof(jpg), PIC_FMT_JPG, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "jpeg opens");
    if (rgba != NULL) {
        expect(rgba[0] >= 250 && rgba[1] == 0 && rgba[2] == 0, "jpeg red");
        expect_jpeg_rows(jpg, (long)sizeof(jpg), rgba, w, h,
                         "jpeg rows match the full raster");
        pic_rgba_free(rgba);
    }
    captured_log[0] = '\0';
    capture_log = 1;
    rgba = NULL;
    rc = pic_decode(jpg, (long)sizeof(jpg), PIC_FMT_JPG, &w, &h, &rgba);
    capture_log = 0;
    expect(rc == 0 && rgba != NULL, "jpeg memory log decodes");
    {
        unsigned long used;

        expect(used_after(captured_log, "picture jpeg output:", &used) && used > 0,
               "jpeg logs scanline memory");
        expect(strstr(captured_log, "picture jpeg release:") != NULL,
               "jpeg logs session release");
    }
    pic_rgba_free(rgba);
    {
        const PicCodec *codec;
        void *session;
        int rw, rh;

        session = NULL;

        rc = pic_codec_acquire(PIC_FMT_JPG, &codec);
        expect(rc == 0, "JPEG row decoder available for bad-header check");
        if (rc == 0) {
            rc = codec->jpeg_decode(NULL, png, (long)sizeof(png), &rw, &rh, &session);
            expect(rc != 0 && session == NULL, "png is not a jpeg session");
            codec->jpeg_close(session);
            pic_codec_release(PIC_FMT_JPG);
        }
    }
    rgba = NULL;
    rc = pic_decode(png, (long)sizeof(png), PIC_FMT_JPG, &w, &h, &rgba);
    expect_fail(rc, rgba, "It does not start with a JPEG header.", "png is not jpeg");
}

/* Softimage PIC. Width and height are big-endian at offset 92.
 * Channel packets start at offset 104. */
static void
pic_hdr(unsigned char *h, int w, int hgt)
{
    memset(h, 0, 104);
    h[0] = 0x53;
    h[1] = 0x80;
    h[2] = 0xF6;
    h[3] = 0x34;
    h[88] = 'P';
    h[89] = 'I';
    h[90] = 'C';
    h[91] = 'T';
    h[92] = (unsigned char)((w >> 8) & 255);
    h[93] = (unsigned char)(w & 255);
    h[94] = (unsigned char)((hgt >> 8) & 255);
    h[95] = (unsigned char)(hgt & 255);
}

static void
test_pic(void)
{
    unsigned char file[128];
    unsigned char *rgba;
    int w, h, rc;

    /* Uncompressed RGB, top row first. */
    pic_hdr(file, 1, 2);
    file[104] = 0;
    file[105] = 8;
    file[106] = 0;
    file[107] = 0xE0;
    file[108] = 255;
    file[109] = 0;
    file[110] = 0;
    file[111] = 0;
    file[112] = 0;
    file[113] = 255;
    rgba = NULL;
    rc = pic_decode(file, 114, PIC_FMT_PIC, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 2 && rgba != NULL, "pic uncompressed opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255,
               "pic top is red");
        expect(rgba[4] == 0 && rgba[5] == 0 && rgba[6] == 255 && rgba[7] == 255,
               "pic bottom is blue");
        pic_rgba_free(rgba);
    }

    /* One packet per channel, the layout Softimage writes. */
    pic_hdr(file, 1, 1);
    file[104] = 1;
    file[105] = 8;
    file[106] = 0;
    file[107] = 0x80;
    file[108] = 1;
    file[109] = 8;
    file[110] = 0;
    file[111] = 0x40;
    file[112] = 0;
    file[113] = 8;
    file[114] = 0;
    file[115] = 0x20;
    file[116] = 10;
    file[117] = 20;
    file[118] = 30;
    rgba = NULL;
    rc = pic_decode(file, 119, PIC_FMT_PIC, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "pic channels open");
    if (rgba != NULL) {
        expect(rgba[0] == 10 && rgba[1] == 20 && rgba[2] == 30 && rgba[3] == 255,
               "pic channel order");
        pic_rgba_free(rgba);
    }

    /* Alpha is its own packet. The byte is straight alpha. */
    pic_hdr(file, 1, 1);
    file[104] = 1;
    file[105] = 8;
    file[106] = 0;
    file[107] = 0xE0;
    file[108] = 0;
    file[109] = 8;
    file[110] = 0;
    file[111] = 0x10;
    file[112] = 255;
    file[113] = 0;
    file[114] = 0;
    file[115] = 128;
    rgba = NULL;
    rc = pic_decode(file, 116, PIC_FMT_PIC, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "pic alpha opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 128,
               "pic straight alpha");
        pic_over_white(rgba, w, h);
        expect(rgba[0] == 255 && rgba[1] == 127 && rgba[2] == 127 && rgba[3] == 255,
               "pic composited on white");
        pic_rgba_free(rgba);
    }

    /* Pure RLE: one count, then one pixel, repeated. */
    pic_hdr(file, 2, 1);
    file[104] = 0;
    file[105] = 8;
    file[106] = 1;
    file[107] = 0xE0;
    file[108] = 2;
    file[109] = 0;
    file[110] = 255;
    file[111] = 0;
    rgba = NULL;
    rc = pic_decode(file, 112, PIC_FMT_PIC, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "pic pure rle opens");
    if (rgba != NULL) {
        expect(rgba[0] == 0 && rgba[1] == 255 && rgba[2] == 0, "pic rle first");
        expect(rgba[4] == 0 && rgba[5] == 255 && rgba[6] == 0, "pic rle second");
        pic_rgba_free(rgba);
    }

    /* Mixed RLE: two repeated pixels, then one raw pixel. */
    pic_hdr(file, 3, 1);
    file[104] = 0;
    file[105] = 8;
    file[106] = 2;
    file[107] = 0xE0;
    file[108] = 129;
    file[109] = 255;
    file[110] = 0;
    file[111] = 0;
    file[112] = 0;
    file[113] = 0;
    file[114] = 0;
    file[115] = 255;
    rgba = NULL;
    rc = pic_decode(file, 116, PIC_FMT_PIC, &w, &h, &rgba);
    expect(rc == 0 && w == 3 && h == 1 && rgba != NULL, "pic mixed rle opens");
    if (rgba != NULL) {
        expect(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0, "pic mixed repeat");
        expect(rgba[4] == 255 && rgba[5] == 0 && rgba[6] == 0, "pic mixed repeat 2");
        expect(rgba[8] == 0 && rgba[9] == 0 && rgba[10] == 255, "pic mixed raw");
        pic_rgba_free(rgba);
    }

    /* Count byte 128 is followed by a 16-bit big-endian length. */
    pic_hdr(file, 2, 1);
    file[104] = 0;
    file[105] = 8;
    file[106] = 2;
    file[107] = 0xE0;
    file[108] = 128;
    file[109] = 0;
    file[110] = 2;
    file[111] = 0;
    file[112] = 0;
    file[113] = 255;
    rgba = NULL;
    rc = pic_decode(file, 114, PIC_FMT_PIC, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && rgba != NULL, "pic mixed 16-bit count");
    if (rgba != NULL) {
        expect(rgba[2] == 255 && rgba[6] == 255, "pic mixed 16-bit pixels");
        pic_rgba_free(rgba);
    }

    file[0] = 0;
    rgba = NULL;
    rc = pic_decode(file, 114, PIC_FMT_PIC, &w, &h, &rgba);
    expect_fail(rc, rgba, "It does not start with a PIC header.", "pic bad magic");

    pic_hdr(file, 1, 1);
    file[88] = 'X';
    rgba = NULL;
    rc = pic_decode(file, 104, PIC_FMT_PIC, &w, &h, &rgba);
    expect_fail(rc, rgba, "It does not start with a PIC header.", "pic missing PICT");

    pic_hdr(file, 1, 1);
    rgba = NULL;
    rc = pic_decode(file, 91, PIC_FMT_PIC, &w, &h, &rgba);
    expect_fail(rc, rgba, "It does not start with a PIC header.", "pic short header");

    pic_hdr(file, 1, 1);
    rgba = NULL;
    rc = pic_decode(file, 104, PIC_FMT_PIC, &w, &h, &rgba);
    expect_fail(rc, rgba, "The PIC data is damaged.", "pic header only");

    pic_hdr(file, 1, 1);
    file[104] = 0;
    file[105] = 16;
    file[106] = 0;
    file[107] = 0xE0;
    file[108] = 0;
    rgba = NULL;
    rc = pic_decode(file, 109, PIC_FMT_PIC, &w, &h, &rgba);
    expect_fail(rc, rgba, "The PIC data is damaged.", "pic 16-bit channel");

    file[105] = 8;
    file[106] = 9;
    rgba = NULL;
    rc = pic_decode(file, 109, PIC_FMT_PIC, &w, &h, &rgba);
    expect_fail(rc, rgba, "The PIC data is damaged.", "pic bad compression");
}

static void
put16be(unsigned char *p, int v)
{
    p[0] = (unsigned char)((v >> 8) & 255);
    p[1] = (unsigned char)(v & 255);
}

static void
put32be(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)((v >> 24) & 255);
    p[1] = (unsigned char)((v >> 16) & 255);
    p[2] = (unsigned char)((v >> 8) & 255);
    p[3] = (unsigned char)(v & 255);
}

/* Fixed header, then a color-mode pad, then compression.
 * Other section lengths stay zero. Pixels start at the result. */
static int
psd_file(unsigned char *h, int w, int hgt, int channels, int bits, int mode,
         int compression, int pad)
{
    memset(h, 0, (size_t)(40 + pad));
    memcpy(h, "8BPS", 4);
    put16be(h + 4, 1);
    put16be(h + 12, channels);
    put32be(h + 14, (unsigned long)hgt);
    put32be(h + 18, (unsigned long)w);
    put16be(h + 22, bits);
    put16be(h + 24, mode);
    put32be(h + 26, (unsigned long)pad);
    put16be(h + 38 + pad, compression);
    return 40 + pad;
}

static void
test_psd(void)
{
    unsigned char file[256];
    unsigned char *rgba, *mono;
    int w, h, rc, at;

    at = psd_file(file, 1, 2, 3, 8, 3, 0, 0);
    file[at++] = 10;
    file[at++] = 20;
    file[at++] = 30;
    file[at++] = 40;
    file[at++] = 50;
    file[at++] = 60;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 2 && rgba != NULL, "psd raw opens");
    if (rgba != NULL) {
        expect(rgba[0] == 10 && rgba[1] == 30 && rgba[2] == 50 && rgba[3] == 255,
               "psd top pixel");
        expect(rgba[4] == 20 && rgba[5] == 40 && rgba[6] == 60 && rgba[7] == 255,
               "psd bottom pixel");
        pic_rgba_free(rgba);
    }

    mono = NULL;
    rgba = NULL;
    rc = pic_decode_view(file, at, PIC_FMT_PSD, &w, &h, &rgba, &mono);
    expect(rc == 0 && rgba != NULL && mono == NULL, "psd view is rgba");
    pic_rgba_free(rgba);
    pic_block_free(mono);

    /* A color-mode block shifts the pixels. The byte is ignored. */
    at = psd_file(file, 1, 1, 3, 8, 3, 0, 4);
    file[30] = 0xAB;
    file[at++] = 1;
    file[at++] = 2;
    file[at++] = 3;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "psd section pad opens");
    if (rgba != NULL) {
        expect(rgba[0] == 1 && rgba[1] == 2 && rgba[2] == 3 && rgba[3] == 255,
               "psd pad pixel");
        pic_rgba_free(rgba);
    }

    at = psd_file(file, 1, 1, 4, 8, 3, 0, 0);
    file[at++] = 10;
    file[at++] = 20;
    file[at++] = 30;
    file[at++] = 255;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "psd opaque alpha opens");
    if (rgba != NULL) {
        expect(rgba[0] == 10 && rgba[1] == 20 && rgba[2] == 30 && rgba[3] == 255,
               "psd opaque alpha");
        pic_rgba_free(rgba);
    }

    at = psd_file(file, 1, 1, 4, 8, 3, 0, 0);
    file[at++] = 10;
    file[at++] = 20;
    file[at++] = 30;
    file[at++] = 0;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "psd clear alpha opens");
    if (rgba != NULL) {
        expect(rgba[0] == 10 && rgba[1] == 20 && rgba[2] == 30 && rgba[3] == 0,
               "psd clear alpha stays");
        pic_over_white(rgba, w, h);
        expect(rgba[0] == 255 && rgba[1] == 255 && rgba[2] == 255 && rgba[3] == 255,
               "psd clear alpha on white");
        pic_rgba_free(rgba);
    }

    /* White-matted samples. Alpha 128 restores straight color. */
    at = psd_file(file, 1, 1, 4, 8, 3, 0, 0);
    file[at++] = 191;
    file[at++] = 160;
    file[at++] = 255;
    file[at++] = 128;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "psd matted alpha opens");
    if (rgba != NULL) {
        expect(rgba[0] == 127 && rgba[1] == 65 && rgba[2] == 255 && rgba[3] == 128,
               "psd white matte removed");
        pic_over_white(rgba, w, h);
        expect(rgba[0] == 191 && rgba[1] == 160 && rgba[2] == 255 && rgba[3] == 255,
               "psd matte composites on white");
        pic_rgba_free(rgba);
    }

    at = psd_file(file, 1, 1, 1, 8, 3, 0, 0);
    file[at++] = 80;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "psd one channel opens");
    if (rgba != NULL) {
        expect(rgba[0] == 80 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255,
               "psd missing channels are filled");
        pic_rgba_free(rgba);
    }

    at = psd_file(file, 1, 1, 5, 8, 3, 0, 0);
    file[at++] = 10;
    file[at++] = 20;
    file[at++] = 30;
    file[at++] = 255;
    file[at++] = 99;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "psd extra channel opens");
    if (rgba != NULL) {
        expect(rgba[0] == 10 && rgba[1] == 20 && rgba[2] == 30 && rgba[3] == 255,
               "psd extra channel is ignored");
        pic_rgba_free(rgba);
    }

    at = psd_file(file, 1, 1, 3, 16, 3, 0, 0);
    file[at++] = 0x12;
    file[at++] = 0x34;
    file[at++] = 0x00;
    file[at++] = 0x80;
    file[at++] = 0xFF;
    file[at++] = 0x01;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "psd 16-bit raw opens");
    if (rgba != NULL) {
        expect(rgba[0] == 0x12 && rgba[1] == 0x00 && rgba[2] == 0xFF && rgba[3] == 255,
               "psd 16-bit keeps the high byte");
        pic_rgba_free(rgba);
    }

    /* Repeat two pixels in each channel. Row counts sit in front. */
    at = psd_file(file, 2, 1, 3, 8, 3, 1, 0);
    memset(file + at, 0, 6);
    at += 6;
    file[at++] = 255;
    file[at++] = 200;
    file[at++] = 255;
    file[at++] = 10;
    file[at++] = 255;
    file[at++] = 20;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "psd rle opens");
    if (rgba != NULL) {
        expect(rgba[0] == 200 && rgba[1] == 10 && rgba[2] == 20 && rgba[3] == 255,
               "psd rle first");
        expect(rgba[4] == 200 && rgba[5] == 10 && rgba[6] == 20 && rgba[7] == 255,
               "psd rle second");
        pic_rgba_free(rgba);
    }

    at = psd_file(file, 1, 1, 3, 8, 3, 1, 4);
    memset(file + at, 0, 6);
    at += 6;
    file[at++] = 128;
    file[at++] = 0;
    file[at++] = 4;
    file[at++] = 0;
    file[at++] = 5;
    file[at++] = 0;
    file[at++] = 6;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "psd rle noop opens");
    if (rgba != NULL) {
        expect(rgba[0] == 4 && rgba[1] == 5 && rgba[2] == 6 && rgba[3] == 255,
               "psd rle noop then literal");
        pic_rgba_free(rgba);
    }

    at = psd_file(file, 1, 1, 3, 16, 3, 1, 0);
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "This picture uses a feature that is not supported.",
                "psd 16-bit rle");

    at = psd_file(file, 1, 1, 3, 16, 3, 1, 6);
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "This picture uses a feature that is not supported.",
                "psd 16-bit rle after a section");

    at = psd_file(file, 1, 1, 3, 8, 3, 0, 0);
    file[5] = 2;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "This picture uses a feature that is not supported.",
                "psd version 2");

    at = psd_file(file, 1, 1, 3, 8, 1, 0, 0);
    file[at++] = 1;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "This picture uses a feature that is not supported.",
                "psd grayscale");

    at = psd_file(file, 1, 1, 4, 8, 4, 0, 0);
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "This picture uses a feature that is not supported.",
                "psd cmyk");

    at = psd_file(file, 1, 1, 3, 32, 3, 0, 0);
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "This picture uses a feature that is not supported.",
                "psd 32-bit");

    at = psd_file(file, 1, 1, 17, 8, 3, 0, 0);
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "This picture uses a feature that is not supported.",
                "psd too many channels");

    at = psd_file(file, 1, 1, 3, 8, 3, 2, 0);
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "This picture uses a feature that is not supported.",
                "psd zip compression");

    at = psd_file(file, 1, 1, 3, 8, 3, 1, 0);
    memset(file + at, 0, 6);
    at += 6;
    file[at++] = 10;
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "The PSD data is damaged.", "psd bad rle");

    file[0] = 'X';
    rgba = NULL;
    rc = pic_decode(file, 40, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "It does not start with a PSD header.", "psd bad magic");

    memcpy(file, "8BPS", 4);
    rgba = NULL;
    rc = pic_decode(file, 4, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "It does not start with a PSD header.", "psd short header");

    memset(file, 0, 26);
    memcpy(file, "8BPS", 4);
    file[5] = 1;
    file[13] = 3;
    file[17] = 1;
    file[21] = 1;
    file[23] = 8;
    file[25] = 3;
    rgba = NULL;
    rc = pic_decode(file, 26, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "The PSD data is damaged.", "psd header without sections");

    at = psd_file(file, 16777217, 1, 3, 8, 3, 0, 0);
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect_fail(rc, rgba, "The picture is too large.", "psd huge width");

    at = psd_file(file, 16001, 1, 3, 8, 3, 0, 0);
    rgba = NULL;
    rc = pic_decode(file, at, PIC_FMT_PSD, &w, &h, &rgba);
    expect(rc == -2 && rgba == NULL
               && strcmp(pic_fail_text(), "The picture is too large.") == 0,
           "psd wider than the viewer");
}

static void
test_names(void)
{
    expect(pic_fmt_from_name("C:/PHOTO.PCD") == PIC_FMT_PCD, "pcd path");
    expect(pic_fmt_from_name("shot.pcd") == PIC_FMT_PCD, "pcd lower");
    expect(pic_fmt_from_name("a.PCX") == PIC_FMT_PCX, "pcx name");
    expect(pic_fmt_from_name("a.jpeg") == PIC_FMT_JPG, "jpeg name");
    expect(pic_fmt_from_name("a.tga") == PIC_FMT_TGA, "tga name");
    expect(pic_fmt_from_name("a.tif") == PIC_FMT_TIF, "tif lower");
    expect(pic_fmt_from_name("C:/SCAN.TIFF") == PIC_FMT_TIF, "tiff path");
    expect(pic_fmt_from_name("a.TiFf") == PIC_FMT_TIF, "tiff mixed");
    expect(pic_fmt_from_name("C:/PICS/SHOT.PIC") == PIC_FMT_PIC, "pic path");
    expect(pic_fmt_from_name("shot.pic") == PIC_FMT_PIC, "pic lower");
    expect(pic_fmt_from_name("a.Pic") == PIC_FMT_PIC, "pic mixed case");
    expect(pic_fmt_from_name("a.PICT") == 0, "pict is not pic");
    expect(pic_fmt_from_name("C:/ART/LOGO.PSD") == PIC_FMT_PSD, "psd path");
    expect(pic_fmt_from_name("logo.psd") == PIC_FMT_PSD, "psd lower");
    expect(pic_fmt_from_name("a.Psd") == PIC_FMT_PSD, "psd mixed case");
    expect(pic_fmt_from_name("a.PSB") == 0, "psb name is not psd");
    expect(pic_fmt_from_name("a.PSD1") == 0, "psd1 is not psd");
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
expect_pcd_rot(unsigned char *file, long n, int rotbyte, int ew, int eh, long off00,
               long off20, long off01, const char *tag)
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
    return px[0] == rgb[0] && px[1] == rgb[1] && px[2] == rgb[2] && px[3] == 255;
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
    expect_fail(rc, rgba, "It does not start with a Photo CD header.",
                "pcd magic at the wrong offset");

    file = (unsigned char *)malloc(3000);
    expect(file != NULL, "pcd short alloc");
    if (file != NULL) {
        memset(file, 0, 3000);
        memcpy(file + 2048, "PCD_IPI", 7);
        rgba = NULL;
        rc = pic_decode(file, 3000, PIC_FMT_PCD, &w, &h, &rgba);
        expect_fail(rc, rgba, "The Photo CD image is incomplete.",
                    "pcd truncated before the base");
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
        expect(rc == 0 && w == 768 && h == 512 && rgba != NULL, "pcd base opens");
        if (rgba != NULL) {
            expect_rgb(rgba, 30, 98, 119, "pcd ycc at (0,0)");
            expect_rgb(rgba + 8, 80, 80, 80, "pcd neutral chroma at x=2");
            expect_rgb(rgba + 768 * 4, 30, 98, 119, "pcd second row shares chroma");
            pic_rgba_free(rgba);
        }
        /* 90 degrees counter-clockwise, 512 wide.
         * (0,0)->(0,767), (2,0)->(0,765), (0,1)->(1,767). */
        expect_pcd_rot(file, n, 1, 512, 768, (767L * 512 + 0) * 4, (765L * 512 + 0) * 4,
                       (767L * 512 + 1) * 4, "pcd rot 1");
        /* 180 degrees, 768 wide.
         * (0,0)->(767,511), (2,0)->(765,511), (0,1)->(767,510). */
        expect_pcd_rot(file, n, 2, 768, 512, (511L * 768 + 767) * 4,
                       (511L * 768 + 765) * 4, (510L * 768 + 767) * 4, "pcd rot 2");
        /* 90 degrees clockwise, 512 wide.
         * (0,0)->(511,0), (2,0)->(511,2), (0,1)->(510,0). */
        expect_pcd_rot(file, n, 3, 512, 768, (0L * 512 + 511) * 4, (2L * 512 + 511) * 4,
                       (0L * 512 + 510) * 4, "pcd rot 3");
        /* 0x60 is the compression class. It must not change the turn. */
        expect_pcd_rot(file, n, 0x61, 512, 768, (767L * 512 + 0) * 4,
                       (765L * 512 + 0) * 4, (767L * 512 + 1) * 4, "pcd rot masked");
        file[2048] = 'X';
        rgba = NULL;
        rc = pic_decode(file, n, PIC_FMT_PCD, &w, &h, &rgba);
        expect_fail(rc, rgba, "It does not start with a Photo CD header.",
                    "pcd bad magic");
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
        expect_rgb(rgba + (100 * 768 + 100) * 4, 109, 77, 97, "example.pcd (100,100)");
        expect_rgb(rgba + (511 * 768 + 767) * 4, 94, 97, 46, "example.pcd (767,511)");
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
            expect(rgb_is(rgba + (767L * 512) * 4, tl), "example rot 1 bottom left");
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
            expect(rgb_is(rgba + (511L * 768) * 4, tr), "example rot 2 bottom left");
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
            expect(rgb_is(rgba + (767L * 512) * 4, br), "example rot 3 bottom left");
            expect(rgb_is(rgba + (767L * 512 + 511) * 4, tr),
                   "example rot 3 bottom right");
            pic_rgba_free(rgba);
        }
    }
    free(file);
}

/* Classic or BigTIFF, little-endian. Tags are sorted before writing.
 * A byte count above 4 is stored after the directory. StripOffsets
 * and TileOffsets are patched to the pixel bytes. */
typedef struct {
    unsigned char b[8192];
    int n;
} TBuf;

typedef struct {
    unsigned short tag;
    unsigned short type;
    unsigned long count;
    unsigned long val;
    const unsigned char *bytes;
    int nbytes;
} TTag;

static void
tput8(TBuf *t, unsigned char v)
{
    if (t->n < (int)sizeof(t->b)) {
        t->b[t->n] = v;
    }
    t->n++;
}

static void
tput16(TBuf *t, unsigned v)
{
    tput8(t, (unsigned char)(v & 255u));
    tput8(t, (unsigned char)((v >> 8) & 255u));
}

static void
tput32(TBuf *t, unsigned long v)
{
    tput8(t, (unsigned char)(v & 255ul));
    tput8(t, (unsigned char)((v >> 8) & 255ul));
    tput8(t, (unsigned char)((v >> 16) & 255ul));
    tput8(t, (unsigned char)((v >> 24) & 255ul));
}

static void
tpatch32(TBuf *t, int at, unsigned long v)
{
    if (at < 0 || at + 4 > t->n || at + 4 > (int)sizeof(t->b)) {
        return;
    }
    t->b[at] = (unsigned char)(v & 255ul);
    t->b[at + 1] = (unsigned char)((v >> 8) & 255ul);
    t->b[at + 2] = (unsigned char)((v >> 16) & 255ul);
    t->b[at + 3] = (unsigned char)((v >> 24) & 255ul);
}

static int
talign2(int n)
{
    return (n + 1) & ~1;
}

static void
tsort(TTag *tags, int n)
{
    int i, j;
    TTag tmp;

    for (i = 1; i < n; i++) {
        tmp = tags[i];
        j = i;
        while (j > 0 && tags[j - 1].tag > tmp.tag) {
            tags[j] = tags[j - 1];
            j--;
        }
        tags[j] = tmp;
    }
}

static int
toutline(const TTag *tag)
{
    int width;

    if (tag->bytes == NULL || tag->nbytes <= 0) {
        return 0;
    }
    if (tag->type == 3) {
        width = 2;
    } else if (tag->type == 4) {
        width = 4;
    } else {
        width = 1;
    }
    return (unsigned long)tag->nbytes > 4ul
           || (unsigned long)tag->nbytes > (unsigned long)width * tag->count
           || width * (int)tag->count > 4;
}

/* Writes one directory at the current offset and the pixel bytes
 * after it. *next_at receives the next-IFD field. big is BigTIFF. */
static int
twrite_page(TBuf *t, int big, TTag *tags, int ntags, const unsigned char *pix,
            int pix_n, int *next_at)
{
    int i, at, strip_at, nbytes, fit;
    unsigned long count;

    tsort(tags, ntags);
    if (talign2(t->n) != t->n) {
        tput8(t, 0);
    }
    strip_at = -1;
    if (!big) {
        tput16(t, (unsigned)ntags);
    } else {
        tput32(t, (unsigned long)ntags);
        tput32(t, 0);
    }
    for (i = 0; i < ntags; i++) {
        tput16(t, tags[i].tag);
        tput16(t, tags[i].type);
        count = tags[i].count;
        if (!big) {
            tput32(t, count);
            at = t->n;
            if (tags[i].tag == 273 || tags[i].tag == 324) {
                strip_at = at;
            }
            if (!toutline(&tags[i])) {
                if (tags[i].bytes != NULL && tags[i].nbytes > 0) {
                    int k;
                    for (k = 0; k < 4; k++) {
                        tput8(t, (k < tags[i].nbytes) ? tags[i].bytes[k] : 0);
                    }
                } else if (tags[i].type == 4) {
                    tput32(t, tags[i].val);
                } else {
                    tput16(t, (unsigned)tags[i].val);
                    tput16(t, 0);
                }
            } else {
                tput32(t, 0);
                tags[i].val = (unsigned long)at;
            }
        } else {
            tput32(t, count);
            tput32(t, 0);
            at = t->n;
            if (tags[i].tag == 273 || tags[i].tag == 324) {
                strip_at = at;
            }
            if (!toutline(&tags[i])) {
                if (tags[i].bytes != NULL && tags[i].nbytes > 0) {
                    int k;
                    for (k = 0; k < 8; k++) {
                        tput8(t, (k < tags[i].nbytes) ? tags[i].bytes[k] : 0);
                    }
                } else if (tags[i].type == 4) {
                    tput32(t, tags[i].val);
                    tput32(t, 0);
                } else {
                    tput16(t, (unsigned)tags[i].val);
                    tput16(t, 0);
                    tput32(t, 0);
                }
            } else {
                tput32(t, 0);
                tput32(t, 0);
                tags[i].val = (unsigned long)at;
            }
        }
    }
    *next_at = t->n;
    if (!big) {
        tput32(t, 0);
    } else {
        tput32(t, 0);
        tput32(t, 0);
    }
    for (i = 0; i < ntags; i++) {
        if (!toutline(&tags[i])) {
            continue;
        }
        while (t->n < (int)sizeof(t->b) && (t->n & 1) != 0) {
            tput8(t, 0);
        }
        at = t->n;
        for (nbytes = 0; nbytes < tags[i].nbytes; nbytes++) {
            tput8(t, tags[i].bytes[nbytes]);
        }
        if (!big) {
            tpatch32(t, (int)tags[i].val, (unsigned long)at);
        } else {
            tpatch32(t, (int)tags[i].val, (unsigned long)at);
        }
    }
    while (t->n < (int)sizeof(t->b) && (t->n & 1) != 0) {
        tput8(t, 0);
    }
    at = t->n;
    for (i = 0; i < pix_n; i++) {
        tput8(t, pix[i]);
    }
    if (strip_at >= 0) {
        tpatch32(t, strip_at, (unsigned long)at);
    }
    fit = t->n <= (int)sizeof(t->b);
    return fit;
}

static void
tshort(TTag *tag, unsigned short id, unsigned val)
{
    tag->tag = id;
    tag->type = 3;
    tag->count = 1;
    tag->val = val;
    tag->bytes = NULL;
    tag->nbytes = 0;
}

static void
tlong(TTag *tag, unsigned short id, unsigned long val)
{
    tag->tag = id;
    tag->type = 4;
    tag->count = 1;
    tag->val = val;
    tag->bytes = NULL;
    tag->nbytes = 0;
}

static void
tbytes(TTag *tag, unsigned short id, unsigned short type, unsigned long count,
       const unsigned char *bytes, int n)
{
    tag->tag = id;
    tag->type = type;
    tag->count = count;
    tag->val = 0;
    tag->bytes = bytes;
    tag->nbytes = n;
}

static void
tiff_header(TBuf *t, int big)
{
    t->n = 0;
    tput8(t, 'I');
    tput8(t, 'I');
    if (!big) {
        tput16(t, 42);
        tput32(t, 8);
        return;
    }
    tput16(t, 43);
    tput16(t, 8);
    tput16(t, 0);
    tput32(t, 16);
    tput32(t, 0);
}

static int
px_ok(const unsigned char *p, int r, int g, int b, int a)
{
    return p != NULL && p[0] == (unsigned char)r && p[1] == (unsigned char)g
           && p[2] == (unsigned char)b && p[3] == (unsigned char)a;
}

static void
put_f32(unsigned char *p, float v)
{
    memcpy(p, &v, 4);
}

static void
reverse_bytes(unsigned char *p, int n)
{
    int i;
    unsigned char tmp;

    for (i = 0; i < n / 2; i++) {
        tmp = p[i];
        p[i] = p[n - i - 1];
        p[n - i - 1] = tmp;
    }
}

static void
test_tiff_metadata(void)
{
    TBuf file;
    TTag tags[8];
    unsigned char pix[8] = {0};
    unsigned char bps[6] = {8, 0, 8, 0, 8, 0};
    int next, ntags, i, at;

    ntags = 0;
    tlong(&tags[ntags++], 256, 1234);
    tshort(&tags[ntags++], 257, 567);
    tshort(&tags[ntags++], 258, 8);
    tshort(&tags[ntags++], 277, 3);
    tshort(&tags[ntags++], 262, 2);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 8, &next), "TIFF metadata fits");
    expect_metadata(file.b, file.n, PIC_FMT_TIF, 1234, 567, 24, 0, "TIFF RGB depth");
    /* Convert this inline-value directory to big endian. */
    file.b[0] = file.b[1] = 'M';
    reverse_bytes(file.b + 2, 2);
    reverse_bytes(file.b + 4, 4);
    reverse_bytes(file.b + 8, 2);
    for (i = 0; i < ntags; i++) {
        at = 10 + 12 * i;
        reverse_bytes(file.b + at + 8, file.b[at + 2] == 3 ? 2 : 4);
        reverse_bytes(file.b + at, 2);
        reverse_bytes(file.b + at + 2, 2);
        reverse_bytes(file.b + at + 4, 4);
    }
    expect_metadata(file.b, file.n, PIC_FMT_TIF, 1234, 567, 24, 0, "big endian TIFF");
    expect_metadata(file.b, 12, PIC_FMT_TIF, 0, 0, 0, 0, "truncated TIFF IFD");

    /* twrite_page sorts tags: bits is index 2 and photometric index 3. */
    tshort(&tags[3], 262, 3);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 8, &next), "palette TIFF fits");
    expect_metadata(file.b, file.n, PIC_FMT_TIF, 1234, 567, 8, 1, "TIFF palette label");
    tshort(&tags[3], 262, 2);
    tbytes(&tags[2], 258, 3, 3, bps, sizeof(bps));
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 8, &next), "TIFF samples fit");
    expect_metadata(file.b, file.n, PIC_FMT_TIF, 1234, 567, 24, 0,
                    "indirect TIFF BitsPerSample array");
    tiff_header(&file, 1);
    expect(twrite_page(&file, 1, tags, ntags, pix, 8, &next), "BigTIFF samples fit");
    /* The classic fixture writer spills six-byte arrays; BigTIFF
     * stores this array inline in its eight-byte value field. */
    memcpy(file.b + 24 + 2 * 20 + 12, bps, sizeof(bps));
    expect_metadata(file.b, file.n, PIC_FMT_TIF, 1234, 567, 24, 0,
                    "BigTIFF inline sample array");
    bps[2] = 16;
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 8, &next), "mixed TIFF samples fit");
    expect_metadata(file.b, file.n, PIC_FMT_TIF, 1234, 567, 0, 0,
                    "unequal TIFF samples leave depth unknown");
}

static void
expect_tiff_view(const TBuf *file, int packed)
{
    unsigned char *rgba, *view, *mono;
    int w, h, vw, vh, rc;
    unsigned long i, n;

    rgba = view = mono = NULL;
    rc = pic_decode(file->b, file->n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "reference TIFF decodes");
    if (rc != 0 || rgba == NULL) return;
    rc = pic_decode_view(file->b, file->n, PIC_FMT_TIF, &vw, &vh, &view, &mono);
    expect(rc == 0 && vw == w && vh == h, "viewer TIFF dimensions match");
    expect(packed ? (mono != NULL && view == NULL) : (mono == NULL && view != NULL),
           "viewer TIFF uses expected storage");
    if (rc == 0 && vw == w && vh == h) {
        n = (unsigned long)w * (unsigned long)h;
        if (mono != NULL) {
            for (i = 0; i < n; i++) {
                int c = (mono[i >> 3] & (0x80u >> (i & 7ul))) ? 255 : 0;
                if (!px_ok(rgba + i * 4ul, c, c, c, 255)) break;
            }
            expect(i == n, "packed TIFF pixels match RGBA reference");
            if ((n & 7ul) != 0) {
                expect((mono[n >> 3] & (0xffu >> (n & 7ul))) == 0,
                       "packed TIFF final padding is clear");
            }
        } else if (view != NULL) {
            expect(memcmp(view, rgba, (size_t)n * 4) == 0,
                   "viewer TIFF fallback preserves RGBA including alpha");
        }
    }
    pic_rgba_free(rgba);
    pic_rgba_free(view);
    pic_block_free(mono);
}

static void
test_tiff_mono(void)
{
    TBuf file;
    TTag tags[16];
    unsigned char pix[32], *rgba, *mono;
    int width, orient, photo, fill, big, ntags, next, x, y, i, w, h, rc, pix_at;
    unsigned char v;
    static const unsigned char offsets[12] = {0};
    static const unsigned char counts[12] = {2, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0};
    static const unsigned char g4[] = {0x26, 0xa8, 0xba, 0x23, 0xa2, 0xe8, 0x8e,
                                       0x81, 0x04, 0xac, 0x26, 0x82, 0x09, 0xa0,
                                       0x82, 0x6a, 0x90, 0x41, 0x34, 0x10, 0x4d,
                                       0x04, 0x13, 0x80, 0x08, 0x00, 0x80};

    /* Odd and aligned widths, both photometrics and bit orders, all
     * orientations (5..8 use RGBA), classic TIFF and BigTIFF. */
    for (big = 0; big < 2; big++) {
        for (width = 3; width <= 16; width += (width == 3 ? 5 : 8)) {
            for (photo = 0; photo < 2; photo++) {
                for (fill = 1; fill <= 2; fill++) {
                    for (orient = 1; orient <= 8; orient++) {
                        memset(pix, 0, sizeof(pix));
                        for (y = 0; y < 3; y++) {
                            for (x = 0; x < width; x++) {
                                if (((x * 7 + y * 3) % 5) < 2) {
                                    pix[y * ((width + 7) / 8) + x / 8] |=
                                        fill == 1 ? (0x80u >> (x & 7))
                                                  : (1u << (x & 7));
                                }
                            }
                        }
                        ntags = 0;
                        tshort(&tags[ntags++], 256, width);
                        tshort(&tags[ntags++], 257, 3);
                        tshort(&tags[ntags++], 258, 1);
                        tshort(&tags[ntags++], 259, 1);
                        tshort(&tags[ntags++], 262, photo);
                        tshort(&tags[ntags++], 266, fill);
                        tlong(&tags[ntags++], 273, 0);
                        tshort(&tags[ntags++], 274, orient);
                        tshort(&tags[ntags++], 277, 1);
                        tlong(&tags[ntags++], 278, 3);
                        tlong(&tags[ntags++], 279, ((width + 7) / 8) * 3);
                        tiff_header(&file, big);
                        expect(twrite_page(&file, big, tags, ntags, pix,
                                           ((width + 7) / 8) * 3, &next),
                               "mono fixture fits");
                        expect_tiff_view(&file, orient <= 4);
                    }
                }
            }
        }
    }
    /* Group 4, 16x3, the same asymmetric pattern used above. */
    for (fill = 1; fill <= 2; fill++) {
        memcpy(pix, g4, sizeof(g4));
        if (fill == 2) {
            for (i = 0; i < (int)sizeof(g4); i++) {
                v = pix[i];
                pix[i] = 0;
                for (x = 0; x < 8; x++) {
                    pix[i] = (unsigned char)((pix[i] << 1) | (v & 1));
                    v >>= 1;
                }
            }
        }
        ntags = 0;
        tshort(&tags[ntags++], 256, 16);
        tshort(&tags[ntags++], 257, 3);
        tshort(&tags[ntags++], 258, 1);
        tshort(&tags[ntags++], 259, 4);
        tshort(&tags[ntags++], 262, 1);
        tshort(&tags[ntags++], 266, fill);
        tlong(&tags[ntags++], 273, 0);
        tshort(&tags[ntags++], 277, 1);
        tlong(&tags[ntags++], 278, 3);
        tlong(&tags[ntags++], 279, sizeof(g4));
        tiff_header(&file, 0);
        expect(twrite_page(&file, 0, tags, ntags, pix, sizeof(g4), &next),
               "G4 fixture fits");
        expect_tiff_view(&file, 1);
        rgba = mono = NULL;
        capture_log = 1;
        captured_log[0] = '\0';
        rc = pic_decode_view(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba, &mono);
        expect(strstr(captured_log, "tiff mono decode begin direct=1") != NULL
                   && strstr(captured_log, "tiff mono decode result=0 bytes=6") != NULL
                   && strstr(captured_log, "tiff raster allocate") == NULL
                   && strstr(captured_log, "tiff normalize") == NULL,
               "packed TIFF logs direct decoding without an RGBA raster");
        capture_log = 0;
        expect(rc == 0 && mono != NULL && rgba == NULL, "G4 opens packed");
        if (mono != NULL) {
            for (y = 0; y < 3; y++) {
                for (x = 0; x < 16; x++) {
                    expect(!!(mono[y * 2 + x / 8] & (0x80u >> (x & 7)))
                               == (((x * 7 + y * 3) % 5) < 2),
                           "G4 known pixel");
                }
            }
        }
        pic_rgba_free(rgba);
        pic_block_free(mono);
    }
    /* A strip with no pixels must fail without publishing buffers. */
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 0, &next),
           "damaged G4 fixture fits");
    rgba = mono = NULL;
    rc = pic_decode_view(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba, &mono);
    expect(rc < 0 && rgba == NULL && mono == NULL && w == 0 && h == 0,
           "damaged packed TIFF releases buffers");

    /* Three separate strips exercise sequential scanline transitions. */
    ntags = 0;
    tshort(&tags[ntags++], 256, 16);
    tshort(&tags[ntags++], 257, 3);
    tshort(&tags[ntags++], 258, 1);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 0);
    tbytes(&tags[ntags++], 273, 4, 3, offsets, sizeof(offsets));
    tshort(&tags[ntags++], 277, 1);
    tlong(&tags[ntags++], 278, 1);
    tbytes(&tags[ntags++], 279, 4, 3, counts, sizeof(counts));
    pix[0] = 0x31;
    pix[1] = 0xA2;
    pix[2] = 0xE1;
    pix[3] = 0x42;
    pix[4] = 0x77;
    pix[5] = 0x03;
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 6, &next),
           "multi-strip fixture fits");
    pix_at = file.n - 6;
    for (i = 0; i < ntags; i++) {
        if (tags[i].tag == 273) {
            tpatch32(&file, 10 + i * 12 + 8, (unsigned long)file.n);
            for (y = 0; y < 3; y++) {
                tput32(&file, (unsigned long)pix_at + y * 2);
            }
            break;
        }
    }
    expect_tiff_view(&file, 1);
}

static void
test_tiff(void)
{
    TBuf file;
    TTag tags[16];
    unsigned char *rgba;
    unsigned char pix[256];
    unsigned char bps[8];
    unsigned char pack[8];
    unsigned char deflate[16];
    unsigned short cmap[768];
    unsigned char cmapb[1536];
    int w, h, rc, next, i, ntags;
    static const unsigned char deflate_rgb[] = {120, 156, 251, 207, 192, 192, 192,
                                                240, 31,  0,   6,   255, 1,   255};

    rgba = NULL;
    rc = pic_decode((const unsigned char *)"II", 2, PIC_FMT_TIF, &w, &h, &rgba);
    expect_fail(rc, rgba, "It is not a TIFF file.", "short tiff is rejected");
    rgba = NULL;
    capture_log = 1;
    captured_log[0] = '\0';
    rc = pic_decode((const unsigned char *)"NOTATIFF", 8, PIC_FMT_TIF, &w, &h, &rgba);
    expect_fail(rc, rgba, "It is not a TIFF file.", "bad tiff header is rejected");
    expect(strstr(captured_log, "tiff header result=failed") != NULL
               && strstr(captured_log,
                         "tiff decode result=-1 error=It is not a TIFF file.")
                      != NULL,
           "failed TIFF logs its stage and reason");
    capture_log = 0;

    /* Uncompressed gray, 2x1. */
    memset(pix, 0, sizeof(pix));
    pix[0] = 0x10;
    pix[1] = 0xE0;
    ntags = 0;
    tshort(&tags[ntags++], 256, 2);
    tshort(&tags[ntags++], 257, 1);
    tshort(&tags[ntags++], 258, 8);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 1);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 1);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 2);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 2, &next), "gray fits");
    expect_tiff_view(&file, 0);
    rgba = NULL;
    capture_log = 1;
    captured_log[0] = '\0';
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(strstr(captured_log, "width=2 height=1 compression=1 bits=8 samples=1")
                   != NULL
               && strstr(captured_log, "tiff raster allocate result=ok bytes=8") != NULL
               && strstr(captured_log, "tiff rgba decode result=ok") != NULL
               && strstr(captured_log, "tiff normalize result=ok") != NULL
               && strstr(captured_log, "tiff decode result=0 error=none") != NULL,
           "TIFF logs size, allocation, decode and normalization stages");
    capture_log = 0;
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "gray tiff opens");
    expect(pic_fail_text()[0] == '\0', "opened tiff has no failure line");
    if (rgba != NULL) {
        expect(px_ok(rgba, 0x10, 0x10, 0x10, 255), "gray low");
        expect(px_ok(rgba + 4, 0xE0, 0xE0, 0xE0, 255), "gray high");
        pic_rgba_free(rgba);
    }

    /* 8-bit palette. Index 1 is red, index 0 is black. */
    memset(cmap, 0, sizeof(cmap));
    cmap[1] = 65535;
    for (i = 0; i < 768; i++) {
        cmapb[i * 2] = (unsigned char)(cmap[i] & 255);
        cmapb[i * 2 + 1] = (unsigned char)((cmap[i] >> 8) & 255);
    }
    pix[0] = 1;
    pix[1] = 0;
    ntags = 0;
    tshort(&tags[ntags++], 256, 2);
    tshort(&tags[ntags++], 257, 1);
    tshort(&tags[ntags++], 258, 8);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 3);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 1);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 2);
    tbytes(&tags[ntags++], 320, 3, 768, cmapb, 1536);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 2, &next), "palette fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "palette tiff opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 255), "palette red");
        expect(px_ok(rgba + 4, 0, 0, 0, 255), "palette black");
        pic_rgba_free(rgba);
    }

    /* PackBits RGB, one literal row: red then green. */
    pack[0] = 5;
    pack[1] = 255;
    pack[2] = 0;
    pack[3] = 0;
    pack[4] = 0;
    pack[5] = 255;
    pack[6] = 0;
    bps[0] = 8;
    bps[1] = 0;
    bps[2] = 8;
    bps[3] = 0;
    bps[4] = 8;
    bps[5] = 0;
    ntags = 0;
    tshort(&tags[ntags++], 256, 2);
    tshort(&tags[ntags++], 257, 1);
    tbytes(&tags[ntags++], 258, 3, 3, bps, 6);
    tshort(&tags[ntags++], 259, 32773);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 3);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 7);
    tshort(&tags[ntags++], 284, 1);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pack, 7, &next), "packbits fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "packbits tiff opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 255), "packbits red");
        expect(px_ok(rgba + 4, 0, 255, 0, 255), "packbits green");
        pic_rgba_free(rgba);
    }

    /* Deflate RGB: red then blue. Compression 8. */
    memcpy(deflate, deflate_rgb, sizeof(deflate_rgb));
    ntags = 0;
    tshort(&tags[ntags++], 256, 2);
    tshort(&tags[ntags++], 257, 1);
    tbytes(&tags[ntags++], 258, 3, 3, bps, 6);
    tshort(&tags[ntags++], 259, 8);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 3);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, (unsigned long)sizeof(deflate_rgb));
    tshort(&tags[ntags++], 284, 1);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, deflate, (int)sizeof(deflate_rgb), &next),
           "deflate fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "deflate tiff opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 255), "deflate red");
        expect(px_ok(rgba + 4, 0, 0, 255, 255), "deflate blue");
        pic_rgba_free(rgba);
    }

    /* Stored bottom-up (orientation 4). File row 0 is blue, the
     * visual top is red. */
    pix[0] = 0;
    pix[1] = 0;
    pix[2] = 255;
    pix[3] = 255;
    pix[4] = 0;
    pix[5] = 0;
    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 2);
    tbytes(&tags[ntags++], 258, 3, 3, bps, 6);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 274, 4);
    tshort(&tags[ntags++], 277, 3);
    tshort(&tags[ntags++], 278, 2);
    tlong(&tags[ntags++], 279, 6);
    tshort(&tags[ntags++], 284, 1);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 6, &next), "orient fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 2 && rgba != NULL, "bottom-up tiff opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 255), "bottom-up top is red");
        expect(px_ok(rgba + 4, 0, 0, 255, 255), "bottom-up bottom is blue");
        pic_rgba_free(rgba);
    }

    /* Two pages. The second page is green and is not shown. */
    pix[0] = 255;
    pix[1] = 0;
    pix[2] = 0;
    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 1);
    tbytes(&tags[ntags++], 258, 3, 3, bps, 6);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 3);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 3);
    tshort(&tags[ntags++], 284, 1);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 3, &next), "page1 fits");
    pix[0] = 0;
    pix[1] = 255;
    pix[2] = 0;
    if ((file.n & 1) != 0) {
        tput8(&file, 0);
    }
    tpatch32(&file, next, (unsigned long)file.n);
    expect(twrite_page(&file, 0, tags, ntags, pix, 3, &next), "page2 fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "first page opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 255), "second page is ignored");
        pic_rgba_free(rgba);
    }

    /* One 16x16 gray tile. The first pixel is 0x40. */
    memset(pix, 0, 256);
    pix[0] = 0x40;
    ntags = 0;
    tshort(&tags[ntags++], 256, 16);
    tshort(&tags[ntags++], 257, 16);
    tshort(&tags[ntags++], 258, 8);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 1);
    tshort(&tags[ntags++], 277, 1);
    tshort(&tags[ntags++], 322, 16);
    tshort(&tags[ntags++], 323, 16);
    tlong(&tags[ntags++], 324, 0);
    tlong(&tags[ntags++], 325, 256);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 256, &next), "tile fits");
    expect_tiff_view(&file, 0);
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 16 && h == 16 && rgba != NULL, "tiled tiff opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 0x40, 0x40, 0x40, 255), "tile first pixel");
        expect(px_ok(rgba + 4, 0, 0, 0, 255), "tile second pixel");
        pic_rgba_free(rgba);
    }

    /* Straight alpha is restored from libtiff's premultiplied raster. */
    pix[0] = 200;
    pix[1] = 20;
    pix[2] = 30;
    pix[3] = 128;
    bps[6] = 8;
    bps[7] = 0;
    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 1);
    tbytes(&tags[ntags++], 258, 3, 4, bps, 8);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 4);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 4);
    tshort(&tags[ntags++], 284, 1);
    tshort(&tags[ntags++], 338, 2);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 4, &next), "alpha fits");
    expect_tiff_view(&file, 0);
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "alpha tiff opens");
    if (rgba != NULL) {
        expect(rgba[3] == 128, "alpha channel kept");
        expect(rgba[0] >= 199 && rgba[0] <= 201, "alpha red unpremultiplied");
        expect(rgba[1] >= 19 && rgba[1] <= 21, "alpha green unpremultiplied");
        expect(rgba[2] >= 29 && rgba[2] <= 31, "alpha blue unpremultiplied");
        pic_rgba_free(rgba);
    }

    /* BigTIFF, same gray pixels as the classic file. */
    pix[0] = 0x10;
    pix[1] = 0xE0;
    ntags = 0;
    tshort(&tags[ntags++], 256, 2);
    tshort(&tags[ntags++], 257, 1);
    tshort(&tags[ntags++], 258, 8);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 1);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 1);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 2);
    tiff_header(&file, 1);
    expect(twrite_page(&file, 1, tags, ntags, pix, 2, &next), "bigtiff fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && h == 1 && rgba != NULL, "bigtiff opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 0x10, 0x10, 0x10, 255), "bigtiff low");
        expect(px_ok(rgba + 4, 0xE0, 0xE0, 0xE0, 255), "bigtiff high");
        pic_rgba_free(rgba);
    }

    /* JPEG in TIFF stays out. */
    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 1);
    tshort(&tags[ntags++], 258, 8);
    tshort(&tags[ntags++], 259, 7);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 3);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 4);
    pix[0] = 0;
    pix[1] = 0;
    pix[2] = 0;
    pix[3] = 0;
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 4, &next), "jpeg-tiff fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect_fail(rc, rgba, "This compression is not supported.",
                "jpeg in tiff is rejected");

    /* 32-bit float gray. 1.0 is white, 0..1 scales to 8-bit. */
    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 1);
    tshort(&tags[ntags++], 258, 32);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 1);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 1);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 4);
    tshort(&tags[ntags++], 339, 3);
    put_f32(pix, 1.f);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 4, &next), "float fits");
    expect_tiff_view(&file, 0);
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 1 && rgba != NULL, "float gray opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 255, 255, 255), "float 1 is white");
        expect(pic_fail_text()[0] == '\0', "opened float has no failure line");
        pic_rgba_free(rgba);
    }

    /* Values outside 0..1 clamp. */
    ntags = 0;
    tshort(&tags[ntags++], 256, 2);
    tshort(&tags[ntags++], 257, 1);
    tshort(&tags[ntags++], 258, 32);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 1);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 1);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 8);
    tshort(&tags[ntags++], 339, 3);
    put_f32(pix, 2.f);
    put_f32(pix + 4, -1.f);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 8, &next), "clamp fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && rgba != NULL, "float clamp opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 255, 255, 255), "float above 1 clamps");
        expect(px_ok(rgba + 4, 0, 0, 0, 255), "float below 0 clamps");
        pic_rgba_free(rgba);
    }

    /* White is zero. */
    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 1);
    tshort(&tags[ntags++], 258, 32);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 0);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 1);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 4);
    tshort(&tags[ntags++], 339, 3);
    put_f32(pix, 0.f);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 4, &next), "white0 fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "float miniswhite opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 255, 255, 255), "float white-is-zero");
        pic_rgba_free(rgba);
    }

    /* RGB, then unassociated and associated alpha. */
    bps[0] = 32;
    bps[1] = 0;
    bps[2] = 32;
    bps[3] = 0;
    bps[4] = 32;
    bps[5] = 0;
    bps[6] = 32;
    bps[7] = 0;
    ntags = 0;
    tshort(&tags[ntags++], 256, 2);
    tshort(&tags[ntags++], 257, 1);
    tbytes(&tags[ntags++], 258, 3, 3, bps, 6);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 3);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 24);
    tshort(&tags[ntags++], 339, 3);
    put_f32(pix, 1.f);
    put_f32(pix + 4, 0.f);
    put_f32(pix + 8, 0.f);
    put_f32(pix + 12, 0.f);
    put_f32(pix + 16, 0.f);
    put_f32(pix + 20, 1.f);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 24, &next), "float rgb fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 2 && rgba != NULL, "float rgb opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 255), "float red");
        expect(px_ok(rgba + 4, 0, 0, 255, 255), "float blue");
        pic_rgba_free(rgba);
    }

    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 1);
    tbytes(&tags[ntags++], 258, 3, 4, bps, 8);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 4);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 16);
    tshort(&tags[ntags++], 338, 2);
    tshort(&tags[ntags++], 339, 3);
    put_f32(pix, 1.f);
    put_f32(pix + 4, 0.f);
    put_f32(pix + 8, 0.f);
    put_f32(pix + 12, 0.5f);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 16, &next), "float straight fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "float straight alpha opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 128), "float straight alpha");
        pic_rgba_free(rgba);
    }

    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 1);
    tbytes(&tags[ntags++], 258, 3, 4, bps, 8);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 4);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 16);
    tshort(&tags[ntags++], 338, 1);
    tshort(&tags[ntags++], 339, 3);
    put_f32(pix, 0.5f);
    put_f32(pix + 4, 0.f);
    put_f32(pix + 8, 0.f);
    put_f32(pix + 12, 0.5f);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 16, &next), "float premul fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && rgba != NULL, "float associated alpha opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 128), "float associated alpha");
        pic_rgba_free(rgba);
    }

    /* Stored bottom-up. File row 0 is blue, the visual top is red. */
    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 2);
    tbytes(&tags[ntags++], 258, 3, 3, bps, 6);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 2);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 274, 4);
    tshort(&tags[ntags++], 277, 3);
    tshort(&tags[ntags++], 278, 2);
    tlong(&tags[ntags++], 279, 24);
    tshort(&tags[ntags++], 339, 3);
    put_f32(pix, 0.f);
    put_f32(pix + 4, 0.f);
    put_f32(pix + 8, 1.f);
    put_f32(pix + 12, 1.f);
    put_f32(pix + 16, 0.f);
    put_f32(pix + 20, 0.f);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 24, &next), "float orient fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect(rc == 0 && w == 1 && h == 2 && rgba != NULL, "float bottom-up opens");
    if (rgba != NULL) {
        expect(px_ok(rgba, 255, 0, 0, 255), "float bottom-up top is red");
        expect(px_ok(rgba + 4, 0, 0, 255, 255), "float bottom-up bottom is blue");
        pic_rgba_free(rgba);
    }

    /* One 16x16 float tile. The first sample is 0.5. */
    {
        unsigned char tile[1024];
        memset(tile, 0, sizeof(tile));
        put_f32(tile, 0.5f);
        ntags = 0;
        tshort(&tags[ntags++], 256, 16);
        tshort(&tags[ntags++], 257, 16);
        tshort(&tags[ntags++], 258, 32);
        tshort(&tags[ntags++], 259, 1);
        tshort(&tags[ntags++], 262, 1);
        tshort(&tags[ntags++], 277, 1);
        tshort(&tags[ntags++], 322, 16);
        tshort(&tags[ntags++], 323, 16);
        tlong(&tags[ntags++], 324, 0);
        tlong(&tags[ntags++], 325, 1024);
        tshort(&tags[ntags++], 339, 3);
        tiff_header(&file, 0);
        expect(twrite_page(&file, 0, tags, ntags, tile, 1024, &next),
               "float tile fits");
        rgba = NULL;
        rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
        expect(rc == 0 && w == 16 && h == 16 && rgba != NULL, "float tile opens");
        if (rgba != NULL) {
            expect(px_ok(rgba, 128, 128, 128, 255), "float tile half");
            expect(px_ok(rgba + 4, 0, 0, 0, 255), "float tile second pixel");
            pic_rgba_free(rgba);
        }
    }

    /* 32-bit integer, no sample-format tag. */
    ntags = 0;
    tshort(&tags[ntags++], 256, 1);
    tshort(&tags[ntags++], 257, 1);
    tshort(&tags[ntags++], 258, 32);
    tshort(&tags[ntags++], 259, 1);
    tshort(&tags[ntags++], 262, 1);
    tlong(&tags[ntags++], 273, 0);
    tshort(&tags[ntags++], 277, 1);
    tshort(&tags[ntags++], 278, 1);
    tlong(&tags[ntags++], 279, 4);
    tiff_header(&file, 0);
    expect(twrite_page(&file, 0, tags, ntags, pix, 4, &next), "32-bit fits");
    rgba = NULL;
    rc = pic_decode(file.b, file.n, PIC_FMT_TIF, &w, &h, &rgba);
    expect_fail(rc, rgba, "This TIFF uses 32-bit samples.",
                "32-bit integer tiff is rejected");
}

static void
test_mono(void)
{
    unsigned char rgba[3 * 5 * 4], *bits;
    int i, rc;

    /* Odd-width rows cross byte boundaries; the last byte is partial. */
    for (i = 0; i < 15; i++) {
        memset(rgba + i * 4, (i & 1) ? 255 : 0, 3);
        rgba[i * 4 + 3] = 255;
    }
    rc = pic_pack_mono(rgba, 3, 5, &bits);
    expect(rc == 1 && bits != NULL, "opaque monochrome packs");
    if (bits != NULL) {
        expect(bits[0] == 0x55 && bits[1] == 0x54,
               "monochrome row boundaries and final padding");
    }
    pic_block_free(bits);
    rgba[0] = 1;
    expect(pic_pack_mono(rgba, 3, 5, &bits) == 0 && bits == NULL,
           "color image does not pack");
    rgba[0] = 0;
    rgba[3] = 0;
    expect(pic_pack_mono(rgba, 3, 5, &bits) == 0 && bits == NULL,
           "transparent image does not pack before compositing");
    pic_over_white(rgba, 3, 5);
    expect(pic_pack_mono(rgba, 3, 5, &bits) == 1,
           "transparent black packs as white after compositing");
    if (bits != NULL) {
        expect(bits[0] == 0xD5, "composited white bit");
    }
    pic_block_free(bits);
    expect(pic_pack_mono(rgba, 0, 5, &bits) == -1 && bits == NULL,
           "invalid monochrome dimensions");
}

/* Optional local calendar photo. Confirms a progressive file takes the
 * same pixels through the plane path as through the full raster. */
#ifndef __DJGPP__
static int full_disk, stores;
static FILE *backing[4];

static unsigned long backing_bytes;
static int fail_read;

size_t __real_fread(void *data, size_t size, size_t count, FILE *fp);
size_t __wrap_fread(void *data, size_t size, size_t count, FILE *fp);

size_t
__wrap_fread(void *data, size_t size, size_t count, FILE *fp)
{
    int i;

    for (i = 0; i < stores; i++) {
        if (fp == backing[i]) {
            if (fail_read) return 0;
            backing_bytes += size * count;
            break;
        }
    }
    return __real_fread(data, size, count, fp);
}

FILE *__real_tmpfile(void);
FILE *__wrap_tmpfile(void);
int __real_fclose(FILE *fp);
int __wrap_fclose(FILE *fp);

FILE *
__wrap_tmpfile(void)
{
    FILE *fp;

    fp = full_disk ? fopen("/dev/full", "wb+") : __real_tmpfile();
    if (fp && stores < 4) {
        backing[stores++] = fp;
    }
    return fp;
}

int
__wrap_fclose(FILE *fp)
{
    int i;

    for (i = 0; i < stores; i++) {
        if (fp == backing[i]) {
            backing[i] = backing[--stores];
            break;
        }
    }
    return __real_fclose(fp);
}

static unsigned long
jpeg_clock(void)
{
    return PIC_LOAD_SHOW_MS + 1;
}

static void
cancel_jpeg(const PicLoadSnap *snap, int redraw, void *ctx)
{
    (void)redraw;
    (void)ctx;
    if (snap->cancelable && stores) {
        pic_load_cancel();
    }
}

static void
check_region(const PicCodec *codec, void *session, int scale, RowGrab *ref, int x,
             int y, int w, int h)
{
    RowGrab crop = {0};
    int i, rc;

    rc = codec->jpeg_region(session, scale, x, y, w, h, grab_jpeg_row, &crop);
    expect(!rc && crop.px && crop.w == w && crop.h == h, "JPEG region dimensions");
    if (!rc && crop.px && crop.w == w && crop.h == h) {
        for (i = 0; i < h; i++) {
            if (memcmp(crop.px + 4ul * i * w, ref->px + 4ul * ((i + y) * ref->w + x),
                       4ul * w))
                break;
        }
        expect(i == h, "JPEG region matches full raster");
    }
    pic_block_free(crop.px);
}

static void
test_scaled_reuse(const char *path, int baseline, int spill)
{
    const PicCodec *codec = &pic_codec_jpeg;
    FILE *fp;
    void *session, *fresh;
    RowGrab cached, reference;
    int w, h, rc, scale, expected;

    fp = fopen(path, "rb");
    expect(fp != NULL, "patterned JPEG fixture");
    if (!fp) return;
    rc = codec->jpeg_decode(fp, NULL, 0, &w, &h, &session);
    expect(!rc && w == (spill ? 303 : 53) && h == (spill ? 389 : 35),
           "odd 4:2:0 JPEG header");
    if (rc) {
        fclose(fp);
        return;
    }
    for (scale = 1; scale <= 8; scale++) {
        memset(&cached, 0, sizeof(cached));
        memset(&reference, 0, sizeof(reference));
        expected = scale == 8 ? 0 : PIC_JPEG_REUSABLE;
        if (scale == 1 && spill) {
            physical_k = allocated_k + 1024 + 224;
        }
        rc = codec->jpeg_emit(session, scale, 1, grab_jpeg_row, &cached);
        if (scale == 1) {
            physical_k = 16384;
            expect(stores == (spill ? 3 : 0), "patterned JPEG storage mode");
            fclose(fp);
        }
        expect(rc == expected && cached.px, "upgrade without an input stream");
        if (rc != expected || !cached.px) {
            pic_block_free(cached.px);
            break;
        }
        fp = fopen(path, "rb");
        expect(fp != NULL, "reopen comparison source");
        if (!fp) {
            pic_block_free(cached.px);
            break;
        }
        rc = codec->jpeg_decode(fp, NULL, 0, &w, &h, &fresh);
        if (!rc) {
            rc = codec->jpeg_emit(fresh, scale, 0, grab_jpeg_row, &reference);
        }
        expect(rc == (baseline ? 0 : expected) && reference.px
                   && cached.w == reference.w && cached.h == reference.h
                   && !memcmp(cached.px, reference.px, 4ul * cached.w * cached.h),
               "reused coefficients match fresh output at every scale");
        if (scale == 8) {
            expect(cached.px[0] != cached.px[4 * 7], "AC detail survives 1/8 preview");
        }
        if (reference.px) {
            int rw = reference.w, rh = reference.h;

            check_region(codec, session, scale, &reference, rw - 1, rh - 1, 1, 1);
            check_region(codec, session, scale, &reference, 1, 1, rw - 2, rh - 2);
            check_region(codec, session, scale, &reference, rw / 2, rh / 2, rw - rw / 2,
                         rh - rh / 2);
            check_region(codec, session, scale, &reference, 0, 0, 2, 2);
            if (scale == 8) {
                RowGrab smaller = {0};

                rc =
                    codec->jpeg_region(session, 4, 2, 1, 7, 5, grab_jpeg_row, &smaller);
                expect(!rc && smaller.px, "return to half-size after full-size");
                pic_block_free(smaller.px);
                check_region(codec, session, 8, &reference, 17, 7, 26, 19);
            }
        }
        codec->jpeg_close(fresh);
        fclose(fp);
        pic_block_free(reference.px);
        pic_block_free(cached.px);
    }
    codec->jpeg_close(session);
}

static void
test_incremental_reads(void)
{
    const PicCodec *codec = &pic_codec_jpeg;
    RowGrab preview = {0}, crop = {0};
    FILE *fp = fopen("build/jpeg-test/LARGE.JPG", "rb");
    void *session;
    int w, h, rc;

    expect(fp != NULL, "large progressive fixture opens");
    if (!fp) return;
    physical_k = 65536;
    rc = codec->jpeg_decode(fp, NULL, 0, &w, &h, &session);
    if (!rc) {
        rc = codec->jpeg_emit(session, 1, 1, grab_jpeg_row, &preview);
    }
    fclose(fp);
    physical_k = 16384;
    expect(rc == PIC_JPEG_REUSABLE && preview.px && stores == 3,
           "large progressive cache spills with 64 MiB installed");
    if (rc == PIC_JPEG_REUSABLE && preview.px) {
        backing_bytes = 0;
        rc = codec->jpeg_region(session, 4, 0, 0, 618, 419, grab_jpeg_row, &crop);
        expect(!rc && crop.px && backing_bytes > 0
                   && backing_bytes < 15ul * 1024 * 1024,
               "half-size zoom reads only intersecting coefficient strips");
        pic_block_free(crop.px);
        memset(&crop, 0, sizeof(crop));
        backing_bytes = 0;
        rc = codec->jpeg_region(session, 4, 0, 419, 618, 32, grab_jpeg_row, &crop);
        expect(!rc && crop.px && backing_bytes > 0 && backing_bytes < 2ul * 1024 * 1024,
               "32-row scroll has a small incremental read");
        pic_block_free(crop.px);
        memset(&crop, 0, sizeof(crop));
        backing_bytes = 0;
        check_region(codec, session, 1, &preview, 1, 0, 300, 112);
        expect(!backing_bytes, "zooming back reuses previously loaded strips");
        check_region(codec, session, 1, &preview, 10, 500, 300, 40);
        expect(backing_bytes && backing_bytes < 7ul * 1024 * 1024,
               "distant seek skips intervening coefficient rows");
        backing_bytes = 0;
        check_region(codec, session, 1, &preview, 0, 0, 300, 112);
        expect(!backing_bytes, "return after a jump keeps recent rows");
        fail_read = 1;
        rc = codec->jpeg_region(session, 8, 0, 3100, 24, 10, grab_jpeg_row, &crop);
        fail_read = 0;
        expect(rc == -1 && strstr(pic_fail_text(), "temporary file"),
               "failed incremental read reports a file error");
        pic_block_free(crop.px);
    }
    codec->jpeg_close(session);
    pic_block_free(preview.px);
    expect(!stores, "failed region releases all backing files");
}

static void
test_jpeg_budget(void)
{
    static const struct {
        unsigned long physical, used, budget;
        int files;
    } cases[] = {
        {16384, 5120, 10240, 3},
        {65536, 5120, 59392, 0},
        {65536, 55296, 9216, 3},
        {16384, 15360, 0, 3},
        {16384, 16385, 0, 3},
        {0, 5120, 0, 3},
        {ULONG_MAX, 0, LONG_MAX / 1024ul, 0},
    };
    const PicCodec *codec = &pic_codec_jpeg;
    unsigned i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RowGrab preview = {0};
        FILE *fp = fopen("build/jpeg-test/BASE.JPG", "rb");
        char marker[80];
        void *session;
        int w, h, rc;

        expect(fp != NULL, "baseline budget fixture");
        if (!fp) return;
        rc = codec->jpeg_decode(fp, NULL, 0, &w, &h, &session);
        /* Usage can change after the header, e.g. on cache eviction. */
        physical_k = cases[i].physical;
        allocated_k = cases[i].used;
        captured_log[0] = 0;
        capture_log = 1;
        if (!rc) {
            rc = codec->jpeg_emit(session, 2, 1, grab_jpeg_row, &preview);
        }
        capture_log = 0;
        fclose(fp);
        snprintf(marker, sizeof(marker), "picture jpeg budget: limit=%lukb ",
                 cases[i].budget);
        expect(strstr(captured_log, marker) != NULL,
               "JPEG leaves one MiB of physical RAM");
        expect(rc == PIC_JPEG_REUSABLE && preview.px && stores == cases[i].files,
               "baseline storage follows current physical budget");
        codec->jpeg_close(session);
        pic_block_free(preview.px);
        expect(!stores, "budget changes release all backing files");
    }
    physical_k = 16384;
    allocated_k = 5120;
}

static void
test_baseline_store(void)
{
    const PicCodec *codec = &pic_codec_jpeg;
    FILE *fp;
    void *session;
    int pass, w, h, rc;

    for (pass = 0; pass < 4; pass++) {
        RowGrab preview = {0};

        fp = fopen("build/jpeg-test/BASE.JPG", "rb");
        expect(fp != NULL, "baseline fixture opens");
        if (!fp) return;
        full_disk = pass < 2;
        if (pass == 2) {
            pic_load_begin("cancel.jpg", 0);
            pic_load_set_hooks(jpeg_clock, cancel_jpeg, NULL);
            pic_load_set_cancelable(1);
        }
        rc = codec->jpeg_decode(fp, NULL, 0, &w, &h, &session);
        expect(!rc && w == 3073 && h == 2049, "baseline original dimensions");
        if (!rc) {
            rc = codec->jpeg_emit(session, 2, pass != 1, grab_jpeg_row, &preview);
        }
        fclose(fp);
        if (!pass) {
            expect(rc == PIC_JPEG_RETRY_STREAM && stores,
                   "baseline backing write failure requests a streaming retry");
        } else if (pass == 1) {
            expect(!rc && !stores && preview.px && preview.w == 769 && preview.h == 513
                       && preview.px[0] == 128,
                   "baseline preview streams with no temporary space");
        } else if (pass == 2) {
            expect(rc < 0 && rc != PIC_JPEG_RETRY_STREAM && pic_load_cancelled(),
                   "baseline cancellation does not trigger a retry");
            pic_load_end();
            pic_load_set_hooks(NULL, NULL, NULL);
        } else {
            RowGrab edge = {0};

            expect(rc == PIC_JPEG_REUSABLE && stores == 3 && preview.px,
                   "baseline preview retains disk-backed coefficients");
            if (rc == PIC_JPEG_REUSABLE) {
                rc = codec->jpeg_region(session, 8, 3054, 2034, 19, 15, grab_jpeg_row,
                                        &edge);
                expect(!rc && edge.px && edge.w == 19 && edge.h == 15
                           && edge.px[0] == 128 && edge.px[19 * 15 * 4 - 1] == 255,
                       "baseline bottom right region after source closes");
                pic_block_free(edge.px);
                check_region(codec, session, 2, &preview, 1, 0, 9, 7);
            }
        }
        codec->jpeg_close(session);
        pic_block_free(preview.px);
        expect(!stores, "baseline releases temporary files");
    }
}

static void
test_jpeg_stream(void)
{
    const PicCodec *codec = &pic_codec_jpeg;
    FILE *fp;
    void *session;
    RowGrab grab;
    int w, h, rc, pass;

    for (pass = 0; pass < 4; pass++) {
        memset(&grab, 0, sizeof(grab));
        fp = fopen(pass == 3 ? "build/jpeg-test/RGB.JPG" : "build/jpeg-test/LARGE.JPG",
                   "rb");
        expect(fp != NULL, "generated JPEG exists");
        if (!fp) return;
        full_disk = pass == 0;
        if (pass == 1) {
            pic_load_begin("cancel.jpg", 0);
            pic_load_set_hooks(jpeg_clock, cancel_jpeg, NULL);
            pic_load_set_cancelable(1);
        }
        rc = codec->jpeg_decode(fp, NULL, 0, &w, &h, &session);
        expect(!rc && w == (pass == 3 ? 37 : 5464) && h == (pass == 3 ? 19 : 8192),
               "streaming original dimensions");
        if (!rc) {
            rc = codec->jpeg_emit(session, pass == 3 ? 5 : 1, 1, grab_jpeg_row, &grab);
        }
        if (full_disk) {
            expect(rc == -1 && strstr(pic_fail_text(), "temporary file") && !grab.px,
                   "full temporary disk reports a file error");
        } else if (pass == 1) {
            expect(rc && pic_load_cancelled() && !grab.px,
                   "cancel during progressive input");
            pic_load_end();
            pic_load_set_hooks(NULL, NULL, NULL);
        } else {
            expect(rc == PIC_JPEG_REUSABLE && grab.px && grab.px[0] == 128
                       && grab.px[3] == 255 && grab.w == (pass == 3 ? 24 : 683)
                       && grab.h == (pass == 3 ? 12 : 1024),
                   "progressive 4:2:0 and 4:4:4 recovery and scale rounding");
        }
        if (pass == 2 && rc == PIC_JPEG_REUSABLE) {
            expect(stores == 3, "reduced preview retains all three backing files");
            check_region(codec, session, 1, &grab, 681, 1022, 2, 2);
            check_region(codec, session, 1, &grab, 1, 0, 19, 17);
            pic_block_free(grab.px);
            memset(&grab, 0, sizeof(grab));
            rc = codec->jpeg_emit(session, 2, 1, grab_jpeg_row, &grab);
            expect(rc == PIC_JPEG_REUSABLE && grab.w == 1366 && grab.h == 2048
                       && stores == 3,
                   "upgrade reuses the existing backing files");
            rc = codec->jpeg_emit(session, 2, 1, grab_jpeg_row, &grab);
            expect(rc == -1, "reject a repeated scale without allocating more strips");
        }
        codec->jpeg_close(session);
        expect(!stores, "JPEG backing files closed");
        pic_block_free(grab.px);
        fclose(fp);
    }
}
#endif

static void
test_jpeg_calendar(void)
{
    static const char path[] =
        "dosroot/C/images/Calendar Kaho Shibuya 2027/02-feb-2.jpg";
    FILE *fp;
    unsigned char *data, *rgba;
    long n, got;
    int w, h, rc;

    fp = fopen(path, "rb");
    if (fp == NULL) {
        return;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        expect(0, "calendar jpeg size");
        return;
    }
    n = ftell(fp);
    if (n <= 0 || n > 32L * 1024L * 1024L || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        expect(0, "calendar jpeg size");
        return;
    }
    data = (unsigned char *)malloc((size_t)n);
    expect(data != NULL, "calendar jpeg buffer");
    if (data == NULL) {
        fclose(fp);
        return;
    }
    got = (long)fread(data, 1, (size_t)n, fp);
    fclose(fp);
    expect(got == n, "calendar jpeg read");
    if (got != n) {
        free(data);
        return;
    }
    rgba = NULL;
    captured_log[0] = '\0';
    capture_log = 1;
    rc = pic_decode(data, n, PIC_FMT_JPG, &w, &h, &rgba);
    capture_log = 0;
    expect(rc == 0 && rgba != NULL && w == 2730 && h == 4096,
           "calendar jpeg full raster");
    if (rc == 0 && rgba != NULL) {
        expect_jpeg_rows(data, n, rgba, w, h,
                         "calendar jpeg rows match the full raster");
    }
    pic_rgba_free(rgba);
    free(data);
}

#ifdef __DJGPP__
static void
test_module_lifetime(void)
{
    const PicCodec *png, *jpeg, *tiff;
    unsigned long long base, stb, both;
    int rc;

    base = plat_block_direct_bytes();
    captured_log[0] = '\0';
    capture_log = 1;
    rc = pic_codec_acquire(PIC_FMT_PNG, &png);
    expect(rc == 0, "load STB for PNG");
    if (rc != 0) {
        capture_log = 0;
        return;
    }
    stb = plat_block_direct_bytes();
    expect(stb > base, "STB uses releasable pages");
    expect(strstr(captured_log, "STB.DXE") != NULL
               && strstr(captured_log, "TIFF.DXE") == NULL
               && strstr(captured_log, "PCX.DXE") == NULL
               && strstr(captured_log, "PCD.DXE") == NULL,
           "PNG loads only STB");
    rc = pic_codec_acquire(PIC_FMT_JPG, &jpeg);
    expect(rc == 0 && jpeg != png && plat_block_direct_bytes() > stb,
           "JPEG loads independently of PNG");
    if (rc == 0) {
        const PicCodec *second;

        both = plat_block_direct_bytes();
        rc = pic_codec_acquire(PIC_FMT_JPG, &second);
        expect(!rc && second == jpeg && plat_block_direct_bytes() == both,
               "two JPEG callers share one module");
        if (!rc) {
            pic_codec_release(PIC_FMT_JPG);
        }
        expect(plat_block_direct_bytes() == both, "first JPEG caller retains module");
        pic_codec_release(PIC_FMT_JPG);
    }
    expect(plat_block_direct_bytes() == stb, "PNG keeps STB loaded");
    rc = pic_codec_acquire(PIC_FMT_TIF, &tiff);
    both = plat_block_direct_bytes();
    expect(rc == 0 && tiff != png && both > stb, "TIFF loads its own decoder");
    pic_codec_release(PIC_FMT_PNG);
    expect(plat_block_direct_bytes() == base + both - stb,
           "last STB release returns only STB pages");
    if (rc == 0) {
        pic_codec_release(PIC_FMT_TIF);
    }
    expect(plat_block_direct_bytes() == base, "last TIFF release returns its pages");
    expect(strstr(captured_log, "Unload module image: error 0") != NULL,
           "decoder unload is logged");
    capture_log = 0;

    rc = rename("C:/MODULES/PIC/PCD.DXE", "C:/MODULES/PIC/PCD.BAK");
    expect(rc == 0, "hide PCD module");
    if (rc == 0) {
        rc = pic_codec_acquire(PIC_FMT_PCD, &png);
        expect(rc == -1 && png == NULL
                   && strstr(pic_fail_text(), "PCD.DXE is missing") != NULL,
               "missing PCD reports the decoder file");
        if (rc == 0) {
            pic_codec_release(PIC_FMT_PCD);
        }
        expect(plat_block_direct_bytes() == base, "failed load leaves no pages");
        expect(rename("C:/MODULES/PIC/PCD.BAK", "C:/MODULES/PIC/PCD.DXE") == 0,
               "restore PCD for decoding");
    }
}
#endif

int
main(void)
{
#ifdef __DJGPP__
    g_report = fopen("PICDXE.OUT", "w");
    if (g_report == NULL) {
        return 1;
    }
    test_module_lifetime();
#endif
    test_metadata();
    test_over_white();
    test_pcx();
    test_tga();
    test_stb();
    test_pic();
    test_psd();
    test_names();
    test_pcd();
    test_tiff_metadata();
    test_tiff();
    test_tiff_mono();
    test_mono();
#ifndef __DJGPP__
    test_jpeg_stream();
    test_baseline_store();
    test_jpeg_budget();
    test_incremental_reads();
    test_scaled_reuse("build/jpeg-test/DETAIL.JPG", 0, 0);
    test_scaled_reuse("build/jpeg-test/BDETAIL.JPG", 1, 0);
    test_scaled_reuse("build/jpeg-test/STRIPS.JPG", 0, 1);
    test_scaled_reuse("build/jpeg-test/BSTRIPS.JPG", 1, 1);
#endif
    test_jpeg_calendar();
#ifdef __DJGPP__
    fputs(g_fail ? "RESULT FAIL\n" : "RESULT OK\n", g_report);
    fclose(g_report);
#endif
    if (g_fail) {
        fprintf(stderr, "%d failed\n", g_fail);
        return 1;
    }
    printf("picture_test ok\n");
    return 0;
}
