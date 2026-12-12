# Sound mixer

Choose **DF > Sound mixer** when it is pinned, or find it under
**DF > Applications**. The mixer adjusts Master, PCM, MIDI, and CD levels.
The mixer is a separate window from the [Sound](sound.md) and
[CD player](cd.md) transport controls. Changing a level does not start,
pause, or seek playback.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Left or Right | Switch channels. |
| Up or Down on a slider | Raise or lower the channel level. |
| Home or End on a slider | Set the channel to minimum or maximum. |
| Space | Toggle mute for the current channel. |
| Esc | Close the mixer and save its levels and mute settings. |

See [General Shortcuts](shortcuts.md) for shared keys.

## Levels and mute
Each column has a vertical volume slider and a **Mute** checkbox. Move
the slider upward for a higher level and downward for a lower level.
Master controls overall output; the other columns control their respective
sources. A muted Master can silence a source even when its own slider is up.

Mute temporarily silences a channel while remembering its level. Clear
Mute to restore it. Level changes apply immediately. Finder writes the
settings when the Sound mixer window is closed. Quitting DOS Finder
also writes them when a change has not been saved yet.

## If playback is silent
Check both Master and the source channel. WAV, MP3, and tracker modules
(MOD, S3M, and XM) use PCM; MIDI has its own level. A playing file can
also be paused because its window lost
focus: [Settings](settings.md) controls background file playback.

Hardware and platform support affect which outputs can be controlled.
An unavailable device or a failed level change is reported with an alert;
turning a slider up cannot add missing audio hardware or a CD audio connection.

Close the window with the close box to keep the levels and
mute settings. Quit to DOS keeps unsaved mixer levels too. Playback
stays with the Sound or CD player window.
