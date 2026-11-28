# Sound

Sound plays WAV, MP3, MIDI, and tracker modules (MOD, S3M, and XM).
Open one from a folder or a zip. Closing the window shrinks it back to
that icon. When the folder is already closed, it shrinks to the closest
open folder window, or to the drive icon on the desktop.
The window title is the file name; this is separate from the
[CD player](cd.md), which controls a disc in a drive.

## Playback controls
Use Tab or Shift+Tab to move among the available player controls.
Enter or Space activates a focused button. On the position slider,
Left and Right seek five seconds, and Home and End seek to the bounds.
When this window is in front, the menu bar shows **File** and **Controls**
in place of the Finder menus, the same way a picture window shows File and
Image. **Controls** holds the player commands.

- **Play** or **Pause** (Space), and the Play/Pause button, start playback,
  pause it, or resume from the pause point. The menu row reads Pause while
  the file is playing, and Play while it is paused or stopped.
- **Stop** (Ctrl+S), and the Stop button, end playback and return to the
  beginning.
- Drag the position slider to seek within the file.

**File > Open** (Ctrl+O) chooses another sound. It starts in the folder
that contains the current file, and that file is a name in the list.
A name that is not a sound is refused, and the file already open stays. **File > Close** is Ctrl+W.
**File > Sound information** (Ctrl+I) opens [Info](info.md) for this file.
The [CD player](cd.md) keeps the Finder menus.

The status line distinguishes playing, paused, and stopped. The elapsed
and total times show your position. Opening another sound replaces the
current sound in the same window and starts the new file.

A tracker module plays once and then stops. There is no loop button.
WAV, MP3, and tracker modules use the PCM level. MIDI uses the MIDI
level.

## Playback while you work
By default, a playing file pauses when its window loses focus and resumes
when it comes to the front. In [Settings](settings.md), General > Performance,
enable **Continue playing out of focus** to keep it playing in the background.
A file you paused yourself remains paused.

Copy, Move, and Delete temporarily pause file playback until the operation
ends. Search pauses a playing file during its walk and then resumes it.
This differs from audio CD behavior, where the drive plays the disc.

## Volume and playback problems
Use [Sound mixer](mixer.md) for Master, PCM, and MIDI levels and mute.
Check both the relevant channel and Master when playback is silent.
A file that cannot be decoded shows an error with a reason. Opening sound
from a protected zip can also need the archive password.

Close with the close box to stop playback and release the file. Files read
from a zip use a temporary copy; playing them does not update the archive.
See [Folders](folder.md) for extraction and copying.

## File information
Select the file and choose **File > Get Info** or press **Ctrl+I**.
WAV and MP3 show the format, rate, channels, and length. MIDI shows the
format, the track count, the time division, and the length. MOD, S3M,
and XM show the format, the channel count, the sample or instrument
count, and the title stored in the file. Info does not play the file.
The length of a MIDI file is read from its events without playing the
notes. A module's playing time is the length on this window. See
[Info](info.md).
