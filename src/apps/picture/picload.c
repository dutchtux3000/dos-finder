#include <string.h>
#include "apps/picture/picload.h"
#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"

/* Preserve the picture API while platform code owns block allocation. */
void *
pic_block_alloc(unsigned long n)
{
    return plat_mem_block_alloc(plat_mem_current_owner(), n);
}

void *
pic_block_realloc(void *p, unsigned long n)
{
    return plat_mem_block_realloc(plat_mem_current_owner(), p, n);
}

void
pic_block_free(void *p)
{
    plat_block_free(p);
}

unsigned long
pic_log_used_kb(void)
{
    unsigned long used;

    if (!plat_log_active()) {
        return 0;
    }
    used = 0;
    plat_mem_info(NULL, &used);
    return used;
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
    if (w <= 0 || h <= 0 || (unsigned long)w > (unsigned long)-1 / (unsigned long)h) {
        return -1;
    }
    n = (unsigned long)w * (unsigned long)h;
    if (n > (unsigned long)-1 / 4ul) {
        return -1;
    }
    pic_load_set_cancelable(1);
    for (i = 0; i < n; i++) {
        if ((i & 4095ul) == 0) {
            if (pic_load_codec_note(PIC_PHASE_MAP, "Mapping colors", i, n * 2ul)) {
                pic_load_set_cancelable(0);
                return -1;
            }
        }
        p = rgba + i * 4ul;
        if ((p[0] != 0 && p[0] != 255) || p[1] != p[0] || p[2] != p[0] || p[3] != 255) {
            pic_load_set_cancelable(0);
            return 0;
        }
    }
    pic_load_set_cancelable(0);
    bytes = (n + 7ul) / 8ul;
    out = (unsigned char *)pic_block_alloc(bytes);
    if (out == NULL) {
        return -1;
    }
    memset(out, 0, (size_t)bytes);
    pic_load_set_cancelable(1);
    for (i = 0; i < n; i++) {
        if ((i & 16383ul) == 0) {
            if (pic_load_codec_note(PIC_PHASE_MAP, "Mapping colors", n + i, n * 2ul)) {
                pic_load_set_cancelable(0);
                pic_block_free(out);
                return -1;
            }
        }
        if (rgba[i * 4ul] != 0) {
            out[i >> 3] |= (unsigned char)(0x80u >> (i & 7ul));
        }
    }
    if (pic_load_codec_note(PIC_PHASE_MAP, "Mapping colors", n * 2ul, n * 2ul)) {
        pic_load_set_cancelable(0);
        pic_block_free(out);
        return -1;
    }
    pic_load_set_cancelable(0);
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
    pic_load_set_cancelable(1);
    for (i = 0; i < n; i++) {
        if ((i & 4095L) == 0) {
            if (pic_load_codec_note(PIC_PHASE_PREPARE, "Preparing the picture",
                                    (unsigned long)i, (unsigned long)n)) {
                pic_load_set_cancelable(0);
                return;
            }
        }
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
    if (pic_load_codec_note(PIC_PHASE_PREPARE, "Preparing the picture",
                            (unsigned long)n, (unsigned long)n)) {
        pic_load_set_cancelable(0);
        return;
    }
    pic_load_set_cancelable(0);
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

static int
decode(const unsigned char *data, long n, int fmt, int *w, int *h, unsigned char **rgba,
       unsigned char **mono)
{
    const PicCodec *codec;
    int rc;

    pic_fail_clear();
    if (mono != NULL) {
        *mono = NULL;
    }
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
    rc = pic_codec_acquire(fmt, &codec);
    if (rc != 0) {
        return rc;
    }
    rc = codec->decode(data, n, fmt, w, h, rgba, mono);
    pic_codec_release(fmt);
    if (rc == 0) {
        pic_fail_clear();
    } else if (rc == -1 && g_fail[0] == '\0' && !pic_load_cancelled()) {
        pic_fail_set("The picture data could not be read.");
    }
    return rc;
}

int
pic_decode_view(const unsigned char *data, long n, int fmt, int *w, int *h,
                unsigned char **rgba, unsigned char **mono)
{
    if (mono == NULL) {
        pic_fail_set("The picture data could not be read.");
        return -1;
    }
    return decode(data, n, fmt, w, h, rgba, mono);
}

int
pic_decode(const unsigned char *data, long n, int fmt, int *w, int *h,
           unsigned char **rgba)
{
    return decode(data, n, fmt, w, h, rgba, NULL);
}
