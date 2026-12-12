/* stb_image for BMP, PNG, GIF, TGA, Softimage PIC, and PSD.
 * JPEG shares the STB module and has its own stb_image configuration. */
#include <stdlib.h>
#include <string.h>
#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"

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
#define STBI_NO_JPEG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PNM
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

static int
edge_ok(int w, int h)
{
    if (w <= 0 || h <= 0 || w > PIC_MAX_EDGE || h > PIC_MAX_EDGE) {
        return 0;
    }
    return 1;
}

static const char *
header_why(int fmt)
{
    if (fmt == PIC_FMT_BMP) {
        return "It does not start with a BMP header.";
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
    if (fmt == PIC_FMT_PSD) {
        return "It does not start with a PSD header.";
    }
    return "It does not start with a picture header.";
}

static const char *
damage_why(int fmt)
{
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
    if (fmt == PIC_FMT_PSD) {
        return "The PSD data is damaged.";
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
    if (strstr(why, "not supported") != NULL || strstr(why, "unsupported") != NULL
        || strstr(why, "Unsupported") != NULL || strstr(why, "not in RGB") != NULL
        || strstr(why, "bit depth is not") != NULL
        || strstr(why, "unknown compression") != NULL) {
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
stb_load_note(unsigned long done, unsigned long total)
{
    if (pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture", done, total)) {
        return 0;
    }
    return 1;
}

static int
decode_stb_pixels(const unsigned char *data, long n, int fmt, int *w, int *h,
                  unsigned char **rgba)
{
    int tw, th;
    unsigned char *px;

    if (n <= 0 || n > 0x7fffffffL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    stbi__load_stop = 0;
    stbi__load_progress = stb_load_note;
    pic_load_set_cancelable(1);
    px = stbi_load_from_memory(data, (int)n, &tw, &th, NULL, 4);
    pic_load_set_cancelable(0);
    stbi__load_progress = NULL;
    if (pic_load_cancelled()) {
        if (px != NULL) {
            stbi_image_free(px);
        }
        pic_fail_clear();
        return -1;
    }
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
magic_png(const unsigned char *data, long n)
{
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    return n >= 8 && memcmp(data, sig, 8) == 0;
}

static int
magic_gif(const unsigned char *data, long n)
{
    return n >= 6 && data[0] == 'G' && data[1] == 'I' && data[2] == 'F'
           && data[3] == '8' && (data[4] == '7' || data[4] == '9') && data[5] == 'a';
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
        if (cmsz != 8 && cmsz != 15 && cmsz != 16 && cmsz != 24 && cmsz != 32) {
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
tga_honor_alpha_bits(const unsigned char *data, long n, unsigned char *rgba, int w,
                     int h)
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
    return n >= 92 && data[0] == 0x53 && data[1] == 0x80 && data[2] == 0xF6
           && data[3] == 0x34 && data[88] == 'P' && data[89] == 'I' && data[90] == 'C'
           && data[91] == 'T';
}

static int
be16(const unsigned char *p)
{
    return ((int)p[0] << 8) | (int)p[1];
}

static unsigned long
be32(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16)
           | ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

/* Photoshop PSD. stb_image reads the flattened composite, not layers.
 * The fixed header is 26 bytes and starts with 8BPS. RGB only.
 * 8-bit samples may be raw or PackBits RLE. 16-bit samples must be
 * raw; stb_image would unpack 16-bit RLE as 8-bit samples. Partial
 * alpha is matted on white in the file, and stb_image restores
 * straight alpha. Channels after the first four are left unread.
 * Version 2 (PSB), other color modes, and ZIP compression fail
 * inside stb_image. */
static int
magic_psd(const unsigned char *data, long n)
{
    return n >= 26 && data[0] == '8' && data[1] == 'B' && data[2] == 'P'
           && data[3] == 'S';
}

/* Offset of the compression word, after the three length-prefixed
 * sections. 0 when those sections do not fit in the file. */
static int
psd_compression_at(const unsigned char *data, long n, unsigned long *off_out)
{
    unsigned long off, len, size;
    int i;

    if (n < 26) {
        return 0;
    }
    size = (unsigned long)n;
    off = 26;
    for (i = 0; i < 3; i++) {
        if (off > size - 4ul) {
            return 0;
        }
        len = be32(data + off);
        if (len > size - off - 4ul) {
            return 0;
        }
        off += 4ul + len;
    }
    if (off > size - 2ul) {
        return 0;
    }
    *off_out = off;
    return 1;
}

static int
decode_psd(const unsigned char *data, long n, int *w, int *h, unsigned char **rgba)
{
    unsigned long off;

    if (!magic_psd(data, n)) {
        pic_fail_set(header_why(PIC_FMT_PSD));
        return -1;
    }
    if (!psd_compression_at(data, n, &off)) {
        pic_fail_set(damage_why(PIC_FMT_PSD));
        return -1;
    }
    /* 16-bit RLE is stored as bytes. stb_image writes each byte as
     * one sample, so the picture would be the wrong width. */
    if (be16(data + 22) == 16 && be16(data + off) == 1) {
        pic_fail_set("This picture uses a feature that is not supported.");
        return -1;
    }
    return decode_stb_pixels(data, n, PIC_FMT_PSD, w, h, rgba);
}

typedef int (*PicMagic)(const unsigned char *data, long n);
typedef int (*PicNative)(const unsigned char *data, long n, int *w, int *h,
                         unsigned char **rgba);
typedef void (*PicAdjust)(const unsigned char *data, long n, unsigned char *rgba, int w,
                          int h);

/* PSD supplies its own header and compression checks. */
typedef struct {
    int fmt;
    PicMagic magic;
    PicNative native;
    PicAdjust adjust;
} StbFormat;

static const StbFormat g_stb_formats[] = {
    {PIC_FMT_BMP, magic_bmp, NULL, NULL},
    {PIC_FMT_PNG, magic_png, NULL, NULL},
    {PIC_FMT_GIF, magic_gif, NULL, NULL},
    {PIC_FMT_TGA, magic_tga, NULL, tga_honor_alpha_bits},
    {PIC_FMT_PIC, magic_pic, NULL, NULL},
    {PIC_FMT_PSD, NULL, decode_psd, NULL}};

static const StbFormat *
codec_of(int fmt)
{
    int i;

    for (i = 0; i < (int)(sizeof(g_stb_formats) / sizeof(g_stb_formats[0])); i++) {
        if (g_stb_formats[i].fmt == fmt) {
            return &g_stb_formats[i];
        }
    }
    return NULL;
}

static int
decode(const unsigned char *data, long n, int fmt, int *w, int *h, unsigned char **rgba,
       unsigned char **mono)
{
    const StbFormat *c;
    int rc;

    (void)mono;
    if (fmt == PIC_FMT_JPG) {
        return pic_decode_jpeg(data, n, w, h, rgba);
    }
    c = codec_of(fmt);
    if (c == NULL) {
        return -1;
    }
    if (c->native != NULL) {
        return c->native(data, n, w, h, rgba);
    }
    if (c->magic == NULL || !c->magic(data, n)) {
        pic_fail_set(header_why(fmt));
        return -1;
    }
    rc = decode_stb_pixels(data, n, fmt, w, h, rgba);
    if (rc == 0 && c->adjust != NULL) {
        c->adjust(data, n, *rgba, *w, *h);
    }
    return rc;
}

const PicCodec pic_codec_stb = {decode, pic_jpeg_decode, pic_jpeg_emit, pic_jpeg_close};
