# Trash

The Trash holds files and folders set aside from a hard disk. Press
**F1** while a Trash window is in front to open this topic. Each hard
disk has its own Trash folder at the root of that disk, such as
C:\\TRASH. Finder creates that folder when an item is first moved
there. Startup does not create an empty Trash folder. Floppy disks,
CD-ROM drives, and zip files do not have a Trash.

The Trash window uses the folder window layout. Its information strip
draws a trash can before the item count, the same size as the lock on
a read-only folder. A folder you open from inside Trash draws that
same can, including a folder inside one of those folders. The strip
does not invert the can.

A folder you open from inside Trash keeps the ordinary folder
commands. **F1** there opens [Folders](folder.md).

## The desktop icon
The Trash icon stays at the bottom of the desktop column. It shows
paper in the can while any Trash folder has something in it, and the
empty can when every Trash folder is empty.

Double-click the icon to open the Trash folder on the disk where Finder
is installed. When that folder is already there, it opens even if it is
empty. When no item has been moved there yet, Finder reports that the
Trash is empty and does not create the folder. To see another disk's
Trash, open that disk after an item from it has been moved there.

## Moving items aside
Drag a file or folder onto the Trash icon. Finder asks, then moves that
item into the Trash folder on the same disk. It does not move the item
to another disk, and it does not delete it. **Cancel** leaves the item
where it is.

**File > Delete**, and the Delete key, ask, then move a hard-disk file
or folder into the Trash on that disk. A file inside a zip, and a file
or folder on a floppy or CD-ROM, is deleted after you confirm. A disk
cannot be thrown away.

**Shift+Delete** asks with that same Delete question, then removes the
selection. A hard-disk file or folder is deleted and is not moved to
the Trash.

A file inside a zip is not moved to the Trash. Dropping it on the Trash
icon asks, then deletes it from the zip.

A name that is already in that Trash is kept under another name. Finder
records where each item came from in TRASH.MAP inside that folder. The
Trash window does not show TRASH.MAP or TRASH.TMP. A file that already
has one of those names is kept under another name.

## Put Away and Empty Trash
In a Trash window, **File > Put Away** (**Ctrl+Y**) moves the selected
items back to the folders they came from on that disk. Put Away is
available only in a Trash window. An item with no recorded origin, or
whose original folder is gone, stays in Trash, and Finder explains why.

**Special > Empty Trash** asks, then deletes everything in every hard
disk's Trash folder. Cancel leaves the items in place. Each Trash
folder stays. Empty Trash is unavailable while every Trash folder is
empty.

See [Desktop](desktop.md) and [Folders](folder.md).
