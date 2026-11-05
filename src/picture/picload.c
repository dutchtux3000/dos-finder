/* gnu11. Finder sources stay gnu89 and do not include stb_image.h
 * or tiffio.h. JPEG, PNG, BMP, GIF (first frame), TGA, and Softimage
 * PIC come from stb_image. PCX and Photo CD are native codecs. TIFF
 * is libtiff, behind pic_decode_tiff. The decoder never calls fopen.
 * A new format is a row in g_codec, plus picext.h. */
#include <stdlib.h>
#include <string.h>
#include "picture/picload.h"
#include "picture/piccodec.h"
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
#define STBI_FAILURE_USERMSG
#define STBI_MALLOC(sz) pic_block_alloc((unsigned long)(sz))
#define STBI_REALLOC(p, newsz) pic_block_realloc((p), (unsigned long)(newsz))
#define STBI_FREE(p) pic_block_free(p)
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PNM
#define STBI_NO_PSD
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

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

int
pic_pack_mono(const unsigned char *rgba, int w, int h, unsigned char **bits)
{
    unsigned long n, i, bytes;
    unsigned char *out;
    const unsigned char *p;

    *bits = NULL;
    if (w <= 0 || h <= 0
        || (unsigned long)w > (unsigned long)-1 / (unsigned long)h) {
        return -1;
    }
    n = (unsigned long)w * (unsigned long)h;
    if (n > (unsigned long)-1 / 4ul) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        p = rgba + i * 4ul;
        if ((p[0] != 0 && p[0] != 255) || p[1] != p[0]
            || p[2] != p[0] || p[3] != 255) {
            return 0;
        }
    }
    bytes = (n + 7ul) / 8ul;
    out = (unsigned char *)pic_block_alloc(bytes);
    if (out == NULL) {
        return -1;
    }
    memset(out, 0, (size_t)bytes);
    for (i = 0; i < n; i++) {
        if (rgba[i * 4ul] != 0) {
            out[i >> 3] |= (unsigned char)(0x80u >> (i & 7ul));
        }
    }
    *bits = out;
    return 1;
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

static char g_fail[96];

void
pic_fail_clear(void)
{
    g_fail[0] = '\0';
}

void
pic_fail_set(const char *text)
{
    int i, n;

    if (text == NULL) {
        g_fail[0] = '\0';
        return;
    }
    n = 0;
    for (i = 0; text[i] != '\0' && n < (int)sizeof(g_fail) - 1; i++) {
        if (text[i] == '\n' || text[i] == '\r') {
            break;
        }
        g_fail[n++] = text[i];
    }
    while (n > 0 && g_fail[n - 1] == ' ') {
        n--;
    }
    g_fail[n] = '\0';
}

const char *
pic_fail_text(void)
{
    return g_fail;
}

static const char *
header_why(int fmt)
{
    if (fmt == PIC_FMT_BMP) {
        return "It does not start with a BMP header.";
    }
    if (fmt == PIC_FMT_JPG) {
        return "It does not start with a JPEG header.";
    }
    if (fmt == PIC_FMT_PNG) {
        return "It does not start with a PNG header.";
    }
    if (fmt == PIC_FMT_GIF) {
        return "It does not start with a GIF header.";
    }
    if (fmt == PIC_FMT_TGA) {
        return "It is not a TGA picture.";
    }
    if (fmt == PIC_FMT_PIC) {
        return "It does not start with a PIC header.";
    }
    return "It does not start with a picture header.";
}

static const char *
damage_why(int fmt)
{
    if (fmt == PIC_FMT_JPG) {
        return "The JPEG data is damaged.";
    }
    if (fmt == PIC_FMT_PNG) {
        return "The PNG data is damaged.";
    }
    if (fmt == PIC_FMT_BMP) {
        return "The BMP data is damaged.";
    }
    if (fmt == PIC_FMT_GIF) {
        return "The GIF data is damaged.";
    }
    if (fmt == PIC_FMT_TGA) {
        return "The TGA data is damaged.";
    }
    if (fmt == PIC_FMT_PIC) {
        return "The PIC data is damaged.";
    }
    return "The picture data is damaged.";
}

static const char *
stb_sentence(const char *why, int fmt)
{
    if (why == NULL || why[0] == '\0') {
        return "The picture data could not be read.";
    }
    if (strstr(why, "too large") != NULL || strstr(why, "Very large") != NULL) {
        return "The picture is too large.";
    }
    if (strstr(why, "not supported") != NULL
        || strstr(why, "unsupported") != NULL) {
        return "This picture uses a feature that is not supported.";
    }
    return damage_why(fmt);
}

static int
fail_stb(unsigned char *px, int fmt)
{
    const char *why;

    if (px != NULL) {
        stbi_image_free(px);
    }
    why = stbi_failure_reason();
    if (why != NULL
        && (strstr(why, "memory") != NULL || strstr(why, "outofmem") != NULL)) {
        pic_fail_clear();
        return -2;
    }
    pic_fail_set(stb_sentence(why, fmt));
    return -1;
}

static int
decode_stb(const unsigned char *data, long n, int fmt, int *w, int *h,
           unsigned char **rgba)
{
    int tw, th;
    unsigned char *px;

    if (n <= 0 || n > 0x7fffffffL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    px = stbi_load_from_memory(data, (int)n, &tw, &th, NULL, 4);
    if (px == NULL) {
        return fail_stb(NULL, fmt);
    }
    if (!edge_ok(tw, th)) {
        stbi_image_free(px);
        pic_fail_set("The picture is too large.");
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

/* Softimage PIC. stb_image accepts this 92-byte prefix:
 * 0x53 0x80 0xF6 0x34, then "PICT" at offset 88.
 * Channels are 8-bit. Uncompressed, pure RLE, and mixed RLE
 * are decoded. A wider channel is rejected by stb_image. */
static int
magic_pic(const unsigned char *data, long n)
{
    return n >= 92
        && data[0] == 0x53 && data[1] == 0x80
        && data[2] == 0xF6 && data[3] == 0x34
        && data[88] == 'P' && data[89] == 'I'
        && data[90] == 'C' && data[91] == 'T';
}

typedef int (*PicMagic)(const unsigned char *data, long n);
typedef int (*PicNative)(const unsigned char *data, long n,
                         int *w, int *h, unsigned char **rgba);
typedef void (*PicAdjust)(const unsigned char *data, long n,
                          unsigned char *rgba, int w, int h);

/* magic is the stb gate. native replaces stb. adjust runs after a
 * successful stb decode. A format stb_image does not know is a native
 * row and a file under src/picture/. */
typedef struct {
    int fmt;
    PicMagic magic;
    PicNative native;
    PicAdjust adjust;
} PicCodec;

static const PicCodec g_codec[] = {
    { PIC_FMT_BMP, magic_bmp, NULL, NULL },
    { PIC_FMT_JPG, magic_jpg, NULL, NULL },
    { PIC_FMT_PNG, magic_png, NULL, NULL },
    { PIC_FMT_GIF, magic_gif, NULL, NULL },
    { PIC_FMT_TGA, magic_tga, NULL, tga_honor_alpha_bits },
    { PIC_FMT_PIC, magic_pic, NULL, NULL },
    { PIC_FMT_PCX, NULL, pic_decode_pcx, NULL },
    { PIC_FMT_PCD, NULL, pic_decode_pcd, NULL },
    { PIC_FMT_TIF, NULL, pic_decode_tiff, NULL }
};

static const PicCodec *
codec_of(int fmt)
{
    int i;

    for (i = 0; i < (int)(sizeof(g_codec) / sizeof(g_codec[0])); i++) {
        if (g_codec[i].fmt == fmt) {
            return &g_codec[i];
        }
    }
    return NULL;
}

int
pic_decode_view(const unsigned char *data, long n, int fmt,
                int *w, int *h, unsigned char **rgba, unsigned char **mono)
{
    if (mono == NULL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    *mono = NULL;
    if (fmt == PIC_FMT_TIF) {
        pic_fail_clear();
        return pic_decode_tiff_view(data, n, w, h, rgba, mono);
    }
    return pic_decode(data, n, fmt, w, h, rgba);
}

int
pic_decode(const unsigned char *data, long n, int fmt,
           int *w, int *h, unsigned char **rgba)
{
    const PicCodec *c;
    int rc;

    pic_fail_clear();
    if (data == NULL || w == NULL || h == NULL || rgba == NULL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    *rgba = NULL;
    *w = 0;
    *h = 0;
    if (n < 0) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    c = codec_of(fmt);
    if (c == NULL) {
        pic_fail_set("The name is not a picture.");
        return -1;
    }
    if (c->native != NULL) {
        rc = c->native(data, n, w, h, rgba);
        if (rc == 0) {
            pic_fail_clear();
        } else if (rc == -1 && g_fail[0] == '\0') {
            pic_fail_set("The picture data could not be read.");
        }
        return rc;
    }
    if (c->magic == NULL || !c->magic(data, n)) {
        pic_fail_set(header_why(fmt));
        return -1;
    }
    rc = decode_stb(data, n, fmt, w, h, rgba);
    if (rc == 0 && c->adjust != NULL) {
        c->adjust(data, n, *rgba, *w, *h);
    }
    if (rc == 0) {
        pic_fail_clear();
    }
    return rc;
}
