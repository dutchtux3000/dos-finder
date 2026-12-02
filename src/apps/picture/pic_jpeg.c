/* JPEG from stb_image. One copy serves the full RGBA raster and the
 * viewer row path. picload.c defines STBI_NO_JPEG and calls
 * pic_decode_jpeg. STB_IMAGE_STATIC keeps the stb names in this file.
 * No fopen. */
#include <stdlib.h>
#include <string.h>
#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"
#include "platform/plat.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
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
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

typedef struct JpegSession {
    stbi__jpeg *j;
    stbi__context *s;
} JpegSession;

typedef struct JpegHook {
    PicJpegRow row;
    void *user;
    int stopped;
} JpegHook;

static int
jpeg_edge_ok(int w, int h)
{
    if (w <= 0 || h <= 0 || w > PIC_MAX_EDGE || h > PIC_MAX_EDGE) {
        return 0;
    }
    return 1;
}

static const char *
jpeg_sentence(const char *why)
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
    return "The JPEG data is damaged.";
}

static int
jpeg_fail(unsigned char *px)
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
    pic_fail_set(jpeg_sentence(why));
    return -1;
}

static int
jpeg_row_hook(void *user, int y, int width, int height, const stbi_uc *px)
{
    JpegHook *hook;

    hook = (JpegHook *)user;
    if (hook == NULL || hook->row == NULL || px == NULL) {
        return 0;
    }
    if (!hook->row(hook->user, y, width, height, px)) {
        hook->stopped = 1;
        return 0;
    }
    return 1;
}

static void
jpeg_mem_step(const char *step, int index, unsigned long bytes)
{
    unsigned long used;

    used = pic_log_used_kb();
    if (step == NULL) {
        step = "step";
    }
    if (index >= 0) {
        plat_log("picture jpeg %s %d: bytes=%lu used=%lukb",
                 step, index, bytes, used);
    } else {
        plat_log("picture jpeg %s: bytes=%lu used=%lukb",
                 step, bytes, used);
    }
}

static void
jpeg_mem_on(void)
{
    stbi__jpeg_mem_step = plat_log_active() ? jpeg_mem_step : NULL;
}

static void
jpeg_mem_off(void)
{
    stbi__jpeg_mem_step = NULL;
}

static int
jpeg_load_note(unsigned long done, unsigned long total)
{
    if (pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                            done, total)) {
        return 0;
    }
    return 1;
}

int
pic_decode_jpeg(const unsigned char *data, long n, int *w, int *h,
                unsigned char **rgba)
{
    int tw, th;
    unsigned char *px;

    if (rgba != NULL) {
        *rgba = NULL;
    }
    if (w != NULL) {
        *w = 0;
    }
    if (h != NULL) {
        *h = 0;
    }
    if (data == NULL || w == NULL || h == NULL || rgba == NULL || n < 0) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    if (n < 3 || data[0] != 0xFF || data[1] != 0xD8 || data[2] != 0xFF) {
        pic_fail_set("It does not start with a JPEG header.");
        return -1;
    }
    if (n > 0x7fffffffL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    stbi__load_stop = 0;
    stbi__load_progress = jpeg_load_note;
    jpeg_mem_on();
    pic_load_set_cancelable(1);
    px = stbi_load_from_memory(data, (int)n, &tw, &th, NULL, 4);
    pic_load_set_cancelable(0);
    stbi__load_progress = NULL;
    if (pic_load_cancelled()) {
        if (px != NULL) {
            jpeg_mem_step("raster release", -1,
                          (unsigned long)tw * (unsigned long)th * 4ul);
            stbi_image_free(px);
        }
        jpeg_mem_off();
        pic_fail_clear();
        return -1;
    }
    if (px == NULL) {
        jpeg_mem_off();
        return jpeg_fail(NULL);
    }
    if (!jpeg_edge_ok(tw, th)) {
        jpeg_mem_step("raster release", -1,
                      (unsigned long)tw * (unsigned long)th * 4ul);
        stbi_image_free(px);
        jpeg_mem_off();
        pic_fail_set("The picture is too large.");
        return -2;
    }
    jpeg_mem_off();
    *w = tw;
    *h = th;
    *rgba = px;
    return 0;
}

void
pic_jpeg_close(void *session)
{
    JpegSession *js;

    js = (JpegSession *)session;
    if (js == NULL) {
        return;
    }
    if (js->j != NULL && js->s != NULL) {
        stbi__cleanup_jpeg(js->j);
    }
    jpeg_mem_off();
    free(js->j);
    free(js->s);
    free(js);
}

int
pic_jpeg_decode(const unsigned char *data, long n,
                int *w, int *h, unsigned long *planes, void **session)
{
    JpegSession *js;
    unsigned long bytes;
    int i, comp_n;

    if (session != NULL) {
        *session = NULL;
    }
    if (planes != NULL) {
        *planes = 0;
    }
    pic_fail_clear();
    if (data == NULL || session == NULL || w == NULL || h == NULL
        || n <= 0 || n > 0x7fffffffL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    *w = 0;
    *h = 0;
    js = (JpegSession *)calloc(1, sizeof(*js));
    if (js == NULL) {
        return -2;
    }
    js->j = (stbi__jpeg *)calloc(1, sizeof(*js->j));
    js->s = (stbi__context *)calloc(1, sizeof(*js->s));
    if (js->j == NULL || js->s == NULL) {
        pic_jpeg_close(js);
        return -2;
    }
    stbi__start_mem(js->s, data, (int)n);
    js->j->s = js->s;
    stbi__setup_jpeg(js->j);
    jpeg_mem_on();
    stbi__load_stop = 0;
    stbi__load_progress = jpeg_load_note;
    pic_load_set_cancelable(1);
    if (!stbi__decode_jpeg_image(js->j)) {
        pic_load_set_cancelable(0);
        stbi__load_progress = NULL;
        if (pic_load_cancelled()) {
            pic_fail_clear();
            pic_jpeg_close(js);
            return -1;
        }
        i = jpeg_fail(NULL);
        pic_jpeg_close(js);
        return i;
    }
    pic_load_set_cancelable(0);
    stbi__load_progress = NULL;
    if (js->s->img_x == 0 || js->s->img_y == 0
        || js->s->img_x > (unsigned)PIC_MAX_EDGE
        || js->s->img_y > (unsigned)PIC_MAX_EDGE) {
        pic_jpeg_close(js);
        pic_fail_set("The picture is too large.");
        return -2;
    }
    bytes = 0;
    comp_n = js->s->img_n;
    if (comp_n < 1 || comp_n > 4) {
        pic_jpeg_close(js);
        pic_fail_set("The JPEG data is damaged.");
        return -1;
    }
    for (i = 0; i < comp_n; i++) {
        bytes += (unsigned long)js->j->img_comp[i].w2
            * (unsigned long)js->j->img_comp[i].h2;
    }
    if (planes != NULL) {
        *planes = bytes;
    }
    *w = (int)js->s->img_x;
    *h = (int)js->s->img_y;
    *session = js;
    return 0;
}

int
pic_jpeg_emit(void *session, PicJpegRow row, void *user)
{
    JpegSession *js;
    JpegHook hook;
    stbi_uc *result;
    int comp;

    js = (JpegSession *)session;
    if (js == NULL || js->j == NULL || js->s == NULL || row == NULL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    hook.row = row;
    hook.user = user;
    hook.stopped = 0;
    /* Screen rows report Mapping colors from jpeg_pack_row. Leave the
     * decode hook clear so write_rows does not move that phase backward. */
    stbi__load_progress = NULL;
    stbi__jpeg_row_hook = jpeg_row_hook;
    stbi__jpeg_row_user = &hook;
    result = stbi__jpeg_write_rows(js->j, NULL, NULL, &comp, 4);
    stbi__jpeg_row_hook = NULL;
    stbi__jpeg_row_user = NULL;
    if (result == NULL) {
        if (hook.stopped) {
            return -2;
        }
        return jpeg_fail(NULL);
    }
    if (result != stbi__jpeg_row_sentinel) {
        stbi_image_free(result);
    }
    return 0;
}

/* STBI_ONLY_JPEG leaves header declarations with no body. GCC reports
 * those static functions at the end of the translation unit. */
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
