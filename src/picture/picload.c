/* gnu11. Finder sources stay gnu89 and do not include stb_image.h.
 * JPEG, PNG, BMP, GIF (first frame), and TGA come from stb_image.
 * PCX is decoded here. The decoder never calls fopen. */
#include <stdlib.h>
#include <string.h>
#include "picture/picload.h"
#ifdef __DJGPP__
#include <dpmi.h>
#include <sys/nearptr.h>
#include <sys/segments.h>
#endif

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-prototypes"
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wold-style-definition"
#endif
#define STBI_NO_STDIO
#define STBI_MALLOC(sz) pic_block_alloc((unsigned long)(sz))
#define STBI_REALLOC(p, newsz) pic_block_realloc((p), (unsigned long)(newsz))
#define STBI_FREE(p) pic_block_free(p)
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_PSD
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#define PIC_MAX_EDGE 16000
/* A block this size or larger is not left on the malloc heap. */
#define PIC_DPMI_MIN (32ul * 1024ul)
#define PIC_BLK_MAGIC 0x70696342ul

typedef struct {
    unsigned long magic;
    unsigned long handle;
    unsigned long size;
    unsigned long pad;
} PicBlk;

#ifdef __DJGPP__
/* The DOS data segment stops at the malloc heap. A DPMI block past
 * that limit is not a near pointer, so open the limit once. sbrk leaves
 * it open. Without this, the block is freed and the caller uses malloc,
 * which does not return pages. */
static int
dpmi_ready(void)
{
    static int ready = -1;

    if (ready < 0) {
        ready = __djgpp_nearptr_enable() ? 1 : 0;
    }
    return ready;
}
#endif

static void *
dpmi_block(unsigned long bytes, unsigned long *handle)
{
#ifdef __DJGPP__
    __dpmi_meminfo info;
    unsigned long base, limit, off;

    if (!dpmi_ready()) {
        return NULL;
    }
    info.handle = 0;
    info.size = bytes;
    info.address = 0;
    if (__dpmi_allocate_memory(&info) != 0) {
        return NULL;
    }
    if (__dpmi_get_segment_base_address(_my_ds(), &base) != 0
        || info.address < base) {
        __dpmi_free_memory(info.handle);
        return NULL;
    }
    off = info.address - base;
    limit = __dpmi_get_segment_limit(_my_ds());
    /* A block past the DS limit cannot be used as a near pointer. */
    if (off > limit || bytes > limit - off) {
        __dpmi_free_memory(info.handle);
        return NULL;
    }
    *handle = info.handle;
    return (void *)off;
#else
    (void)bytes;
    (void)handle;
    return NULL;
#endif
}

void *
pic_block_alloc(unsigned long n)
{
    PicBlk *b;
    unsigned long bytes, handle;
    int dpmi;

    if (n == 0 || n > (unsigned long)-1 - sizeof(PicBlk)) {
        return NULL;
    }
    bytes = n + (unsigned long)sizeof(PicBlk);
    handle = 0;
    dpmi = 0;
    b = NULL;
    if (n >= PIC_DPMI_MIN) {
        b = (PicBlk *)dpmi_block(bytes, &handle);
        if (b != NULL) {
            dpmi = 1;
        }
    }
    if (b == NULL) {
        b = (PicBlk *)malloc((size_t)bytes);
        if (b == NULL) {
            return NULL;
        }
        handle = 0;
    }
    b->magic = PIC_BLK_MAGIC;
    b->handle = handle;
    b->size = n;
    /* pad is 1 for a DPMI block, including a handle of 0. */
    b->pad = dpmi ? 1ul : 0ul;
    return b + 1;
}

void
pic_block_free(void *p)
{
    PicBlk *b;
    unsigned long handle;

    if (p == NULL) {
        return;
    }
    b = ((PicBlk *)p) - 1;
    if (b->magic != PIC_BLK_MAGIC) {
        return;
    }
    handle = b->handle;
    b->magic = 0;
    if (b->pad != 0) {
#ifdef __DJGPP__
        __dpmi_free_memory(handle);
#else
        (void)handle;
#endif
        return;
    }
    free(b);
}

void *
pic_block_realloc(void *p, unsigned long n)
{
    PicBlk *b;
    void *q;
    unsigned long copy;

    if (p == NULL) {
        return pic_block_alloc(n);
    }
    if (n == 0) {
        pic_block_free(p);
        return NULL;
    }
    b = ((PicBlk *)p) - 1;
    if (b->magic != PIC_BLK_MAGIC) {
        return NULL;
    }
    if (n <= b->size) {
        return p;
    }
    q = pic_block_alloc(n);
    if (q == NULL) {
        return NULL;
    }
    copy = b->size;
    memcpy(q, p, (size_t)copy);
    pic_block_free(p);
    return q;
}

void
pic_rgba_free(unsigned char *rgba)
{
    pic_block_free(rgba);
}

void
pic_over_white(unsigned char *rgba, int w, int h)
{
    long i, n;
    unsigned char *p;
    unsigned int a, r, g, b;

    if (rgba == NULL || w <= 0 || h <= 0) {
        return;
    }
    n = (long)w * (long)h;
    for (i = 0; i < n; i++) {
        p = rgba + i * 4;
        a = p[3];
        if (a >= 255u) {
            continue;
        }
        if (a == 0u) {
            p[0] = 255;
            p[1] = 255;
            p[2] = 255;
            p[3] = 255;
            continue;
        }
        r = p[0];
        g = p[1];
        b = p[2];
        p[0] = (unsigned char)((r * a + 255u * (255u - a) + 127u) / 255u);
        p[1] = (unsigned char)((g * a + 255u * (255u - a) + 127u) / 255u);
        p[2] = (unsigned char)((b * a + 255u * (255u - a) + 127u) / 255u);
        p[3] = 255;
    }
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
fail_stb(unsigned char *px)
{
    const char *why;

    if (px != NULL) {
        stbi_image_free(px);
    }
    why = stbi_failure_reason();
    if (why != NULL && strstr(why, "memory") != NULL) {
        return -2;
    }
    return -1;
}

static int
decode_stb(const unsigned char *data, long n, int *w, int *h,
           unsigned char **rgba)
{
    int tw, th;
    unsigned char *px;

    if (n <= 0 || n > 0x7fffffffL) {
        return -1;
    }
    px = stbi_load_from_memory(data, (int)n, &tw, &th, NULL, 4);
    if (px == NULL) {
        return fail_stb(NULL);
    }
    if (!edge_ok(tw, th)) {
        stbi_image_free(px);
        return -2;
    }
    *w = tw;
    *h = th;
    *rgba = px;
    return 0;
}

static int
magic_bmp(const unsigned char *data, long n)
{
    return n >= 2 && data[0] == 'B' && data[1] == 'M';
}

static int
magic_jpg(const unsigned char *data, long n)
{
    return n >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF;
}

static int
magic_png(const unsigned char *data, long n)
{
    static const unsigned char sig[8] = {
        137, 80, 78, 71, 13, 10, 26, 10
    };
    return n >= 8 && memcmp(data, sig, 8) == 0;
}

static int
magic_gif(const unsigned char *data, long n)
{
    return n >= 6
        && data[0] == 'G' && data[1] == 'I' && data[2] == 'F'
        && data[3] == '8' && (data[4] == '7' || data[4] == '9')
        && data[5] == 'a';
}

static int
u16le(const unsigned char *p)
{
    return (int)p[0] | ((int)p[1] << 8);
}

/* TGA has no signature. Accept the same header stb_image will load:
 * color-mapped, true-color, or gray, plain or RLE. */
static int
magic_tga(const unsigned char *data, long n)
{
    int cmap, type, bpp, cmsz;

    if (n < 18) {
        return 0;
    }
    cmap = data[1];
    type = data[2];
    if (cmap > 1) {
        return 0;
    }
    if (cmap == 1) {
        if (type != 1 && type != 9) {
            return 0;
        }
        cmsz = data[7];
        if (cmsz != 8 && cmsz != 15 && cmsz != 16
            && cmsz != 24 && cmsz != 32) {
            return 0;
        }
    } else if (type != 2 && type != 3 && type != 10 && type != 11) {
        return 0;
    }
    if (u16le(data + 12) < 1 || u16le(data + 14) < 1) {
        return 0;
    }
    bpp = data[16];
    if (cmap == 1 && bpp != 8 && bpp != 16) {
        return 0;
    }
    if (bpp != 8 && bpp != 15 && bpp != 16 && bpp != 24 && bpp != 32) {
        return 0;
    }
    return 1;
}

/* stb_image uses the fourth byte of a 32-bit pixel as alpha even when
 * the descriptor says there are no attribute bits. Those files are opaque. */
static void
tga_honor_alpha_bits(const unsigned char *data, long n,
                     unsigned char *rgba, int w, int h)
{
    long i, count;

    if (n < 18 || data[16] != 32 || (data[17] & 0x0F) != 0) {
        return;
    }
    if (rgba == NULL || w <= 0 || h <= 0) {
        return;
    }
    count = (long)w * (long)h;
    for (i = 0; i < count; i++) {
        rgba[i * 4 + 3] = 255;
    }
}

typedef struct {
    const unsigned char *p;
    long n;
    long i;
    int run;
    unsigned char val;
} PcxRle;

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
decode_pcx(const unsigned char *data, long n, int *w, int *h,
           unsigned char **rgba)
{
    int xmin, ymin, xmax, ymax, bpp, planes, bpl, width, height, kind;
    int y, x, p, need, byte, bit, idx;
    long limit, rowbytes;
    unsigned char *pixels, *row, sample;
    const unsigned char *pal, *pal256;
    PcxRle rle;

    if (n < 128 || data[0] != 0x0A || data[2] != 1) {
        return -1;
    }
    bpp = data[3];
    xmin = u16le(data + 4);
    ymin = u16le(data + 6);
    xmax = u16le(data + 8);
    ymax = u16le(data + 10);
    planes = data[65];
    bpl = u16le(data + 66);
    if (xmax < xmin || ymax < ymin || bpl <= 0) {
        return -1;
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
        return -1;
    }
    if (bpl < need || bpl > PIC_MAX_EDGE) {
        return -1;
    }
    limit = n;
    pal256 = NULL;
    if (kind == 8) {
        if (n < 128 + 769 || data[n - 769] != 0x0C) {
            return -1;
        }
        pal256 = data + (n - 768);
        limit = n - 769;
    }
    if (limit < 128) {
        return -1;
    }
    rowbytes = (long)bpl * (long)planes;
    row = (unsigned char *)malloc((size_t)rowbytes);
    pixels = (unsigned char *)malloc((size_t)width * (size_t)height * 4u);
    if (row == NULL || pixels == NULL) {
        free(row);
        free(pixels);
        return -2;
    }
    pal = data + 16;
    rle.p = data + 128;
    rle.n = limit - 128;
    rle.i = 0;
    rle.run = 0;
    rle.val = 0;
    for (y = 0; y < height; y++) {
        for (p = 0; p < planes; p++) {
            for (x = 0; x < bpl; x++) {
                if (!rle_byte(&rle, &sample)) {
                    free(row);
                    free(pixels);
                    return -1;
                }
                row[p * bpl + x] = sample;
            }
        }
        for (x = 0; x < width; x++) {
            unsigned char *dst = pixels + ((long)y * width + x) * 4;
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
    free(row);
    *w = width;
    *h = height;
    *rgba = pixels;
    return 0;
}

int
pic_decode(const unsigned char *data, long n, int fmt,
           int *w, int *h, unsigned char **rgba)
{
    int rc;

    if (data == NULL || w == NULL || h == NULL || rgba == NULL) {
        return -1;
    }
    *rgba = NULL;
    *w = 0;
    *h = 0;
    if (n < 0) {
        return -1;
    }
    if (fmt == PIC_FMT_PCX) {
        return decode_pcx(data, n, w, h, rgba);
    }
    if (fmt == PIC_FMT_BMP) {
        if (!magic_bmp(data, n)) {
            return -1;
        }
    } else if (fmt == PIC_FMT_JPG) {
        if (!magic_jpg(data, n)) {
            return -1;
        }
    } else if (fmt == PIC_FMT_PNG) {
        if (!magic_png(data, n)) {
            return -1;
        }
    } else if (fmt == PIC_FMT_GIF) {
        if (!magic_gif(data, n)) {
            return -1;
        }
    } else if (fmt == PIC_FMT_TGA) {
        if (!magic_tga(data, n)) {
            return -1;
        }
    } else {
        return -1;
    }
    rc = decode_stb(data, n, w, h, rgba);
    if (rc == 0 && fmt == PIC_FMT_TGA) {
        tga_honor_alpha_bits(data, n, *rgba, *w, *h);
    }
    return rc;
}
