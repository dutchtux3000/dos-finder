# Folders

A folder window shows the contents of a drive, directory, or zip archive.
Its title identifies the location. The information strip summarizes the
listing; a lock indicates a read-only location.

Finder opens at most eight folder windows and lists up to 2,048 entries
per folder. Listing and view storage grow with the current contents and
are released when their last user closes them. Refreshing also reduces oversized storage.

## Browsing and selecting
Double-click a folder to browse it, or a file to open its viewer or editor.
Click an item before applying a File command. Shift-click extends selection,
Ctrl-click toggles an item, and **Ctrl+A** selects all. Drag a rectangle in
empty space to select several icons. Scrollbars and the wheel reveal items
outside the current view.

## Changing the view
**View > by Icon** shows icons. **by Name**, **by Size**, **by Kind**, and
**by Date** show a sorted list. Entering list view starts in ascending order;
choosing the active sort again reverses it. Clicking a list column header
also sorts by that column. Folders stay above files. Each folder keeps its
own selection, layout, and sort choices.

Choose **View > Refresh** or press **F5** when another program has changed
the directory and the listing needs to be read again.

## Creating and transferring files
- **Ctrl+N** creates a named folder; Cancel creates nothing.
- **F2** renames the selected item. Use a name the destination volume accepts.
- **Ctrl+D** duplicates selected items in their current directory.
- **Ctrl+C**, then **Ctrl+V** in another folder copies the selection.
- **Ctrl+X**, then **Ctrl+V** in another folder moves it.
- **Copy To** and **Move To** open [Choose a folder](pickdir.md).

Dragging items to another folder also transfers them. Read the operation
and replacement prompts before accepting. Delete is a destructive file
operation; closing its progress display does not restore completed changes.
When Copy or Move asks to replace an existing item, **No** is on the left
and **Yes** is on the right. Yes replaces it; No or Esc stops the transfer.
For multiple items, **No to all** skips existing items and **Yes to all**
replaces existing items without asking again for that transfer.
While Finder discovers files, the progress bar shows moving black lines on
light gray. File paths below the count use a smaller, thinner font during
discovery, Copy, Move, and Delete. Once discovery
finishes, the bar shows how much of the operation is complete. Cancel also
works during discovery.
For details about a selected item, use **Ctrl+I** for [Info](info.md).

## Zip archives
A zip opens like a folder. **Extract** copies selected archives' contents
to a chosen destination; **Compress** creates an archive from selected
files or folders. Protected entries may ask for a password. The password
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
as if they were files. A data CD shows its ordinary files instead.

Use **Alt+Tab** or **Ctrl+Tab** to switch among open windows; add **Shift**
to go backward. See [Desktop](desktop.md) for window switching details.

Close a folder with its close box or **Ctrl+W**. This closes the window,
not the directory or the files it contains. Return to the [desktop](desktop.md)
by clicking its background.
