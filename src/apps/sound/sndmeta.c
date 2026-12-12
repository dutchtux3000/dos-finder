#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "apps/sound/sndmeta.h"

#define MP3_SCAN_MAX 262144L

static unsigned
u16le(const unsigned char *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

static unsigned
u16be(const unsigned char *p)
{
    return ((unsigned)p[0] << 8) | (unsigned)p[1];
}

static int
read_at(FILE *fp, long off, unsigned char *p, size_t n)
{
    return off >= 0 && fseek(fp, off, SEEK_SET) == 0 && fread(p, 1, n, fp) == n;
}

static int
skip_n(FILE *fp, unsigned long n)
{
    long pos;

    if (n == 0) {
        return 1;
    }
    if (n > (unsigned long)LONG_MAX) {
        return 0;
    }
    pos = ftell(fp);
    if (pos < 0 || pos > LONG_MAX - (long)n) {
        return 0;
    }
    return fseek(fp, pos + (long)n, SEEK_SET) == 0;
}

static int
ext_is(const char *dot, const char *ext)
{
    int i;
    unsigned char c;

    for (i = 0; ext[i] != '\0'; i++) {
        c = (unsigned char)dot[i];
        if (c >= 'A' && c <= 'Z') {
            c = (unsigned char)(c - 'A' + 'a');
        }
        if ((char)c != ext[i]) {
            return 0;
        }
    }
    return dot[i] == '\0';
}

static void
add_piece(char *dst, int n, const char *piece)
{
    int len, add;

    if (dst == NULL || n < 2 || piece == NULL || piece[0] == '\0') {
        return;
    }
    len = (int)strlen(dst);
    add = (int)strlen(piece);
    if (len == 0) {
        if (add >= n) {
            add = n - 1;
        }
        memcpy(dst, piece, (size_t)add);
        dst[add] = '\0';
        return;
    }
    if (len + 2 + add >= n) {
        return;
    }
    dst[len] = ',';
    dst[len + 1] = ' ';
    memcpy(dst + len + 2, piece, (size_t)add + 1);
}

static void
copy_title(char *dst, int n, const unsigned char *src, int src_n)
{
    int i, w, s;

    if (dst == NULL || n < 2) {
        if (dst != NULL && n > 0) {
            dst[0] = '\0';
        }
        return;
    }
    w = 0;
    for (i = 0; i < src_n; i++) {
        if (src[i] == 0) {
            break;
        }
        if (src[i] < 32) {
            continue;
        }
        if (w < n - 1) {
            dst[w++] = (char)src[i];
        }
    }
    dst[w] = '\0';
    s = 0;
    while (dst[s] == ' ') {
        s++;
    }
    if (s > 0) {
        memmove(dst, dst + s, strlen(dst + s) + 1);
    }
    w = (int)strlen(dst);
    while (w > 0 && dst[w - 1] == ' ') {
        w--;
        dst[w] = '\0';
    }
}

static void
length_text(unsigned long ms, char *dst, int n)
{
    unsigned long sec, m;

    if (dst == NULL || n < 6) {
        return;
    }
    sec = ms / 1000ul;
    m = sec / 60ul;
    sec = sec % 60ul;
    if (m > 999ul) {
        m = 999ul;
    }
    snprintf(dst, (size_t)n, "%02lu:%02lu", m, sec);
}

static void
channel_piece(char *dst, int n, int channels)
{
    if (dst == NULL || n < 2) {
        return;
    }
    dst[0] = '\0';
    if (channels == 1) {
        snprintf(dst, (size_t)n, "mono");
    } else if (channels == 2) {
        snprintf(dst, (size_t)n, "stereo");
    } else if (channels > 2 && channels <= 64) {
        snprintf(dst, (size_t)n, "%d channels", channels);
    }
}

static const char *
wav_codec(unsigned format)
{
    if (format == 1) {
        return "PCM";
    }
    if (format == 2) {
        return "ADPCM";
    }
    if (format == 3) {
        return "Float";
    }
    if (format == 6) {
        return "A-law";
    }
    if (format == 7) {
        return "mu-law";
    }
    if (format == 17) {
        return "IMA ADPCM";
    }
    return "Compressed";
}

static void
finish_wav(SndInfo *info, unsigned format, unsigned long rate, unsigned channels,
           unsigned bits, int have_data, unsigned long data_bytes)
{
    char piece[32];
    unsigned long frame;
    unsigned long long frames, ms;

    info->known = 1;
    info->rate = (rate > 0 && rate <= 1000000ul) ? (int)rate : 0;
    info->channels = (channels > 0 && channels <= 64u) ? (int)channels : 0;
    info->bits = (bits > 0 && bits <= 64u) ? (int)bits : 0;
    add_piece(info->format, (int)sizeof(info->format), wav_codec(format));
    if (info->rate > 0) {
        snprintf(piece, sizeof(piece), "%d Hz", info->rate);
        add_piece(info->format, (int)sizeof(info->format), piece);
    }
    channel_piece(piece, (int)sizeof(piece), info->channels);
    add_piece(info->format, (int)sizeof(info->format), piece);
    if (info->bits > 0) {
        snprintf(piece, sizeof(piece), "%d-bit", info->bits);
        add_piece(info->format, (int)sizeof(info->format), piece);
    }
    if (!have_data || info->rate <= 0 || info->channels <= 0 || info->bits < 8
        || (info->bits % 8) != 0) {
        return;
    }
    if (format != 1 && format != 3) {
        return;
    }
    frame = (unsigned long)info->channels * (unsigned long)(info->bits / 8);
    if (frame == 0) {
        return;
    }
    frames = (unsigned long long)data_bytes / frame;
    ms = frames * 1000ull / (unsigned long long)info->rate;
    if (ms > 0xffffffffull) {
        ms = 0xffffffffull;
    }
    info->duration_ms = (unsigned long)ms;
    info->has_length = 1;
    length_text(info->duration_ms, info->extra, (int)sizeof(info->extra));
}

static void
read_wav(FILE *fp, SndInfo *info)
{
    unsigned char id[12];
    unsigned char fmtb[16];
    unsigned long chunk, rate, data_bytes;
    unsigned format, channels, bits;
    int have_fmt, have_data;

    if (!read_at(fp, 0, id, 12)) {
        return;
    }
    if (memcmp(id, "RIFF", 4) != 0 || memcmp(id + 8, "WAVE", 4) != 0) {
        return;
    }
    if (fseek(fp, 12, SEEK_SET) != 0) {
        return;
    }
    have_fmt = 0;
    have_data = 0;
    format = 0;
    channels = 0;
    bits = 0;
    rate = 0;
    data_bytes = 0;
    while (fread(id, 1, 4, fp) == 4) {
        if (fread(fmtb, 1, 4, fp) != 4) {
            break;
        }
        chunk = (unsigned long)fmtb[0] | ((unsigned long)fmtb[1] << 8)
                | ((unsigned long)fmtb[2] << 16) | ((unsigned long)fmtb[3] << 24);
        if (memcmp(id, "fmt ", 4) == 0 && chunk >= 16) {
            if (fread(fmtb, 1, 16, fp) != 16) {
                break;
            }
            format = u16le(fmtb);
            channels = u16le(fmtb + 2);
            rate = (unsigned long)fmtb[4] | ((unsigned long)fmtb[5] << 8)
                   | ((unsigned long)fmtb[6] << 16) | ((unsigned long)fmtb[7] << 24);
            bits = u16le(fmtb + 14);
            have_fmt = 1;
            if (!skip_n(fp, chunk - 16)) {
                break;
            }
        } else if (memcmp(id, "data", 4) == 0 && !have_data) {
            data_bytes = chunk;
            have_data = 1;
            if (!skip_n(fp, chunk)) {
                break;
            }
        } else if (!skip_n(fp, chunk)) {
            break;
        }
        if ((chunk & 1ul) && !skip_n(fp, 1)) {
            break;
        }
    }
    if (!have_fmt) {
        return;
    }
    finish_wav(info, format, rate, channels, bits, have_data, data_bytes);
}

static int
mp3_header(const unsigned char *h, int avail, int *frame_len, int *rate, int *channels,
           int *kbps, int *mode)
{
    int ver, layer, br_i, sr_i, pad, ch, bitrate, sample, scale;
    static const int br_v1[16] = {0,   32,  40,  48,  56,  64,  80,  96,
                                  112, 128, 160, 192, 224, 256, 320, 0};
    static const int br_v2[16] = {0,  8,  16, 24,  32,  40,  48,  56,
                                  64, 80, 96, 112, 128, 144, 160, 0};
    static const int sr_v1[4] = {44100, 48000, 32000, 0};
    static const int sr_v2[4] = {22050, 24000, 16000, 0};
    static const int sr_v25[4] = {11025, 12000, 8000, 0};

    if (avail < 4 || h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) {
        return 0;
    }
    ver = (h[1] >> 3) & 3;
    layer = (h[1] >> 1) & 3;
    if (ver == 1 || layer != 1) {
        return 0;
    }
    br_i = (h[2] >> 4) & 15;
    sr_i = (h[2] >> 2) & 3;
    pad = (h[2] >> 1) & 1;
    ch = (h[3] >> 6) & 3;
    if (br_i == 0 || br_i == 15 || sr_i == 3) {
        return 0;
    }
    if (ver == 3) {
        bitrate = br_v1[br_i];
        sample = sr_v1[sr_i];
        scale = 144;
    } else if (ver == 2) {
        bitrate = br_v2[br_i];
        sample = sr_v2[sr_i];
        scale = 72;
    } else {
        bitrate = br_v2[br_i];
        sample = sr_v25[sr_i];
        scale = 72;
    }
    if (bitrate <= 0 || sample <= 0) {
        return 0;
    }
    *frame_len = (scale * bitrate * 1000) / sample + pad;
    if (*frame_len < 24) {
        return 0;
    }
    *rate = sample;
    *kbps = bitrate;
    *mode = ch;
    *channels = (ch == 3) ? 1 : 2;
    return 1;
}

static int
mp3_sync_at(FILE *fp, long off, long file_len)
{
    unsigned char b[2];

    if (off < 0 || off > file_len - 2) {
        return 0;
    }
    if (!read_at(fp, off, b, 2)) {
        return 0;
    }
    return b[0] == 0xFF && (b[1] & 0xE0) == 0xE0;
}

static void
finish_mp3(SndInfo *info, long file_len, int rate, int channels, int kbps, int mode,
           unsigned long long xing_samples)
{
    char piece[32];
    unsigned long long ms;
    const char *chan;

    info->known = 1;
    info->rate = rate;
    info->channels = channels;
    info->bitrate_kbps = kbps;
    if (channels == 1 || mode == 3) {
        chan = "mono";
    } else if (mode == 1) {
        chan = "joint stereo";
    } else if (mode == 2) {
        chan = "dual";
    } else {
        chan = "stereo";
    }
    add_piece(info->format, (int)sizeof(info->format), "Layer III");
    snprintf(piece, sizeof(piece), "%d Hz", rate);
    add_piece(info->format, (int)sizeof(info->format), piece);
    add_piece(info->format, (int)sizeof(info->format), chan);
    snprintf(piece, sizeof(piece), "%d kbps", kbps);
    add_piece(info->format, (int)sizeof(info->format), piece);
    if (file_len <= 0 || kbps <= 0) {
        return;
    }
    if (xing_samples > 0) {
        ms = xing_samples * 1000ull / (unsigned long long)rate;
    } else {
        ms = (unsigned long long)file_len * 8ull / (unsigned long long)kbps;
    }
    if (ms > 0xffffffffull) {
        ms = 0xffffffffull;
    }
    info->duration_ms = (unsigned long)ms;
    info->has_length = 1;
    length_text(info->duration_ms, info->extra, (int)sizeof(info->extra));
}

static void
read_mp3(FILE *fp, SndInfo *info)
{
    unsigned char buf[8192];
    unsigned char header[48]; /* MPEG header, stereo side info, Xing frame count. */
    const unsigned char *frame;
    unsigned long long xing_samples;
    long file_len, start, pos, limit, frame_at, next;
    int n, i, frame_len, rate, channels, kbps, mode, want, header_len;

    if (fseek(fp, 0, SEEK_END) != 0) {
        return;
    }
    file_len = ftell(fp);
    if (file_len < 0) {
        return;
    }
    start = mp3_read_tags(fp, &file_len, &info->mp3_tags);
    limit = file_len - start > MP3_SCAN_MAX ? start + MP3_SCAN_MAX : file_len;
    pos = start;
    while (limit - pos >= 4) {
        if (fseek(fp, pos, SEEK_SET) != 0) {
            return;
        }
        want = file_len - pos < (long)sizeof(buf) ? (int)(file_len - pos)
                                                  : (int)sizeof(buf);
        n = (int)fread(buf, 1, (size_t)want, fp);
        if (n < 4) {
            return;
        }
        i = 0;
        while (i + 4 <= n && i <= limit - pos - 4) {
            if (mp3_header(buf + i, n - i, &frame_len, &rate, &channels, &kbps, &mode)
                && frame_len <= file_len - pos - i) {
                frame_at = pos + i;
                next = frame_at + frame_len;
                if (next == file_len
                    || (next < file_len && mp3_sync_at(fp, next, file_len))) {
                    header_len = frame_len < (int)sizeof(header) ? frame_len
                                                                 : (int)sizeof(header);
                    frame = buf + i;
                    if (header_len > n - i) {
                        if (read_at(fp, frame_at, header, (size_t)header_len)) {
                            frame = header;
                        } else {
                            header_len = n - i;
                        }
                    }
                    xing_samples = mp3_xing_samples(frame, header_len, NULL);
                    finish_mp3(info, file_len - start, rate, channels, kbps, mode,
                               xing_samples);
                    return;
                }
            }
            i++;
        }
        if (n < (int)sizeof(buf)) {
            return;
        }
        pos += n - 3;
    }
}

static int
mod_channels(const unsigned char *b)
{
    int n;

    if (memcmp(b + 1080, "M.K.", 4) == 0 || memcmp(b + 1080, "M!K!", 4) == 0
        || memcmp(b + 1080, "FLT4", 4) == 0) {
        return 4;
    }
    if (b[1082] == 'C' && b[1083] == 'H' && b[1080] >= '1' && b[1080] <= '9'
        && b[1081] >= '0' && b[1081] <= '9') {
        n = (b[1080] - '0') * 10 + (b[1081] - '0');
        if (n >= 1 && n <= 32) {
            return n;
        }
        return 0;
    }
    if (b[1081] == 'C' && b[1082] == 'H' && b[1083] == 'N' && b[1080] >= '1'
        && b[1080] <= '9') {
        return b[1080] - '0';
    }
    return 0;
}

static void
module_line(SndInfo *info, const char *kind, int channels, int units, const char *one,
            const char *many)
{
    char piece[40];

    add_piece(info->format, (int)sizeof(info->format), kind);
    info->channels = channels;
    info->units = units;
    if (channels == 1) {
        add_piece(info->format, (int)sizeof(info->format), "1 channel");
    } else if (channels >= 0 && channels <= 128) {
        snprintf(piece, sizeof(piece), "%d channels", channels);
        add_piece(info->format, (int)sizeof(info->format), piece);
    }
    if (units < 0 || units > 256) {
        info->units = 0;
        return;
    }
    if (units == 1) {
        snprintf(piece, sizeof(piece), "1 %s", one);
    } else {
        snprintf(piece, sizeof(piece), "%d %s", units, many);
    }
    add_piece(info->format, (int)sizeof(info->format), piece);
}

static void
read_mod(FILE *fp, SndInfo *info)
{
    unsigned char b[1084];
    int channels, ins, samples, off;
    unsigned lenw;

    if (!read_at(fp, 0, b, sizeof(b))) {
        return;
    }
    channels = mod_channels(b);
    if (channels < 1) {
        return;
    }
    samples = 0;
    for (ins = 1; ins <= 31; ins++) {
        off = ins * 30 + 12;
        lenw = u16be(b + off);
        if (lenw > 0) {
            samples++;
        }
    }
    info->known = 1;
    module_line(info, "ProTracker", channels, samples, "sample", "samples");
    copy_title(info->extra, (int)sizeof(info->extra), b, 20);
}

static void
read_s3m(FILE *fp, SndInfo *info)
{
    unsigned char b[96];
    int i, channels, instruments;

    if (!read_at(fp, 0, b, sizeof(b))) {
        return;
    }
    if (memcmp(b + 44, "SCRM", 4) != 0) {
        return;
    }
    channels = 0;
    for (i = 0; i < 32; i++) {
        if (b[64 + i] < 16) {
            channels++;
        }
    }
    instruments = (int)u16le(b + 34);
    if (instruments > 256) {
        instruments = -1;
    }
    info->known = 1;
    module_line(info, "Scream Tracker", channels, instruments, "instrument",
                "instruments");
    copy_title(info->extra, (int)sizeof(info->extra), b, 28);
}

static void
read_xm(FILE *fp, SndInfo *info)
{
    unsigned char b[80];
    int channels, instruments;

    if (!read_at(fp, 0, b, sizeof(b))) {
        return;
    }
    if (memcmp(b, "Extended Module:", 16) != 0 || b[37] != 0x1A) {
        return;
    }
    channels = (int)u16le(b + 68);
    instruments = (int)u16le(b + 72);
    if (channels > 128) {
        channels = -1;
    }
    if (instruments > 256) {
        instruments = -1;
    }
    info->known = 1;
    module_line(info, "FastTracker", channels, instruments, "instrument",
                "instruments");
    copy_title(info->extra, (int)sizeof(info->extra), b + 17, 20);
}

/* Same event walk as measure_us in midi.c. Notes are not rendered.
 * At most 64 tracks, matching the player. A ticks-per-quarter file
 * in that range gets a length. SMPTE time, a zero division, and a
 * wider track count keep the format line and leave the length empty. */
#define MIDI_INFO_MAX  64
#define MIDI_INFO_LOOK 64

typedef struct MidiInfoTr {
    long end;
    long pos;
    unsigned long tick;
    unsigned long tempo_us;
    int running;
    int done;
    int queued;
    int meta;
    int have;
    int boff;
    unsigned char buf[MIDI_INFO_LOOK];
} MidiInfoTr;

static int
midi_get(FILE *fp, MidiInfoTr *t, unsigned char *b)
{
    int n;
    long left;

    if (t->boff >= t->have) {
        t->boff = 0;
        t->have = 0;
        if (t->pos >= t->end) {
            return 0;
        }
        left = t->end - t->pos;
        n = MIDI_INFO_LOOK;
        if (left < n) {
            n = (int)left;
        }
        if (n <= 0 || fseek(fp, t->pos, SEEK_SET) != 0) {
            return 0;
        }
        t->have = (int)fread(t->buf, 1, (size_t)n, fp);
        t->pos += t->have;
        if (t->have <= 0) {
            return 0;
        }
    }
    *b = t->buf[t->boff++];
    return 1;
}

static int
midi_vlq(FILE *fp, MidiInfoTr *t, unsigned long *out)
{
    unsigned long v;
    unsigned char b;
    int i;

    v = 0;
    for (i = 0; i < 4; i++) {
        if (!midi_get(fp, t, &b)) {
            return 0;
        }
        v = (v << 7) | (unsigned long)(b & 0x7F);
        if ((b & 0x80) == 0) {
            *out = v;
            return 1;
        }
    }
    return 0;
}

static int
midi_skip(FILE *fp, MidiInfoTr *t, unsigned long n)
{
    unsigned char b;

    while (n > 0) {
        if (!midi_get(fp, t, &b)) {
            return 0;
        }
        n--;
    }
    return 1;
}

static int
midi_data_len(int status)
{
    switch (status & 0xF0) {
    case 0xC0:
    case 0xD0:
        return 1;
    case 0x80:
    case 0x90:
    case 0xA0:
    case 0xB0:
    case 0xE0:
        return 2;
    default:
        return -1;
    }
}

static void
midi_mark_done(MidiInfoTr *t)
{
    t->done = 1;
    t->queued = 0;
}

/* Channel and system events that the player does not queue are
 * skipped here, then the next event is read. That keeps the tick
 * of a following note. */
static int
midi_pull(FILE *fp, MidiInfoTr *t)
{
    unsigned char b;
    unsigned long delta, len, tempo;
    int status, n, meta;

    if (t->done) {
        t->queued = 0;
        return 0;
    }
    for (;;) {
        if (!midi_vlq(fp, t, &delta)) {
            midi_mark_done(t);
            return 0;
        }
        t->tick += delta;
        if (!midi_get(fp, t, &b)) {
            midi_mark_done(t);
            return 0;
        }
        if (b < 0x80) {
            if (t->running == 0) {
                midi_mark_done(t);
                return 0;
            }
            status = t->running;
            n = midi_data_len(status);
            if (n == 2 && !midi_get(fp, t, &b)) {
                midi_mark_done(t);
                return 0;
            }
            t->meta = 0;
            t->queued = 1;
            return 1;
        }
        if (b == 0xFF) {
            if (!midi_get(fp, t, &b) || !midi_vlq(fp, t, &len)) {
                midi_mark_done(t);
                return 0;
            }
            meta = (int)b;
            t->running = 0;
            t->meta = meta;
            if (meta == 0x51 && len == 3) {
                tempo = 0;
                for (n = 0; n < 3; n++) {
                    if (!midi_get(fp, t, &b)) {
                        midi_mark_done(t);
                        return 0;
                    }
                    tempo = (tempo << 8) | b;
                }
                t->tempo_us = tempo;
            } else if (!midi_skip(fp, t, len)) {
                midi_mark_done(t);
                return 0;
            }
            t->queued = 1;
            return 1;
        }
        if (b == 0xF0 || b == 0xF7) {
            t->running = 0;
            if (!midi_vlq(fp, t, &len) || !midi_skip(fp, t, len)) {
                midi_mark_done(t);
                return 0;
            }
            continue;
        }
        if (b == 0xF2) {
            t->running = 0;
            if (!midi_get(fp, t, &b) || !midi_get(fp, t, &b)) {
                midi_mark_done(t);
                return 0;
            }
            continue;
        }
        if (b == 0xF3) {
            t->running = 0;
            if (!midi_get(fp, t, &b)) {
                midi_mark_done(t);
                return 0;
            }
            continue;
        }
        if (b >= 0xF0) {
            t->running = 0;
            continue;
        }
        status = (int)b;
        n = midi_data_len(status);
        if (n < 0) {
            midi_mark_done(t);
            return 0;
        }
        t->running = status;
        t->meta = 0;
        if (!midi_get(fp, t, &b)) {
            midi_mark_done(t);
            return 0;
        }
        if (n == 2 && !midi_get(fp, t, &b)) {
            midi_mark_done(t);
            return 0;
        }
        t->queued = 1;
        return 1;
    }
}

static int
midi_next(MidiInfoTr *tr, int ntrks)
{
    int i, best;

    best = -1;
    for (i = 0; i < ntrks; i++) {
        if (!tr[i].queued || tr[i].done) {
            continue;
        }
        if (best < 0 || tr[i].tick < tr[best].tick) {
            best = i;
        }
    }
    return best;
}

static unsigned long long
midi_us_of(unsigned long tick, unsigned long anchor_tick, unsigned long long anchor_us,
           unsigned long tempo, unsigned div)
{
    unsigned long dt;

    if (tick <= anchor_tick) {
        return anchor_us;
    }
    dt = tick - anchor_tick;
    return anchor_us
           + (unsigned long long)dt * (unsigned long long)tempo
                 / (unsigned long long)div;
}

static void
midi_describe(SndInfo *info, unsigned format, unsigned ntrks, unsigned div)
{
    char piece[40];
    int fps;

    snprintf(piece, sizeof(piece), "Format %u", format);
    add_piece(info->format, (int)sizeof(info->format), piece);
    if (ntrks == 1) {
        add_piece(info->format, (int)sizeof(info->format), "1 track");
    } else {
        snprintf(piece, sizeof(piece), "%u tracks", ntrks);
        add_piece(info->format, (int)sizeof(info->format), piece);
    }
    info->rate = 0;
    if (div & 0x8000u) {
        fps = -((int)(signed char)(unsigned char)(div >> 8));
        if (fps > 0) {
            snprintf(piece, sizeof(piece), "%d fps", fps);
            add_piece(info->format, (int)sizeof(info->format), piece);
        }
    } else if (div != 0) {
        info->rate = (int)div;
        snprintf(piece, sizeof(piece), "%u ppqn", div);
        add_piece(info->format, (int)sizeof(info->format), piece);
    }
    info->units = (int)ntrks;
    info->known = 1;
}

static int
midi_timed(unsigned div, unsigned ntrks)
{
    return (div & 0x8000u) == 0 && div != 0 && ntrks >= 1 && ntrks <= MIDI_INFO_MAX;
}

static void
midi_finish(SndInfo *info, unsigned long long us)
{
    unsigned long long ms;

    ms = us / 1000ull;
    if (ms > 0xffffffffull) {
        ms = 0xffffffffull;
    }
    info->duration_ms = (unsigned long)ms;
    info->has_length = 1;
    length_text(info->duration_ms, info->extra, (int)sizeof(info->extra));
}

static void
midi_walk(FILE *fp, SndInfo *info, unsigned ntrks, unsigned div)
{
    MidiInfoTr tr[MIDI_INFO_MAX];
    unsigned char id[8];
    unsigned long len, tempo;
    unsigned long anchor_tick;
    unsigned long long anchor_us, last;
    long pos;
    int i, at;

    memset(tr, 0, sizeof(tr));
    for (i = 0; i < (int)ntrks; i++) {
        if (!read_at(fp, ftell(fp), id, 8) || memcmp(id, "MTrk", 4) != 0) {
            return;
        }
        len = ((unsigned long)id[4] << 24) | ((unsigned long)id[5] << 16)
              | ((unsigned long)id[6] << 8) | (unsigned long)id[7];
        pos = ftell(fp);
        if (len > (unsigned long)LONG_MAX || pos < 0 || pos > LONG_MAX - (long)len) {
            return;
        }
        tr[i].pos = pos;
        tr[i].end = pos + (long)len;
        if (fseek(fp, tr[i].end, SEEK_SET) != 0) {
            return;
        }
    }
    for (i = 0; i < (int)ntrks; i++) {
        midi_pull(fp, &tr[i]);
    }
    tempo = 500000ul;
    anchor_tick = 0;
    anchor_us = 0;
    last = 0;
    for (;;) {
        at = midi_next(tr, (int)ntrks);
        if (at < 0) {
            break;
        }
        last = midi_us_of(tr[at].tick, anchor_tick, anchor_us, tempo, div);
        if (tr[at].meta == 0x51) {
            anchor_us = last;
            anchor_tick = tr[at].tick;
            tempo = tr[at].tempo_us != 0 ? tr[at].tempo_us : 500000ul;
        }
        if (tr[at].meta == 0x2F) {
            midi_mark_done(&tr[at]);
        } else {
            tr[at].queued = 0;
            midi_pull(fp, &tr[at]);
        }
    }
    midi_finish(info, last);
}

static void
read_midi(FILE *fp, SndInfo *info)
{
    unsigned char hdr[14];
    unsigned long hlen;
    unsigned format, ntrks, div;

    if (fread(hdr, 1, 14, fp) != 14 || memcmp(hdr, "MThd", 4) != 0) {
        return;
    }
    hlen = ((unsigned long)hdr[4] << 24) | ((unsigned long)hdr[5] << 16)
           | ((unsigned long)hdr[6] << 8) | (unsigned long)hdr[7];
    if (hlen < 6) {
        return;
    }
    format = u16be(hdr + 8);
    ntrks = u16be(hdr + 10);
    div = u16be(hdr + 12);
    midi_describe(info, format, ntrks, div);
    if (hlen > 6 && !skip_n(fp, hlen - 6)) {
        return;
    }
    if (!midi_timed(div, ntrks)) {
        return;
    }
    midi_walk(fp, info, ntrks, div);
}

int
snd_fmt_from_name(const char *name)
{
    const char *dot;

    if (name == NULL) {
        return SND_INFO_NONE;
    }
    dot = strrchr(name, '.');
    if (dot == NULL) {
        return SND_INFO_NONE;
    }
    if (ext_is(dot, ".wav")) {
        return SND_INFO_WAV;
    }
    if (ext_is(dot, ".mp3")) {
        return SND_INFO_MP3;
    }
    if (ext_is(dot, ".mid") || ext_is(dot, ".midi")) {
        return SND_INFO_MIDI;
    }
    if (ext_is(dot, ".mod")) {
        return SND_INFO_MOD;
    }
    if (ext_is(dot, ".s3m")) {
        return SND_INFO_S3M;
    }
    if (ext_is(dot, ".xm")) {
        return SND_INFO_XM;
    }
    return SND_INFO_NONE;
}

void
snd_info_reset(SndInfo *info, int fmt)
{
    if (info == NULL) {
        return;
    }
    memset(info, 0, sizeof(*info));
    info->fmt = fmt;
    info->title_row =
        (fmt == SND_INFO_MOD || fmt == SND_INFO_S3M || fmt == SND_INFO_XM) ? 1 : 0;
}

void
snd_read_info(FILE *fp, int fmt, SndInfo *info)
{
    if (info == NULL) {
        return;
    }
    snd_info_reset(info, fmt);
    if (fp == NULL) {
        return;
    }
    if (fmt == SND_INFO_WAV) {
        read_wav(fp, info);
    } else if (fmt == SND_INFO_MP3) {
        read_mp3(fp, info);
    } else if (fmt == SND_INFO_MOD) {
        read_mod(fp, info);
    } else if (fmt == SND_INFO_S3M) {
        read_s3m(fp, info);
    } else if (fmt == SND_INFO_XM) {
        read_xm(fp, info);
    } else if (fmt == SND_INFO_MIDI) {
        read_midi(fp, info);
    }
}
