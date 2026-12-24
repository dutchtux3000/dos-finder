/* Exercise DOSBox-X's emulated SB16 and native tracker memory release. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "audio_clock.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "apps/sound/moddec.h"

static FILE *out;
static int failures;
static unsigned char pcm[2048 * 4];

static void
expect(int condition, const char *message)
{
    if (!condition) {
        fprintf(out, "FAIL %s\n", message);
        failures++;
    }
}

static unsigned long
wait_ms(unsigned long ms)
{
    unsigned long start, elapsed;

    start = plat_msec();
    elapsed = 0;
    while (elapsed < ms) {
        usleep(1000);
        elapsed = audio_elapsed_ms(start, plat_msec(), elapsed);
    }
    return elapsed;
}

static unsigned long
drain(void)
{
    unsigned long start, elapsed;
    int pending;

    start = plat_msec();
    elapsed = 0;
    for (;;) {
        pending = plat_audio_drain();
        elapsed = audio_elapsed_ms(start, plat_msec(), elapsed);
        if (pending <= 0 || elapsed >= 1000) break;
        wait_ms(2);
    }
    expect(pending == 0, "device drains on a DMA completion IRQ");
    return elapsed;
}

static int
refill(int bytes)
{
    int periods;

    periods = 0;
    while (periods < 8 && plat_audio_ready()) {
        if (plat_audio_write(pcm, bytes) != 0) {
            expect(0, "submit a ready period");
            break;
        }
        periods++;
    }
    return periods;
}

static void
test_refills(void)
{
    int frames, bytes, i, periods;

    if (plat_audio_open(44100, 2, 16, 512, &frames) != PLAT_AUDIO_OK) {
        expect(0, "open 44.1 kHz stereo SB16");
        return;
    }
    expect(frames >= 1985 && frames <= 2048, "45 ms period fits the player");
    bytes = frames * 4;
    periods = 0;
    for (i = 0; i < 30; i++) {
        periods += refill(bytes);
        /* The reproduction log contains a 29 ms gap between pump calls. */
        wait_ms(30);
    }
    expect(periods >= 12, "IRQs let the player refill both halves");
    plat_audio_pause();
    {
        long held = plat_audio_position_ms();

        wait_ms(65);
        expect(held > 0 && plat_audio_position_ms() == held, "pause freezes PCM time");
    }
    plat_audio_resume();
    (void)drain();
    plat_audio_close();
}

static void
check_refill(int bytes, unsigned long delay, int minimum, int maximum,
             const char *message)
{
    unsigned long elapsed;
    int periods;

    elapsed = wait_ms(delay);
    periods = refill(bytes);
    if (periods < minimum || periods > maximum) {
        fprintf(out, "Requested %lu ms, elapsed %lu ms, submitted %d periods\n", delay,
                elapsed, periods);
        expect(0, message);
    }
}

static void
test_queue_growth(void)
{
    int frames, bytes;

    if (plat_audio_open(44100, 2, 16, 512, &frames) != PLAT_AUDIO_OK) {
        expect(0, "open SB16 for queue growth");
        return;
    }
    bytes = frames * 4;
    expect(plat_audio_position_ms() == 0, "new stream starts at zero");
    expect(refill(bytes) == 2, "prime two periods at startup");
    check_refill(bytes, 110, 3, 6, "underrun grows the queue");
    expect(plat_audio_position_ms() >= 90, "recovery preserves completed audio");
    check_refill(bytes, 310, 6, 6, "recovery stays within the queue limit");
    /* A 177 ms window operation was the largest delay in the new log. */
    check_refill(bytes, 177, 1, 8, "continue submitting after the 177 ms stall");
    (void)drain();
    plat_audio_close();
}

static void
test_short_sound(void)
{
    int frames;

    if (plat_audio_open(8000, 1, 8, 512, &frames) != PLAT_AUDIO_OK) {
        expect(0, "open 8 kHz mono SB16");
        return;
    }
    expect(frames == 512, "longer existing period is retained");
    memset(pcm, 128, sizeof(pcm));
    expect(plat_audio_write(pcm, frames) == 0, "submit a one-period sound");
    expect(plat_audio_position_ms() == 0, "primed PCM has not played");
    expect(drain() >= 35, "drain starts and plays a one-period sound");
    expect(plat_audio_position_ms() == 64, "drain excludes silent guard");
    plat_audio_close();
    expect(plat_audio_position_ms() < 0, "closed stream has no clock");
}

static void
test_tracker_release(void)
{
    static const unsigned char empty_kib[1024];
    unsigned char header[1084];
    unsigned long long before, loaded;
    ModFile *old, *next;
    FILE *fp;
    int i;

    fp = tmpfile();
    expect(fp != NULL, "create a tracker fixture");
    if (fp == NULL) return;
    memset(header, 0, sizeof(header));
    header[42] = 0x60; /* First sample: 0x6000 words (48 KiB). */
    header[950] = 1;   /* One pattern in the order list. */
    memcpy(header + 1080, "M.K.", 4);
    expect(fwrite(header, 1, sizeof(header), fp) == sizeof(header), "write MOD header");
    for (i = 0; i < 49; i++) { /* One empty pattern and 48 KiB of samples. */
        expect(fwrite(empty_kib, 1, sizeof(empty_kib), fp) == sizeof(empty_kib),
               "write MOD pattern and samples");
    }
    before = plat_block_direct_bytes();
    expect(mod_open(fp, &old) == 0, "open a large tracker module");
    loaded = plat_block_direct_bytes() - before;
    expect(loaded >= 96ul * 1024 && loaded < 144ul * 1024,
           "decoded samples use DPMI and the source buffer is already freed");
    expect(mod_open(fp, &next) == 0, "open a replacement tracker module");
    expect(plat_block_direct_bytes() == before + 2 * loaded,
           "both modules own their samples until the replacement is ready");
    mod_close(old);
    expect(plat_block_direct_bytes() == before + loaded,
           "replacing the module returns the old sample pages to DPMI");
    mod_close(next);
    expect(plat_block_direct_bytes() == before,
           "closing the replacement returns the remaining sample pages to DPMI");
    fclose(fp);
}

int
main(int argc, char **argv)
{
    FILE *log;
    char line[256];
    int summaries;

    (void)argc;
    out = fopen("AUDIO.OUT", "w");
    if (out == NULL) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("SB16.LOG");
    test_refills();
    test_queue_growth();
    test_short_sound();
    test_tracker_release();
    plat_log_close();
    log = fopen("SB16.LOG", "r");
    summaries = 0;
    if (log != NULL) {
        while (fgets(line, sizeof(line), log) != NULL) {
            if (strstr(line, "sound SB16 summary:") != NULL) {
                if (summaries == 1) {
                    expect(strstr(line, "late refills=2,") != NULL,
                           "only the two injected underruns need recovery");
                    expect(strstr(line, "queue=2 to 6 of 6") != NULL,
                           "logs the negotiated queue limit and growth");
                } else {
                    expect(strstr(line, "late refills=0,") != NULL, "no late refills");
                }
                if (summaries == 2) {
                    expect(strstr(line, "queue=6 to 6 of 6") != NULL,
                           "next sound keeps the learned queue depth");
                }
                summaries++;
            }
        }
        fclose(log);
    }
    expect(summaries == 3, "all streams logged a summary");
    fputs(failures ? "RESULT FAIL\n" : "RESULT OK\n", out);
    fclose(out);
    return failures ? 1 : 0;
}
