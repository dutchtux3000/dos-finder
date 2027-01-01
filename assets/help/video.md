# Video Player

Choose **File > Open** (Ctrl+O) to pick a movie. Opening a new movie
replaces the current one. Each movie opens at **Normal** size, scaled
down if needed to fit the screen.

## Playback

Press Space to pause or resume. The picture follows the sound. If
the computer falls behind, the player may skip frames to catch up.

Drag the slider to seek when the movie supports it. For FLI, FLC and
FLX files, the previous picture stays visible while the player reads
the frames leading up to the new position. Stop cancels the seek and
returns to the first frame.

Large M1V files can take longer to open because the player reads
the file once to find its length.

By default, playback pauses when you switch to another window and
resumes when you return. Choose **Controls > Always keep on playing**
to keep the picture and sound playing in the background. The player
remembers this choice. Dialogs and file operations still pause playback
until they finish. A movie you paused yourself stays paused.

## Resize and fullscreen

Choose **Half size**, **Normal** or **Double size** from **Controls**.
Normal shows the movie at its original size. The window adjusts to the
picture and keeps the controls visible. Small pictures are centered.
If the picture is too large, it scales down to fit the desktop.
Choosing a size in fullscreen returns to the player window.

Drag the lower-right corner to resize the window. Click the zoom box
in the title bar to enlarge the window, then click it again to restore
its size. The picture keeps its proportions. Black bars fill any space
above and below it or at the sides.

Choose **Controls > Fullscreen** or press F4 to fill the screen and hide
the player controls. Move the pointer to the top edge to show the menu
bar. Press Space to pause or resume. F4 or Esc returns to the previous
window size. A paused movie stays paused when you change views.

## Playback statistics

Choose **File > Playback statistics** to compare the source frame rate
with the frames drawn each second. Playback continues while you look at
the numbers. The window shows dropped frames, average decode and drawing
times, and memory used by the player, decoder and shared module.
**Late audio** counts times when the player estimates that the sound
card ran out of samples before it could send more.

Choose **Reset** or press Enter in this window to start measuring again
without moving the movie. Opening a new movie also resets the counters.
Closing the player closes both windows.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Space | Play or pause. |
| Ctrl+0 | Half size. |
| Ctrl+1 | Normal size. |
| Ctrl+2 | Double size. |
| F4 | Toggle fullscreen. |
| Esc in fullscreen | Return to the player window. |
| Ctrl+S | Stop. |
| Ctrl+T | Show playback statistics. |
| Enter | Reset measurements in Playback statistics. |
| Ctrl+O | Open a movie. |
| Ctrl+I | Show video information. |
| Ctrl+W | Close the window. |

See [General Shortcuts](shortcuts.md).

## Supported containers and file types

| Format | File extensions |
| --- | --- |
| MPEG program stream | .MPG, .MPEG |
| MPEG-1 video stream (video only) | .M1V |
| AVI | .AVI |
| QuickTime | .MOV |
| Autodesk FLIC animation | .FLI, .FLC, .FLX |

A container holds the video and sound tracks. Each track uses a codec
to store the picture or sound. Two AVI files can use different codecs,
so one may play even if the other does not.

Choose **File > Video information** (Ctrl+I) to check the open movie's
codecs, resolution, length and source frame rate.

## Supported video codecs

- MPEG-1 Video
- MPEG-2 Video
- MPEG-4 Part 2
- H.263
- Cinepak
- Microsoft Video 1
- Microsoft RLE
- Motion JPEG (MJPEG)
- Intel Indeo 3
- Autodesk FLIC

The maximum video resolution is **800 x 600 pixels** on every screen.
If a movie exceeds this limit, the alert shows its resolution and the
maximum. Choosing Half size only changes the display size.

Use 15-bit color or higher for MPEG, AVI and QuickTime. In 256 colors,
only 8-bit FLI, FLC and FLX animations play. Video playback requires
at least 256 colors.

## Supported audio codecs

- MPEG Audio Layer II (MP2)
- MPEG Audio Layer III (MP3)
- Unsigned 8-bit PCM
- Signed 16-bit little-endian PCM

Sound tracks can be mono or stereo, from 8,000 to 48,000 Hz.
FLIC animations play without sound.

If the audio codec is unsupported or the sound card is busy or
unavailable, the picture continues with **Playing silently**.
Pausing keeps the sound card in use. Stop or close the movie to
release it. To retry sound, press Stop and then Play.
