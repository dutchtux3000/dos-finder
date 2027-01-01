/* IJG libjpeg. Both the raster and viewer paths consume the same rows. */
#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jpeglib.h>
#include <jerror.h>

#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"
#include "platform/plat.h"

typedef struct {
    struct jpeg_decompress_struct image;
    struct jpeg_error_mgr errors;
    struct jpeg_progress_mgr progress;
    jmp_buf trap;
    unsigned char *line;
    int mapping, reusable;
} JpegSession;

static void
fail(j_common_ptr common)
{
    JpegSession *s = (JpegSession *)common;

    longjmp(s->trap, 1);
}

static void
reset_errors(j_common_ptr common)
{
    common->err->msg_code = 0;
    common->err->num_warnings = 0;
}

static void
message(j_common_ptr common, int level)
{
    if (level < 0 && common->err->msg_code == JWRN_JPEG_EOF) {
        fail(common);
    }
}

/* Only the first single-scan baseline pass can restart without a store. */
static int
can_stream(const JpegSession *s)
{
    return s->image.buffered_image && !s->reusable && !pic_load_cancelled();
}

static int
failure(JpegSession *s)
{
    pic_fail_clear();
    if (pic_load_cancelled()) return -1;
    switch (s->errors.msg_code) {
    case JERR_OUT_OF_MEMORY:
        return can_stream(s) ? PIC_JPEG_RETRY_STREAM : -2;
    case JERR_NO_SOI:
        pic_fail_set("It does not start with a JPEG header.");
        break;
    case JERR_TFILE_CREATE:
    case JERR_TFILE_READ:
    case JERR_TFILE_WRITE:
    case JERR_TFILE_SEEK:
        if (can_stream(s)) return PIC_JPEG_RETRY_STREAM;
        pic_fail_set("Cannot use the JPEG temporary file. Check free disk space.");
        break;
    case JERR_FILE_READ:
        pic_fail_set("The file could not be read.");
        break;
    default:
        pic_fail_set("The JPEG data is damaged or unsupported.");
        break;
    }
    return -1;
}

static void
progress(j_common_ptr common)
{
    JpegSession *s = (JpegSession *)common;
    struct jpeg_progress_mgr *p = &s->progress;

    if (!s->mapping
        && pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                               p->pass_counter, p->pass_limit)) {
        fail(common);
    }
}

static void
close_session(void *session)
{
    JpegSession *s = session;

    if (s == NULL) return;
    jpeg_destroy_decompress(&s->image);
    pic_block_free(s->line);
    free(s);
    plat_log("picture jpeg release: used=%lukb", pic_log_used_kb());
}

static int
open_session(FILE *fp, const unsigned char *data, long n, int *w, int *h, void **out)
{
    JpegSession *s;
    struct jpeg_decompress_struct *c;
    int rc;

    *out = NULL;
    *w = *h = 0;
    pic_fail_clear();
    if (!fp && (!data || n < 3 || data[0] != 0xff || data[1] != 0xd8)) {
        pic_fail_set("It does not start with a JPEG header.");
        return -1;
    }
    s = calloc(1, sizeof(*s));
    if (!s) return -2;
    c = &s->image;
    c->err = &s->errors;
    s->errors.reset_error_mgr = reset_errors;
    s->errors.error_exit = fail;
    s->errors.emit_message = message;
    if (setjmp(s->trap)) {
        rc = failure(s);
        close_session(s);
        return rc;
    }
    jpeg_create_decompress(c);
    s->progress.progress_monitor = progress;
    c->progress = &s->progress;
    if (fp) {
        jpeg_stdio_src(c, fp);
    } else {
        jpeg_mem_src(c, data, (unsigned long)n);
    }
    jpeg_read_header(c, 1);
    if (c->image_width > PIC_MAX_EDGE || c->image_height > PIC_MAX_EDGE) {
        close_session(s);
        pic_fail_set("The picture is too large.");
        return -2;
    }
    *w = c->image_width;
    *h = c->image_height;
    *out = s;
    return 0;
}

static int
read_rows(JpegSession *s, unsigned skip, unsigned top, unsigned width, unsigned height,
          PicJpegRow row, void *user)
{
    struct jpeg_decompress_struct *c = &s->image;
    int cmyk = c->output_components == 4;
    unsigned x;

    while (c->output_scanline < top + height) {
        JSAMPROW line = s->line;

        if (!jpeg_read_scanlines(c, &line, 1)) return -1;
        if (c->output_scanline <= top) continue;
        line += skip * c->output_components;
        /* Expand RGB in place, starting at the end of the row. */
        for (x = width; x > 0; x--) {
            unsigned char *dst = line + 4 * (x - 1);

            if (cmyk) {
                unsigned i, invert = c->saw_Adobe_marker ? 0 : 255;

                for (i = 0; i < 3; i++) {
                    dst[i] = ((dst[i] ^ invert) * (dst[3] ^ invert) + 127) / 255;
                }
            } else {
                memmove(dst, line + 3 * (x - 1), 3);
            }
            dst[3] = 255;
        }
        if (!row(user, c->output_scanline - top - 1, width, height, line)) {
            return -2;
        }
        s->mapping = 1;
    }
    return 0;
}

static int
region(void *session, int scale, int x, int y, int w, int h, PicJpegRow row, void *user)
{
    JpegSession *s = session;
    struct jpeg_decompress_struct *c = &s->image;
    unsigned skip;

    if (!s->reusable || scale < 1 || scale > 8 || x < 0 || y < 0 || w <= 0 || h <= 0
        || w > ((int)c->image_width * scale + 7) / 8 - x
        || h > ((int)c->image_height * scale + 7) / 8 - y) {
        return -1;
    }
    if (setjmp(s->trap)) return failure(s);
    if (scale != (int)c->scale_num) {
        jpeg_restart_scaled_output(c, scale);
    }
    if (!s->line) {
        s->line = pic_block_alloc(4ul * c->image_width);
        if (!s->line) return -2;
    }
    skip = jpeg_seek_region(c, x, y, w);
    return read_rows(s, skip, y, w, h, row, user);
}

/* Sample after any previous preview has been evicted. Leave one MiB
 * outside IJG's budget. A zero limit selects its minimum strip buffers. */
static long
jpeg_memory_budget(void)
{
    const unsigned long reserve_k = 1024;
    unsigned long physical_k, used_k, limit_k;

    plat_mem_info(&physical_k, &used_k);
    limit_k = physical_k > used_k ? physical_k - used_k : 0;
    limit_k = limit_k > reserve_k ? limit_k - reserve_k : 0;
    if (limit_k > LONG_MAX / 1024ul) {
        limit_k = LONG_MAX / 1024ul;
    }
    plat_log("picture jpeg budget: limit=%lukb physical=%lukb used=%lukb", limit_k,
             physical_k, used_k);
    return (long)(limit_k * 1024ul);
}

static int
emit(void *session, int scale, int cache_baseline, PicJpegRow row, void *user)
{
    JpegSession *s = session;
    struct jpeg_decompress_struct *c = &s->image;
    unsigned width;
    int cmyk;

    if (scale < 1 || scale > 8) return -1;
    if (setjmp(s->trap)) return failure(s);
    cmyk = c->jpeg_color_space == JCS_CMYK || c->jpeg_color_space == JCS_YCCK;
    if (s->reusable) {
        if (scale <= (int)c->scale_num) return -1;
        plat_log("picture jpeg reuse: scale=%d/8 used=%lukb", scale, pic_log_used_kb());
        jpeg_restart_scaled_output(c, scale);
    } else {
        c->scale_num = scale;
        c->scale_denom = 8;
        c->out_color_space = cmyk ? JCS_CMYK : JCS_RGB;
        /* Multiple scans already require coefficient arrays. For ordinary
         * baseline files, fill them as the first preview rows are read. */
        c->buffered_image = cache_baseline && scale < 8 && c->is_baseline
                            && !jpeg_has_multiple_scans(c);
        if (c->buffered_image || jpeg_has_multiple_scans(c)) {
            c->mem->max_memory_to_use = jpeg_memory_budget();
        }
        jpeg_start_decompress(c);
        if (c->buffered_image) {
            jpeg_start_output(c, 1);
        }
    }
    width = c->output_width;
    pic_block_free(s->line);
    s->line = pic_block_alloc(4ul * width);
    if (!s->line) return can_stream(s) ? PIC_JPEG_RETRY_STREAM : -2;
    plat_log("picture jpeg output: width=%u height=%u scale=%d/8 used=%lukb", width,
             c->output_height, scale, pic_log_used_kb());
    if (read_rows(s, 0, 0, width, c->output_height, row, user)) {
        return can_stream(s) ? PIC_JPEG_RETRY_STREAM : -2;
    }
    if (c->buffered_image && !s->reusable) {
        /* A buffered pass stops at the last row, before the EOI marker. */
        while (!jpeg_input_complete(c)) {
            if (jpeg_consume_input(c) == JPEG_SUSPENDED) return -1;
        }
    }
    if (scale < 8
        && (c->progressive_mode || c->buffered_image
            || (c->is_baseline && jpeg_has_multiple_scans(c)))
        && jpeg_input_complete(c)) {
        /* No input callbacks are needed beyond EOI. The file may close. */
        c->src = NULL;
        pic_block_free(s->line);
        s->line = NULL;
        s->reusable = 1;
        return PIC_JPEG_REUSABLE;
    }
    if (!s->reusable) {
        jpeg_finish_decompress(c);
    }
    return 0;
}

static int
copy_row(void *user, int y, int w, int h, const unsigned char *line)
{
    unsigned char **rgba = user;

    if (!y) {
        *rgba = pic_block_alloc(4ul * w * h);
        if (!*rgba) return 0;
    }
    memcpy(*rgba + 4ul * w * y, line, 4ul * w);
    return !pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture", y + 1, h);
}

static int
decode(const unsigned char *data, long n, int fmt, int *w, int *h, unsigned char **rgba,
       unsigned char **mono)
{
    void *session;
    int rc;

    (void)fmt;
    if (mono) {
        *mono = NULL;
    }
    *rgba = NULL;
    rc = open_session(NULL, data, n, w, h, &session);
    if (rc) return rc;
    pic_load_set_cancelable(1);
    rc = emit(session, 8, 0, copy_row, rgba);
    pic_load_set_cancelable(0);
    close_session(session);
    if (rc || pic_load_cancelled()) {
        pic_block_free(*rgba);
        *rgba = NULL;
        *w = *h = 0;
        if (pic_load_cancelled()) return -1;
    }
    return rc;
}

const PicCodec pic_codec_jpeg = {decode, open_session, emit, close_session, region};
