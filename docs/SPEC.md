# DOS Finder — Product specification

Extracted from [DESIGN.md](DESIGN.md) (Approved 2026-08-28). Structs, overlay object-list rules, and the full PR text live there. This file is the product contract: what ships, what does not, and how to know a step is done.

## Problem

The user wants a graphical file manager that **runs in 32-bit DPMI DOS** and **looks like** classic Macintosh System 6/7 Finder (`docs/references/ui/`). The compiler is DJGPP (the request said “DGJJP”). Graphics are MGRX 1.5.1. The compile should be self-contained in the project (pinned toolchain + MGRX, not a system-wide DJGPP). Linux is for iteration; the product is DOS.

## Constraints

| Item | Constraint |
| --- | --- |
| Language | GNU C11 (`-std=gnu11`); no C++ |
| Target | 32-bit DPMI DOS (`FINDER.EXE` + `CWSDPMI.EXE`) |
| Host | Linux x86_64, Debian/Ubuntu-class, glibc; X11 demo `bin/finder-linux` |
| Graphics | MGRX 1.5.1 static; `INCLUDE_GRGUI=n`; JPEG/PNG/zlib off |
| Video | Request 640×480×4 bpp (default). Finder Settings lists modes the driver reports (at least 640×480; 16 colors, 256 colors, 16-bit, 32-bit) in `FINDER.INI`. On DOS, VESA is installed before the mode, including 640×480. Linux lists 640×480, 800×600, and 1024×768 when that depth is present. Command-line sizes and `FINDER_RES` are session overrides. A missing mode falls back to 640×480. Chrome is black/white; the desktop pattern may use one EGA color |
| Dual target | Shared application C; platform bits in `src/platform/` |
| Filenames | Display LFN if present; **creates are 8.3** |
| Linux FS | Sandbox at `dosroot/`; `dosroot/C` **is** DOS `C:\` |
| License | MIT app source; name MGRX; libraries keep their own licenses; no Apple trademarks/ROM assets |

## Goals

1. **Step 1 — Bootstrap.** Pin-fetch MGRX and DJGPP so Finder builds on Linux X11 and under DOSBox.
2. **Step 2 — UI library.** Custom `finderui` (not GrGUI): menu bar, pulldowns, overlapping System 6 windows, desktop icons, scrollbars, grow/close, Alert/Confirm.
3. **Step 3 — File management.** Open folder/drive, New Folder, copy/move/delete one or many (recursive), determinate progress with working Cancel, overwrite Confirm, errno Alerts.
4. **Step 4 — Viewer/editor.** In-process text viewer/editor; Open/Save dialogs; About with real DPMI/host memory stats.

## Non-goals (v1)

- Making the repo buildable in the **documentation** pass (no `src/` yet).
- GrGUI, JPEG, PNG, zlib.
- 16-bit real-mode DOS; Windows; Wayland; Linux framebuffer as shipping targets.
- Print, Page Setup, Print Catalog, Get Privileges, floppy Eject, disk Initialize/erase.
- A real Trash directory with Put Away / Empty Trash. Landed post-v1, 2026-11-14: each connected hard disk has a TRASH folder at its root.
- Icon Clean Up. Chrome stays black, white, and dither. Icons are 16-color VGA art. **List view is in v1. Keyboard icon walking is in v1.**
- Separate editor EXE; spawning `.EXE`/`.COM`/`.BAT`.
- Apple ROM fonts, Apple marks in About, copied ICN# icons.
- Network. VESA high-color as default. C99/C++ app dialect. gcc-from-source as default bootstrap.

## Visual spec

Authoritative pictures: [references/ui/](references/ui/). Shared chrome and widgets: [UI-SPEC.md](UI-SPEC.md). Application windows: [ui/](ui/). File menu **chrome** matches `Menu.png`; **items** follow Key Decision 22 (DOS extras at the bottom; some Mac rows omitted).

## User-facing behavior

### Desktop and windows

- Full-screen desktop (default 50% checkerboard; Settings can change the pattern and background color); 20 px white menu bar with 1 px black rule.
- Menus: Apple-position original **12×12 DF monogram**, File, Edit, View, Window, and Special. View offers Icon view and List view for folders, followed by a separator and sort commands for either layout or for desktop folders and files. Editor frontmost: File, Edit, and Window. A picture in front uses File and Image. A sound window in front uses File and Controls: Play or Pause (Space) and Stop (Ctrl+S). A CD window in front uses File, Controls, and Tracks. File Open lists the CD-ROM drives. Tracks lists the playable tracks of the selected drive. Track information opens Info, including from a folder or from Search. Window lists the open windows and raises the one you choose.
- Desktop icons, right column: live volumes labeled from the disk (`C: (MS-DOS)`), `DESKTOP` folder items, Trash at the bottom.
- Overlapping windows. Active title bar striped; inactive white. Close box, zoom box (folder/document; fills the screen below the menu bar with a 2 px margin, click again restores), grow box, 16 px scrollbars. Title-bar drag and the grow box draw a dotted XOR outline and apply it on release. Finder Settings can show the window itself while it is dragged or resized, and can keep a folder, picture, document, license text, or Open/Save list still until a scrollbar thumb is released.
- Selected icons: invert 32×32 + invert label (black lozenge, white text). List-view selection inverts the full row.
- Keyboard: arrows move the selection among desktop or frontmost-folder icons; Shift extends; Enter opens; Esc clears selection. Typing a name prefix selects the first match on the focused desktop or in the focused folder. No Tab-between-windows. Document windows use editor keys.

### File manager (Step 3)

- Double-click a folder or volume to open its folder window. The factory default is **Icon view**. Choose **View → List view** for the details list. Click a column header or choose a sort from the View menu to change the order.
- New Folder: prompt for an 8.3 name, prefilled with `NEWFOLDR`, then create that folder. Cancel or an empty name creates nothing. An existing name Alerts. Select the new icon.
- Duplicate: `NAME.001`…`999` (files and directories).
- Rename: File → Rename… (F2). **One** selected file or folder. Prompt dialog with an 8.3 name field (Cancel / Rename). Volumes, Trash, and the Desktop folder cannot be renamed. Existing dest name Alerts; does not overwrite.
- Refresh: View → Refresh (F5 or Ctrl+R). Reloads the front folder window, any path, or the desktop when the desktop is front. Names that are still there stay selected. Info, Settings, and the license window beep. On DOS, when `Z:\RESCAN.COM` or `Z:\SYSTEM\RESCAN.COM` exists, Refresh runs that program for the window's drive (the desktop's drive when the desktop is front) and sends its output to NUL before the reload. Copy, Move, and Delete reloads do not.
- Copy/move: **drag** onto a folder/volume/folder icon, File → Copy To… / Move To…, or Edit → Cut / Copy / Paste. No modifier: move same volume, copy across; Ctrl at drop forces copy. A drop into the folder that already holds every source does nothing. Dragging an entry out of a zip copies it and leaves the entry in the archive. A drag inside that zip still moves. File → Move To… and Edit → Cut then Paste move an entry out. File Paste uses that same progress and Confirm. A copy pasted into the folder that already holds the items duplicates them (`NAME.001`).
- Extract: File → Extract, directly under Open, creates a folder named from that zip without `.ZIP` and writes every entry into it. The zip file stays. On a writable disk the folder is beside the zip. Holding Shift, or a CD-ROM or other folder that cannot be written, asks for a folder with the choose-folder picker before it writes. While Shift is held the row reads Extract to. Only the parent changes. Cancel writes nothing. A chosen folder that is also read-only asks again. The row is disabled unless a `.ZIP` file is selected.
- Compress: File → Compress, directly under Extract, writes one zip named from the first selected file or folder. The name is that item's 8.3 stem plus `.ZIP` (`NOTE.TXT` and a folder `NOTE` both become `NOTE.ZIP`). On a writable disk the zip is beside that item and is not encrypted. Holding Shift, or a CD-ROM or other folder that cannot be written, opens a normal window titled Compress to. While Shift is held the row reads Compress to. The ... button uses the save dialog to name the zip, and the name ends with `.ZIP`. Password is optional. An empty password writes an ordinary zip. A password encrypts a new or replaced archive with traditional PKWARE (up to 15 characters, including spaces and punctuation). Compress writes the file. Cancel, the close box, or Esc writes nothing. A chosen folder that is also read-only asks again. A file is stored under its name. A folder is stored under its name with its contents. The sources stay. If that zip already exists, Confirm asks Merge, Cancel, or Replace. Merge adds the selection into the zip and keeps that archive's password. Replace writes a new zip that holds only the selection and uses the password from the window. That password is not remembered, so opening the zip asks for it. The row is enabled when a file or folder is selected.
- Delete: Confirm, then immediate recursive delete. A drop on Trash asks, then moves a hard-disk item into the Trash folder at the root of that same disk. That folder is created on the move. Startup does not create an empty Trash folder. A file inside a zip is deleted after confirm. File → Put Away (Ctrl+Y) restores items from a Trash window. Special → Empty Trash asks, then deletes the contents of every hard disk's Trash folder.
- Progress: filename, counts, determinate bar, Cancel that actually aborts (leave completed dest; unlink partial file; do not delete unmoved sources).
- Overwrite Confirm per name; Esc/Cancel aborts the **whole** op. No “Yes to all”.
- Linux: paths outside `dosroot/` Alert and fail. No spawn of programs.

### Editor (Step 4)

- Double-click a text file (no NUL in first 512 bytes, size under cap) → document window 440×280, wrap off, both scrollbars.
- Mouse: click-to-caret, drag-to-select. Keys, Cut/Copy/Paste via MGRX clipboard. 8-bit CP437.
- Save always writes CRLF. Binary → Alert, do not open. Dirty close: Confirm Save / Don’t Save / Cancel. Quit (Apple menu, Ctrl+Q, window close): Confirm, then dirty-document Confirm if needed.
- About DOS Finder: version and the year, then the DOS version (`6.22`, `5.00`, `7.10`, or “There is no DOS” on Linux) and the CPU (the libcpuid brand string, or the codename when the brand is empty; 80286, 80386, 80486, or Pentium or higher when the processor has no CPUID instruction; the Linux model name when identification fails; on DOS, ` @ N MHz` appended when that name has no MHz or GHz: a 386 or 486 by an instruction loop, a Pentium or later by the time-stamp counter, and an 80286 left unchanged), then physical memory available and memory used by DOS Finder on the file-size scale (`1.12 MB`, `46.97 GB`). An extra gap separates the video line from the DOS version, and the CPU line from the memory lines. A rule sits above the license button. No Apple marks. DF monogram in the menu bar.
- License and Attribution: a button in the About window. It opens a read-only text window. The text is `LICENSE`, compiled into the executable.

### Keyboard

- Ctrl+N New Folder, Ctrl+O Open, Ctrl+W Close, Ctrl+Q Quit, Ctrl+I Get Info (Info window), Ctrl+D Duplicate, Ctrl+Y Put Away (Trash window only), F2 Rename, F5 or Ctrl+R Refresh (front folder window, or the desktop), Ctrl+X/C/V Cut/Copy/Paste (editor text, or files in a folder or on the desktop). Delete deletes the selection (Confirm).
- Alt opens menus with no row highlighted. Up and Down move the inverted row, skipping separators and disabled items. Home and End jump to those ends. Return runs the highlighted item. Esc dismisses menus / Cancel on Confirm / **clears icon selection** when a folder or the desktop is focused.

## In-scope operations

Open Folder/Drive, New Folder, New text file (empty untitled text document), Duplicate, Rename (one item, prompt), Copy (drag, Copy To…, or Edit → Copy/Paste), Move (drag, Move To…, or Edit → Cut/Paste), Extract (new folder named from the selected zip; Shift or a read-only disk asks for a folder), Compress (one zip named from the first selected item; Shift or a read-only disk asks for a folder), Delete (confirm, then delete), Trash (confirm, then move into that disk's TRASH folder), Put Away, Empty Trash, list view, keyboard icon walking, Open/Save dialogs (PR13), view/edit text, About.

## Out-of-scope operations

Print, floppy Eject, CD-ROM Eject, Erase Disk, Get Privileges, Page Setup, Print Catalog, run programs. List view **is** in scope.

## Acceptance (summary)

Full checklists: [DESIGN.md](DESIGN.md) § Rollout Plan and [specs/](specs/).

| Step | Done when |
| --- | --- |
| 1 | `make bootstrap` builds `libmgrxX.a`; `make bootstrap-djgpp` builds `libmgrx.a` and `CWSDPMI.EXE`; DOSBox mounts `dosroot/C` as `C:`. |
| 2 | Chrome: menus (DF glyph), Alert/Confirm, desktop icons, dummy overlapping folder windows. View menu shows by Icon (checked) and list-sort items (may wait until PR9). **Not** a live filesystem. |
| 3 | Live `FolderModel`; list view; keyboard icon walking; New Folder; multi-select; drag copy/move; Delete; Progress+Cancel; sandbox tests. |
| 4 | Welcome! editor; mouse selection; Save As; binary Alert; About without Apple marks. |

## Related

[DECISIONS.md](DECISIONS.md) · [BUILD-PLAN.md](BUILD-PLAN.md) · [TOOLCHAIN.md](TOOLCHAIN.md) · [UI-SPEC.md](UI-SPEC.md)
