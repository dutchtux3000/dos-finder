# Info

Modeless window in `src/shell/info.c`. File → Get Info (Ctrl+I), File → Image information on a picture, File → Sound information on a sound window, and File → Video information on a movie open it for the primary selected file, folder, or volume. The same path raises and refreshes that window. File → Close and the close box dismiss it.

`file and folder info.png` is the chrome reference. Version and the old Locked checkbox are omitted. Comment uses the shared multiline field.

Follow [UI-SPEC.md](../UI-SPEC.md) for the group and the checkbox.

## Frame

All sizes below are base sizes. Add the [Comment group](#comment-group) when present.

The title bar reads `Info: <name>` using the file, folder, or volume name.
Refreshing an existing Info window also refreshes its title.

`app_window_create(UI_WK_DIALOG, "Info", …)`. Width is `UI_INFO_W` (400). Height follows the last visible group, with 17 px of content padding below it. General is 100 px when Created and Modified are both shown, and 84 px when the group shows Date. That drops every later height by 16 px. With both times, General alone is 400×198. File attributes, Image, or Track alone below General is 400×276. Image below File attributes is 400×354. Sound is 400×344 with File attributes or 400×266 without them. With Date, those heights are 400×182, 400×260, 400×338, 400×328, and 400×250. Sound stays 10 px shorter than a two-row Image or Track group. Each visible MP3 tag adds 16 px. Refreshing Info fits the current rows. The first window is centered. The next one steps 20 px right and 16 px down, clamped to the screen. The placement repeats every five opens. Close box. No grow box, no zoom box, no window scrollbars. At most eight Info windows. The ninth alerts “Too many windows to open.”

## Rows

Pad is `INFO_PAD` (16).

- Icon at `(16, 12)`, then the name in `PC8x14`, vertically centered on the icon, ellipsized to the right pad. That name is the only `PC8x14` text in the window.
- General group at y 60, inset by the pad. Title “General” in `PC8x8`, seated 4 px above the frame. Height is 100 with five rows, or 84 with four. Rows start 16 px inside the frame and sit 16 px apart: Kind, Size, Where, then Created and Modified when both stamps are known. Otherwise the fourth row is Date. Labels are `PC8x8`, right-aligned to a colon column that starts at the 14 px inset (the longest label in that group sits on that inset: Modified when both times are shown, Where when the row is Date). Values are `PC6x8`, 8 px to the right of that column, and ellipsized to the right inset.
- File attributes group starts 16 px under General, so y 176 when General is 100 px and y 160 when it is 84 px. Height 62, inset by the pad. Title “File attributes” in `PC8x8`. Hidden for volumes, FTP items, entries inside a zip, and items whose attributes cannot be read. Two columns: Read only and Hidden, then System and Archive. Each box is the 12×12 checkbox. The label is `PC8x8`, 6 px to the right of the box and centered on it. A click writes that DOS attribute immediately. There is no confirm. The pressed box fills black and draws the mark in white.

Kind is Folder, Text, Application, Document, Picture, Sound, Audio track, hard disk, floppy disk, or CD-ROM.

A file size uses the list-view form (`123B`, `4.00KB`, `2.00MB`, `1.00GB`). Bytes stay whole. KB and up show two digits after the decimal. A folder size is the item count and, when the folder contains a file, the total size of the files inside it, including files in folders inside it (`12 items, 4.00KB`, or `1 item, 100B`). With no files, Size is only the item count (`0 items`, `3 items`). An empty file still shows a size (`1 item, 0B`). The count is that folder's own items. Bytes use the list-view form. The walk stops after 32 levels. An unreadable folder inside is left out of the total. A level with more than 2048 names counts and adds the names that fit. A volume size matches the folder info strip (`4.00MB in disk, 512.00KB available`). A floppy or CD-ROM that has not been listed leaves Size blank and the name unlabeled (`A:`). After that listing succeeds, Size uses the stored totals and the name is `A: (LABEL)` when the disc has a label. Where is the parent folder. An item in a volume root uses the volume caption. A volume’s Where is its root (`C:/`). A known date uses the selected format, such as `14-01-2023, 15:38`. An unknown date is `-`. Created and Modified appear together only when both the creation time and the modification time are known. Otherwise General shows Date. Date is the modification time when that stamp exists, including a floppy, CD-ROM, FTP listing, or zip entry that has only that time. It is the creation time when that is the only stamp. An FTP listing that supplies a day and no time of day shows the day. The folder list Date column stays the modification time.

Checking Read only on an open document sets that editor read-only. Clearing it makes the editor writable again.

## Image group

Shown for a picture. When File attributes is shown, Image sits under that group with 16 px between the frames. When File attributes is hidden, Image uses that group's place, 16 px under General. The window is 400×276 when Created and Modified are both shown, and 400×260 when General shows Date. The Image group is 62 px tall. The title “Image” is `PC8x8`, seated 4 px above the frame. Two rows, same inset and colon column as General: Pixel size (`640 x 480`) and Color depth (`8-bit, palette` or `24-bit`). Labels are `PC8x8`. Values are `PC6x8`. Unknown values are a normal dash (`-`). The numbers come from the source header. Opening Info does not decode the pixels. File → Image information opens this window and leaves the picture open.

## Video group

For the movie open in Video Player, Ctrl+I shows Resolution (width x height),
Length, Video codec, Audio codec and FPS in a 100 px group. FPS is the
source rate rounded to two decimal places. Audio codec shows None when
there is no audio track. A silent playback fallback preserves the source
codec. Info reads the active movie metadata without opening a decoder.

Video follows Image placement. With both timestamps, the window is 400×392
with File attributes or 400×314 without them. With Date it is 400×376 or
400×298 respectively.

## Sound group

Shown for a WAV, MP3, MIDI, MOD, S3M, or XM file. Sound follows Image placement. With both times, the base window is 400×344 with File attributes or 400×266 without them. With Date, those heights are 400×328 and 400×250. The title “Sound” is `PC8x8`. Rows use the same inset, colon alignment, and bottom padding as General. Labels are `PC8x8` and values are `PC6x8`. Unknown Format, Length, and module Title values show a dash (`-`).

MP3 rows are Title, Artist, Album, Length, and Format, in that order. Missing ID3 values are omitted. WAV and MIDI show Format and Length. A module shows Title and Format. The Sound group and the window add one 16 px row per available tag. Long values end in an ellipsis. PCM reads `PCM, 22050 Hz, stereo, 16-bit`. An MP3 reads `Layer III, 44100 Hz, stereo, 128 kbps` (mono, joint stereo, or dual when the first frame says so). A MIDI file reads `Format 1, 2 tracks, 480 ppqn`. One track uses the singular. A SMPTE division reads `25 fps` in place of `ppqn`. A module reads `ProTracker, 4 channels, 1 sample`, `Scream Tracker, 1 channel, 1 instrument`, or `FastTracker, 1 channel, 1 instrument`. One channel, sample, or instrument uses the singular.

Length is `MM:SS`, the same clock as the sound window. WAV length comes from the data chunk of PCM or float. MP3 length is estimated from the audio byte count and the first frame’s bitrate. MIDI length is the time of the last event. The clock starts at 120 beats per minute and follows tempo events, the same rules as the player. It is shown for a ticks-per-quarter file with 1 to 64 tracks, including a file the player will not open. SMPTE time, a zero division, and more than 64 tracks leave Length as a dash. A module’s title comes from the file, with spaces trimmed from both ends. Opening Info does not decode samples, does not synthesize MIDI, and does not measure how long a module plays. A file inside a zip is read from a temporary copy, then that copy is removed. The archive is not changed.

## Track group

Shown for one audio CD track, from File → Get Info in a folder or in Search, or from File → Track information on the CD player. File attributes stay hidden, so the Track group uses that slot. A track has no file date, so General shows Date as a dash and the window is 400×260. The title “Track” is `PC8x8`. Two rows, same inset and colon column as General: Length and Start, both `MM:SS` from the disc table of contents. Labels are `PC8x8`. Values are `PC6x8`. Kind is Audio track and the icon is the track icon. Size is the track's audio bytes when the table can be read, otherwise a dash. Where is the volume caption. A failed read still opens the window. Opening Info does not play the track. While the disc is playing or paused, Info uses the table already read and does not search the disc.

Created, Modified, and Date use the selected date and 12/24-hour time formats
from Settings, in local time. An open Info window follows live format
previews and Cancel without querying the file again. Unknown dates show `-`.

## Comment group

For a file or folder on a local hard disk or floppy, show Comment even
when no record exists. Read the parent directory's DESCRIPT.ION. On
CD-ROM, mapped drives, ZIP members and FTP or FTPS listings, show
**Comment (read only)** only when the companion file exists. A folder
inside an archive uses its archive parent. Omit the group for drives and
audio tracks. See the [format and storage notes](../DESCRIPTION-DRILLDOWN.md).

Place the last group 16 px below its predecessor. Use an 88 px frame
and a 66 px white field for six lines. Inset the field 12 px from the top
and 10 px from the sides and bottom. Reduce both heights by 10 px per
line until the window and shadow fit, down to a 48 px frame and a
26 px field for two lines. This keeps the tallest 640×480 window
at 400×456. The field uses PC6x8, wraps long lines and scrolls internally.

Tab and Shift+Tab traverse attributes and the field. Enter inserts a
line break. Read-only text supports selection, scrolling and Copy.
A change saves on window deactivation, close or quit. Moving between
controls or opening a menu keeps the draft. Ctrl+S is an unlisted save
shortcut. A failed save keeps the draft. A failed close offers Discard,
Cancel and Retry, with Retry as default.
