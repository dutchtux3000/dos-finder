# Silent FFmpeg decoder probe

Run `make test-video` for Linux, `make test-video-dos` for DOS, or
`make test-group GROUP=video` for both from the repository
root. This is the first Linux feasibility test from the video drilldown,
not a Finder window or a DOS app bundle. It builds `bin/video_decode_probe`
against pinned FFmpeg 5.1.4 static libraries. No MGRX, sound card, system
FFmpeg development package, or FFmpeg executable is needed to run it.
The initial fetch needs internet access, curl or wget, xz/tar, and the
usual host C compiler and Make. Python 3 runs the assertions.

The executable also accepts real local files directly:

```sh
bin/video_decode_probe movie.mpg movie.avi animation.fli
```

Each input produces one JSON result. Exit status is zero only when all
inputs decode and release their tracked allocations and file descriptors.
The program continues after a failed input to exercise recovery. Decoded
planes are hashed in memory; no frames or audio are presented. This is a
probe of FFmpeg's native pixel formats, not the final `video_*` wrapper,
RGB conversion, seek implementation, or app UI.

The static libraries live in `build/video-probe/ffmpeg`. Configuration and
compiler output are in `configure.log` and `build.log` there. The results
are saved to `build/video-probe/results.json`. `make clean` removes the
probe, library build, and report; `make distclean` also removes the extracted
FFmpeg source. The pinned source archive remains cached in `third_party/dist`.
The probe is test-only. Finder builds use the video configuration of the
pinned FFmpeg libraries.

## Checks

- MPEG-1 at 320x240 and 352x240, including B-frame drain at EOF; Cinepak AVI at 320x240.
  Twelve frames each, full decoded-plane hashes, format, dimensions, and
  monotonic presentation timestamps. A second MPEG file includes MP2 audio;
  it is reported but never decoded or played.
- Eight open/decode/close cycles per encoded fixture with no live tracked
  allocations or file-descriptor growth and stable allocation peaks.
- Generated real FLI files at 320x200 with changing palette entries and
  image data, checked against independently computed palette/pixel hashes.
  Timestamps follow the FLI header's 70 Hz clock. An 800x600 file exercises
  the accepted size boundary.
- A 512-frame FLI is over 30 MiB, versus eight frames for the short file.
  The decoder's peak allocated bytes must stay within 256 KiB of the short
  run and below 8 MiB. Allocator wrappers count the probe and statically
  linked FFmpeg, including aligned allocations, packet buffers, reference
  frames, and indexes. This is not process RSS or DOS DPMI memory. FFmpeg
  retains codec reference frames in addition to the probe's output scratch.
- Invalid data, a truncated header, empty/missing files, unknown AVI codec,
  width 801, and height 601 must fail and clean up. A valid MPEG decode must
  succeed immediately afterwards in the same process.

The send/receive loop drains each packet and flushes delayed frames at EOF,
following the [FFmpeg 5.1 decoding API](https://ffmpeg.org/doxygen/5.1/group__lavc__encdec.html).
Frame hashes exclude line padding and include the PAL8 palette. Simple
integer IDCT is selected for reproducible MPEG results. The probe does not
promise to reject every damaged bitstream; FFmpeg may conceal damage.

## Fixtures and licensing

`fixtures/mpeg1.mpg`, `small.mpg`, `cinepak.avi`, and `audio.mpg` contain original FFmpeg
`testsrc2` patterns (plus a generated sine wave), created for this test.
They and the fixture scripts are covered by the repository's MIT license.
`generate_fixtures.py` can recreate them with a host FFmpeg executable that
has MPEG-1, MP2, and Cinepak encoders. It uses a separate CLI decode to write
`expected.json`; normal tests never regenerate expected results. The initial
fixtures were made with host FFmpeg 8.1.3 and decoded successfully by the
pinned 5.1.4 libraries. Encoding on another FFmpeg version can change bytes;
review regenerated fixtures and expected hashes together.

FLI fixtures are built in an isolated temporary directory on each run and
removed afterwards. No external media or services are used. The pinned
library build is LGPL-2.1-or-later, with GPL/nonfree/version3 disabled and no
external libraries auto-detected. See `third_party/ffmpeg-notices` and the
root `LICENSE`. Keep the source, object files, and static libraries if
redistributing this statically linked test binary so it can be relinked.

## Native DOS test

Use the pinned DJGPP toolchain from `make bootstrap-djgpp` and the DOSBox-X
Flatpak. The DOS target builds `build/video-probe/dos/FFMPEG.DXE` and
`VIDTEST.EXE`. Only the DXE links FFmpeg. Both probes use `decode_core.c`.
The build checks the sole export `_video_probe_api`, dependencies, relocations
and imports against `src/host/video_exports.h`. See `build/video-probe/dos/imports.txt`.

The isolated 32 MiB guest stages the module in `MODULES/VID`. The test host
uses Finder's production DXE loader with a test export table and a 256 KiB
stack. It checks missing and truncated modules, three load/decode/unload
cycles, frame hashes, timing, audio detection, bad input recovery and file
handles. Only the first cycle runs the 512-frame file. Run `make test-report`
for the latest guest directory and JSON/JUnit results. Read `VIDEO.OUT`
for allocation measurements and `VIDEO.LOG` for module loads and unloads.

The test host routes the DXE's malloc, realloc and free imports through
Finder's tracked block allocator. FACT peak counts decoder-owned blocks.
DPMI peak samples independent pages after allocation or resize, including
the loaded DXE. These overlap and should not be added. Measurements exclude
the rest of the process and may miss transient peaks inside realloc. The
test verifies that decoder blocks return after each file and module pages
return after each unload. It does not measure DJGPP libc's private caches.

## Audio track probe

Run `make test-video-audio` for Linux, `make test-video-audio-dos` for
a headless DOSBox-X guest, or `make test-group GROUP=video-audio` for both.
The test executables link their own FFmpeg 5.1.4 libraries under
`build/video-probe/ffmpeg-audio` and `build/video-probe/dos/ffmpeg-audio`.
They decode audio from MPEG
program streams and AVI files without decoding video or opening a sound device.
No changes to Finder, its decoder DXE or the SDK are needed to run them.

For a local file, run these commands from the repository root after the Linux test.

```sh
build/video-probe/audio_probe tests/video/fixtures/audio.mpg
build/video-probe/audio_probe --pcm tests/video/fixtures/audio.mpg > build/video-probe/track.raw
```

On DOS copy `build/video-probe/dos/AUDPROBE.EXE`, `bin/CWSDPMI.EXE` and
the input files into one directory. Run `AUDPROBE AUDIO.MPG STEREO.AVI`
for measurements or `AUDPROBE --pcm AUDIO.MPG > TRACK.RAW` to save samples.
The output is headerless signed 16-bit little-endian PCM. Stereo samples
alternate left and right. Sample rate and channel count follow the source.
The report goes to standard error in PCM mode. Use a fresh output filename.

The cases cover fixed-point MP2 and MP3, PCM signed 16-bit stereo and unsigned
8-bit mono, a 20-second AVI, 24-bit rejection, silent, malformed and
missing files, then successful reopens. The checksum covers all output
bytes. Sample counts are per channel. The MP2 reference comes from an
independent FFmpeg CLI decode with `-c:a mp2`. The MP3 AVI pairs the 4x4 Microsoft
Video 1 pattern from `audio_cases.avi` with a stream copy of `tests/audio/tone.mp3`.
Its reference uses `-c:a mp3` on the muxed AVI. Python generates the PCM
patterns and their expected hashes without an external encoder.
`build/video-probe/audio-cases/AUDIO.OUT` contains the Linux results.
Use `make test-report` to locate the DOS guest's `AUDIO.OUT`.

Linux reports process CPU time. DOS reports elapsed guest time from
`uclock`. Both include opening, demuxing, decoding, conversion, hashing
and closing. Output writes also count in PCM mode. Peak bytes count
tracked dynamic allocations and exclude executable size, stack, the
tracking table and libc caches. Each case checks for live allocations
and open file handles after close. DOS also verifies the INT 15h vector.

## Player tests

`make test-video-app` uses the Linux memory display. `make test-video-app-dos`
loads the installed-format bundle and decoder in an isolated DOSBox-X
guest. Both tests exercise file routing, visible frames, playback controls,
replacement, archive cleanup, and unload. The DOS test also checks missing
images and color modes. The report is `VIDAPP.OUT`. Use `make test-report`
to locate the guest. The standalone probe continues to test native decoded
planes independently of display conversion. The player tests capture host
PCM writes at a simulated device, check the MP2 checksum and 48 kHz stereo
conversion, and cover device errors, holds, backpressure and release.
The first MPEG picture checks the scaled RGBA output of the planar YUV
path. The stereo checksum covers interpolation across packet boundaries.
The simulated clock checks early holds, late skips, seek preroll, pauses
and recovery from a stopped device clock. A six-period refill takes more
than 500 ms in the regression case. It keeps the device open while the
host accepts audio, then tests a separate stall with no accepted writes.
LEAD.AVI puts 720 ms of 22,050 Hz stereo PCM before its first picture.
The test checks all 21 output periods, including the final silence padding.
EXCESS.AVI places 1,200 ms before the first picture to exercise the queue
limit and silent fallback. Opening LEAD.AVI afterward checks recovery.

The generated GAP.AVI places the sixth audio period beyond the 32-picture
read-ahead limit. The card must remain open and receive that period after
the picture queue advances. Slow display tests bound catch-up work and
ensure that skipped pictures do not suppress all subsequent draws.
`make test-audio-dos` also checks the emulated SB16 clock through refills,
pause, recovery and drain.
Audible output and real-time performance need a live playback check.

The player tests resize a paused FLIC through the grow box, toggle zoom
and verify the scaled picture and black bars. They exercise F4, Space,
Esc, closing in fullscreen and switching views with MPEG audio active.
DOS also checks fullscreen pixels on a 256-color display.

Background playback checks cover the default focus pause, a failed save
and retry, persistence across reloads, independence from Sound Player,
manual pause, and audio holds during dialogs and file operations.
