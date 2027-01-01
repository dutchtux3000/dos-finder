# Text editor

On DOS, choose **DF > Applications > Text Editor** to start a new document.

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

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Ctrl+N | Create a text document. |
| Ctrl+S | Save the document. |
| Ctrl+F | Open Find and focus Search. |
| Ctrl+R | Toggle the Replace bar. |
| Return in Search | Find the next match. |
| Shift+Return in Search | Find the previous match. |
| Return in Replace | Replace the current match. |
| Up or Down in the find bar | Move between find controls. |
| Esc in the find bar | Close the bar and return focus to the document. |

See [General Shortcuts](shortcuts.md) for shared keys.

## Opening text
Files may use CRLF, LF, or CR line endings. The editor uses LF internally
and always writes CRLF when saving. .LOG files and plain-text .DOC files
open here. A NUL byte in the first 512 bytes is rejected as non-text.
**File > Open With...** can choose another application after that
rejection. The size limit is at most 512 KiB; available memory can lower
that limit.

Loading uses one editor text buffer instead of keeping two full copies.
ZIP decoding can need additional workspace, especially for encrypted
entries. If a reload fails, the current document and its changes remain
available. See [About](about.md) for the memory figures.

## Moving and editing
Click in the text to place the caret and type to insert characters.
Drag to select text. Typing replaces the selected text.

The **Edit** menu acts on the document or on the Search or Replace
field that has the caret. Each keeps its own Undo and Redo history.
Select text to use Cut or Copy. In a read-only document you can copy
text, but you cannot cut or paste it.

Use the scrollbars or mouse wheel to read elsewhere without changing the
file. **Edit > Word Wrap** changes how long lines fit in the window;
wrapping the display does not insert line breaks into the saved text.

## Finding text
**Edit > Find** shows the find bar above the text and
puts the caret in the Search field. When Replace is already open, that
command hides the Replace row and leaves Search. **Edit > Replace** shows Replace under Search and puts the caret in the Replace
field. When only Search is open, that command adds the Replace row.
Choosing the Replace menu item again closes the bar and
returns the caret to the document. Both rows sit under **Word Wrap**,
with a separator above Find.

Search is the same height as the status line in a folder window.
Replace adds a second row of that height. The label **Search** is on
the left of the find field, and **Replace** is on the left of the
replace field. The two fields are the same width. Labels, fields, and
buttons use that same small face.

Type the text to find. **Next** finds the following match, and
**Previous** finds the one before it. The search continues from
the other end of the document when it passes the last match. The match
is selected in the document.

When the selection is on one line and fits in the field, Find and
Replace copy that selection into Search and select it.

**Match case** compares capitals and small letters. **Whole word**
matches when a non-word character, or either end of the text, bounds
the match. A word is letters, digits, and underscore. Those checkboxes
apply to Find and to Replace. Changing one waits until the next search
or replace.

**Replace** changes the selected match to the Replace text, then
selects the next match after that spot. When the selection is not the
current match, **Replace** finds the next match and leaves the text
alone. **Replace All** changes every match from the start of the
document. That pass does not wrap, and it does not change text inside
a replacement just written. An empty Replace field deletes each match.

An empty Search field, or text that is not in the document, beeps and
leaves the selection as it was. Replace All beeps when nothing changes.
A read-only document can still find text. Replace and Replace All beep
and leave that document unchanged.

Each document keeps its own Search text, Replace text, and checkboxes.
The caret blinks in the field that has focus, or in the document when
the document has focus. Settings, Keyboard, Blink rate sets that blink.
Off leaves the caret steady. Only that caret is shown.

- Typed letters stay one step until a space, a new line, or
  moving the caret. Backspace repeats are one step. Delete
  repeats are another. A cut, a paste, or a cleared selection
  is its own step. Replacing a selection and typing on is one
  step. Each **Replace**, and each change from **Replace All**, is
  its own step and does not join with letters typed after it.
- The editor keeps the last 100 changes, or about 128 KB of
  them. The newest change is always kept. Undo and Redo are
  dotted when there is nothing to reverse. Undoing back to the
  last save clears the unsaved-changes mark. Print stays
  unavailable.

## Saving changes
**File > Save** saves to the current name. An untitled file first opens the
[Save picker](save.md). **File > Save As** chooses another location or name.
Confirm replacement only when you intend to overwrite the existing file.
A failed or cancelled save leaves the document open so you can try another
destination. A failed save leaves the original file in place. If Finder
cannot restore it, the error names the recovery copy beside the destination.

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
The close box closes the document. When it has unsaved
changes, choose whether to save them, discard them, or cancel closing.
Cancelling keeps the document and its changes open.
The confirmation row reads **Cancel**, **Don't Save**, **Save** from left
to right.

**File > Open** opens the [Open picker](open.md). Image and sound formats use
their own [picture](picture.md) and [sound](sound.md) windows.
