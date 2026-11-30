# Text editor

The editor opens and changes text files. A file's name appears in its
window title. Choose **File > New text file** from Finder, or **File > New**
while the editor is front, to start an untitled document. Opening a file
from its icon zooms the window out from that icon in 1/5 second, and
closing it shrinks the rectangles back to that icon. When the folder
that held the icon is closed, they shrink to the closest open folder
window, or to the drive icon on the desktop. A new untitled
document zooms out from the pointer and shrinks back there when closed.
The first text window opens just under the menu bar. Each later text
window, and each folder window, takes the next step down and to the
right, so the title behind it stays visible. Closing a window frees
that step.

The editor draws with the light PC8x14 face. Each character is an
8 by 14 cell, the same size as the regular face on menus and dialogs.

## Opening text
Files may use CRLF, LF, or CR line endings. The editor uses LF internally
and always writes CRLF when saving. A NUL byte in the first 512 bytes is
rejected as non-text. The size limit is at most 512 KiB; available memory
can lower that limit.

Loading uses one editor text buffer instead of keeping two full copies.
ZIP decoding can need additional workspace, especially for encrypted
entries. If a reload fails, the current document and its changes remain
available. See [About](about.md) for the memory figures.

## Moving and editing
Click in the text to place the caret and type to insert characters.
Backspace deletes before the caret; Delete deletes after it. Drag to select
text, or hold Shift while using navigation keys to extend a selection.
Typing replaces the selected text.

- Arrow keys move through characters and lines.
- **Home** and **End** move within a line.
- **Page Up** and **Page Down** move through the document.
- **Ctrl+Left** and **Ctrl+Right** move by words.
- **Ctrl+A** selects the whole document.
- **Ctrl+C**, **Ctrl+X**, and **Ctrl+V** copy, cut, and paste text.

Use the scrollbars or mouse wheel to read elsewhere without changing the
file. **Edit > Word Wrap** changes how long lines fit in the window;
wrapping the display does not insert line breaks into the saved text.

## Finding text
**Edit > Find** or **Ctrl+F** shows the find bar above the text and
puts the caret in its field. Find sits under **Word Wrap**, with a
separator above it. The bar looks like the status line in a folder
window, and its field and buttons use that same small face.

Type the text to find. **Next** finds the following match, and
**Previous** finds the one before it. Return in the field finds the next
match. Shift+Return finds the previous match. The search continues from
the other end of the document when it passes the last match. The match
is selected in the document.

When the selection is on one line and fits in the field, Find copies
that selection into the field and selects it.

**Match case** compares capitals and small letters. **Whole word**
matches when a non-word character, or either end of the text, bounds
the match. A word is letters, digits, and underscore. Changing a
checkbox waits until the next search.

An empty field, or text that is not in the document, beeps and leaves
the selection as it was. Esc closes the find bar. Tab moves between
the field, the buttons, and the checkboxes. Each document keeps its own
text and checkboxes.

- **Ctrl+Z** undoes the last change. **Ctrl+Y** redoes it.
  **Ctrl+Shift+Z** redoes it too.
- Typed letters stay one step until a space, a new line, or
  moving the caret. Backspace repeats are one step. Delete
  repeats are another. A cut, a paste, or a cleared selection
  is its own step. Replacing a selection and typing on is one
  step.
- The editor keeps the last 100 changes, or about 128 KB of
  them. The newest change is always kept. Undo and Redo are
  dotted when there is nothing to reverse. Undoing back to the
  last save clears the unsaved-changes mark. Print stays
  unavailable.

## Saving changes
**Ctrl+S** saves to the current name. An untitled file first opens the
[Save picker](save.md). **File > Save As** chooses another location or name.
Confirm replacement only when you intend to overwrite the existing file.
A failed or cancelled save leaves the document open so you can try another
destination.

**File > Revert** reloads the saved file after confirmation. It discards
unsaved changes; use Save As first if you want to keep a separate copy.

## Read-only files and archives
A locked file can be read but not edited. Inspect its attributes in
[Info](info.md); changing the read-only attribute takes effect immediately
for an open editor. A read-only drive still cannot be written.

Text from a zip is handled through the archive boundary. A protected archive
can ask for a password, and a save may require confirmation before replacing
an entry. Use Save As to make a separate file outside the archive when needed.
See [Folders and zip archives](folder.md) for archive operations.

## Closing and opening another file
The close box or **Ctrl+W** closes this document. When it has unsaved
changes, choose whether to save them, discard them, or cancel closing.
Cancelling keeps the document and its changes open.
The confirmation row reads **Cancel**, **Don't Save**, **Save** from left
to right. Return uses the focused button; Esc cancels closing.

**Ctrl+O** opens the [Open picker](open.md). Image and sound formats use
their own [picture](picture.md) and [sound](sound.md) windows.
