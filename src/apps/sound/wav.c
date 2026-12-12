#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "apps/sound/wav.h"
#include "apps/sound/snddxe.h"

static int
rd16(FILE *fp, unsigned *out)
{
    unsigned char b[2];

    if (fread(b, 1, 2, fp) != 2) {
        return 0;
    }
    *out = (unsigned)b[0] | ((unsigned)b[1] << 8);
    return 1;
}

static int
rd32(FILE *fp, unsigned long *out)
{
    unsigned char b[4];

    if (fread(b, 1, 4, fp) != 4) {
        return 0;
    }
    *out = (unsigned long)b[0] | ((unsigned long)b[1] << 8)
           | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
    return 1;
}

static const char *g_why = "";

static int
skip_bytes(FILE *fp, unsigned long n)
{
    if (n == 0) {
        return 1;
    }
    return fseek(fp, (long)n, SEEK_CUR) == 0;
}

static int
fail(const char *why)
{
    g_why = why;
    return -1;
}

const char *
wav_fail_text(void)
{
    return g_why != NULL ? g_why : "";
}

int
wav_open(FILE *fp, WavFile *w)
{
    unsigned char id[4];
    unsigned long riff_size, chunk, rate, dummy;
    unsigned format, channels, align, bits;
    long data_off;
    unsigned long data_bytes;
    int have_fmt, have_data;

    g_why = "";
    if (fp == NULL || w == NULL) {
        return fail("It does not start with a RIFF header.");
    }
    memset(w, 0, sizeof(*w));
    if (fread(id, 1, 4, fp) != 4) {
        return fail("The WAVE data is incomplete.");
    }
    if (memcmp(id, "RIFF", 4) != 0) {
        return fail("It does not start with a RIFF header.");
    }
    if (!rd32(fp, &riff_size)) {
        return fail("The WAVE data is incomplete.");
    }
    (void)riff_size;
    if (fread(id, 1, 4, fp) != 4) {
        return fail("The WAVE data is incomplete.");
    }
    if (memcmp(id, "WAVE", 4) != 0) {
        return fail("It is not a WAVE file.");
    }
    have_fmt = 0;
    have_data = 0;
    data_off = 0;
    data_bytes = 0;
    format = 0;
    channels = 0;
    align = 0;
    bits = 0;
    rate = 0;
    while (fread(id, 1, 4, fp) == 4) {
        if (!rd32(fp, &chunk)) {
            return fail("The WAVE data is incomplete.");
        }
        if (memcmp(id, "fmt ", 4) == 0) {
            if (chunk < 16) {
                return fail("The format chunk is incomplete.");
            }
            if (!rd16(fp, &format) || !rd16(fp, &channels) || !rd32(fp, &rate)
                || !rd32(fp, &dummy) || !rd16(fp, &align) || !rd16(fp, &bits)) {
                return fail("The format chunk is incomplete.");
            }
            if (!skip_bytes(fp, chunk - 16)) {
                return fail("The WAVE data is incomplete.");
            }
            have_fmt = 1;
        } else if (memcmp(id, "data", 4) == 0 && !have_data) {
            data_off = ftell(fp);
            if (data_off < 0) {
                return fail("The WAVE data is incomplete.");
            }
            data_bytes = chunk;
            if (!skip_bytes(fp, chunk)) {
                return fail("The WAVE data is incomplete.");
            }
            have_data = 1;
        } else if (!skip_bytes(fp, chunk)) {
            return fail("The WAVE data is incomplete.");
        }
        if (chunk & 1ul) {
            if (!skip_bytes(fp, 1)) {
                return fail("The WAVE data is incomplete.");
            }
        }
    }
    if (!have_fmt || !have_data) {
        return fail("It has no sound data.");
    }
    if (format != 1) {
        return fail("It is not uncompressed PCM.");
    }
    if (channels != 1 && channels != 2) {
        return fail("It is not mono or stereo.");
    }
    if (bits != 8 && bits != 16) {
        return fail("It is not 8-bit or 16-bit.");
    }
    if (rate < 8000ul || rate > 45454ul) {
        return fail("The sample rate is outside 8000 to 45454 Hz.");
    }
    if (align != channels * (bits / 8)) {
        return fail("The block size does not match the format.");
    }
    w->fp = fp;
    w->rate = (int)rate;
    w->channels = (int)channels;
    w->bits = (int)bits;
    w->data_off = data_off;
    w->data_bytes = data_bytes;
    w->pos = 0;
    g_why = "";
    return 0;
}

int
wav_read(WavFile *w, void *dst, int max_bytes)
{
    unsigned long left;
    size_t n;

    if (w == NULL || dst == NULL || max_bytes <= 0 || w->fp == NULL) {
        return 0;
    }
    if (w->pos >= w->data_bytes) {
        return 0;
    }
    left = w->data_bytes - w->pos;
    if ((unsigned long)max_bytes < left) {
        left = (unsigned long)max_bytes;
    }
    if (fseek(w->fp, w->data_off + (long)w->pos, SEEK_SET) != 0) {
        return 0;
    }
    n = fread(dst, 1, (size_t)left, w->fp);
    w->pos += (unsigned long)n;
    return (int)n;
}

void
wav_rewind(WavFile *w)
{
    if (w == NULL) {
        return;
    }
    w->pos = 0;
}

static unsigned long
wav_frame_bytes(const WavFile *w)
{
    unsigned long n;

    if (w == NULL || w->channels < 1) {
        return 1;
    }
    if (w->bits != 8 && w->bits != 16) {
        return 1;
    }
    n = (unsigned long)w->channels * (unsigned long)(w->bits / 8);
    if (n == 0) {
        return 1;
    }
    return n;
}

unsigned long
wav_ms(const WavFile *w)
{
    unsigned long frames;

    if (w == NULL || w->rate <= 0) {
        return 0;
    }
    frames = w->pos / wav_frame_bytes(w);
    return (unsigned long)((unsigned long long)frames * 1000ull
                           / (unsigned long long)w->rate);
}

unsigned long
wav_ms_total(const WavFile *w)
{
    unsigned long frames;

    if (w == NULL || w->rate <= 0) {
        return 0;
    }
    frames = w->data_bytes / wav_frame_bytes(w);
    return (unsigned long)((unsigned long long)frames * 1000ull
                           / (unsigned long long)w->rate);
}

void
wav_seek_ms(WavFile *w, unsigned long ms)
{
    unsigned long long frames;
    unsigned long pos, fb;

    if (w == NULL || w->rate <= 0) {
        return;
    }
    frames = (unsigned long long)ms * (unsigned long long)w->rate / 1000ull;
    fb = wav_frame_bytes(w);
    if (fb == 0 || frames > 0xffffffffull / fb) {
        pos = w->data_bytes;
    } else {
        pos = (unsigned long)frames * fb;
    }
    if (pos > w->data_bytes) {
        pos = w->data_bytes;
    }
    pos -= pos % fb;
    w->pos = pos;
}

static int
wav_codec_open(FILE *fp, void **song)
{
    WavFile *w;
    int rc;

    if (song == NULL) {
        return 1;
    }
    *song = NULL;
    w = (WavFile *)malloc(sizeof(*w));
    if (w == NULL) {
        return 2;
    }
    memset(w, 0, sizeof(*w));
    rc = wav_open(fp, w);
    if (rc != 0) {
        free(w);
        return 1;
    }
    *song = w;
    return 0;
}

static void
wav_codec_close(void *song)
{
    free(song);
}

static void
wav_codec_rewind(void *song)
{
    wav_rewind((WavFile *)song);
}

static unsigned long
wav_codec_ms(const void *song)
{
    return wav_ms((const WavFile *)song);
}

static unsigned long
wav_codec_ms_total(const void *song)
{
    return wav_ms_total((const WavFile *)song);
}

static void
wav_codec_seek(void *song, unsigned long ms)
{
    wav_seek_ms((WavFile *)song, ms);
}

static int
wav_codec_rate(const void *song)
{
    const WavFile *w;

    w = song;
    return w != NULL ? w->rate : 0;
}

static int
wav_codec_channels(const void *song)
{
    const WavFile *w;

    w = song;
    return w != NULL ? w->channels : 0;
}

static int
wav_codec_bits(const void *song)
{
    const WavFile *w;

    w = song;
    return w != NULL ? w->bits : 0;
}

static int
wav_codec_read(void *song, void *dst, int max_frames)
{
    WavFile *w;
    int frame, n;

    w = song;
    if (w == NULL || dst == NULL || max_frames < 1) {
        return 0;
    }
    frame = w->channels * (w->bits / 8);
    if (frame < 1) {
        return 0;
    }
    n = wav_read(w, dst, max_frames * frame);
    if (n <= 0) {
        return 0;
    }
    n -= n % frame;
    if (n <= 0) {
        return 0;
    }
    return n / frame;
}

const SndCodec wav_api = {.open = wav_codec_open,
                          .fail_text = wav_fail_text,
                          .close = wav_codec_close,
                          .rewind = wav_codec_rewind,
                          .ms = wav_codec_ms,
                          .ms_total = wav_codec_ms_total,
                          .seek_ms = wav_codec_seek,
                          .rate = wav_codec_rate,
                          .channels = wav_codec_channels,
                          .bits = wav_codec_bits,
                          .read = wav_codec_read};
