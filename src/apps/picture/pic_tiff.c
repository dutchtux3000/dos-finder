/* TIFF via libtiff 4.7.2. gnu11, the same dialect as the application.
 * Other files do not include tiffio.h. The caller already read the file through
 * plat_host_path. TIFFClientOpen walks that buffer. The first image
 * is drawn upright. A later page is left unread. 32-bit IEEE float
 * samples are scaled from the 0..1 range into 8-bit color. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"
#include "platform/plat.h"
#include "tiffio.h"

int finder_tiff_rows(unsigned long done, unsigned long total);

int
finder_tiff_rows(unsigned long done, unsigned long total)
{
    if (pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                            done, total)) {
        return 0;
    }
    return 1;
}

typedef struct {
    const unsigned char *p;
    toff_t n;
    toff_t off;
} TiffMem;

static tmsize_t
mem_read(thandle_t handle, void *buf, tmsize_t size)
{
    TiffMem *m;
    toff_t left;

    m = (TiffMem *)handle;
    if (buf == NULL || size <= 0 || m->off >= m->n) {
        return 0;
    }
    left = m->n - m->off;
    if ((uint64_t)size > left) {
        size = (tmsize_t)left;
    }
    if (m->off > (toff_t)(size_t)-1) {
        return 0;
    }
    memcpy(buf, m->p + (size_t)m->off, (size_t)size);
    m->off += (toff_t)size;
    return size;
}

static tmsize_t
mem_write(thandle_t handle, void *buf, tmsize_t size)
{
    (void)handle;
    (void)buf;
    (void)size;
    return 0;
}

static toff_t
mem_seek(thandle_t handle, toff_t off, int whence)
{
    TiffMem *m;
    toff_t next;

    m = (TiffMem *)handle;
    if (whence == SEEK_SET) {
        next = off;
    } else if (whence == SEEK_CUR) {
        if (off > (toff_t)-1 - m->off) {
            return (toff_t)-1;
        }
        next = m->off + off;
    } else if (whence == SEEK_END) {
        if (off > (toff_t)-1 - m->n) {
            return (toff_t)-1;
        }
        next = m->n + off;
    } else {
        return (toff_t)-1;
    }
    m->off = next;
    return next;
}

static int
mem_close(thandle_t handle)
{
    (void)handle;
    return 0;
}

static toff_t
mem_size(thandle_t handle)
{
    return ((TiffMem *)handle)->n;
}

/* The file is already one buffer. Mapping it lets libtiff read a
 * tile in place. Without a map, an uncompressed tile whose size is
 * not a multiple of 1024 is rejected: the read buffer is rounded up
 * and then compared with the real tile size. libtiff does not write
 * this mapping when the fill order matches the host. */
static int
mem_map(thandle_t handle, void **base, toff_t *size)
{
    TiffMem *m;

    m = (TiffMem *)handle;
    if (base == NULL || size == NULL || m->p == NULL || m->n == 0) {
        return 0;
    }
    /* tif_size is a signed tmsize_t. A larger map trips an assert. */
    if (m->n > (toff_t)0x7fffffff) {
        return 0;
    }
    *base = (void *)m->p;
    *size = m->n;
    return 1;
}

static void
mem_unmap(thandle_t handle, void *base, toff_t size)
{
    (void)handle;
    (void)base;
    (void)size;
}

/* libtiff's RGBA raster stores premultiplied color. pic_over_white
 * composites straight alpha, the same way the other codecs do. */
static unsigned char
straight(unsigned int pre, unsigned int a)
{
    unsigned int v;

    if (a == 0 || a >= 255u) {
        return (unsigned char)pre;
    }
    v = (pre * 255u + a / 2u) / a;
    if (v > 255u) {
        v = 255u;
    }
    return (unsigned char)v;
}

/* First libtiff error for this decode. Warnings stay quiet. */
static char g_tiff_msg[160];

static void
tiff_capture(const char *module, const char *fmt, va_list ap)
{
    (void)module;
    if (g_tiff_msg[0] != '\0' || fmt == NULL) {
        return;
    }
    if (vsnprintf(g_tiff_msg, sizeof(g_tiff_msg), fmt, ap) < 0) {
        g_tiff_msg[0] = '\0';
    }
}

static void
arm_tiff(void)
{
    g_tiff_msg[0] = '\0';
    TIFFSetErrorHandler(tiff_capture);
    TIFFSetWarningHandler(NULL);
}

/* Map the first libtiff line to one Finder sentence. A memory
 * failure returns -2 and leaves the sentence empty. */
static int
tiff_why(const char *fallback)
{
    const char *m;

    m = g_tiff_msg;
    if (m[0] == '\0') {
        pic_fail_set(fallback);
        return -1;
    }
    if (strstr(m, "No space") != NULL || strstr(m, "memory") != NULL
        || strstr(m, "allocation") != NULL) {
        pic_fail_clear();
        return -2;
    }
    if (strstr(m, "not configured") != NULL
        || strstr(m, "not implemented") != NULL
        || strstr(m, "Compression scheme") != NULL) {
        pic_fail_set("This compression is not supported.");
        return -1;
    }
    if (strstr(m, "bad magic") != NULL || strstr(m, "Not a TIFF") != NULL) {
        pic_fail_set("It is not a TIFF file.");
        return -1;
    }
    if (strstr(m, "too large") != NULL || strstr(m, "too wide") != NULL) {
        pic_fail_set("The picture is too large.");
        return -1;
    }
    if (strstr(m, "32-bit samples") != NULL) {
        pic_fail_set("This TIFF uses 32-bit samples.");
        return -1;
    }
    if (strstr(m, "floating-point") != NULL) {
        pic_fail_set("This TIFF uses floating-point samples.");
        return -1;
    }
    if (strstr(m, "-bit samples") != NULL) {
        pic_fail_set("This TIFF uses a sample size that is not supported.");
        return -1;
    }
    pic_fail_set(fallback);
    return -1;
}

/* The RGBA reader accepts 1, 2, 4, 8, and 16-bit integers. */
static const char *
sample_why(TIFF *tif)
{
    uint16_t bps, fmt;

    bps = 1;
    fmt = SAMPLEFORMAT_UINT;
    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bps);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLEFORMAT, &fmt);
    if (fmt == SAMPLEFORMAT_IEEEFP || fmt == SAMPLEFORMAT_COMPLEXIEEEFP) {
        if (bps == 32) {
            return "This TIFF uses 32-bit floating-point samples.";
        }
        return "This TIFF uses floating-point samples.";
    }
    if (bps == 32) {
        return "This TIFF uses 32-bit samples.";
    }
    if (bps != 1 && bps != 2 && bps != 4 && bps != 8 && bps != 16) {
        return "This TIFF uses a sample size that is not supported.";
    }
    return NULL;
}

static int
is_fp32(TIFF *tif)
{
    uint16_t bps, fmt;

    bps = 1;
    fmt = SAMPLEFORMAT_UINT;
    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bps);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLEFORMAT, &fmt);
    return bps == 32 && fmt == SAMPLEFORMAT_IEEEFP;
}

static float
f_at(const unsigned char *p)
{
    float v;

    memcpy(&v, p, sizeof(v));
    return v;
}

/* Samples are display values in 0..1. Anything outside that clamps. */
static unsigned char
f_to_u8(float v)
{
    float s;

    if (!(v > 0.f)) {
        return 0;
    }
    if (v >= 1.f) {
        return 255;
    }
    s = v * 255.f + 0.5f;
    if (s > 255.f) {
        return 255;
    }
    return (unsigned char)s;
}

/* Match the flips TIFFReadRGBAImageOriented applies for TOPLEFT. */
static unsigned char *
fp_dst(unsigned char *out, uint32_t iw, uint32_t ih, uint16_t orient,
       uint32_t x, uint32_t y)
{
    uint32_t dx, dy;

    dx = x;
    dy = y;
    if (orient == ORIENTATION_TOPRIGHT || orient == ORIENTATION_RIGHTTOP
        || orient == ORIENTATION_BOTRIGHT || orient == ORIENTATION_RIGHTBOT) {
        dx = iw - 1u - x;
    }
    if (orient == ORIENTATION_BOTLEFT || orient == ORIENTATION_LEFTBOT
        || orient == ORIENTATION_BOTRIGHT || orient == ORIENTATION_RIGHTBOT) {
        dy = ih - 1u - y;
    }
    (void)ih;
    return out + ((unsigned long)dy * (unsigned long)iw + dx) * 4ul;
}

/* sample points at the first channel. The next channel is step bytes on. */
static void
fp_put(unsigned char *out, uint32_t iw, uint32_t ih, uint16_t orient,
       uint32_t x, uint32_t y, const unsigned char *sample, int step,
       int spp, int ncolor, int white, int assoc)
{
    float r, g, b, a;
    unsigned char *p, ur, ug, ub;

    if (ncolor == 1) {
        r = f_at(sample);
        g = r;
        b = r;
    } else {
        r = f_at(sample);
        g = f_at(sample + step);
        b = f_at(sample + step * 2);
    }
    if (spp > ncolor) {
        a = f_at(sample + step * ncolor);
    } else {
        a = 1.f;
    }
    if (assoc && a > 0.f && a < 1.f) {
        r /= a;
        g /= a;
        b /= a;
    }
    ur = f_to_u8(r);
    ug = f_to_u8(g);
    ub = f_to_u8(b);
    if (white) {
        ur = (unsigned char)(255u - ur);
        ug = (unsigned char)(255u - ug);
        ub = (unsigned char)(255u - ub);
    }
    p = fp_dst(out, iw, ih, orient, x, y);
    p[0] = ur;
    p[1] = ug;
    p[2] = ub;
    p[3] = (spp > ncolor) ? f_to_u8(a) : 255;
}

static int
decode_fp32(TIFF *tif, uint32_t iw, uint32_t ih, unsigned char **rgba)
{
    uint16_t spp, photo, orient, planar, extra_n;
    const uint16_t *extra;
    unsigned char *out, *buf;
    uint32_t x, y, col, row, tw, th, xx, yy;
    unsigned long bytes, need;
    tmsize_t span, got;
    int ncolor, white, assoc, separate;
    int tiled;

    spp = 1;
    photo = PHOTOMETRIC_MINISBLACK;
    orient = ORIENTATION_TOPLEFT;
    planar = PLANARCONFIG_CONTIG;
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLESPERPIXEL, &spp);
    TIFFGetFieldDefaulted(tif, TIFFTAG_PHOTOMETRIC, &photo);
    TIFFGetFieldDefaulted(tif, TIFFTAG_ORIENTATION, &orient);
    TIFFGetFieldDefaulted(tif, TIFFTAG_PLANARCONFIG, &planar);
    white = 0;
    if (photo == PHOTOMETRIC_MINISBLACK) {
        ncolor = 1;
    } else if (photo == PHOTOMETRIC_MINISWHITE) {
        ncolor = 1;
        white = 1;
    } else if (photo == PHOTOMETRIC_RGB) {
        ncolor = 3;
    } else {
        pic_fail_set("This picture uses a feature that is not supported.");
        return -1;
    }
    if (spp < (uint16_t)ncolor) {
        pic_fail_set("The TIFF data is damaged.");
        return -1;
    }
    extra_n = 0;
    extra = NULL;
    assoc = 0;
    if (TIFFGetField(tif, TIFFTAG_EXTRASAMPLES, &extra_n, &extra) == 1
        && extra_n > 0 && extra != NULL
        && extra[0] == EXTRASAMPLE_ASSOCALPHA) {
        assoc = 1;
    }
    separate = planar == PLANARCONFIG_SEPARATE;
    if (separate) {
        pic_fail_set("This picture uses a feature that is not supported.");
        return -1;
    }
    if (iw == 0
        || (unsigned long)spp > ((unsigned long)-1 / 4ul) / (unsigned long)iw) {
        pic_fail_set("The picture is too large.");
        return -2;
    }
    tiled = TIFFIsTiled(tif);
    if (tiled) {
        tw = 0;
        th = 0;
        if (!TIFFGetField(tif, TIFFTAG_TILEWIDTH, &tw)
            || !TIFFGetField(tif, TIFFTAG_TILELENGTH, &th)
            || tw == 0 || th == 0
            || (unsigned long)th > (unsigned long)-1 / (unsigned long)tw
            || (unsigned long)spp
               > ((unsigned long)-1 / 4ul)
                     / ((unsigned long)tw * (unsigned long)th)) {
            pic_fail_set("The TIFF data is damaged.");
            return -1;
        }
        span = TIFFTileSize(tif);
        need = (unsigned long)tw * (unsigned long)th * (unsigned long)spp * 4ul;
    } else {
        tw = 0;
        th = 0;
        span = TIFFScanlineSize(tif);
        need = (unsigned long)iw * (unsigned long)spp * 4ul;
    }
    if (span <= 0 || (unsigned long)span < need
        || (unsigned long)span > (unsigned long)-1 / 4ul) {
        pic_fail_set("The TIFF data is damaged.");
        return -1;
    }
    bytes = (unsigned long)iw * (unsigned long)ih * 4ul;
    out = (unsigned char *)pic_block_alloc(bytes);
    buf = (unsigned char *)pic_block_alloc((unsigned long)span);
    if (out == NULL || buf == NULL) {
        pic_block_free(out);
        pic_block_free(buf);
        pic_fail_clear();
        return -2;
    }
    pic_load_set_cancelable(1);
    if (!tiled) {
        for (y = 0; y < ih; y++) {
            if ((y & 7) == 0 || y + 1 == ih) {
                if (!finder_tiff_rows((unsigned long)(y + 1),
                                      (unsigned long)ih)) {
                    pic_load_set_cancelable(0);
                    pic_block_free(out);
                    pic_block_free(buf);
                    return -1;
                }
            }
            if (TIFFReadScanline(tif, buf, y, 0) != 1) {
                pic_load_set_cancelable(0);
                pic_block_free(out);
                pic_block_free(buf);
                return tiff_why("The TIFF data is damaged.");
            }
            for (x = 0; x < iw; x++) {
                fp_put(out, iw, ih, orient, x, y,
                       buf + ((unsigned long)x * (unsigned long)spp) * 4ul,
                       4, (int)spp, ncolor, white, assoc);
            }
        }
    } else {
        for (row = 0; row < ih; row += th) {
            if (!finder_tiff_rows((unsigned long)row, (unsigned long)ih)) {
                pic_load_set_cancelable(0);
                pic_block_free(out);
                pic_block_free(buf);
                return -1;
            }
            for (col = 0; col < iw; col += tw) {
                got = TIFFReadEncodedTile(
                    tif, TIFFComputeTile(tif, col, row, 0, 0), buf, span);
                if (got < 0) {
                    pic_load_set_cancelable(0);
                    pic_block_free(out);
                    pic_block_free(buf);
                    return tiff_why("The TIFF data is damaged.");
                }
                for (yy = row; yy < ih && yy - row < th; yy++) {
                    for (xx = col; xx < iw && xx - col < tw; xx++) {
                        fp_put(out, iw, ih, orient, xx, yy,
                               buf + (((unsigned long)(yy - row) * tw
                                       + (unsigned long)(xx - col))
                                      * (unsigned long)spp) * 4ul,
                               4, (int)spp, ncolor, white, assoc);
                    }
                }
            }
        }
    }
    pic_load_set_cancelable(0);
    pic_block_free(buf);
    *rgba = out;
    return 0;
}

/* LibTIFF returns scanlines MSB first regardless of the file's fill order.
 * Keep black/white data packed all the way to the viewer. Most scans have
 * byte-aligned widths and can be decoded straight into the final buffer. */
static int
decode_mono(TIFF *tif, uint32_t iw, uint32_t ih, uint16_t photo,
            uint16_t orient, unsigned char **mono)
{
    unsigned char *out, *row, *dst;
    unsigned long bytes, stride, i, bit, started;
    uint32_t x, y, dx, dy;
    int direct, flip_x, flip_y, white, rc;

    bytes = ((unsigned long)iw * (unsigned long)ih + 7ul) / 8ul;
    stride = ((unsigned long)iw + 7ul) / 8ul;
    flip_x = orient == ORIENTATION_TOPRIGHT || orient == ORIENTATION_BOTRIGHT;
    flip_y = orient == ORIENTATION_BOTLEFT || orient == ORIENTATION_BOTRIGHT;
    direct = !flip_x && (iw & 7u) == 0;
    started = plat_msec();
    plat_log("tiff mono allocate begin bytes=%lu row_bytes=%lu", bytes,
             direct ? 0ul : stride);
    out = (unsigned char *)pic_block_alloc(bytes);
    row = direct ? NULL : (unsigned char *)pic_block_alloc(stride);
    if (out == NULL || (!direct && row == NULL)) {
        pic_block_free(out);
        pic_block_free(row);
        plat_log_step(started, "tiff mono allocate result=failed");
        pic_fail_clear();
        return -2;
    }
    plat_log_step(started, "tiff mono allocate result=ok");
    if (!direct) {
        memset(out, 0, (size_t)bytes);
    }
    started = plat_msec();
    plat_log("tiff mono decode begin direct=%d", direct);
    rc = 0;
    pic_load_set_cancelable(1);
    for (y = 0; y < ih; y++) {
        if ((y & 7u) == 0 || y + 1u == ih) {
            if (!finder_tiff_rows((unsigned long)(y + 1u), (unsigned long)ih)) {
                rc = -1;
                break;
            }
        }
        dy = flip_y ? ih - 1u - y : y;
        dst = direct ? out + (unsigned long)dy * stride : row;
        if (TIFFReadScanline(tif, dst, y, 0) != 1) {
            rc = tiff_why("The TIFF data is damaged.");
            break;
        }
        if (!direct) {
            for (x = 0; x < iw; x++) {
                white = (row[x >> 3] >> (7u - (x & 7u))) & 1u;
                if (photo == PHOTOMETRIC_MINISWHITE) {
                    white = !white;
                }
                if (white) {
                    dx = flip_x ? iw - 1u - x : x;
                    bit = (unsigned long)dy * (unsigned long)iw + dx;
                    out[bit >> 3] |= (unsigned char)(0x80u >> (bit & 7ul));
                }
            }
        }
    }
    if (rc == 0 && direct && photo == PHOTOMETRIC_MINISWHITE) {
        for (i = 0; i < bytes; i++) {
            if ((i & 16383ul) == 0) {
                if (!finder_tiff_rows(i, bytes)) {
                    rc = -1;
                    break;
                }
            }
            out[i] ^= 255u;
        }
        if (rc == 0 && !finder_tiff_rows(bytes, bytes)) {
            rc = -1;
        }
    }
    pic_load_set_cancelable(0);
    pic_block_free(row);
    plat_log_step(started, "tiff mono decode result=%d bytes=%lu", rc, bytes);
    if (rc != 0) {
        pic_block_free(out);
        return rc;
    }
    *mono = out;
    return 0;
}

static int
decode_tiff(const unsigned char *data, long n, int *w, int *h,
                unsigned char **rgba, unsigned char **mono)
{
    TiffMem mem;
    TIFF *tif;
    uint32_t iw, ih, npx, i, px;
    unsigned long bytes, started;
    uint32_t *raster;
    unsigned char *out, a;
    const char *why;
    int rc;
    uint16_t compression, bps, spp, photo, orient, sample_format, nextra;
    const uint16_t *extra;
    uint32_t rows;

    if (data == NULL || w == NULL || h == NULL || rgba == NULL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    *rgba = NULL;
    *w = 0;
    *h = 0;
    if (n < 8) {
        pic_fail_set("It is not a TIFF file.");
        return -1;
    }
    arm_tiff();
    mem.p = data;
    mem.n = (toff_t)n;
    mem.off = 0;
    started = plat_msec();
    plat_log("tiff header begin bytes=%ld", n);
    tif = TIFFClientOpen("picture", "r", (thandle_t)&mem,
                          mem_read, mem_write, mem_seek, mem_close, mem_size,
                          mem_map, mem_unmap);
    if (tif == NULL) {
        plat_log_step(started, "tiff header result=failed");
        return tiff_why("It is not a TIFF file.");
    }
    iw = 0;
    ih = 0;
    if (!TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &iw)
        || !TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &ih)
        || iw == 0 || ih == 0) {
        TIFFClose(tif);
        return tiff_why("The TIFF header has no size.");
    }
    if (iw > (uint32_t)PIC_MAX_EDGE || ih > (uint32_t)PIC_MAX_EDGE) {
        TIFFClose(tif);
        pic_fail_set("The picture is too large.");
        return -1;
    }
    if ((unsigned long)iw > (unsigned long)-1 / (unsigned long)ih
        || (unsigned long)iw * (unsigned long)ih > (unsigned long)-1 / 4ul) {
        TIFFClose(tif);
        pic_fail_set("The picture is too large.");
        return -2;
    }
    TIFFGetFieldDefaulted(tif, TIFFTAG_COMPRESSION, &compression);
    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bps);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLESPERPIXEL, &spp);
    TIFFGetFieldDefaulted(tif, TIFFTAG_ROWSPERSTRIP, &rows);
    plat_log_step(started,
                  "tiff header result=ok width=%lu height=%lu compression=%u bits=%u samples=%u tiled=%d rows_per_strip=%lu",
                  (unsigned long)iw, (unsigned long)ih,
                  (unsigned)compression, (unsigned)bps, (unsigned)spp,
                  TIFFIsTiled(tif), (unsigned long)rows);
    if (mono != NULL) {
        photo = PHOTOMETRIC_RGB;
        TIFFGetFieldDefaulted(tif, TIFFTAG_PHOTOMETRIC, &photo);
        TIFFGetFieldDefaulted(tif, TIFFTAG_ORIENTATION, &orient);
        TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLEFORMAT, &sample_format);
        nextra = 0;
        TIFFGetField(tif, TIFFTAG_EXTRASAMPLES, &nextra, &extra);
        if (bps == 1 && spp == 1 && nextra == 0
            && sample_format == SAMPLEFORMAT_UINT && !TIFFIsTiled(tif)
            && (photo == PHOTOMETRIC_MINISWHITE || photo == PHOTOMETRIC_MINISBLACK)
            && orient >= ORIENTATION_TOPLEFT && orient <= ORIENTATION_BOTLEFT) {
            rc = decode_mono(tif, iw, ih, photo, orient, mono);
            started = plat_msec();
            TIFFClose(tif);
            plat_log_step(started, "tiff close result=ok");
            if (rc == 0) {
                *w = (int)iw;
                *h = (int)ih;
            }
            return rc;
        }
    }
    if (is_fp32(tif)) {
        started = plat_msec();
        plat_log("tiff float decode begin");
        rc = decode_fp32(tif, iw, ih, rgba);
        plat_log_step(started, "tiff float decode result=%d", rc);
        TIFFClose(tif);
        if (rc == 0) {
            *w = (int)iw;
            *h = (int)ih;
        }
        return rc;
    }
    why = sample_why(tif);
    if (why != NULL) {
        TIFFClose(tif);
        pic_fail_set(why);
        return -1;
    }
    bytes = (unsigned long)iw * (unsigned long)ih * 4ul;
    started = plat_msec();
    plat_log("tiff raster allocate begin bytes=%lu", bytes);
    raster = (uint32_t *)pic_block_alloc(bytes);
    plat_log_step(started, "tiff raster allocate result=%s bytes=%lu",
                  raster != NULL ? "ok" : "failed", bytes);
    if (raster == NULL) {
        TIFFClose(tif);
        pic_fail_clear();
        return -2;
    }
    started = plat_msec();
    plat_log("tiff rgba decode begin");
    pic_load_set_cancelable(1);
    rc = TIFFReadRGBAImageOriented(tif, iw, ih, raster,
                                   ORIENTATION_TOPLEFT, 1);
    pic_load_set_cancelable(0);
    plat_log_step(started, "tiff rgba decode result=%s", rc ? "ok" : "failed");
    if (!rc) {
        pic_block_free(raster);
        TIFFClose(tif);
        if (pic_load_cancelled()) {
            pic_fail_clear();
            return -1;
        }
        return tiff_why("The TIFF data is damaged.");
    }
    started = plat_msec();
    TIFFClose(tif);
    plat_log_step(started, "tiff close result=ok");
    /* Read each packed word before replacing its bytes. This works on
     * either byte order and avoids a second full-size RGBA allocation. */
    out = (unsigned char *)raster;
    npx = iw * ih;
    started = plat_msec();
    plat_log("tiff normalize begin pixels=%lu", (unsigned long)npx);
    pic_load_set_cancelable(1);
    for (i = 0; i < npx; i++) {
        if ((i & 4095u) == 0) {
            if (!finder_tiff_rows((unsigned long)i, (unsigned long)npx)) {
                pic_load_set_cancelable(0);
                pic_block_free(raster);
                return -1;
            }
        }
        px = raster[i];
        a = (unsigned char)TIFFGetA(px);
        out[i * 4] = straight(TIFFGetR(px), a);
        out[i * 4 + 1] = straight(TIFFGetG(px), a);
        out[i * 4 + 2] = straight(TIFFGetB(px), a);
        out[i * 4 + 3] = a;
    }
    if (!finder_tiff_rows((unsigned long)npx, (unsigned long)npx)) {
        pic_load_set_cancelable(0);
        pic_block_free(raster);
        return -1;
    }
    pic_load_set_cancelable(0);
    plat_log_step(started, "tiff normalize result=ok");
    *w = (int)iw;
    *h = (int)ih;
    *rgba = out;
    return 0;
}

static int
decode_and_log(const unsigned char *data, long n, int *w, int *h,
                unsigned char **rgba, unsigned char **mono)
{
    unsigned long started;
    int rc;

    started = plat_msec();
    rc = decode_tiff(data, n, w, h, rgba, mono);
    plat_log_step(started, "tiff decode result=%d error=%s", rc,
                  pic_fail_text()[0] != '\0' ? pic_fail_text()
                    : (rc == -2 ? "not enough memory" : "none"));
    return rc;
}

int
pic_decode_tiff(const unsigned char *data, long n, int *w, int *h,
                unsigned char **rgba)
{
    return decode_and_log(data, n, w, h, rgba, NULL);
}

int
pic_decode_tiff_view(const unsigned char *data, long n, int *w, int *h,
                     unsigned char **rgba, unsigned char **mono)
{
    return decode_and_log(data, n, w, h, rgba, mono);
}
