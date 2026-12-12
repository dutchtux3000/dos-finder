/* Link only the mixer entry points: no ALSA or synth is opened. */
#include <assert.h>
#include <stdio.h>
#include "platform/plat.h"

int
main(void)
{
    short pcm, midi;
    unsigned char u8;

    pcm = -32768;
    plat_mixer_scale(&pcm, sizeof(pcm), 16, 0);
    assert(pcm == -32768);
    assert(plat_mixer_set(1, 0, 0) == 1);
    pcm = 20000;
    midi = 20000;
    plat_mixer_scale(&pcm, sizeof(pcm), 16, 0);
    plat_mixer_scale(&midi, sizeof(midi), 16, 1);
    assert(pcm == 0 && midi == 20000);
    assert(plat_mixer_set(1, 31, 0) == 1 && plat_mixer_set(2, 0, 0) == 1);
    pcm = -20000;
    midi = -20000;
    plat_mixer_scale(&pcm, sizeof(pcm), 16, 0);
    plat_mixer_scale(&midi, sizeof(midi), 16, 1);
    assert(pcm == -20000 && midi == 0);
    assert(plat_mixer_set(2, 31, 0) == 1 && plat_mixer_set(3, 0, 0) == 1);
    midi = 12345;
    plat_mixer_scale(&midi, sizeof(midi), 16, 1);
    assert(midi == 12345);
    assert(plat_mixer_set(0, 0, 0) == 1);
    pcm = -32768;
    midi = 32767;
    u8 = 255;
    plat_mixer_scale(&pcm, sizeof(pcm), 16, 0);
    plat_mixer_scale(&midi, sizeof(midi), 16, 1);
    plat_mixer_scale(&u8, sizeof(u8), 8, 0);
    assert(pcm == 0 && midi == 0 && u8 == 128);
    assert(plat_mixer_set(0, 15, 0) == 1 && plat_mixer_set(1, 20, 0) == 1);
    pcm = -32768;
    plat_mixer_scale(&pcm, sizeof(pcm), 16, 0);
    assert(pcm == -32768 * 300 / 961);
    assert(plat_mixer_set(-1, 0, 0) == -1 && plat_mixer_set(4, 0, 0) == -1);
    assert(plat_mixer_set(0, 31, 0) == 1);
    assert(plat_mixer_set(1, 20, 1) == 1);
    pcm = 20000;
    midi = 20000;
    plat_mixer_scale(&pcm, sizeof(pcm), 16, 0);
    plat_mixer_scale(&midi, sizeof(midi), 16, 1);
    assert(pcm == 0 && midi == 20000);
    assert(plat_mixer_set(1, 20, 0) == 1);
    pcm = 20000;
    plat_mixer_scale(&pcm, sizeof(pcm), 16, 0);
    assert(pcm == 20000 * 20 / 31);
    assert(plat_mixer_set(2, 31, 1) == 1);
    midi = 20000;
    plat_mixer_scale(&midi, sizeof(midi), 16, 1);
    assert(midi == 0);
    assert(plat_mixer_set(2, 31, 0) == 1);
    assert(plat_mixer_set(0, 31, 1) == 1);
    pcm = 20000;
    midi = 20000;
    plat_mixer_scale(&pcm, sizeof(pcm), 16, 0);
    plat_mixer_scale(&midi, sizeof(midi), 16, 1);
    assert(pcm == 0 && midi == 0);
    assert(plat_mixer_set(0, 31, 0) == 1);
    assert(plat_mixer_set(3, 31, 1) == 1);
    midi = 20000;
    plat_mixer_scale(&midi, sizeof(midi), 16, 1);
    assert(midi == 20000);
    puts("Linux mixer: independent PCM/MIDI, master gain, inert CD passed");
    return 0;
}
