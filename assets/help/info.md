# Info

Select an item on the desktop, in a folder, or in Search, then choose
**File > Get Info** or press **Ctrl+I**. In [Viewer](viewer.md), choose
**File > File information**. A picture window uses **Image
information** for the same source details. A sound window uses **Sound
information**. A CD player uses **Track information**. Info describes the selection;
it does not open the file for editing.

## Names, sizes, and locations
The title bar shows Info followed by the item's name. The General group
lists the kind, size, and location. When the item has both a creation
time and a modification time, General shows Created and Modified.
Otherwise it shows one Date row. Date is the modification time when
the item has one, and the creation time when that is the only stamp.
A missing date is a dash. The window ends just below the last group
shown.
A folder shows how many items it contains. When it contains a file, it
also shows the total size of the files inside it, including files in
folders inside it. With no files, only the item count is shown. Reading
that total can take a moment. Drives show volume-related information.
A floppy, a CD-ROM, an FTP listing, and a file inside a zip use the
same date rule. A disk that stores only the modification time, including
a classic DOS file and a zip entry, shows that time as Date. An unread
floppy or CD-ROM, and a zip folder that exists only because a file is
inside it, show Date as a dash.

In an [FTP folder](connections.md), Get Info shows the name, kind,
connection, containing folder, and file size. Date is the modification
time when the server listing includes it, and a dash when it does not.
A listing that has a day and no time shows that day. Finder uses the
current listing and does not download the item. Remote folder totals
appear as dashes. Remote items omit file attributes. Media details are available for
the movie already open in Video Player.

For a picture, the Image group adds available metadata such as dimensions,
source format, color depth, and compression. These describe the original
file, even when the [picture viewer](picture.md) is zoomed or rotated.
A picture inside a zip keeps the archive entry's source identity.
When File attributes are absent, the Image group sits directly under
General.

For the movie open in [Video Player](video.md), choose **File > Video
information** or press **Ctrl+I**. The Video group shows width and height
together, length, both codecs and the source frame rate in FPS. Audio
codec shows None when the file has no soundtrack. If the track cannot
play, Info still shows its codec when known.

For a WAV, MP3, MIDI, MOD, S3M, or XM file, the Sound group adds the
format stored in the file. WAV shows the rate, channels, and length.
For MP3, the rows are Title, Artist, Album, Length, and Format.
The Sound group fits the rows shown. Missing or blank ID3 tags are
skipped. MIDI shows the file
format, the track count, the time division, and the length. MOD, S3M,
and XM show the stored title first, followed by the format with the
channel count and sample or instrument count. Info
does not play the file. The length of a MIDI file is read from its
events without playing the notes. A module's playing time stays on the
[sound window](sound.md). A file inside a zip keeps the archive entry's
source identity. When File attributes are absent, the Sound group sits
directly under General.

An audio CD track uses the same Info window. Choose it in a
[folder](folder.md) or in [Search](search.md), then **File > Get Info**,
or choose **Track information** in the [CD player](cd.md). Kind is
Audio track. Size is the track's audio data when the disc can be read,
and a dash when it cannot. Where is the volume name. Date is a dash.
The Track group shows Length and Start as minutes and seconds. File
attributes are not shown. Info does not play the track.
While the disc is playing or paused, Info uses the table already read
and does not search the disc, so the current track keeps playing.

## File attributes
Use Tab or Shift+Tab to move among the available file attribute
checkboxes. Press Space or Enter to change the focused attribute.
When the File attributes group is present, its checkboxes change the
corresponding DOS attributes. Changes take effect immediately; closing Info
does not cancel them. The read-only attribute also updates the editability
of that file in an already open [text editor](editor.md).

An attribute change can fail on a read-only volume or when access is denied.
Finder reports the error and keeps the actual state. Archive entries and
volumes do not offer the same attribute controls as ordinary files.

## Closing and related tasks
Close Info with its close box. Use **F2** in the [folder](folder.md) to
rename an item, rather than trying to edit an Info label. To inspect another
item, select it in a folder or [Search](search.md) and request Info again.

## Comments

On hard disks and floppies, click in Comment or use Tab to reach it.
Press Enter for a new line. Select text to copy, cut or replace it.
Use Ctrl+Z to undo and Ctrl+Y to redo. Long lines wrap on screen.
You can see up to six lines at once. Scroll to read longer comments.

Finder saves your changes when you switch to another window, click the
desktop, close Info or quit. If saving fails, your changes stay in Info.
Check the disk and try again. Discard drops unsaved changes.

Comments are stored in the containing folder's DESCRIPT.ION file. A
folder's own comment is in its parent. Finder creates the hidden file
when needed. Clear the text to remove a comment. Finder removes the
file when no records or other data remain. [Search](search.md) matches
these comments in Search in text.

A CD, a file inside a ZIP archive or an FTP folder shows Comment only
when DESCRIPT.ION is present. You can select and copy these comments.
Write-protected descriptions and Unicode files marked with a byte order
mark are also read only. Use DOS text for editing. Some Unicode characters
appear as question marks.
