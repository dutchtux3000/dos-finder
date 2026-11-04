# UI specification — DOS Finder

Authoritative pictures: [references/ui/](references/ui/). Pixel tokens, patterns, and widget behavior come from [DESIGN.md](DESIGN.md) § finderui. If a PNG and this file disagree by ≤2 px, prefer the table below. Dialogs are **centered** on 640×480 (not necessarily the PNG’s absolute x/y).

Toolkit: custom **`finderui`** on MGRX primitives. **Do not use GrGUI.** Paint only `GrBlack()`, `GrWhite()`, and 2-color `GrBitmap` patterns. Font v1: `GrFont_PC8x14` (`PC8x8` allowed in tight strips). Default video is 640×480; optional VESA 800×600 / 1024×768. Dialogs stay centered on the live `GrScreenX()` × `GrScreenY()`.

## Visual spec files

| PNG | Chrome to match |
| --- | --- |
| `Desktop.png` | Dithered desktop, menu bar, right-column icons, Trash at bottom |
| `Files Window.png` | Folder chrome, info strip, icon grid, scrollbars, grow box, zoom box |
| `Multiple Files Window.png` | Overlap; active striped title vs inactive white title |
| `Menu.png` | Pulldown border, 2 px shadow, inverted title, dotted disabled Print |
| `About Dialog.png` | Historical reference only. Shipping About is a single column (icon, bold version, credits, MGRX, mode, physical memory and memory used by the program). No Apple marks. |
| `Alert Dialog.png` | Double-line frame, left icon, default OK ring |
| `Confirm Dialog.png` | Cancel left, default right; selected-icon invert |
| `Open Dialog.png` | SFGetFile layout (v1 dir control is a parent-walk **button**, accepted delta) |
| `Save dialog.png` | Same navigator + “Save this document as:” field |
| `Text Editor Or Viewer.png` | Document window; File+Edit while editor is frontmost |
| `file and folder info.png` | Info window chrome and field rows. Omit Version and the comment box |
| `Scrollbar-display.png` | Idle scrollbar = white track; active = 50% dither + white thumb with black border |

**File menu visual delta (Key Decision 22):** screenshot match is **chrome and metrics**, not item-for-item `Menu.png`. v1 keeps Mac order for rows we ship (New Folder, New text file, Open, Print disabled, Close, Get Info, Duplicate, Rename…) and **appends** Copy To…, Move To…, Delete…. Extract sits under Open. It is disabled unless a `.ZIP` file is selected in the front folder or on the desktop. When it runs, it creates a folder named from that zip without `.ZIP` and writes every entry into it. On a writable disk the folder is beside the zip. On a CD-ROM, or when that folder cannot be written, Extract asks for a folder with the choose-folder picker before it writes. Only the parent changes. Cancel writes nothing. A chosen folder that is also read-only asks again. The zip file stays. Compress sits under Extract. It is enabled when a file or folder is selected. It writes one zip named from the first selected item's 8.3 stem plus `.ZIP`. On a writable disk the zip is beside that item. On a CD-ROM, or when that folder cannot be written, Compress asks for a folder the same way. Only the parent changes. Cancel writes nothing. A chosen folder that is also read-only asks again. A file is stored under its name. A folder is stored under its name with its contents. The sources stay. If that zip already exists, Confirm asks Merge, Cancel, or Replace. Eject is omitted from the Special menu. Get Privileges / Page Setup / Print Catalog are **omitted**. Get Info opens a modeless Info window. Rename is a DOS extra (prompt with 8.3 field; one item). **New Folder** uses that same prompt before `mkdir`, prefilled with `NEWFOLDR` (Cancel or an empty name creates nothing; an existing name Alerts). **New text file** opens the text editor on an empty untitled document (no shortcut; Ctrl+N stays New Folder). **Quit** is on the Apple menu under About (separator above); Confirm before exit.

**Edit menu (folder or desktop):** Cut (Ctrl+X), Copy (Ctrl+C), and Paste (Ctrl+V) apply to the selected files and folders. Copy remembers them. Cut remembers them, and the next Paste moves them, then the cut is spent. Paste goes into the front folder, or into the Desktop folder when the desktop is front. Paste into the folder that already holds those items duplicates them (`NAME.001`). A disk cannot be cut or copied. Nothing selected, or Paste with an empty file list, beeps. Pasting a folder into itself, or into a folder inside it, is refused. This list is separate from the editor text clipboard.

**View menu (v1, user decision 2026-08-28):** by Icon (default, checked in icon view), by Name, by Size, by Kind, by Date. The last four switch the **frontmost folder window** to list view and set that column. From icon view the column starts ascending. Choosing the same column again in list view reverses it. by Icon only changes the view. Desktop frontmost: by Icon checked; list items disabled. Refresh sits under those rows. F5 and Ctrl+R reload the front folder window (any path) or, when the desktop is front, the desktop. Names that are still there stay selected. The row is disabled when Info, Settings, or the license window is front. No screenshot for list view — homage spec in this file.

**Menu glyph:** original **12×12 “DF” monogram** in `gfx/glyphs/df.png`, not a fruit. A shortcut is the text `Ctrl+` and the letter, as in `Ctrl+A`, with 12 px of clear space to the right of that letter. A function-key shortcut is the key name, as in `F2` or `F5`, right-aligned the same way. The menu check (`check.png`) is a square that fits in the left of a 16 px row. Every item label starts after that square, so a check does not shift the text. A pulldown button draws `gfx/glyphs/down.png` on the right. Edit a PNG and rebuild.

## Pixel metrics (`ui_metrics.h`)

Logical pixels at 640×480.

| Token | Px | Notes |
| --- | --- | --- |
| `UI_SCREEN_W` / `UI_SCREEN_H` | `GrScreenX()` / `GrScreenY()` | actual mode (default request 640×480) |
| `UI_MENUBAR_H` | 20 | white; 1 px black rule inside the 20 |
| `UI_MENU_PAD_X` | 8 | |
| `UI_TITLEBAR_H` | 19 | |
| `UI_CLOSEBOX` | 11 | 8 px from inner left, 3 px from title top |
| `UI_CLOSEBOX_INSET` | 8 | 1 px gap, 6 px stripe, 1 px gap |
| `UI_ZOOMBOX` | 11 | same size as close box; 8 px from inner right, 3 px from title top |
| `UI_ZOOMBOX_INSET` | 8 | |
| `UI_ZOOMBOX_INNER_W` / `_H` | 7 / 7 | inner rect shares the outer top-left; bottom sits on a pinstripe |
| `UI_ZOOM_MARGIN` | 2 | inset around a maximized window (below the menu bar) |
| `UI_INFOSTRIP_H` | 20 | counts in `PC6x8`, then a double rule (black, 1 px white, black) |
| `UI_SCROLL_W` | 16 | |
| `UI_GROWBOX` | 16 | overlaps both bars, bottom-right |
| `UI_ARROW` | 16 | scrollbar arrow button |
| `UI_FRAME` | 1 | black outer frame |
| `UI_WINDOW_MIN_W` / `_H` | 128 / 80 | |
| `UI_ICON` | 32 | 32×32 1-bit + mask |
| `UI_ICON_LABEL_H` | 24 | |
| `UI_ICON_GRID_W` / `_H` | 80 / 64 | folder icon cells |
| `UI_DESK_RIGHT` / `UI_DESK_GAP` | 24 / 8 | inset so two-line labels stay on-screen |
| `UI_SHADOW` | 2 | drop shadow offset |
| `UI_DIALOG_FRAME` | 3 | black, white, black |
| `UI_BTN_H` / `UI_BTN_W` | 20 / 62 | |
| `UI_DEFAULT_RING` | 3 | extra outline around default button |
| `UI_MENU_ITEM_H` / `UI_MENU_SEP_H` | 16 / 6 | |
| `UI_MENU_MIN_W` | 160 | |
| `UI_DIALOG_W` | 420 | Alert/Confirm |
| `UI_DIALOG_H_ALERT` / `_CONFIRM` | 140 / 140 | |
| `UI_DIALOG_H_PROMPT` | 160 | Rename (name field) |
| `UI_DIALOG_ICON` | 32 | |
| `UI_DIALOG_ICON_X` / `TEXT_X` / `TEXT_Y` | 20 / 64 / 24 | |
| `UI_DIALOG_BTN_Y_OFF` / `BTN_GAP` | 28 / 16 | |
| `UI_ROUND_R` | 4 | button corner radius |
| `UI_PROGRESS_W` / `_H` / `BAR_H` / `BAR_X` | 360 / 120 / 12 / 16 | |
| `UI_BOOT_W` / `_H` / `BAR_X` | 360 / 108 / 24 | startup splash panel |
| `UI_ABOUT_W` / `_H` | 460 / 244 | single-column About; 232 when the CPU line is omitted |
| `UI_LICENSE_W` / `_H` | 560 / 320 | license text window |
| `UI_PICKER_W` / `_H` | 420 / 280 | Save is +40 for the name field |
| `UI_PICKER_LIST_H` | 16 | |
| `UI_PICKER_DIRBTN_W` / `_H` | 160 / 20 | parent-walk button |
| `UI_PICKER_BTN_W` | 80 | Eject / Drive / Open / Cancel |
| `UI_FIELD_H` | 16 | |
| `UI_SCROLL_THUMB_MIN` | 16 | |
| `UI_LIST_ROW_H` / `UI_LIST_HEADER_H` | 16 / 16 | list view |
| `UI_LIST_ICON` | 16 | Name-column icon |
| `UI_LIST_COL_NAME` / `_SIZE` / `_KIND` / `_DATE` | 200 / 72 / 88 / 72 | Date `MM/DD/YYYY` |
| `UI_LIST_ROW_H` / `UI_LIST_HEADER_H` | 16 / 16 | list view |
| `UI_LIST_ICON` | 16 | Name-column icon |
| `UI_LIST_COL_NAME` / `_SIZE` / `_KIND` / `_DATE` | 200 / 72 / 88 / 72 | Date `MM/DD/YYYY` |

Document window default: **440×280** outer (content 422 px = 52 columns of PC8x14).

## Patterns (`GrBitmap`, always 8 px wide)

| Name | Bits | Use |
| --- | --- | --- |
| Desktop | 8×8; default `AA`, `55` | desktop, aligned to screen (0,0). Settings chooses one of ten patterns (the last two are diagonal lines in each direction) and one EGA background (default white). Ink is black, or white when the background is black. |
| Title stripes | six 1 px lines | **active** title only. 3 px white under the top frame, then a black line every other row. Lines stop for the title and for a 1 px gap around the close and zoom boxes. A 6 px piece of each line sits between the frame and each box. Window-aligned, not a screen fill. |
| Scroll track | `AA`, `55` 50% dither | active (scrollable) page region; idle track is white |
| Disabled text | stamp black, AND 50% white | dotted Print in `Menu.png` |

## Menu bar + pulldowns

- Always 640×20 at (0,0). Left glyph, then File, Edit, View, Window, and Special. A document in front uses File, Edit, and Window. Window lists every open window, front of the stack first. Maximize is the first row, then a separator. It is enabled when the front window has a zoom box, the same moment the title bar can zoom it. Choosing it fills the screen the way that box does. When that window is already zoomed the row reads Restore, and choosing it returns the window to its previous size. Choosing a window row brings that window forward. The front window is checked. With the desktop front, no row is checked. No windows open shows one disabled row, Empty.
- Clock on the right. Default is the local 24-hour time (`HH:MM`). A click switches to the date (`DD-MM-YYYY`); another click switches back to the time. That choice is not saved. **Show seconds** in Finder Settings appends `:SS` while the time is showing.
- Open: invert title (black pill, white text); white panel directly under that pill (left edges aligned), 1 px border, 2 px black shadow drawn first.
- Disabled: dotted/gray. Highlight: invert row. Ctrl+letter works while open and then closes the menu. Alt opens the Apple menu (index 0) with no row highlighted. Left and Right switch menus and clear the highlight. Up and Down move the inverted row, skipping separators and disabled items. With nothing highlighted, Down selects the first item that can run and Up selects the last. Home and End jump to those ends and stop there. Return runs the highlighted item (close, then the command), the same as releasing the mouse on that row. Return with nothing highlighted does nothing. Esc closes. A disabled item from the mouse beeps and does not run.
- Shortcut: the text `Ctrl+` and the letter (`Ctrl+N`, `Ctrl+O`, `Ctrl+I`, …), drawn in the row color. 12 px of clear space sits to the right of that letter. Delete is the text `Del` with the same right inset. Checkmark: square `gfx/glyphs/check.png`, 2 px inside the left edge of every row. Labels start 2 px after that square on every item, checked or not. The check is a 16-color image baked like the menu-bar icon. A highlighted row inverts each opaque pixel to its EGA complement.

## Windows

- Overlapping, not tiling. Front: six pinstripes, close box, zoom box, and a white lozenge around the centered title (truncate with `...` if needed). Back: white title, no stripes, no close box, no zoom box. A click there brings the window forward.
- Close: press-inside/release-inside. While the pointer is down inside the close box, that 11×11 control is the pressed glyph (a vertical and a horizontal stroke with a 3×3 white center, and a two-pixel diagonal tick in each corner). Dragging outside restores the idle box.
- Title drag: a 1 px XOR outline of the window frame follows the pointer. The window stays put until the button is released, then it moves once. The outline cannot cross above the menu bar.
- Grow: the same XOR outline shows the new size. The window changes size once on release. The size is clamped to the window minimum and to the screen. **Show window while dragging** moves and resizes the real window on every step instead. That box starts unchecked.
- Zoom box (`Files Window.png`, right of the title bar): idle is an 11×11 outer square with a 7×7 inner square sharing the top-left corner. The inner bottom edge is the fourth title pinstripe. Folder and document windows have it; dialogs do not. Press-inside/release-inside toggles: first click sizes the window to fill the screen below the menu bar with a `UI_ZOOM_MARGIN` (2 px) inset on all sides (`x=2`, `y=UI_MENUBAR_H+2`, `w=UI_SCREEN_W-4`, `h=UI_SCREEN_H-UI_MENUBAR_H-4`) and remembers the previous rect; second click restores that rect so the window can be dragged again. Dragging the title bar of a maximized window also restores the previous size and then moves that unmaximized window with the mouse. While the pointer is down inside the zoom box, the inner square is replaced by the same pressed glyph as the close box. Dragging outside restores the idle box.
- Grow box on top of both scrollbar ends (`Files Window.png`).
- Thumb: `max(UI_SCROLL_THUMB_MIN, track_len * visible / content)`; white fill with 1 px black border. If content ≤ visible, white track only (no thumb). Active track is 50% dither (`Scrollbar-display.png`). Page-click: `visible - 16`. Arrow: 16 px. Holding an arrow repeats that step until that end of the file or list, or until the button is released (250 ms, then every 50 ms). The held arrow button is filled black and its triangle is white. The Open/Save list uses the same hold, one row at a time. Dragging a scrollbar thumb moves the content with the pointer when **Show contents while scrolling** is checked. That covers a folder, a picture, a document, the license window, and the Open/Save file list. Unchecked, the thumb moves and the content changes once on release.
- Cap: 16 windows, **8 folders**. 9th folder or 17th window: Alert **“Too many windows to open.”** and refuse.
- Folder info strip (`Files Window.png`): `N items`, `X in disk`, and `Y available` in `PC6x8`, left, center, and right. When that open folder or drive cannot be written, `gfx/glyphs/folder_lock.png` sits at the left pad, before `N items`. The strip does not invert it. Icons inside that window do not draw a second lock. In a window that can be written, a read-only file or folder draws `gfx/glyphs/icon_lock.png` at the lower right of its icon in icon view. In list view a folder draws `folder_lock.png` and a file draws `icon_lock_16.png`. A selected icon inverts that badge.

## Desktop icons

Right column, top to bottom: present volume icons labeled from the disk (`C: (MS-DOS)` when the volume name is MS-DOS; `C:` if unlabeled), then files and folders from the install-dir `DESKTOP` folder, Trash at `y = UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4`. Overflow wraps left. Hard disks, floppies (`A:`/`B:`), and CD-ROM drives each have their own 32×32 icon. Original 16-color art (`gfx/icons/`, VGA palette, transparent outside the art). Not Apple ICN#. A read-only file or folder draws `gfx/glyphs/icon_lock.png` at the lower right when the Desktop folder can be written. Drive icons do not draw that badge. A selected icon inverts it.

**Selection invert:** each opaque pixel is remapped to its EGA complement, and the label becomes a black lozenge with white text (`Confirm Dialog.png` Saved HD).

Drag on empty desktop draws the same 1px marquee as a folder icon view. Icons whose bitmap or caption the box touches become selected. A plain drag replaces the selection. Shift or Ctrl keeps the current selection and the box adds. The anchor becomes the first icon in the box when there was none.

## List view (no PNG — System 6 homage)

Per-window; default **icon view**. White content; header strip with 1 px rule and vertical column rules; active sort column **underlined** plus a 5×3 triangle (up=asc, down=desc). Rows 16 px. Name: 16×16 icon + label. A read-only file or folder draws `gfx/glyphs/icon_lock.png` at the lower right in icon view when the open folder can be written. In list view a folder draws `folder_lock.png` and a file draws `icon_lock_16.png`. A selected icon or row inverts it. Size: files as bytes/`nK`, folders `—`. Kind: `Folder` / `Text` / `Application` / `Picture` / `Document`. Date: `MM/DD/YYYY`. Selected row: full-row invert (no separate focus ring). Click header to sort (first click on a new column → asc and enter list view; click again → toggle dir). Folders stay above files. Name, size, kind, and date sort inside each group, and descending does not move files above folders. Shift-click selects the **range** from the anchor and clears rows outside it. Ctrl-click toggles that row. Ctrl+Shift-click adds the range. The anchor stays on a Shift range and moves on a Ctrl toggle. A column sort keeps the anchor on the same file. **No marquee in list view.** Double-click opens. Drag ≥ 4 px from a selected row uses the same drop rules as icon view. A click on a selected row selects only that row when the pointer is released without moving.

## Keyboard icon walking

Arrows **move the selection** (the inverted icon or list row). Shift+arrows extend (icon view: union in that direction; list view: range). Enter / Ctrl+O opens the primary selected item. Esc **clears selection**. Type-to-select **skipped**. Tab among windows **skipped**. Walk desktop when no folder/document is frontmost; else walk the frontmost folder (grid or list order). Document frontmost → editor keys only. Tab and Ctrl+I share key code 0x09. Get Info runs only when Ctrl is held, so Tab is not a shortcut. First arrow with nothing selected picks the first item in walk order.

## Drag-and-drop (Key Decision 21)

1. Press on an **unselected** icon: select it first (deselect others unless Shift or Ctrl). Shift selects the range from the anchor. Ctrl adds the icon. Ctrl on a selected icon turns it off when the pointer is released without a drag.
2. Move **< 4 px** before release: click (or double-click if within the double-click threshold, default 500 ms).
3. Empty content + move ≥ 4 px: marquee.
4. Icon + move ≥ 4 px: `UI_TRACK_DRAG_ICON`, XOR outline ghost.
5. Drop targets (front to back): Trash, desktop volume, desktop folder, folder icon inside a window, folder-window content, empty desktop (`DESKTOP` folder). Else cancel.
6. No modifier: **move** same volume letter, **copy** across. Ctrl: force copy. Dragging an entry out of a zip copies it and leaves the entry in the archive. A drag inside that zip still moves. File → Move To… and Edit → Cut then Paste move an entry out. Trash: Confirm then delete.

## Dialogs

All modal: `UI_DIALOG_FRAME` + shadow, centered. Outside click: beep, no dismiss (Progress Cancel excepted).

- **Alert** (`Alert Dialog.png`): icon left, message, one default OK, Enter = OK. Information uses `info.png`. An error uses `error.png`. Confirm and Prompt keep the question-mark `alert.png`.
- **Confirm** (`Confirm Dialog.png`): Cancel left, default right; Esc = Cancel (aborts entire file op). The ring starts on the right button. Tab, Right, and Down move it to the next button. Left, Up, and Shift+Tab move it to the previous button. The row wraps. Return uses the button that has the ring. Three-button and four-button confirms use the same keys, in left-to-right order.
- **Prompt:** Confirm chrome plus an 8.3 name field. The field starts focused and owns the keys, including the arrows. Tab focuses the field and does not walk the buttons. While the field is focused, Return accepts a valid name on the default button. Clicking a button focuses that button; the arrows then move between the buttons, and Tab returns to the field. Esc = Cancel. An empty or invalid name beeps and stays open.
- **Progress:** Copy, Move, Delete, and Discovering. The headline is the verb plus “N of the M files” (files and folders counted together). Copy and Move show From and To, with the colons in one column. Delete and Discovering show one “File :” line. Cancel sits on the bar’s row at the right, and the bar stops before it. Discovering leaves the bar empty. While the tree is scanned the headline’s two numbers are the items found so far. A path that does not fit the text inset (window width minus 24) is cut from the middle, keeping the start of the location and the file name. Pump `GrEventRead` + `GrEventCheck` (no `GrEventWait` timeout).
- **About:** modeless window (`UI_WK_DIALOG`, 460×244); title “About DOS Finder”; close box; no scrollbars/grow/zoom. The 32×32 DOS Finder icon sits at the top left of the content. To its right, “DOS Finder version 1.0.0” (`FINDER_VERSION`) in normal PC8x14, the same face as the window title, vertically centered on the icon. One column under that, in PC8x8 like the file-window column headers, aligned with the version: “DOS Finder contributors”; a blank line; “Graphics: MGRX (mgrx.fgrim.com)”; the live mode (`800 x 600 8-bit (256 colors)`, no comma); a blank line; “DOS version: 6.22” on DOS or “There is no DOS” on Linux; “CPU:” and the processor; a blank line; “Physical memory available” and “Memory used by DOS Finder”. Memory uses the file-size scale with a space before the unit (`256.00 K`, `1.12 MB`, `46.97 GB`, `1.00 TB`). On DOS the physical line is the installed RAM from BIOS INT 15h AX=E801h (AH=88h when that call fails), taken at startup and kept for the run. The DPMI remaining-physical reading is used only when both calls fail. The program line is how far `sbrk(0)` has moved since then. On Linux the physical line is the host total and the program line is this process’s resident size. The DOS version is the true version (`_get_dos_version(1)`): the high byte is the major version and the low byte is the minor, printed with two minor digits (`5.00`, `7.10`). DOS processor names are 80286, 80386, 80486, and Pentium or higher. Linux uses the `model name` from `/proc/cpuinfo`, cut with “...” when it is wider than the column (16 px before the content’s right edge). A failed read leaves the CPU line out and the window is 232 px tall. The License and Attribution button stays one row under the last line, on the same column. Pressing it draws the face down. Releasing inside the button opens the window. No memory bars, no “32-bit DPMI” line, no Apple copy.
- **License and Attribution:** opened by the button in the About window. Modeless window (`UI_WK_TEXT`, 560×320); title “License and Attribution”; close box, grow box, zoom box, and both scrollbars. The content is a read-only text area in PC8x14. Up, Down, Left, Right, Page Up, Page Down, Home, and End scroll it. A second click raises the existing window. The text is the `LICENSE` file, turned into `build/gen/license_text.h` at build time and linked into the executable. It is the DOS Finder MIT license plus short notices for the libraries the program uses.
- **Info** (`file and folder info.png`): modeless window (`UI_WK_DIALOG`, 400×276); title “Info”; close box; no scrollbars, grow, or zoom. Get Info opens it for the primary selected file, folder, or volume. The same path raises the existing window. Content is the item icon and name, then Kind, Size, Where, Created, and Modified. Under Modified, a framed group named File attributes has checkboxes for Read only, Hidden, System, and Archive. Each box reads and writes that DOS attribute. The group is hidden for a volume. Checking Read only on an open document makes that editor read-only; clearing it makes the editor writable again. Version and the comment box are omitted. A file size uses the list-view form (`123`, `4.00K`, `2.00MB`, `1.00GB`). Bytes stay whole. KB and up show two digits after the decimal. The scale continues through GB and TB. A folder size is an item count. A volume size matches the folder info strip (`4.00MB in disk, 512.00K available`). A floppy or CD-ROM that has not been opened leaves Size blank and the name unlabeled (`A:`). After that drive’s listing succeeds, Size uses the stored totals and the name is `A: (LABEL)` when the disc has a label. Where is the parent folder. An item in a volume root uses the volume caption (`C:` or `C: (label)`). A volume’s Where is its root (`C:/`). Dates are `Sat, Jan 14, 2023, 3:38 PM` when known, otherwise `-`. Created is the filesystem birth time when the disk has one.
- **Settings:** modeless window (`UI_WK_DIALOG`, 448×380), centered and fitting 640×480; title “Settings”; DF menu **Settings...** under **About DOS Finder...**. A second command raises the existing window. A narrow framed list at left fills the height above the footer and selects General, Screen, Mouse, and Keyboard. Four evenly spaced cells use the file window’s 32×32 icons with centered PC6x8 names underneath, and full-cell inverted selection. General opens first. Clicking a row closes an open pulldown and changes pages. With the icon box focused, Up and Down change the page. The right side uses titled frames: Desktop and Performance on General, Screen, Mouse and Double-click test on Mouse, and Key repeat, Blink rate, and Test on Keyboard. A full-width separator precedes the shared footer, with Defaults on the left and OK, Cancel, Apply on the right. Defaults loads factory values for the visible page only; it previews the General live settings immediately, and keeps the other values in the draft until OK or Apply. Cancel still restores the saved values. Screen defaults choose 640×480 and 16 colors when available, otherwise a supported depth. Screen stacks the Resolution and Colors pulldowns. Resolution lists each size the current driver reports, at least 640×480, smallest first (`640 x 480`). Colors lists only the depths that size has: 16 colors, 256 colors, 16-bit, or 32-bit. Linux keeps 640×480, 800×600, and 1024×768. A size on screen that is not in the list reads Custom. The closed button shows that choice with a down arrow on the right. The open list marks that choice with the menu check, and every label starts after the check. A highlighted row inverts the check. The Open and Save folder list keeps its icons and does not draw the check. Each opens like the folder button in Open and Save: the list covers the button, the opening release does not choose, a drag onto a later row or a later click does, and Esc or a click outside closes the list. Up, Down, Home, End, and Return move through the open list. A failed mode still falls back and leaves the window open. Mouse has Speed and Double-click sliders (100–900 ms in 100 ms steps). A square Test control sits in its own group below those sliders. Clicking it twice reports whether the draft threshold counts as a double-click. The keyboard skips that square. General has two-row color and pattern swatch grids, a square preview of that background with a small white bar across the top for the menu bar, and the **Show seconds** checkbox. Below those, General has **Show window while dragging** and **Show contents while scrolling**. Show seconds shows or hides `:SS` on the time immediately. While the date is showing, the next click back to the time uses the new setting. Show window while dragging moves or resizes the real window on every step; unchecked (the default) draws the XOR outline for both. Show contents while scrolling moves a folder, a picture, a document, the license text, or the Open/Save file list with the scrollbar thumb; checked is the default. Unchecked, the thumb moves and the content jumps when the button is released. Arrow clicks and page clicks still scroll on that click. Both window behavior boxes take effect immediately, so the settings window itself can be dragged to try the window box. OK and Apply save `FINDER.INI` and apply; Cancel, the close box, and Esc discard the draft and put the saved clock, drag, and scroll choice back. Esc closes a pulldown first. One control owns the keys. Tab and Shift+Tab walk the icon box, the current page’s controls, then Defaults, OK, Cancel, and Apply. General walks Color, Pattern, Show seconds, Show window while dragging, and Show contents while scrolling; Screen walks Resolution and Colors; Mouse walks Speed and Double-click; Keyboard walks Delay until repeat, Key repeat rate, Blink rate, and its test field. The chain wraps. The window opens with the ring on OK, so Return still saves and closes until the ring moves. Return or Space runs the focused control. On a button, pulldown, or checkbox, Right and Down move next and Left and Up move back. On a slider, Left and Right change the value and Home and End go to the ends. On a color or pattern row, Left and Right change the swatch. Up and Down move to the previous or next control. A click focuses that control. A click on the Test square does not. While a pulldown is open it keeps every key. Keyboard has three mouse-style sliders: Delay until repeat (Long to Short: 1000, 750, 500, 250 ms, Off; default 250), Key repeat rate (Slow to Fast: 2, 6, 10, 15, 20, 30 per second, Off; default 20), and Blink rate (Slow to Fast: Off, 800, 500, 300, 200 ms; default 500). The plain-text test field uses draft repeat and blink timing; other controls keep saved timing until OK or Apply. The `keydelay`, `keyrate`, and `blink` INI keys store those values, with 0 for Off on any of the three sliders. Delay Off and rate Off independently remove Finder’s delay and repeat throttling. The fastest available input still depends on the host; DOS requests the BIOS minimum delay (250 ms) and maximum rate (30/sec) for Off. Missing keys use defaults and unsupported values snap to the nearest step. Editor and text-field carets alternate visible and hidden for the selected blink interval; Off keeps the caret visible, and selections have no caret. Idle waits wake for the next blink. On DOS, startup and Apply set BIOS typematic through INT 16h AX=0305h; quitting retains the saved rate. While the test field owns focus it filters the fastest BIOS repeat stream and restores saved typematic on leaving. Linux filters repeated key events using the saved delay and rate without changing the X server; a different key or a quiet gap longer than the delay (250 ms when delay is Off) starts a new press.
- **Open/Save:** directory **pulldown** (folder name, down arrow on the right). Eject disabled. Drive cycles volumes. Save: inverted 8.3 field. One control owns the keys. Tab walks the directory button, the list, the Save name, Eject, Drive, Open or Save, and Cancel. On a button, Right and Down move next and Left, Up, and Shift+Tab move back. The ring follows that focus. While the Save name is focused, the ring stays on Save and Return still saves. Up and Down stay in that name. A click selects a row. A double-click or Return on a folder opens it and leaves the dialog up. In choose-folder, the Open button confirms the folder on screen. Return on a selected file in Open still opens it. Return on the focused button runs that button.
- **Boot:** after graphics mode is up, full-screen desktop dither with a centered dialog-chrome panel (double frame + 2 px shadow). 32×32 DF program icon at the top-left of the panel, “DOS Finder” to its right, PC8x8 status line, determinate bar. Steps: set video mode, sandbox/volumes, load icons and cursors, scan Desktop folder, build the desktop. First frame and expose paint the whole splash; later steps dirty only the status line and bar. Dismissed before the first desktop `ui_frame`. No Apple marks.

## Redraw

Full-frame from a backbuffer (`GrSaveContext` stack struct; `GrMouseBlock` around `GrBitBlt`). Dirty flag; wait when idle; poll while tracking/progress. The menu-bar clock is the exception: when only its text changes, that rectangle is redrawn in the backbuffer and blitted by itself. A shorter string also clears the digits it replaced.
