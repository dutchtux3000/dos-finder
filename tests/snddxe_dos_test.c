/* Load each sound decoder from MODULES\SND, return its DPMI pages,
 * reject a non-MPEG file, and decode C:/TONE.MP3. */
#include <stdio.h>
#include <string.h>
#include <sys/dxe.h>
#include <unistd.h>
#include "apps/sound/snddxe.h"
#include "platform/dxe.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"

static FILE *out;
static int failures;

static void
expect(int condition, const char *message)
{
    if (!condition) {
        fprintf(out, "FAIL %s\n", message);
        fflush(out);
        failures++;
    }
}

static int
write_tone(const char *path)
{
    unsigned char tone[48];
    FILE *fp;
    int n;

    memset(tone, 0, sizeof(tone));
    memcpy(tone, "RIFF", 4);
    tone[4] = 40;
    memcpy(tone + 8, "WAVE", 4);
    memcpy(tone + 12, "fmt ", 4);
    tone[16] = 16;
    tone[20] = 1;
    tone[22] = 1;
    tone[24] = 0x40;
    tone[25] = 0x1f;
    tone[28] = 0x40;
    tone[29] = 0x1f;
    tone[32] = 1;
    tone[34] = 8;
    memcpy(tone + 36, "data", 4);
    tone[40] = 4;
    tone[44] = 0x80;
    tone[45] = 0x80;
    tone[46] = 0x80;
    tone[47] = 0x80;
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return -1;
    }
    n = (int)fwrite(tone, 1, sizeof(tone), fp);
    fclose(fp);
    return n == (int)sizeof(tone) ? 0 : -1;
}

static int
write_huge(const char *path)
{
    dxe3_header hdr;
    FILE *fp;
    int n;

    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = DXE_MAGIC;
    hdr.symbol_offset = (LONG32)sizeof(hdr);
    hdr.element_size = -1;
    hdr.major = 1;
    hdr.n_exp_syms = 1;
    hdr.sec_size = 32L * 1024L * 1024L;
    hdr.sec_f_size = 0;
    hdr._init = -1;
    hdr._fini = -1;
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return -1;
    }
    n = (int)fwrite(&hdr, 1, sizeof(hdr), fp);
    fclose(fp);
    return n == (int)sizeof(hdr) ? 0 : -1;
}

static void
read_mp3(const SndCodec *codec)
{
    FILE *fp;
    void *song;
    short pcm[1152 * 2];
    int rc, n, i, any, ch, frames;

    fp = fopen("C:/TONE.MP3", "rb");
    expect(fp != NULL, "open tone.mp3");
    if (fp == NULL) {
        return;
    }
    song = NULL;
    rc = codec->open(fp, &song);
    expect(rc == 0 && song != NULL, "MP3 opens a Layer III file");
    ch = rc == 0 && song != NULL ? codec->channels(song) : 0;
    expect(rc == 0 && song != NULL && codec->rate(song) == 44100, "MP3 rate 44100");
    expect(ch == 1 || ch == 2, "MP3 channels");
    n = rc == 0 && song != NULL ? codec->read(song, pcm, 1152) : 0;
    any = 0;
    frames = n * ch;
    if (frames > 1152 * 2) {
        frames = 1152 * 2;
    }
    for (i = 0; i < frames; i++) {
        if (pcm[i] != 0) {
            any = 1;
        }
    }
    expect(n > 0 && any, "MP3 reads a sample");
    expect(rc == 0 && song != NULL
               && codec->ms_total(song) == 11ul * 1152ul * 1000ul / 44100ul,
           "MP3 reports the tone length");
    if (song != NULL) {
        codec->close(song);
    }
    fclose(fp);
}

static void
read_tone(const SndCodec *codec, FILE *fp, const char *label)
{
    void *song;
    unsigned char sample[4];
    int n;

    song = NULL;
    if (codec->open(fp, &song) != 0 || song == NULL) {
        expect(0, codec->fail_text());
        return;
    }
    n = codec->read(song, sample, 4);
    expect(n == 4 && sample[0] == 0x80, label);
    codec->close(song);
}

static int
count_lines(const char *path, const char *needle)
{
    FILE *fp;
    char line[256];
    int n;

    n = 0;
    fp = fopen(path, "r");
    if (fp == NULL) {
        return -1;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (strstr(line, needle) != NULL) {
            n++;
        }
    }
    fclose(fp);
    return n;
}

static void
check_one(int kind)
{
    const SndCodec *codec;
    unsigned long long before;
    const char *why;
    int rc;

    before = plat_block_direct_bytes();
    why = NULL;
    codec = NULL;
    if (kind == 0) {
        rc = snd_module_acquire(SND_MODULE_MOD, &codec, &why);
        expect(rc == 0 && codec != NULL && codec->fail_text != NULL
                   && codec->fail_text() != NULL,
               "load tracker");
        expect(plat_block_direct_bytes() > before, "tracker uses its own pages");
        if (rc == 0) {
            snd_module_release(SND_MODULE_MOD);
        }
        expect(plat_block_direct_bytes() == before, "tracker pages return");
    } else {
        rc = snd_module_acquire(SND_MODULE_MIDI, &codec, &why);
        expect(rc == 0 && codec != NULL && codec->fail_text != NULL
                   && codec->fail_text() != NULL,
               "load MIDI");
        expect(plat_block_direct_bytes() > before, "MIDI uses its own pages");
        if (rc == 0) {
            snd_module_release(SND_MODULE_MIDI);
        }
        expect(plat_block_direct_bytes() == before, "MIDI pages return");
    }
}

int
main(int argc, char **argv)
{
    const SndCodec *wav;
    const SndCodec *mp3;
    void *song;
    FILE *tone;
    FILE *bad;
    void *image;
    unsigned long long base, wav_bytes, both, mid;
    const char *why;
    int rc, loads, unloads, open_rc;

    (void)argc;
    out = fopen("SNDDXE.OUT", "w");
    if (out == NULL) {
        return 1;
    }
    fputs("START\n", out);
    fflush(out);
    plat_set_exe(argv[0]);
    plat_log_open("SNDDXE.LOG");
    base = plat_block_direct_bytes();

    image = (void *)1;
    rc = dxe_open("C:/NOSUCH.DXE", &image);
    expect(rc == DXE_MISSING && image == NULL, "missing module");
    expect(plat_block_direct_bytes() == base, "missing module allocates nothing");

    expect(write_huge("C:/HUGE.DXE") == 0, "write an oversized header");
    image = (void *)1;
    rc = dxe_open("C:/HUGE.DXE", &image);
    expect(rc == DXE_BAD && image == NULL, "a huge section is rejected");
    expect(plat_block_direct_bytes() == base, "a huge section allocates nothing");

    why = NULL;
    wav = NULL;
    rc = snd_module_acquire(SND_MODULE_WAV, &wav, &why);
    wav_bytes = plat_block_direct_bytes();
    expect(rc == 0 && wav != NULL, "load WAV");
    expect(wav_bytes > base, "WAV uses its own pages");
    expect(write_tone("C:/TONE.WAV") == 0, "write a PCM wave");
    tone = fopen("C:/TONE.WAV", "rb");
    expect(tone != NULL, "open the PCM wave");
    if (rc == 0 && wav != NULL && tone != NULL) {
        read_tone(wav, tone, "WAV reads the sample");
        rc = snd_module_acquire(SND_MODULE_WAV, &wav, &why);
        expect(rc == 0, "a second WAV open keeps the module");
        expect(plat_block_direct_bytes() == wav_bytes,
               "a second WAV open allocates nothing");
        snd_module_release(SND_MODULE_WAV);
        expect(plat_block_direct_bytes() == wav_bytes,
               "one WAV user still holds the pages");
        rewind(tone);
        read_tone(wav, tone, "WAV still reads while one user remains");
    }

    why = NULL;
    mp3 = NULL;
    rc = snd_module_acquire(SND_MODULE_MP3, &mp3, &why);
    both = plat_block_direct_bytes();
    expect(rc == 0 && mp3 != NULL && mp3->fail_text != NULL && mp3->fail_text() != NULL,
           "load MP3");
    expect(both > wav_bytes, "MP3 adds its own pages");
    expect(write_tone("C:/NOT.MP3") == 0, "write a file that is not MPEG");
    bad = fopen("C:/NOT.MP3", "rb");
    expect(bad != NULL, "open the non-MPEG file");
    song = (void *)1;
    open_rc = -1;
    why = NULL;
    if (rc == 0 && mp3 != NULL && mp3->open != NULL && bad != NULL) {
        open_rc = mp3->open(bad, &song);
        if (open_rc == 1 && mp3->fail_text != NULL) {
            why = mp3->fail_text();
        }
    }
    expect(open_rc == 1 && song == NULL, "MP3 open rejects a non-MPEG file");
    expect(why != NULL && why[0] != '\0', "MP3 open explains the rejection");
    if (bad != NULL) {
        fclose(bad);
    }
    if (rc == 0 && mp3 != NULL) {
        read_mp3(mp3);
    }
    snd_module_release(SND_MODULE_WAV);
    mid = plat_block_direct_bytes();
    expect(mid < both && mid > base, "closing WAV leaves the MP3 pages");
    snd_module_release(SND_MODULE_MP3);
    expect(plat_block_direct_bytes() == base, "closing MP3 returns its pages");
    if (tone != NULL) {
        fclose(tone);
    }

    check_one(0);
    check_one(1);

    expect(write_tone("C:/MODULES/SND/MP3.DXE") == 0, "replace MP3 with a short file");
    why = NULL;
    rc = snd_module_acquire(SND_MODULE_MP3, &mp3, &why);
    expect(rc == 3 && why != NULL
               && strcmp(why, "The MP3 module could not be read.") == 0,
           "a short MP3 module is unreadable");
    expect(plat_block_direct_bytes() == base, "a bad MP3 module allocates nothing");

    expect(unlink("C:/MODULES/SND/WAV.DXE") == 0, "remove WAV");
    why = NULL;
    rc = snd_module_acquire(SND_MODULE_WAV, &wav, &why);
    expect(rc == 3 && why != NULL && strcmp(why, "The WAV module is missing.") == 0,
           "a removed WAV module is missing");
    expect(plat_block_direct_bytes() == base, "a missing WAV allocates nothing");

    plat_log_close();
    loads = count_lines("SNDDXE.LOG", "image bytes, error 0 (ok)");
    unloads = count_lines("SNDDXE.LOG", "Unload module image: error 0 (ok)");
    expect(loads == 4, "four modules loaded");
    expect(unloads == 4, "four modules unloaded");
    expect(count_lines("SNDDXE.LOG", "error 1 (missing)") >= 1,
           "a missing module is logged");

    fputs(failures ? "RESULT FAIL\n" : "RESULT OK\n", out);
    fclose(out);
    return failures ? 1 : 0;
}
