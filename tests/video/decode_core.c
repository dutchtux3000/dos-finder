/* Shared by the Linux probe and the DOS test DXE. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include "probe_api.h"

#define FRAME_BYTES (800 * 600 * 4 + 1024)

typedef struct Probe {
    AVFormatContext *format;
    AVCodecContext *codec;
    AVPacket *packet;
    AVFrame *frame;
    unsigned char *pixels;
    int stream, frames, width, height, audio, monotonic;
    enum AVPixelFormat pixel_format;
    uint32_t first_hash, last_hash, hash;
    double first_pts, last_pts;
} Probe;

static uint32_t
hash_bytes(uint32_t hash, const unsigned char *data, int count)
{
    int i;

    for (i = 0; i < count; ++i) {
        hash = (hash ^ data[i]) * UINT32_C(16777619);
    }
    return hash;
}

static int
receive_frames(Probe *p)
{
    int rc, bytes;
    uint32_t hash;
    double pts;

    while ((rc = avcodec_receive_frame(p->codec, p->frame)) >= 0) {
        if (p->frame->width < 1 || p->frame->width > 800 || p->frame->height < 1
            || p->frame->height > 600) {
            return AVERROR(EINVAL);
        }
        if (p->frames
            && (p->width != p->frame->width || p->height != p->frame->height
                || p->pixel_format != p->frame->format)) {
            return AVERROR(EINVAL);
        }
        p->width = p->frame->width;
        p->height = p->frame->height;
        p->pixel_format = p->frame->format;
        bytes = av_image_copy_to_buffer(
            p->pixels, FRAME_BYTES, (const uint8_t *const *)p->frame->data,
            p->frame->linesize, p->pixel_format, p->width, p->height, 1);
        if (bytes < 0) return bytes;
        hash = hash_bytes(UINT32_C(2166136261), p->pixels, bytes);
        p->hash = hash_bytes(p->hash, p->pixels, bytes);
        pts = p->frame->best_effort_timestamp == AV_NOPTS_VALUE
                  ? -1.0
                  : p->frame->best_effort_timestamp
                        * av_q2d(p->format->streams[p->stream]->time_base);
        if (p->frames == 0) {
            p->first_hash = hash;
            p->first_pts = pts;
        } else if (pts < p->last_pts) {
            p->monotonic = 0;
        }
        p->last_hash = hash;
        p->last_pts = pts;
        ++p->frames;
        av_frame_unref(p->frame);
    }
    return rc == AVERROR(EAGAIN) || rc == AVERROR_EOF ? 0 : rc;
}

static int
run_probe(Probe *p, const char *path)
{
    const AVCodec *decoder;
    AVStream *stream;
    unsigned int i;
    int rc;

    p->hash = UINT32_C(2166136261);
    p->monotonic = 1;
    p->format = avformat_alloc_context();
    if (p->format == NULL) return AVERROR(ENOMEM);
    p->format->probesize = 256 * 1024;
    p->format->max_analyze_duration = AV_TIME_BASE;
    p->format->max_index_size = 64 * 1024;
    rc = avformat_open_input(&p->format, path, NULL, NULL);
    if (rc < 0) return rc;
    rc = avformat_find_stream_info(p->format, NULL);
    if (rc < 0) return rc;
    p->stream = av_find_best_stream(p->format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
    if (p->stream < 0) return p->stream;
    for (i = 0; i < p->format->nb_streams; ++i) {
        if (p->format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            p->audio = 1;
        }
    }
    stream = p->format->streams[p->stream];
    if (stream->codecpar->width < 1 || stream->codecpar->width > 800
        || stream->codecpar->height < 1 || stream->codecpar->height > 600) {
        return AVERROR(EINVAL);
    }
    p->codec = avcodec_alloc_context3(decoder);
    if (p->codec == NULL) return AVERROR(ENOMEM);
    rc = avcodec_parameters_to_context(p->codec, stream->codecpar);
    if (rc < 0) return rc;
    p->codec->thread_count = 1;
    p->codec->idct_algo = FF_IDCT_SIMPLE;
    /* FFmpeg checks the stride-aligned width (up to 64 pixels) here.
     * The source dimensions are checked separately before codec setup. */
    p->codec->max_pixels = FFALIGN(800, 64) * 600;
    p->codec->err_recognition = AV_EF_EXPLODE;
    rc = avcodec_open2(p->codec, decoder, NULL);
    if (rc < 0) return rc;
    p->packet = av_packet_alloc();
    p->frame = av_frame_alloc();
    p->pixels = av_malloc(FRAME_BYTES);
    if (p->packet == NULL || p->frame == NULL || p->pixels == NULL) {
        return AVERROR(ENOMEM);
    }
    while ((rc = av_read_frame(p->format, p->packet)) >= 0) {
        if (p->packet->stream_index == p->stream) {
            rc = avcodec_send_packet(p->codec, p->packet);
            av_packet_unref(p->packet);
            if (rc < 0) return rc;
            rc = receive_frames(p);
            if (rc < 0) return rc;
        } else {
            av_packet_unref(p->packet);
        }
    }
    if (rc != AVERROR_EOF) return rc;
    rc = avcodec_send_packet(p->codec, NULL);
    if (rc < 0) return rc;
    rc = receive_frames(p);
    if (rc < 0) return rc;
    return p->frames > 0 ? 0 : AVERROR_INVALIDDATA;
}

static int
video_probe_decode(const char *path, VideoProbeResult *result)
{
    Probe p;
    int rc;
    const char *name;

    if (path == NULL || result == NULL) return AVERROR(EINVAL);
    memset(&p, 0, sizeof(p));
    memset(result, 0, sizeof(*result));
    p.pixel_format = AV_PIX_FMT_NONE;
    av_log_set_level(AV_LOG_QUIET);
    rc = run_probe(&p, path);
    av_packet_free(&p.packet);
    av_frame_free(&p.frame);
    avcodec_free_context(&p.codec);
    avformat_close_input(&p.format);
    av_freep(&p.pixels);
    result->frames = p.frames;
    result->width = p.width;
    result->height = p.height;
    result->audio = p.audio;
    result->monotonic = p.monotonic;
    result->first_hash = p.first_hash;
    result->last_hash = p.last_hash;
    result->hash = p.hash;
    result->first_pts = p.first_pts;
    result->last_pts = p.last_pts;
    name = av_get_pix_fmt_name(p.pixel_format);
    if (name != NULL) {
        snprintf(result->pixel_format, sizeof(result->pixel_format), "%s", name);
    }
    return rc;
}

const VideoProbeApi video_probe_api = {sizeof(VideoProbeApi), 1, video_probe_decode};
