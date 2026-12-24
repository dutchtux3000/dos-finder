/* Decode only the sound track. No Finder, device, resampling or playback clock. */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifdef __DJGPP__
#include <dpmi.h>
#include <go32.h>
#include <io.h>
#include <sys/farptr.h>
#else
#include <dirent.h>
#endif
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include "probe_alloc.h"

typedef struct {
    const char *codec;
    int rate, channels;
    uint64_t samples;
    uint32_t hash;
    FILE *output;
} Track;

static double
timer_ms(void)
{
#ifdef __DJGPP__
    return (double)uclock() * 1000 / UCLOCKS_PER_SEC;
#else
    return (double)clock() * 1000 / CLOCKS_PER_SEC;
#endif
}

static int
files_open(void)
{
    int count = 0;
#ifdef __DJGPP__
    int i;

    for (i = 0; i < 255; ++i) {
        __dpmi_regs regs;

        memset(&regs, 0, sizeof(regs));
        regs.x.ax = 0x4400;
        regs.x.bx = i;
        if (__dpmi_int(0x21, &regs) != 0) return -1;
        if (!(regs.x.flags & 1)) ++count;
    }
#else
    DIR *dir = opendir("/proc/self/fd");
    struct dirent *entry;

    if (!dir) return -1;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] != '.') ++count;
    }
    closedir(dir);
#endif
    return count;
}

/* Produce signed 16-bit little-endian PCM in channel order, one block at a time. */
static int
consume(Track *t, const AVFrame *frame)
{
    unsigned char pcm[4096];
    int channels = frame->ch_layout.nb_channels;
    int planar = frame->format == AV_SAMPLE_FMT_S16P;
    int start, n, i, channel, index, length;
    uint16_t sample;

    if (frame->sample_rate <= 0 || channels < 1 || channels > 2
        || (!planar && frame->format != AV_SAMPLE_FMT_S16
            && frame->format != AV_SAMPLE_FMT_U8))
        return AVERROR(EINVAL);
    if (t->samples && (t->rate != frame->sample_rate || t->channels != channels))
        return AVERROR(EINVAL);
    t->rate = frame->sample_rate;
    t->channels = channels;
    for (start = 0; start < frame->nb_samples; start += n) {
        n = FFMIN(1024, frame->nb_samples - start);
        length = 0;
        for (i = start; i < start + n; ++i) {
            for (channel = 0; channel < channels; ++channel) {
                index = i * channels + channel;
                if (frame->format == AV_SAMPLE_FMT_U8) {
                    sample = (uint16_t)((frame->data[0][index] - 128) * 256);
                } else {
                    const uint8_t *plane = frame->data[planar ? channel : 0];

                    memcpy(&sample, plane + 2 * (planar ? i : index), sizeof(sample));
                }
                pcm[length++] = (unsigned char)sample;
                pcm[length++] = (unsigned char)(sample >> 8);
            }
        }
        for (i = 0; i < length; ++i) {
            t->hash = (t->hash ^ pcm[i]) * UINT32_C(16777619);
        }
        if (t->output && fwrite(pcm, 1, length, t->output) != (size_t)length)
            return AVERROR(EIO);
        t->samples += n;
    }
    return 0;
}

static int
decode(Track *t, const char *path)
{
    AVFormatContext *fmt = avformat_alloc_context();
    AVCodecContext *ctx = NULL;
    AVPacket *packet = NULL;
    AVFrame *frame = NULL;
    const AVCodec *decoder;
    int stream, rc, drain;

    if (!fmt) return AVERROR(ENOMEM);
    fmt->probesize = 256 * 1024;
    fmt->max_analyze_duration = AV_TIME_BASE;
    fmt->max_index_size = 64 * 1024;
    rc = avformat_open_input(&fmt, path, NULL, NULL);
    if (rc < 0) goto done;
    rc = avformat_find_stream_info(fmt, NULL);
    if (rc < 0) goto done;
    stream = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
    if (stream < 0) {
        rc = stream;
        goto done;
    }
    t->codec = decoder->name;
    ctx = avcodec_alloc_context3(decoder);
    packet = av_packet_alloc();
    frame = av_frame_alloc();
    if (!ctx || !packet || !frame) {
        rc = AVERROR(ENOMEM);
        goto done;
    }
    rc = avcodec_parameters_to_context(ctx, fmt->streams[stream]->codecpar);
    if (rc < 0) goto done;
    ctx->thread_count = 1;
    ctx->err_recognition = AV_EF_EXPLODE;
    rc = avcodec_open2(ctx, decoder, NULL);
    if (rc < 0) goto done;
    for (;;) {
        rc = av_read_frame(fmt, packet);
        drain = rc == AVERROR_EOF;
        if (rc < 0 && !drain) goto done;
        if (!drain && packet->stream_index != stream) {
            av_packet_unref(packet);
            continue;
        }
        rc = avcodec_send_packet(ctx, drain ? NULL : packet);
        av_packet_unref(packet);
        if (rc < 0) goto done;
        while ((rc = avcodec_receive_frame(ctx, frame)) >= 0) {
            rc = consume(t, frame);
            av_frame_unref(frame);
            if (rc < 0) goto done;
        }
        if (drain || rc != AVERROR(EAGAIN)) break;
    }
    if (drain && rc == AVERROR_EOF && t->samples) rc = 0;
done:
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&ctx);
    avformat_close_input(&fmt);
    return rc;
}

static int
measure(const char *path, FILE *pcm, FILE *report, Track *t)
{
    int before = files_open(), rc, delta, intact = 1;
    size_t base = probe_live_bytes(), peak;
    double start, ms;
#ifdef __DJGPP__
    unsigned long vector = _farpeekl(_dos_ds, 0x15 * 4);
#endif

    memset(t, 0, sizeof(*t));
    t->codec = "none";
    t->hash = UINT32_C(2166136261);
    t->output = pcm;
    probe_reset_peak();
    start = timer_ms();
    rc = decode(t, path);
    if (pcm && fflush(pcm)) rc = AVERROR(EIO);
    ms = timer_ms() - start;
    peak = probe_peak_bytes() - base;
#ifdef __DJGPP__
    intact = _farpeekl(_dos_ds, 0x15 * 4) == vector;
#endif
    delta = files_open() - before;
    fprintf(report,
            "%s codec=%s rate=%d channels=%d samples=%llu hash=%08lx "
#ifdef __DJGPP__
            "elapsed_ms=%.3f "
#else
            "cpu_ms=%.3f "
#endif
            "peak_bytes=%lu live_delta=%ld fd_delta=%d rc=%d\n",
            path, t->codec, t->rate, t->channels, (unsigned long long)t->samples,
            (unsigned long)t->hash, ms, (unsigned long)peak,
            (long)probe_live_bytes() - (long)base, delta, rc);
    if (!intact) {
        fputs("FAIL INT 15h changed during audio decode\n", report);
        return 2;
    }
    if (delta || before < 0 || probe_live_bytes() != base) return 2;
    if (!rc && !peak) return 2;
    return rc < 0;
}

static int
check_cases(void)
{
    FILE *cases = fopen("CASES.TXT", "r");
    char path[64];
    unsigned long samples, hash;
    int rate, channels, failed = 0, count = 0, status;
    Track t;

    if (!cases) return 1;
    while (fscanf(cases, "%63s%d%d%lu%lx", path, &rate, &channels, &samples, &hash)
           == 5) {
        status = measure(path, NULL, stdout, &t);
        /* The long fixture contains over 3 MiB of PCM. */
        if (probe_peak_bytes() > 2 * 1024 * 1024 || status != (rate == 0)
            || (rate
                && (t.rate != rate || t.channels != channels || t.samples != samples
                    || t.hash != hash))) {
            printf("FAIL %s\n", path);
            failed = 1;
        }
        ++count;
    }
    if (!feof(cases) || !count) failed = 1;
    fclose(cases);
    puts(failed ? "RESULT FAIL" : "RESULT OK");
    return failed;
}

int
main(int argc, char **argv)
{
    Track t;
    int i, failed = 0;

    av_log_set_level(AV_LOG_ERROR);
    if (argc == 2 && !strcmp(argv[1], "--check")) return check_cases();
    if (argc == 3 && !strcmp(argv[1], "--pcm")) {
#ifdef __DJGPP__
        if (setmode(fileno(stdout), O_BINARY) < 0) return 2;
#endif
        return measure(argv[2], stdout, stderr, &t);
    }
    if (argc < 2 || !strcmp(argv[1], "--pcm")) {
        fputs("usage: audio_probe FILE ... | --pcm FILE > TRACK.RAW\n", stderr);
        return 2;
    }
    for (i = 1; i < argc; ++i) {
        if (measure(argv[i], NULL, stdout, &t)) failed = 1;
    }
    return failed;
}
