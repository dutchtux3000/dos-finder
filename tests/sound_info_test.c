#include "platform/plat.h"
#include "fs/fs.h"
#include "apps/sound/sndinfo.h"
#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#ifndef SOUND_AUDIO_DIR
#define SOUND_AUDIO_DIR "tests/audio"
#endif

static char test_root[] = "/tmp/finder-sndinfo-XXXXXX";
static char last_log[1024];
static int host_queries, extracts, zip_error;
static unsigned long clock_now;

unsigned long
plat_msec(void)
{
    return ++clock_now;
}
int
plat_pathcasecmp(const char *a, const char *b)
{
    return strcasecmp(a, b);
}
const char *
fs_err_text(int e)
{
    return e ? strerror(e) : "ok";
}
int
fs_zip_is_inside(const char *path)
{
    return strstr(path, ".ZIP/") != NULL;
}

int
plat_host_path(const char *path, char *out, int n)
{
    const char *base;

    host_queries++;
    base = strrchr(path, '/');
    snprintf(out, (size_t)n, "%s/%s", test_root, base ? base + 1 : path);
    return 0;
}

void
plat_log(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, args);
    va_end(args);
}

void
plat_log_step(unsigned long started, const char *fmt, ...)
{
    va_list args;

    assert(started > 0 && plat_msec() >= started);
    va_start(args, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, args);
    va_end(args);
}

int
fs_zip_extract_temp(const char *path, char *out, int n)
{
    (void)path;
    extracts++;
    if (zip_error) {
        return zip_error;
    }
    snprintf(out, (size_t)n, "C:/TEMP.WAV");
    return 0;
}

static void
put16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static void
put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static void
write_bytes(const char *logical, const unsigned char *bytes, size_t n)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    assert(plat_host_path(logical, host, (int)sizeof(host)) == 0);
    fp = fopen(host, "wb");
    assert(fp != NULL);
    assert(fwrite(bytes, 1, n, fp) == n);
    assert(fclose(fp) == 0);
}

static void
read_host(const char *logical, int fmt, SndInfo *info)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    assert(plat_host_path(logical, host, (int)sizeof(host)) == 0);
    fp = fopen(host, "rb");
    assert(fp != NULL);
    snd_read_info(fp, fmt, info);
    assert(fclose(fp) == 0);
}

static void
write_wav(const char *logical, unsigned format, unsigned channels, unsigned long rate,
          unsigned bits, unsigned long data_bytes, int junk)
{
    unsigned char b[64];
    unsigned long riff, byte_rate;
    int n;

    memset(b, 0, sizeof(b));
    memcpy(b, "RIFF", 4);
    memcpy(b + 8, "WAVE", 4);
    n = 12;
    if (junk) {
        memcpy(b + n, "JUNK", 4);
        put32(b + n + 4, 1);
        b[n + 8] = 0x7F;
        b[n + 9] = 0;
        n += 10;
    }
    memcpy(b + n, "fmt ", 4);
    put32(b + n + 4, 16);
    put16(b + n + 8, format);
    put16(b + n + 10, channels);
    put32(b + n + 12, rate);
    byte_rate = rate * channels * (bits / 8);
    put32(b + n + 16, byte_rate);
    put16(b + n + 20, channels * (bits / 8));
    put16(b + n + 22, bits);
    n += 24;
    memcpy(b + n, "data", 4);
    put32(b + n + 4, data_bytes);
    n += 8;
    riff = (unsigned long)n - 8;
    put32(b + 4, riff);
    write_bytes(logical, b, (size_t)n);
}

static int
mp3_frame(unsigned char *dst, int br_i, int sr_i, int pad, int mode)
{
    static const int kbps[15] = {0,   32,  40,  48,  56,  64,  80, 96,
                                 112, 128, 160, 192, 224, 256, 320};
    static const int rates[3] = {44100, 48000, 32000};
    int frame;

    dst[0] = 0xFF;
    dst[1] = 0xFB;
    dst[2] = (unsigned char)((br_i << 4) | (sr_i << 2) | (pad << 1));
    dst[3] = (unsigned char)(mode << 6);
    frame = (144 * kbps[br_i] * 1000) / rates[sr_i] + pad;
    return frame;
}

static void
write_mp3(const char *logical, int br_i, int sr_i, int mode, int file_len, int id3,
          const char *album)
{
    static const unsigned char head[] = "ID3\x03\0\0\0\0\0\x14"
                                        "TIT2\0\0\0\x0a\0\0\0"
                                        "Tag Title";
    unsigned char *b;
    unsigned char *tag;
    int frame, at, i;

    b = (unsigned char *)calloc(1, (size_t)file_len);
    assert(b != NULL);
    at = 0;
    if (id3) {
        at = (int)sizeof(head) - 1;
        memcpy(b, head, (size_t)at);
        tag = b + file_len - 128;
        memcpy(tag, "TAGOld title", 12);
        memcpy(tag + 33, "Tag Artist", 10);
        if (album != NULL) {
            memcpy(tag + 63, album, strlen(album));
        }
    }
    frame = mp3_frame(b + at, br_i, sr_i, 0, mode);
    assert(at + frame * 2 <= file_len);
    for (i = 4; i < frame; i++) {
        b[at + i] = 0;
    }
    memcpy(b + at + frame, b + at, 4);
    write_bytes(logical, b, (size_t)file_len);
    free(b);
}

static void
write_mod(const char *logical, const char *sig, const char *title,
          unsigned sample_words)
{
    unsigned char b[1084];

    memset(b, 0, sizeof(b));
    if (title != NULL) {
        memcpy(b, title, strlen(title) < 20 ? strlen(title) : 20);
    }
    b[42] = (unsigned char)(sample_words >> 8);
    b[43] = (unsigned char)sample_words;
    memcpy(b + 1080, sig, 4);
    write_bytes(logical, b, sizeof(b));
}

static void
write_s3m(const char *logical, const char *title, int channels, int instruments)
{
    unsigned char b[96];
    int i;

    memset(b, 0xFF, sizeof(b));
    memset(b, 0, 64);
    if (title != NULL) {
        memcpy(b, title, strlen(title) < 28 ? strlen(title) : 28);
    }
    b[28] = 0x1A;
    b[29] = 16;
    put16(b + 32, 1);
    put16(b + 34, (unsigned)instruments);
    put16(b + 36, 1);
    memcpy(b + 44, "SCRM", 4);
    for (i = 0; i < 32; i++) {
        b[64 + i] = (unsigned char)((i < channels) ? i : 255);
    }
    write_bytes(logical, b, sizeof(b));
}

static void
write_xm(const char *logical, const char *title, int channels, int instruments)
{
    unsigned char b[80];

    memset(b, 0, sizeof(b));
    memcpy(b, "Extended Module: ", 17);
    if (title != NULL) {
        memcpy(b + 17, title, strlen(title) < 20 ? strlen(title) : 20);
    }
    b[37] = 0x1A;
    put16(b + 58, 0x0104);
    put16(b + 68, (unsigned)channels);
    put16(b + 72, (unsigned)instruments);
    write_bytes(logical, b, sizeof(b));
}

static void
write_midi(const char *logical, unsigned format, unsigned ntrks, unsigned div,
           unsigned extra, const unsigned char *t0, int n0, const unsigned char *t1,
           int n1)
{
    unsigned char b[256];
    int n, hdr;

    memset(b, 0, sizeof(b));
    memcpy(b, "MThd", 4);
    hdr = 6 + (int)extra;
    b[6] = (unsigned char)(hdr >> 8);
    b[7] = (unsigned char)hdr;
    b[8] = (unsigned char)(format >> 8);
    b[9] = (unsigned char)format;
    b[10] = (unsigned char)(ntrks >> 8);
    b[11] = (unsigned char)ntrks;
    b[12] = (unsigned char)(div >> 8);
    b[13] = (unsigned char)div;
    n = 14 + (int)extra;
    if (t0 != NULL) {
        assert(n + 8 + n0 <= (int)sizeof(b));
        memcpy(b + n, "MTrk", 4);
        b[n + 6] = (unsigned char)((unsigned)n0 >> 8);
        b[n + 7] = (unsigned char)n0;
        if (n0 > 0) {
            memcpy(b + n + 8, t0, (size_t)n0);
        }
        n += 8 + n0;
    }
    if (t1 != NULL) {
        assert(n + 8 + n1 <= (int)sizeof(b));
        memcpy(b + n, "MTrk", 4);
        b[n + 6] = (unsigned char)((unsigned)n1 >> 8);
        b[n + 7] = (unsigned char)n1;
        if (n1 > 0) {
            memcpy(b + n + 8, t1, (size_t)n1);
        }
        n += 8 + n1;
    }
    write_bytes(logical, b, (size_t)n);
}

static void
read_fixture(const char *name, int fmt, SndInfo *info)
{
    char path[512];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/%s", SOUND_AUDIO_DIR, name);
    fp = fopen(path, "rb");
    assert(fp != NULL);
    snd_read_info(fp, fmt, info);
    assert(fclose(fp) == 0);
}

int
main(void)
{
    SndInfo info;
    char host[PLAT_PATH_N];

    assert(snd_fmt_from_name(NULL) == SND_INFO_NONE);
    assert(snd_fmt_from_name("C:/SONG.MIDI") == SND_INFO_MIDI);
    assert(snd_fmt_from_name("C:/SONG.mid") == SND_INFO_MIDI);
    assert(snd_fmt_from_name("C:/SONG.MID/readme.txt") == SND_INFO_NONE);
    assert(snd_fmt_from_name("C:/DIR.MOD/readme.txt") == SND_INFO_NONE);
    assert(snd_fmt_from_name("tune.WAV") == SND_INFO_WAV);
    assert(snd_fmt_from_name("C:/A.ZIP/Tune.Xm") == SND_INFO_XM);
    assert(snd_fmt_from_name("C:/DIR.MOD/SONG.S3M") == SND_INFO_S3M);
    assert(snd_fmt_from_name("C:/TUNE.MP3") == SND_INFO_MP3);
    assert(snd_fmt_from_name("C:/TUNE.MOD") == SND_INFO_MOD);

    assert(mkdtemp(test_root) != NULL);

    write_wav("C:/Long sound filename.WAV", 1, 2, 22050, 16, 88200, 1);
    read_host("C:/Long sound filename.WAV", SND_INFO_WAV, &info);
    assert(info.known && !info.title_row && info.has_length);
    assert(info.rate == 22050 && info.channels == 2 && info.bits == 16);
    assert(info.duration_ms == 1000);
    assert(strcmp(info.format, "PCM, 22050 Hz, stereo, 16-bit") == 0);
    assert(strcmp(info.extra, "00:01") == 0);
    host_queries = 0;
    sound_get_info("C:/Long sound filename.WAV", &info);
    assert(info.known && info.duration_ms == 1000);
    assert(strstr(last_log, "Long sound filename.WAV") != NULL);
    assert(strstr(last_log, "result=ok") && strstr(last_log, "rate=22050"));
    assert(strstr(last_log, "length_ms=1000") && strstr(last_log, "error=0"));

    write_wav("C:/BEEP.WAV", 1, 1, 8000, 8, 8000, 0);
    read_host("C:/BEEP.WAV", SND_INFO_WAV, &info);
    assert(strcmp(info.format, "PCM, 8000 Hz, mono, 8-bit") == 0);
    assert(strcmp(info.extra, "00:01") == 0);

    write_wav("C:/EMPTY.WAV", 1, 1, 8000, 8, 0, 0);
    read_host("C:/EMPTY.WAV", SND_INFO_WAV, &info);
    assert(info.has_length && info.duration_ms == 0);
    assert(strcmp(info.extra, "00:00") == 0);

    write_wav("C:/IMA.WAV", 17, 1, 22050, 4, 100, 0);
    read_host("C:/IMA.WAV", SND_INFO_WAV, &info);
    assert(info.known && !info.has_length && info.extra[0] == '\0');
    assert(strcmp(info.format, "IMA ADPCM, 22050 Hz, mono, 4-bit") == 0);

    write_wav("C:/FAST.WAV", 1, 1, 96000, 16, 192000, 0);
    read_host("C:/FAST.WAV", SND_INFO_WAV, &info);
    assert(strcmp(info.format, "PCM, 96000 Hz, mono, 16-bit") == 0);
    assert(info.duration_ms == 1000);

    write_bytes("C:/NOTE.WAV", (const unsigned char *)"hello", 5);
    read_host("C:/NOTE.WAV", SND_INFO_WAV, &info);
    assert(!info.known && info.format[0] == '\0' && !info.title_row);
    sound_get_info("C:/NOTE.WAV", &info);
    assert(!info.known);
    assert(strstr(last_log, "result=unknown") != NULL);

    write_mp3("C:/TUNE.MP3", 9, 0, 1, 16000, 0, NULL);
    read_host("C:/TUNE.MP3", SND_INFO_MP3, &info);
    assert(info.known && info.rate == 44100 && info.channels == 2);
    assert(info.bitrate_kbps == 128 && info.duration_ms == 1000);
    assert(strcmp(info.format, "Layer III, 44100 Hz, joint stereo, 128 kbps") == 0);
    assert(strcmp(info.extra, "00:01") == 0);
    assert(!info.mp3_tags.title[0] && !info.mp3_tags.artist[0]
           && !info.mp3_tags.album[0]);

    write_mp3("C:/TAG.MP3", 9, 1, 0, 8000, 1, "Tag Album");
    sound_get_info("C:/TAG.MP3", &info);
    assert(info.rate == 48000 && info.channels == 2 && info.bitrate_kbps == 128);
    assert(info.duration_ms == (unsigned long)((8000 - 30 - 128) * 8 / 128));
    assert(strcmp(info.format, "Layer III, 48000 Hz, stereo, 128 kbps") == 0);
    assert(strcmp(info.mp3_tags.title, "Tag Title") == 0);
    assert(strcmp(info.mp3_tags.artist, "Tag Artist") == 0);
    assert(strcmp(info.mp3_tags.album, "Tag Album") == 0);
    assert(strstr(last_log, "tags=3") && !strstr(last_log, "Tag Title")
           && !strstr(last_log, "Tag Artist") && !strstr(last_log, "Tag Album"));

    write_bytes("C:/NOISE.MP3", (const unsigned char *)"not an mp3", 10);
    read_host("C:/NOISE.MP3", SND_INFO_MP3, &info);
    assert(!info.known);
    assert(!info.mp3_tags.title[0] && !info.mp3_tags.artist[0]
           && !info.mp3_tags.album[0]);

    write_mod("C:/SONG.MOD", "M.K.", "Test Song", 1);
    read_host("C:/SONG.MOD", SND_INFO_MOD, &info);
    assert(info.known && info.title_row && !info.has_length);
    assert(info.channels == 4 && info.units == 1);
    assert(strcmp(info.format, "ProTracker, 4 channels, 1 sample") == 0);
    assert(strcmp(info.extra, "Test Song") == 0);

    write_mod("C:/WIDE.MOD", "8CHN", "  Hi \x01There  ", 0);
    read_host("C:/WIDE.MOD", SND_INFO_MOD, &info);
    assert(info.channels == 8 && info.units == 0);
    assert(strcmp(info.format, "ProTracker, 8 channels, 0 samples") == 0);
    assert(strcmp(info.extra, "Hi There") == 0);

    write_mod("C:/TEN.MOD", "10CH", NULL, 0);
    read_host("C:/TEN.MOD", SND_INFO_MOD, &info);
    assert(info.channels == 10);
    assert(strcmp(info.format, "ProTracker, 10 channels, 0 samples") == 0);
    assert(info.extra[0] == '\0');

    write_mod("C:/OLD.MOD", "XXXX", "Nope", 1);
    read_host("C:/OLD.MOD", SND_INFO_MOD, &info);
    assert(!info.known && info.title_row && info.format[0] == '\0');

    write_s3m("C:/SONG.S3M", "Crystal", 4, 2);
    read_host("C:/SONG.S3M", SND_INFO_S3M, &info);
    assert(info.known && info.title_row);
    assert(info.channels == 4 && info.units == 2);
    assert(strcmp(info.format, "Scream Tracker, 4 channels, 2 instruments") == 0);
    assert(strcmp(info.extra, "Crystal") == 0);

    write_s3m("C:/BAD.S3M", "Nope", 4, 2);
    {
        char path[PLAT_PATH_N];
        FILE *fp;
        assert(plat_host_path("C:/BAD.S3M", path, (int)sizeof(path)) == 0);
        fp = fopen(path, "r+b");
        assert(fp != NULL);
        assert(fseek(fp, 44, SEEK_SET) == 0);
        assert(fwrite("XXXX", 1, 4, fp) == 4);
        assert(fclose(fp) == 0);
    }
    read_host("C:/BAD.S3M", SND_INFO_S3M, &info);
    assert(!info.known && info.title_row);

    write_xm("C:/SONG.XM", "Fast", 8, 3);
    read_host("C:/SONG.XM", SND_INFO_XM, &info);
    assert(info.known && info.title_row);
    assert(info.channels == 8 && info.units == 3);
    assert(strcmp(info.format, "FastTracker, 8 channels, 3 instruments") == 0);
    assert(strcmp(info.extra, "Fast") == 0);

    read_fixture("tone.mod", SND_INFO_MOD, &info);
    assert(info.known && info.channels == 4 && info.units == 1);
    assert(strcmp(info.extra, "Tone") == 0);
    assert(strcmp(info.format, "ProTracker, 4 channels, 1 sample") == 0);
    read_fixture("tone.s3m", SND_INFO_S3M, &info);
    assert(info.channels == 1 && info.units == 1);
    assert(strcmp(info.format, "Scream Tracker, 1 channel, 1 instrument") == 0);
    assert(strcmp(info.extra, "Tone") == 0);
    read_fixture("tone.xm", SND_INFO_XM, &info);
    assert(info.channels == 1 && info.units == 1);
    assert(strcmp(info.format, "FastTracker, 1 channel, 1 instrument") == 0);
    read_fixture("tone.mp3", SND_INFO_MP3, &info);
    assert(info.rate == 44100 && info.channels == 1 && info.bitrate_kbps == 64);
    assert(info.duration_ms == 11ul * 1152ul * 1000ul / 44100ul);
    assert(strcmp(info.format, "Layer III, 44100 Hz, mono, 64 kbps") == 0);

    /* Sysex is not an event. The note at tick 384 is two seconds
     * at the default 120 BPM and 96 ppqn. Two extra header bytes
     * sit between the division and the track. */
    {
        static const unsigned char ev[] = {0x00, 0xF0, 0x03, 0x01, 0x02, 0x03,
                                           0x00, 0x90, 0x3C, 0x40, 0x83, 0x00,
                                           0x3C, 0x00, 0x00, 0xFF, 0x2F, 0x00};
        write_midi("C:/TUNE.MID", 0, 1, 96, 2, ev, (int)sizeof(ev), NULL, 0);
    }
    read_host("C:/TUNE.MID", SND_INFO_MIDI, &info);
    assert(info.known && info.fmt == SND_INFO_MIDI && !info.title_row);
    assert(info.has_length && info.duration_ms == 2000);
    assert(info.rate == 96 && info.units == 1 && info.channels == 0);
    assert(strcmp(info.format, "Format 0, 1 track, 96 ppqn") == 0);
    assert(strcmp(info.extra, "00:02") == 0);
    sound_get_info("C:/TUNE.MID", &info);
    assert(strstr(last_log, "result=ok") != NULL);
    assert(strstr(last_log, "kind=6") != NULL);
    assert(strstr(last_log, "rate=96 ") != NULL);
    assert(strstr(last_log, "units=1 ") != NULL);
    assert(strstr(last_log, "length_ms=2000") != NULL);

    /* Tempo 1_000_000 at tick 0, then an end at tick 960 of 480 ppqn. */
    {
        static const unsigned char tempo[] = {0x00, 0xFF, 0x51, 0x03, 0x0F, 0x42,
                                              0x40, 0x87, 0x40, 0xFF, 0x2F, 0x00};
        static const unsigned char note[] = {0x83, 0x60, 0x90, 0x3C, 0x40,
                                             0x00, 0xFF, 0x2F, 0x00};
        write_midi("C:/TEMPO.MID", 1, 2, 480, 0, tempo, (int)sizeof(tempo), note,
                   (int)sizeof(note));
    }
    read_host("C:/TEMPO.MID", SND_INFO_MIDI, &info);
    assert(info.duration_ms == 2000 && info.units == 2 && info.rate == 480);
    assert(strcmp(info.format, "Format 1, 2 tracks, 480 ppqn") == 0);
    assert(strcmp(info.extra, "00:02") == 0);

    {
        static const unsigned char ev[] = {0x00, 0xFF, 0x51, 0x03, 0x00, 0x00,
                                           0x00, 0x60, 0xFF, 0x2F, 0x00};
        write_midi("C:/ZERO.MID", 0, 1, 96, 0, ev, (int)sizeof(ev), NULL, 0);
    }
    read_host("C:/ZERO.MID", SND_INFO_MIDI, &info);
    assert(info.duration_ms == 500);
    assert(strcmp(info.extra, "00:00") == 0);

    {
        static const unsigned char ev[] = {0x60, 0xFF, 0x2F, 0x00};
        write_midi("C:/SEQ.MID", 2, 1, 96, 0, ev, (int)sizeof(ev), NULL, 0);
    }
    read_host("C:/SEQ.MID", SND_INFO_MIDI, &info);
    assert(info.known && info.has_length && info.duration_ms == 500);
    assert(strcmp(info.format, "Format 2, 1 track, 96 ppqn") == 0);

    write_midi("C:/EMPTY.MID", 0, 1, 96, 0, (const unsigned char *)"", 0, NULL, 0);
    read_host("C:/EMPTY.MID", SND_INFO_MIDI, &info);
    assert(info.known && info.has_length && info.duration_ms == 0);
    assert(strcmp(info.extra, "00:00") == 0);

    write_midi("C:/SMPTE.MID", 1, 1, 0xE728, 0, NULL, 0, NULL, 0);
    read_host("C:/SMPTE.MID", SND_INFO_MIDI, &info);
    assert(info.known && !info.has_length && info.rate == 0 && info.units == 1);
    assert(info.extra[0] == '\0');
    assert(strcmp(info.format, "Format 1, 1 track, 25 fps") == 0);

    write_midi("C:/NODIV.MID", 0, 1, 0, 0, NULL, 0, NULL, 0);
    read_host("C:/NODIV.MID", SND_INFO_MIDI, &info);
    assert(info.known && !info.has_length && info.rate == 0);
    assert(strcmp(info.format, "Format 0, 1 track") == 0);

    write_midi("C:/WIDE.MID", 1, 65, 96, 0, NULL, 0, NULL, 0);
    read_host("C:/WIDE.MID", SND_INFO_MIDI, &info);
    assert(info.known && !info.has_length && info.units == 65 && info.rate == 96);
    assert(strcmp(info.format, "Format 1, 65 tracks, 96 ppqn") == 0);

    write_bytes("C:/BAD.MID", (const unsigned char *)"not midi", 8);
    read_host("C:/BAD.MID", SND_INFO_MIDI, &info);
    assert(!info.known && !info.title_row && info.format[0] == '\0');
    sound_get_info("C:/BAD.MID", &info);
    assert(strstr(last_log, "result=unknown") != NULL);

    extracts = 0;
    write_wav("C:/TEMP.WAV", 1, 2, 22050, 16, 88200, 0);
    sound_get_info("C:/PICS.ZIP/SONG.WAV", &info);
    assert(info.known && info.rate == 22050 && extracts == 1);
    plat_host_path("C:/TEMP.WAV", host, (int)sizeof(host));
    assert(access(host, F_OK) != 0);
    zip_error = EACCES;
    sound_get_info("C:/PICS.ZIP/SONG.WAV", &info);
    assert(!info.known && extracts == 2);
    assert(strstr(last_log, "result=failed") != NULL);

    zip_error = 0;
    {
        static const unsigned char ev[] = {0x00, 0x90, 0x3C, 0x40, 0x83, 0x00,
                                           0x3C, 0x00, 0x00, 0xFF, 0x2F, 0x00};
        write_midi("C:/TEMP.WAV", 0, 1, 96, 0, ev, (int)sizeof(ev), NULL, 0);
    }
    sound_get_info("C:/A.ZIP/TUNE.MID", &info);
    assert(info.known && info.fmt == SND_INFO_MIDI && info.duration_ms == 2000);
    assert(extracts == 3);
    plat_host_path("C:/TEMP.WAV", host, (int)sizeof(host));
    assert(access(host, F_OK) != 0);

    write_mp3("C:/TEMP.WAV", 9, 0, 0, 8000, 1, NULL);
    sound_get_info("C:/A.ZIP/TAG.MP3", &info);
    assert(info.known && info.fmt == SND_INFO_MP3 && extracts == 4);
    assert(strcmp(info.mp3_tags.title, "Tag Title") == 0);
    assert(strcmp(info.mp3_tags.artist, "Tag Artist") == 0);
    assert(!info.mp3_tags.album[0]);
    assert(access(host, F_OK) != 0);

    sound_get_info("C:/MISSING.WAV", &info);
    assert(!info.known);
    assert(strstr(last_log, "result=failed") && strstr(last_log, "error=2"));

    plat_host_path("C:/Long sound filename.WAV", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/BEEP.WAV", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/EMPTY.WAV", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/IMA.WAV", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/FAST.WAV", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/NOTE.WAV", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/TUNE.MP3", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/TAG.MP3", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/NOISE.MP3", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/SONG.MOD", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/WIDE.MOD", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/TEN.MOD", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/OLD.MOD", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/SONG.S3M", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/BAD.S3M", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/SONG.XM", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/TUNE.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/TEMPO.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/ZERO.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/SEQ.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/EMPTY.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/SMPTE.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/NODIV.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/WIDE.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    plat_host_path("C:/BAD.MID", host, (int)sizeof(host));
    assert(unlink(host) == 0);
    assert(rmdir(test_root) == 0);
    puts("sound_info_test ok");
    return 0;
}
