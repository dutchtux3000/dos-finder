# Sound

Sound plays WAV, MP3, MIDI, and tracker modules (MOD, S3M, and XM).
Open one from a folder or a zip. Closing the window shrinks it back to
that icon. When the folder is already closed, it shrinks to the closest
open folder window, or to the drive icon on the desktop.
The window title is the file name; this is separate from the
[CD player](cd.md), which controls a disc in a drive.

## Playback controls
- **Play/Pause** starts playback, pauses it, or resumes from the pause point.
- **Stop** ends playback and returns to the beginning.
- Drag the position slider to seek within the file.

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
