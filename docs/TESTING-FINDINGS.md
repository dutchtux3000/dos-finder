# Testing follow-ups

Findings from the [testing drilldown](TESTING-DRILLDOWN.md) on 2026-12-12.
The first two came from the Step 2 baseline. The audio failure surfaced
during Step 3 verification.

## Missing NASM for clean DOS builds

- [x] Verified a clean Watt-32 build on the development host on 2026-12-12.

`make bootstrap-djgpp` now builds pinned NASM 2.16.03 in `tools/nasm/`.
The clean build assembled the packet stub with that executable. All 23
doctor checks and all 14 FTP/FTPS modes passed without system NASM.
See the [investigation and verification](TESTING-NASM.md).

## DOSBox-X directory cache exhaustion during ZIP testing

- [x] Reproduced premature enumeration and fixed the incomplete copy on 2026-12-12.

[Cross-emulator investigation](TESTING-ZIP-CACHE.md#cross-emulator-results)
— the ordinary ZIP and copy fixtures passed in supported modes. An
assembly-only control reproduced premature search termination on DOSBox-X,
Staging and Automation. Under injected lookup pressure, Finder returned
success after copying 53 of 262 files on each emulator. No ordinary UI
trigger has been established. See the [fix and verification](TESTING-ZIP-CACHE.md#finder-fix-and-verification).

DOSBox-X 2026.12.01 logged the following during `make test-zip-lfn`.

```text
ERROR DOSMISC:DIRCACHE: FindFirst/Next: All slots full. Resetting
```

Both LFNTEST.OUT and SFNTEST.OUT ended with RESULT OK. During Step 4
the same warning appeared between the first and second writes to RUN.STA,
before SHORT.STA was created. This narrows the observed reset to the
long-name batch. The message alone
does not establish data loss or identify which search exhausted the slots.

The [DOSBox-X runner](../scripts/run-zip-lfn-test.sh) now checks the
recursive copy against the source tree, including file contents and empty
directories. Linux tests force early end of directory in each pass.
The emulator reset itself remains an upstream issue.

## Intermittent SB16 queue growth failures

- [x] Fixed the audio test waits and verified ten fresh DOSBox-X runs on 2026-12-12.

During Step 3, `make test-audio-dos` failed the assertion that a refill
submits at least one period after a 177 ms stall. Three isolated reruns
gave a queue limit failure after the 310 ms stall, another 177 ms failure
and one pass. The original platform runner with the same AUDTEST.EXE
also failed the 177 ms check once in three runs. Both runners saw an
explicit RESULT FAIL. This predates the new result checks.

[Investigation and measurements](TESTING-SB16.md) traced all eight
instrumented failures to a backward guest clock sample ending a wait
early. The same clock behavior occurred without audio code on DOSBox-X.
The [test fix](TESTING-SB16.md#fix-and-verification) handles backward
samples and 32-bit wrap in the waits and drain timing. Linux regression
tests passed. The driver and shared clock are unchanged.
