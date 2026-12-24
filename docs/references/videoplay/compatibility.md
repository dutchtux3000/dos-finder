# Video compatibility checklist

## Live playback

**23 December 2026 — 12 of 12 clips passed manual playback.** The
completed `AVCODEC\CHECK.TXT` confirms picture, sound and playback
through the end for tests 01–11 and silent playback for test 12.
These results cover DOSBox Staging. The separate reopen check (13)
and 86Box checks remain open.

Start `FINDER.EXE` at 640×480 in 16-bit color with Sound Player closed.
The local clips live in `C:\VIDEOS`. For another machine, extract
`AVCODEC.ZIP` there to create the `AVCODEC` subfolder. Test media stays
outside Git.

Start at low volume. Each clip in `AVCODEC` runs for about 5.6 seconds.
Listen for a steady 440 Hz tone on tests 01–11. Test 12 should show a
moving picture in silence. Reopen 01 immediately afterward to check
that sound returns. Mark each emulator column after checking picture,
sound and end of playback.

| Test | File | Video | Audio | DOSBox Staging | 86Box |
| --- | --- | --- | --- | --- | --- |
| 01 | MPEG2.MPG | MPEG-2 | MP2 stereo | [X] | [ ] |
| 02 | CINEPAK.AVI | Cinepak | PCM16 stereo | [X] | [ ] |
| 03 | MSVC8.AVI | Microsoft Video 1 | PCM8 mono | [X] | [ ] |
| 04 | INDEO3.AVI | Indeo 3 | PCM16 stereo | [X] | [ ] |
| 05 | RLE.AVI | Microsoft RLE | PCM16 stereo | [X] | [ ] |
| 06 | MJPEG.AVI | Motion JPEG | PCM16 stereo | [X] | [ ] |
| 07 | MP4V.AVI | MPEG-4 Part 2 | PCM16 stereo | [X] | [ ] |
| 08 | CINEPAK.MOV | Cinepak | PCM16 stereo | [X] | [ ] |
| 09 | RLE.MOV | Microsoft RLE | PCM16 stereo | [X] | [ ] |
| 10 | MJPEG.MOV | Motion JPEG | PCM16 stereo | [X] | [ ] |
| 11 | MP4V.MOV | MPEG-4 Part 2 | PCM16 stereo | [X] | [ ] |
| 12 | PCM24.AVI | Microsoft Video 1 | Unsupported PCM24 | [X] | [ ] |
| 13 | MPEG2.MPG | Reopen 01 | MP2 stereo | [ ] | [ ] |

On replay, pause and resume with Space, drag the slider halfway and
stop with Ctrl+S. Check that the player rewinds. Switch files, close
with Ctrl+W and reopen the folder. Use Ctrl+T to record FPS, drops,
late audio and memory. For failures, record the filename, playback time,
emulator, color depth and emulation speed. Save `FINDER.LOG` before
restarting if logging was enabled.

## Existing clips

Check both sets in `C:\VIDEOS` by replacing `#` with 1 and 2. These
34 clips are silent. Set 1 lasts about 15 seconds and set 2 about 5.6.
Check each file at normal speed and seek halfway.

| Files | Video | FPS | Staging | 86Box |
| --- | --- | --- | --- | --- |
| VIDEO#.MPG | MPEG-1 program stream | 25 | [ ] | [ ] |
| VIDEO#.M1V | MPEG-1 elementary stream | 25 | [X] | [ ] |
| MPEG2_#.MPG, VIDEO#.MPEG | MPEG-2, identical data per pair | 25 | [ ] | [ ] |
| VIDEO#.AVI, VIDEO#.MOV | Cinepak | 15 | [ ] | [ ] |
| MSVC#.AVI | Microsoft Video 1 | 15 | [ ] | [ ] |
| IV32#.AVI | Indeo 3 | 15 | [ ] | [ ] |
| MJPG#.AVI, MJPG#.MOV | Motion JPEG | 15 | [ ] | [ ] |
| MP4V#.AVI, MP4V#.MOV | MPEG-4 Part 2 | 25 | [ ] | [ ] |
| RLE#.AVI, RLE#.MOV | Microsoft RLE | 10 | [ ] | [ ] |
| VIDEO#.FLI, VIDEO#.FLC | Indexed FLIC, also test in 256 colors | 10 | [ ] | [ ] |
| VIDEO#.FLX | RGB565 FLIC | 10 | [ ] | [ ] |

Use `MPEG2_#.MPG` on DOS without long filenames. The WebM and MKV
sources are excluded. For longer audio checks use `AV44.MPG` and
`AVSYNC.MPG` (90 seconds each). `AVTEST1.MPG` and `AVTEST2.AVI`
provide shorter MP2 and PCM checks.

## Decoder results, 23 December 2026

A local probe decoded all 50 files to buffers on Linux and through
`FFMPEG.DXE` in DOSBox-X. Each run produced 12,053 video frames,
matching the per-file counts from ffprobe. Timestamps never moved
backward. Sampled picture and PCM hashes matched between runs.
All 15 supported audio tracks produced PCM. The PCM24 case stayed
silent. Tracked decoder and shared module bytes returned to zero
after release. The probe used short aliases for the two .MPEG files.
Live audio, display speed and long filename routing require separate checks.

After the M1V fix, Linux and DOSBox-X reported 15,000 ms for VIDEO1.M1V
and 5,600 ms for VIDEO2.M1V. The midpoint previews landed at 7,480 ms
and 2,800 ms respectively. At 25 fps the frame starting at 7,480 ms
covers 7,500 ms. Both clips retained their original frame counts and
sampled picture hashes.

The Linux player rendered matching pictures for continuous playback
and slider seeks at the midpoint and end of all six FLI, FLC and FLX
clips. The 15-second clips now reach 7.5 seconds at the midpoint.
The shorter clips reach 2.8 seconds. Linux and native DOSBox-X player
tests also cover 150-frame fixtures in all three formats, including
focus changes, Stop and closing during a seek.

After the MPEG-1 program stream fix, Linux and DOSBox-X both reported
5,600 ms for VIDEO2.MPG, up from 5,480 ms. The midpoint seek reached
2,800 ms. The final picture starts at 5,560 ms and lasts 40 ms.
All 140 pictures decoded with the same sampled hash as before. AVTEST1.MPG,
AV44.MPG and AVSYNC.MPG retained their durations and sampled PCM hashes.
