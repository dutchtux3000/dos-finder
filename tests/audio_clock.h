#ifndef TESTS_AUDIO_CLOCK_H
#define TESTS_AUDIO_CLOCK_H

#include <stdint.h>

/* DOSBox-X can return a uclock sample about 55 ms behind the last one.
 * Keep the last valid duration. Subtract in 32 bits so a DOS millisecond
 * counter wrap still advances time, even in the Linux regression test.
 * All audio test deadlines are at most one second away. */
static uint32_t
audio_elapsed_ms(uint32_t start, uint32_t now, uint32_t previous)
{
    uint32_t elapsed;

    elapsed = now - start;
    if (elapsed > INT32_MAX || elapsed < previous) {
        return previous;
    }
    return elapsed;
}

#endif
