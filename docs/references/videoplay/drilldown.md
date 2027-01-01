# Drilldown: Video player

VIDEO.APP plays MP2, MP3 and PCM through Finder's exclusive sound card service.
The PCM playback position controls picture timing while the track plays.
See [First decoder probe](#first-decoder-probe).

The attached spec puts FFmpeg and playback inside one `VIDEO.DXE` and blits
through the picture viewer. That does not match the current app model or the
requested shape. This drilldown replaces that packaging. The format list and
the “do not ship `ffmpeg.exe`” rule stay.

## What ships

Two DXE images, and a thin loader in `FINDUI.EXE` the same way picture and
sound codecs already load.

| Piece | Path | Owns |
| --- | --- | --- |
| Player | `APPS/VIDEO.APP/MAIN.APP` | Movie and statistics windows, menus, clock, and blit |
| Decoder | `MODULES/VID/FFMPEG.DXE` | Demux and decode only |

`FINDUI.EXE` keeps a small loader, on the pattern of `picdxe.c` and
`snddxe.c`. It is not a third DXE. The player asks the host for the decoder.
App images cannot open another DXE themselves: `dxe_open_app` takes no
dependency. Picture Viewer already works this way (`pic_codec_acquire` is a
native import).

Linux links the player and the FFmpeg wrapper into `finder-linux`. DOS loads
both images on demand and drops them when the window closes and its callbacks
finish. A missing `FFMPEG.DXE` alerts and does not fall back to resident
decode code.

The player declares `NativeABI=1`, the same as Picture Viewer and the Sound
Player. The public SDK can draw buttons, text, and sliders. It cannot blit a
frame. The calls that stay outside that table are listed under
[Outside the public SDK](#outside-the-public-sdk).

Factory pins stay Calculator, CD Player, and Sound Mixer. Video is opened
from Applications, Open With, or a claimed extension. There is no session
kind in the first version. Sound Player has none either.

## One movie

- One modeless movie window. A later file stops the current decode, releases that
  frame, loads the new file, and plays from the start in the same window.
- Launching `VIDEO.APP` with no document opens the file picker. Cancel with
  no window leaves no window. A file that is not a video alerts and leaves
  the current file in place.
- The player supports growing, zooming and fullscreen playback (F4).
- Close releases the frame, calls `video_close`, drops the decoder reference,
  and the host unloads `FFMPEG.DXE` at refcount zero.

Copy, Move, and Delete hold the file stream the same way they hold a sound.
Search holds it for the walk. A file that was already paused stays paused.
Silent playback does not open the sound card. See
[Sound card](#sound-card).

By default, playback pauses when both Video Player windows lose focus.
**Controls > Always keep on playing** lets picture and audio continue in
the background. The player reads `videobg` from its own app settings on
load. The default is off. A successful commit to
`APPDATA/VIDEO.APP/SETTINGS.INI` updates the checkmark and playback
policy. A failed save shows an error and leaves the previous choice in
effect. Sound Player has its own setting.

Standard dialogs such as Quit to DOS, file pickers, progress overlays and
file operation holds suspend the picture, pending seeks and PCM output
even with background playback enabled. The player retains the sound card.
After the last hold ends, playback resumes if the user had it playing and
the player has focus or background playback is enabled.

## Sound card

The host owns sound-card access. The first app whose request succeeds gets
exclusive control of playback through the host until it releases the card.
Sound Player and Video Player remain separate apps. Each app owns its decode
and playback policy; the host owns the device and enforces access. There is
no separate sound-service app, mixing, or second stream.

### Where hardware handling lives today

The hardware backends are already linked into the host: DOS uses
`src/platform/plat_audio_dos.c` (Sound Blaster 16), and Linux uses
`src/platform/plat_audio_linux.c` (ALSA). The `DOS_SRCS` and `LINUX_SRCS`
lists in `Makefile` put these in `FINDUI.EXE` and `finder-linux`, respectively.
The drivers do not need to move out of an app bundle.

The host enforces exclusive playback in `src/host/app_module.c`.
Sound Player routes PCM through the SDK. DOS MIDI reserves the same
card through `app_module_open_opl` before probing the synthesizer.
The resident MIDI adapter checks the reserved clip before writing notes.
Raw PCM calls and the OPL probe are no longer native app imports.

### Exclusive ownership contract

- The host records one owning app handle. The first valid `audio_open` when
  the card is free acquires it only if the device opens successfully. A
  failed open leaves the card free.
- While owned, another app's `audio_open` fails as busy without touching the
  device or the current stream. There is no stealing, preemption, mixing,
  or automatic handoff on a focus change.
- The owner controls the stream format, writes, pause, resume, and drain
  through the host API. Full control means exclusive use through that API;
  apps and decoder modules never access the hardware directly.
- Every audio entry point checks ownership, including `audio_ready`,
  `audio_write`, `audio_drain`, `audio_silence`, `audio_pause`,
  `audio_resume`, and `audio_close`. Non-owner calls cannot inspect or
  change the owner's stream; return a failure or not-ready result where
  the API has a return value, otherwise do nothing.
- Pause retains ownership. The owner releases with `audio_close`; the next
  app must request the free card explicitly. `audio_silence` currently
  closes the platform device, so it must also clear ownership. Reopening
  requires a fresh acquisition. No previous app resumes automatically.
- The host also closes the device and clears ownership when the owning app
  exits or unloads. Cleanup of a non-owner must not affect the owner.
- An owner changing format must close and acquire again. A repeated open
  without release fails without disturbing the current stream.
- CD audio stays on the drive and does not acquire the PCM device. Sound
  Mixer remains a host-backed level control, not a second playback owner.

The Linux host tests and native DOS Sound Player suite cover first acquisition,
busy rejection without interrupting playback, non-owner calls (especially
close and silence), pause retaining ownership, explicit release and retry,
failed-open recovery, and owner unload cleanup.

### Movie audio playback

The player asks the host for signed 16-bit mono or stereo PCM when a
supported track starts. It keeps the card through Pause, focus loss and
file-operation holds. Stop, close, replacement and the end of the track
release it. Seeking discards old samples and starts a fresh stream on
playback. A failed replacement leaves the current movie alone.

A busy or missing card, unsupported track or failed write leaves the
picture playing silently. There is no automatic retry while another
app has the card. Stop and play again to request it. Files without
audio never request the card.

The same FFmpeg demuxer reads video and audio. The decoder accepts MP2, MP3,
unsigned 8-bit PCM and signed 16-bit little-endian PCM at 8 to 48 kHz.
It interleaves samples and uses linear interpolation above 44.1 kHz to
stay within the SB16 rate limit. FLIC stays silent.

The PCM queue targets 250 ms with 4,096 extra frames for packet boundaries.
Some AVI files put more sound than this before the first picture. If reading
a picture fills the queue, it can grow once to one second of output plus
the same margin. Larger bursts fall back to silent video. The normal audio
read-ahead target stays at 250 ms. Read-ahead stops at 32 compressed video packets or after reaching 512 KiB. Each pull
reads at most 32 packets. The player requests 50 ms periods and uses the
actual size returned by the host. A separate 10 ms scheduled task feeds
up to six ready periods per pass. It retries pending writes, pads the
last period with silence and drains without blocking the UI. At video EOF
the final picture stays up for at most 50 additional 20 ms checks.

### Audio and video synchronization

The native host import `app_module_audio_position_ms` checks that the caller
owns PCM. It returns elapsed stream milliseconds or a negative value when
unavailable. The public SDK stays at ABI 1.1.

- DOS counts SB16 completion interrupts and interpolates inside the current
  period. The cursor cannot pass queued audio. Recovery adds only submitted
  periods before resetting the DMA ring. The silent guard does not count.
- Linux subtracts the ALSA device delay from the actual frames written.
- The decoder timestamps the first queued sample relative to the video
  stream origin. An explicit seek flushes both queues and removes preroll.
  MPEG seeks begin up to one second earlier to find a sequence header.
  A partial MP2 or MP3 packet can be skipped during that search.
- The player compares picture timestamps with the first sample timestamp
  plus elapsed PCM time. An early frame stays in the codec until due.
  At least one full frame late, the player can skip scaling and presenting
  it. When two or more intervals behind, the player can skip up to six
  successive pictures. After a skip the same callback can immediately
  check the next picture. It consumes up to four pictures, checking
  for audio space after each.
  It stops starting additional pictures after 20 ms. This frees packet
  space without requiring a trip through the UI for each skipped frame.
- Pause and operation holds suspend the clock checks. After an underrun the
  SB16 can require six periods before its clock moves again. Each accepted
  write resets the stall timer without advancing picture time. After
  500 ms without a write or clock advance, a ready device waiting for a
  decoded audio packet stays open. Timer deadlines let the player consume
  queued pictures until the demuxer can reach the next audio packet.
  A device that stops accepting output and stops advancing still falls
  back to silent playback. When the clock is unavailable or the soundtrack
  finishes, the player uses timer deadlines.

## Window

The window opens with a video port above the transport. The grow box
resizes the window and the zoom box toggles between enlarged and previous
window sizes.

```text
+----------------------------------+
| TITLE.AVI                     _ X|
+----------------------------------+
|                                  |
|          300 x 225 port          |
|                                  |
| =========O====================== |
| [ > ] [ square ]  Playing  0:12  |
|                          / 1:04  |
+----------------------------------+
```

The layout follows `src/apps/video/video.c`.

- Opening or replacing a movie uses Normal size. A 320 by 200 movie
  opens in a 340 by 301 window. The minimum window is 320 by 200.
  The slider follows the window width and the transport stays above
  the grow box. Half size, Normal and Double size fit the desktop
  below the menu bar and center small pictures on black.
- Nearest-neighbor scaling fits the entire frame in the port or screen,
  centered on black. Resizing reuses the current picture while paused.
- F4 toggles fullscreen. Esc restores the window. Fullscreen hides the
  transport and reveals the menu bar at the top edge. Active fullscreen
  playback inhibits the screen saver.
- Transport matches the sound row: position slider, Play/Pause
  (`play.png` / `pause.png`), Stop (`stop.png`), status in PC6x8, elapsed
  and total in PC8x8.
- Stop returns to the first frame and shows Stopped. Pause keeps the frame.
- The slider seeks when `video_seek` succeeds. A format that cannot seek
  leaves the thumb as a progress mark and a click does nothing.

While the window is front the bar is DF, File, Controls, Window, and Help.

- File offers Open (Ctrl+O), Close (Ctrl+W), Video information (Ctrl+I)
  and Playback statistics (Ctrl+T).
- Controls offers Play or Pause (Space), Stop (Ctrl+S), Half size (Ctrl+0),
  Normal (Ctrl+1), Double size (Ctrl+2) and Fullscreen (F4).
  The Play row reads Pause while a
  frame clock is running. A separator precedes the final checkable row,
  Always keep on playing.
- Video information opens the normal Info window for the file. The Video
  group shows resolution, length, video codec, audio codec and source FPS.
  Only the movie currently open in Video Player supplies these fields.
  Opening Info on another file does not load `FFMPEG.DXE`.

Help gets a Video Player topic with a Keyboard shortcuts table, linked from
General Shortcuts.

## Playback statistics

Ctrl+T opens or raises one modeless statistics window. It closes with the
movie and can be closed independently. Reset or Enter clears measurements
without seeking. A successful replacement starts a fresh measurement.
Pause and Stop preserve the counters.

- Late audio counts refills after the estimated end of queued PCM, excluding
  pauses. The SDK has no device cursor. Check the SB16 summary in the log
  for actual late refills and the ALSA summary for underruns.
- Source FPS comes from the stream. Drawn FPS samples the first paint of
  each new playback frame over roughly one second. Repaints, initial
  previews and frames decoded to seek do not contribute.
- Dropped frames include missed presentation deadlines and pending frames
  overwritten before painting. The percentage uses decoded playback frames.
  Average decode and port drawing times use the host millisecond clock.
- Memory uses the same units and precision as About. Playback statistics
  pairs PC8x8 labels with right-aligned PC6x8 values. DOS splits decoder
  allocations out of the player owner and adds the shared FFmpeg image
  once. Linux measures FFmpeg heap allocations separately and has no DXE.
  These figures exclude untracked library and operating system overhead.

## Color

The shipping mode is 640×480×4 (16 colors). Pictures already refuse that.

- Fewer than 256 colors: alert “Video needs 256 colors or more.” and do not
  open the file.
- 256 colors: 8-bit FLI, FLC, and FLX only. The frame palette is installed
  into the free color cells. MPEG, AVI, and QuickTime alert and ask for a
  15-bit or deeper mode. Quantizing those frames into 256 colors is a later
  choice, not the first one.
- 15-bit and deeper: every format in the list. The player supplies scaled
  RGBA rows or mapped palette colors to the UI toolkit for drawing.

Source frames wider than 800 pixels or taller than 600 pixels are rejected
in every screen mode. The alert names the file and shows both the source
dimensions and the 800×600 limit.
One frame buffer, allocated through the tracked platform block allocator and charged to the video
app. The DXE image stays under Finder and shared, same as the picture and
sound modules.

## Read from disc

File handling is the shared document service, the same one Picture Viewer
and the Sound Player use. The player calls `finder_document_prepare`
before decode. It does not invent a second copy path.

| Source | What prepare does |
| --- | --- |
| Local file | Reads the original. No temp copy. |
| Member of a ZIP | Extracts that member into Finder’s temp folder, then the player reads the copy. |
| Remote file, or a member of a remote ZIP | Downloads or extracts into that same temp folder. |

The temp folder is `fs_temp_directory`: `TEMP` or `TMP` when that is a
usable directory, otherwise a `TEMP` directory on a hard disk, otherwise
`TEMP` under the install directory, otherwise `C:\`. The ZIP copy is
`fs_zip_extract_temp`. The name is unique in that folder and keeps the
member’s extension, such as `.MPG`. A password-protected archive uses the
existing ZIP password prompt. A failed or cancelled extract deletes the
partial file and leaves the current video in place.

The window title is the original file or member name. The temp name stays
hidden. Close, a failed open, and replacing the current file call
`finder_document_release`, which deletes the temp file. The player does
not delete it itself.

After prepare, the movie is streamed. `video_open` reads the header of
the original or of that temp copy. Each `video_decode_frame` reads the
next packet from that file. Seek moves the file position. The extracted
member is not read into a second RAM buffer. The only image kept is the
one frame on screen. FFmpeg’s packet window is the read-ahead.

A test of a multi-megabyte file fails if the player’s allocation grows
with the file size. Header, one packet window, and one frame stay. A ZIP
test checks that the member appears in the temp folder while the window
is open and is gone after close.

Finder uses a single display buffer. The [audio clock](#audio-and-video-synchronization)
paces movies with sound. For silent playback a timer tick more than one
frame interval late resets the deadline and can skip a presentation.
MPEG-1 at 352×240 is the size to measure first.

FFmpeg decode uses the host stack. The MP3 module already faults when a
large stack frame meets a deep UI call. The wrapper keeps FFmpeg scratch off
that path if the DOS decode faults, using a heap block instead of a stack
temporary.

## Formats

Pin FFmpeg 5.1.4. That is the last release known to cross-compile with this
tree’s DJGPP gcc 12.2.0. A full DOS build of 6.x failed in March 2024 with
that same compiler. Official FFmpeg still documents `--target-os=ms-dos`.

Configure stays LGPL. Do not pass `--enable-gpl` or `--enable-nonfree`. The
published full DOS 5.1.4 script enables GPL; this build must not copy that
flag. Add the LGPL-2.1 notice to `LICENSE` and to both release archives.
The DXE is the relinkable form the LGPL expects.

```text
--enable-cross-compile --target-os=ms-dos --arch=i386 --cpu=i586
--disable-everything --disable-programs --disable-network --disable-doc
--disable-debug --disable-avdevice --disable-avfilter --disable-swresample
--disable-pthreads --disable-gpl
--enable-avcodec --enable-avformat --enable-avutil
--enable-protocol=file
--enable-demuxer=avi,mpegps,mpegvideo,mov,flic
--enable-decoder=mpeg1video,mpeg2video,cinepak,msvideo1,msrle,mjpeg,indeo3,mpeg4,flic
--enable-parser=mpegvideo,mpeg4video
```

No `libswscale`. The wrapper does the small set of conversions the screen
needs: YUV to RGB for the truecolor codecs, and palette indexes for FLIC.

| Extension | Container | First-version codecs | Association |
| --- | --- | --- | --- |
| `.mpg` `.mpeg` | MPEG program stream | MPEG-1 and MPEG-2 video | `VIDEO.APP` |
| `.m1v` | MPEG elementary stream | MPEG-1 video | `VIDEO.APP` |
| `.avi` | AVI | Cinepak (`CVID`), Microsoft Video 1 (`CRAM`/`MSVC`), Microsoft RLE, MJPEG, Indeo 3 (`IV31`/`IV32`), MPEG-4 Part 2 | `VIDEO.APP` |
| `.mov` | QuickTime | Cinepak, and the same AVI codecs when the `mov` demuxer exposes them | `VIDEO.APP` |
| `.fli` `.flc` `.flx` | Autodesk FLIC | `flic` decoder | `VIDEO.APP` |
| `.dat` | Often VideoCD MPEG-1, also a generic extension | Not opened by extension | No association for now |

In MPEG-1 program streams, a packet can carry several pictures with
only one presentation timestamp. On seekable files the decoder parses
the last 64 KiB to check the reported duration. It uses the final decode
timestamp, packet duration and picture reordering delay to extend a
short estimate. A longer soundtrack keeps its original duration. The
decoder rewinds before playback.

Raw MPEG-1 has no presentation timestamps. On open, the decoder reads
the stream once to count pictures and record sequence positions without
decoding each picture. It computes elapsed time and duration from the
picture number and frame rate. Stop and end of playback reuse the index.
Seeking starts at an earlier sequence header. Streams with widely spaced
headers can still exceed the 64-picture preview limit.

An AVI or QuickTime file whose codec was not built in fails `video_open`
with the usual unsupported-file alert. The extension claim is only a route.

### FLI, FLC, and FLX

FFmpeg 5.1 supports them. Confirmed in the 5.1 sources:

- Demuxer name `flic`, description “FLI/FLC/FLX animation”
  (`libavformat/flic.c`).
- Decoder name `flic` (`libavcodec/flicvideo.c`).
- Magic at file offset 4: `0xAF11` (FLI), `0xAF12` (FLC), `0xAF44` (DTA FLX).
  Width and height are the 16-bit values at offsets 8 and 10. The probe
  rejects a dimension above 4096.
- The demuxer does not register an extension string. Finder claims
  `.fli`, `.flc`, and `.flx` itself and still checks the magic.
- 8-bit Animator files decode to `AV_PIX_FMT_PAL8`. That is the common
  case and the one 256-color mode can show.
- Deeper FLX can be RGB555, RGB565, or BGR24. Those need a 15-bit or
  deeper screen, same as MPEG.
- Classic FLI and FLC have no audio. One game variant (X-COM) carries
  22050 Hz 8-bit PCM. The first version reports that audio and does not
  play it.
- Speed is in the header: FLI ticks at 70 Hz, FLC and FLX at 1000 Hz.
  `video_get_info` turns that into `fps`. A zero speed is 5, which is
  FFmpeg’s own fallback.

The wrapper keeps 8-bit FLIC indices and their 256-entry palette.
For other formats it converts to RGBA. The player scales visible rows
from the native-size frame using fixed-size strips for scratch space.

## Decoder contract

The DOS module exports one versioned table, `_video_api`. The loader checks
the version, table size and callback addresses before use. Linux links the
same table. Only `decoder.c` includes FFmpeg headers.

- `open` and `close` own the stream.
- `get_info` returns source dimensions, frame rate, duration in milliseconds,
  video and audio codec names, audio presence, PCM output rate and channel
  count, and the palette flag. The name describes the selected audio track
  or the first audio track if no decoder can play it.
- `audio_read` returns interleaved frames, zero at EOF or `VIDEO_AUDIO_WAIT`
  when the next picture must be consumed or read-ahead hit its budget.
  A null buffer disables audio while preserving queued pictures.
- `decode_frame` returns 1 for a frame, 0 at end or a negative error. It
  returns the picture timestamp while the decoder retains the frame.
- `render` converts the retained frame at source size and releases it. The
  caller allocates `video_frame_bytes(&info)` bytes. A null destination
  discards the frame. The buffer holds RGBA bytes for toolkit packing or
  palette indices and 256 colors for 8-bit FLIC.
- `seek` returns 0 on success and a negative result on failure.

`video_open` takes the prepared file. That is the original for a local
file, and the temp copy for a ZIP member or a remote file. The module
opens its own read handle on that path and closes it in `video_close`.
The player keeps the document until the window releases it, and does not
`fclose` that document. Logging goes through a callback the host
installs. The module does not print to stderr and does not call
`av_log`’s default writer.

Unresolved libc (`malloc`, `free`, `fopen`, math, `setjmp`) binds from
`FINDUI.EXE` the same way the picture and sound modules bind. The first
DOS link runs `dxe3gen --show-unres` and adds any missing host exports.
`setjmp` stays inside the module if the host `jmp_buf` layout is a risk.

`has_audio` reports track presence even for unsupported formats. A zero
output rate means there is no playable audio track.
See [Sound card](#sound-card).

## Outside the public SDK

The public SDK is `DfAppHostApiV1` in `sdk/finder_app.h` (ABI 1.1).
`VIDEO.APP` uses a `NativeABI=1` bound window, like Sound Player.
Its private UI callbacks use `UiWindow` and the toolkit in
`src/ui/finderui.h`, rather than the public `DfAppPaint` drawing interface.
Native exports are available to matching Finder builds; being exported in
`src/host/native_imports.h` does not make a function part of the public SDK.

These are the private functions used by the player. Use the
current toolkit wrappers below, not direct MGRX calls in app code.

| Functions outside the SDK | Use in the player / public SDK coverage |
| --- | --- |
| `ui_draw_scanline` | Draw a decoded frame row. The public SDK has no pixel blit or scanline API. Replaces the earlier `GrPutScanline` sketch. |
| `ui_window_toggle_fullscreen`, `ui_cursor_fullscreen_idle` | Toggle the bound window and hide the idle pointer in fullscreen. |
| `ui_fill_rect`, `ui_color_black`, `ui_color_white` | Fill the port and draw themed chrome. The public SDK has no arbitrary filled rectangle or color API. Replaces direct `GrFilledBox`, `GrBlack`, and `GrWhite` use. |
| `ui_get_color_mode`, `ui_color_pack_rgba`, `ui_color_pack_rgba16` | Query the native pixel layout and pack decoded colors. Public `display_info` reports depth and indexed mode, but does not expose pixel packing. Replaces direct `GrColorInfo` access. |
| `ui_palette_reserve`, `ui_palette_set`, `ui_palette_release` | Allocate, update, and release FLIC palette cells. No public SDK equivalent. Replaces `GrAllocCell`, `GrSetColor`, and `GrFreeCell`. |
| `ui_color_acquire`, `ui_color_release` | Acquire and release an individual color when needed. No public SDK equivalent. Replaces `GrAllocColor` and `GrFreeColor`. |
| `ui_now_ms` | Read the clock outside a scheduled callback. The SDK already supplies `DfAppWorkEvent.now_ms` and `due_ms` to `loop`; use those for scheduled frame timing. No direct `GrMsecTime` call is needed. |
| `ui_text_face`, `ui_text_measure` | Select `UI_FONT_PC6X8` for status and `UI_FONT_PC8X8` for time, and measure labels. Public `draw_text` offers UI/small fonts, but no text measurement or explicit PC8x8 face. Replaces raw `GrFont_*`, `GrFontStringWidth`, and `ui_text_font` use. |
| `ui_clip_push`, `ui_clip_pop` | Clip the status label before the time field. No public clip-stack API. |
| `ui_draw_glyph_button`, `ui_draw_play_glyph`, `ui_draw_pause_glyph`, `ui_draw_stop_glyph` | Shared transport buttons and their glyph callbacks. Public `draw_button` is a text button, not a glyph button. |
| `ui_play_glyph_w`, `ui_play_glyph_h`, `ui_pause_glyph_w`, `ui_pause_glyph_h`, `ui_stop_glyph_w`, `ui_stop_glyph_h` | Measure the shared transport glyphs. No public glyph metrics API. |
| `ui_draw_slider`, `ui_slider_value_at`, `ui_slider_key`, `ui_draw_focus_outline` | Bound-window transport slider, keyboard handling, and focus. Public `draw_slider`, `slider_value`, and `draw_focus` cover drawing and pointer value conversion; there is no public slider keyboard helper. |
| `ui_in_rect`, `ui_input_tab_direction`, `ui_focus_next` | Toolkit hit testing and focus traversal for the bound window. Public events expose input, but these helpers are private. |
| `app_window_create`, `ui_get`, `ui_window_set_frame`, `ui_window_raise`, `ui_invalidate_window`, `ui_window_front`, `ui_window_content_rect`, `ui_window_destroy` | Create and manage the bound window and its geometry. Public `window_create`, `window_raise`, `window_close`, `window_invalidate`, and `window_focused` cover ordinary SDK windows, not direct `UiWindow` access or frame mutation. |
| `ui_window_set_input`, `ui_window_set_key_input` | Register toolkit input and key-capture callbacks. SDK windows instead receive `DfAppApiV1.event` callbacks. |
| `app_module_bind_window`, `app_module_set_bound_close`, `app_module_set_bound_hooks`, `app_module_set_bound_documents`, `app_module_window_id` | Bind private window lifetime, hooks, and document association to the app host. No public bound-window interface. |
| `app_module_schedule_id`, `app_module_cancel_id` | Schedule work by the private module ID. Public apps use `schedule_work` and `cancel_work` with their app handle. |
| `app_module_set_bound_menus`, `menu_add_item`, `menu_add_sep`, `ui_menu_invalidate_open` | Register and update the bound window's File and Controls menus. Public `menu_item` registers SDK menu items; it does not expose these native menu callbacks. |
| `app_activity_listen`, `app_activity_silence` | Register and remove private hold/release listeners as Sound Player does. The public equivalent is `activity_register` / `activity_unregister` plus activity events. |
| `ui_error`, `app_info_show` | Native error alert and Finder Get Info. Public `dialog_request` can request an alert; there is no public Get Info entry point. |
| `finder_document_open`, `finder_document_prepare`, `finder_document_read_path`, `finder_document_reader_file` | Open by logical path, prepare a source, obtain its prepared path for `video_open`, or borrow a native `FILE *`. None is exposed by the public document API. The path-based decoder needs `finder_document_read_path`; it does not need a borrowed `FILE *`. |
| `finder_document_info`, `finder_document_retain`, `finder_document_open_read`, `finder_document_close`, `finder_document_release` | Native document operations used by existing bound apps. Public `document_info`, `document_retain`, `document_open_read`, `document_close`, and `document_release` already cover these operations through app-owned handles. |
| `plat_mem_block_realloc`, `plat_block_free` | Releasable frame storage charged to the app. No public SDK byte-block allocation API. |
| `video_acquire_api`, `video_release`, `video_publish`, `video_memory` | Private host imports for the module lifetime, memory breakdown and active movie metadata. Private video ABI 7 uses a variable-size `VideoFrame` and returns source dimensions on oversized opens. Deploy the matching host, player and decoder together. |

The bundle build audits its imports against `src/host/native_imports.h`.
The decoder has its own allowlist in `src/host/video_exports.h`.

The earlier MGRX names elsewhere in this drilldown describe the underlying
rendering operations. The player implementation must use the toolkit
wrappers above, keeping MGRX calls out of `src/apps/`.

Public SDK capabilities already available include `dialog_request` for
Open and alerts, `log_line`, `display_info` and display event subscription,
`window_set_help_topic`, scheduling, document byte reads and seeks, and
activity notifications. Do not list these as missing SDK features merely
because existing bound apps use private equivalents. The SDK's document
readers do not expose a prepared filesystem path or a `FILE *`; that is the
gap for the decoder's current path-based `video_open` contract.

`audio_open`, `audio_close`, `audio_ready`, `audio_write`, `audio_drain`,
`audio_silence`, `audio_pause`, and `audio_resume` are already public SDK
functions. The exclusive ownership rules in [Sound card](#sound-card) are
implemented behind that API, not missing SDK entry points.
The player and decoder must not call `plat_audio_*` directly.

The decoder module calls none of the UI or app-binding functions above.
It exports `_video_api` and resolves its required libc functions from
`FINDUI.EXE`. Native decoder imports are separate from the public app SDK.

## Associations and the icon

New catalog name `movie`, one large and one small EGA icon, listed in
`gfx/icons/icons.txt` and shown in the UI gallery in the same change.

Factory claims, icon `movie` for each:

`MPG`, `MPEG`, `M1V`, `AVI`, `MOV`, `FLI`, `FLC`, `FLX`

`.dat` has no association. VideoCD files are often `AVSEQ01.DAT`, and
unrelated files use `.dat`. It is not a factory claim, not an
`Extensions` entry, and not an Open With route in this version.

Kind strings for icons and Info, without loading the module:

- MPEG video
- AVI movie
- QuickTime movie
- FLIC animation

## Memory and the first measurement

The DJGPP 12.2.0 test build of FFmpeg 5.1.4 produced an 814,785-byte
`FFMPEG.DXE`. Its loaded image used 1,069,056 bytes of independent DPMI
pages. The following peaks include those pages in a 32 MiB DOSBox-X guest.

| Fixture | Peak direct DPMI bytes |
| --- | ---: |
| MPEG-1 320x240 | 2,760,704 |
| MPEG-1 352x240, with or without MP2 audio | 2,797,568 |
| Cinepak AVI 320x240 | 2,772,992 |
| FLI 320x200, 8 and 512 frames | 2,469,888 |
| FLI 640x480 | 2,961,408 |

These figures cover sampled independent blocks. Finder, the rest of the
DOS heap and final display conversion need their own budget. No codec
trimming was required for the probe. Recheck memory in the player.

## First decoder probe

`make test-video` builds a standalone
silent Linux test against pinned FFmpeg 5.1.4. It does not open Finder or
use the sound card. This is an isolated decoder check. Run `make test-video-app` and
`make test-video-app-dos` for the integrated player.

The probe covers real MPEG-1, Cinepak AVI, and generated FLI files, decoded
frame hashes and timestamps, ignored audio, size limits, repeated cleanup,
failure recovery, and a long-file allocation bound. Its native decoded
planes are checked separately from player display conversion. See
[probe instructions and limits](../../../tests/video/README.md).
Linux results are written to `build/video-probe/results.json`.

`make test-video-dos` runs the same decoder core through Finder's DXE
loader in a separate test host. The test-only export is `_video_probe_api`.
The import audit and three load/unload cycles passed. All module pages
returned on unload. Run `make test-group GROUP=video` for both platforms
and `make test-report` for DOS artifacts.

## Audio decoding prototype

The standalone [audio probe](../../../tests/video/README.md#audio-track-probe)
decodes MP2 in MPEG and PCM in AVI into signed 16-bit interleaved samples.
It keeps the source sample rate and supports mono or stereo. Run
`make test-group GROUP=video-audio` for the Linux and native DOS checks.
The standalone probe builds its own audio-only FFmpeg configuration.

Measurements on 2026-12-22 include file open, stream discovery, decoding,
sample conversion, hashing and cleanup. DOSBox-X used automatic core
selection and maximum cycles. Peak memory is tracked allocation size.

| Source | Linux CPU time | DOSBox-X elapsed | DOS peak bytes |
| --- | ---: | ---: | ---: |
| 0.496 s MP2 mono, 44.1 kHz, first open | 1.94 ms | 569 ms | 206,539 |
| Same MP2, reopened | 0.97 ms | 97 ms | 206,539 |
| 10.008 s MP2 stereo, 48 kHz, separate demo | 18.53 ms | 1,284 ms | 388,850 |
| 1 s PCM signed 16-bit stereo, 44.1 kHz | 0.68 ms | 91 ms | 66,467 |
| 20 s PCM signed 16-bit stereo, 44.1 kHz | 9.45 ms | 969 ms | 76,268 |

The stereo MP2 demo produced 480,384 samples per channel. Its 1,921,536
PCM bytes matched an independent FFmpeg decode on Linux and DOS.
In the 86Box Pentium II run the first MP2 took 104 ms and stereo MP2
took 710 ms. The mono and stereo one-second PCM clips took 16 ms and
32 ms. All four hashes matched with no tracked allocation or handle
growth. Those timings exclude video decoding, drawing and device output.

## Build order and verification

1. Done. The host enforces exclusive playback. Linux and native DOS tests
   cover contention, release and recovery.
2. Done. Fetch and pin FFmpeg 5.1.4. Linux static libraries and a headless silent
   decode of MPEG-1, Cinepak AVI, and FLI. Checksum a few pixels and the
   reported size. Assert the allocation does not grow with the file size.
   No MGRX and no sound device.
3. Done. DOS `FFMPEG.DXE`, unresolved-symbol audit, the same three files under
   DOSBox, then size and DPMI. Trim Indeo 3 and MPEG-4 only if that
   measurement says to.
4. Done. `VIDEO.APP`: window, singleton, menus, color rules, associations, the
   `movie` icon, gallery, Help. Player tests capture PCM at a simulated device.
5. Build and group checks passed. `make linux`, `make dos`, and the new headless groups plus the app,
   association, help, and memory groups those files touch.

The installer, `scripts/run-dosbox.sh`, and `scripts/release.py` include
`VIDEO.APP` and `MODULES/VID/FFMPEG.DXE` with the app integration. Hello World
stays out of the release.

The integrated player tests run on the Linux memory display and in DOSBox-X. They cover MPEG with MP2, PCM in AVI, Cinepak AVI, FLI,
focus and file-operation holds, seeking, end of file, replacement, a ZIP
member, a simulated remote download and cleanup. The CD regression plays
an MPEG from a removable volume, closes the player, unloads its image and
reopens the same folder with a live Info window. The DOS run also checks
missing images, 256-color FLIC and 16-color rejection. See the
[codec compatibility checklist](compatibility.md) for decoder results,
known timing issues and live playback checks. Real hardware speed remains
unmeasured.

### Playback checks

Run `make run-dosbox ARGS=--log` and preserve `dosroot/C/FINDER.LOG`
before restarting. The `video open` entry gives the file, dimensions
and elapsed time on success or the reason for failure. The log also
records decoder errors and failures to schedule playback or rewind.
Use **File > Playback statistics** (Ctrl+T) for frame timing,
dropped frames, late audio and memory usage. Deploy `FINDUI.EXE`,
`APPS/VIDEO.APP` and `MODULES/VID/FFMPEG.DXE` together. The host now
exports `cbrt` for the decoder. Always start `FINDER.EXE`.

On 86Box, play an MPEG with MP2 and an AVI with PCM. Listen through
pause, resume and seek. Check that Stop frees the card for Sound Player.
With Sound Player paused and holding the card, open the movie again.
It should play silently and leave Sound Player able to resume. Check
the SB16 summary after closing the movie.

FLIC supplies dimensions and timing in its header, so the player skips
stream analysis for that demuxer. This avoids decoding a frame before
checking the size limit. The player regression test stalls the animation
clock during open and checks that playback advances after recovery.

The FLIC demuxer seeks back to the first frame. To reconstruct later
pictures and palettes, the player processes up to eight frames per
scheduled callback until it reaches the requested time. The previous
picture stays visible during the seek. A file operation suspends the work.
Losing focus suspends it when background playback is off. Stop, close, replacement and another seek
cancel the pending preview. Other formats retain the 64-picture limit.

In a 16-bit RAM backbuffer the toolkit packs RGBA rows directly into the
clipped destination. Other direct-color targets use MGRX scanlines.
Indexed movie frames keep their palette lookup. This drawing helper is
a private host import, so update `FINDUI.EXE` and `APPS/VIDEO.APP/MAIN.APP`
together.

### DOS keyboard regression

In DOSBox Staging 0.83.1 a trace showed the real-mode INT 15h vector
changing from `F000:11C0` to `F010:11C0` during `avformat_open_input`.
The changed vector points to the BIOS reboot handler in that session.
The native video app test compares INT 15h before and after opening a
movie because the initial address depends on the BIOS and installed hooks.

The DOS FFmpeg build uses `O_NOINHERIT` at open and disables the redundant
`fcntl(F_SETFD, FD_CLOEXEC)` call. DJGPP can implement this operation by
writing directly to the DOS system file table. The decoder import audit
rejects `_fcntl`. Deploy the rebuilt `MODULES/VID/FFMPEG.DXE` with
`FINDUI.EXE`, since the host no longer supplies this import.

For a manual check, open a movie, press Space twice and use Ctrl+T.
Confirm that the statistics update during playback. Close both windows
and verify that Finder still responds to keyboard and mouse input.
Manual playback checks passed on DOSBox Staging, DOSBox-X and 86Box
on 2026-12-22.

### Playback timing

Between frames the DOS host polls for input, even when the next frame
is already due. For a deadline already reached, `ui_wait_event` checks
the event queue and input devices once and skips the idle yield. Future
deadlines keep the bounded DPMI yield loop. The native player test checks
both paths and guards against INT 15h/AH=86h waits. Build `FINDUI.EXE`
with the MGRX input patch in `scripts/patch-mgrx.sh` and deploy it with
the matching `APPS/VIDEO.APP/MAIN.APP`.

The menu clock shares one wall-clock sample between wake scheduling and
refresh until the next second. Keyboard and overlay deadlines are still
checked on each pass. The player uses its own PCM and frame clocks.

Menu blinks and window animations also run on the playback thread.
They use `plat_pause_ms` to avoid the same BIOS wait in DOS `GrSleep`.
Each blink phase checks elapsed time so a single slow yield can finish
the phase without delaying the menu command for extra slices.

The `video: sync` log entry records the last sampled PCM position, early
frame waits, skipped pictures and peak lateness before rendering. A wait
can recur for the same picture. Compare with the SB16 summary for device
underruns. The player checks for space to refill PCM after consuming a
picture and before Finder paints the window.

The `video: totals` line summarizes work during the open PCM stream.
`decode` covers fetching and decoding pictures, `convert` covers scaling
and conversion or discarding a picture, and `port` covers drawing into
the backbuffer. `audio` measures time spent feeding the device, including
reading interleaved packets. An audio read wait means that the decoder
hit its read-ahead budget before it had a full period. These times exclude
the final VESA screen transfer and other work in Finder's event loop.

The `video: redraws` summary splits a requested redraw into the time to
reach the movie paint callback and the time from there to the next player
work callback. The second interval includes the port drawing time above,
other UI painting, the screen transfer and any event wait. These are elapsed
intervals and overlap the individual timings.

Ordinary playback invalidates the displayed picture inside the letterbox.
The slider updates when the thumb changes pixel position. The clock
updates when the displayed second changes, including during seeks.
Focus, button and status changes invalidate their own controls. Moving
or uncovering the window repaints the exposed parts from current state.

With logging enabled, `video: Finder paint` reports cumulative backbuffer
painting time, time inside the screen copy (`GrBitBlt`), copy count and
pixels copied by Finder during the PCM stream. This includes other
Finder windows and overlays. The transfer timer excludes cursor blocking
and outline handling. The `video: picture only` line counts paint callbacks
for picture-only clips and full content, plus individual control draws.
Partial exposures may involve several callbacks per picture. Use
`video: redraws` for playback rate. Port and control drawing times are
part of Finder paint time during normal playback.

With `--log`, the `video: loop` entry summarizes main-loop phases during
the PCM stream. Setup includes collecting closed windows and computing
deadlines. Polls include immediate reads and reads already due. Waits
started before their deadlines and can include intentional idle time.
Input includes event dispatch, menu and scroll handling. Work includes
scheduled callbacks such as audio delivery and video decoding. Idle covers
the remaining app ticks and idle hooks. Frame includes painting and screen
transfer. Clock includes the menu clock, caret and meter refresh. The
more detailed video and drawing timers overlap these totals. A phase is
counted when it finishes, so opening and closing passes can be partial.
The separate app test harness does not run Finder's main loop.

For a performance comparison play the same clip without pausing or seeking.
Compare elapsed time, dropped pictures and SB16 late refills. Check pause,
resume and seek separately.

## Decisions

- First tests are silent. No `audio_open` in that slice.
- Hardware access belongs to the host. Establish that boundary first. The
  first app to acquire the card has exclusive playback control until release;
  other apps receive busy. No mixing or automatic handoff. Both players use
  the same host API.
- Same document handoff as Picture Viewer and the Sound Player. A ZIP
  member is copied into the temp folder, then streamed. One frame buffer,
  no second copy of the file in memory.
- No `.dat` association.
- Full codec list above, with Indeo 3 and MPEG-4 removable after the DOS
  size measurement.
- No factory pin and no remembered window.
- 256-color mode plays 8-bit FLIC only.
