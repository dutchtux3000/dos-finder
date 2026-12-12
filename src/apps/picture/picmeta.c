#include <limits.h>
#include <string.h>
#include "apps/picture/picmeta.h"

static unsigned long
u16(const unsigned char *p, int le)
{
    return le ? p[0] + ((unsigned long)p[1] << 8) : ((unsigned long)p[0] << 8) + p[1];
}

static unsigned long
u32(const unsigned char *p, int le)
{
    return le ? u16(p, 1) + (u16(p + 2, 1) << 16) : (u16(p, 0) << 16) + u16(p + 2, 0);
}

static int
read_at(FILE *fp, unsigned long off, unsigned char *p, size_t n)
{
    return off <= 0x7fffffffUL && off <= (unsigned long)LONG_MAX
           && fseek(fp, (long)off, SEEK_SET) == 0 && fread(p, 1, n, fp) == n;
}

/* First TIFF/BigTIFF IFD. Follow metadata offsets, never pixel strips.
 * File positions must fit a signed 32-bit seek on DOS. */
static int
u64_offset(const unsigned char *p, int le, unsigned long *value)
{
    if (u32(p + (le ? 4 : 0), le) != 0) return 0;
    *value = u32(p + (le ? 0 : 4), le);
    return *value <= 0x7fffffffUL;
}

static void
tiff_info(FILE *fp, const unsigned char *h, PicInfo *out)
{
    unsigned char b[20], sample[2];
    unsigned long off, count, value, tag, type, n, j, bits, samples, photo;
    unsigned long k, pos, entry_size, count_size, inline_size;
    int le, big, have_bits, have_samples;

    le = h[0] == 'I';
    if (!((le && h[1] == 'I') || (h[0] == 'M' && h[1] == 'M'))) return;
    big = u16(h + 2, le) == 43;
    if (big) {
        if (u16(h + 4, le) != 8 || u16(h + 6, le) != 0 || !read_at(fp, 8, b, 8)
            || !u64_offset(b, le, &off)) {
            return;
        }
    } else {
        if (u16(h + 2, le) != 42) return;
        off = u32(h + 4, le);
    }
    count_size = big ? 8 : 2;
    entry_size = big ? 20 : 12;
    inline_size = big ? 8 : 4;
    if (off > 0x7fffffffUL - count_size || !read_at(fp, off, b, (size_t)count_size)) {
        return;
    }
    if (big) {
        if (!u64_offset(b, le, &count) || count > 65535) return;
    } else {
        count = u16(b, le);
    }
    if (count > (0x7fffffffUL - off - count_size) / entry_size) return;
    bits = samples = 1; /* TIFF defaults: bilevel, one sample. */
    photo = 0;
    have_bits = have_samples = 1;
    for (j = 0; j < count; j++) {
        if (!read_at(fp, off + count_size + j * entry_size, b, (size_t)entry_size)) {
            memset(out, 0, sizeof(*out));
            return;
        }
        tag = u16(b, le);
        if (tag != 256 && tag != 257 && tag != 258 && tag != 262 && tag != 277) {
            continue;
        }
        type = u16(b + 2, le);
        if (big) {
            if (!u64_offset(b + 4, le, &n)) {
                n = 0;
            }
        } else {
            n = u32(b + 4, le);
        }
        if ((type != 3 && type != 4 && type != 16) || n == 0) {
            if (tag == 258) {
                have_bits = 0;
            }
            if (tag == 277) {
                have_samples = 0;
            }
            continue;
        }
        pos = big ? 12 : 8;
        if (type == 3 && n <= inline_size / 2) {
            value = u16(b + pos, le);
            for (k = 1; tag == 258 && k < n; k++) {
                if (value != u16(b + pos + k * 2, le)) {
                    have_bits = 0;
                }
            }
        } else if (type == 4 && n == 1) {
            value = u32(b + pos, le);
        } else if (big && type == 16 && n == 1) {
            if (!u64_offset(b + pos, le, &value)) continue;
        } else if (tag == 258 && type == 3 && n <= 64) {
            if (big) {
                if (!u64_offset(b + pos, le, &pos)) {
                    have_bits = 0;
                    continue;
                }
            } else {
                pos = u32(b + pos, le);
            }
            value = 0;
            if (pos > 0x7fffffffUL - n * 2) {
                have_bits = 0;
                continue;
            }
            for (k = 0; k < n; k++) {
                if (!read_at(fp, pos + k * 2, sample, 2)
                    || (k != 0 && value != u16(sample, le))) {
                    have_bits = 0;
                    break;
                }
                value = u16(sample, le);
            }
        } else {
            if (tag == 258) {
                have_bits = 0;
            }
            if (tag == 277) {
                have_samples = 0;
            }
            continue;
        }
        if (tag == 256) {
            out->width = value;
        }
        if (tag == 257) {
            out->height = value;
        }
        if (tag == 258) {
            bits = value;
        }
        if (tag == 277) {
            samples = value;
        }
        if (tag == 262) {
            photo = value;
        }
    }
    if (photo == 3) {
        out->depth = 8;
        out->palette = 1;
    } else if (have_bits && have_samples && bits > 0 && bits <= 64 && samples > 0
               && samples <= 64) {
        out->depth = (int)(bits * samples);
    }
}

static void
jpeg_info(FILE *fp, PicInfo *out)
{
    unsigned char b[8];
    unsigned long off, len;
    int marker, c;

    off = 2;
    /* Skip length-delimited segments, including large EXIF/ICC blocks. */
    while (read_at(fp, off, b, 2) && b[0] == 0xff) {
        marker = b[1];
        off += 2;
        while (marker == 0xff) {
            c = fgetc(fp);
            if (c == EOF) return;
            marker = c;
            off++;
        }
        if (marker == 0xda || marker == 0xd9 || marker == 0) return;
        if (marker == 1 || (marker >= 0xd0 && marker <= 0xd7)) continue;
        if (!read_at(fp, off, b, 2)) return;
        len = u16(b, 0);
        if (len < 2) return;
        if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8
            && marker != 0xcc) {
            if (len < 8 || !read_at(fp, off, b, 8)) return;
            out->height = u16(b + 3, 0);
            out->width = u16(b + 5, 0);
            if (b[2] && b[7] && len >= 8UL + 3UL * b[7]) {
                out->depth = b[2] * b[7];
            }
            return;
        }
        off += len;
    }
}

void
pic_read_info(FILE *fp, int fmt, PicInfo *out)
{
    unsigned char h[128];
    size_t n;
    unsigned long dib, v;
    int channels, type, bits;

    memset(out, 0, sizeof(*out));
    if (fp == NULL || fseek(fp, 0, SEEK_SET) != 0) return;
    n = fread(h, 1, sizeof(h), fp);
    if (fmt == PIC_FMT_BMP && n >= 26 && h[0] == 'B' && h[1] == 'M') {
        dib = u32(h + 14, 1);
        if (dib == 12) {
            out->width = u16(h + 18, 1);
            out->height = u16(h + 20, 1);
            out->depth = (int)u16(h + 24, 1);
        } else if (dib >= 40 && n >= 54) {
            out->width = u32(h + 18, 1);
            v = u32(h + 22, 1);
            out->height = v & 0x80000000UL ? ((~v & 0xffffffffUL) + 1) : v;
            out->depth = (int)u16(h + 28, 1);
            if (out->width & 0x80000000UL) {
                out->width = 0;
            }
        }
        out->palette = out->depth > 0 && out->depth <= 8;
    } else if (fmt == PIC_FMT_PCX && n >= 128 && h[0] == 10 && h[2] <= 1
               && u16(h + 8, 1) >= u16(h + 4, 1) && u16(h + 10, 1) >= u16(h + 6, 1)) {
        out->width = u16(h + 8, 1) - u16(h + 4, 1) + 1;
        out->height = u16(h + 10, 1) - u16(h + 6, 1) + 1;
        if ((h[3] == 1 || h[3] == 2 || h[3] == 4 || h[3] == 8) && h[65] > 0
            && h[65] <= 4) {
            out->depth = h[3] * h[65];
            out->palette = out->depth <= 8 && u16(h + 68, 1) != 2;
        }
    } else if (fmt == PIC_FMT_PNG && n >= 33 && memcmp(h, "\211PNG\r\n\032\n", 8) == 0
               && u32(h + 8, 0) == 13 && memcmp(h + 12, "IHDR", 4) == 0) {
        out->width = u32(h + 16, 0);
        out->height = u32(h + 20, 0);
        type = h[25];
        channels = type == 0 || type == 3 ? 1
                   : type == 2            ? 3
                   : type == 4            ? 2
                   : type == 6            ? 4
                                          : 0;
        if (h[24] == 1 || h[24] == 2 || h[24] == 4 || h[24] == 8 || h[24] == 16) {
            out->depth = channels * h[24];
            out->palette = type == 3;
        }
    } else if (fmt == PIC_FMT_GIF && n >= 13
               && (memcmp(h, "GIF87a", 6) == 0 || memcmp(h, "GIF89a", 6) == 0)) {
        out->width = u16(h + 6, 1);
        out->height = u16(h + 8, 1);
        out->depth = 8;
        out->palette = 1;
    } else if (fmt == PIC_FMT_TGA && n >= 18 && h[1] <= 1
               && (h[2] == 1 || h[2] == 2 || h[2] == 3 || h[2] == 9 || h[2] == 10
                   || h[2] == 11)) {
        out->width = u16(h + 12, 1);
        out->height = u16(h + 14, 1);
        if (h[16] == 8 || h[16] == 15 || h[16] == 16 || h[16] == 24 || h[16] == 32) {
            out->depth = h[16];
            out->palette = h[1] == 1;
        }
    } else if (fmt == PIC_FMT_JPG && n >= 2 && h[0] == 0xff && h[1] == 0xd8) {
        jpeg_info(fp, out);
    } else if (fmt == PIC_FMT_TIF && n >= 8) {
        tiff_info(fp, h, out);
    } else if (fmt == PIC_FMT_PIC && n >= 104 && memcmp(h, "\123\200\366\064", 4) == 0
               && memcmp(h + 88, "PICT", 4) == 0) {
        out->width = u16(h + 92, 0);
        out->height = u16(h + 94, 0);
    } else if (fmt == PIC_FMT_PSD && n >= 26 && memcmp(h, "8BPS", 4) == 0
               && (u16(h + 4, 0) == 1 || u16(h + 4, 0) == 2)) {
        /* Version 2 is PSB. Info still reports the header. The
         * decoder opens version 1 RGB only. Depth is bits per
         * channel times the channel count, including alpha. */
        out->height = u32(h + 14, 0);
        out->width = u32(h + 18, 0);
        channels = (int)u16(h + 12, 0);
        bits = (int)u16(h + 22, 0);
        type = (int)u16(h + 24, 0);
        if (channels > 0 && channels <= 56 && bits > 0 && bits <= 32) {
            out->depth = channels * bits;
            out->palette = type == 2;
        }
    } else if (fmt == PIC_FMT_PCD && read_at(fp, 2048, h, 7)
               && memcmp(h, "PCD_IPI", 7) == 0 && read_at(fp, 0x0e02, h, 1)) {
        out->width = (h[0] & 1) ? 512 : 768;
        out->height = (h[0] & 1) ? 768 : 512;
    }
    if (out->width == 0 || out->height == 0) {
        out->width = out->height = 0;
    }
}
