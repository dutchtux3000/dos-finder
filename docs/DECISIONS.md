# Key Decisions — DOS Finder

Source of truth: [DESIGN.md](DESIGN.md) § Key Decisions. Status: **Approved (2026-08-28)**. User decisions 2026-08-28 are folded in below (items 10, 16, 25–28).

## Locked

1. **Product name.** User-facing **DOS Finder**. Repo `dos-finder`. DOS binary `FINDER.EXE`. Linux demo `bin/finder-linux`. **User decision 2026-08-28:** keep this name. About credits names remain **TBD**.

2. **C dialect.** Application: **`-std=gnu11`**. No `//` comments, mixed declarations, C99 `for (int i…)`, `stdbool.h`, or VLAs. Booleans: **`FINDER_TRUE` / `FINDER_FALSE`**. MGRX is built with **its** `-std=gnu11`.

3. **Dual target.** Linux X11 host demo + DJGPP DOS 32-bit DPMI, one application tree. `#ifdef __DJGPP__` / `__XWIN__` only in `src/platform/` and Makefile `CFLAGS`.

4. **Custom `finderui`, no GrGUI.** `INCLUDE_GRGUI=n`. Chrome is MGRX primitives.

5. **Video: request 640×480×4 bpp; paint chrome with `GrBlack()` / `GrWhite()`.** Fallback 8 then 32 bpp. `GrSetDriver("stdvga")` is **DOS-only**. On DOS, `GrSetDriver("VESA")` runs before the mode, including 640×480, unless VESA is already current. Finder Settings lists only modes the driver reports (at least 640×480; 16 colors, 256 colors, 16-bit, 32-bit). Linux keeps 640×480, 800×600, and 1024×768. `--800x600` / `--1024x768` and `FINDER_RES` are session overrides and do not add a row. If the requested mode fails, fall back to 640×480. Layout uses `GrScreenX()` / `GrScreenY()`. The desktop pattern may use one EGA background color; menus, windows, and scrollbars stay black and white.

6. **Double-buffered dirty-rect redraw.** One off-screen `GrContext`. `ui_frame` paints and blits only damaged rectangles; `ui_mark_dirty` still covers the screen.

7. **Keyboard (menus).** **Ctrl = Command.** **Alt** opens the menu bar (Apple menu index 0, no row highlighted). Up and Down move the inverted row, Home and End jump to the ends, and Return runs the highlighted item. Ctrl+letter still fires while a pulldown is open. Icon walking is KD 26.

8. **Filenames.** Display the directory-entry name. **Creates always 8.3:** New Folder asks for the name; Save `UNTITLED.TXT`; Duplicate `NAME.001`. No “Empty Folder” LFN mkdir. Duplicate’s temporary directory still uses `NEWFOLDR` / `NEWFOLD1`… and does not ask.

9. **Linux sandbox.** All Linux file ops rooted at `dosroot/`. **`dosroot/C` is DOS `C:\`.** `plat_init` `realpath`s the sandbox once.

10. **Trash.** Each connected hard disk has a TRASH folder at its root. The folder is created when the first item is moved there. Startup does not create an empty Trash folder. The Trash icon opens the folder on the disk where Finder is installed when that folder exists, and reports that the Trash is empty otherwise. The icon shows paper in the can while any Trash folder has something in it. A drop asks, then moves each item into the Trash on its own disk. A floppy, a CD-ROM, and a zip file have no Trash. A file inside a zip is deleted after confirm. `TRASH.MAP` inside that Trash folder records each original path. The Trash window does not list it. A file already named `TRASH.MAP` is kept under another name. A map left at the disk root is moved into the folder. File → Put Away (Ctrl+Y) restores the selection in a Trash window. Special → Empty Trash asks, then deletes the contents of every hard-disk Trash. File → Delete asks, then moves a hard-disk file or folder into that disk's Trash. A zip entry, a floppy, and a CD-ROM are still deleted after confirm. Shift+Delete asks, then deletes the selection. A hard-disk file or folder is removed and is not moved to the Trash. **Post-v1, 2026-11-14.**

11. **Editor is in-process.** Frontmost document window swaps the menu bar to File + Edit, then Window. The Finder bar is File, Edit, View, Window, Special.

12. **Editor wrap off.** Default document window **440×280** outer (52 columns of `PC8x14`). The install guide is `README.TXT`, at most 50 columns, and it stays in the install directory.

13. **JPEG/PNG/zlib off.**

14. **MGRX fetch (pinned).** See [TOOLCHAIN.md](TOOLCHAIN.md).

15. **DJGPP cross fetch (pinned).** See [TOOLCHAIN.md](TOOLCHAIN.md).

16. **No Apple trademarks in About.** Title “About DOS Finder”. Credits **TBD**. Menu-bar glyph: original **12×12 “DF” monogram**, not a fruit. **User decision 2026-08-28.**

17. **Static link only.** `INCLUDE_SHARED_SUPPORT=n`.

18. **Always generate mouse-move events.** `GrEventGenMmove(GR_GEN_MMOVE_ALWAYS)`.

19. **Budgets and window cap.** Copy 32 KiB; editor `min(512 KiB, remaining/4)`; max 16 folder windows; 17th folder or 33rd window Alerts **“Too many windows to open.”** and refuses.

20. **Application license.** MIT for DOS Finder source. Name MGRX (and CWSDPMI). Third-party libraries keep their own licenses. The About window’s **License and Attribution** button shows `LICENSE`, compiled into the program.

21. **Icon drag-and-drop is primary copy/move.** 4 px threshold; unselected-first; move same volume / copy across; Ctrl=copy. Drop on Trash asks, then moves the item into the Trash folder on its own hard disk. Empty desktop drops into `DESKTOP` (KD 29). A drop into the folder that already holds every source does nothing. Dragging an entry out of a zip copies it. A drag inside that zip still moves. Move To… and Cut then Paste move an entry out. A drop on Trash deletes a zip entry after confirm.

22. **File menu visual delta.** Chrome/metrics match `Menu.png`, not item-for-item. DOS extras: New text file after New Folder (empty untitled text document; no shortcut); Extract under Open, disabled unless a `.ZIP` file is selected; Compress under Extract, enabled when a file or folder is selected; holding Shift changes those rows to Extract to and Compress to; Extract to asks for a folder even on a writable disk; Compress to opens a normal window where ... uses the save dialog to name the zip and an optional password encrypts a new or replaced archive with traditional PKWARE and is not remembered, so opening the zip asks for it; Put Away after Duplicate (Ctrl+Y, only in the Trash window); Rename… after Put Away; Copy To… / Move To… / Delete… appended. Get Privileges / Page Setup / Print Catalog omitted. **Quit** is on the Apple menu under About (separator above), not File; Confirm before exit.

23. **Editor text is 8-bit CP437.**

24. **POSIX I/O in `ops.c`.** Clipboard in `plat_clip.c`, not `test-fs`.

25. **List view in v1.** Per-window icon vs list; default icon. View menu: by Icon / by Name / by Size / by Kind / by Date. Columns Name (16×16 + label), Size, Kind, Date (`MM/DD/YYYY`). Header click sorts. Shift-click = range. No list-view marquee. **User decision 2026-08-28.**

26. **Keyboard icon walking in v1.** Arrows move **selection** (inverted icon/row), not a separate focus ring. Shift+arrows extend. Enter/Ctrl+O opens. Esc **clears selection**. Type-to-select **skipped**. Tab among windows **skipped**. Desktop vs frontmost folder; editor owns keys when a document is frontmost. **User decision 2026-08-28.**

27. **Product name locked** as KD1 (user 2026-08-28).

28. **Font in v1 is `GrFont_PC8x14`.** Chicago-like `.fnt` later, not a Step 2 blocker. **User decision 2026-08-28.**

29. **Live desktop.** Volumes + `DESKTOP` folder next to `FINDER.EXE` (Linux: `C:/DESKTOP`). The desktop folder starts empty. `README.TXT` stays in the install directory. Volume captions from the disk label (`C: (MS-DOS)`). A:/B: shown if listed, never probed. The Trash icon stays pinned; each connected hard disk has a real TRASH folder at its root. Volume icons open-only. **Post-v1, 2026-09-12.**

## Open Questions

| # | Question | Status |
| --- | --- | --- |
| 1 | About box **human names** (who to credit)? | **TBD.** Product name is DOS Finder. The About window does not print a credits line. |
