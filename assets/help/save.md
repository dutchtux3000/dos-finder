# Save

The Save picker chooses where a text document will be written and what
it will be called. It opens for a new document's first save and for
**File > Save As**. Saving does not change the document into another format.

## Choosing a destination
Use **Drive** and the directory selector to browse to the destination.
**Desktop**, directly under Drive, opens the Desktop folder in this list.
Double-click folders to enter them. Check the displayed directory before
accepting: the name field names a file inside that directory.

Enter a file name in the name field, then choose **Save**. Long names are
allowed when the destination volume supports them. Otherwise use an 8.3
name, such as LETTER.TXT: at most eight characters before the dot and three
after it. An empty or invalid name must be corrected before it can be used.

## Replacing files and failures
If the destination already exists, Finder asks before replacing it.
Cancel that confirmation when you need to preserve the existing file and
choose a different name or location instead. Save As is useful for keeping
an earlier version before making further edits.

A full disk, read-only file, read-only volume, or inaccessible folder can
prevent saving. An error leaves the [editor](editor.md) open with its text
so you can correct the problem or choose another destination. A cancelled
save does not count as saving unsaved changes.

Saving writes a temporary file beside the destination and replaces the
original only after that file is complete. A failed save leaves the
original. If Finder cannot put the original back, it keeps that copy next
to the destination and the error message names it. If the destination
changes after you confirm it, Finder asks again before replacing it.

## Keyboard, Cancel, and Help
The name field supports selection and scrolling. Ctrl+Left and Ctrl+Right
move by word. Add Shift to select by word. Ctrl+Z undoes a text edit;
Ctrl+Y or Ctrl+Shift+Z redoes it. Tab moves between controls;
Return accepts the appropriate focused action. **Cancel** or Esc returns
to the document without writing it. **F1** opens Help above this picker;
Esc closes Help before it can cancel the save choice.

For file browsing see [Open](open.md). For copy and move destinations see
[Choose a folder](pickdir.md). [Folders](folder.md) explains archive paths
and volume naming limits.
