# Step 4 — File viewer / editor

In-process text viewer then editor, matching `Text Editor Or Viewer.png`. Open/Save dialogs. About DOS Finder with real memory stats.

Contract: [DESIGN.md](../DESIGN.md) § Editor. PRs: [BUILD-PLAN.md](../BUILD-PLAN.md) **PR14–PR15** (Open/Save dialogs are PR13 in Step 3). Encoding/wrap: Key Decisions 12 and 23. When a document is frontmost, icon-walking keys are **off** (editor handles arrows).

## In-process

Not a second EXE. When a document window is frontmost the menu bar is **File + Edit**, then **Window**. A folder, a dialog, or the desktop uses File, Edit, View, Window, then Special.

## Window and wrap

- Default outer size **440×280**. Content width 422 px = **52** columns of `PC8x14`.
- Wrap **off**. Horizontal scrollbar is real chrome; idle track (no thumb) when lines fit.
- Both scrollbars always drawn (inactive = white track, no thumb).
- Zoom box on the title bar (same as folder windows): click to fill the screen below the menu bar with a 2 px margin; click again to restore the previous size.

## Fixture `assets/WELCOME.TXT`

- Tracked project copy. Do **not** ship the Infinite Macintosh paragraph visible in `Text Editor Or Viewer.png` (copyright).
- Hard-wrapped **≤52 columns**, **CRLF**.
- The build copies it to `dosroot/C/WELCOME.TXT` and `dosroot/C/DESKTOP/WELCOME.TXT`. `dosroot/C` is gitignored.
- Design’s boxed text is the normative content.

```
# Welcome to DOS Finder

DOS Finder is a file manager for DOS. Disks,
folders, and files sit on a desktop of overlapping
windows, in the style of classic System 6.

Double-click this file to read it. Close the
window with the box at the left of the title, or
choose File, Close (Ctrl+W).

## Desktop

The icons on the right are your disks. Open one
to see its files. Files you keep on the desktop
live in the Desktop folder next to the program.

- Drag a file onto a folder on the same disk to
  move it. Drag it to another disk to copy it.
- Hold Ctrl as you drop to force a copy.
- Drop on Trash asks, then sets the file aside.
- Drop a file on an empty part of the desktop
  to keep it there.
- Arrow keys move the selection. Shift adds
  more. Enter opens it. Esc clears it.

## Menus

- Click a menu title. It stays open until you
  pick an item, click elsewhere, or press Esc.
- Alt opens the DF menu. Ctrl+Q quits.

## Files

- **New Folder** (Ctrl+N) asks for a name, then
  makes that folder.
- **New text file** opens an empty document.
- **Open** (Ctrl+O) opens the selection, or asks
  you to choose a file.
- Double-click a folder to open it.
- Double-click a text file to edit it.
- **Get Info** (Ctrl+I) shows the size, the
  dates, and the DOS attributes.
- **Duplicate** (Ctrl+D) copies the selection.
- **Rename** (F2) asks for a new 8.3 name.
- The Delete key asks, then moves a hard-disk file or folder into
  the Trash. Shift+Delete asks, then deletes that item. A zip
  entry, a floppy, and a CD-ROM are deleted after you confirm.

## Edit

Cut, Copy, and Paste are Ctrl+X, Ctrl+C, and
Ctrl+V.

- On the desktop or in a folder they act on
  files. Paste puts them in the front folder,
  or on the desktop when that is in front.
- In a document the same keys cut and copy text.

## View

- **by Icon** shows icons.
- **by Name**, **by Size**, **by Kind**, or
  **by Date** shows a sorted list.
- **Refresh** (F5 or Ctrl+R) reloads the
  front folder window or the desktop. On DOS,
  when `Z:\RESCAN.COM` or `Z:\SYSTEM\RESCAN.COM`
  exists, Refresh runs it for that drive first.

## Saving

- **Save** (Ctrl+S) writes the document.
- **Save As** asks for a short name such as
  NOTE.TXT.

## Settings

**DF, Settings** changes the screen size, the
mouse, and the desktop pattern.
```

## Load / save

- Open: double-click document, or File → Open (SFGetFile, PR13).
- Binary sniff: NUL in first `min(512, len)` bytes → Alert “This file does not look like text.” Do **not** open.
- Cap: `min(512 KiB, plat_mem_remaining() / 4)`. Too large → Alert; no truncated load.
- Load: accept CR / LF / CRLF; normalize internally to LF.
- Save: **always CRLF**. Save As uses SFPutFile; default `UNTITLED.TXT`; 8.3 field.
- Dirty close: Confirm Save / Don’t Save / Cancel. Quit is on the Apple menu (Ctrl+Q); Confirm “Are you sure you want to quit?” then dirty-document Confirm if needed.

## Editing

- Click-to-caret, drag-to-select, shift-click extend; double-click word. Chrome hit-tests before content (no accidental window drag).
- I-beam cursor over document content (`gfx/cursors/textcursor.png`, hot 4,9). Arrow elsewhere. Progress cursor (`gfx/cursors/progress.png`, hot 1,1) while Progress is open, including a picture load once that window is open.
- Keys: arrows, Home/End, PageUp/Down, Backspace, Delete, Enter (LF stored). Tab → 4 spaces.
- **Encoding:** CP437 / `GR_BYTE_TEXT`. Insert `0x20–0x7E`; ignore most C0 except Tab/Enter; drop UTF-8 multi-byte keys on Linux; store single-byte `0x80–0xFF`.
- Clipboard: `plat_clip.h` / `plat_clip.c` (MGRX API; X11 `GREV_CBREPLY` wait). Not linked into `test-fs`.
- Read-only if not writable. No hex editor.

## License and Attribution

A button in the About window, under the memory lines. Modeless `UiWindow` (`UI_WK_TEXT`, 560×320). Title **“License and Attribution”**. Close, grow, and zoom boxes, and both scrollbars. The content is a read-only light PC8x14 text area, the same face as the editor. Arrow keys, Page Up, Page Down, Home, and End scroll it. A second click raises the existing window. The text is the repo `LICENSE` file, generated into `build/gen/license_text.h` and linked into the executable. It holds the DOS Finder MIT license and short notices for the libraries the program uses.

## About

Modeless `UiWindow` (`UI_WK_DIALOG`, 360×222). Title **“About DOS Finder”**. Close box; no scrollbars, grow box, or zoom box. A second About command raises the existing window. Single column: 32×32 icon at the top left, normal PC8x14 “DOS Finder version ” plus `FINDER_VERSION` to its right, **Build date:** in PC8x8 with the local stamp and short git hash in PC6x8 directly under that line, and the year 2026 in PC8x8 4 px under the build date. Rows in a group are 12 px apart, with an extra 8 px before Graphics, before the DOS version, and before physical memory. Labels are PC8x8 and values are PC6x8: “Graphics:” and “MGRX (mgrx.fgrim.com)”, the live mode (`640 x 480 4-bit (16 colors)` / `800 x 600 8-bit (256 colors)` / `… 32-bit`), then “DOS version:” and “6.22” or “There is no DOS” in PC8x8 on Linux, “CPU:” and the processor, and physical memory available plus memory used by DOS Finder on the file-size scale (`1.12 MB`, `46.97 GB`) from `plat_mem_info()`. On DOS the physical line is the installed RAM from BIOS INT 15h AX=E801h (AH=88h when that call fails), taken at startup and kept for the run, and the program line is `sbrk` growth since then (DJGPP FAQ 15.2). On Linux those lines are the host total and this process’s resident size. The DOS version is `_get_dos_version(1)`: high byte major, low byte minor (`5.00`, `7.10`). The processor line is the libcpuid brand string when that string is not empty, otherwise the codename, cut to the column. A processor without the CPUID instruction keeps 80286, 80386, 80486, or Pentium or higher. On Linux a failed identification uses the `/proc/cpuinfo` model name. On DOS, when that name has no MHz or GHz, the first About open appends the nearest integer speed (` @ 33 MHz`, ` @ 66 MHz`, ` @ 300 MHz`). A 386 or 486 is timed with an instruction loop. A Pentium or later, including Pentium or higher, uses the time-stamp counter. A name that already contains a speed stays as it is. An 80286 stays as it is. Linux does not append a speed. A missing CPU line is left out and the window is 194 px tall. A 1 px rule sits 8 px under the last memory line, and the License and Attribution button stays 8 px under that rule. **No** memory bars, “32-bit DPMI” line, Apple copyright, “Macintosh”, or “Finder 6.1”. Credits: **TBD** (print “DOS Finder contributors” until named). Must mention MGRX (https://www.fgrim.com/mgrx/). Menu bar uses the DF monogram, not a fruit.

## Acceptance

- [ ] Double-click Welcome! opens a 440×280 document window with File+Edit menu bar. Fixture is original ≤52-col CRLF, not Infinite Macintosh copy.
- [ ] Mouse click-to-caret, drag-to-select; scroll; type; Save As via SFPutFile homage; reload (CRLF preserved).
- [ ] Binary file with NUL → Alert, not a corrupted editor.
- [ ] About DOS Finder shows DPMI or host memory numbers, no Apple copyright.
