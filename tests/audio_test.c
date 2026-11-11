#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sound/wav.h"
#include "sound/mp3dec.h"
#include "sound/midi.h"
#include "sound/volume.h"
#include "platform/plat_mixer_sb16.h"

#ifndef TONE_MP3
#define TONE_MP3 "tests/audio/tone.mp3"
#endif

static int g_fail;

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "fail: %s\n", msg);
        g_fail = 1;
    }
}

static void
w16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

static void
w32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

/* PCM WAVE. junk inserts a 4-byte chunk between fmt and data. */
static FILE *
make_wav(unsigned format, unsigned long rate, int ch, int bits,
         int junk, const void *samples, unsigned long nbytes)
{
    unsigned char buf[96];
    unsigned align;
    unsigned long riff;
    FILE *fp;
    int n;

    align = (unsigned)(ch * (bits / 8));
    n = 0;
    memcpy(buf + n, "RIFF", 4);
    n += 4;
    riff = 4 + 8 + 16 + 8 + nbytes;
    if (junk) {
        riff += 8 + 4;
    }
    w32(buf + n, riff);
    n += 4;
    memcpy(buf + n, "WAVE", 4);
    n += 4;
    memcpy(buf + n, "fmt ", 4);
    n += 4;
    w32(buf + n, 16);
    n += 4;
    w16(buf + n, format);
    n += 2;
    w16(buf + n, (unsigned)ch);
    n += 2;
    w32(buf + n, rate);
    n += 4;
    w32(buf + n, rate * align);
    n += 4;
    w16(buf + n, align);
    n += 2;
    w16(buf + n, (unsigned)bits);
    n += 2;
    if (junk) {
        memcpy(buf + n, "JUNK", 4);
        n += 4;
        w32(buf + n, 4);
        n += 4;
        buf[n++] = 1;
        buf[n++] = 2;
        buf[n++] = 3;
        buf[n++] = 4;
    }
    memcpy(buf + n, "data", 4);
    n += 4;
    w32(buf + n, nbytes);
    n += 4;
    fp = tmpfile();
    if (fp == NULL) {
        return NULL;
    }
    if (fwrite(buf, 1, (size_t)n, fp) != (size_t)n) {
        fclose(fp);
        return NULL;
    }
    if (nbytes > 0 && fwrite(samples, 1, (size_t)nbytes, fp) != (size_t)nbytes) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    return fp;
}

static void
test_wav(void)
{
    unsigned char sample[2];
    unsigned char got[2];
    FILE *fp;
    WavFile w;
    int n;

    sample[0] = 0x34;
    sample[1] = 0x12;
    fp = make_wav(1, 45454, 1, 16, 1, sample, 2);
    expect(fp != NULL, "wav fixture");
    expect(fp != NULL && wav_open(fp, &w) == 0, "pcm 45454 opens");
    expect(wav_fail_text()[0] == '\0', "pcm why cleared");
    expect(w.rate == 45454 && w.channels == 1 && w.bits == 16, "wav fields");
    n = wav_read(&w, got, 2);
    expect(n == 2 && got[0] == 0x34 && got[1] == 0x12, "wav sample");
    expect(wav_read(&w, got, 2) == 0, "wav eof");
    wav_rewind(&w);
    expect(wav_read(&w, got, 2) == 2, "wav rewind");
    if (fp != NULL) {
        fclose(fp);
    }

    fp = make_wav(1, 45455, 1, 16, 0, sample, 2);
    expect(fp != NULL && wav_open(fp, &w) != 0, "45455 rejected");
    expect(strcmp(wav_fail_text(),
                  "The sample rate is outside 8000 to 45454 Hz.") == 0,
           "45455 why");
    if (fp != NULL) {
        fclose(fp);
    }
    fp = make_wav(1, 7000, 1, 8, 0, sample, 1);
    expect(fp != NULL && wav_open(fp, &w) != 0, "7000 rejected");
    expect(strcmp(wav_fail_text(),
                  "The sample rate is outside 8000 to 45454 Hz.") == 0,
           "7000 why");
    if (fp != NULL) {
        fclose(fp);
    }
    fp = make_wav(2, 22050, 1, 16, 0, sample, 2);
    expect(fp != NULL && wav_open(fp, &w) != 0, "fmt 2 rejected");
    expect(strcmp(wav_fail_text(), "It is not uncompressed PCM.") == 0,
           "fmt 2 why");
    if (fp != NULL) {
        fclose(fp);
    }
    fp = make_wav(17, 22050, 1, 4, 0, sample, 2);
    /* bits 4 makes align = ch * 0, so also fail the align check if
     * format were accepted. format 17 must fail on its own. */
    expect(fp != NULL && wav_open(fp, &w) != 0, "fmt 17 rejected");
    expect(strcmp(wav_fail_text(), "It is not uncompressed PCM.") == 0,
           "fmt 17 why");
    if (fp != NULL) {
        fclose(fp);
    }

    {
        unsigned char *big;

        big = (unsigned char *)calloc(16000, 1);
        expect(big != NULL, "wav second buffer");
        fp = big != NULL ? make_wav(1, 8000, 1, 16, 0, big, 16000) : NULL;
        expect(fp != NULL && wav_open(fp, &w) == 0, "wav one second opens");
        expect(wav_ms(&w) == 0, "wav starts at zero");
        expect(wav_ms_total(&w) == 1000, "wav one second");
        wav_seek_ms(&w, 500);
        expect(wav_ms(&w) == 500 && w.pos == 8000, "wav seek half");
        wav_seek_ms(&w, 5000);
        expect(wav_ms(&w) == 1000, "wav seek clamps");
        if (fp != NULL) {
            fclose(fp);
        }
        free(big);
    }
}

static void
test_mp3(void)
{
    FILE *fp;
    Mp3File *m;
    short pcm[1152 * 8];
    unsigned long total;
    int n, i, any, rc;

    fp = fopen(TONE_MP3, "rb");
    expect(fp != NULL, "open tone.mp3");
    m = NULL;
    rc = fp != NULL ? mp3_open(fp, &m) : 1;
    expect(rc == 0 && m != NULL, "mp3 opens");
    expect(m != NULL && mp3_rate(m) == 44100, "mp3 rate 44100");
    expect(m != NULL && mp3_channels(m) >= 1, "mp3 channels");
    /* The first Layer III frame can be the encoder delay. */
    n = m != NULL ? mp3_read(m, pcm, 1152 * 4) : 0;
    expect(n > 0, "mp3 frames");
    any = 0;
    for (i = 0; i < n * (m != NULL ? mp3_channels(m) : 1); i++) {
        if (pcm[i] != 0) {
            any = 1;
        }
    }
    expect(any, "mp3 samples");
    total = m != NULL ? mp3_ms_total(m) : 0;
    expect(m != NULL && mp3_ms(m) > 0, "mp3 position moves");
    expect(total > 200 && total < 500, "mp3 length");
    if (m != NULL) {
        mp3_seek_ms(m, 100);
        expect(mp3_ms(m) == 100, "mp3 seek 100ms");
        expect(mp3_read(m, pcm, 1152) > 0, "mp3 read after seek");
        mp3_seek_ms(m, 0);
        expect(mp3_ms(m) == 0, "mp3 seek start");
        mp3_seek_ms(m, total + 5000);
        expect(mp3_ms(m) == total, "mp3 seek clamps");
    }
    mp3_close(m);
    if (fp != NULL) {
        fclose(fp);
    }

    fp = tmpfile();
    expect(fp != NULL, "text tmp");
    if (fp != NULL) {
        fputs("this is not an mp3\n", fp);
        rewind(fp);
        m = NULL;
        expect(mp3_open(fp, &m) == 1 && m == NULL, "text mp3 rejected");
        expect(strcmp(mp3_fail_text(),
                      "It has no MPEG Layer III sound.") == 0,
               "text mp3 why");
        fclose(fp);
    }
}

static int g_writes;
static int g_keyon;

static void
cap_write(void *ud, unsigned reg, unsigned char val)
{
    (void)ud;
    g_writes++;
    if ((reg & 0xFFu) >= 0xB0 && (reg & 0xFFu) <= 0xB8 && (val & 0x20)) {
        g_keyon++;
    }
}

static void
put(unsigned char *buf, int *n, unsigned char b)
{
    buf[(*n)++] = b;
}

static FILE *
make_midi(unsigned format, unsigned div, const unsigned char *trk, int trk_n)
{
    unsigned char buf[128];
    int n;
    FILE *fp;

    n = 0;
    put(buf, &n, 'M');
    put(buf, &n, 'T');
    put(buf, &n, 'h');
    put(buf, &n, 'd');
    put(buf, &n, 0);
    put(buf, &n, 0);
    put(buf, &n, 0);
    put(buf, &n, 6);
    put(buf, &n, 0);
    put(buf, &n, (unsigned char)format);
    put(buf, &n, 0);
    put(buf, &n, 1);
    put(buf, &n, (unsigned char)((div >> 8) & 0xFF));
    put(buf, &n, (unsigned char)(div & 0xFF));
    put(buf, &n, 'M');
    put(buf, &n, 'T');
    put(buf, &n, 'r');
    put(buf, &n, 'k');
    put(buf, &n, 0);
    put(buf, &n, 0);
    put(buf, &n, 0);
    put(buf, &n, (unsigned char)trk_n);
    memcpy(buf + n, trk, (size_t)trk_n);
    n += trk_n;
    fp = tmpfile();
    if (fp == NULL) {
        return NULL;
    }
    if (fwrite(buf, 1, (size_t)n, fp) != (size_t)n) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    return fp;
}

static void
test_midi(void)
{
    unsigned char trk[32];
    int n;
    FILE *fp;
    MidiSong *song;
    int rc;

    n = 0;
    /* tempo 500000, program 0, note on middle C, note off, end. */
    put(trk, &n, 0x00);
    put(trk, &n, 0xFF);
    put(trk, &n, 0x51);
    put(trk, &n, 0x03);
    put(trk, &n, 0x07);
    put(trk, &n, 0xA1);
    put(trk, &n, 0x20);
    put(trk, &n, 0x00);
    put(trk, &n, 0xC0);
    put(trk, &n, 0x00);
    put(trk, &n, 0x00);
    put(trk, &n, 0x90);
    put(trk, &n, 0x3C);
    put(trk, &n, 0x64);
    put(trk, &n, 0x60);
    put(trk, &n, 0x80);
    put(trk, &n, 0x3C);
    put(trk, &n, 0x00);
    put(trk, &n, 0x00);
    put(trk, &n, 0xFF);
    put(trk, &n, 0x2F);
    put(trk, &n, 0x00);

    g_writes = 0;
    g_keyon = 0;
    fp = make_midi(0, 96, trk, n);
    expect(fp != NULL, "midi fixture");
    song = NULL;
    rc = fp != NULL ? midi_open(fp, &song) : 1;
    expect(rc == 0 && song != NULL, "format 0 opens");
    expect(g_writes == 0, "open writes nothing");
    expect(song != NULL && midi_ms(song) == 0, "midi starts at zero");
    expect(song != NULL && midi_ms_total(song) == 500, "midi length");
    if (song != NULL) {
        midi_render(song, 44100, 64, cap_write, NULL);
    }
    expect(g_keyon > 0, "opl key-on");
    midi_close(song);
    if (fp != NULL) {
        fclose(fp);
    }

    g_writes = 0;
    g_keyon = 0;
    fp = make_midi(0, 96, trk, n);
    song = NULL;
    rc = fp != NULL ? midi_open(fp, &song) : 1;
    expect(rc == 0 && song != NULL, "midi seek fixture");
    if (song != NULL) {
        midi_seek_ms(song, 250);
    }
    expect(song != NULL && midi_ms(song) == 250, "midi seek");
    expect(g_writes == 0, "seek writes nothing");
    if (song != NULL) {
        midi_render(song, 44100, 44100, cap_write, NULL);
    }
    expect(g_keyon == 0, "seek skips the opening note");
    if (song != NULL) {
        midi_seek_ms(song, 0);
        g_keyon = 0;
        midi_render(song, 44100, 64, cap_write, NULL);
    }
    expect(g_keyon > 0, "seek back to the start keys on");
    midi_close(song);
    if (fp != NULL) {
        fclose(fp);
    }

    g_writes = 0;
    g_keyon = 0;
    fp = make_midi(2, 96, trk, n);
    song = NULL;
    rc = fp != NULL ? midi_open(fp, &song) : 1;
    expect(rc != 0 && song == NULL, "format 2 rejected");
    expect(strcmp(midi_fail_text(),
                  "Only format 0 and format 1 are supported.") == 0,
           "format 2 why");
    expect(g_writes == 0, "format 2 writes nothing");
    if (fp != NULL) {
        fclose(fp);
    }

    g_writes = 0;
    fp = make_midi(0, 0xE728, trk, n);
    song = NULL;
    rc = fp != NULL ? midi_open(fp, &song) : 1;
    expect(rc != 0 && song == NULL, "smpte rejected");
    expect(strcmp(midi_fail_text(), "SMPTE time is not supported.") == 0,
           "smpte why");
    expect(g_writes == 0, "smpte writes nothing");
    if (fp != NULL) {
        fclose(fp);
    }
}

static void
test_volume(void)
{
    short pcm[] = { -32768, -12345, 0, 12345, 32767 };
    short original[5];
    unsigned char u8[] = { 0, 64, 128, 192, 255 };
    unsigned char original8[5];
    int i;

    memcpy(original, pcm, sizeof(pcm));
    memcpy(original8, u8, sizeof(u8));
    snd_volume_scale(pcm, sizeof(pcm), 16, 31, 31);
    snd_volume_scale(u8, sizeof(u8), 8, 31, 31);
    expect(memcmp(pcm, original, sizeof(pcm)) == 0, "full signed PCM unchanged");
    expect(memcmp(u8, original8, sizeof(u8)) == 0, "full unsigned PCM unchanged");
    snd_volume_scale(pcm, sizeof(pcm), 16, 31, 0);
    snd_volume_scale(u8, sizeof(u8), 8, 0, 31);
    for (i = 0; i < 5; i++) {
        expect(pcm[i] == 0, "path zero silences signed PCM");
        expect(u8[i] == 128, "master zero silences unsigned PCM");
    }
    memcpy(pcm, original, sizeof(pcm));
    snd_volume_scale(pcm, sizeof(pcm), 16, 15, 20);
    for (i = 0; i < 5; i++) {
        expect(pcm[i] == (int)original[i] * 300 / 961,
               "master and path gain compose without overflow");
    }
    expect(snd_volume_byte(31) == 0xF8, "SB16 full byte");
    expect(snd_volume_byte(0) == 0, "SB16 minimum gain byte");
    expect(snd_volume_byte(16) == 0x80, "SB16 midpoint byte");
    expect(snd_volume_byte(-1) == 0 && snd_volume_byte(99) == 0xF8,
           "SB16 clamp");
}

/* Register-backed ports exercise the same SB16 transactions as DOS. */
static unsigned char sb_regs[256], sb_index;
static int sb_writes, sb_bad_read;

static unsigned char
sb_read(unsigned port)
{
    expect(port == 0x225, "SB16 reads mixer data only");
    return (unsigned char)(sb_regs[sb_index] ^ (sb_bad_read ? 8 : 0));
}

static void
sb_write(unsigned port, unsigned char value)
{
    expect(port == 0x224 || port == 0x225, "SB16 writes mixer ports only");
    if (port == 0x224) {
        sb_index = value;
        expect((value >= 0x30 && value <= 0x37) || value == 0x3C,
               "SB16 never resets mixer or touches unrelated registers");
    } else {
        sb_regs[sb_index] = value;
    }
    sb_writes++;
}

static void
test_sb16_mute(void)
{
    int path, i, rc;
    unsigned char original[256];

    memset(sb_regs, 0xA5, sizeof(sb_regs));
    for (path = 0; path < 3; path++) {
        memcpy(original, sb_regs, sizeof(original));
        rc = plat_sb16_mixer_set(0x220, path, 19, 1, sb_read, sb_write);
        expect(rc == 1, "SB16 non-CD mute verified");
        expect(sb_regs[0x30 + path * 2] == 0
               && sb_regs[0x31 + path * 2] == 0, "SB16 mute writes zero to both channels");
        for (i = 0; i < 256; i++) {
            if (i == 0x30 + path * 2 || i == 0x31 + path * 2) continue;
            expect(sb_regs[i] == original[i], "SB16 mute preserves other registers");
        }
        rc = plat_sb16_mixer_set(0x220, path, 19, 0, sb_read, sb_write);
        expect(rc == 1 && sb_regs[0x30 + path * 2] == (19 << 3)
               && sb_regs[0x31 + path * 2] == (19 << 3), "SB16 unmute restores both gains");
    }
    sb_regs[0x3C] = 0xFF;
    memcpy(original, sb_regs, sizeof(original));
    rc = plat_sb16_mixer_set(0x220, 3, 23, 1, sb_read, sb_write);
    expect(rc == 1 && sb_regs[0x3C] == 0xF9, "CD mute disconnects bits 1 and 2 only");
    expect(sb_regs[0x36] == (23 << 3) && sb_regs[0x37] == (23 << 3),
           "CD mute retains selected hardware gain");
    for (i = 0; i < 256; i++) {
        if (i == 0x36 || i == 0x37 || i == 0x3C) continue;
        expect(sb_regs[i] == original[i], "CD mute preserves unrelated routing and volume");
    }
    rc = plat_sb16_mixer_set(0x220, 3, 12, 1, sb_read, sb_write);
    expect(rc == 1 && sb_regs[0x3C] == 0xF9 && sb_regs[0x36] == (12 << 3),
           "CD gain changes stay muted");
    rc = plat_sb16_mixer_set(0x220, 3, 12, 0, sb_read, sb_write);
    expect(rc == 1 && sb_regs[0x3C] == 0xFF && sb_regs[0x36] == (12 << 3)
           && sb_regs[0x37] == (12 << 3), "CD unmute reconnects both channels");
    sb_bad_read = 1;
    expect(plat_sb16_mixer_set(0x220, 1, 31, 1, sb_read, sb_write) == -1,
           "SB16 failed readback reported");
    sb_bad_read = 0;
    sb_writes = 0;
    expect(plat_sb16_mixer_set(0x220, 4, 31, 0, sb_read, sb_write) == -1
           && sb_writes == 0, "SB16 invalid path does not write ports");
    expect(plat_sb16_mixer_set(0, 0, 31, 0, sb_read, sb_write) == -1
           && sb_writes == 0, "SB16 invalid base does not write ports");
}

int
main(void)
{
    test_sb16_mute();
    test_volume();
    test_wav();
    test_mp3();
    test_midi();
    if (g_fail) {
        fprintf(stderr, "audio tests failed\n");
        return 1;
    }
    printf("audio tests ok\n");
    return 0;
}
