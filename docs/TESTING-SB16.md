# SB16 queue growth investigation

Investigated on 2026-12-12 at revision `9ca791e`. The
[reported failure](TESTING-FINDINGS.md#intermittent-sb16-queue-growth-failures)
is [fixed and verified](#fix-and-verification).

## Why the test failed

Before the fix, [wait_ms](../tests/audio_dos_test.c) subtracted two unsigned timestamps.
In a failed 177 ms wait the start was 1367 ms, the last sample was 1372 ms
and the next was 1317 ms. The difference from the start was −50 ms, which
became 4,294,967,246 ms in unsigned 32-bit arithmetic. The loop ended.
The SB16 had completed zero periods and still had six queued. Returning
zero writes was correct for that state.

The DOS [plat_msec](../src/platform/plat_common.c#L270) converts DJGPP
`uclock()` readings to milliseconds. A standalone DJGPP program without
Finder or audio code also saw backward readings on DOSBox-X. This isolates
the trigger to the guest time source in that environment. It does not
identify which part of the emulator or DJGPP produced the bad sample.

## Pre-fix measurements

At the baseline revision, run `make test-audio-dos` once, then run
`DOS_TEST_TARGET=test-audio-dos scripts/run-platform-test.sh AUDTEST.EXE AUDIO.OUT`
nine more times. Keep all outcomes. These runs used the same executable,
fresh mounted drives, dummy SDL audio/video, auto core and maximum cycles.
The runner now writes `emulator.conf`. Keep that file with `AUDIO.OUT`,
`RUN.STA`, `SB16.LOG` and `emulator.log` for each run.

| DOSBox-X 2026.12.01 | Passed | Failed |
| --- | ---: | ---: |
| Unmodified executable | 2 | 8 |
| Instrumented, original wait | 2 | 8 |
| Instrumented, signed elapsed comparison | 10 | 0 |

The original executable failed three times at 110 ms, twice at 310 ms
and three times at 177 ms. The two diagnostic builds alternated in fresh
guests. They recorded clock samples, DMA IRQs, filled periods and queue
depth in memory, then printed results after the queue test. They differed
only in the wait comparison. All eight instrumented failures coincided
with a 55 ms backward step. Each row below shows a separate failing run
and the corresponding result in all ten guarded runs.

| Wait | Failed elapsed | Failed IRQs / writes | Guarded elapsed | Guarded IRQs / writes | Queue before → after recovery or refill |
| --- | ---: | ---: | ---: | ---: | ---: |
| 110 ms | −26 ms | 0 / 0 | 110 ms | 2 / 4 | 2 → 4 |
| 310 ms | −13 ms | 0 / 0 | 310 ms | 6 / 6 | 4 → 6 |
| 177 ms | −50 ms | 0 / 0 | 177 ms | 3 / 3 | 6 → 6 |

IRQ counts are per DMA start. Each guarded queue test logged 16 submitted
periods, 17 DMA IRQs, two late refills and growth from two to six periods.
The IRQ count can include playback beyond the submitted audio during an
underrun. The 177 ms failure above logged 13 submitted and 14 IRQs despite
reaching the same queue limit.

## Independent checks

The same standalone executable compared successive `uclock()` samples
100,000 times in a tight loop and 100,000 times with `usleep(1000)` between
samples. No tight-loop run saw a backward sample. With sleeps, DOSBox-X
saw four, the largest 65,530 ticks (54.920 ms). DOSBox Staging 0.83.1 and
Automation 0.85.1 saw none in that run. Both also passed two instrumented
audio runs apiece with the original comparison. This small sample cannot
establish that those engines never exhibit the issue.

## Fix and verification

The [test clock helper](../tests/audio_clock.h) computes a 32-bit modular
difference from the start. For these short waits, a difference greater
than half the counter range indicates a backward sample. The helper keeps
the greatest valid duration seen so far, so a second backward reading
cannot shorten a measured drain. Normal counter wrap still advances time.

The [DOS test](../tests/audio_dos_test.c) uses that duration for each wait,
the one-second drain timeout and the returned drain time. Queue assertion
failures include the requested delay, measured duration and submitted
period count. The SB16 driver, shared clock and queue criteria are unchanged.

- `make test-audio` passed on Linux. It covers the observed backward step,
  a smaller regression after the start, deadline boundaries and wrap in
  both directions with fixed 32-bit samples.
- `make test-audio-dos` and nine more runs of the same executable passed
  in ten fresh DOSBox-X guests without retries. All ten queue summaries
  recorded 16 submitted periods, 17 DMA IRQs, two late refills and growth
  from two to six periods. The next stream retained the six-period queue.
- `make check-test-tools` passed all 29 runner and inventory checks.

Other uses of the shared clock would need separate investigation.
