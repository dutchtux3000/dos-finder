# Video Player

Choose **DF > Applications > Video Player** and pick a movie, or open a
movie from a folder or with **Open With**. Opening another movie replaces
the one in the window.

By default, switching to another app pauses the movie until you return.
Choose **Controls > Always keep on playing** to keep both picture and
sound playing while you use other windows. Choose it again to turn it
off. Video Player saves this choice separately from Sound Player.

Dialogs and file operations still pause playback until they finish.
A movie you paused yourself stays paused.

Video Player can play MP2 sound in MPEG movies and 8-bit or 16-bit PCM
sound in AVI movies. If the track is unsupported or the sound card is
busy or unavailable, the movie continues with **Playing silently**.
Pausing keeps the sound card. Stop or close the player to release it.
If Sound Player has the card, stop it, then stop and restart the movie
to try again. The picture follows the sound. If the computer falls
behind, the player may skip pictures to catch up.

Use a 15-bit or deeper display for MPEG, AVI and QuickTime. Only 8-bit
FLI, FLC and FLX animations play in 256 colors. Video needs at least 256
colors. The largest supported frame is 640 by 480. Some AVI and QuickTime
codecs are unavailable.

Opening a large M1V file can take longer because Video Player reads
the file once to find its length.

Drag the slider to seek when the movie supports it. For FLI, FLC and
FLX files, the previous picture stays visible while Video Player reads
the frames leading up to the new position. Stop cancels the seek and
returns to the first frame. Video Player does not reopen with saved
windows.

Choose **File > Video information** (Ctrl+I) to see the resolution,
length, video codec, audio codec and source FPS in [Info](info.md).
The source FPS is the frame rate stored in the movie. Use Ctrl+T to
check how many frames the player draws each second.

## Resize and fullscreen

Drag the lower-right corner to resize the window. Click the zoom box
in the title bar to enlarge the window, then click it again to restore
its size. The picture keeps its proportions. Black bars fill any space
above and below it or at the sides.

Choose **Controls > Fullscreen** or press F4 to fill the screen and hide
the player controls. Move the pointer to the top edge to show the menu
bar. Press Space to pause or resume. F4 or Esc returns to the previous
window size. A paused movie stays paused when you change views.

## Playback statistics

Choose **Controls > Playback statistics** to compare the source frame rate
with the frames drawn each second. Playback continues while you look at
the numbers. The window shows dropped frames, average decode and drawing
times, and memory used by the player, decoder and shared module.
**Late audio** counts times when the player estimates that the sound
card ran out of samples before it could send more.

Choose **Reset** or press Enter in this window to start measuring again
without moving the movie. Opening a new movie also resets the counters.
Closing the player closes both windows.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| Space | Play or pause. |
| F4 | Toggle fullscreen. |
| Esc in fullscreen | Return to the player window. |
| Ctrl+S | Stop. |
| Ctrl+T | Show playback statistics. |
| Enter | Reset measurements in Playback statistics. |
| Ctrl+O | Open a movie. |
| Ctrl+I | Show video information. |
| Ctrl+W | Close the window. |

See [General Shortcuts](shortcuts.md).
