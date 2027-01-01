#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/intreadwrite.h>
#include <libavutil/pixdesc.h>
#include "decoder.h"

typedef struct {
    int64_t offset;
    unsigned picture;
} MpegStart;

/* Allow a decoded packet to cross the audio read-ahead target. */
#define AUDIO_PACKET_MARGIN 4096

struct Video {
    MpegStart *starts;
    int start_count;
    unsigned picture;
    AVFormatContext *format;
    AVCodecContext *codec;
    AVPacket *packet;
    AVFrame *frame;
    int stream, draining;
    int64_t origin;
    uint32_t next;
    AVCodecContext *sound;
    AVFrame *samples;
    AVAudioFifo *fifo;
    AVPacket *pictures[32];
    int queued, track, phase, last[2], eof;
    size_t queued_bytes;
    uint32_t seek_ms;
    int have_origin, preroll_errors;
    VideoInfo info;
};
static void (*logger)(const char *, ...);

static void
video_log(void *ctx, int level, const char *fmt, va_list args)
{
    char line[192];

    (void)ctx;
    if (level > AV_LOG_ERROR || !logger) return;
    vsnprintf(line, sizeof(line), fmt, args);
    logger("video: %s", line);
}

/* One demuxer serves both consumers. Audio can read ahead by a quarter
 * second without seeking back and forth on a CD. Limit compressed video
 * as well as PCM so a sparse or truncated soundtrack cannot cache a movie. */
static void
clear_packets(Video *p)
{
    while (p->queued) {
        av_packet_free(&p->pictures[--p->queued]);
    }
    p->queued_bytes = 0;
}

static void
audio_disable(Video *p)
{
    avcodec_free_context(&p->sound);
    av_frame_free(&p->samples);
    if (p->fifo) {
        av_audio_fifo_free(p->fifo);
        p->fifo = NULL;
    }
}

static void
audio_init(Video *p)
{
    const AVCodec *decoder;
    AVCodecParameters *par;
    int index, channels, rate;

    if (!p->info.has_audio || p->codec->codec_id == AV_CODEC_ID_FLIC) return;
    index = av_find_best_stream(p->format, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
    if (index < 0) return;
    par = p->format->streams[index]->codecpar;
    channels = par->ch_layout.nb_channels;
    rate = par->sample_rate;
    if ((par->codec_id != AV_CODEC_ID_MP2 && par->codec_id != AV_CODEC_ID_MP3
         && par->codec_id != AV_CODEC_ID_PCM_S16LE
         && par->codec_id != AV_CODEC_ID_PCM_U8)
        || channels < 1 || channels > 2 || rate < 8000 || rate > 48000)
        return;
    p->sound = avcodec_alloc_context3(decoder);
    p->samples = av_frame_alloc();
    p->fifo = av_audio_fifo_alloc(AV_SAMPLE_FMT_S16, channels,
                                  rate / 4 + AUDIO_PACKET_MARGIN);
    if (!p->sound || !p->samples || !p->fifo
        || avcodec_parameters_to_context(p->sound, par) < 0
        || avcodec_open2(p->sound, decoder, NULL) < 0) {
        audio_disable(p);
        return;
    }
    p->track = index;
    p->info.channels = channels;
    p->info.rate = FFMIN(rate, 44100);
}

static int
queue_samples(Video *p)
{
    AVFrame *f = p->samples;
    int16_t block[512];
    int i, c, used = 0, channels = p->info.channels, rate = p->info.rate;
    void *data = block;

    if (f->ch_layout.nb_channels != channels || f->sample_rate != p->sound->sample_rate
        || f->sample_rate < rate || f->sample_rate > 48000
        || (f->format != AV_SAMPLE_FMT_S16P && f->format != AV_SAMPLE_FMT_S16
            && f->format != AV_SAMPLE_FMT_U8))
        return -1;
    /* Anchor the first queued sample on the same timeline as video,
     * including tracks with a different start time and seek preroll. */
    i = 0;
    if (!p->have_origin) {
        AVStream *stream = p->format->streams[p->track];
        AVStream *picture = p->format->streams[p->stream];
        AVRational ms = {1, 1000};
        int64_t pts = p->seek_ms;

        if (f->best_effort_timestamp != AV_NOPTS_VALUE && p->origin != AV_NOPTS_VALUE) {
            int64_t time =
                av_rescale_q(f->best_effort_timestamp, stream->time_base, ms);
            int64_t start = av_rescale_q(p->origin, picture->time_base, ms);

            pts = av_sat_sub64(time, start);
        }
        if (p->seek_ms && pts < p->seek_ms) {
            int64_t duration = av_rescale(f->nb_samples, 1000, f->sample_rate);

            if (pts <= (int64_t)p->seek_ms - duration) return 0;
            i = av_rescale(p->seek_ms - pts, f->sample_rate, 1000);
            pts = p->seek_ms;
        }
        if (pts < -60000 || pts > INT32_MAX) return -1;
        p->info.audio_origin = pts;
        p->have_origin = 1;
    }
    /* Linear interpolation for 48 kHz sources above the SB16 rate limit.
     * Keep the fractional position across packet boundaries. */
    for (; i < f->nb_samples; ++i) {
        p->phase += rate;
        for (c = 0; c < channels; ++c) {
            int sample;
            if (f->format == AV_SAMPLE_FMT_U8) {
                sample = (f->data[0][i * channels + c] - 128) * 256;
            } else if (f->format == AV_SAMPLE_FMT_S16P) {
                sample = ((int16_t *)f->data[c])[i];
            } else {
                sample = ((int16_t *)f->data[0])[i * channels + c];
            }
            if (p->phase >= f->sample_rate) {
                int fraction = p->phase - f->sample_rate;
                int value = sample;

                if (fraction) {
                    /* A signed 16-bit difference times a fraction below
                     * 44100 fits in an unsigned 32-bit product. Divide the
                     * magnitude so negative deltas still round toward zero. */
                    int delta = p->last[c] - sample;
                    unsigned magnitude = delta < 0 ? -delta : delta;
                    int step = magnitude * (unsigned)fraction / (unsigned)rate;

                    value += delta < 0 ? -step : step;
                }
                block[used++] = value;
            }
            p->last[c] = sample;
        }
        if (p->phase >= f->sample_rate) {
            p->phase -= f->sample_rate;
        }
        if (used == 512 || (used && i + 1 == f->nb_samples)) {
            int frames = used / channels;

            /* Some AVIs preload sound before the first picture. Video reads
             * must cross those packets before playback can drain the FIFO.
             * Grow once on demand, keeping the normal read-ahead unchanged. */
            if (av_audio_fifo_space(p->fifo) < frames) {
                int limit = rate + AUDIO_PACKET_MARGIN;

                if (av_audio_fifo_size(p->fifo) > limit - frames
                    || av_audio_fifo_realloc(p->fifo, limit) < 0) {
                    return -1;
                }
            }
            if (av_audio_fifo_write(p->fifo, &data, frames) != frames) return -1;
            used = 0;
        }
    }
    return 0;
}

static void
audio_packet(Video *p, AVPacket *packet)
{
    int rc = avcodec_send_packet(p->sound, packet);

    while (rc >= 0) {
        rc = avcodec_receive_frame(p->sound, p->samples);
        if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) return;
        if (!rc) {
            rc = queue_samples(p);
            av_frame_unref(p->samples);
        }
    }
    /* An MPEG seek can land in the middle of an MP2 or MP3 frame. Discard
     * only broken leading packets while finding a complete header. */
    if (rc == AVERROR_INVALIDDATA && p->seek_ms && !p->have_origin
        && (p->sound->codec_id == AV_CODEC_ID_MP2
            || p->sound->codec_id == AV_CODEC_ID_MP3)
        && p->preroll_errors++ < 4) {
        avcodec_flush_buffers(p->sound);
        return;
    }
    audio_disable(p);
}

/* Leave video packets in p->packet for the caller. */
static int
read_packet(Video *p)
{
    int rc;

    if (p->eof) return AVERROR_EOF;
    rc = av_read_frame(p->format, p->packet);
    if (rc == AVERROR_EOF) {
        p->eof = 1;
        if (p->sound) {
            audio_packet(p, NULL);
        }
    }
    if (rc < 0) return rc;
    if (p->packet->stream_index == p->stream) return 1;
    if (p->sound && p->packet->stream_index == p->track) {
        audio_packet(p, p->packet);
    }
    av_packet_unref(p->packet);
    return 0;
}

static int
audio_read(Video *p, void *data, int frames)
{
    int budget = 32, rc, count;

    if (!data) {
        audio_disable(p);
        return 0;
    }
    while (p->sound && !p->eof && budget--
           && p->queued < (int)FF_ARRAY_ELEMS(p->pictures)
           && p->queued_bytes < 512 * 1024
           && av_audio_fifo_size(p->fifo) < p->info.rate / 4) {
        rc = read_packet(p);
        if (rc == 1) {
            AVPacket *pkt = av_packet_alloc();
            if (!pkt) {
                av_packet_unref(p->packet);
                return -1;
            }
            av_packet_move_ref(pkt, p->packet);
            p->pictures[p->queued++] = pkt;
            p->queued_bytes += pkt->size;
        } else if (rc < 0 && rc != AVERROR_EOF) {
            return -1;
        }
    }
    if (!p->sound) return -1;
    count = av_audio_fifo_size(p->fifo);
    if (count < frames && !p->eof) return VIDEO_AUDIO_WAIT;
    return av_audio_fifo_read(p->fifo, &data, FFMIN(count, frames));
}

static int
next_picture(Video *p)
{
    int rc;

    if (p->queued) {
        AVPacket *pkt = p->pictures[0];
        p->queued_bytes -= pkt->size;
        av_packet_move_ref(p->packet, pkt);
        av_packet_free(&pkt);
        memmove(p->pictures, p->pictures + 1, --p->queued * sizeof(pkt));
        return 1;
    }
    do {
        rc = read_packet(p);
    } while (!rc);
    return rc;
}

static void
video_close(Video *p)
{
    if (!p) return;
    clear_packets(p);
    audio_disable(p);
    av_packet_free(&p->packet);
    av_frame_free(&p->frame);
    avcodec_free_context(&p->codec);
    avformat_close_input(&p->format);
    av_free(p->starts);
    av_free(p);
}

static int64_t
picture_time(const Video *p, unsigned picture)
{
    AVRational period = {p->info.fps_den, p->info.fps_num};

    return av_rescale_q(picture, period, (AVRational){1, 1000});
}

/* An open GOP can have leading B pictures that need the previous GOP.
 * The I picture's temporal reference tells us how many to skip. */
static int
mpeg_start(Video *p, const AVPacket *pkt, unsigned count)
{
    int i;

    if (!(pkt->flags & AV_PKT_FLAG_KEY) || pkt->pos < 0 || pkt->size < 10
        || AV_RB32(pkt->data) != 0x000001b3) {
        return 0;
    }
    for (i = 4; i <= pkt->size - 6; i++) {
        MpegStart *start;

        if (AV_RB32(pkt->data + i) != 0x00000100) continue;
        start = av_dynarray2_add((void **)&p->starts, &p->start_count, sizeof(*start),
                                 NULL);
        if (!start) return -1;
        start->offset = pkt->pos;
        start->picture = count + (AV_RB16(pkt->data + i + 4) >> 6);
        break;
    }
    return 0;
}

/* A raw MPEG-1 stream has no presentation timestamps. FFmpeg's bitrate
 * estimate can be orders of magnitude off for variable-rate encoders.
 * Its MPEG parser splits the stream into pictures without decoding them.
 * Keep a sparse byte index so a slider seek can start at a sequence header. */
static int
index_mpeg(Video *p)
{
    AVPacket *pkt = p->packet;
    unsigned count = 0;
    int64_t duration;
    int rc;

    /* Always allow a rewind, even without repeated sequence headers. */
    p->starts = av_mallocz(sizeof(*p->starts));
    if (!p->starts) return -1;
    p->start_count = 1;
    while ((rc = av_read_frame(p->format, pkt)) >= 0) {
        /* Leave room for another GOP within the 64-picture preview budget. */
        if (count >= p->starts[p->start_count - 1].picture + 24
            && mpeg_start(p, pkt, count) < 0) {
            return -1;
        }
        count++;
        av_packet_unref(pkt);
    }
    duration = picture_time(p, count);
    if (rc != AVERROR_EOF || duration <= 0 || duration >= INT32_MAX
        || av_seek_frame(p->format, -1, 0, AVSEEK_FLAG_BYTE) < 0) {
        return -1;
    }
    p->info.duration = duration;
    return 0;
}

/* MPEG program streams can pack several pictures after the last PES
 * timestamp. Parse a bounded tail to get the final picture's decode time.
 * The decoder may still hold a reordered picture after that packet. */
static int
mpeg_duration(Video *p)
{
    const int tail_bytes = 64 * 1024;
    AVStream *stream = p->format->streams[p->stream];
    AVPacket *pkt = p->packet;
    int64_t size, end = 0;
    int rc;

    if (stream->start_time == AV_NOPTS_VALUE || !p->format->pb
        || !(p->format->pb->seekable & AVIO_SEEKABLE_NORMAL)) {
        return 0;
    }
    size = avio_size(p->format->pb);
    if (size <= 0) return 0;
    if (size > tail_bytes
        && av_seek_frame(p->format, -1, size - tail_bytes, AVSEEK_FLAG_BYTE) < 0) {
        /* Keep the container estimate if only the tail seek failed. */
        return av_seek_frame(p->format, -1, 0, AVSEEK_FLAG_BYTE);
    }
    while ((rc = av_read_frame(p->format, pkt)) >= 0) {
        if (pkt->stream_index == p->stream && pkt->dts != AV_NOPTS_VALUE
            && pkt->duration > 0) {
            end = pkt->dts - stream->start_time
                  + pkt->duration * (1 + stream->codecpar->video_delay);
        }
        av_packet_unref(pkt);
    }
    if (av_seek_frame(p->format, -1, 0, AVSEEK_FLAG_BYTE) < 0) return -1;
    if (rc == AVERROR_EOF && end > 0) {
        int64_t ms = av_rescale_q(end, stream->time_base, (AVRational){1, 1000});

        /* A soundtrack can extend beyond the final picture. */
        if (ms > p->info.duration && ms < INT32_MAX) {
            p->info.duration = ms;
        }
    }
    return 0;
}

static int
video_open(const char *path, Video **out, VideoInfo *info,
           void (*log)(const char *, ...))
{
    const AVCodec *decoder;
    AVStream *stream;
    Video *p;
    AVRational rate;
    unsigned i;
    int error = -1;

    logger = log;
    av_log_set_callback(video_log);
    p = av_mallocz(sizeof(*p));
    if (!p) return -1;
    p->format = avformat_alloc_context();
    if (!p->format) goto fail;
    p->format->probesize = 256 * 1024;
    p->format->max_analyze_duration = AV_TIME_BASE;
    p->format->max_index_size = 64 * 1024;
    if (avformat_open_input(&p->format, path, NULL, NULL) < 0) goto fail;
    /* The FLIC demuxer supplies dimensions, timing and codec parameters
     * from the header. Stream analysis would read and decode the first
     * frame before our size check, then decode it again for display. */
    if (strcmp(p->format->iformat->name, "flic") != 0) {
        if (avformat_find_stream_info(p->format, NULL) < 0) goto fail;
    }
    p->stream = av_find_best_stream(p->format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
    if (p->stream < 0) goto fail;
    for (i = 0; i < p->format->nb_streams; i++) {
        const AVCodecParameters *par = p->format->streams[i]->codecpar;

        if (par->codec_type == AVMEDIA_TYPE_AUDIO) {
            /* Keep source metadata even if no linked decoder can play it.
             * audio_init replaces this fallback with the selected track. */
            p->info.has_audio = 1;
            p->track = i;
            break;
        }
    }
    stream = p->format->streams[p->stream];
    snprintf(p->info.codec, sizeof(p->info.codec), "%s", decoder->name);
    p->info.width = stream->codecpar->width;
    p->info.height = stream->codecpar->height;
    if (p->info.width < 1 || p->info.height < 1) goto fail;
    if (p->info.width > VIDEO_MAX_WIDTH || p->info.height > VIDEO_MAX_HEIGHT) {
        if (info) {
            *info = p->info;
        }
        error = VIDEO_TOO_LARGE;
        goto fail;
    }
    rate = av_guess_frame_rate(p->format, stream, NULL);
    if (rate.num <= 0 || rate.den <= 0) {
        rate = av_inv_q(stream->time_base);
    }
    p->info.fps_num = rate.num;
    p->info.fps_den = rate.den;
    if (rate.num <= 0 || rate.den <= 0) goto fail;
    p->info.interval = av_clip64(av_rescale(1000, rate.den, rate.num), 1, 60000);
    if (p->format->duration > 0 && p->format->duration / 1000 < INT32_MAX) {
        p->info.duration = p->format->duration / 1000;
    }
    /* FLIC stores its frame count in the original little-endian header.
     * The demuxer supplies the frame time base but may omit duration. */
    if (!p->info.duration && decoder->id == AV_CODEC_ID_FLIC
        && stream->codecpar->extradata_size >= 128) {
        const uint8_t *header = stream->codecpar->extradata;
        unsigned frames = header[6] + 256u * header[7];
        int64_t duration =
            av_rescale_q(frames, stream->time_base, (AVRational){1, 1000});
        if (duration > 0 && duration < INT32_MAX) {
            p->info.duration = duration;
        }
    }
    p->origin = stream->start_time;
    p->codec = avcodec_alloc_context3(decoder);
    p->frame = av_frame_alloc();
    p->packet = av_packet_alloc();
    if (!p->codec || !p->frame || !p->packet
        || avcodec_parameters_to_context(p->codec, stream->codecpar) < 0) {
        goto fail;
    }
    p->codec->thread_count = 1;
    /* FFmpeg checks the stride-aligned width (up to 64 pixels) here.
     * The source dimensions are checked separately before codec setup. */
    p->codec->max_pixels = FFALIGN(VIDEO_MAX_WIDTH, 64) * VIDEO_MAX_HEIGHT;
    p->codec->idct_algo = FF_IDCT_SIMPLE;
    p->codec->err_recognition = AV_EF_EXPLODE;
    if (decoder->id == AV_CODEC_ID_MPEG1VIDEO) {
        const char *format = p->format->iformat->name;

        if (!strcmp(format, "mpegvideo") && index_mpeg(p) < 0) goto fail;
        if (!strcmp(format, "mpeg") && mpeg_duration(p) < 0) goto fail;
    }
    if (avcodec_open2(p->codec, decoder, NULL) < 0) goto fail;
    audio_init(p);
    if (p->info.has_audio) {
        const AVCodecParameters *par = p->format->streams[p->track]->codecpar;

        snprintf(p->info.audio_codec, sizeof(p->info.audio_codec), "%s",
                 avcodec_get_name(par->codec_id));
    }
    if (info) {
        *info = p->info;
    }
    *out = p;
    return 0;
fail:
    video_close(p);
    return error;
}

static void
video_get_info(Video *p, VideoInfo *info)
{
    *info = p->info;
}

/* Keep the source pixels so a paused movie can be resized without
 * seeking or decoding again. */
static void
convert_yuv420(const AVFrame *f, VideoFrame *out)
{
    int x, y;
    unsigned char *dst = out->pixels;

    for (y = 0; y < out->h; ++y) {
        const uint8_t *luma = f->data[0] + y * f->linesize[0];
        const uint8_t *cb = f->data[1] + (y / 2) * f->linesize[1];
        const uint8_t *cr = f->data[2] + (y / 2) * f->linesize[2];

        for (x = 0; x < out->w; ++x) {
            int l = (luma[x] - 16) * 298 + 128;
            int u = cb[x / 2] - 128, v = cr[x / 2] - 128;

            *dst++ = av_clip_uint8((l + 409 * v) >> 8);
            *dst++ = av_clip_uint8((l - 100 * u - 208 * v) >> 8);
            *dst++ = av_clip_uint8((l + 516 * u) >> 8);
            *dst++ = 255;
        }
    }
}

/* Component descriptors also cover packed
 * BGR and 15/16-bit Cinepak and Microsoft Video frames. */
static int
convert(Video *p, VideoFrame *out)
{
    AVFrame *f = p->frame;
    const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(f->format);
    uint16_t row[3][VIDEO_MAX_WIDTH];
    int x, y, c, rgb, pal, full;
    unsigned char *dst = out->pixels;

    if (!d || f->width != p->info.width || f->height != p->info.height) return -1;
    pal = f->format == AV_PIX_FMT_PAL8;
    rgb = d->flags & AV_PIX_FMT_FLAG_RGB;
    full = f->color_range == AVCOL_RANGE_JPEG;
    p->info.pal8 = pal && p->codec->codec_id == AV_CODEC_ID_FLIC;
    if (pal) {
        memcpy(out->palette, f->data[1], sizeof(out->palette));
    } else if (d->nb_components < 3 || (!rgb && d->comp[0].depth != 8)) {
        return -1;
    }
    out->w = f->width;
    out->h = f->height;
    if (f->format == AV_PIX_FMT_YUV420P && !full) {
        convert_yuv420(f, out);
        return 1;
    }
    for (y = 0; y < out->h; y++) {
        if (!pal) {
            for (c = 0; c < 3; c++) {
                int shift = c && !rgb;
                av_read_image_line(
                    row[c], (const uint8_t **)f->data, f->linesize, d, 0,
                    y >> (shift ? d->log2_chroma_h : 0), c,
                    AV_CEIL_RSHIFT(f->width, shift ? d->log2_chroma_w : 0), 0);
            }
        }
        for (x = 0; x < out->w; x++) {
            if (pal) {
                unsigned index = f->data[0][y * f->linesize[0] + x];
                uint32_t color = out->palette[index];
                if (p->info.pal8) {
                    *dst++ = index;
                    continue;
                }
                *dst++ = color >> 16;
                *dst++ = color >> 8;
                *dst++ = color;
            } else if (rgb) {
                for (c = 0; c < 3; c++) {
                    *dst++ = row[c][x] * 255 / ((1 << d->comp[c].depth) - 1);
                }
            } else {
                int l = row[0][x], u = row[1][x >> d->log2_chroma_w] - 128,
                    v = row[2][x >> d->log2_chroma_w] - 128;
                l = full ? l * 256 : (l - 16) * 298;
                *dst++ = av_clip_uint8((l + (full ? 359 : 409) * v + 128) >> 8);
                *dst++ = av_clip_uint8(
                    (l - (full ? 88 : 100) * u - (full ? 183 : 208) * v + 128) >> 8);
                *dst++ = av_clip_uint8((l + (full ? 454 : 516) * u + 128) >> 8);
            }
            *dst++ = 255;
        }
    }
    return 1;
}

static int
video_decode_frame(Video *p, uint32_t *ms)
{
    AVStream *s = p->format->streams[p->stream];
    int rc;
    int64_t pts;

    for (;;) {
        rc = avcodec_receive_frame(p->codec, p->frame);
        if (rc == 0) break;
        if (rc == AVERROR_EOF) return 0;
        if (rc != AVERROR(EAGAIN) || p->draining) return -1;
        rc = next_picture(p);
        if (rc == AVERROR_EOF) {
            p->draining = 1;
            rc = avcodec_send_packet(p->codec, NULL);
        } else if (rc >= 0) {
            if (p->packet->stream_index == p->stream) {
                rc = avcodec_send_packet(p->codec, p->packet);
            }
            av_packet_unref(p->packet);
        }
        if (rc < 0) return -1;
    }
    if (p->starts) {
        *ms = picture_time(p, p->picture++);
        return 1;
    }
    pts = p->frame->best_effort_timestamp;
    *ms = p->next;
    if (pts != AV_NOPTS_VALUE) {
        if (p->origin == AV_NOPTS_VALUE) {
            p->origin = pts;
        }
        pts = av_rescale_q(pts - p->origin, s->time_base, (AVRational){1, 1000});
        if (pts >= 0 && pts < INT32_MAX) {
            *ms = pts;
        }
    }
    p->next = *ms + p->info.interval;
    return 1;
}

static int
video_render(Video *p, VideoFrame *out)
{
    int rc = out ? convert(p, out) : 1;

    av_frame_unref(p->frame);
    return rc;
}

static int
video_seek(Video *p, uint32_t ms)
{
    AVStream *s = p->format->streams[p->stream];
    uint32_t target = ms;
    int64_t pos;
    int rc;

    /* MPEG program stream seeks can land between sequence headers.
     * Allow a GOP of preroll and include the first header near the start. */
    if (!strcmp(p->format->iformat->name, "mpeg")) {
        target = ms > 1000 ? ms - 1000 : 0;
    }
    if (p->starts) {
        unsigned n = p->start_count;

        while (n && picture_time(p, p->starts[n - 1].picture) > ms) {
            n--;
        }
        pos = n ? p->starts[n - 1].offset : 0;
        rc = av_seek_frame(p->format, -1, pos, AVSEEK_FLAG_BYTE);
        if (rc >= 0) {
            p->picture = n ? p->starts[n - 1].picture : 0;
        }
    } else if (!target) {
        rc = av_seek_frame(p->format, -1, 0, AVSEEK_FLAG_BYTE);
    } else {
        pos = av_rescale_q(target, (AVRational){1, 1000}, s->time_base);
        if (p->origin != AV_NOPTS_VALUE) {
            pos += p->origin;
        }
        rc = av_seek_frame(p->format, p->stream, pos, AVSEEK_FLAG_BACKWARD);
    }
    if (rc < 0) return -1;
    clear_packets(p);
    av_frame_unref(p->frame);
    p->have_origin = p->preroll_errors = 0;
    p->eof = 0;
    audio_disable(p);
    p->info.rate = p->info.channels = 0;
    p->phase = 0;
    p->seek_ms = ms;
    p->info.audio_origin = ms;
    audio_init(p);
    avcodec_flush_buffers(p->codec);
    p->draining = 0;
    p->next = ms;
    return 0;
}

const VideoApi video_api = {VIDEO_ABI,      video_open,         video_close,
                            video_get_info, video_decode_frame, video_render,
                            video_seek,     audio_read};
