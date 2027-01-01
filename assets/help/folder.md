# Folders

A folder window shows the contents of a drive, directory, or zip archive.
Its title identifies the location. The information strip summarizes the
listing; a lock indicates a read-only location. The Trash window, and
any folder inside Trash, draws a trash can of that same size there.
See [Trash](trash.md).

Finder can open up to 32 windows, including up to 16 folder windows.
Each folder lists up to 2,048 entries. Listing and view storage grow with the current contents and
are released when their last user closes them. Refreshing also reduces oversized storage.

## Browsing and selecting
Double-click a folder to browse it, or a file to open its viewer or editor.
The new window zooms open from that icon. Dotted rectangles grow out to
the frame in 1/5 second. Closing the window shrinks those rectangles
back to the icon in 1/5 second. When that folder is already closed, they
shrink to the closest open folder window, or to the drive icon on the
desktop. A window that is already open comes forward without the zoom.
The first folder window opens just under the menu bar. Each later folder
or text window opens one step down and to the right, so the title behind
it stays visible. Closing a window frees that step.

Click an item before applying a File command. Shift-click extends selection,
Ctrl-click toggles an item, and **Ctrl+A** selects all. Drag a dotted
rectangle in empty space to select several icons. Scrollbars and the wheel reveal items
outside the current view.

With the folder focused, type the beginning of a file or folder name.
Finder selects the first match in the current view order and scrolls it
into view. Matching ignores case and works in both icon and list views.
If nothing matches, the selection stays as it was. Pause for one second
to start a new search. Press **Enter** to open the selected item.

## Changing the view
Choose **View > Icon view** or **View > List view** to change the layout.
Below the separator, **by Name**, **by Size**, **by Kind**, and **by Date**
sort either view. A new sort starts ascending. Choosing the active sort
again reverses it. You can also click a column header in List view.
The underlined header has an arrow pointing up for ascending or down for
descending. Folders stay above files. Name order ignores case and reads
digits as numbers, so 2 comes before 10.

Each folder keeps its own layout and sort choices. Switching layouts keeps
the current sort. When you close a Files window or quit Finder, Finder
saves a changed layout or sort in VIEWS.INI if it differs from the
default. Choosing the default again removes that location's saved entry.
Set the default or clear saved views from [Settings](settings.md) under
General > Files Windows. This works with Remember open windows turned off.
For a temporary ZIP opened from FTP, view changes last until the window
closes. The same applies to folders inside that ZIP.

Each drive path and folder inside a zip has its own view. Floppies and
CDs share views when the drive letter and path match. FTP folders keep
views by connection profile and remote folder, with case-sensitive
names. Moving or renaming a folder changes the path Finder looks up.

If a name is cut off, use the bottom scrollbar to see the rest of it.
All names scroll together, so shorter names can move out of view. The icons
and other columns stay in place. Scroll back to the left to see the start
of each name again.

By default, the desktop, Files windows, and Open and Save dialogs skip
files and folders with the Hidden attribute. On the desktop or in a
Files window, choose **View > Show hidden files** to show them in all
these places. Hidden items have a dotted icon. You can select and open
them as usual. Choose the command again to hide them. Finder remembers
your choice.
You can change the Hidden attribute in [Get Info](info.md).

Choose **View > Show comments** to show a Comment column in every Files
window that is in List view. Finder remembers this choice. The column
appears only when that folder contains a DESCRIPT.ION file, and only
when the window is wide enough for a 200 px Comment column beside
Name, Size, Kind, and Date. A narrower window hides the column. The
column stays 200 px wide. Each cell is the first line of that file's
comment. A comment with more than one line shows the first line. Open
[Get Info](info.md) to read or edit the rest.

Choose **View > Refresh** or press **F5** when another program has changed
the directory and the listing needs to be read again.

## Creating and transferring files
- **Ctrl+N** creates a named folder. Cancel creates nothing. In an
  [FTP folder](connections.md), the folder is created on the server.
- **F2** renames the selected item. Use a name the destination volume accepts.
- **Ctrl+D** duplicates selected items in their current directory.
- **Ctrl+C**, then **Ctrl+V** in another folder copies the selection.
- **Ctrl+X**, then **Ctrl+V** in another folder moves it.
- **Copy To** and **Move To** open [Choose a folder](pickdir.md).
- Use **Copy To** or drag selected items from an [FTP folder](connections.md)
  to download them. One progress dialog covers the selection. Finder asks
  when it discovers a subfolder inside a selected folder.
- **Copy**, **Cut**, and **Paste** also transfer files and folders between
  local and [FTP folders](connections.md), or between open FTP folders.
  To upload local files or folders as copies, you can also drag them
  into an FTP folder or onto its connection icon. A folder is uploaded
  with its contents, including empty subfolders. One progress dialog
  shows the whole upload.
- Dragging items onto the Trash icon asks, then moves them into the
  Trash folder on that same hard disk. That folder is created then.
  The desktop icon shows paper in the can while a Trash folder has
  something in it.
  Startup does not create an empty Trash folder. TRASH.MAP in that folder
  records where items came from and is not listed. A floppy, a CD-ROM, and a file
  inside a zip do not go there. Dropping a zip entry on the Trash icon
  asks, then deletes it from the zip.
  **Special > Empty Trash** deletes what is in every hard disk's Trash
  after you confirm.
  **File > Put Away** puts a Trash item back. See [Trash](trash.md)
  and [Desktop](desktop.md).
  **File > Delete**, and the Delete key, ask, then move a hard-disk
  file or folder into that disk's Trash. A zip entry, a floppy, and a
  CD-ROM are deleted after you confirm.
  **Shift+Delete** asks, then deletes the selection. A hard-disk file
  or folder is removed and is not moved to the Trash.

Dragging items to another folder also transfers them. Dropping them in the folder that already contains them does nothing. A dotted outline of
the icon follows the pointer, and the name is outlined under that icon.
Several selected icons show one outline each, in the same places relative
to the pointer as the icons have to each other, and each name is outlined
under its icon. A list of several items outlines each small icon and does
not outline the names. Outlines appear only within the screen edges.
The drop applies to the whole selection, including items outside the
visible part of the folder. Read the operation and replacement prompts before
accepting. Delete of a zip entry, a floppy, or a CD-ROM does not restore
completed changes.
When Copy or Move asks to replace an existing item, **No** is on the left
and **Yes** is on the right. Yes replaces it; No or Esc stops the transfer.
For multiple items, **No to all** skips existing items and **Yes to all**
replaces existing items without asking again for that transfer.
While Finder discovers files, the progress bar shows moving black lines on
light gray. File paths below the count use a smaller, thinner font during
discovery, Copy, Move, and Delete. Once discovery
finishes, the bar shows how much of the operation is complete. Cancel also
works during discovery.
The count, the paths, and the bar are drawn when the operation starts,
when discovery gives way to Copy, Move, or Delete, when the operation
finishes, and about twice a second in between.
For details about a selected item, use **Ctrl+I** for [Info](info.md).

## Zip archives
A zip opens like a folder. **Extract** writes each selected archive into
a new folder beside that archive. The folder name is the archive name
without .ZIP. **Compress** writes one zip beside the first selected item.
The name is that item's stem plus .ZIP.
Hold **Shift** and the File menu reads **Extract to** and **Compress to**.
**Extract to**, and Extract on a read-only disk or folder, ask you to
[choose a folder](pickdir.md) first. Only the folder changes.
**Compress to**, and Compress on a read-only disk or folder, open a
window titled Compress to. **...** beside the name uses the
[save dialog](save.md) to name the zip. The name ends with .ZIP.
The archive is built in the folder where it will stay, under a
temporary name, and renamed to the final name.
Password is optional. An empty password writes an ordinary zip. A
password uses traditional Zip encryption and holds up to 15 characters,
including spaces and punctuation. **Compress** writes the file. Cancel,
the close box, or Esc writes nothing. A read-only choice asks again.
Replacing an existing zip uses that password. Merge keeps the password
already on that zip. Compress does not remember a new or replaced
password, so opening that zip asks for it.
Protected entries may ask for a password. The password
field accepts spaces and punctuation; filename rules do not apply. It
holds up to 15 characters. An archive file itself can still be copied as
an ordinary file.

A [picture](picture.md) or [sound](sound.md) opened inside a zip is read
through a temporary extracted copy. The viewers do not write it back.
A text entry uses the [editor](editor.md); saving archive text may require
confirmation and the archive password. Read-only media cannot accept writes.

## Audio CDs and closing
An audio CD folder lists tracks instead of ordinary files. Open a track
in the [CD player](cd.md). Tracks cannot be copied, renamed, or deleted
as if they were files. Opening that folder again while the disc is
playing or paused shows the tracks already read and does not search
the disc again. A data CD shows its ordinary files instead.

Use **Alt+Tab** or **Ctrl+Tab** to switch among open windows; add **Shift**
to go backward. See [Desktop](desktop.md) for window switching details.

Close a folder with its close box or **Ctrl+W**. This closes the window,
not the directory or the files it contains. Return to the [desktop](desktop.md)
by clicking its background.
