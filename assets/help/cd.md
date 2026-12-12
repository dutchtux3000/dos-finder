# CD player

The CD player controls audio tracks in a CD-ROM drive. Choose **DF > CD-Player**
when it is pinned, or find it under **DF > Applications**. You can also open
a track in an audio CD [folder](folder.md). The drive plays the disc. Use
the [Sound](sound.md) player for audio files.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Space on the slider | Play or pause the track. |
| Ctrl+S | Stop and return to the beginning of the track. |
| Ctrl+Left | Select and play the previous track. |
| Ctrl+Right | Select and play the next track. |
| Left or Right on slider | Seek backward or forward five seconds. |
| Home or End on slider | Seek to the beginning or end of the track. |

See [General Shortcuts](shortcuts.md) for shared keys.

## Menus
While the CD player is the front window, the menu bar is DF, File,
Controls, Tracks, Window, and Help.

**File > Open** lists the CD-ROM drives. The loaded drive is checked.
Choosing a drive loads that disc. An empty list shows one disabled row,
Empty. Open has no shortcut.

**File > Track information** opens [Info](info.md) for the current track. With no track
selected, that command does nothing and beeps.

**Controls** matches the buttons:

- **Play** or **Pause**. The row reads Pause while a track is
  playing, and Play while it is paused or stopped.
- **Stop** returns to the beginning of the current track.
- **Previous** and **Next** select and play the
  adjacent track.

Play and Stop are disabled when no playable track is selected. Previous
is disabled at the first track, and Next at the last.

**Tracks** lists every playable track on the selected drive. The current
track is checked. Choosing a track plays it from the beginning. An empty
list shows one disabled row, Empty. A long list scrolls.

A disc keeps playing when the window is not front. The file-player
background option does not change that.

## Choosing a disc and track
The smaller list chooses the CD-ROM drive, and the wider list chooses a
track. Click a selector, then choose a row. The open drive list widens to
show the full drive labels. A long list can extend outside the window;
clicking outside the list closes it.

An empty drive or track selector is dotted and does nothing when clicked.
Play/Pause and Stop are also unavailable when no playable track is selected.
Use an audio disc, not just a data CD, and check the selected drive.

## Transport controls
- **Play/Pause** starts the track or pauses and resumes it.
- **Stop** returns to the beginning of the current track.
- The position slider seeks within the track.
- **Previous** and **Next** select and play the adjacent track.

Previous is dotted at the first track and Next at the last. Choosing a
track starts it from its beginning. When a playing track ends, the next
track starts if there is one. The last track returns to its beginning and
shows Stopped; the list does not wrap to the first track.

## While other work is running
A disc continues playing when its window loses focus, during dialogs and
the screensaver, and during Search, Move, or Delete. Copying from the same disc temporarily
pauses it so the drive can be read. A disc already paused stays paused.
Track information, and opening the disc folder again, use the table of
contents already read while the disc is playing or paused. They do not
search the disc for that name, so the current track keeps playing.
The file-player background option in [Settings](settings.md) does not
change these rules.

The [Sound mixer](mixer.md) has Master and CD controls. The actual audio
connection and drive support still determine whether disc audio is audible.
Audio tracks are not files: Finder does not copy or rename them as files.
Close the player with its close box to stop disc playback.
