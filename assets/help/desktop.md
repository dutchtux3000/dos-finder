# Desktop

Confirmation dialogs put **Cancel** on the left and the confirmation,
such as **Quit**, on the right. Alternate actions appear between them.
Buttons widen to fit their labels. Tab and the arrow keys move between
buttons; Return chooses the focused button and Esc cancels.

The desktop is the starting point for drives and frequently used items.
Double-click a drive to see its folders and files. Click an empty part of
the desktop to make desktop selection the target of the File and Edit menus.

Run FINDER.EXE /? at the DOS prompt to list startup options and return
to the prompt.

## Opening and selecting items
- Click an icon once to select it; double-click to open it.
  The new window zooms out from the icon in 1/5 second.
  Closing it shrinks the same rectangles back to the icon in 1/5 second.
  When that folder is already closed, they shrink to the closest open
  folder window, or to the drive icon on the desktop.
  Opening an item brings its window to the front and gives it keyboard focus.
  A window that is already open comes forward without the zoom.
  Each new folder or text window steps down and to the right.
  See [Folders](folder.md) and the [text editor](editor.md).
- Shift-click extends a selection. Ctrl-click adds or removes an item.
- Drag across empty space to draw a dotted selection rectangle.
- Drag the selection to another folder or onto the desktop. One dotted
  outline of the icon follows the pointer, and the name is outlined
  under that icon. Several icons show one outline each, in the same
  places relative to the pointer as the icons have to each other, and
  each name is outlined under its icon. Outlines appear only within
  the screen edges. The drop applies to the whole selection.
- Use **Ctrl+A** to select all items in the focused desktop or folder.
- Choose **View > Show hidden files** to show or hide files and folders
  marked Hidden. Their icons appear dotted. Finder remembers this
  choice for the desktop, Files windows, and Open and Save dialogs.
  Drives, connections, and Trash stay visible.
- Choose **View > Show comments** to show or hide the Comment column in
  Files windows. The desktop has no Comment column. Finder remembers
  this choice.
- The **View** menu sorts desktop folders and files by Name, Size,
  Kind, or Date. Choose the active sort again to reverse the order
  within each group. Folders stay ahead of files. Drives, FTP
  connections, and Trash keep their places. The desktop starts by Name
  each time Finder opens. Digits count as numbers, so 2 comes before 10.

Open folders in [folder windows](folder.md). Text, .LOG, and plain-text
.DOC files open in the [editor](editor.md). Images open in
[Pictures](picture.md). WAV, MP3, MIDI, and tracker modules (MOD, S3M,
and XM) open in [Sound](sound.md). .MID and .MIDI files use the MIDI
icon. EXE, COM, and BAT files ask before running on DOS.
To edit a local BAT file, double-click it and choose **Edit**.
**File > Open With...** offers [Viewer](viewer.md) for any single file.
See [Open](open.md) for the save prompts,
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
Drag a single [FTP connection](connections.md) icon onto the Trash to
disconnect it after confirmation.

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
Drag a title bar to move a window. A dotted outline shows where it will
land until you release. The grow box changes the size the same way, and the
zoom box maximizes or restores it. The **Window** menu raises an open
window by its title. Choose **Window > Desktop**, just below **Maximize**
or **Restore**, to give the desktop keyboard focus. Finder restores
maximized windows that cover desktop icons and moves windows left to
uncover the icons. A resizable window can also narrow to its minimum
width. In a crowded layout some icons may still be partly covered.
Use the arrow keys to select an icon and **Enter** to open it.
With the desktop focused, type the beginning of an icon's label to select
the first match in desktop order. Matching ignores case. If nothing matches,
the selection stays as it was. Pause for one second to start a new search.

**Alt+Tab** or **Ctrl+Tab** cycles through open windows. Add **Shift** to
cycle backward. From the desktop, either shortcut focuses an open window.
Click the desktop background to focus it as well. Switching closes open
menus and popup lists. It is unavailable during a modal dialog, a file
picker, a progress operation, or a mouse drag.

Plain Tab keeps its usual action in the focused window, such as moving
between controls or inserting spaces in the editor. Selecting the desktop
leaves those windows open.

The DF menu lists pinned apps, then **Applications**. [Settings](settings.md),
[Search](search.md), and **DOS Command Shell** follow in that order.
A fresh installation pins [Calculator](calc.md), the [CD player](cd.md),
and [Sound mixer](mixer.md). Change the pins in Settings.

**DF > Applications** lists installed Finder apps, including Viewer. Choose one to open it.
When none are installed, the list shows **Empty**. To open the folder,
choose **Open Applications Folder** under **DOS-finder menu** on the
Applications page of Settings. To install an app, copy its .APP folder
into APPS beside FINDER.EXE.

Finder reads the Applications list at startup. After you add, remove, or
rename an app in Finder, reopen DF to update the list. If another program
changed APPS, open that folder and choose **View > Refresh** before
reopening DF.

Choose **DF > DOS Command Shell** to open a command prompt in the
directory from which you started Finder. Finder asks what to do with
unsaved text edits before opening the shell. Type **EXIT** to return to
Finder with your folders, saved documents, and pictures reopened in the
previous video mode. Utility windows, playback, and the Finder clipboard
are cleared.

Choose **DF > Quit to DOS** or press **Ctrl+Q** to leave Finder. Unsaved text
files require a save or discard decision before they can close.

Use [Reboot and Shut Down](power.md) in the Special menu to restart or
turn off the computer from DOS.

## Starting with a path

Finder can open one file or folder named when you start it.

- A full path includes the drive, such as C:\DESKTOP\NOTE.TXT
  or C:/DESKTOP/NOTE.TXT.
- C: alone is the current directory on that drive. C:NOTE.TXT is a
  name in that directory. C:\ is the root of the drive.
- An absolute path starts at the root of the current drive, such as
  \DESKTOP or /DESKTOP.
- A relative path starts in the directory you started Finder from,
  such as NOTE.TXT or DESKTOP\NOTES.

A folder opens a [folder window](folder.md). A file opens the same way
as a double-click: text, .LOG, and plain-text .DOC in the
[editor](editor.md), a picture in [Pictures](picture.md), and a sound in
[Sound](sound.md). .MID and .MIDI files use the MIDI icon. A zip file
opens as a folder.

## More help
New to Finder? Choose **Help > First time use** or read the
[first time use guide](firstuse.md) for a short walkthrough.

Choose **Help > Help** or press **F1** for the focused window.
[Using Help](help.md) explains topic links and navigation.
Choose **Help > General Shortcuts** for the [shortcut reference](shortcuts.md).

## Connections

Use **Special > Manage Connections** to set up FTP profiles. Each connected
server has a server-and-globe icon below the drives. To disconnect, select its icon or bring
one of its folders forward and choose **Special > Eject**. The same
command works on a connected profile selected in **Manage Connections**. See
[Connections](connections.md).
