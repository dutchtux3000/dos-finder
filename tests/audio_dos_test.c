/* Exercise IRQ-paced playback on DOSBox-X's emulated SB16. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "platform/plat.h"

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

static void
wait_ms(unsigned long ms)
{
    unsigned long start;

    start = plat_msec();
    while (plat_msec() - start < ms) {
        usleep(1000);
    }
}

static unsigned long
drain(void)
{
    unsigned long start;
    int pending;

    start = plat_msec();
    while ((pending = plat_audio_drain()) > 0 && plat_msec() - start < 1000) {
        wait_ms(2);
    }
    expect(pending == 0, "device drains on a DMA completion IRQ");
    return plat_msec() - start;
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
    (void)drain();
    plat_audio_close();
}

static void
test_queue_growth(void)
{
    int frames, bytes, periods;

    if (plat_audio_open(44100, 2, 16, 512, &frames) != PLAT_AUDIO_OK) {
        expect(0, "open SB16 for queue growth");
        return;
    }
    bytes = frames * 4;
    expect(refill(bytes) == 2, "prime two periods at startup");
    wait_ms(110);
    periods = refill(bytes);
    expect(periods > 2 && periods <= 6, "underrun grows the queue");
    wait_ms(310);
    expect(refill(bytes) == 6, "recovery stays within the queue limit");
    /* A 177 ms window operation was the largest delay in the new log. */
    wait_ms(177);
    expect(refill(bytes) > 0, "continue submitting after the 177 ms stall");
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
    expect(drain() >= 35, "drain starts and plays a one-period sound");
    plat_audio_close();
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
