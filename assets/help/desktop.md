# Desktop

Confirmation dialogs put **Cancel** on the left and the confirmation,
such as **Quit**, on the right. Alternate actions appear between them.
Buttons widen to fit their labels. Tab and the arrow keys move between
buttons; Return chooses the focused button and Esc cancels.

The desktop is the starting point for drives and frequently used items.
Double-click a drive to see its folders and files. Click an empty part of
the desktop to make desktop selection the target of the File and Edit menus.

## Opening and selecting items
- Click an icon once to select it; double-click to open it.
  Opening an item brings its window to the front and gives it keyboard focus.
- Shift-click extends a selection. Ctrl-click adds or removes an item.
- Drag across empty space to draw a selection rectangle.
- Use **Ctrl+A** to select all items in the focused desktop or folder.

Open folders in [folder windows](folder.md). Text opens in the
[editor](editor.md), images in [Pictures](picture.md), and WAV, MP3,
MIDI, and tracker modules (MOD, S3M, and XM) in [Sound](sound.md).
EXE, COM, and BAT files ask before running on DOS;
BAT files also offer **Edit**. See [Open](open.md) for the save prompts,
keypress on return, and restored windows.

## Common file tasks
Select the item first, then choose a command. **Ctrl+O** opens it,
**Ctrl+I** shows [Info](info.md), and **F2** renames it.
**Ctrl+N** asks for the name of a new folder at the current location.
Use **Copy To** or **Move To** to choose a destination explicitly.

For clipboard transfers, select the source, press **Ctrl+C** to copy or
**Ctrl+X** to cut, open the destination, then press **Ctrl+V**. Cutting
prepares a move; it does not immediately remove the source. Review the
confirmation before deleting or replacing anything. Cancelling an operation
does not undo files it has already processed.

## Trash
The Trash icon stays at the bottom of the desktop column. Each hard disk
can have its own Trash folder at the root of that disk, such as C:\\TRASH.
Finder creates that folder when an item is first moved there. Startup
does not create an empty Trash folder. The icon shows paper in the can
while any Trash folder has something in it, and the empty can when every
Trash folder is empty. Floppy disks and CD-ROM drives do not. A zip file
does not.

Drag a file or folder onto the Trash icon. Finder asks, then moves that
item into the Trash folder on the same disk. It does not move the item
to another disk, and it does not delete it. A name that is already in
that Trash is kept under another name. Finder records where each item
came from in TRASH.MAP inside that folder. The Trash window does not
show TRASH.MAP or TRASH.TMP. A file that already has one of those names
is kept under another name.

A file inside a zip is not moved to the Trash. Dropping it on the Trash
icon asks, then deletes it from the zip.

Double-click the Trash icon to open the Trash folder on the disk where
Finder is installed. When that folder is already there, it opens even if
it is empty. When no item has been moved there yet, Finder reports that
the Trash is empty and does not create the folder. Open another disk,
then its Trash folder, after an item from that disk has been moved there.

In a Trash window, **File > Put Away** (**Ctrl+Y**) moves the selected
items back to the folders they came from on that disk. Put Away is
available only in a Trash window. An item with no recorded origin, or
whose original folder is gone, stays in Trash, and Finder explains why.

**Special > Empty Trash** asks, then deletes everything in every hard
disk's Trash folder. Cancel leaves the items in place. Each Trash folder
stays. Empty Trash is unavailable while every Trash folder is empty.

**File > Delete**, and the Delete key, ask, then move a hard-disk file
or folder into the Trash on that disk. A file inside a zip, and a file
or folder on a floppy or CD-ROM, is still deleted after you confirm.
**Shift+Delete** asks with that same Delete question, then removes the
selection. A hard-disk file or folder is deleted and is not moved to
the Trash.
A disk cannot be thrown away.

Press **F1** in the Trash window for [Trash](trash.md).
See [Folders](folder.md).

## Windows and tools
Drag a title bar to move a window. Its grow box changes the size, and its
zoom box maximizes or restores it. The **Window** menu raises an open
window by its title. **Alt+Tab** or **Ctrl+Tab** cycles through open windows;
add **Shift** to cycle backward. From the desktop, either shortcut focuses
an open window. Click the desktop background to return to it. Switching
closes open menus and popup lists. It is unavailable during a modal dialog,
a file picker, a progress operation, or a mouse drag. On Linux, the desktop
may reserve Alt+Tab; use Ctrl+Tab in Finder instead.

Plain Tab keeps its usual action in the focused window, such as moving
between controls or inserting spaces in the editor. Selecting the desktop
leaves those windows open.

The DF menu opens [Search](search.md), [Calculator](calc.md), the
[CD player](cd.md), [Sound mixer](mixer.md), and [Settings](settings.md).
Choose **DF > Quit** or press **Ctrl+Q** to leave Finder. Unsaved text
files require a save or discard decision before they can close.

## More help
New to Finder? Choose **Help > First time use** or read the
[first time use guide](firstuse.md) for a short walkthrough.

Choose **Help > Help** or press **F1** for the focused window.
[Using Help](help.md) explains topic links and navigation.

## Redraw diagnostics
Start Finder with **--debug-redraw** to inspect screen repainting. For
example, run **FINDER.EXE --debug-redraw** on DOS. On Linux, use
**make run-linux ARGS='--debug-redraw'** from the source directory.

Magenta borders show the final merged repaint rectangles. Red borders
mean a full-screen repaint. Borders last 200 milliseconds or until the
next painted frame. A panel at the bottom left shows the frame count,
rectangle count, painted screen percentage, paint time, and screen-copy
time in milliseconds. Small updates can measure 0 ms. The panel also
shows why a full repaint happened: explicit invalidation, a whole-screen
request, at least 75 percent coverage, rectangle capacity plus coverage,
or a dirty flag without rectangles. It shows the most recent frame while
idle. Overlay drawing and cleanup are excluded from these measurements.

Press **F12** in this mode to force a full redraw. If that clears an
artifact, a missing invalidation is a likely cause. The shortcut also
works during dialogs. Restart without the option to disable diagnostics.
The panel covers the screen below it but does not capture mouse clicks.
Clock copies, the hardware cursor, and drag outlines bypass normal frame
painting and are not counted or highlighted. These diagnostics show
painted regions, not the original invalidation requests.

Covered window content is skipped during frame painting. A partially
covered window paints only portions exposed around higher window frames
and their solid shadows. Hanging popup lists remain visible when they
extend beyond a covered window. Popup callbacks can be transparent, so
painting beneath popup-only areas is retained. The overlay still shows
the final dirty rectangle copied to the screen; a flash over a covered
window does not mean its hidden content was drawn.

Local Settings controls, About and Info button feedback, Help popup
highlighting, and Open/Save picker navigation request only their own
window or picker area. Closing a hanging list also restores the area it
covered. A large window or several merged regions can still reach the
75 percent threshold and become a full redraw. Screen restoration, video
mode changes, desktop changes, and shared date/time formatting can also
require broader repainting.

## Performance meter
Start Finder with **--perf** to show how long work takes. On DOS,
**/perf** does the same. For example, run **FINDER.EXE /perf**. On
Linux, use **make run-linux ARGS='--perf'** from the source directory.
The choice is for this run only.

Press **F11** to turn the meter on or off. F11 also works during a
dialog and during Copy, Move, Delete, Extract, and Compress. A held
key toggles once. Turning the meter off clears the numbers. Turning
it on starts the peaks again.

The panel sits at the bottom left, in the same place as the redraw
panel, and stays until **F11** turns the meter off. It draws no
borders. **--debug-redraw** can be on at the same time. Its two lines
appear above the meter, and **F12** still forces a full redraw.

Each line is the latest sample. Peaks last until the meter is turned
off.

- **Paint** is the time to draw the damaged rectangles. **Copy** is the time to put those rectangles on the screen.
- **Pic** is the part of Paint spent drawing pictures. The size and percent after it are the picture area walked against the scaled picture. **Other** is Paint minus Pic.
- **Players** is the sound refill and CD position check. **Dispatch** is the time spent handling the last input.
- After a picture opens, one line shows the file read, the decode, and the color map.
- A folder or zip listing shows its time, the item count, and whether it was a folder or a zip.
- The last Copy, Move, Delete, Extract, or Compress shows its time and byte count.
- Search shows its time and how many files and folders were walked.

A line for a listing, a file operation, a search, or a picture load
appears after that work has run once. The panel covers the screen
under it. A click passes through to the desktop. Finder keeps these
timings on the screen and out of FINDER.LOG.
