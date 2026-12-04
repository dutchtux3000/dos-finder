# Sound mixer

The window is `src/apps/mixer/mixer.c`. Levels are `src/apps/sound/volume.c`.

DF → Sound mixer opens or raises one centered `UI_WK_DIALOG`, titled Sound
mixer. It is 240 px wide. The height is `UI_FRAME * 2 + UI_TITLEBAR_H + 188`.
It has a close box, no grow, and no zoom. Session restore skips it.

Four vertical sliders run left to right: Master, PCM, MIDI, CD. Their centers
sit at the centers of four equal content columns. Tracks start 12 px below
the content top and are 120 px tall, with a 20 px wide hit area. The track is
one vertical black line. A white, black-bordered 16×11 thumb rotates the
Sound position thumb. `ty = y + (31 - level) * (track_height - 11) / 31`.
Quiet is at the bottom; full is at the top. PC8x8 channel labels are centered
under each slider, 12 px below its track. Vertical black dividers separate
each adjacent pair of channels and extend alongside the tracks and labels.

The active slider uses the shared dotted focus outline around its track.
The outline appears only while Sound mixer is front. Mouse press and vertical drag snap
to 0..31 and apply each level immediately. Release logs that channel and
leaves `FINDER.INI` unchanged. Left and Right move the ring between channels;
Up raises the level and Down lowers it. Home sets 0 and End sets 31. Each
keyboard adjustment logs the channel and leaves the file unchanged.
A 12×12 Mute checkbox sits beneath each channel label, centered with its
PC8x14 label and a 6 px gap. Its top is 32 px below the track bottom. Clicking
the box or label toggles on release; releasing outside cancels. Tab and
Shift+Tab walk each slider and its checkbox. Space toggles the current
channel's mute, and Return toggles a focused checkbox. Left/Right select a
channel while preserving whether the ring is on its slider or checkbox.
Up/Down and Home/End change only a focused slider.

Muting keeps the selected slider level. A slider can change while muted;
unmuting restores the newly selected level. Mute toggles apply at once and
are written with the levels when the window closes. Quitting DOS Finder
writes them when a level or mute change has not been saved yet. `mutemaster`,
`mutepcm`, `mutemidi`, and `mutecd` default to 0 in `FINDER.INI`. Saved levels
and mute flags apply before the first playback. There is no OK button. Escape
and the close box write `FINDER.INI` and keep the current levels. A failed save uses
“Cannot save Finder settings.” once until a successful save or a new Sound
mixer window. The window still closes. Playback continues while Sound mixer
is front.

See [DESIGN.md](../DESIGN.md) for platform volume routing and persistence.
