/* GNU11 boundary. Finder does not include minimp3.h. */
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#define MINIMP3_ONLY_MP3
#include "minimp3.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "apps/sound/mp3dec.h"
#include "apps/sound/snddxe.h"

#define MP3_IN 16384

struct Mp3File {
    FILE *fp;
    mp3dec_t dec;
    int rate;
    int channels;
    unsigned char in[MP3_IN];
    int len;
    int pos;
    short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int pcm_have;
    int pcm_pos;
    int eof_file;
    int bitrate;
    long audio_start;
    long audio_bytes;
    long audio_left;
    int first_audio_offset;
    unsigned long samples;
    unsigned long total_samples;
    unsigned char xing_toc[MP3_XING_TOC_N];
    Mp3Tags tags;
};

static void
compact(Mp3File *m)
{
    int n;

    if (m->pos <= 0) {
        return;
    }
    n = m->len - m->pos;
    if (n > 0) {
        memmove(m->in, m->in + m->pos, (size_t)n);
    }
    m->len = n > 0 ? n : 0;
    m->pos = 0;
}

static int
fill_in(Mp3File *m)
{
    int space, n;

    if (m->pos > 4096) {
        compact(m);
    }
    if (m->eof_file) {
        return m->len - m->pos;
    }
    space = MP3_IN - m->len;
    if (space <= 0) {
        return m->len - m->pos;
    }
    if (m->audio_bytes > 0 && m->audio_left < space) {
        space = (int)m->audio_left;
    }
    n = (int)fread(m->in + m->len, 1, (size_t)space, m->fp);
    if (m->audio_bytes > 0) {
        m->audio_left -= n;
    }
    if (n < space || (m->audio_bytes > 0 && m->audio_left == 0)) {
        m->eof_file = 1;
    }
    if (n > 0) {
        m->len += n;
    }
    return m->len - m->pos;
}

static const char *g_why = "";

static int
no_frame(int bad_rate, int bad_ch)
{
    if (bad_rate) {
        g_why = "The sample rate is outside 8000 to 45454 Hz.";
    } else if (bad_ch) {
        g_why = "It is not mono or stereo.";
    } else {
        g_why = "It has no MPEG Layer III sound.";
    }
    return 0;
}

static int
take_frame(Mp3File *m, int want_samples)
{
    mp3dec_frame_info_t info;
    const unsigned char *frame;
    int samples, guard, avail, bad_rate, bad_ch;
    unsigned long long xing_samples;
    long frame_offset;

    bad_rate = 0;
    bad_ch = 0;
    guard = 0;
    while (guard < 80) {
        guard++;
        avail = fill_in(m);
        if (avail <= 0) {
            return no_frame(bad_rate, bad_ch);
        }
        memset(&info, 0, sizeof(info));
        frame = m->in + m->pos;
        samples = mp3dec_decode_frame(&m->dec, frame, avail,
                                      want_samples ? m->pcm : NULL, &info);
        if (info.frame_bytes > 0) {
            m->pos += info.frame_bytes;
        } else if (avail >= 4 || m->eof_file) {
            m->pos += 1;
            continue;
        } else {
            return no_frame(bad_rate, bad_ch);
        }
        if (samples > 0 && info.layer == 3) {
            if (info.hz < 8000 || info.hz > 45454) {
                bad_rate = 1;
            } else if (info.channels != 1 && info.channels != 2) {
                bad_ch = 1;
            } else {
                if (m->rate == 0) {
                    m->rate = info.hz;
                    m->channels = info.channels;
                }
                if (info.hz == m->rate && info.channels == m->channels) {
                    if (m->bitrate <= 0 && info.bitrate_kbps > 0) {
                        m->bitrate = info.bitrate_kbps;
                    }
                    if (want_samples) {
                        m->pcm_have = samples;
                        m->pcm_pos = 0;
                    } else if (m->audio_bytes > 0) {
                        xing_samples = mp3_xing_samples(
                            frame + info.frame_offset,
                            info.frame_bytes - info.frame_offset, m->xing_toc);
                        if (xing_samples > 0) {
                            frame_offset = m->audio_bytes - m->audio_left - avail
                                           + info.frame_offset;
                            m->audio_start += frame_offset;
                            m->audio_bytes -= frame_offset;
                            m->first_audio_offset =
                                info.frame_bytes - info.frame_offset;
                            m->total_samples = xing_samples > 0xffffffffull
                                                   ? 0xfffffffful
                                                   : (unsigned long)xing_samples;
                        }
                    }
                    g_why = "";
                    return 1;
                }
            }
        }
    }
    return no_frame(bad_rate, bad_ch);
}

const char *
mp3_fail_text(void)
{
    return g_why != NULL ? g_why : "";
}

static int
seek_audio(Mp3File *m, long offset)
{
    if (offset < m->first_audio_offset) {
        offset = m->first_audio_offset;
    }
    if (fseek(m->fp, m->audio_start + offset, SEEK_SET) != 0) {
        return 0;
    }
    mp3dec_init(&m->dec);
    m->len = 0;
    m->pos = 0;
    m->pcm_have = 0;
    m->pcm_pos = 0;
    m->audio_left = m->audio_bytes > 0 ? m->audio_bytes - offset : 0;
    m->eof_file = m->audio_bytes > 0 && m->audio_left == 0;
    return 1;
}

int
mp3_open(FILE *fp, Mp3File **out)
{
    Mp3File *m;
    long end;
    unsigned long long bps, samples;

    g_why = "";
    if (out != NULL) {
        *out = NULL;
    }
    if (fp == NULL || out == NULL) {
        g_why = "It is not an MPEG Layer III file.";
        return 1;
    }
    m = (Mp3File *)malloc(sizeof(*m));
    if (m == NULL) {
        return 2;
    }
    memset(m, 0, sizeof(*m));
    m->fp = fp;
    if (fseek(fp, 0, SEEK_END) == 0) {
        end = ftell(fp);
        if (end > 0) {
            m->audio_start = mp3_read_tags(fp, &end, &m->tags);
            m->audio_bytes = end - m->audio_start;
        }
    }
    clearerr(fp);
    if (!seek_audio(m, 0)) {
        free(m);
        g_why = "The file could not be read.";
        return 1;
    }
    if (!take_frame(m, 0)) {
        free(m);
        return 1;
    }
    if (!seek_audio(m, 0)) {
        free(m);
        g_why = "The file could not be read.";
        return 1;
    }
    if (m->total_samples == 0 && m->bitrate > 0 && m->audio_bytes > 0) {
        bps = (unsigned long long)m->bitrate * 125ull;
        if (bps > 0) {
            samples =
                (unsigned long long)m->audio_bytes * (unsigned long long)m->rate / bps;
            if (samples > 0xffffffffull) {
                samples = 0xffffffffull;
            }
            m->total_samples = (unsigned long)samples;
        }
    }
    *out = m;
    g_why = "";
    return 0;
}

int
mp3_rate(const Mp3File *m)
{
    return m != NULL ? m->rate : 0;
}

int
mp3_channels(const Mp3File *m)
{
    return m != NULL ? m->channels : 0;
}

const Mp3Tags *
mp3_tags(const Mp3File *m)
{
    return m != NULL ? &m->tags : NULL;
}

int
mp3_read(Mp3File *m, short *dst, int max_frames)
{
    int got, ch, ncopy, i;

    if (m == NULL || dst == NULL || max_frames <= 0) {
        return 0;
    }
    got = 0;
    ch = m->channels > 0 ? m->channels : 1;
    while (got < max_frames) {
        if (m->pcm_pos >= m->pcm_have) {
            m->pcm_have = 0;
            m->pcm_pos = 0;
            if (!take_frame(m, 1)) {
                break;
            }
        }
        ncopy = m->pcm_have - m->pcm_pos;
        if (ncopy > max_frames - got) {
            ncopy = max_frames - got;
        }
        for (i = 0; i < ncopy * ch; i++) {
            dst[got * ch + i] = m->pcm[m->pcm_pos * ch + i];
        }
        m->pcm_pos += ncopy;
        got += ncopy;
    }
    if (got > 0) {
        if (m->samples > 0xfffffffful - (unsigned long)got) {
            m->samples = 0xfffffffful;
        } else {
            m->samples += (unsigned long)got;
        }
    }
    return got;
}

void
mp3_rewind(Mp3File *m)
{
    if (m == NULL || m->fp == NULL) {
        return;
    }
    if (!seek_audio(m, 0)) {
        m->eof_file = 1;
        m->len = 0;
        m->pos = 0;
        return;
    }
    m->samples = 0;
}

static unsigned long
ms_of(const Mp3File *m, unsigned long samples)
{
    if (m == NULL || m->rate <= 0) {
        return 0;
    }
    return (unsigned long)((unsigned long long)samples * 1000ull
                           / (unsigned long long)m->rate);
}

unsigned long
mp3_ms(const Mp3File *m)
{
    if (m == NULL) {
        return 0;
    }
    return ms_of(m, m->samples);
}

unsigned long
mp3_ms_total(const Mp3File *m)
{
    if (m == NULL) {
        return 0;
    }
    return ms_of(m, m->total_samples);
}

static unsigned long long
xing_offset(const Mp3File *m, unsigned long long samples)
{
    unsigned int percent, index, fraction, a, b;

    if (samples >= m->total_samples) {
        return (unsigned long long)m->audio_bytes;
    }
    if (m->xing_toc[MP3_XING_TOC_N - 1] == 0) {
        return (unsigned long long)m->first_audio_offset
               + samples * (unsigned long long)(m->audio_bytes - m->first_audio_offset)
                     / m->total_samples;
    }
    /* Interpolate between entries at 1/256 of a percent. The last
     * interval ends at byte fraction 256/256 (the end of the stream). */
    percent = (unsigned int)(samples * MP3_XING_TOC_N * 256u / m->total_samples);
    index = percent / 256u;
    fraction = percent % 256u;
    a = m->xing_toc[index];
    b = index + 1 < MP3_XING_TOC_N ? m->xing_toc[index + 1] : 256u;
    return (unsigned long long)m->audio_bytes * (a * 256u + (b - a) * fraction)
           / 65536u;
}

void
mp3_seek_ms(Mp3File *m, unsigned long ms)
{
    unsigned long long samples, off;

    if (m == NULL || m->fp == NULL || m->rate <= 0) {
        return;
    }
    samples = (unsigned long long)ms * (unsigned long long)m->rate / 1000ull;
    if (m->total_samples > 0 && ms >= mp3_ms_total(m)) {
        samples = m->total_samples;
    }
    if (samples == 0) {
        off = 0;
    } else if (m->first_audio_offset > 0) {
        off = xing_offset(m, samples);
    } else if (m->bitrate > 0) {
        off = samples * (unsigned long long)m->bitrate * 125ull
              / (unsigned long long)m->rate;
    } else if (m->total_samples > 0 && m->audio_bytes > 0) {
        off = samples * (unsigned long long)m->audio_bytes / m->total_samples;
    } else {
        off = 0;
    }
    if (m->audio_bytes > 0 && off > (unsigned long long)m->audio_bytes) {
        off = (unsigned long long)m->audio_bytes;
    }
    if (!seek_audio(m, (long)off)) {
        return;
    }
    if (samples > 0xffffffffull) {
        samples = 0xffffffffull;
    }
    m->samples = (unsigned long)samples;
}

void
mp3_close(Mp3File *m)
{
    if (m == NULL) {
        return;
    }
    m->fp = NULL;
    free(m);
}

static int
mp3_codec_open(FILE *fp, void **song)
{
    Mp3File *m;
    int rc;

    if (song == NULL) {
        return 1;
    }
    *song = NULL;
    m = NULL;
    rc = mp3_open(fp, &m);
    if (rc != 0) {
        return rc;
    }
    *song = m;
    return 0;
}

static void
mp3_codec_close(void *song)
{
    mp3_close((Mp3File *)song);
}

static void
mp3_codec_rewind(void *song)
{
    mp3_rewind((Mp3File *)song);
}

static unsigned long
mp3_codec_ms(const void *song)
{
    return mp3_ms((const Mp3File *)song);
}

static unsigned long
mp3_codec_ms_total(const void *song)
{
    return mp3_ms_total((const Mp3File *)song);
}

static void
mp3_codec_seek(void *song, unsigned long ms)
{
    mp3_seek_ms((Mp3File *)song, ms);
}

static int
mp3_codec_rate(const void *song)
{
    return mp3_rate((const Mp3File *)song);
}

static int
mp3_codec_channels(const void *song)
{
    return mp3_channels((const Mp3File *)song);
}

static int
mp3_codec_bits(const void *song)
{
    return song != NULL ? 16 : 0;
}

static int
mp3_codec_read(void *song, void *dst, int max_frames)
{
    return mp3_read((Mp3File *)song, (short *)dst, max_frames);
}

static const char *
mp3_codec_title(const void *song)
{
    const Mp3Tags *tags;

    tags = mp3_tags((const Mp3File *)song);
    if (tags == NULL) {
        return NULL;
    }
    return tags->title;
}

static const char *
mp3_codec_artist(const void *song)
{
    const Mp3Tags *tags;

    tags = mp3_tags((const Mp3File *)song);
    if (tags == NULL) {
        return NULL;
    }
    return tags->artist;
}

static const char *
mp3_codec_album(const void *song)
{
    const Mp3Tags *tags;

    tags = mp3_tags((const Mp3File *)song);
    if (tags == NULL) {
        return NULL;
    }
    return tags->album;
}

const SndCodec mp3_api = {.open = mp3_codec_open,
                          .fail_text = mp3_fail_text,
                          .close = mp3_codec_close,
                          .rewind = mp3_codec_rewind,
                          .ms = mp3_codec_ms,
                          .ms_total = mp3_codec_ms_total,
                          .seek_ms = mp3_codec_seek,
                          .rate = mp3_codec_rate,
                          .channels = mp3_codec_channels,
                          .bits = mp3_codec_bits,
                          .read = mp3_codec_read,
                          .title = mp3_codec_title,
                          .artist = mp3_codec_artist,
                          .album = mp3_codec_album};
