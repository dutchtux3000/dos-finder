# Info

Modeless window in `src/app/info.c`. File → Get Info (Ctrl+I), and File → Image information on a picture, open it for the primary selected file, folder, or volume. The same path raises and refreshes that window. File → Close and the close box dismiss it.

`file and folder info.png` is the chrome reference. Version, the comment box, and the old Locked checkbox are omitted.

Follow [UI-SPEC.md](../UI-SPEC.md) for the group and the checkbox.

## Frame

The title bar reads `Info: <name>` using the file, folder, or volume name.
Refreshing an existing Info window also refreshes its title.

`ui_window_create(UI_WK_DIALOG, "Info", …)`. Width is `UI_INFO_W` (400). Height is `UI_INFO_H` (276), plus `INFO_IMAGE_EXTRA` (78) when the Image group is shown, so a picture is 400×354. The first window is centered. The next one steps 20 px right and down, and clamps to the screen. Close box. No grow box, no zoom box, no scrollbars. At most eight Info windows. The ninth alerts “Too many windows to open.”

## Rows

Pad is `INFO_PAD` (16).

- Icon at `(16, 12)`, then the name in `PC8x14`, vertically centered on the icon, ellipsized to the right pad.
- Five rows from y 64, 20 px apart: Kind, Size, Where, Created, Modified. Labels are right-aligned to a shared colon column. Values are `PC8x14`, 8 px to the right of that column, and ellipsized to the right pad.
- File attributes group at y 176, height 62, inset by the pad. Title “File attributes”. Hidden for a volume. Two columns: Read only and Hidden, then System and Archive. Each box is the 12×12 checkbox. A click writes that DOS attribute immediately. There is no confirm. The pressed box fills black and draws the mark in white.

Kind is Folder, Text, Application, Document, Picture, Sound, hard disk, floppy disk, or CD-ROM.

A file size uses the list-view form (`123`, `4.00K`, `2.00MB`, `1.00GB`). Bytes stay whole. KB and up show two digits after the decimal. A folder size is an item count. A volume size matches the folder info strip (`4.00MB in disk, 512.00K available`). A floppy or CD-ROM that has not been listed leaves Size blank and the name unlabeled (`A:`). After that listing succeeds, Size uses the stored totals and the name is `A: (LABEL)` when the disc has a label. Where is the parent folder. An item in a volume root uses the volume caption. A volume’s Where is its root (`C:/`). Dates are `Sat, Jan 14, 2023, 3:38 PM` when known, otherwise `-`. Created is the filesystem birth time when the disk has one.

Checking Read only on an open document sets that editor read-only. Clearing it makes the editor writable again.

## Image group

Shown for a picture, under File attributes, with 16 px between the groups. Same group height and the same title seat. Two rows: Pixel size (`640 x 480`) and Color depth (`8-bit, palette` or `24-bit`). Unknown values are a normal dash (`-`). The numbers come from the source header. Opening Info does not decode the pixels. File → Image information opens this window and leaves the picture open.

Created and Modified use the selected date and 12/24-hour time formats
from Settings, in local time. An open Info window follows live format
previews and Cancel without querying the file again. Unknown dates show `-`.
