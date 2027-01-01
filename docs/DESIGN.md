# DOS Finder — Technical Design

| Field | Value |
| --- | --- |
| Title | DOS Finder Technical Design |
| Product | DOS Finder (internal: `dos-finder`) |
| Binary | `FINDER.EXE` (DOS 32-bit DPMI); `bin/finder-linux` (Linux X11 host demo) |
| Author | TBD |
| Date | 2026-08-28 |
| Status | Approved (2026-08-28) |
| Language | GNU C11 (`-std=gnu11`) |
| Compiler | Host: Linux gcc. Target: DJGPP (`i586-pc-msdosdjgpp-gcc`) |
| Graphics | MGRX 1.5.1 (static; no GrGUI, no libjpeg, no libpng, no zlib) |
| Visual spec | `docs/references/ui/*.png` (System 6/7 Finder homage, 1-bit chrome) |
| User decisions | 2026-08-28: name DOS Finder; About credits TBD; Trash = immediate delete; **list view in v1**; font PC8x14 now; **keyboard icon walking in v1**; menu glyph = 12×12 “DF” monogram |

This document is the implementation contract. A later coding pass should be able to build the product from it without redesign. It does **not** create application source; it specifies every file that source tree will eventually contain.

---

## Overview

DOS Finder is a greenfield 32-bit DPMI DOS graphical file manager whose chrome, desktop, menus, windows, and dialogs match classic Macintosh System 6/7 Finder as captured in `docs/references/ui/`. The shipping target is a DJGPP-built `FINDER.EXE` that runs on real DOS / FreeDOS with CWSDPMI (and under DOSBox for development). Linux is a **development host only**: the same application C sources compile against MGRX's X11 backend (`libmgrxX.a`) so iteration does not require a DOS reboot.

The product is built in four user-facing steps: (1) bootstrap a pinned, in-tree toolchain for Linux and DOS; (2) a custom `finderui` widget toolkit on MGRX primitives that reproduces the reference chrome; (3) a real file manager (volumes, folder windows, copy/move/delete with progress); (4) an in-process text viewer/editor with Open/Save dialogs. GrGUI is **not** used. JPEG/PNG/zlib are disabled. Apple trademarks, ROM fonts, and copyrighted icon bitmaps are not shipped.

---

## Background & Motivation

The repository at `/home/dutchtux/develop/dos-dev/dos-finder` currently contains only planning material:

- `docs/Description.md` — raw product request (DJGPP, MGRX, four steps, planning-only).
- `docs/references/ui/` — ten screenshots that are the **authoritative visual spec**.

There is no `src/`, no `Makefile`, no vendored libraries, and no commits of application code. That is intentional: this design is written first.

Pain points the design exists to prevent:

- **Host vs target confusion.** MGRX natively supports both Linux X11 and DJGPP DOS. Using only DOS would make UI iteration painfully slow; using only Linux would never produce the shipping binary. One source tree, two backends.
- **Toolchain drift.** DJGPP is not a typical distro package. The build must bootstrap a **pinned** Linux→DJGPP cross compiler and a **pinned** MGRX 1.5.1 tarball into gitignored trees, with checksums.
- **Wrong GUI kit.** MGRX ships GrGUI, a mini-GUI with EGA color chrome that looks nothing like System 6/7 Finder. Product chrome is a custom toolkit (`finderui`) drawn with MGRX primitives.
- **16-bit vs 32-bit DOS.** The user asked for DJGPP (written “DGJJP”). That is 32-bit DPMI, not 16-bit real-mode. CWSDPMI (or another DPMI host) is required at runtime on bare DOS.
- **FAT 8.3 vs LFN, Linux vs DOS paths.** One codebase must present a volume/folder model that is honest on DOS and **sandboxed** on Linux so a host-side bug cannot `rm -rf /`.

---

## Goals & Non-Goals

### Goals

1. **Step 1.** Bootstrap scripts download and verify pinned MGRX 1.5.1 and a prebuilt Linux→DJGPP cross compiler so `make linux` and `make dos` can build Finder.
2. **Step 2.** Custom `finderui`: menu bar, pulldown menus, overlapping windows with System 6 chrome, desktop icons, scrollbars, grow/close boxes, modal dialogs. Pixel metrics taken from the reference screenshots.
3. **Step 3.** File manager operations: open folder/drive, new folder, copy/move/delete one or many files/folders, determinate progress with working Cancel, overwrite confirms, errno-mapped alerts.
4. **Step 4.** In-process text viewer/editor matching the Welcome! document window. Open/Save (SFGetFile / SFPutFile homage). About box with real DPMI memory stats, not Apple copyright.
5. Dual-target from day one: Linux X11 for iteration, DJGPP for the product. Shared application C; platform isolation in `src/platform/`.
6. Self-contained compile: no system-wide DJGPP assumed. Host packages limited to ordinary Debian/Ubuntu build tools plus `libx11-dev` and `libfl2` (flex runtime; the pinned DJGPP `ar` loads `libfl.so.2`).

### Non-Goals (v1)

- Making this repository buildable as part of the **design** pass. No `src/`, no vendored MGRX, no compiled artifacts in this round.
- GrGUI, JPEG, PNG, zlib.
- 16-bit real-mode DOS, Windows, Wayland, Linux framebuffer as shipping targets.
- Printing, Page Setup, Print Catalog, Get Privileges, floppy Eject hardware, disk Initialize/erase.
- A real Trash directory with Put Away / Empty Trash. Landed post-v1, 2026-11-14: each connected hard disk has a TRASH folder at its root.
- Icon Clean Up. Chrome stays black, white, and the 50% dither in a 16-color VGA mode. Icons are 16-color VGA art. **List view is in v1** (View menu). **Keyboard icon walking is in v1.**
- Multi-process “app switching” (separate editor EXE). Menu bar swaps with the frontmost in-process window instead.
- Apple ROM fonts, Apple trademarked names in the About box, copied Apple icon bitmaps.
- Network, TCP, packet drivers.
- VESA high-color / high-res as the default DOS mode.
- C++ as the application dialect. Sources compile as `-std=gnu11` and still avoid `//` comments, mixed declarations, `for (int ...)`, `stdbool.h`, and VLAs.
- Building gcc from source as the default bootstrap (offered only as an optional documented fallback).

---

## Key Decisions

Each item below is **decided**. The only remaining Open Question is About-credit **names** (placeholder TBD). User decisions 2026-08-28 locked items 1, 10, 16 (glyph), 25 (list view), 26 (keyboard walking), and confirmed PC8x14 (item 4 of the old Open Questions → still KD font strategy).

1. **Product name.** User-facing: **DOS Finder**. Internal repo: `dos-finder`. DOS binary: `FINDER.EXE`. Linux demo: `bin/finder-linux`. Rationale: matches the working name; 8.3-safe EXE.

2. **C dialect.** Application sources compile with **`-std=gnu11`**. No `//` comments, no mixed declarations and code, no C99 `for (int i…)`, no `stdbool.h`, no VLAs. Boolean macros in `src/shell/types.h` are **`FINDER_TRUE` / `FINDER_FALSE`** (not `TRUE`/`FALSE`) so they do not collide with DJGPP `<dos.h>` / Windows-style headers. GNU extensions actually required by DJGPP (`__DJGPP__`, `__attribute__` only if a platform file needs it) are allowed. MGRX itself is built with **its** `makedefs.grx` flags (`-std=gnu11`). Units that include `stb_image.h`, `tiffio.h`, `zip.h`, `minimp3.h`, `opl3.h`, `ibxm.h`, or `libcpuid.h` keep their own include paths. `ibxm.h` is included only from `src/apps/sound/moddec.c`. `libcpuid.h` is included only from `src/platform/cpuid_name.c`. Other application files do not include those headers. Rationale: host gcc and DJGPP gcc 12.2.0 both accept `-std=gnu11`, and MGRX is already built with it. The source style stays the style the tree already uses.

3. **Dual target.** Linux X11 host demo + DJGPP DOS 32-bit DPMI product, one application source tree. Platform `#ifdef __DJGPP__` / `#ifdef __XWIN__` only inside `src/platform/` and the top-level Makefile’s `CFLAGS`. Rationale: MGRX already does this (`makefile.x11` → `libmgrxX.a`, `makefile.dj2` → `libmgrx.a`).

4. **Custom `finderui`, no GrGUI.** Set `INCLUDE_GRGUI=n`. Product chrome is drawn with MGRX primitives (`GrBox`, `GrFilledBox`, `GrPatternFilledBox`, `GrBitBlt`, `GrDrawString`, …). Rationale: GrGUI is EGA-color motif-like and does not match the 1-bit System 6 chrome in the screenshots.

5. **Video mode: request 640×480×4 bpp; paint only `GrBlack()` / `GrWhite()`.** DOS shipping default is VGA 12h via `GrSetMode(GR_width_height_bpp_graphics, 640, 480, 4)` (4 bpp = 16 colors). Optional VESA **800×600** and **1024×768** (`--800x600` / `--1024x768`, `/800` / `/1024`, `FINDER_RES`). After a failed autodetect **on DOS only**, `GrSetDriver("stdvga")` then retry (never call this on Linux; X11 driver name is `xwin`). On DOS, `GrSetDriver("VESA")` runs before the mode, including 640×480, and is skipped when VESA is already current. Finder Settings lists only modes the current driver reports (`present`, at least 640×480, bpp 4, 8, 15, 16, 24, or 32, shown as 16 colors, 256 colors, 16-bit, 24-bit, and 32-bit). Colors lists only the depths at the chosen size. A Linux user-resolution driver keeps 640×480, 800×600, and 1024×768, and only a depth marked present. The DOS VESA driver preserves the BIOS framebuffer depth so packed 24-bpp and padded 32-bpp modes are independently selectable. At startup a saved 32-bpp preference can fall back to 24 bpp at the same size for compatibility with older INIs. Other unavailable saved modes fall back to 640×480. The flags and `FINDER_RES` stay session overrides, fall back when that mode is absent, and do not add a row. **Fallback chain (both hosts):** try 4, 8, 32, 24, and 16 bpp at 640×480 and try 8 before 4 at larger sizes; accept a working mode at the requested size with at least two colors; if a non-default size still fails, fall back to 640×480. Log `GrScreenX()`, `GrScreenY()`, `GrNumColors()`, `GrCurrentVideoDriver()->name`. Chrome layout uses `GrScreenX()` / `GrScreenY()`. v1 chrome paints **only** `GrBlack()`, `GrWhite()`, and 2-color `GrBitmap` patterns (title stripes, scroll track, disabled-text stipple). The desktop pattern is the exception: one EGA background color (default white) and black ink, or white ink when the background is black. No EGA index 7 “gray”, no `GrAllocEgaColors` for the rest of the chrome. Linux backbuffer at 32 bpp is ~1.2 MiB (640×480) and is **not** the DOS memory budget (~150 KiB at 16-color; ~384 KiB at 1024×768×4 bpp). Rationale: 640×480×2 is VESA-dependent; modern X11 TrueColor often cannot give 4 bpp PseudoColor; MGRX substitutes “the more similar mode.”

6. **Double-buffered dirty-rect redraw.** One off-screen `GrContext` the size of the screen. `ui_frame` paints each damaged rectangle into that backbuffer, clipped to the rectangle, then `GrBitBlt`s only that rectangle to `GrScreenContext()`. `ui_mark_dirty` and an X11 expose still invalidate the whole screen as one rectangle. Overlapping damage is unioned; a region of at least three quarters of the screen, or a list that overflows, becomes one full update. Rationale: the backbuffer still hides flicker, and a caret, menu, or moved window does not composite the whole desktop. The invalidated rect includes the 2px drop shadow and an open pulldown. Per-window buffers are a separate, still-open optimization.

7. **Keyboard mapping.** **Ctrl = Command** (⌘). **Alt** alone opens the menu bar (first menu, no row highlighted; Left/Right move between menus and clear the highlight; Up/Down highlight an item that can run; Home/End jump to those ends; Enter invokes; Esc dismisses). Shift is shift-click / menu-bar equivalents. Rationale: PC keyboards have no Command key; Ctrl is the DOS/Windows muscle-memory analog. Alt-for-menus is the PC standard and does not collide with Ctrl-letter commands.

8. **Filenames.** Probe the destination path with DJGPP `_use_lfn(path)`, not the global `_USE_LFN` macro. With LFN support (Windows 9x DOS or DOSLFN), list and operate on the complete component, and accept long names in New Folder, Rename, and Save. The Linux sandbox uses this same policy. Without it, creates and renames must pass `fs_valid_83`. `FINDER.EXE`, `CWSDPMI.EXE`, `FINDER.INI`, `DESKTOP`, `README.TXT`, and the installer folder field stay 8.3. Volume labels remain 11 characters. LFN names reject empty names, `.`/`..`, control characters, `\ / : * ? " < > |`, and a final space or dot. Respect the volume component/path limits and the internal 259-character path limit. DOS names use the active code page. Long name fields scroll within the existing dialog. Icon captions keep two short lines with an ellipsis on overflow; list names clip to their column. Duplicate keeps the full stem and extension (`Read me (1).txt`) when LFN is enabled, shortening the stem only to fit the limits, and keeps `NAME.001` otherwise.

9. **Linux file-ops sandbox.** All Linux-build filesystem operations are rooted at `dosroot/` (repo-relative, gitignored contents except a committed fixture). Volume `C:` → `dosroot/C/`, `D:` → `dosroot/D/`. **Linux `dosroot/C` is DOS `C:\`** (same fixture tree under DOSBox). `plat_init` `realpath`s the sandbox root **once** into a stored `sandbox_root` (absolute); every later path is `realpath`’d and must remain a prefix of that stored root (`next char` `/` or `'\0'`). Relative `./dosroot` after a `chdir` must not be re-joined. There is **no** access to `$HOME` or `/` in v1. Rationale: a file manager that can copy/delete is a loaded gun on a Unix host.

10. **Trash.** The Trash desktop icon opens the Trash folder at the root of the hard disk where Finder is installed (Linux sandbox `C:/TRASH`). Each connected hard disk has its own `X:/TRASH`. Floppy disks and CD-ROM drives do not, and a zip file does not. Dropping items asks, then moves each item into the Trash folder on its own disk. It does not delete a hard-disk file. A file inside a zip is not moved into Trash; that drop asks, then deletes the entry. A name already there is kept under the duplicate name (`NOTE (1).TXT` with long names, `NOTE.001` without). `TRASH.MAP` inside that Trash folder records each original path. The Trash window does not list that file, and Empty Trash does not count it as an item. A file already named `TRASH.MAP` is kept under another name. A map left at the disk root is moved into the folder. File → Put Away (Ctrl+Y) moves the selection in a Trash window back onto that same disk and is disabled elsewhere. A missing origin or a missing original folder leaves the item and explains why. Special → Empty Trash asks, then deletes the contents of every hard disk's Trash folder and clears those maps. Each folder stays. File → Delete asks, then moves a hard-disk file or folder into that disk's Trash. A zip entry, a floppy, and a CD-ROM are still deleted after confirm. Shift+Delete asks, then deletes the selection. A hard-disk file or folder is removed and is not moved to the Trash. Empty Trash is disabled while every Trash folder is empty. The folder is created on that disk when the first item is moved there. Startup does not create an empty Trash folder. Double-click opens that folder when it exists, including when it is empty, and reports that the Trash is empty when the folder has not been created. The icon stays pinned at the bottom of the desktop column and is not a file in DESKTOP. **Post-v1, 2026-11-14.**

11. **Editor is in-process.** Not a second EXE. When a document window is frontmost the menu bar swaps to File + Edit (as in `Text Editor Or Viewer.png`); when a folder or the desktop is frontmost it is File, Edit, View, Window, and Special. A document in front ends with Window, which lists the open windows. A picture in front uses File and Image. A sound window in front uses File and Controls. Controls lists Play or Pause (Space) and Stop (Ctrl+S). The row reads Pause while the file is playing and Play while it is paused or stopped. A CD window in front uses File, Controls, and Tracks. File Open is a submenu of CD-ROM drives. Controls lists Play or Pause (Space), Stop (Ctrl+S), Previous (Ctrl+Left), and Next (Ctrl+Right). Tracks lists the playable tracks of the selected drive. Track information (Ctrl+I) opens Info for the current track. The same Info window opens from a folder or from Search. Rationale: launching a second DPMI image from DJGPP is possible (`spawn`) but blows the v1 memory budget and splits the UI toolkit.

12. **Editor wrap.** Default **off** (TeachText/SimpleText): horizontal scrollbar is real. Default document window is **440×280** outer (`content width = 440 − 2×UI_FRAME − UI_SCROLL_W = 422` px → **52** columns of light `PC8x14` at 8 px). A hard-wrapped text file of at most 52 columns leaves the horizontal track idle, like `Text Editor Or Viewer.png`. `assets/README.TXT` is the install guide, at most 50 columns, with CRLF. The build copies it to `dosroot/C/README.TXT` only. It is not copied onto the desktop. Do **not** ship the Infinite Macintosh welcome paragraph visible in that PNG (copyright). Both scrollbars are always drawn as chrome (inactive track = white, no thumb). View → Wrap is a follow-up, not v1. Rationale: TeachText semantics; the screenshot’s “wrapped” look is hard line breaks, not a wrap flag. 440 px outer matches that screenshot better than a 70-col / ~578 px window.

13. **JPEG/PNG/zlib off.** `HAVE_LIBJPEG=n`, `HAVE_LIBPNG=n`, `NEED_ZLIB=n` in the MGRX `makedefs.grx` we generate. Icons are 16-color PNGs under `gfx/icons/`, baked to C by `scripts/png2icon.py`. Picture codecs are separate from MGRX. Rationale: user request; also drops host/DOS third-party libs.

14. **MGRX fetch (pinned).** Bootstrap downloads `https://www.fgrim.com/mgrx/zfiles/mgrx151.tar.gz` (size 4 295 383; MD5 `c98a6b3b6e648c23742499f33236a4c9`; SHA-256 `a2f8bf43abd2b3194172feb6f1d5ce4dc9a5f9049267f2540532aaa07f2877e4`) into gitignored `third_party/mgrx-1.5.1/` (tarball top-level is `mgrx151/`; extract and rename). Source is **not** committed. `scripts/pins.txt` is required in PR1 and is the pin authority — fetch must fail on checksum mismatch.

15. **DJGPP cross fetch (pinned).** Bootstrap downloads the **prebuilt** `andrewwutw/build-djgpp` v3.4 Linux64 GCC 12.2.0 tarball into gitignored `tools/` (see pins table). Tarball top-level is `djgpp/`; `tar -xjf … -C tools/` yields compiler `tools/djgpp/bin/i586-pc-msdosdjgpp-gcc`. Host assumption: **Linux x86_64, Debian/Ubuntu-class, glibc**. After unpack, smoke `tools/djgpp/bin/i586-pc-msdosdjgpp-gcc -dumpversion` (expect `12.2.0`). Building gcc from source is an optional fallback (`scripts/build-djgpp-from-source.sh`), not the default.

16. **No Apple trademarks in the shipped About box.** Title: “About DOS Finder”. Credits: original project authors (**TBD** until named). Memory lines: physical memory available, total memory used by DOS Finder, and available virtual memory (RAM plus swap). No “Macintosh”, no “Finder 6.1”, no “© Apple Computer, Inc.”, no Apple logo as a trademarked mark. The menu-bar left glyph is an original **12×12 “DF” monogram** (not a fruit). **User decision 2026-08-28.** Rationale: homage UI, original assets.

17. **Static link only.** `INCLUDE_SHARED_SUPPORT=n`. DOS and Linux binaries statically link `libmgrx.a` / `libmgrxX.a`. Linux still dynamically links `libX11` (unavoidable for the X11 driver).

18. **Full-frame blit, mouse moves always generated.** Call `GrEventGenMmove(GR_GEN_MMOVE_ALWAYS)` after `GrEventInit()` so title-bar drags, marquee selection, and scrollbar thumbs work. On X11 also `GrEventGenWMEnd(GR_GEN_YES)` so the X close button is a clean quit, not an abort.

19. **Copy buffer 32 KiB; editor cap `min(512 KiB, remaining/4)`.** Folder **windows** hard-capped at **16** (`APP_MAX_FOLDER_WINDOWS`). Opening a 17th folder or a 33rd window of any kind: **Alert “Too many windows to open.” and refuse** — do not close an LRU window. `FolderModel` is a path-keyed cache of at most 16, covering **currently open** folder windows only (closing a folder frees its cache slot). Total `UiWindow` pool holds 32 (up to 16 folders plus documents and dialogs). No per-widget malloc storms.

20. **Application license.** MIT for DOS Finder source. Third-party libraries keep their own licenses (MGRX/GRX LGPL; CWSDPMI GPL; DJGPP libc `COPYING.DJ`; kuba--/zip MIT; miniz public domain; stb_image public domain or MIT; libtiff 4.7.2, Sam Leffler and Silicon Graphics; libcpuid 0.8.2 BSD, Veselin Georgiev). README and LICENSE name MGRX and point at https://www.fgrim.com/mgrx/ to satisfy the DOS binary exception in `copying.grx`. Bootstrap fetches the MGRX source for relinking. The About window’s **License and Attribution** button opens a read-only text window whose body is the `LICENSE` file, compiled into the executable.

21. **Icon drag-and-drop is a primary copy/move UI.** Press on an icon: if it was unselected, select it (and deselect others unless Shift or Ctrl) **first** (System 6). Shift selects a range. Ctrl toggles one icon. Move ≥ **4 px** before the press becomes `UI_TRACK_DRAG_ICON` rather than a click/marquee. Drop targets: desktop volume icon, desktop folder icon, folder-window **content**, folder **icon inside** a folder window, Trash, **empty desktop** (`DESKTOP` folder). Ghost: the same dotted XOR pen as the window zoom. One selected icon draws the outline of its 32 px art, centered on the pointer, and the caption under it uses the same plate as the name. Several selected icons draw one outline each, at each icon's place shifted by how far the pointer has moved since the press, so the outlines keep the icons' spacing. The caption under each of those icons is outlined the same way. Several list rows draw the outline of each 16 px icon and do not outline the names. Outline shapes outside the screen are skipped. The drop still applies to the whole selection. An icon with no art keeps a rectangle. The outline is every opaque pixel that touches transparency, with outside the bitmap counting as transparent, and only where `(x + y)` is even. **No modifier:** move if source and dest are the **same volume letter**; copy if different letters. **Ctrl** held at drop: force copy. Dragging an entry out of a zip copies it and leaves the entry in the archive. A drag that stays inside that zip still moves on the same volume. File → Move To… and Edit → Cut then Paste still move an entry out. Drop on Trash asks, then moves the item into the Trash folder on its own hard disk. A zip entry is deleted instead. If every source already lives in the destination, cancel (no reposition). Otherwise an empty desktop copies or moves into `DESKTOP`. See finderui tracking. **Amended with KD 29.**

22. **File menu visual delta.** Screenshot match for menus is **chrome and metrics**, not item-for-item `Menu.png`. v1 File menu keeps Mac order for the rows we ship (New Folder, New text file, Open, Print disabled, Close, Get Info, Duplicate, Rename…) and **appends** Copy To…, Move To…, Delete… at the bottom. **Extract** sits under Open and is disabled unless a `.ZIP` file is selected. **Compress** sits under Extract and is enabled when a file or folder is selected. Holding Shift changes the rows to **Extract to** and **Compress to**. Extract to asks for a folder even when the disk can be written. Compress to opens a normal window: ... uses the save dialog to name the zip, and an optional password encrypts a new or replaced archive with traditional PKWARE. An empty password leaves it unprotected. Merge keeps the archive's password. Compress does not remember a new or replaced password, so opening that zip asks for it. Put Away sits after Duplicate. Its shortcut is Ctrl+Y, and it is enabled only in the Trash window. Special → Eject opens the tray when exactly one CD-ROM drive is selected on the front desktop. With a remote folder in front, a single connection icon selected on the desktop, or a connected profile selected in Manage Connections, it asks whether to disconnect that connection. It stays disabled for other selections. If the CD player is playing on that drive, Eject shows an error asking the user to stop playback and sends no tray command. The command keeps the drive icon and open windows in place and never closes the tray. The Manage Connections footer shows Disconnect for the selected connected profile and Connect for a disconnected profile. Disconnect opens the same confirmation as Eject. Get Privileges / Page Setup / Print Catalog are **omitted** (not disabled stubs) so the pulldown is shorter than the PNG. Get Info is a modeless Info window (icon, name, Kind, Size, Where, and a File attributes group). Created and Modified appear when the item has both times. Otherwise General shows one Date row for the time it has, or a dash when it has none. The folder list Date column stays the modification time. Pictures add an Image group below File attributes, showing source pixel size and file color depth (including palette status), read from headers without decoding. Unknown fields show a normal dash (`-`). The window fits its visible groups. With both times it is 400×198 with General alone. File attributes alone below General makes it 400×276, and adding Image after File attributes makes it 400×354. A single Date row makes those frames 400×182, 400×260, and 400×338. Drives, FTP items, floppies, CD-ROMs, and zip entries use Date unless both times are present. Image information (Ctrl+I) opens or raises the same modeless Info window and keeps the picture open. Version is omitted. The sizes above precede the optional [Comment group](ui/info.md#comment-group). The group adds 104 px for six visible lines, reduced in 10 px steps to 64 px when needed to fit the work area. Local hard disks and floppies support editing file and folder comments in the parent directory's DESCRIPT.ION. Other providers show a read-only group only when that file exists. Save on deactivation, close or quit. See [DESCRIPT.ION](DESCRIPTION-DRILLDOWN.md) for multiline encoding and file operations. **New text file** opens an empty untitled text document in the editor. Ctrl+N stays New Folder. **Quit** is required on DOS (classic Finder had none): it lives on the Apple menu under About, with a separator above, and Confirm (Cancel / Quit) before exit.

23. **Editor text is 8-bit.** Storage, files, and `GrDrawString` use `GR_BYTE_TEXT` as **CP437** on DOS and **CP437** (same byte values) on Linux. `GREV_KEY` bytes `0x20–0x7E` insert as-is. Bytes `0x01–0x1F` except Tab/Enter are ignored. On Linux, if `p2` indicates a multi-byte UTF-8 key (`nbytes > 1`), **drop** the key (do not insert a UTF-8 fragment). High bytes `0x80–0xFF` from a single-byte key event are stored as that byte (box-drawing / CP437). No locale recode in v1. Clipboard uses `GR_BYTE_TEXT` with the same policy.

24. **POSIX I/O in `ops.c`.** `open`/`read`/`write`/`close`/`rename`/`unlink`/`rmdir`/`opendir`/`readdir`/`stat`/`lstat` are used directly in `src/fs/ops.c` (DJGPP provides them). `plat.h` owns volumes, attributes (`plat_get_attr` / `plat_set_attr`), `plat_mkdir` (mode 0 vs 0755), `plat_pathcasecmp`, sandbox realpath, `plat_mem_info`, `plat_beep`, `plat_is_dos` / `plat_has_lfn`. Clipboard lives in `src/platform/plat_clip.c` and is **not** linked into `make test-fs`.

25. **Folder views.** Each folder window has its own layout and sort order. The default is **Icon view**. The View menu also offers **List view**, followed by a separator and the sort choices for either layout. See § List view.

26. **Keyboard icon walking in v1.** Arrow keys move the selection among desktop or frontmost-folder icons (classic Mac: arrows move selection unless Shift extends). Enter / Ctrl+O opens. Esc clears selection. Type-to-select **skipped**. Alt+Tab and Ctrl+Tab cycle among open windows (Shift reverses). Editor keeps its own keys when a document is frontmost. See § Keyboard icon walking. **User decision 2026-08-28.**

27. **Product name locked.** **DOS Finder** / `FINDER.EXE` / `bin/finder-linux`. About credits remain **TBD**. **User decision 2026-08-28** (confirms KD1).

28. **Font in v1 is `GrFont_PC8x14`.** Original Chicago-like `.fnt` is a follow-up, not a Step 2 blocker. **User decision 2026-08-28.**

29. **Live desktop.** Desktop icons are live volumes plus the contents of a `DESKTOP` directory next to `FINDER.EXE` (Linux: `C:/DESKTOP` inside the sandbox). First create of `DESKTOP` leaves that folder empty. `README.TXT` stays in the install directory and is not copied onto the desktop. System Tools is not pinned. Volume captions use the disk’s volume label (`C: (MS-DOS)`); unlabeled disks are `C:`. Show `A:` from the BIOS floppy count (and `B:` only if a second floppy exists). Startup and the desktop scan do not probe floppy or CD-ROM media. After that drive’s listing succeeds, total space, free space, and any volume label are stored on the volume. The folder strip, the desktop caption (`A: (LABEL)`), and drive Info use those stored values. A later open reads them again. No media leaves the icon unlabeled and the sizes blank. The Trash icon stays pinned at the bottom of the desktop column. It shows paper in the can while any Trash folder has something in it, and the empty can when every Trash folder is empty. Each connected hard disk has a real TRASH folder at its root. Volume icons can be opened or renamed (not copy/move/delete sources). Rename changes the FAT label on floppy and hard disks; CD-ROM labels remain read-only. Rebuild after file ops. **Post-v1, 2026-09-12.**

---

## Proposed Design

### Runtime architecture

```mermaid
flowchart TB
    subgraph Host["Linux development host"]
      GCC[host gcc -std=gnu11 -D__XWIN__]
      MX[libmgrxX.a + libX11]
      BL[bin/finder-linux]
      GCC --> BL
      MX --> BL
    end

    subgraph Cross["Linux → DOS cross"]
      DJ[i586-pc-msdosdjgpp-gcc -std=gnu11]
      MD[libmgrx.a]
      EX[bin/FINDER.EXE]
      CWS[CWSDPMI.EXE bundled]
      DJ --> EX
      MD --> EX
    end

    subgraph App["Shared application C"]
      MAIN[src/app]
      UI[src/ui finderui]
      FS[src/fs]
      ED[src/editor]
      PL[src/platform]
      RES[src/res]
      MAIN --> UI
      MAIN --> FS
      MAIN --> ED
      UI --> PL
      FS --> PL
      ED --> UI
      ED --> FS
      RES --> UI
    end

    App --> GCC
    App --> DJ

    subgraph DOS["DOS 32-bit DPMI target"]
      EX2[FINDER.EXE]
      VGA[VGA 640x480x16 stdvga]
      FAT[FAT volumes A:..Z:]
      EX2 --> VGA
      EX2 --> FAT
    end
    EX --> EX2
```

Layers, top to bottom:

| Layer | Directory | Talks to |
| --- | --- | --- |
| App shell (menus, desktop, About) | `src/shell/` | finderui, fs, editor |
| Editor | `src/apps/editor/` | finderui, fs |
| File model + ops | `src/fs/` | platform |
| finderui toolkit | `src/ui/` | MGRX + platform event pump |
| Platform | `src/platform/` | DJGPP libc / POSIX, DPMI, X11 extras |
| MGRX | `third_party/mgrx-1.5.1` | VGA / X11 |

Desktop and folder windows stay in `src/shell/`. Picture, sound, CD, calculator, search, mixer, settings, and help live under `src/apps/`. Which window owns which menu is [APPS.md](APPS.md).

### Application module boundaries

`app.c` coordinates startup handler registration, quit/session save ordering,
and video-mode transitions. Other application responsibilities are separate:

| Module | Owns |
| --- | --- |
| `selection.c` | Active-folder/desktop selection queries, selection changes, keyboard navigation |
| `file_commands.c` | Open, New Folder, Duplicate, Rename, Delete, Copy/Move To, and Get Info dispatch |
| `archive_commands.c` | Compress/Extract command orchestration and writable destination prompts |
| `file_clipboard.c` | Private file Cut/Copy/Paste paths and cut/copy state |
| `menu_state.c` | View choices, checked menu items, and command availability |
| `dragdrop.c` | Drop targeting, copy/move policy, and marquee selection |
| `operation_ui.c` | Filesystem progress/cancellation, I/O cursors, overwrite and extraction-name confirmations |

Existing public command entry points remain in `app.h`. The internal
`selection.h` exposes selection queries and path collection; collected paths
remain valid until the next collect call. `file_clipboard.h` exposes only
paste availability to menu policy, keeping clipboard storage private.
`operation_ui.h` supplies a fresh `FsHooks` table per operation. Modules do
not share clipboard or gesture globals. Filesystem operations retain their
existing logging, cancellation, and cleanup behavior.

`make test-app` links these modules separately and exercises them against a
fresh temporary filesystem sandbox without graphics. It covers selection
precedence and desktop focus, clipboard/menu availability, same-folder
numbered copies, cancellation and cut retry, rename retargeting, deleted
folder closure, drag copy/move, archive commands, and operation policies.

### Memory and input platform interfaces

`src/platform/plat_memory.h` exposes owned byte blocks independently of MGRX,
picture codecs, and the general platform implementation. `plat_memory.c`
encapsulates DPMI near-pointer setup, data-segment checks, allocation handles,
and page release. Blocks of at least 32 KiB prefer independent DPMI storage;
small blocks and failed direct allocations fall back to malloc. Other hosts
use malloc. Reallocation preserves existing bytes and leaves the original
block valid on failed growth; a zero-size reallocation frees it. Picture
`pic_block_*` functions retain their API as wrappers over `plat_block_*`.

`src/platform/plat_input.h` supplies keyboard-repeat configuration and a
hardware-repeat capability query, driver cursor hide/show, and cursor
presentation. `plat_input.c` owns INT 16h repeat encoding and INT 33h driver
cursor calls on DOS. The UI keeps draft timing and focus policy: normal DOS
input uses hardware repeat, while the focused Settings test field requests a
fast hardware stream and filters it using the draft values. Host input uses
the UI filter throughout. Leaving the test field restores saved timing.
Driver cursor show reports whether a driver cursor was restored so the UI
can repaint its custom sprite. Presentation waits 20 ms on DOS and flushes
the display on X11. Cursor presentation, menu blinks, and other timed UI
pauses use `plat_pause_ms`. On DOS it yields to the DPMI host between
clock reads and returns early if the clock stalls or moves backward.
This avoids the blocking BIOS wait in DOS `GrSleep`. X11 keeps
`GrSleep` so a zero-length pause still flushes the display.
No DOS conditionals or DPMI headers remain in
`src/ui/` or `src/apps/picture/`.

`make test-platform` checks allocation contracts, host input behavior, and
UI repeat policy for hardware and software backends without graphics.
`make test-platform-dos` runs a native DJGPP program in an isolated headless
DOSBox-X guest. It mocks the BIOS and mouse interrupt transport and simulates
clock progress, stalls, and reversals during pauses. DPMI allocations and
free-page measurements use the real guest services.
The existing `test-plat` remains the path/version/CPU formatting suite.

The process is single-threaded. The main loop lives in `src/shell/main.c`:

1. `plat_init()`
2. Graphics mode. A saved `FINDER.INI` mode uses `finder_try_mode_bpp()`. For compatibility with older INIs, a failed 32-bpp choice tries 24 bpp at the same size before falling back to 640×480. `--640x480`, `--800x600`, `--1024x768`, and `FINDER_RES` use `finder_set_mode()` for that session (request 640×480×4 by default; fallback 8, 32, 24, then 16 bpp; on DOS, `GrSetDriver("VESA")` before the mode, then `GrSetDriver("stdvga")` after a failed 640×480 autodetect)
3. `GrEventInit()`; `GrEventGenMmove(GR_GEN_MMOVE_ALWAYS)`; optional `GrEventGenWMEnd(GR_GEN_YES)` on X11
4. `GrMouseDisplayCursor()`; `GrMouseSetInternalCursor(GR_MCUR_TYPE_ARROW, GrBlack(), GrWhite())` until a custom Mac arrow is drawn
5. Allocate backbuffer `GrCreateContext(GrScreenX(), GrScreenY(), NULL, NULL)`
6. Initialize the UI and scan the Desktop folder. The boot screen shows **Scanning Applications folder...** while `menus_init()` loads the app catalog. Restore enabled `FINDER.WIN` windows before `boot_end()`.
7. Loop: `GrEventRead` / `GrEventWait` → `ui_dispatch` → if dirty, `ui_frame()` (paint damaged rects into the backbuffer, `GrBitBlt` those rects) → `ui_clock_refresh()`
8. On confirmed quit: confirm document saves, save enabled `FINDER.WIN` windows, dispose documents, destroy context, `GrMouseEraseCursor()`, `GrEventUnInit()`, `GrSetMode(GR_default_text)`

After the boot screen, the first non-option argument opens unless this process is resuming after a DOS program or `--about` was given. `plat_user_path` accepts a full path (`C:\DIR\FILE` or `C:/DIR/FILE`), that drive's current directory (`C:` or `C:FILE`), an absolute path on the current drive (`\DIR\FILE` or `/DIR/FILE`), and a relative path. On DOS the current directory is the process directory. On Linux it is that directory when it lies inside the sandbox, and `C:\` otherwise. A host path that lands inside the sandbox is accepted. A host path outside the sandbox is read as a DOS path and is not opened on the host. A directory, including one whose name looks like a picture, a sound, or a zip, and a zip file, open a folder window. Any other file uses `editor_open_path`.

`GrEventRead` returns immediately with `GREV_NULL` when idle. The loop should `GrEventWait` when nothing is dirty and no tracking (drag/marquee/progress) is active, to avoid a 100% CPU spin. During drag/progress it polls.

### Event / UI stack

```mermaid
flowchart TB
    EV[GrEventRead / GrEventWait]
    EV --> KIND{ev.type}
    KIND -->|GREV_KEY| KEY[menu shortcuts, editor caret, dialog default button]
    KIND -->|GREV_MOUSE| MOUSE[hit-test topmost: menu / modal / window chrome / content / desktop]
    KIND -->|GREV_MMOVE| MOVE[drag title, marquee, scrollbar thumb, menu tracking]
    KIND -->|GREV_WMEND| QUIT[quit path, same as Apple-Quit]
    KIND -->|GREV_EXPOSE| REDRAW[mark full frame dirty - X11 only]
    KIND -->|GREV_CBREPLY| CLIP[editor paste completion - X11]
    KIND -->|GREV_NULL| IDLE[wait or pump progress]

    MOUSE --> HIT{hit}
    HIT --> MENU[ui_menu]
    HIT --> MODAL[ui_dialog stack top]
    HIT --> CHROME[close / grow / title / scroll]
    HIT --> CONTENT[folder view or editor]
    HIT --> DESK[desktop icons]
```

Hit-testing is front-to-back:

1. Pulldown menu panel, if open (plus menu bar).
2. Modal dialog stack, top-most only. Clicks outside a modal beep (no-op); classic Mac modal.
3. Window list in z-order (front first): close box, zoom box, grow box, title bar, scrollbars, content.
4. Desktop icon layer.
5. Desktop background (marquee start, or no-op). The drag draws the same dotted XOR rectangle as a folder icon view and selects each desktop icon whose bitmap or caption the box touches. A plain drag replaces the selection. Shift or Ctrl keeps the current selection and the box adds. The anchor becomes the first icon in the box when there was none.

A click on a back window brings it to front (`wm_raise`) and does **not** also activate the control that was clicked (classic Mac click-to-activate). The next click operates.

### Build / toolchain flow

```mermaid
flowchart LR
    subgraph Bootstrap["scripts/bootstrap.sh"]
      PINS[scripts/pins.txt]
      MGRXDL[fetch mgrx151.tar.gz + MD5/SHA256]
      DJDL[fetch djgpp-linux64-gcc1220.tar.bz2]
      CWSDL[fetch csdpmi7b.zip]
      PATCH[generate makedefs.grx flags + Unix DJGPP overlay]
      PINS --> MGRXDL --> PATCH
      PINS --> DJDL
      PINS --> CWSDL
    end

    PATCH --> X11["make -f makefile.x11 → lib/unix/libmgrxX.a"]
    PATCH --> DJ2["scripts/build-mgrx-djgpp.sh → lib/dj2/libmgrx.a"]
    DJDL --> DJ2

    X11 --> LAPP["host gcc src/*.c -lmgrxX -lX11 → bin/finder-linux"]
    DJ2 --> DAPP["i586-pc-msdosdjgpp-gcc src/*.c -lmgrx → bin/FINDER.EXE"]
    CWSDL --> DIST["bin/CWSDPMI.EXE next to FINDER.EXE"]
```

---

## Proposed source tree

Every planned file, with a one-line responsibility. **Do not create these in the design pass.** Implementation PRs add them incrementally (see PR Plan).

```
dos-finder/
├── Makefile                          # linux, dos, bootstrap, run-*, clean
├── .gitignore                        # tools/, third_party/mgrx-1.5.1/, bin/, dosroot/{C,D,...} data, *.o
├── LICENSE                           # MIT (app source); third-party notices
├── README.md                         # build, run, MGRX attribution, CWSDPMI attribution
├── docs/
│   ├── Description.md                # original request (exists)
│   ├── references/ui/*.png           # visual spec (exists)
│   └── design/                       # this document, split by the orchestrator after review
├── scripts/
│   ├── pins.txt                      # URLs, sizes, MD5, SHA-256
│   ├── bootstrap.sh                  # orchestrates fetch + MGRX host build
│   ├── fetch.sh                      # wget/curl + checksum verify
│   ├── fetch-mgrx.sh
│   ├── fetch-djgpp.sh
│   ├── fetch-cwsdpmi.sh
│   ├── patch-mgrx.sh                 # rewrite makedefs.grx flags (do not edit tarball by hand)
│   ├── build-mgrx-x11.sh             # make -f makefile.x11 in third_party/mgrx-1.5.1/src
│   ├── build-mgrx-djgpp.sh           # Unix overlay: parse makefile.dj2 + stdobjs.mak; compile with the cross gcc
│   ├── build-djgpp-from-source.sh    # OPTIONAL fallback (andrewwutw/build-djgpp script)
│   └── run-dosbox.sh                 # stage EXE+CWSDPMI; mount dosroot/C as C:
├── patches/
│   └── mgrx-1.5.1-makedefs.env       # the flag set we apply (not a fragile binary diff)
├── src/
│   ├── app/
│   │   ├── types.h                   # FINDER_TRUE/FINDER_FALSE, u8/u16/u32, FINDER_VERSION
│   │   ├── main.c                    # entry, mode set, event loop, shutdown
│   │   ├── app.h / app.c             # public commands, startup, quit, video transitions
│   │   ├── selection.c / selection.h # selection queries and keyboard navigation
│   │   ├── file_commands.c           # ordinary file commands and path retargeting
│   │   ├── archive_commands.c        # Compress / Extract command orchestration
│   │   ├── file_clipboard.c / .h     # private file Cut / Copy / Paste state
│   │   ├── menu_state.c              # menu checkmarks and availability
│   │   ├── dragdrop.c                # drop targeting and marquee selection
│   │   ├── operation_ui.c / .h       # shared filesystem-to-UI hook adapter
│   │   ├── menus.c                   # command table, shortcuts, dispatch
│   │   ├── desktop.c                 # desktop icon layout, icon hit-test, open-on-double-click
│   │   └── about.c                   # About DOS Finder dialog
│   ├── ui/
│   │   ├── finderui.h                # public toolkit API
│   │   ├── ui_metrics.h              # pixel constants (see table below)
│   │   ├── ui_core.c                 # backbuffer, frame, dirty, event dispatch
│   │   ├── ui_draw.c                 # patterns, title stripes, 1px frames, rounded buttons
│   │   ├── ui_window.c               # Window pool, z-order, drag, grow, close, clip
│   │   ├── ui_menu.c                 # menu bar + pulldown + disabled + shortcuts
│   │   ├── ui_scroll.c               # 16px Mac scrollbars + grow box overlap
│   │   ├── ui_control.c              # push buttons, default-button ring, text field
│   │   ├── ui_dialog.c               # modal stack, Alert, Confirm, progress
│   │   ├── ui_icon.c                 # 32×32 + mask blit, label draw, grid
│   │   └── ui_cursor.c               # optional custom Mac arrow (PR5+)
│   ├── fs/
│   │   ├── fs.h                      # Volume, FolderEntry, FolderModel, FsErr
│   │   ├── volume.c                  # enumerate A:..Z: / dosroot
│   │   ├── folder.c                  # directory listing, sort, refresh
│   │   ├── path.c                    # join, 8.3 sanitize, sandbox realpath
│   │   ├── ops.c                     # mkdir, copy, move, delete (recursive)
│   │   ├── progress.c                # determinate progress + cancel flag
│   │   └── error.c                   # errno / DOS error → Alert copy
│   ├── editor/
│   │   ├── editor.h
│   │   ├── editor.c                  # document window, caret, selection, wrap-off layout
│   │   ├── buffer.c / buffer.h       # independent text, caret, and line indexes
│   │   ├── view.c / view.h           # pixel geometry, content size, scrolling
│   │   └── fileio.c                  # load/save, CRLF, binary sniff, size cap
│   ├── platform/
│   │   ├── plat.h                    # volumes, attrs, mkdir, pathcasecmp, sandbox, mem, beep
│   │   ├── plat_common.c             # shared path helpers that are pure C
│   │   ├── plat_dos.c                # DJGPP: drives, diskfree, DPMI memory, LFN flag
│   │   ├── plat_linux.c              # dosroot sandbox, fake drives, mallinfo (no MGRX)
│   │   ├── plat_clip.h               # clipboard API; GUI binary only
│   │   └── plat_clip.c               # MGRX clipboard wrapper; not linked into fs_test
│   └── res/
│       ├── icons.c                   # 32×32 icons from gfx/icons PNGs
│       ├── patterns.c                # desktop dither, title stripes, scroll track
│       └── glyphs.c                  # menu-bar glyph, check, pulldown arrow
├── third_party/
│   └── README                        # “bootstrap fills mgrx-1.5.1/; do not commit the tarball”
├── tools/
│   └── README                        # “bootstrap fills djgpp/ and cwsdpmi/; do not commit”
├── assets/
│   └── README.TXT                    # install guide, ≤50-col CRLF; copied to dosroot/C only
├── dosroot/
│   ├── README                        # sandbox policy
│   └── C/
│       ├── README.TXT                # build copy of assets/README.TXT (not the desktop)
│       └── SYSTOOLS/                 # empty fixture folder
├── tests/
│   ├── fs_test.c                     # host-side copy/move/delete/sandbox tests (no MGRX)
│   ├── fixtures/tree/                # known file tree for copy/move/delete tests
│   └── README                        # how to run host-side fs tests
└── dosbox/
    └── finder.conf                   # 640x480; mount dosroot/C as C:, dosroot/D as D:
```

### Makefile targets (eventual)

| Target | What it does |
| --- | --- |
| `make bootstrap` | Fetch+verify+build **MGRX X11 only** (`libmgrxX.a`). No DJGPP. |
| `make bootstrap-djgpp` | Fetch DJGPP tarball + NASM + CWSDPMI, smoke `-dumpversion`, build `libmgrx.a` via the Unix overlay |
| `make linux` | Full `bin/finder-linux` from all `src/` + `libmgrxX.a` `-D__XWIN__ -lmgrxX -lX11 -lm` |
| `make dos` | `bin/FINDER.EXE` launcher + `bin/FINDUI.EXE` UI + `bin/MODULES/SND` sound decoders + `bin/MODULES/PIC` picture decoders + `bin/MODULES/NETWORK.DXE` and `CURL.DXE` + copy `CWSDPMI.EXE` and `HELP.ZIP` beside it |
| `make run-linux` | `./bin/finder-linux` |
| `make run-dosbox` | `scripts/run-dosbox.sh` (stages EXE into a run dir; mounts `dosroot/C` as `C:`) |
| `make test-fs` | `tests/fs_test.c` + `src/fs/*.c` + `plat_linux.c` + `plat_common.c` — **no** MGRX, **no** `plat_clip.c` |
| `make clean` | objects and `bin/finder-linux`, `bin/FINDER.EXE` |
| `make distclean` | `clean` + remove `third_party/mgrx-1.5.1/` and `tools/djgpp/` (does not delete `pins.txt`) |

`CFLAGS` for the application:

```
-std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes -Wstrict-prototypes
-Werror=implicit-function-declaration -fno-common -O2
-Ithird_party/mgrx-1.5.1/include -Isrc
```

On DOS, Settings holds `MODULES/NETWORK.DXE` while the Network page is
selected. FTP and Kyushiki each acquire a reference to the same
`MODULES/CURL.DXE` image. It includes libcurl and Mbed TLS and declares
`NETWORK.DXE` as a DXE dependency. The DOS loader resolves socket
imports against the loaded Watt-32 image and libc imports against
Finder's exports. A separate,
sized WebSocket export leaves the original easy API unchanged. Releasing
the last curl reference runs cleanup and releases the curl image. Watt-32
runs `sock_exit` after the Network page and curl release their references.
Linux links libcurl and Mbed TLS statically.

Linux adds `-D__XWIN__` and stays at `-O2`. `FINDUI.EXE` replaces `-O2` with `-Os` and adds `-ffunction-sections`. Its link adds `-Wl,--gc-sections`. `-fdata-sections` is left off that compile: the DJGPP script `i386go32.x` places `.bss.*` in the loadable `.data` section. The installer and the DOS test programs stay at `-O2`. DOS adds nothing else (`__DJGPP__` is predefined). Link Linux with `-lmgrxX -lX11 -lm`. Link DOS with `-lmgrx -lm`. Application code uses `-std=gnu11`. MGRX keeps its own `CCOPT`.

---

## Toolchain & bootstrap (Step 1)

### Host packages

On Debian/Ubuntu-class Linux:

```
sudo apt-get install build-essential make gcc libx11-dev pkg-config \
    wget ca-certificates unzip tar bzip2 coreutils dosbox libfl2 cmake patch xz-utils
```

- `pkg-config` + `libx11-dev`: MGRX `makefile.x11` uses `pkg-config x11 --cflags/--libs`.
- `libfl2`: pinned DJGPP `ar` and `ranlib` load `libfl.so.2`. `scripts/fetch-djgpp.sh` refuses to continue when it is missing. Fedora package name is the same: `sudo dnf install libfl2`.
- `make bootstrap-djgpp` builds NASM 2.16.03 locally for Watt-32. No system NASM package is required.
- `dosbox` is optional for `make run-dosbox` but required for the Step 1 DOS acceptance path.

### Pinned downloads (`scripts/pins.txt`)

Host: **Linux x86_64**, Debian/Ubuntu-class glibc. These checksums were verified by live download on 2026-08-28 (NASM on 2026-12-12).

| Artifact | URL | Size | MD5 | SHA-256 |
| --- | --- | --- | --- | --- |
| MGRX 1.5.1 source | https://www.fgrim.com/mgrx/zfiles/mgrx151.tar.gz | 4 295 383 | `c98a6b3b6e648c23742499f33236a4c9` | `a2f8bf43abd2b3194172feb6f1d5ce4dc9a5f9049267f2540532aaa07f2877e4` |
| DJGPP cross, Linux x86_64, GCC 12.2.0 | https://github.com/andrewwutw/build-djgpp/releases/download/v3.4/djgpp-linux64-gcc1220.tar.bz2 | 80 596 981 | `1f6e2178fc1e04713bacca256aa36439` | `8464f17017d6ab1b2bb2df4ed82357b5bf692e6e2b7fee37e315638f3d505f00` |
| NASM 2.16.03 source | https://www.nasm.us/pub/nasm/releasebuilds/2.16.03/nasm-2.16.03.tar.xz | 1 032 388 | `2b8c72c52eee4f20085065e68ac83b55` | `1412a1c760bbd05db026b6c0d1657affd6631cd0a63cddb6f73cc6d4aa616148` |
| CWSDPMI r7 binaries | https://www.delorie.com/pub/djgpp/current/v2misc/csdpmi7b.zip | 71 339 | `6e9c8a7c396454031abdf586fa55b70f` | `deacda0488e1cdd7c4a9f32fab45662b34c0ed6b2d7d4d13bc07041b62004a8c` |

Layout after extract:

- MGRX tarball top-level `mgrx151/` → rename/move to `third_party/mgrx-1.5.1/`.
- DJGPP tarball top-level `djgpp/` → `tar -xjf … -C tools/` yields `tools/djgpp/bin/i586-pc-msdosdjgpp-gcc`.
- `scripts/fetch-nasm.sh` builds the host tool at `tools/nasm/bin/nasm`. Export `W32_NASM_` to select an existing NASM executable instead.
- CWSDPMI zip: `bin/CWSDPMI.EXE` → copy to `bin/CWSDPMI.EXE` and into the DOSBox run directory.

CWSDPMI mirrors (primary first): (1) Delorie URL above; (2) https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/system/cwsdpmi/csdpmi7b.zip ; (3) author page https://sandmann.dotster.com/cwsdpmi/ (HTML index, live 200 OK in 2026-08, path to the zip may move — always checksum). Source zip for the GPL notice: Delorie `csdpmi7s.zip`.

MGRX GitHub mirror of the same 1.5.1 tree: https://github.com/malfer/mgrx — still verify SHA-256 of the official tarball.

`scripts/fetch.sh` algorithm: if the destination exists and **both** MD5 and SHA-256 match, skip; else download to a temp file, verify both, atomic rename. Refuse to proceed on mismatch. PR1 cannot merge without `scripts/pins.txt` containing these rows.

After DJGPP unpack: `tools/djgpp/bin/i586-pc-msdosdjgpp-gcc -dumpversion` must print `12.2.0`.

**Optional** gcc-from-source: `scripts/build-djgpp-from-source.sh` clones https://github.com/andrewwutw/build-djgpp and runs `./build-djgpp.sh 12.2.0` with `DJGPP_PREFIX` set to `tools/djgpp`. Not the default; takes hours and needs extra host libs (gmp/mpfr/mpc).

### MGRX configure flags

`scripts/patch-mgrx.sh` writes `third_party/mgrx-1.5.1/makedefs.grx` from the upstream file with these values (only these lines change):

```
INCLUDE_GRGUI=n
HAVE_LIBJPEG=n
HAVE_LIBPNG=n
NEED_ZLIB=n
INCLUDE_SHARED_SUPPORT=n
BUILD_I386=n
BUILD_X86_64=y          # Linux X11 host lib
BUILD_ARM=n
```

Leave `CC=gcc` for the X11 build. Do not change `CCOPT` (`-std=gnu11` is MGRX’s business).

### Building MGRX for Linux X11

```
cd third_party/mgrx-1.5.1/src
make -f makefile.x11
# produces third_party/mgrx-1.5.1/lib/unix/libmgrxX.a
```

Headers: `third_party/mgrx-1.5.1/include/mgrx.h`, `mgrxkeys.h`, `mgrxcolr.h`. Application compile line (from MGRX manual, x86_64 X11):

```
gcc -std=gnu11 -D__XWIN__ -o bin/finder-linux $(objs) \
    -Lthird_party/mgrx-1.5.1/lib/unix -lmgrxX -lX11 -lm
```

### Building MGRX for DJGPP from Linux (important)

Upstream `src/makefile.dj2` is a **native DOS** makefile (`del`, `copy`, `command.com`, backslash paths). It is **not** usable as-is under Linux GNU make with a cross compiler. v1 does **not** try to run that makefile under DOSBox.

`scripts/build-mgrx-djgpp.sh` is a Unix overlay. **Normative rule (do not transcribe an abbreviated object list from this design):**

1. Set `CC=$DJGPP_PREFIX/bin/i586-pc-msdosdjgpp-gcc`, `AR=…-ar`, `RANLIB=…-ranlib`.
2. **Parse** `third_party/mgrx-1.5.1/src/makefile.dj2` and `stdobjs.mak` for `STD_*` (or `STD_Oa`/`STD_Ob`), `GRGUI_1` (**omit** — `INCLUDE_GRGUI=n`), `DJ_O` **in full**, and `NOJPG_1` / `NOPNG_1` (because JPEG/PNG are off). `DJ_O` in MGRX 1.5.1 includes `fdrivers/egavga1.o`, `fdrivers/ega4.o`, all `lfb*` / `svga*` / `vga8x.o` / `lfbblt*` objects, `input/grev_dj2.o`, `input/clb_gen.o`, `misc/dj2delay.o`, `misc/dosmisc.o`, `vdrivers/stdega.o`, `vdrivers/stdvga.o`, `vdrivers/u_egavga.o`, `vdrivers/u_vesa.o`, `vdrivers/u_vsvirt.o`, `vdrivers/vesa.o`, plus JPEG/PNG stubs. Missing any of these yields a `libmgrx.a` that fails to link or fails at `GrSetMode`.
3. Compile those `.c` files with MGRX `CCOPT` (`-std=gnu11 -O1 -Wall`), `INCDIR=-I. -I./include -I../include`, and `GRXVDJ2=y` (as `makefile.dj2` does before including `makedefs.grx`).
4. Archive `third_party/mgrx-1.5.1/lib/dj2/libmgrx.a`.
5. **Do not** build `UTILP` (`bin2c.exe`, `fnt2c.exe`, `vesainfo.exe`, `modetest.exe`). **Do not** `include depend.dj2` (DOS paths). **Do not** run the `clean` rules that call `del`.
6. Comment at the top of `build-mgrx-djgpp.sh`: generated from MGRX **1.5.1** `makefile.dj2` + `stdobjs.mak`; a tarball bump requires regeneration.

MGRX 1.5.1 `makedefs.grx` has **no** `CROSS_PLATFORM` / `HAVE_UNIX_TOOLS` knobs (those existed in old GRX). Setting them does nothing; the overlay is mandatory.

Application DOS link:

```
i586-pc-msdosdjgpp-gcc -std=gnu11 -Os -ffunction-sections -Wl,--gc-sections \
    -o bin/FINDUI.EXE $(objs) \
    -Lthird_party/mgrx-1.5.1/lib/dj2 -lmgrx -lm
```

DJGPP emits COFF + a DOS stub. The stub looks for a DPMI host:

- **DOSBox** provides DPMI internally; `CWSDPMI.EXE` is optional there.
- **FreeDOS / real DOS** need `CWSDPMI.EXE` in the same directory as `FINDER.EXE` or on `PATH`. Always bundle it.

### DOSBox run

Linux `dosroot/C` **is** DOS `C:\`. Do **not** mount `bin/` as `C:` and do **not** mount the `dosroot/` parent as `D:` (that would make the install guide `D:\C\README.TXT`).

`scripts/run-dosbox.sh`:

1. Create a gitignored run directory `build/dosbox-run/` (or `/tmp/dos-finder-run/`).
2. Copy `bin/FINDER.EXE`, `bin/FINDUI.EXE`, `bin/CWSDPMI.EXE`, `bin/HELP.ZIP`, and `bin/MODULES` into `dosroot/C/` for the session (or into the run dir **and** `PATH` via a tiny `C:\` that is `dosroot/C` — preferred: copy the two EXEs into `dosroot/C/` if not already there; they are gitignored).
3. Write `finder.conf` `autoexec` as below.
4. Launch DOSBox.

`dosbox/finder.conf` (essentials):

```
[sdl]
fullscreen=false
[cpu]
core=auto
cycles=max
[dos]
xms=true
ems=true
umb=true
[dosbox]
machine=svga_s3
[mouse]
builtin_dos_mouse_driver_model=wheel
[midi]
mpu401=none
[autoexec]
mount C path/to/repo/dosroot/C
mount D path/to/repo/dosroot/D
C:
FINDER.EXE
```

If `dosroot/D` does not exist, omit the `D:` mount and hide the Saved HD desktop icon. `machine=svga_s3` still offers VGA 16-color 640×480; MGRX `stdvga` will take it. Mouse is enabled by default in DOSBox. DOSBox provides DPMI internally; `CWSDPMI.EXE` is still copied so the same tree boots on FreeDOS.

### Startup

Finder's interface starts in `src/shell/main.c`; the DOS `FINDER.EXE` supervisor starts the separate sibling `FINDUI.EXE` as a child so the interface can unload before running another program. The Step 1 checkerboard program and `FINDER_HELLO` are gone. `src/shell/video.c` selects the graphics mode. Finder Settings lists the modes the driver reports. `--640x480`, `--800x600`, `--1024x768`, and `FINDER_RES` are session overrides. The default request is 640×480. Then the event loop runs finderui.

---

## finderui toolkit (Step 2)

Application actions cross the toolkit boundary through `UiHandlers`, copied by
`ui_set_handlers` after `ui_init`. Finder, the installer, and the UI gallery
register their own handlers; missing callbacks are safe no-ops. Menu command
IDs are opaque to the toolkit, with zero reserved for no shortcut. The toolkit
calls `prepare_frame` before collecting damage, then paints the current menus.
Keyboard priority is modal dialog, window capture, menu shortcuts/navigation,
front-window `event_content`, then the application's fallback key handler.
Document typing and selection drags use `event_content`; the UI core does not
call the editor directly. The filesystem picker reports removable-media changes through its own
`fileui_picker_media_handler`, outside the toolkit. `ui_init` and `ui_shutdown` clear registered handlers.


`finderui` is a small immediate/retained hybrid: widgets are retained structs in fixed pools; painting is immediate into the backbuffer every frame.

### Pixel metrics (`src/ui/ui_metrics.h`)

Measured from System 6 chrome in the reference PNGs and canonical Inside Macintosh desktop metrics. Values are **logical pixels** at 640×480.

| Token | Px | Notes |
| --- | --- | --- |
| `UI_SCREEN_W` / `UI_SCREEN_H` | `GrScreenX()` / `GrScreenY()` | actual mode; default request 640×480; optional 800×600 / 1024×768 |
| `UI_MENUBAR_H` | 20 | white bar, 1px black rule on the bottom edge (rule is inside the 20) |
| `UI_MENU_PAD_X` | 8 | left padding before the first menu title; gap between titles ~12 |
| `UI_TITLEBAR_H` | 19 | includes 1px black window frame top |
| `UI_CLOSEBOX` | 11 | square; top-left of title bar, 8px from window’s inner left, 3px from title top |
| `UI_CLOSEBOX_INSET` | 8 | 1px gap, 6px stripe, 1px gap |
| `UI_ZOOMBOX` | 11 | square; top-right of title bar, 8px from window’s inner right, 3px from title top |
| `UI_ZOOMBOX_INSET` | 8 | |
| `UI_ZOOMBOX_INNER_W` | 7 | inner square width; shares outer top-left |
| `UI_ZOOMBOX_INNER_H` | 7 | inner square height; bottom edge is the fourth pinstripe |
| `UI_ZOOM_MARGIN` | 2 | inset around a maximized window, below the menu bar |
| `UI_INFOSTRIP_H` | 20 | counts in `PC6x8`, then black / white / black under the text |
| `UI_SCROLL_W` | 16 | classic Mac scrollbar thickness |
| `UI_GROWBOX` | 16 | overlaps both scrollbars at bottom-right |
| `UI_ARROW` | 16 | scrollbar arrow button is 16×16 |
| `UI_FRAME` | 1 | black outer frame |
| `UI_WINDOW_MIN_W` / `_H` | 128 / 80 | grow-box clamp |
| `UI_ICON` | 32 | 32×32 16-color VGA icon |
| `UI_ICON_LABEL_H` | 24 | up to two lines of 8×8 or one line of 8×14 |
| `UI_ICON_GRID_W` | 80 | folder-window icon cell |
| `UI_ICON_GRID_H` | 64 | |
| `UI_DESK_RIGHT` | 24 | right inset so icon labels (e.g. `C: (MS-DOS)`) are not clipped |
| `UI_DESK_GAP` | 8 | vertical gap between desktop icon cells |
| `UI_SHADOW` | 2 | pulldown and dialog drop shadow: black copy offset +2x+2y, drawn first |
| `UI_DIALOG_FRAME` | 5 | modal: 1 px black outer line, 2 px white gap, 2 px black inner line |
| `UI_BTN_H` | 20 | |
| `UI_BTN_W` | 62 | Cancel/OK typical |
| `UI_DEFAULT_RING` | 4 | 3 px rounded default-button ring + 1 px white gap |
| `UI_MENU_ITEM_H` | 16 | |
| `UI_MENU_SEP_H` | 6 | |
| `UI_MENU_MIN_W` | 160 | File menu in the screenshot is ~160–180 |
| `UI_DIALOG_W` | 420 | Alert/Confirm outer width (from Alert Dialog.png ~ proportional to 640) |
| `UI_DIALOG_H_ALERT` | 140 | Alert inner height including buttons |
| `UI_DIALOG_H_CONFIRM` | 140 | Confirm (two buttons) |
| `UI_DIALOG_H_PROMPT` | 160 | Rename prompt (name field) |
| `UI_DIALOG_ICON` | 32 | left icon in Alert/Confirm |
| `UI_DIALOG_ICON_X` | 20 | icon left inset inside inner frame |
| `UI_DIALOG_TEXT_X` | 64 | message left (icon + gap) |
| `UI_DIALOG_TEXT_Y` | 24 | message top inset |
| `UI_DIALOG_BTN_Y_OFF` | 28 | button row is this many px above inner bottom |
| `UI_DIALOG_BTN_GAP` | 16 | gap between Cancel and default |
| `UI_ROUND_R` | 4 | button corner radius (see rounded-button algorithm) |
| `UI_PROGRESS_W` | 360 | Progress dialog width |
| `UI_PROGRESS_H` | 120 | Progress dialog height |
| `UI_PROGRESS_BAR_H` | 12 | determinate bar thickness |
| `UI_PROGRESS_BAR_X` | 16 | bar left inset |
| `UI_ABOUT_W` | 480 | Fixed About window width |
| `UI_ABOUT_H` | 234 | Initial About window height |
| `UI_LICENSE_W` | 560 | License text window |
| `UI_LICENSE_H` | 320 | |
| `UI_PICKER_W` | 420 | Open/Save dialog width |
| `UI_PICKER_H` | 280 | Open; Save is +40 for the name field |
| `UI_PICKER_LIST_H` | 16 | file-list row height |
| `UI_PICKER_DIRBTN_W` | 160 | directory-parent button (folder icon + name) |
| `UI_PICKER_DIRBTN_H` | 20 | |
| `UI_PICKER_BTN_W` | 80 | Drive / Desktop / Open / Save / Select / Cancel |
| `UI_FIELD_H` | 16 | Save-as filename field height |
| `UI_SCROLL_THUMB_MIN` | 16 | scrollbar thumb minimum |
| `UI_LIST_ROW_H` | 16 | list-view row (PC8x14 + 1 px pad) |
| `UI_LIST_HEADER_H` | 16 | column-header strip |
| `UI_LIST_ICON` | 16 | 16×16 reduction of the 32×32 icon |
| `UI_LIST_COL_NAME` | 200 | Name (icon + label); remaining width can grow |
| `UI_LIST_COL_SIZE` | 72 | Size, right-aligned |
| `UI_LIST_COL_KIND` | 98 | Kind, including 4 px padding on each side of QuickTime movie |
| `UI_LIST_COL_DATE` | 72 | Date in the selected ten-character format |
| `UI_LIST_COL_COMMENT` | 200 | Comment column, at most 200 px. Omitted when the row is too narrow |

**Measure-from-PNG rule:** the tokens above are normative anchors. If a screenshot disagrees by ≤2 px, prefer the table. Dialogs are **centered** on the live desktop (default 640×480; optional 800×600 / 1024×768) — not necessarily matching the PNG’s absolute x/y. Default-button ring is a rounded rect **outside** the button, 3 px padding (`UI_DEFAULT_RING`), 2 px stroke (two concentric 1px black rounded rects).

**Rounded-button algorithm:** fill a rect inset by `UI_ROUND_R` on each axis, then `GrFilledCircle` (or four `GrFilledCircle` quadrants) of radius `UI_ROUND_R` at the corners; outline with `GrBox` plus four `GrCircleArc` 90° corners. v1 may approximate with `GrBox` + missing 1 px corners if arcs are slow — acceptable if the default ring still reads as rounded in the PNG.

Title bar **active**: six 1px black lines, each separated by 1px white, starting 3px below the top frame. The close box and zoom box sit on that band: their top and bottom edges are the first and last lines. A 6px piece of each line sits between the frame and each box, with a 1px gap on both sides of the box. A white lozenge (padding ~6px) covers the lines around the centered title. Lines are aligned to the window, not the screen. **Inactive**: solid white title bar and black text, with no lines, no close box, and no zoom box. A click on that bar brings the window forward. This matches `Multiple Files Window.png`. Close box is top-left; zoom box is top-right (`Files Window.png`).

Window **outer** frame: 1px black rectangle. No 3D bevel.

### Pattern fills (`src/res/patterns.c`)

MGRX `GrBitmap` patterns are **always 8 pixels wide**. Heights are ours.

| Name | Bits (hex per row) | Use |
| --- | --- | --- |
| Desktop 50% | `AA`, `55` | desktop background |
| Title stripes | six 1px lines in `ui_window.c` | active title bar only; not a `GrPatternFilledBox`. The `FF`/`00` bitmap remains the gallery swatch |
| Scroll track | `AA`, `55` 50% dither | active scrollbar page region (`Scrollbar-display.png`); idle track is white, no thumb |
| Disabled text | not a fill — draw in black then XOR a 50% dither on the glyph bounding box, **or** draw every other pixel. Pick: **stamp the string in black, then AND a 50% pattern in white** so glyphs look gray/dotted as in Menu.png “Print”. |

In a 16-color or 256-color mode, a desktop pattern other than solid is rendered once into a screen-sized picture in `src/res/patterns.c`. Each later fill copies its rectangle from that picture. The picture is aligned to screen (0,0), so a window move does not slide the pattern. It is built again when the color, the pattern, the screen size, the frame mode, or the allocated color handles change. Solid, and every mode deeper than 256 colors, calls `GrPatternFilledBox` on each rectangle and does not keep the picture. Scroll tracks, the gallery stripe swatch, and the Settings preview still call `GrPatternFilledBox` on their own rectangles. If the picture cannot be allocated, the desktop fill uses `GrPatternFilledBox` for that rectangle.

### Font strategy

v1: **MGRX built-in** `GrFont_PC8x14` for menus, titles, and dialogs. Document text and the License and Attribution window use the light face `GrFont_PC8x14t` (`pc8x14t.fnt`), still an 8 by 14 cell. `GrFont_PC8x8` is allowed in tight dialogs if 14px does not fit. Icon captions, list-view rows, the folder info strip, progress detail lines, and the boot status line use `GrFont_PC6x8`. List headers stay `PC8x8`. Set `GrSetDefaultFont(&GrFont_PC8x14)` at startup.

A Chicago-like proportional bitmap converted to MGRX `.fnt` (`GrLoadFont`, `GrDumpGrxFont` / FEdit / [GrxFntConv](https://github.com/SuperIlu/GrxFntConv)) is a **follow-up**, not a Step 2 blocker (Key Decision 28). **Do not** copy Apple’s Chicago from a ROM dump or from copyrighted font files.

Menu shortcut: the text `Ctrl+` and the letter (`Ctrl+N`, `Ctrl+O`, `Ctrl+I`, `Ctrl+D`, …). There is no command-key picture. 12 px of clear space sits to the right of that letter. `Del` uses the same right inset. The menu check is a square `gfx/glyphs/check.png` that fits in the 16 px row, drawn 2 px inside the left edge. Every item label starts 2 px after that square, so a check does not move the text. A highlighted row draws the shortcut text in white and inverts each opaque check pixel.

Menu glyphs (`df.png`, `check.png`, `down.png`, `submenu.png`, `folder_lock.png`): same 16 VGA colors and transparency as the icons, baked by `scripts/png2glyph.py` into `build/gen/glyphs_data.h`. The monogram is 12×12. The check is 10×10. The down arrow is 9×5. A row that opens a submenu draws `submenu.png` in the shortcut column, with the same 12 px right inset as a shortcut, and a highlighted row inverts it. The folder lock is 8×8. `folder_trash.png` is 8×8, the same size as the folder lock. The Trash folder and every folder inside it draw it in that same place. The strip does not invert it. The monogram is drawn at y=4 in the 20 px menu bar, so keep a menu glyph’s height at 15 or less. `icon_lock.png` is the badge on a 32×32 icon and may be up to 32×32. `icon_lock_16.png` is the 8×8 badge on a file in a 16 px list row. An open menu title, and a highlighted row, inverts each opaque pixel to its EGA complement. `down.png` sits on the right of a pulldown button (Settings Resolution and Colors, and the Open/Save folder control). A pressed button inverts it the same way. An open Settings list marks the current choice with the menu check, 2 px inside the left edge, and inverts it on a highlighted row. Every label starts after that square. The Open/Save folder list keeps its folder and volume icons and does not draw the check. `folder_lock.png` sits in the folder info strip, at the left pad before the item count, only when that open folder or drive cannot be written. It is not drawn on desktop icons or in icon view. In list view, a read-only folder draws it at the lower right of the 16×16 icon. A CD-ROM drive is read-only. A folder is read-only when that folder’s DOS attribute has the read-only bit, or when it sits on a CD-ROM. The strip does not invert the lock. A selected list row does. A read-only file does not draw that glyph. `icon_lock.png` is drawn at the lower right of a read-only file or folder in icon view and on the desktop, when the folder that contains it can still be written. A file in list view draws `icon_lock_16.png` there instead, so the badge stays inside the 16 px row. A selected icon inverts it. The icon grid and the list row stay the same size. `play.png`, `pause.png`, `stop.png`, `prev.png`, and `next.png` are the sound-window buttons. `prev.png` and `next.png` are drawn only while a disc is loaded. The Play/Pause button draws `pause.png` while the sound is playing and `play.png` while it is paused or stopped. Stop draws `stop.png`. A pressed button inverts the mark. Rebuild to change a PNG.

### Bitmap icon format

32×32 icons are 16-color PNGs in `gfx/icons/` (one file per icon, named in `gfx/icons/icons.txt`). `scripts/png2icon.py` bakes them into `build/gen/icons_data.h` at compile time. The Finder binary does not decode PNG. Replace a PNG and rebuild to change an icon.

Opaque pixels must be exact VGA/EGA colors (`EGAR_*` in `mgrxcolr.h`). Alpha below 128 is transparent. Stored pixels are `0` for transparent and `1..16` for the EGA index plus one. `icons_init` maps those indexes with `GrAllocColor2` after every mode set (`finder_restore_gfx`).

List view uses the `*_16` arrays. If `gfx/icons/folder_16.png` is present (the 32×32 filename plus `_16`, same for every icon), that 16×16 PNG is baked in. Otherwise the array is a 2×2 reduction of the 32×32 image: a block that contains black and transparency stays black, so the outline survives; otherwise the majority opaque color wins, and black wins a tie.

```c
typedef struct {
    char name[16];
    const unsigned char *px;    /* 32*32, 0 = transparent, 1..16 = EGA+1 */
    const unsigned char *px16;  /* 16*16 file, or a 2x2 reduction */
} UiIcon;
```

Blit plots each opaque pixel. Selection remaps every EGA color to its complement (brown pairs with light blue; the other pairs are exact RGB inverses) and leaves transparent pixels transparent. The label still inverts to a black lozenge.

Original art, not Apple `ICN#`: folder, the Applications folder (`apps.png`, the `APPS` directory beside Finder only; another folder named `APPS` stays the ordinary folder), an application folder (`app.png`, the program window with a folder tab; a directory whose name ends in `.APP` directly inside Finder's `APPS` folder), executable (`program.png`, a program window; `.EXE` / `.COM` / `.BAT`), document (`document.png` for editable text: `.TXT`, `.MD`, `.C`, `.H`), plain file (`file.png` for every other file), picture (`image.png` for `.BMP`, `.PCX`, `.JPG`, `.JPEG`, `.PNG`, `.GIF`, `.TGA`, `.PCD`, `.TIF`, `.TIFF`, `.PIC`, `.PSD`), sound (`sound.png` for `.WAV`, `.MP3`, `.MOD`, `.S3M`, and `.XM`; `midi.png` and `midi_16.png` for `.MID` and `.MIDI`; `track.png` and `track_16.png` for an audio CD track), zip archive (`zip.png` for `.ZIP`), hard disk (`disk.png`), floppy (`floppy.png`), CD-ROM drive (`cdrom.png`), trash, alert (`alert.png`, the question mark on Confirm and Prompt), information (`info.png`), error (`error.png`), and the DF program icon (`finder.png`).

Desktop layout (`Desktop.png` homage, live contents): a **right column**, top to bottom: present volume icons, then `DESKTOP` folder items (folders first, then name), Trash at the **bottom** of the rightmost column (Trash y is `UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4`). Overflow wraps to a new column to the left. Labels centered under icons, black text, complete directory-entry names (8.3 or LFN).

On DOS, each present letter is a volume icon captioned from the FAT volume label (`C: (MS-DOS)`). The picture follows the drive: `A:` and `B:` are floppies, MSCDEX letters are CD-ROM drives, everything else is a hard disk. On Linux, every `dosroot/A`…`Z` directory that exists; `A:` and `B:` are floppies, and a `dosroot/D.CD` file (next to `D.VOL`) marks that letter as a CD-ROM. Labels come from `dosroot/C.VOL` (seeded `MS-DOS`). The desktop folder starts empty. `README.TXT` stays beside the program. System Tools is `C:\SYSTOOLS` (open from the volume window, not a pinned desktop icon).

### C interfaces (normative)

The definitions in `src/ui/finderui.h` and `src/ui/ui_metrics.h` are the
widget contract. Application kind constants and the 16-folder limit
are defined in `src/shell/window.h`, and `app_window_create` applies the
Finder defaults and error reporting. `UiWindowKind` is an opaque integer
tag to the toolkit; no toolkit branch interprets a folder, editor,
picture, or dialog tag. The generic pool holds 32 windows.

Desktop item metadata lives in `src/shell/desktop_model.c`, separately from
visual icon state. Drag destination kind, index, and path are private to
the application controller; only its visual highlight enters `UiState`.

Window capabilities explicitly select scrollbars, grow/zoom controls,
information strips, wheel steps, and a content cursor. Content, header,
popup, key capture, and cursor/wheel overrides remain callbacks.
`UiGlyph` supplies art and dimensions for menu marks, information-strip
marks, and desktop badges. The application supplies drop highlighting.

`UiTextField` owns selection, caret, scrolling, a caller-provided buffer
capacity, a byte range, and an optional partial-text acceptance callback.
`ui_prompt_field` additionally takes a final validator and context. A
short plain field does not imply a DOS filename. Filename, volume-label,
and per-volume limits live in `src/fileui/fields.c`.

`UiProgress` owns up to three caller-formatted text lines, a range,
indeterminate and cancellation flags, and an owner identity. The toolkit
never interprets operation names. `src/fileui/progress.c` formats filesystem
hooks; picture loading uses `ui_progress_message` and `ui_progress_input`.
An update retains a previously taken cancellation, and a different owner
cannot replace an active panel. Indeterminate panels fill the bar with light
gray and black diagonal lines moving right at 1 px per 100 ms. All progress detail
lines use PC6x8; the headline retains PC8x14. Those lines are drawn 1 px to the right of the headline cell so the ink shares its left edge. From and To are 12 px apart.

`src/fileui/picker.c` privately owns the picker state and folder model.
It uses a generic `UiState.modal` surface with draw, hit-test, cursor,
and wheel callbacks. It seeds from any live window's optional location
callback, falling back to `C:/`. A file path seeds that file's parent
folder. A directory, a zip archive, and a folder inside a zip stay as the
listed folder. The application registers removable-media
notifications with this service. `UiHandlers.event_filter` handles
application interception; `ui_dispatch_overlay` routes overlay input
without closing or hiding the modal. Help policy stays in `src/apps/help/`.

Resource APIs are declared in `src/res/resources.h`; file-type icon
classification is a filesystem UI service. No toolkit source includes
application preferences, filesystem headers, or the filesystem UI layer.
The toolkit-link test omits all filesystem UI and filesystem objects.


**Title truncation:** if `GrFontStringWidth(title)` exceeds the lozenge (title-bar width minus close box minus zoom box minus 24 px pad), draw as many characters as fit then a `…` (three periods in PC8x14). Inactive and active use the same rule.

Window **content rect** (client):

```
cx = x + UI_FRAME
cy = y + UI_FRAME + UI_TITLEBAR_H + (has_info ? UI_INFOSTRIP_H : 0)
cw = w - 2*UI_FRAME - UI_SCROLL_W
ch = h - 2*UI_FRAME - UI_TITLEBAR_H - (has_info ? UI_INFOSTRIP_H : 0) - UI_SCROLL_W
```

Grow box occupies the 16×16 at `(x+w-UI_FRAME-16, y+h-UI_FRAME-16)` **on top of** both scrollbar ends, as in Files Window.png.

### Window manager

Settings keeps its page selector and footer fixed around a clipped, vertically
scrollable control pane. General contains Desktop, Files Windows, and Menu blinking groups.
Screen contains Screen, Screensaver, and Performance groups. The vertical scrollbar uses the
ordinary arrow and thumb drawing, visible only when the page overflows its
viewport, with click/hold arrows, track paging and thumb
dragging. Thumb dragging follows Show contents while scrolling. Page Up/Down and
the wheel scroll the controls; Tab reveals the focused control. Each page keeps
its own scroll offset while Settings is open. Controls outside the viewport do
not receive clicks through the footer. Settings still fits in 448 by 380 pixels.

The Screensaver group has an enable checkbox, an idle delay in minutes,
and a Style popup. Blank fills the screen with black. Random Icons uses
the same black background and shows a single Finder icon at a random
position on a patch of the current desktop color and pattern. The patch
extends two pixels beyond the icon bitmap on every side. The first icon
appears on activation. Every two seconds a different icon replaces it.
DVD bounces one Finder icon on a diagonal across that black screen at
100 pixels per second on each axis. The icon changes once when a frame
hits an edge. A corner, where both axes reverse together, still changes
the icon once. A two-pixel white outline follows the icon's opaque
pixels so a dark icon stays visible. The outline is hardware white and
the field stays hardware black, including while dark mode is on.
Every style hides the pointer and consumes the
first key, mouse button, or mouse move when restoring the desktop. OK or
Apply saves the style as `saverstyle` in `FINDER.INI`: 0 is Blank, 1 is
Random Icons, and 2 is DVD. A missing or invalid
style uses Blank, and the enable checkbox defaults to off.
Idle and animation deadlines are handled in `src/saver/saver.c`.
`src/saver/view.c` sets up the screen context and delegates drawing to
`src/saver/blank.c`, `src/saver/random_icons.c`, or `src/saver/dvd.c`.
The main loop schedules events and restores the desktop when the saver wakes.

**Remember open windows** is an unchecked checkbox in the Files Windows
group on General, after Default view and Clear saved views in visual and Tab order. OK and Apply
save the choice; Cancel, the close box, and Esc discard the draft. The choice
and the last confirmed quit's list live in `FINDER.WIN` beside the executable
(`plat_install_dir`), with no new `FINDER.INI` key. Default-off quits write no
session file. Disabling persists immediately so the old list is not restored.
Enabled quit rewrites the list after all document save confirmations and before
disposing any document, including paths assigned by Save As. Cancelling any
confirmation leaves the windows open and the saved list untouched.
If saving the window list fails, show "Cannot save open windows. Quit anyway?"
with Cancel and Quit buttons. Cancel leaves Finder open; Quit continues shutdown
without saving the window list, after the document save confirmations above.

`src/shell/session.c` records paths, frames, stacking order and focus.
Files windows use their saved location view or the configured default.
Hosted document records store the original bundle ID and the app's saved
state. Text Editor retains the caret, Picture Viewer retains scale, and
Viewer retains view mode, wrap and top byte offset. SDK apps can register
local document windows and their view state for the same restore flow.
Restore opens the saved bundle even if the default association has changed. Maximized
windows also retain their normal frames. Remote folders store a profile ID
and a remote path. Finder asks once per profile after the desktop is visible.
Other windows, unnamed documents and temporary remote document snapshots
are excluded.
Startup restores after the desktop and menus are ready, holding ordinary frames
behind the boot screen. Missing paths are skipped; pictures are skipped below
256 colors. Archive pictures use the ordinary extraction and cleanup path.
Frames are clamped to the current screen. Desktop focus remains `active_win == -1`.
New hosted document records use kind `A` with `app=` and `state=` lines.
Finder still reads the original Editor, Picture Viewer and Viewer kinds
`D`, `P` and `V`.
The versioned text file is written through `FINDER.WNT` with a `FINDER.WNB`
rollback copy for DOS rename semantics. Malformed records are skipped and
unknown file versions default to disabled. Session reads, writes, restoration
and per-path results use the opt-in log. `make test-session` checks persistence,
restoration, errors, and quit ordering; `make test-settings` covers the draft,
commit, cancel, hit targets, scrolling and Tab order.

- Overlapping, not tiling. z-order list. Front window has the striped title; others white.
- Drag: left-press in title bar (not on close box or zoom box) starts `UI_TRACK_TITLE`. Default: the same dotted XOR rectangle as the window zoom (one pixel on, one pixel off, XOR with white, on the screen, not the backbuffer) follows the pointer, and the window moves once on release. The outline is the window frame. It cannot go above the menu bar. **Show window while dragging** (`FINDER.INI` `livedrag`, default 0) moves the window live instead: each step that changes position invalidates the old rectangle and the new one, both including `UI_SHADOW`. If the window is maximized (`zoomed`), the press restores `rest_w`/`rest_h` first and places the restored window under the cursor, then the drag moves that unmaximized rect.
- Close box: left-press, track until release; if release still inside the box, `close_query` then destroy. Classic Mac “press inside, release inside”. While the pointer is down inside the box, the 11×11 control is the pressed glyph (center gap and corner ticks). Dragging outside restores the idle box.
- Zoom box: same press-inside/release-inside tracking (`UI_TRACK_ZOOMBOX`). Folder and document windows (`has_zoom`); dialogs do not. First click stores `x,y,w,h` in `rest_*` and sizes the window to fill the screen below the menu bar with a `UI_ZOOM_MARGIN` (2 px) gap on all sides (`x=2`, `y=UI_MENUBAR_H+2`, `w=UI_SCREEN_W-4`, `h=UI_SCREEN_H-UI_MENUBAR_H-4`). Second click restores `rest_*` (unmaximized, movable). A live resolution change re-applies the maximized rect while `zoomed` is set. Idle draw: 11×11 outer square, 7×7 inner square sharing the outer top-left (`Files Window.png`). The inner bottom edge is the fourth title pinstripe. While the pointer is down inside the box, that inner square is replaced by the same pressed glyph as the close box. Dragging outside restores the idle box.
- Grow: press in grow box, track, clamp to min size and screen. A window may also set `max_w` and `max_h` (0 means no extra limit). The frame never grows past that maximum, and the minimum still wins when the picture is smaller than the smallest window. A drag that starts above the maximum starts from the maximum, so the next movement shrinks from the picture. Default: that same dotted XOR rectangle follows the new size, and the window changes size once on release. **Show window while dragging** (`livedrag`) resizes the real window every frame instead, and content and scrollbars reflow as it goes. Growing a maximized window clears `zoomed` on the press, so the size committed on release is the user rect. A picture's maximum is the frame for the chosen size: half, full, double, or the largest fit on the screen. Fill screen leaves the maximum unset because the picture scales to cover the frame. Fit also sets the content aspect. Grow and clamp then shrink a smaller frame so the picture fills it. The zoom box uses that same maximum, and an axis that still fills the screen keeps the zoom margin.
- Clip children: all content drawing is done with `GrSetClipBox` on the content rect after `GrSetContext(back)`.
- Desktop is not a `UiWindow`; it is a layer behind all windows.
- Max 32 windows in the pool; **max 16 folder windows** (Key Decision 19). A 17th folder or a 33rd window: Alert “Too many windows to open.” and **refuse** (do not close LRU).
- **Scrollbar thumb:** `thumb_len = max(UI_SCROLL_THUMB_MIN, track_len * visible / content)` with integer math; white fill, 1 px black border. If `content <= visible`, draw a **white track only** (no thumb, no dither), arrows still present. A framed list always draws that bar. Active track is 50% dither (`Scrollbar-display.png`). Page-click (track above/below thumb) moves by `visible - 16` on a pixel bar, or by one less than the visible rows on a framed list. An arrow click moves by 16 px on a pixel bar, or one row on a framed list. Holding the arrow repeats that step (250 ms, then every 50 ms) until that end of the file or list, or until the button is released. The held arrow button is filled black and its triangle is white. The same hold applies to a framed list, one row at a time: the Open/Save list, Search results, Manage Connections, the installer drive list, and the Settings section list. Dragging a scrollbar thumb moves the content on every step when `FINDER.INI` `livescroll` is 1 (the default, **Show contents while scrolling**). That covers a folder, a picture, a document, the license window, and a framed list (the Open/Save file list, Search results, Manage Connections, the installer drive list, and the Settings section list). When it is 0, the thumb moves and the content changes once on release. Arrow clicks and page clicks still scroll on each step. The checkbox sits in Screen > Performance with **Show window while dragging**. It applies immediately. Cancel, the close box, and Esc restore the saved value. **Scroll with the mouse wheel** (`FINDER.INI` `wheel`, default on) is the second checkbox on the Mouse page, under **Swap left and right mouse buttons**. One notch scrolls the view under the pointer and does not raise that window: three rows in a folder list, Search results, an Open/Save list, Manage Connections, or the installer drive list; one icon row in icon view; 48 px in a document, a picture, the license window, or the Settings pane. The CD drive and track lists move three rows when those lists scroll. The installer license page moves three lines and has no checkbox. Off, a notch does nothing. The content moves on the notch, including when Show contents while scrolling is off. Cancel, the close box, and Esc restore the saved choice.
- **Beep:** `plat_beep()` — DOS: `write(1, "\a", 1)` or DJGPP `sound`/`delay` 80 ms @ 880 Hz then `nosound`; Linux: `XBell` if we have the Display (MGRX does not export it) otherwise `write(2, "\a", 1)`. Used for modal outside-click and disabled menu item.

File → Next image (N) and File → Previous image (P) step through the
images in the same folder, wrapping at either end.

### Fullscreen pictures

Image → Fullscreen (F4) displays the active picture centered on black,
scaled to fit the entire Finder screen with its aspect ratio preserved.
The menu bar overlays the image while the pointer is in the top 20 px
or a pulldown is open. Previous/Next and rotation use the same commands
as the picture window. Escape, F4, and Image → Exit fullscreen return
to the window. Choosing a windowed image size or switching to another
window or the desktop also ends fullscreen.

Fullscreen uses the same window model and image renderer. It leaves the
window frame and zoom available for session saving. Dialogs and progress
still compose above the picture. Pointer crossings and pulldown visibility
changes invalidate the menu strip, while changing the picture or its
rotation repaints the full view.

Image → Slideshow opens a submenu beneath Fullscreen. Choosing 5 sec,
10 sec, 30 sec, or 1 min enters fullscreen and schedules Next image
after that interval. Each successful replacement starts a new interval.
Playback follows the viewer's folder order and wraps. It waits for open
menus and dialogs to close, and keeps the screensaver idle. A failed
step stops playback. Stop slideshow leaves the current image fullscreen.
Leaving fullscreen ends playback.
The arrow pointer hides after five seconds without mouse movement and
reappears when the mouse moves. Other cursor shapes remain visible.

### Menu bar + pulldown

Which window owns the bar, and how a new window joins that list, is [APPS.md](APPS.md).

The menu bar spans the screen at (0,0) and is 20 px high, white, with a 1 px black bottom rule and black titles. The Apple-position glyph is left-most.

Press on a title: invert the title (black pill, white text) as in Menu.png “File”, open a white panel directly under that pill (left edges aligned) with 1px black border and a 2px black drop shadow (draw shadow rect offset first). Items: 16px row, 8px left pad, shortcut column right-aligned. Separator: 1px black horizontal rule with 1px white above/below inside `UI_MENU_SEP_H`. Disabled items: dotted/gray (pattern). Highlight: invert the item row while tracking (`GREV_MMOVE`). Release on an enabled item → fire `command`. Release outside → cancel.

Keyboard: **Ctrl+letter still fires while a pulldown is open** (classic Mac Command-key works during menus); the menu then closes. Alt (no Ctrl) focuses the menu bar: **Alt opens Apple menu index 0** with no row highlighted. Left and Right walk to the next menu and clear the highlight. Up and Down move the inverted row, skipping separators and disabled items. With nothing highlighted, Down selects the first item that can run and Up selects the last. Home and End jump to those ends and stop there. Return runs the highlighted item (close the menu, then the command), the same as releasing the mouse on that row. Return with nothing highlighted does nothing. Esc closes. A disabled item from the mouse → `plat_beep()`, no command.

### Dialogs

All modals use `UI_DIALOG_FRAME` (black/white/black) + `UI_SHADOW` drop shadow, centered on the screen. Clicks outside → `plat_beep()`, no dismiss (except Progress Cancel).

1. **Alert** (`Alert Dialog.png`): `UI_DIALOG_W` × `UI_DIALOG_H_ALERT`. Left `UI_DIALOG_ICON` at (`UI_DIALOG_ICON_X`, 24). Message at (`UI_DIALOG_TEXT_X`, `UI_DIALOG_TEXT_Y`), wrap at inner width − text_x − 16. One default **OK** (`UI_BTN_W` × `UI_BTN_H`) bottom-right, rounded + default ring. Enter/Return = OK. `UiDialog.btn_left` empty, `btn_right="OK"`. Information (`ui_alert`) draws `info.png`. A failure (`ui_error`) draws `error.png`. Confirm and Prompt keep `alert.png`.
2. **Confirm** (`Confirm Dialog.png`): same frame, `UI_DIALOG_H_CONFIRM`. Two buttons: **Cancel left**, default action **right** (Delete / Replace / Initialize-lookalike). The ring starts on the right button. Tab, Right, and Down move it to the next button; Left, Up, and Shift+Tab move to the previous; the row wraps. Return uses the button that has the ring. Esc = left/Cancel. Three-button and four-button confirms use the same keys, left to right. Per-file overwrite Confirm: Esc/Cancel **aborts the entire op** (not only that file) — avoids a click storm without “Yes to all”.
3. **Prompt** (Rename…): `UI_DIALOG_H_PROMPT`. Confirm chrome plus a scrolling name field under the message; use the destination volume’s LFN or 8.3 policy. The field starts focused and owns the keys, including the arrows. Tab focuses the field and does not walk the buttons. While the field is focused, Return accepts a valid destination name on the default (right) button. Clicking a button focuses that button; the arrows then move between the buttons, and Tab returns to the field. Esc = Cancel. Empty/invalid beeps and stays open. One selected file, folder, or writable disk only. A disk uses a separate 1–11 character FAT label field, permits internal spaces, rejects DOS label punctuation and leading/trailing spaces, and stores uppercase. Empty labels are not accepted.
4. **Progress** (no screenshot; System 6 copy dialog): `UI_PROGRESS_W` × `UI_PROGRESS_H`, title “Copy” / “Move” / “Delete”. Filename (truncated) under the title; line `n of m items`; determinate bar (`UI_PROGRESS_BAR_H`) fill `done/total` in black on white, 1px black frame; **Cancel** bottom-center. Pump: `GrEventRead` + `GrEventCheck` only — **`GrEventWait` has no timeout in MGRX 1.5.1**.

**Calculator** (`src/apps/calc/calc.c`) is a single modeless `UI_WK_DIALOG`, launched through its factory DF pin or Applications. Reopening raises it. It uses the ordinary Window menu registration, close box, field with blinking end caret, and buttons drawn with `ui_draw_button`; no grow or zoom box. It is not a folder or document and is not saved among remembered windows. The gallery and installer do not include it. Input is captured before menu dispatch only for calculator keys without Ctrl or Alt; other menu shortcuts still run. Mouse buttons use `UI_TRACK_BTN`, show the pressed face while the pointer remains over the original key, and execute on release inside. Regular keys are 24×24 px. Zero spans the columns under 1 and 2; Equals spans the bottom two rows beside 3 and the decimal point. Keyboard input flashes the matching button for 100 ms, using the main loop’s timed idle wait to release it. The four operations evaluate immediately from left to right, with a replaceable pending operator. The 12-character readout uses fixed decimal notation rounded to the available places (up to ten decimal places); the accumulator keeps double precision. Division by zero and results whose integer part cannot fit beep and show Error. A new digit or decimal entry clears Error. C or Esc clears the entire state; Backspace edits the current entry without undoing an operator. Equals and Return combine a pending operation when an entry is present. There is no repeated-equals operation. The Calculator bundle registers File → Close and Edit → Cut (disabled), Copy, Paste, Clear, and Select All through the SDK. The DF and Window menus stay. The active Calculator window handles its Edit commands through the SDK. Copy copies the readout; Paste replaces the entry with a signed decimal number up to 12 characters, trimming surrounding whitespace and rejecting invalid text without changing the calculation. Paste preserves a pending operation. Select All highlights the readout and lets the next digit, decimal point, or Backspace replace it. Clear resets the calculation. Ctrl+W, Ctrl+Q, Ctrl+C, Ctrl+V, and Ctrl+A keep their menu shortcuts; unrelated Finder shortcuts are unavailable in calculator mode. `make test-calc` checks arithmetic, limits, errors, keyboard routing, mouse tracking, window reuse, menu placement and switching, clipboard commands, selection replacement, and keypad geometry without graphics.

**Search** (`src/apps/search/search.c`, `src/fs/search.c`) is one modeless `UI_WK_DIALOG`, 600×420, titled “Search”, opened by `CMD_SEARCH` / `app_search()` from **Search** between Settings and DOS Command Shell. That row is on the Finder, editor, picture, and calculator DF menus. The shortcut is Alt+F7. The gallery DF menu stays About and Boot screen, and the installer does not gain the item. The window has a close box, a grow box, and a zoom box. It opens at 600×420, which fits on 640×480, and can shrink to 360×220. Choosing Search again raises it. The Window menu lists it. Remember open windows does not save it. The Finder menu bar stays while it is front, so File → Open and File → Get Info apply to the selected hit. Three fields sit above a details list. A 32×32 icon, `gfx/icons/search.png`, sits to the left of the labels, aligned with the top of the first field. Replacing that PNG and rebuilding changes it. Locate and Search sit at the right, 10 px under the text field, Locate then Search. The fields are: **Find filename** (a case-insensitive substring of the file or folder name; `*` and `?` match the whole name as wildcards, so `*.txt` matches every name ending in `.txt`; empty matches every name), **Location** (the folder to search, including the folders inside it), and **Search in text** (a case-insensitive substring of the file’s bytes or of that item's comment in the folder's `DESCRIPT.ION`, the text Get Info shows; empty does not open files or comment files). A folder matches by name when that field is empty, and by its comment when the field is filled in. A hit has to match every field that is filled in. When **Search in text** is filled in, each directory's `DESCRIPT.ION` is read once and a case-insensitive substring of the comment Get Info shows counts as a text match for that file or folder. Application data after the first section mark is ignored. A missing sidecar is skipped. A read error is logged and that directory's other matches continue. The Trash folder hides its sidecar from the listing, and search still reads it. When filename and text are both empty, Finder beeps and does not search. The default location is the front window when it is `UI_WK_FOLDER`, otherwise the topmost open files window, otherwise the drive root of `plat_install_dir` (`C:/` on Linux; on DOS the drive that holds `FINDER.EXE`, so `D:/FINDER` starts at `D:/`). The user can change Location to another logical path. A square button with the folder icon on that row, 8 px from the Location field and lined up on the right with the fields above and below, opens the folder picker, seeded with Location when that path is a folder or a zip folder. The walk stays inside that location. A `.ZIP` file matches by name like any other file, and by its own bytes when text is set. Its entries are searched only when Location is already that zip folder. A floppy or CD-ROM is read only when the location is on that disc, and that drive query is logged before the read. The walk blocks and shows the wait cursor. The progress headline is “Found in N of the M files.” N is the hits found so far and M is the files and folders examined so far. Cancel keeps the hits found before Cancel. A playing sound file pauses when the walk starts and resumes when it ends. A file that was already paused stays paused. A disc keeps playing. Each hit is shown in the results list as soon as it is found, in the current sort order, and the list scrolls to that row. Previous results are cleared when the search starts. When the walk finishes, the first row is selected and the list is scrolled to the top. The list stops at `FS_MAX_ENTRIES` (2048) and uses the same truncation alert as a folder listing. The log records the location, the hit count, the elapsed time, and any error, and leaves the search text, comments, and the file contents out. The results list meets the left, right, and bottom edges of the content. It starts 16 px below the buttons. Two 1 px lines with 1 px between them run across its top, the same rule as a file window’s header. Hits use the folder details columns (Name, Size, Kind, Date) plus Location. Kind keeps the same labels and 98 px width at every window size. Click a header to sort. A new column sorts ascending and the same column toggles direction. Folders stay above files. The active column is underlined. Location sorts by the parent path. The default is Name ascending. Name is the file name. Location is the parent’s full logical path, ellipsized with `fs_fit_path`. Each row stores the hit’s full logical path. Double-click and File → Open open that path the same way a folder window does, and the Search window stays open. File → Get Info opens the Info window for the selected hit. Nothing selected alerts. Audio tracks have a Track group. Files and folders can show a [Comment group](ui/info.md#comment-group). Locate, the button to the left of Search and File → Locate under Open, opens the folder that holds the selected hit and selects that name there. A folder hit opens its parent and selects the folder. Nothing selected leaves the button dithered and the menu row disabled. The Search window stays open behind the folder. `make test-fs` checks the name match, the comment match, the text match, a hit that needs both, the location limit, Cancel keeping earlier hits, and the default location without graphics.

**About** is a modeless `UI_WK_DIALOG` with a close box, a vertical scrollbar, and a height-only grow box. Startup `--about` (DOS `/about`) opens it after the boot screen. Opening it again raises the existing window. The Finder icon, version, build date, and year lead the fixed summary, with Screen, DOS, and CPU on the left and memory totals on the right. The compact License and Attribution button aligns right above the divider. The list beneath the divider fills the window width and height, with Finder and shared pinned first. App readings use the same accounting as the memory meter and bars show each row’s share of Finder memory. See [About](ui/about.md) for layout and accounting.

**Open / Save** (`UiFilePicker`): `UI_PICKER_W` × `UI_PICKER_H` (Save +40 px).

- **Directory control (accepted visual delta vs `Open Dialog.png` path popup):** a  button `UI_PICKER_DIRBTN_W` × `UI_PICKER_DIRBTN_H` showing the folder icon + current directory **name** (not the full path). A down arrow (`gfx/glyphs/down.png`) sits on the right. Click = `chdir ..` (walk to parent). Root of a volume: beep, stay. A later PR may restore the true popup menu of ancestors.
- Scrolling file list, row `UI_PICKER_LIST_H`. Folders use the folder icon, except the `APPS` directory beside Finder and `.APP` folders directly inside it. Editable text uses the document icon, pictures use the image icon, a `.ZIP` file uses the zip icon, and every other file uses the plain file icon. A click selects the row. A double-click on a folder opens it and leaves the dialog up. A double-click on a file opens it, or in Save fills the name. In choose-folder, the Select button confirms the folder on screen.
- Right column buttons, top to bottom: **Drive** (cycles volumes), **Desktop** (opens the Desktop folder), then a gap, **Open**, **Save**, or **Select**, and **Cancel**. Above Drive, a drive icon accompanies a single-line PC8x8 caption such as **C: (MS-DOS)**, using the cached volume label when available and just **C:** otherwise. Drive occupies the former Eject position. The ring follows keyboard focus. While the Save name is focused, the ring stays on Save.
- Save: label “Save this document as:” + `UiTextField` (`UI_FIELD_H`, scrolling within the existing box, per-volume length and LFN/8.3 policy).
- One control owns the keys. The order is the directory button, the file list, the filename field on Save, Drive, Desktop, the Open/Save/Select action, and Cancel, then it wraps. An empty list is skipped. Tab moves along the chain. On a button, Right and Down also move next, and Left, Up, and Shift+Tab move back. The list keeps Up, Down, Page, Home, and End. The filename field keeps Left, Right, Home, End, and Up and Down. Return runs the focused button. Return in the filename field still saves. Return on a folder in the list opens that folder and leaves the dialog up. In choose-folder, Return on Select confirms the folder on screen. A click only selects; a double-click opens. Return on a selected file in Open still opens it. Save opens on the filename field. Open and choose-folder open on the list when it has rows.

### Icon selection invert

Selected desktop and folder icons: **remap each opaque pixel to its EGA complement** and invert the label to a black lozenge with white text, as in Confirm Dialog.png “Saved HD”. No marching ants in v1. The marquee is the same dotted XOR rectangle as the window zoom, drawn on the screen. A screen blit lifts it and puts it back.

### Redraw strategy

`ui_frame` returns when the backbuffer is missing or `dirty` is clear. Otherwise `menus_apply_front` may add rectangles, the damage list is snapshotted, and the list is cleared before paint. Each rectangle is clipped, and only the desktop, windows, menu, dialogs, and overlays that intersect it are drawn. Then `GrMouseBlock` and `GrBitBlt` cover that rectangle. A full-screen invalidate is one paint and one blit. Callers use `ui_invalidate` for a precise region; `ui_mark_dirty` covers the screen. The clock slot is painted and blitted by `ui_clock_refresh` after the frame and does not set `dirty`. Text fields and the editor register the caret bounds while painting. A blink invalidates only that 1-pixel-wide rectangle; unrelated partial paints preserve the registration, and repainting the caret without drawing it clears the blink wakeup.

The main loop calls `ui_frame` when dirty or while tracking, then always `ui_clock_refresh`. Do not redraw on every `GREV_NULL`. Tracking with a clear dirty flag returns immediately from `ui_frame`.

Local modeless controls invalidate their own window, including Settings
section changes, scrolling, draft controls, field gestures, About button
feedback, and Info button feedback. Shared button release invalidates its
tracked window before dispatch, preserving the old bounds if the callback
closes it. Shared text-field gestures use the dialog bounds, an optional
`UiState.modal.invalidate` callback, or the focused window. The picker
registers that callback and invalidates its frame plus any ancestor popup;
closing a popup or the picker records the old extents before resetting it.
Help similarly preserves hanging popup damage when closing its list.
Settings Apply retains full invalidation for changed desktop/date/time
appearance or mode changes, but uses local damage for other settings.
Date/time preview changes still repaint shared timestamp consumers.
Startup, mode restoration, exposure, screensaver recovery, desktop-wide
refreshes, and the debug F12 shortcut retain full invalidation. Full-screen
wizard/gallery scenes and unowned-field fallbacks also retain it. The
75-percent damage heuristic can still promote genuinely large regions.

Window painting subtracts higher windows' opaque body and offset-shadow
rectangles from each lower window's damaged region. Fully covered content
is skipped; partially visible content is drawn through disjoint clips.
Subtraction uses bounded-depth recursion over the fixed window limit,
without a fragment-list capacity or heap allocation. The two transparent
corners of a shadow bounding box remain exposed. Hanging popup callbacks
are clipped independently, so a covered frame can still have a visible
list. Arbitrary popup callbacks are not assumed opaque and do not mask
lower windows. Desktop, menu, dialog, progress, and application overlay
painting retain their normal layer order. A window invalidation whose
rectangle and shadow lie inside higher windows' bodies and offset shadows
adds no damage, so a clock tick on a covered player does not resample the
picture in front. Moving, closing, or raising a window still invalidates
the area that becomes visible. A partial overlap keeps one rectangle for
the lower window. Debug borders describe copied regions, not hidden
content callback activity. Content/header/popup callbacks must honor the
current clip and may run more than once per frame. Picture drawing walks
only the rows and columns inside that clip, including Fit, Fill, and other
scaled views. Caret registration requires intersection with that visible clip.

Editor mutations invalidate affected text rows rather than the document
frame. With wrapping, unchanged row counts limit reflow damage to the
edited hard-line range; changed row counts repaint the visible tail and
vacated rows. Caret-driven scrolling repaints the viewport. Title dirty
markers and each scrollbar are invalidated independently when their state
changes. Layout and scroll limits are updated before damage is collected,
including Cut, Paste, and Clear; equal-length replacements still repaint.

Optional `--debug-redraw` (DOS `/debug-redraw`) diagnostics draw only on the screen: merged
repaint borders flash for 200 ms, with red for full updates and magenta
for partial ones. A bottom-left panel reports frame/rectangle counts,
painted screen percentage, paint/copy milliseconds, and full-update reason.
The overlay restores its border strips and panel from the backbuffer before
painting or clock copies, then draws again. Expiry participates in the idle
wake deadline and never invalidates application pixels. Cursor and XOR
outline ownership remain independent. F12 forces full invalidation while
diagnostics are enabled, including during dialogs. Mode changes discard
old diagnostic geometry; clock/cursor/outline updates are not measured.

The meter shortcuts require their matching startup switches for each run.
Optional `--perf` (DOS `/perf`) uses that same screen-only panel for task
timings and draws no borders. F11 toggles it, including during dialogs and
progress, and a held key is accepted once. The switch is not stored. Paint
and copy use the frame timers above whenever either flag is on, then the
panel is drawn, so the panel is outside its own paint time. Picture drawing
is reported as part of paint, with the clip walked against the scaled view.
Player ticks and input dispatch keep the latest sample. Loop is one
completed pass of the event loop with screen drawing and input waits
removed. Finder, the installer, the UI gallery, a dialog, the folder
picker, and Open With each record their own passes. Screen drawing is
paint, the screen copy, the clock copy, a menu blink's sleep, the zoom
animation's sleep, and the screen saver's direct draw. Input waits are
the spin in `ui_wait_event` and the screen saver's short sleep. A file
operation remains on the pass that started it, apart from those draws.
The loop peak is the slowest pass since the meter was turned on.
Turning the meter off drops an open pass. Folder and zip
listings, Copy, Move, Delete, Extract, Compress, and Search keep their last
sample and a peak until the meter is turned off. Turning it off drops an
open span and clears the numbers. Turning it on clears peaks so the next
samples start fresh. The panel is restored from the backbuffer and is not
invalidated. These timings are not written to the log.

Optional `--mem` (DOS `/mem`) adds memory readings to that same panel. F10 toggles
it, including during dialogs and progress, and a held key is accepted once.
The switch is not stored. The first line is the program allocation from
`plat_mem_info`, the same total as About's **Current usage**, plus the peak
since the meter was turned on. Both figures also show the exact kilobyte
count. Finder also shows each loaded app by its manifest name. An app's
reading includes its DOS DXE allocation and the host's records for its
instance, windows, and menus. **Finder and shared** is the remaining total,
including shared decoders, media allocations, and retained heap space.
The panel refreshes when a frame is painted, when the total or app
readings change, and after deferred app unload. When it shrinks, the
backbuffer restores the old panel area. Turning the meter off clears
the peak. The readings are drawn on screen.

On X11 `GREV_EXPOSE` with `kbstat==0` (count 0), mark the whole frame dirty. Ignore nonzero counts (MGRX documents this coalescing).

### Custom cursors

PNGs in `gfx/cursors/` are converted at compile time (`scripts/png2cursor.py`) to `GrBuildCursor` pixel maps (0 transparent, 1 white, 2 black). Runtime `src/ui/ui_cursor.c` builds four `GrCursor`s after `GrSetMode` and switches with erase → `GrMouseSetCursor` → display (MGRX no-ops `SetCursor` while the cursor is shown). Rebuild after a mode change; destroy before `GrSetMode` or the work contexts leak.

| File | Kind | Hot point |
| --- | --- | --- |
| `normal.png` | default arrow | 1, 1 |
| `wait.png` | Hourglass for a long read or write, a folder listing, or a picture load until its progress window opens | 8, 12 |
| `textcursor.png` | I-beam over document content | 4, 9 |
| `hand.png` | Pointing hand over clickable Help links | 5, 0 |
| `progress.png` | Copy, move, delete, extract, compress, and a picture load once its progress window is open. Arrow plus a small hourglass. Picture-load Cancel is enabled only while that load can stop | 1, 1 |

Watchdog: MGRX clipping primitives hide the cursor when drawing; each blit `GrMouseBlock`s the rectangle it copies so the software cursor is not left as droppings.

---

## File manager (Step 3)

### Volume model

```c
#define FS_MAX_VOLS 26
typedef struct {
    int present;
    char letter;             /* 'A'..'Z' */
    char label[12];          /* 8.3 or "C:" */
    unsigned long total_k;
    unsigned long free_k;
    char root[260];          /* "C:/" or "…/dosroot/C/" */
} Volume;
```

**DOS (`plat_dos.c`):**

- Floppy icons from the BIOS equipment word (INT 11h / `biosequip`): `A:` if a floppy drive exists, `B:` only if the count is two or more. This does not read the disk.
- CD-ROM letters from MSCDEX/SHSUCDX (`INT 2Fh AX=1500h` and `_is_cdrom_drive` / `AX=150Bh`).
- Other letters `'C'`..`'Z'` via DOS IOCTL `INT 21h AX=4409h`, which checks logical drive validity without reading media and includes SUBST and network drives. Do not use `getmntent`: it reads floppy boot sectors via INT 13h during enumeration.
- **Do not probe** floppy or CD media at startup or during a desktop scan: never call `_dos_getdiskfree` or `FA_LABEL` on `A:`/`B:` or CD-ROM letters until a listing of that drive succeeds. Until then the label is empty and the folder strip and drive Info leave the sizes blank. Opening the folder, or Get Info on the drive, lists it. A successful listing stores total space, free space, and any volume label on the `Volume`. Kilobytes are `clusters * bytes_per_cluster / 1024`, so a 512-byte floppy cluster is not reported as 0. A later open reads them again. A failed listing of the drive itself clears them. Hard disks still use `_dos_getdiskfree` at scan time.
- Rename: explicitly selecting a floppy or hard disk and choosing Rename (F2) writes its volume label. A floppy is listed first to refresh the current media label. DOS creates an absent label or renames the existing root label entry using an extended FCB. Temporarily use the target drive root for the FCB request, then restore that drive’s directory on success or failure without changing the default drive; FreeDOS otherwise resolves the rename destination relative to its current directory. Close an FCB opened by label creation. Failure preserves the old label. Linux atomically replaces `<letter>.VOL` in the sandbox. Success refreshes desktop captions, folder windows, and drive Info without changing the drive letter or paths.
- Compute total and free space in kilobytes from their cluster counts. Split the cluster size into whole and fractional kilobytes before multiplying to avoid forming a byte total in `unsigned long`.
- After a removable-drive listing succeeds, query size before the label so DOS refreshes media state first. Keep a readable label if the size query fails. If FindFirst cannot supply a CD-ROM label, use MSCDEX `INT 2Fh AX=1505h` to read the primary ISO 9660 or High Sierra volume descriptor; skip boot descriptors, stop at the terminator, and bound the scan to 32 descriptors. Keep the existing 11-character label limit. This fallback never runs during startup or desktop enumeration.
- Current drive: `_dos_getdrive` / `_dos_setdrive`.
- Listing: `opendir`/`readdir`/`closedir` (DJGPP POSIX) plus `stat`. Skip `.` and `..` in icon views (except the dialog “parent” is the popup). Optionally skip `volume label` entries (`FA_LABEL`).
- `_use_lfn(path)` gates LFN support for that volume. `findfirst`/`findnext` fill the full component in `ff_name`; LFN metadata is valid when `lfn_magic` is `"LFN32"`.

**Linux (`plat_linux.c`):**

- Logical paths stay at 260 bytes. Host-path buffers are 4096 bytes so the sandbox prefix does not shorten a valid logical path; host components are never truncated.

- Volumes = subdirectories of `dosroot/` named `A`…`Z` that exist. Ships `dosroot/C` and optionally `D`; `A`/`B`/`E`… appear if those directories exist. Volume name: `dosroot/C.VOL` (seeded `MS-DOS`).
- `total_k`/`free_k`: `statvfs` on that directory.
- **Sandbox:** `plat_init` stores `sandbox_root = realpath("dosroot")` (absolute, no trailing slash except `/`). `fs_realpath_in_sandbox(path, out)`:
  1. Join against `sandbox_root` if `path` is volume-relative (`C:/FOO`).
  2. `realpath` (or a C89 walk that rejects `..` after join).
  3. Require `strncmp(out, sandbox_root, len)==0` and the next char is `/` or `'\0'`.
  4. Fail with `FS_ERR_SANDBOX` otherwise — Alert “That item is not in the virtual DOS disk.”
- Never follow symlinks that escape (`lstat` before `stat`; `copy` of a symlink copies the **target bytes** if the target is still in sandbox; otherwise skip with Alert).

Desktop icons for volumes open a folder window on that volume’s root. A CD-ROM, and a folder that cannot be written, show `gfx/glyphs/folder_lock.png` in that window’s info strip, before the item count. The Trash folder, and every folder inside it, draws `gfx/glyphs/folder_trash.png` there. A read-only file or folder on the desktop draws `gfx/glyphs/icon_lock.png` at the lower right of its icon when the Desktop folder can be written. Drive icons do not draw that badge. A selected icon inverts it.

### Folder data and window state

`src/fs/fs.h` owns fixed-span `FolderEntry` records for caller-supplied
buffers and compact owned `FolderListing` storage. A `FolderRecord` holds
metadata and a borrowed name pointer into the listing's growing string arena;
names occupy their actual byte lengths, including terminators. Record and
name pointers expire on reload or clear. The path-keyed `FolderModel` cache
holds a listing, volume sizes, load errors, and reference count. Native and
ZIP listings grow during one read, up to 2,048 rows. Standalone listings used
by search do not consume one of the 16 cache slots. Listings have a canonical order:
directories first, then names ascending. No selection, pixel coordinates,
window title, or view/sort settings live in filesystem records.

`src/shell/folder_state.h` owns graphics-independent `FolderView` and
`FolderItem`. A window's `model` is a `FolderView *`. It holds a reference to
its filesystem model, its title, view mode, sort column/direction, primary
selection and anchor, and one array of item references with selection flags
and icon coordinates. This array is allocated for the current row count and
rebuilt on reload; empty views allocate no item array. A failed allocation
leaves an empty view without stale record pointers. Sorting swaps these item
references and preserves the
selected file and anchor; it never reorders the shared listing. Filenames and
metadata are not copied into each view. The picker and picture navigation use
filesystem records directly, independent of a folder window's sort choice.

A new folder window is 400 by 280. A new document window is 440 by 280.
The first of either opens at (44, 42), the inset measured from
`Files Window.png`, just under the menu bar. Each later folder or document
steps 24 px right and 20 px down so the title bar behind it stays visible.
They share those steps. A step that already holds one of them, or that
would place that window's frame off the screen, is skipped. When every
step is taken or off-screen, the next window uses the first position again.
Opening a folder or document that is already open raises that window and
does not take a step. `FINDER.WIN` restores a saved frame instead of a step.
`make test-folder-place` checks the steps without graphics.

A folder window acquires its state on open and releases both state and the
listing reference on close. Only one window opens for a given folder path.
Reload rebuilds the view references, keeps the view/sort settings, and clears
selection. Refresh explicitly snapshots and restores selected names and the
primary/anchor around that reload. On DOS, Refresh looks once for
`Z:\RESCAN.COM` and then `Z:\SYSTEM\RESCAN.COM`. When one exists, it runs
that program for the window's drive, or the desktop's drive, and sends its
output to NUL before the reload. A missing file still reloads. Copy, Move,
and Delete use `app_refresh_folders` and do not run it.
`UiWindow.location` supplies the logical path when seeding a picker; the
toolkit never casts a folder window's model.
When that path is a file, the picker opens the parent folder.
`make test-folder-state` checks selection, sort/anchor behavior, independent
views sharing a listing, layout, full-length names, reloads, and reference
lifetimes without graphics.

If `readdir` exceeds 2048, list the first 2048 and Alert “This folder has too many items (showing 2048).”

Icon view: place entries on `UI_ICON_GRID_W` × `UI_ICON_GRID_H` cells, left-to-right, top-to-bottom. The first icon is `UI_ICON_VIEW_PAD` below the content and centered in its cell (`UI_ICON_VIEW_X`), so a caption keeps that same gap on the left. Selection:

- Click: select one, deselect others, and set the anchor. A press on an icon that is already selected leaves the group, so it can be dragged. Releasing without moving leaves that group selected.
- Shift-click: select the range from the anchor through the clicked icon, in grid order (left to right, top to bottom). Icons outside the range are deselected. The anchor stays. With no anchor yet, the click selects that icon and sets the anchor. Ctrl+Shift-click adds the range and leaves icons outside it selected.
- Ctrl-click: toggle that icon and move the anchor to it. Other icons stay. Turning an icon off waits until release. If the pointer moves far enough to drag, the icon stays selected and Ctrl still copies.
- Drag on empty content: marquee (the same dotted XOR rectangle on the screen). A plain marquee replaces the selection with the icons in the rect. Shift or Ctrl keeps the current selection and the marquee adds. The anchor becomes the first icon in the rect when there was none.
- Double-click: Open (folder → new window or raise existing; document → editor; volume → root). Double-click: second click within the double-click threshold (default 500 ms) **and** movement `< 4 px`. Movement ≥ 4 px from press on an icon starts a **drag**, not a marquee.

### Icon drag-and-drop

Press on an icon (desktop or folder window):

1. If the icon is **unselected**, select it and deselect others, unless Shift or Ctrl is down. Shift selects the range from the anchor. Ctrl adds the icon. A selected icon stays selected on the press, so the drag uses that group. Ctrl turns it off only when the pointer is released without moving. Drag starts from the selection at drag time.
2. If the pointer moves **< 4 px** before release: treat as click (or part of double-click). Press on **empty** content + move ≥ 4 px: `UI_TRACK_MARQUEE`.
3. If the pointer moves **≥ 4 px** from an icon: `UI_TRACK_DRAG_ICON`. One selected icon draws the dotted XOR outline of its 32 px art, centered on the pointer, and the caption under it uses the same plate as the name. Several selected icons draw one outline each, shifted with the pointer so the outlines keep the icons' spacing. The caption under each of those icons is outlined the same way. Several list rows outline each 16 px icon and do not outline the names. Outline shapes outside the screen are skipped. The drop still applies to the whole selection. An icon with no art keeps a rectangle.
4. While moving, hit-test drop targets **front-to-back**:
   - Trash desktop icon → `UI_DROP_TRASH` (invert it).
   - Desktop volume icon → `UI_DROP_VOLUME` (invert).
   - Desktop folder icon → `UI_DROP_DESK_FOLDER`.
   - Active FTP connection icon → `UI_DROP_DESK_FOLDER` (its starting folder).
   - Folder icon **inside** a folder window → `UI_DROP_FOLDER_ICON` (that folder is dest).
   - Folder window **content** (not an icon, not chrome) → `UI_DROP_FOLDER_WIN` (that window’s path is dest).
   - Empty desktop (below menu bar, not on a window or icon) → `UI_DROP_DESKTOP` (`DESKTOP` folder).
   - Otherwise `UI_DROP_NONE` (no invert; release = cancel). Desktop **file** icons are not drop targets.
5. Drop on a target that is **inside the source selection** (folder onto itself) → Alert “Cannot copy a folder into itself.”
6. **Move vs copy** (Key Decision 21): no modifier → **move** if `src_volume == dest_volume`, else **copy**. Ctrl at drop → force copy. Dragging an entry out of a zip copies it and leaves the entry in the archive, including a drop into a different zip. A drag that stays inside that zip still moves on the same volume. File → Move To… and Edit → Cut then Paste still move an entry out. Drop on Trash → confirm, then move into the Trash folder on that item's hard disk. A zip entry is deleted after confirm. A floppy or CD-ROM is refused. If every source already lives in the destination folder, cancel. That includes the folder window that lists them, that folder's icon, and an empty desktop, whose destination is `DESKTOP`.

   Drop local files or folders into an FTP folder window, onto a folder
   icon inside it, or onto an active FTP connection icon to upload
   copies. A folder is uploaded with its contents, including empty
   subfolders. Edit → Copy then Paste into an FTP folder uses the same
   transfer. Confirm an existing file before replacing it. Finder
   uploads under a temporary name and renames the file when the
   transfer completes.
   Cancel removes the incomplete upload when the server allows it and
   keeps completed copies.
   One progress dialog shows the whole upload. The count includes every
   file in the selection and the files inside a selected folder.
7. File → **Copy To…** / **Move To…** are the non-drag commands (Open dialog in choose-folder mode). File → **Extract** (under Open; disabled unless a `.ZIP` file is selected) creates a folder named from that zip without `.ZIP` and writes every entry into it. On a writable disk the folder is beside the zip. Holding Shift, or a CD-ROM or other folder that cannot be written, asks for a folder first. While Shift is held the row reads **Extract to**. Only the parent changes. Cancel writes nothing. A chosen folder that is also read-only asks again. File → **Compress** (under Extract; enabled when a file or folder is selected) writes one zip named from the first selected item's full stem plus `.ZIP` (8.3 when LFN is unavailable). On a writable disk the zip is beside that item and is not encrypted. Holding Shift, or a CD-ROM or other folder that cannot be written, opens a normal window titled Compress to. While Shift is held the row reads **Compress to**. **...** uses the save dialog to name the zip; the name ends with `.ZIP`. Password is optional. An empty password writes an ordinary zip. A password encrypts a new or replaced archive with traditional PKWARE (up to 15 characters, including spaces and punctuation). **Compress** writes the file. Cancel, the close box, or Esc writes nothing and does not alert. A chosen folder that is also read-only asks again. Replacing an existing zip uses that password. Merge keeps the password already on that zip. Compress does not remember a new or replaced password, so opening that zip asks for it. The sources stay. If that zip already exists, Confirm asks Merge, Cancel, or Replace. Edit → **Cut / Copy / Paste** (Ctrl+X / Ctrl+C / Ctrl+V) remember the selected files and folders. Paste writes into the front folder, or into `DESKTOP` when the desktop is front.

Info strip format (Files Window.png):

```
6 items        720.00K in disk        65.00K available
```

Left / center / right, each anchored on its own (`items` at the left pad, `in disk` on the window center, `available` at the same pad from the right edge). Font is `GrFont_PC6x8`. Under the text, two 1 px rules with a 1 px white gap span the window; the lower rule is the vertical scrollbar’s top edge. Update on refresh. “items” counts visible entries after filtering, regardless of selection. A floppy or CD-ROM that has not been opened leaves the center and the right blank. After that drive’s listing succeeds, those phrases show the stored size. When that open folder or drive cannot be written, `gfx/glyphs/folder_lock.png` sits at the left pad, then a 4 px gap, then the item count. The Trash folder, and every folder inside it, draws `gfx/glyphs/folder_trash.png` in that place. The center phrase starts after that count. The strip does not invert the lock. While that window is locked, the icons inside it do not draw a second lock. In a window that can be written, a read-only file or folder draws `icon_lock.png` at the lower right of its icon in icon view. In list view a folder draws `folder_lock.png` and a file draws `icon_lock_16.png`, both at the lower right of the 16×16 icon. A selected icon inverts that badge.

One window per folder path. Opening an already-open folder raises it. Opening an already-open floppy or CD-ROM folder also reads that disc again. View mode is **per window**. A new location uses the default selected in Settings.

On close and confirmed quit, Finder compares the view with the choices
the window opened with. An unchanged view leaves the file untouched.
A change that differs from the configured default stores the view and
sort choices in `VIEWS.INI` beside `FINDER.INI`. Returning to the configured
default removes an existing entry. Each new Files window reads the
choices for its location. DOS locations use the normalized,
case-insensitive drive path, including the archive and member path for a
ZIP folder. Floppies and CDs share preferences by drive letter and path.
FTP locations use the connection profile ID and case-sensitive remote
path. Temporary ZIPs opened from FTP and their member folders use the
default at open and keep view changes only in the current window.
Preferences belong to the path and stay there if a folder moves or
is renamed. Saving these choices works with Remember open windows off.
Restored windows use the same location lookup at startup. Returning from
a launched program uses the launch snapshot to resume the current view.

General > Files Windows offers **Icon view** with Name ascending and four
list presets with the selected column ascending. OK and Apply save `folderview`
(0 for icons, 1–4 for lists by Name, Size, Kind, and Date) in `FINDER.INI`.
**Clear saved views...** confirms clearing all locations or just FTP,
floppy, and CD-ROM locations. A removable record carries its drive type
in `VIEWS.INI` so it can be cleared after the drive disappears. Clearing
uses cached drive information for older records and makes no media
probes. It applies immediately and leaves the current view of open
windows in place. Only later changes to those views can save again.

### List view

No screenshot exists. Homage to System 6/7 list view in 1-bit chrome, using the same metrics as the rest of finderui.

**Layout (content rect, below the info strip):**

- Header row `UI_LIST_HEADER_H`: white, 1 px black rule under it. Columns, left to right: **Name**, **Size**, **Kind**, **Date**, and **Comment** when that column is shown. 1 px black vertical rules between columns. Header text black, `PC8x8`. The active sort column's full label is **underlined**. A 5×3 black triangle sits 4 px inside the right edge of that column and points up for ascending or down for descending. Comment has no underline and no arrow.
- Rows `UI_LIST_ROW_H`. Name: 16×16 icon (`folder_16.png` when present, otherwise the 2×2 reduction) + 4 px gap + label. Size: scaled file size (for example, `123B`, `1.50KB`, or `2.00MB`); folders show `-`. Kind uses `Folder`, `Text`, `Application`, `Picture`, `Sound`, a video format name such as `QuickTime movie`, or `Document` for other files. Date: `mtime` as `MM/DD/YYYY`; unknown `—`. A read-only folder draws `folder_lock.png`, and a read-only file draws `icon_lock_16.png`, at the lower right of the 16×16 icon when this window can be written. A selected row inverts it.
- Selected row: invert the **full row** (black fill, white text and icon) — same invert language as selected desktop icons, not a separate focus ring.
- Vertical scrollbar as in icon view. The Name column takes the remaining width after Size, Kind, and Date, with an 80 px minimum. When Comment is shown, Name also gives up that column and is already at least 80 px. Names are clipped to the text area of the column. If a name overflows, the horizontal scrollbar moves every name by the same amount while the icons, headers, and other columns stay fixed. Shorter names can scroll out of view.
- **Comment** is the last column and is 200 px wide (`UI_LIST_COL_COMMENT`). It is shown only when Show comments is on, the folder contains `DESCRIPT.ION`, and the content width can hold an 80 px Name column plus Size, Kind, Date, and that 200 px column. A narrower window hides the column. Extra width goes to Name, so Comment never grows past 200 px. Each cell is the first line of that file's comment, clipped to the column, with no ellipsis. A comment with more than one line shows the first line. Clicking the header does not sort. The file is read when the folder opens or is refreshed, and when Show comments is turned on, not while the window is painting.
- Empty area below the last row: white (not desktop dither).

**Interaction:**

- Click a row: select that item, deselect others, and set the anchor. A press on a row that is already selected leaves the group so it can be dragged. Releasing without moving selects only that row.
- Shift-click a row: **range** from the anchor to that row in the current sort order. Rows outside the range are deselected. The anchor stays. Ctrl+Shift-click adds that range.
- Ctrl-click a row: toggle that row. Other rows stay. The anchor moves to it. Turning a row off waits until release, so a Ctrl-drag still copies the group.
- **Marquee in list view: skip in v1** (click, Shift-click, Ctrl-click, and the keyboard only).
- Double-click: Open (same policy as icon view).
- Click a column header or choose a sort row from View. A different column starts ascending and choosing the active column reverses it. Icon view and List view share the current column and direction. Clicking Comment does not change the sort.
- The factory sort is **Name ascending**. Names compare without regard to case, and a run of digits compares as a number (`plat_natcasecmp`), so `2` comes before `10`. An equal number with fewer leading zeros comes first. Folders always precede files in both layouts and directions. Name, size in bytes, kind, and modification date sort inside each group. A tie uses name order.
- Drag from a selected row onto a drop target still uses Key Decision 21 (list-view drag starts if move ≥ 4 px on a selected row).

**View menu** (folder or desktop frontmost; disabled when a document is frontmost):

| Item | v1 |
| --- | --- |
| Icon view | Shows the focused folder as icons. |
| List view | Shows the focused folder as a details list. |
| Separator | Between layout and sort. |
| by Name | Sorts by Name. |
| by Size | Sorts by Size. |
| by Kind | Sorts by Kind. |
| by Date | Sorts by Date. |
| Separator | Between sort and visibility. |
| Show hidden files | Checked when the desktop, Files windows, and Open and Save dialogs show entries with the DOS Hidden attribute. Hidden items have dotted icons. Enabled on the desktop or with a Files window in front. Changes apply immediately and save as `showhidden` in `FINDER.INI` (default 0). |
| Show comments | Checked when List view may show a Comment column. One setting for every Files window, saved as `showcomments` in `FINDER.INI` (default 0). Enabled on the desktop or with a Files window in front. The column is last, after Date, and is not a sort column. It is 200 px wide and appears only in a folder that contains `DESCRIPT.ION`, and only when the window is wide enough for that column beside Name, Size, Kind, and Date. A narrower window hides it. Extra width goes to Name. Each cell is the first line of that file's comment. |
| Separator | Between visibility and Refresh. |
| Refresh | F5, and also Ctrl+R. Reloads the front folder window (any path, including a zip or a drive). When the desktop is front, reloads the desktop. Disabled when Info, Settings, or the license window is front. On DOS, when `Z:\RESCAN.COM` or `Z:\SYSTEM\RESCAN.COM` exists, runs that program for this drive and sends its output to NUL before the reload. |

A focused folder checks both its layout and sort. The desktop uses icons,
with both layout commands disabled. Its selected sort applies to folders
and files for the current Finder session, with folders first. Drive and
connection icons and Trash keep their positions.
Refresh stays enabled on the desktop.

### Keyboard icon walking

**User decision 2026-08-28.** Classic Mac: arrows **move the selection** (the inverted icon or list row). There is **no** separate focus ring.

**Where keys go:**

- Document window frontmost → editor handles keys; icon walking is off.
- Modal dialog → dialog keys only. One control owns the keys. On a dialog with more than one button, Tab and the arrows move the ring and Return uses that button. On a prompt, the name field owns editing keys and Tab includes the field and available buttons. Open, Save, and choose-folder walk the directory button, the list, the Save name, Drive, Desktop, the Open/Save/Select action, and Cancel. Return runs the focused button. Return on a folder in the list opens that folder and leaves the dialog up. In choose-folder, Return on Select confirms the folder on screen. A click only selects; a double-click opens. Up, Down, and Page stay in the Save name; Tab leaves that field for the next control.
- Menu open → menu keys. Up, Down, Home, End, and Return stay in the pulldown and do not walk icons or move the caret.
- Else if a **folder window** is frontmost → walk that window’s contents (icon grid order L→R, T→B; or list sort order).
- Else (**desktop** focused, `active_win == -1`) → walk desktop icons in column order (volumes, then `DESKTOP` items, Trash last).

Clicking the desktop (not an icon) focuses the desktop (`active_win = -1`) without necessarily changing selection. Clicking a folder window focuses it (click-to-activate; first click does not also open).

**Keys (desktop or folder content):**

| Key | Action |
| --- | --- |
| Arrow | Move selection to the next icon in that direction (icon view: grid neighbor, skip empty cells, clamp at edges). List view: Up/Down one row; Left/Right treated as Up/Down. If multiple items were selected, the first arrow **collapses** to one item (the previous primary / last selected) then moves. |
| Shift+Arrow | **Extend** selection: icon view additive in that direction (union with items passed); list view range from anchor to new primary. |
| Enter or Ctrl+O | Open the **primary** selected item (last clicked or last arrowed). If several folders are selected, open each until the window cap; extra → Alert “Too many windows to open.” Multiple documents: open the primary only in v1. |
| Esc | **Clear selection.** Does not close the window. |
| Delete | Same as File → Delete if selection nonempty (Confirm). |
| Shift+Delete | Asks, then deletes the selection. A hard-disk file or folder is removed and is not moved to the Trash. |
| F2 | File → Rename… One selected file, folder, floppy, or hard disk. |
| F5 or Ctrl+R | Reload the front folder window. When the desktop is front, reload the desktop. Info, Settings, and the license window beep. |
| Ctrl+X | Cut the selected files and folders. The next Paste moves them, then the cut is spent. |
| Ctrl+C | Copy the selected files and folders. Paste can repeat. |
| Ctrl+V | Paste into this folder, or into the Desktop folder when the desktop is front. |
| Alt+Tab or Ctrl+Tab | Cycle through open windows in stable window-slot order, wrapping and skipping closed slots. Shift reverses. From desktop focus, forward starts at the first occupied slot and backward at the last. The desktop is not a cycle entry. Choose **Window > Desktop** or click the desktop background to focus it. Menus and popup lists close on switching. Modal dialogs, pickers, progress, and mouse tracking prevent switching. Plain Tab keeps its content action. Linux may reserve Alt+Tab for the host desktop; Ctrl+Tab remains available. |
| Type a name prefix | Select the first matching name in the current folder view order or the first matching desktop label in desktop order. Match case-insensitively and reveal the selected folder item. Keep the selection on a miss. Start a fresh prefix after one second of inactivity, a click, a focus change, or a non-typing key. |

Empty folder / empty desktop: arrows no-op (beep optional, prefer silent). If nothing is selected, the first arrow selects the first item in walk order (desktop: first volume or first `DESKTOP` item; folder: first in grid/sort).

### Operations

All ops go through `src/fs/ops.c`. They never call `system("copy …")`.

| Op | Implementation | Notes |
| --- | --- | --- |
| New Folder | `mkdir` via `plat_mkdir` | Prompt for a name valid on the destination volume, prefilled with `NEWFOLDR` and selected. Cancel or an empty name creates nothing. An existing name Alerts and does not pick a numbered substitute. Select the new icon. |
| Open | see Open policy | PR11: selected folder/volume only. SFGetFile is PR13. |
| Duplicate | same-dir copy | Algorithm below. |
| Rename | `rename` same directory; extended FCB for disk labels | File → Rename… (F2). One item. Files/folders use per-volume LFN/8.3 policy; floppy/hard disks use uppercase FAT labels (1–11 characters). CD-ROM is read-only. No overwrite. |
| Refresh | reload that window | View → Refresh (F5 or Ctrl+R). The front folder window, whichever path it shows, or the desktop when the desktop is front. Names that are still there stay selected. On DOS, a present `Z:\RESCAN.COM` or `Z:\SYSTEM\RESCAN.COM` is run for that drive with output sent to NUL before the reload. Copy, Move, and Delete do not run it. |
| Copy | recursive | **Drag** onto a folder window / volume / folder icon, File → Copy To…, **or** Edit → Copy then Paste. |
| Move | `rename` if same volume; else copy+delete | Drag inside one volume, File → Move To…, **or** Edit → Cut then Paste (one Paste). Dragging an entry out of a zip copies it. Move To… and Cut then Paste still move it out. A drag inside the same zip still moves. On DOS, a folder moved into another folder is copied from a closed directory listing, then the source is removed. |
| Extract | new folder named from the zip | File → Extract, under Open. Disabled unless a `.ZIP` file is selected. Folder name is the zip name without `.ZIP`. Every entry goes in that folder. The zip file stays. A writable disk writes beside the zip. Holding Shift asks for a folder the same way as a CD-ROM or other read-only folder, and the row reads Extract to. Cancel writes nothing. A read-only choice asks again. |
| Compress | one zip named from the first item | File → Compress, under Extract. Enabled when a file or folder is selected. The name is that item's full stem plus `.ZIP` (8.3 when LFN is unavailable). A file is stored under its name. A folder is stored under its name with its contents. The sources stay. An existing zip asks Merge, Cancel, or Replace. A writable disk writes beside the first item and does not encrypt it. Holding Shift, or a read-only folder, opens a normal window titled Compress to. The ... button names the zip in the save dialog. An optional password encrypts a new or replaced archive with traditional PKWARE. Merge keeps the archive's password. Compress does not remember a new or replaced password, so opening that zip asks for it. The row reads Compress to. Cancel, the close box, or Esc writes nothing. A read-only choice asks again. |
| Delete | recursive unlink/rmdir | Confirm first. File → Delete asks, then moves a hard-disk file or folder into that disk's Trash. A zip entry, a floppy, and a CD-ROM are deleted after confirm. Shift+Delete asks, then deletes the selection. A hard-disk file or folder is removed and is not moved to the Trash. Drag to Trash asks, then moves a hard-disk item into the Trash folder on that same disk. A zip entry is deleted after confirm. On DOS, a folder moved into another folder is copied from a closed directory listing, then the source is removed. A folder window on a removed folder, or on a folder inside it, closes through the close path so the model is released. Other folder windows stay open. Cancel closes only folders already removed. |

**Conflict policy:** before overwriting an existing dest name, Confirm: `An item named "FOO.TXT" already exists. Replace it?` Buttons: Cancel (abort entire op), OK (replace this one). v1 has **no** “Yes to all”. Replacing a folder merges names and confirms per file.

**Recursive copy algorithm:**

1. Pre-scan the source list **including directories**: count files, count dirs, sum file bytes, detect cycles (`dest` is inside `src` → Alert “Cannot copy a folder into itself.”). Empty directories are entries with `n_total` credit of 1 and 0 bytes.
2. Open Progress modal: bar 0%, filename `""`, Cancel enabled. `total` = byte sum if > 0, else `n_total` (so a tree of empty dirs still moves the bar).
3. Walk dirs first (create dest dir even if empty), then files. File copy: 32 KiB `read`/`write` (`ops.c` POSIX I/O). After each chunk: update `done` in the model and pump **`GrEventRead` until `GREV_NULL` plus `GrEventCheck`** — not `GrEventWait` (no timeout in MGRX 1.5.1). Handle Progress Cancel. Ignore `GREV_WMEND` during the op except as Cancel. The window redraws when it opens, when the line count, the bar kind, or Cancel changes, when it closes, and at most every 500 ms between those. A skipped paint keeps the latest counts for the next redraw.
4. **Cancel:** stop; **leave completed dest items**; `unlink` the **partial current file**; do **not** delete destination items already fully copied; for **move**, do **not** delete source items not yet moved (already-moved sources are already gone). Alert “Copy was cancelled.” (or Move/Delete/Extract/Compress).
5. On disk full (`ENOSPC`): abort, Alert; same partial-file cleanup.
6. Close Progress.

Move and delete use the same wrapper (delete’s bar is file+dir **count** based). Overwrite Confirm Cancel aborts the **whole** op.

For FTP and FTPS, File → **Copy To…**, a drag to a local destination,
and Edit → **Paste** to a local destination download the selection as one
batch. Finder reads the selected directory
trees before writing. When Finder discovers a direct subfolder of a
selected folder, it asks once whether to download the whole selection
before listing that subfolder. Destination name changes require
confirmation before writes. Finder gives a downloaded folder a new name
if its original name is already taken locally. One progress dialog shows
the running file count and byte total. Cancel removes the partial file
and keeps completed files and directories already created.

In an FTP or FTPS Files window, Cut and Copy record the connection ID,
parent path, and case-sensitive item names. Paste works between open
connections and writable local folders, including the desktop. Transfers
include empty and nested folders. Within the same remote folder, Copy
then Paste creates numbered names, and Cut then Paste spends the cut.
Within one connection, a move uses a server rename. Other moves remove
a source only after the copy finishes. Completed moves are removed from
the file clipboard. Paste into a remote destination asks before replacing
files, refuses folder collisions and replacement during a move between
connections, and stages remote-to-remote copies one file at a time in the
local temporary directory. One progress dialog shows the running file
count and byte total for the whole upload.

File → **New Folder** (Ctrl+N) creates one folder in the front remote directory.

```mermaid
sequenceDiagram
    participant U as User
    participant UI as finderui
    participant OP as fs/ops
    participant PL as platform
    U->>UI: drag selection onto folder window
    UI->>UI: Confirm if overwrite needed
    UI->>OP: fs_copy(srcs, dest_dir, &cancel)
    OP->>OP: prescan count/bytes
    OP->>UI: progress_begin(total)
    loop each file, 32 KiB chunks
        OP->>PL: read/write
        OP->>UI: progress_update(name, done, total)
        UI->>UI: GrEventRead (Cancel?)
        UI-->>OP: cancel flag
    end
    alt cancelled
        OP->>PL: unlink partial
        OP->>UI: Alert cancelled
    else error
        OP->>UI: Alert mapped errno
    else ok
        OP->>UI: progress_end, refresh both windows
    end
```

### New Folder and Duplicate naming

**New Folder.** File → New Folder (Ctrl+N) asks with the same scrolling name field as Rename before `mkdir`. The field starts as `NEWFOLDR`, selected. Validate with `fs_valid_name` for the destination volume. Cancel or an empty name creates nothing; an existing name alerts instead of inventing a name. Display the complete directory entry name and select the new icon. The internal `fs_mkdir_newfolder` helper retains `NEWFOLDR`, `NEWFOLD1`…`NEWFOL99`.

In an FTP or FTPS Files window the same command is enabled with no selection. The field still starts as `NEWFOLDR`, selected. A remote name cannot contain a slash, a backslash, or a control character, cannot be `.` or `..`, and must be shorter than 256 bytes. Case matters. Cancel or an empty name creates nothing. A name already in that listing alerts and does not pick a numbered substitute. Finder sends `MKD`, reloads that folder, and selects the new folder. A closed connection reports that it is closed and does not ask for a name. A name the server refuses leaves the folder unchanged.

**Duplicate**, in the same parent, copies directly under the first free numbered name, comparing names without case:

1. With LFN enabled, retain the full stem and extension: `Read me.txt` → `Read me (1).txt`. Shorten the stem only when necessary to fit the component and joined-path limits; preserve the extension.
2. Without LFN, use an at-most-eight-character stem and replace the extension: `README.TXT` → `README.001`.
3. Try copy numbers 1 through 999 (` (1)` through ` (999)` with LFN; `.001` through `.999` otherwise), skipping existing names and names reserved by the same paste operation. Alert on exhaustion or an invalid destination.
4. Copy recursively for a directory. A failure is reported rather than silently dropping a child whose path does not fit.

Save As uses the same destination-specific name validation and scrolling field. The default remains `UNTITLED.TXT`.

### ZIP extraction names

Before File → Extract writes anything, enumerate the complete archive and plan destination names for the extraction folder, implied folders, and files. Validate against the destination's LFN/8.3 policy, component limit, and joined-path limit. Keep valid names unchanged. If any component cannot be stored, ask: “Some filenames are too long or cannot be used on this disk. They will be renamed during extraction. Do you want to continue?” Buttons: Cancel / Extract. Cancel leaves the destination unchanged. Close the discovery panel before asking; do not show this question for names that already fit.

Extract uses the planned names and reads each entry by its full original archive name, even when the archive entry would exceed the UI's logical-path limit. Convert illegal component characters to underscores and retain extensions where space permits. Renamed LFN components stay compact (at most 63 bytes); collisions use ` (1)`, ` (2)`, etc. An 8.3 destination uses a shortened stem and extension, with `~1`, `~2`, etc. for collisions. Reserve unchanged names before assigning replacements, avoid existing items when choosing replacements, and keep every descendant under its mapped parent. The normal overwrite confirmation still applies to unchanged names. Plan all conversions before creating folders or files. If the directory depth cannot fit even minimum names, report an error without writing.

Dragging selected ZIP entries to a real folder or the desktop uses the same preflight and Extract/Cancel confirmation for the whole selection. Plan only selected files and their descendants, copy them directly into the drop target, and retain the archive and its entries. Cancel writes none of the selection, including valid files that precede an unrepresentable name. Reserve names across all selected trees in the destination namespace, including when selected folders merge there; never replace a source archive. Valid names retain the ordinary copy/overwrite behavior without a conversion warning. Intra-archive drops keep their existing behavior.

Generated DOS extraction paths use at most 252 characters, leaving room for DJGPP quoting in DOSBox-X's 255-byte path parser despite its advertised 260-byte LFN limit. Compact converted components also avoid DOSBox-X's host-directory cache buffer limits. The internal path buffers remain 260 bytes. `FsHooks.rename_names` supplies the confirmation; without that hook, conversion is refused. Log preflight duration, confirmation result, mappings, and the existing per-entry extraction results. Headless tests cover approval/cancellation, unsupported characters, component/path limits, collisions, full source entry names, and LFN on/off in native DOSBox-X.

### Open policy

| Item | Action |
| --- | --- |
| Folder | Folder window |
| Volume / disk icon | Folder window on root |
| `README.TXT` / text document | Editor |
| Name looks binary (NUL in first 512 bytes) | **Do not open.** Alert “This file does not look like text.” |
| `.EXE`/`.COM`/`.BAT` | Confirm Cancel / Run; BAT also offers Edit in the text editor. DOS runs the program and restores Finder after a fresh keypress. Linux supports Edit only. |
| Trash | Opens the Trash folder on the hard disk where Finder is installed when that folder exists, including when it is empty. When the folder has not been created, Finder reports that the Trash is empty. |
| `.ZIP` file, any case | Folder window. A real directory whose name ends in `.ZIP` stays a folder. The file uses `zip.png`. |
| Folder inside a zip | Next level of that archive |
| Text file inside a zip | Editor. Save writes that entry back. |
| Picture inside a zip | Picture window. That entry is copied to a temp file whose name keeps the picture's 8.3 extension (`.JPEG` is `.JPG` and `.TIFF` is `.TIF`). The file goes in an existing temp directory (`TEMP` or `TMP`, then `\TEMP` on a hard disk, C: first). If none exists, `TEMP` is created in the install directory when that drive is a hard disk. Otherwise the file is placed in the root of C:. Close deletes the temp. The archive is not changed. Fewer than 256 colors does not extract. Opening that entry again raises the window. |
| `.WAV` / `.MP3` / `.MOD` / `.S3M` / `.XM` / `.MID` / `.MIDI` | Sound window. Not the editor. Any case. A directory with that name stays a folder. One modeless window: a later sound replaces it and plays from the start. The title is the file name. When that window is front, the menu bar is the DF menu, File, Controls, Window, and Help. File is Open (Ctrl+O), Close (Ctrl+W), and Sound information (Ctrl+I). Open asks for another sound. A name that is not a sound alerts “This file is not a sound.” and leaves the current file. Sound information opens Info for this file. Controls is Play or Pause (Space), Stop (Ctrl+S), a separator, and Continue playing out of focus. That last row has a check mark while a file keeps playing after its window is not front, and choosing it saves immediately. The Play row reads Pause while the file is playing and Play while it is paused or stopped. That row and the Play/Pause button do the same thing. Stop returns to the start. The player shows optional metadata above the position slider. A tracker module shows its stored title in `GrFont_PC8x8`. An MP3 shows its ID3 title in `GrFont_PC8x8`, then `by <artist>` and `from <album>` in `GrFont_PC6x8`. Each missing field takes no space. The frame grows or shrinks with the visible rows when a sound replaces another. Below the slider are a Play/Pause button and a Stop button, the status (Sound, Playing, Paused, or Stopped) in `GrFont_PC6x8` and the elapsed time over the length in `GrFont_PC8x8`. The marks are `gfx/glyphs/play.png`, `pause.png`, and `stop.png`. While the sound is playing the button shows `pause.png`. While it is paused or stopped it shows `play.png`. Stop shows `stop.png`. A pressed button inverts the mark. Edit a PNG and rebuild. Play/Pause pauses and resumes. Stop returns to the start. The slider seeks. `.MOD`, `.S3M`, and `.XM` render 16-bit stereo PCM at 22050 Hz with interpolation off, follow the PCM mixer level, do not open OPL3, and play once to their length, then show Stopped. There is no loop button. A module larger than 8 MB alerts “There is not enough memory.” and does not open. Close stops playback. A 16-color screen can still play. A file that cannot be played alerts “This file is not a sound.” and a second line that says why. An alert keeps the sound playing. Copy, Move, and Delete pause a file and resume when the operation ends. Search pauses a playing file for the walk and resumes when the walk ends; a file that was already paused stays paused, and a disc keeps playing. The disc pauses only while a Copy reads that disc. A paused disc stays paused. Move and Delete leave the disc playing. Settings → Screen → Performance, **Continue playing out of focus**, is off by default (`soundbg`). Off pauses a file while the sound window is not front and resumes when it is front again. On keeps a file playing. A disc keeps playing either way. An alert does not move the front window. An audio-only CD lists its tracks in that volume's root. A hybrid lists its files and does not list tracks. DF → CD-Player, under Calculator, opens its own window and does not stop a file. Opening a file does not stop the disc. When that window is front, the menu bar is the DF menu, File, Controls, Tracks, Window, and Help. File Open lists the CD-ROM drives. Tracks lists the playable tracks. Track information opens Info. While the disc is playing or paused, Track information and a new folder window use the table of contents already read and do not search the disc. The closed window is 320 px wide. While a disc is loaded, a CD-ROM list a quarter of that row wide and a wider track list sit on one row. An empty list is dotted, and a click does nothing. Play/Pause and Stop are dotted in that same case, and a click does nothing. Prev and Next are icon buttons (`gfx/glyphs/prev.png` and `next.png`) beside Play/Pause and Stop. The sound window omits those four controls. The drive plays the disc. Choosing a drive loads track 1, stopped. Choosing a track, Prev, and Next play from the start and do not wrap. Prev is disabled when there is no previous track, and Next when there is no next track. The mark is dotted like a disabled menu item, and a click does nothing. When a playing track finishes, the next track starts from the beginning when the disc has one. The last track returns to its start and shows Stopped. It does not beep and it does not wrap. A track is not a file. Copy, Move, Delete, Rename, Duplicate, Compress, Get Info, and a drag that would write it beep and write nothing. |
| Sound inside a zip | Sound window. The entry is copied to a temp the same way as a picture. `.WAV`, `.MP3`, `.MOD`, `.S3M`, `.XM`, and `.MID` keep their extension. `.MIDI` is written as `.MID`. Close deletes the temp and does not write the entry back. |
| `.ZIP` stored inside another archive | File. It is not opened as a folder. |

**Pictures opened directly from FTP or FTPS.** File → Next image (N) and
File → Previous image (P) read the source folder on the active connection
and download the adjacent picture by name. Navigation wraps and replaces
the image in the same window at the current zoom. The source folder window
may be closed. Finder removes the temporary downloads when their last
window stops using them.

**Running DOS programs.** `src/shell/run.c` handles executable Open from
folders, the desktop, search, the picker, and startup paths. Confirm offers
Cancel / Run, with Edit / Cancel / Run for BAT (the existing three-button
dialog returns 1 / 3 / 2). Edit bypasses executable dispatch and opens text;
remembered BAT documents reopen as text too. Run refuses archive entries
until extracted. Linux supports Edit but does not execute DOS programs.

The DOS build ships a small DJGPP supervisor (`src/launch/launch.c`) as
`FINDER.EXE` and the separate UI executable as sibling `FINDUI.EXE`.
Always start `FINDER.EXE`; direct DOS UI startup prints that instruction and
exits. The supervisor launches the sibling UI as a child, with no embedding
or extraction. A unique 8.3 directory holds temporary return state, trying
TEMP, TMP, install directory, C:/TEMP, then C:/. Before Run, document Save / Don't Save /
Cancel prompts run and a temporary window snapshot commits independently of
the remember-windows preference. Only after the snapshot and request are
written does the UI exit with the launch status. Its DPMI allocations and
heap are released; picture and audio archive spills are cleaned. Only the
small supervisor and its DPMI context remain resident while the target runs.
The installer and release include both executable files.

The supervisor runs the exact path with no arguments, in its parent folder,
using DJGPP spawn (BAT uses COMSPEC). Text-mode loading, starting, and
restoring messages are flushed before graphics starts. After success or
failure it shows only "Press any key to return to DOS-finder...", keeping
completion status and errors in the opt-in log. It discards typeahead,
waits for a fresh key, restores the original working
directory, and starts the UI again. The previous screen size and depth,
folder/document/picture frames, stacking, focus, views, sorts, picture scale,
scroll positions, and text caret are restored. The startup path and first-use
guide do not run again. Missing or changed files may be skipped. Utility
windows, playback, selections, unsaved changes, and picture rotation do not
survive. Unnamed documents must be saved to restore them. The normal
FINDER.WIN and remember choice are not changed by Run. Scratch files are
removed on normal quit; failed restart leaves the snapshot and reports its
location. Opt-in logging appends across reloads and records temporary storage,
preparation, child launch, failure, exit status, and timings. `test-run` and
`test-session` check policy and snapshots; `test-run-dos` checks the separate
supervisor with graphics-free worker/EXE/COM/BAT fixtures and key stubs.

DF → **Sound mixer**, below CD-Player on the Finder, editor, picture, and calculator
bars, opens or raises one centered modeless dialog. It is 240 px wide, with a
close box and no grow or zoom. Four vertical sliders set Master, PCM, MIDI, and CD from left to right in
32 steps (0..31). Their channel labels sit underneath; vertical lines
separate each adjacent pair of channels. Full is at the top and quiet at the bottom. Linux zero writes silence; SB16 zero is its minimum gain (−62 dB).
Level 31 keeps full playback volume.
Levels apply immediately. Closing Sound mixer saves `volmaster`, `volpcm`,
`volmidi`, and `volcd` in `FINDER.INI`. Quitting DOS Finder writes those keys
when a level or mute change has not been saved yet. A thumb release or a keyboard step
updates the live level and leaves the file unchanged until that close or quit.
Missing keys default to 31 and values clamp to 0..31. Left/Right move the ring,
Up/Down raise/lower a level, and Home/End choose its ends. Escape and the close
box write the file and leave the levels in place. Remember-open-windows skips Sound mixer. A playing file keeps
going while Sound mixer is front even with `soundbg=0`; a user pause stays paused.
Each channel has a Mute checkbox below its label. Muting retains the selected
level, including slider changes while muted. Toggles apply at once and are
saved when the window closes, or when DOS Finder quits if that change is still unsaved.
`mutemaster`, `mutepcm`, `mutemidi`, and `mutecd` default to 0 and normalize to
0/1. Tab/Shift+Tab walk sliders and checkboxes. Space toggles the current
channel; Return toggles a focused checkbox. A click toggles on release inside
the checkbox or label. Releasing outside cancels. The Sound and CD windows
keep their existing controls.

DOS writes the SB16 mixer at the `BLASTER` A base, independently of IRQ/DMA:
Master 0x30/0x31, PCM 0x32/0x33, MIDI 0x34/0x35, CD 0x36/0x37. Both channels
receive `level << 3`. Muting Master, PCM, or MIDI writes zero instead, without
changing the stored level. CD mute clears bits 2 and 1 of output switch
register 0x3C; unmute sets both bits. Read-modify-write preserves all other
switch bits. CD retains its selected gain while muted. This follows the
[Creative SB16 mixer documentation](https://read.seas.harvard.edu/~kohler/class/04f-aos/ref/hardware/SoundBlaster.pdf#page=68).
Register 0x00 is never written. Missing A skips the write.
CD controls the card's cable input; MSCDEX channel volume is unchanged. Linux
scales unsigned 8-bit or signed 16-bit PCM before output by Master and its
PCM or MIDI level. WAV, MP3, and tracker modules use the PCM level. MIDI uses the MIDI level. A muted Master or source scales that path to exact silence.
CD level and mute are stored but have no Linux output. Sound mixer opens no ALSA
mixer or device. Saved levels apply at startup before playback. Startup logs
all four levels and mute states once; each released thumb, keyboard adjustment,
or mute toggle logs its path, level, mute state, and any failed
port write. Closing Sound mixer writes `FINDER.INI`. Quitting writes it when
mixer changes are still unsaved. A failed settings save
alerts once until saving succeeds or Sound mixer is reopened, and the window
still closes. Quit still proceeds after that alert. The gallery and installer do not link Sound mixer or get its menu row.


A `.ZIP` file opens as one directory level. The window title is the archive name, then the path inside it (`FOO.ZIP`, or `FOO.ZIP/SUB`). An entry `dir/file.txt` shows a `dir` folder even when the archive has no separate directory entry. An empty archive is an empty folder. A picture inside a zip opens in the picture window from a temp file (`~Z#####` plus the picture's 8.3 extension). That file is placed in an existing temp directory (the `TEMP` or `TMP` setting, then `\TEMP` on a hard disk, C: first). If none exists, `TEMP` is created in the install directory when that drive is a hard disk. Otherwise the file is placed in the root of C:. Closing that window deletes the temp and does not write the entry back. A screen with fewer than 256 colors alerts and does not extract. A file that is not a zip archive does not open a window. Copy, move, delete, rename, and New Folder change the archive. Each entry's DOS modification time is shown in the Date column and as Date in Get Info. A zip entry has no creation time, so Get Info does not add a Created row. File attributes are omitted. A picture inside a zip shows Image directly below General in a 400×260 window. Items showing General alone use the compact frame, 400×182. A folder that appears only because a file is inside it has no date, so Date is a dash. Dragging an entry out copies it and leaves it in the archive. A drag inside the same archive still moves. File → Move To… and Edit → Cut then Paste move an entry out. File → Extract creates a folder named from the file without `.ZIP` (`GAME.ZIP` becomes `GAME`) and writes every entry into that folder. On a writable disk that folder is next to the zip. On a CD-ROM, or when that folder cannot be written, Extract asks for a folder with the choose-folder picker before it writes. Only the parent changes. Cancel writes nothing. A chosen folder that is also read-only asks again and does not start the write. The zip file stays. An existing folder of that name is reused. An existing file of that name is refused and nothing is written. File → Compress, under Extract, writes one zip named from the first selected file or folder. The name is that item's full stem plus `.ZIP` (8.3 when LFN is unavailable) (`NOTE.TXT` and a folder `NOTE` both become `NOTE.ZIP`). On a writable disk that zip is beside the first item. On a CD-ROM, when that folder cannot be written, or when Shift is held, Compress opens a normal window titled Compress to. The ... button uses the save dialog to name the zip, and the name ends with `.ZIP`. The archive is built in the folder where that file will stay, under a temporary name, and renamed to the final name. Password is optional. An empty password writes an ordinary zip. A password encrypts a new or replaced archive with traditional PKWARE, up to 15 characters, including spaces and punctuation. Cancel, the close box, or Esc writes nothing and does not start the write. A chosen folder that is also read-only asks again and does not start the write. A file is stored under its name. A folder is stored under its name with its contents. The sources stay. If that zip file already exists, Confirm asks Merge, Cancel, or Replace. Merge adds the selection and replaces entries of the same name. Replace writes a new zip that holds only the selection. A directory of that name is left alone. A name the destination cannot store writes nothing. A zip written beside the selection is not encrypted. Compress to encrypts a new or replaced archive when a password is given and does not keep that password, so opening the zip asks for it. Merge into an encrypted zip uses the session password and keeps that encryption. A traditional PKWARE password is asked once with the existing name prompt (`Password:`) and kept for the session. WinZip AES, and an archive or entry that does not fit a signed 32-bit seek, are refused and the file is left unchanged. Stored, deflate, PKZIP shrink (method 1), and PKZIP implode (method 6, used by many DOS-era archives) are read. Any other compression method is refused and the archive is left unchanged.

### Error mapping (`src/fs/error.c`)

| errno (DJGPP/POSIX) | Alert text |
| --- | --- |
| `ENOENT` | “The item could not be found.” |
| `EACCES` / `EPERM` / `EROFS` | “That item is locked or not writable.” |
| `ENOSPC` | “The disk is full.” |
| `EEXIST` | “An item with that name already exists.” |
| `ENAMETOOLONG` | “That name is too long.” |
| `ENOTDIR` | “That item is not a folder.” |
| `EISDIR` | “That item is a folder.” |
| `EXDEV` | internal — convert move to copy+delete, do not show |
| `ENOMEM` | “There is not enough memory.” |
| `EINVAL` / `ENODEV` | “That disk is not available.” |
| `FS_ERR_SANDBOX` | “That item is not in the virtual DOS disk.” |
| `FS_ERR_NOTZIP` | “This file is not a zip archive.” |
| `FS_ERR_ZIPAES` | “This zip archive uses encryption DOS Finder cannot open.” |
| `FS_ERR_ZIPPASS` | “The password is not correct.” |
| `FS_ERR_ZIPSEEK` | “This zip archive is too large to open.” |
| `FS_ERR_ZIPMETHOD` | “This file uses compression DOS Finder cannot open.” |
| other | “Could not complete the operation.” + numeric `errno` in the log |

Always one OK button (Alert). Do not dump raw `strerror` as the only copy; it can be used as a second line.

---

## Editor (Step 4)

In-process. One `EditorDoc` per document window. Default window **440×280** outer. Content width is `440 − 2×UI_FRAME − UI_SCROLL_W = 422` px = **52** columns of light `PC8x14`. A text file hard-wrapped to ≤52 columns leaves the h-scrollbar idle (white track, no thumb).

`src/apps/editor/buffer.h` defines the independent `EditorBuffer`: owned text and
visual-row index arrays, byte length/capacity and limits, caret/selection,
dirty/read-only flags, and wrapping specified in character columns. Its
`editor_buffer_*` operations mutate text, rebuild row indexes, move by word,
and map character rows/columns to byte offsets. The buffer has no dependency
on MGRX, UI windows, platform code, filenames, or pixel dimensions.

`EditorDoc` embeds that state while retaining document identity and view state:

```c
typedef struct {
    char path[260];
    char title[UI_TITLE_N];
    EditorBuffer text;
    int scroll_x, scroll_y;  /* pixels */
    int untitled;
    char find_query[UI_FIELD_N];
    char replace_text[UI_FIELD_N];
    UiTextField find_field, replace_field;
    int find_case, find_word, find_focus, find_replace;
    int find_press, find_inside, find_drag;
} EditorDoc;
```

`src/apps/editor/view.c` converts mouse pixels to buffer character coordinates,
computes content dimensions and wrap columns from the window size, clamps
scroll offsets, and scrolls to reveal the caret. The text rectangle is the
window scroll rectangle, so an open find bar leaves the text under that
bar. `view.h` owns the shared 8-by-14 character metrics. Drawing, input
commands, document lifetime,
and clipboard integration remain in `editor.c`. The find bar is
`src/apps/editor/find.c`. File I/O stays in `fileio.c`.

`make test-editor` compiles and runs the buffer alone without MGRX headers or
libraries. `make test-editor-view` separately checks pixel hit testing,
wrapped-row affinity, resize-driven wrapping, content sizing, caret reveal,
and scroll clamping with a headless content-rectangle fixture. It also
runs the actual editor key/clipboard commands against the damage collector
and toolkit geometry, checking maximized row damage, equal-length
replacement, wrap reflow, vacated rows, and independent scrollbar updates.

Undo and redo store inverse edits on `EditorBuffer`. Each document keeps
100 steps or 128 KB of changed text, and always keeps the newest step.
Letters typed in a row are one step. A space or a tab joins that step and
closes it. A newline is its own step. Moving the caret, clicking, and
Select All close the step. Backspace repeats are one step and Delete
repeats are another. Cut, paste, and Clear are their own steps. Replacing
a selection and then typing stays one step until a space, a newline, or a
caret move. A new edit drops redo. Each find-bar replacement is its
own step and does not join with typing. Replace All records one step
per change. Undo is Ctrl+Z. Redo is Ctrl+Y and
Ctrl+Shift+Z. Both rows are dotted when they cannot run. A read-only
document can still undo and redo. The document is clean when the current
step is the one last saved. Undoing past that step dirties it, and redoing
back to it clears the mark. If that saved step falls off the stack, the
document stays dirty until the next successful save. Load and Revert clear
the stack. Finder Edit does not undo file operations.

Find is **Edit > Find** (Ctrl+F). Replace is the next row, **Edit >
Replace** (Ctrl+R). Both sit under Word Wrap, with a separator above
Find. Find shows one 20 px band above the text. Replace shows that band
and a second 20 px band (`fixed_top` is `UI_INFOSTRIP_H` or twice that).
Choosing Replace or pressing Ctrl+R again closes the bar and returns
the caret to the document. A Search-only bar stays up and gains the
Replace row instead. Find, while Replace is open, hides the second row
and leaves the Search band.
It is `fixed_top`, not `has_info`. The double rule stays at the bottom
of the header. Labels **Search** and **Replace** are `PC6x8`,
right-aligned in a column as wide as Replace, so the two fields start
together and share the width left of **Previous**. **Previous**,
**Next**, **Match case**, and **Whole word** stay on the Search row.
**Replace** and **Replace All** sit on the Replace row, starting at
Previous's x. Buttons are `PC6x8` at 12 px with `is_default` clear and
a 2 px dotted outline. Fields have no extra ring.

Return in Search finds the next match. Shift+Return finds the previous
match. The match is the document selection, so it paints inverted. The
search wraps. One match wraps onto itself. An empty query or a missing
match beeps and leaves the selection. Return in Replace replaces one
match. When the selection is that match, the span is replaced and the
next match after the insertion is selected, without wrapping. A
replacement that contains the query is not matched inside that
insertion until a later Find. When the selection is not the match,
Replace acts as Find Next. Replace All walks from the start, does not
wrap, and skips a span that already equals the replacement. An empty
replacement deletes the match. Nothing changed, an empty query, a
read-only document, or a span that cannot be stored beeps. A failed
later span leaves the earlier Replace All edits in place. Esc closes
both rows. Tab, Up, and Down walk Search, Replace when it is open,
Previous, Next, Match case, Whole word, Replace, and Replace All. Find
while Replace is open hides the second row and focuses Search.

Match case folds only A-Z when it is off. Whole word requires the match
to be bounded by a non-word byte or by the end of the text. A word is
letters, digits, and underscore. The checkboxes apply to both commands.
Changing one waits for the next search or replace. A one-line selection
that fits in the field is copied into Search and selected. Each
document keeps its own query, replacement, and checkboxes. The blinking
caret is the focused Search field, the focused Replace field, or the
document. Blink Off leaves that caret steady. A toolbar button shows
the dotted outline and registers no caret. Find does not change the
document.

### Load / save

```mermaid
flowchart LR
    OPEN[File-Open or double-click] --> SFGET[SFGetFile dialog]
    SFGET --> SNIFF{NUL in first 512?}
    SNIFF -->|yes| ALERT[Alert not text]
    SNIFF -->|no| SIZE{len > min(512KiB, remain/4)?}
    SIZE -->|yes| BIG[Alert too large]
    SIZE -->|no| DOC[EditorDoc window]
    DOC --> EDIT[caret / keys / clipboard]
    EDIT --> SAVE[File-Save]
    SAVE -->|has path| WRITE[CRLF write]
    SAVE -->|untitled| SFPUT[SFPutFile dialog]
    EDIT --> SAVEAS[File-Save As → SFPutFile]
    EDIT --> REVERT[File-Revert if dirty]
    EDIT --> CLOSE[close box → Confirm if dirty]
```

- **Always write CRLF.** On load, accept CR, LF, or CRLF; normalize internally to LF; save always CRLF (Linux sandbox is a fake DOS disk).
- Local and ZIP text loads read into a single buffer allocated through the
  document's allocator. After the size check and first-512-byte NUL check,
  CRLF normalization contracts in place and the document adopts that same
  allocation. Payload capacity excludes the separately reserved NUL byte.
  A failed read or allocation preserves the old text, identity, and view
  state. An I/O error does not install a partially read document.
- `fs_zip_read_into` / `zipio_read_into` accept caller-owned destinations,
  reject undersized buffers before writing, and preserve supported methods
  and CRC checks. Shrink/implode decode directly into the destination;
  decoder workspace remains separate. The vendored encrypted-entry reader
  can still allocate an internal full-entry buffer. No vendored ZIP sources
  are changed.
- `make test-editor-view` also runs headless file-I/O tests covering buffer
  adoption, allocation peaks, mixed line endings, empty files, ZIP/password
  reads, size limits, failed reads/allocations, and editing at loaded capacity.

**Retired welcome text (no longer shipped).** It was hard-wrapped to ≤52 columns, which set the editor window width. It is not the PNG’s Infinite Macintosh paragraph:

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
- **Rename** (F2) asks for a new name valid on the destination volume.
- The Delete key deletes after you confirm.

## Edit

Cut, Copy, and Paste are Ctrl+X, Ctrl+C, and
Ctrl+V.

- On the desktop or in a folder they act on
  files. Paste puts them in the front folder,
  or on the desktop when that is in front.
- In a document the same keys cut and copy text.

## View

- **Icon view** and **List view** choose the layout of a folder.
- **by Name**, **by Size**, **by Kind**, and **by Date** sort either layout
  or the folders and files on the desktop. Choosing the active sort reverses it.
- **Refresh** (F5 or Ctrl+R) reloads the
  front folder window or the desktop. On DOS,
  when `Z:\RESCAN.COM` or `Z:\SYSTEM\RESCAN.COM`
  exists, Refresh runs it for that drive first.

## Saving

- **Save** (Ctrl+S) writes the document.
- **Save As** asks for a short name such as
  NOTE.TXT.

## Settings

Finder stages updates to `FINDER.INI`, `VIEWS.INI`, `CONNECT.INI`, and the
app settings files in the same directory as the destination. It closes the
staged file before moving the current INI to its `.BAK` name and installing
the update. After an interrupted replacement, Finder reads the backup if the
primary file is missing. A successful save removes the backup.

Time format and Date format on the Date and Time page apply throughout the menu clock,
folder lists, Search, and Get Info, including windows already open.
Time is 24-hour by default, with a 12-hour AM/PM option (`hour12`).
Dates default to DD-MM-YYYY; DD/MM/YYYY, MM/DD/YYYY, YYYY-MM-DD,
DD.MM.YYYY, and YYYY/MM/DD are also available (`dateformat` 0–5).
These choices preview immediately, roll back on Cancel, and save in
FINDER.INI on OK or Apply. All file timestamps display in local time.
Time format, Date format, Show seconds, and Time zone share the Date and
Time page below Keyboard. Show seconds affects the menu clock only.

Time zone changes on OK or Apply. FINDER.INI stores `timezone` as a signed
offset, such as `+01:00`, or `system`. Missing or unknown values use System
default, which honors DOS `TZ` when set and otherwise assumes UTC.

Settings offers the fixed offsets listed in `src/platform/timezone.c`.
When the local offset changes seasonally, the user selects the current
offset in Settings. Finder uses that offset to convert DOS local time to UTC.

The DOS menu clock continues to display the system's local clock.
Linux obtains UTC directly from the host. The DOS curl module uses the
shared clock for Mbed TLS certificate validity checks in FTPS and HTTPS.

**DF, Settings** opens the centered 448×380 Settings
window. Its full-height list of 32×32 icons selects
General, Screen, Mouse, Keyboard, and Date and Time; General opens
first. The section list scrolls independently with the wheel, its scrollbar,
and Page Up/Down while focused. Up/Down selects and reveals a section.
The window stays 448×380. Date and Time Defaults resets only that page.
The right side uses titled groups, with
controls stacked vertically. General contains desktop, Files Windows,
and Menu blinking. Desktop ends with **Dark mode** (`FINDER.INI` `dark`,
default 0). Checked, windows, controls, text, and lines use black where
they used white, and white where they used black. Icon pixels
keep their own black and white, including a selected icon's complement.
Glyph pixels swap black and white. The DOS Finder mark in the menu bar does not.
Shadows, the desktop color and pattern, and picture pixels stay. The mouse
pointer keeps the hardware black and white captured before the swap. The screensaver and a fullscreen picture stay
hardware black. Drag, zoom, and marquee outlines XOR with the hardware
white captured before the swap. The choice previews immediately. Cancel,
Esc, and the close box restore the saved value. Apply or OK saves it.
General Defaults turns it off immediately. Screen > Performance contains window drag and live
scrolling. **Continue playing out of focus** is the last row of the sound
player Controls menu, under a separator. It is off
by default (`FINDER.INI` `soundbg` 0). Off pauses a file while
the sound window is not front and resumes it, without rewinding,
when that window is front again. On keeps a file playing. A disc
keeps playing either way. A modal alert
does not change the front window. Choosing the row saves immediately.
Menu blinking sits below Files Windows on General. It has Off, 1, 2,
and 3 steps (default 3), stored
as `menublink` in `FINDER.INI` and clamped to 0..3. It stays
draft until OK or Apply; Cancel, Esc, and the close box drop it.
Mouse release or Return on an enabled menu row paints the row
normal for 50 ms, then inverted for 50 ms, for each blink
(300 ms of waiting at the maximum count of 3). Each 50 ms wait
is sliced so playback can refill its buffer.
Each phase flushes the damaged row through `ui_frame` while
the pulldown and its inverted title remain open. Then the menu
closes and the command runs. Disabled rows beep and close;
separators and dismissed menus do not blink. Shortcuts run at once.
The same count and timing blink a chosen row in every other
pulldown before that list closes and the choice is applied:
Settings resolution and colors, the Open/Save folder list, the
CD drive and track lists, and the gallery sample list.
`ui_choice_blink` in `src/ui/ui_menu.c` is that loop. Esc and a
click outside do not blink.
General content is 392 px high and scrolls inside the 448×380 frame.
Performance is 96 px high. Its third row is the background-sound checkbox.
The Mouse group places **Swap left and right mouse buttons** above
**Scroll with the mouse wheel**, then the Speed and Double-click sliders.
Apply or OK saves the button mapping as `swapbuttons` in `FINDER.INI`
(default 0). The MGRX event hook applies the mapping before Finder routes
input to windows, menus, or modals. Wheel scrolling previews immediately.
The Mouse sliders are 44 px apart, starting 94 px below the pane origin.
The test square starts at 198 px and the Mouse page is 266 px high.
Keyboard sets repeat delay, repeat rate, and caret
blink, with a draft-only test field. Tab and Shift+Tab
walk the icon box, the current page, then Defaults,
OK, Cancel, and Apply. Defaults loads factory values
for the current page only; the General live previews
remain reversible with Cancel. Up and Down in the icon box change pages. The Test
square is mouse only. The window
opens on OK, so Return still saves until the ring
moves. Return or Space runs the focused control.
On a slider, Left and Right change the value. On
a color or pattern, Left and Right change the
swatch. An open pulldown keeps the keys.
```
- Binary sniff: if a `'\0'` appears in the first `min(512, len)` bytes → not text.
- Cap: `min(512 KiB, plat_mem_remaining() / 4)`. Alert if the file is larger; do not load a prefix (avoids silent truncation).
- Dirty flag: any insert/delete. Title gets a leading `•` or the classic “don’t close without confirm”. Close: Confirm “Save changes to "Welcome!" before closing?” Yes / No / Cancel. Quit (Apple menu / Ctrl+Q / window close): Confirm “Are you sure you want to quit?” then the dirty-document Confirm if needed.

### Caret, selection, clipboard

- Font `GrFont_PC8x14t` (light PC8x14, monospace, 8 by 14). Column = `x / char_w`. Line height = `GrFontCharHeight`. No tabs-as-tabs in v1: Tab inserts/displays as 4 spaces.
- **Hit-testing:** chrome (close, title, scroll, grow) is handled by the window manager **before** content. A click in the document **content rect** goes to the editor, never starts a window drag.
- **Mouse:** click in content places the caret at the nearest character cell (`col = (x + scroll_x) / char_w`, `line` similarly; clamp to line length). Drag (`UI_TRACK_CARET`) extends `sel_a`/`sel_b`. Shift-click extends from the existing caret. Double-click selects the word (bytes `A–Za–z0–9_` run).
- **I-beam:** over the document **content rect** (and while `UI_TRACK_CARET`). Arrow on chrome, menus, desktop, and dialogs. Progress cursor (`gfx/cursors/progress.png`) while Progress is open, including copy, move, delete, extract, compress, and a picture load once that window is open. Overwrite Confirm uses the arrow. The hourglass is for other blocking work, and for a picture load until the progress window opens.
- Keys: arrows, Home/End, PageUp/Down, Backspace, Delete, Enter inserts LF (displayed as line break; stored LF, written CRLF). Shift+arrows extend selection.
- **Encoding:** Key Decision 23 (8-bit CP437 / `GR_BYTE_TEXT`; drop UTF-8 multi-byte keys on Linux).
- Ctrl+X/C/V/A map to Cut/Copy/Paste/Select All.
- Clipboard: MGRX API in `plat_clip.c` (not `plat_linux.c`). Internal on DOS; X11 system clipboard on Linux. Folder and desktop Cut / Copy / Paste keep a separate list of paths and do not call this:

```c
GrSetClipBoardMaxChars(32000);
GrPutClipBoard(buf, len, GR_BYTE_TEXT);
/* paste: */
r = GrIsClipBoardReadyToGet();
if (r == -1) { /* X11 async: wait for GREV_CBREPLY, p1==1 */ }
len = GrGetClipBoardLen(NULL);
p = GrGetClipBoard(len, GR_BYTE_TEXT);
```

DOS never returns `-1` from `GrIsClipBoardReadyToGet`. `plat_clipboard_get` hides the X11 wait (`GREV_CBREPLY`, `p1==1`). Inserted paste text is filtered with the same 8-bit policy (drop NULs).

### View vs edit

Read-only if the file failed writability (`EACCES`) or was opened as view-only. Binary files are not opened. There is no hex editor in v1.

### Capacity / allocation

One `malloc(cap)` for the buffer. Recalloc on growth doubling, up to the cap. **No malloc per line.** A side array of line offsets (`unsigned *lines; int nlines`) is rebuilt on edit in the dirty region, or fully rebuilt if `nlines` is small. Cap `nlines` at 16384; if exceeded, Alert and refuse further inserts.

---

## Help

The final **Help** menu on every Finder application menu bar contains
**Help** (F1), **First time use**, and **General Shortcuts**. Help opens
the topic for the focused window. Desktop focus selects Desktop even when
a window remains highest in the stack. Players identify their topics
independently of their changing file or track titles. The Sound mixer has
its own topic. A Trash folder window opens the Trash topic.
For an app with no topic, Help shows "This app has no help page." in the
article area. The topic selector shows "Choose a topic" until a topic is
selected. Its list contains only registered topics.

Help is one centered 560 by 320 `UI_WK_TEXT` window, titled Help, with close,
grow, zoom, and both scrollbars. It is read only and excluded from saved
sessions. Reopening Help reuses the window. A sticky topic pulldown at the
top lists every Finder topic and checks the current one. Its order is:
First time use, General Shortcuts, Desktop, Trash, Connections, Folders,
Open, Choose a folder, Search, Info, Text editor, Save, Pictures, Sound,
CD player, Sound mixer, Calculator, Settings, Help, About DOS Finder,
License and Attribution, Redraw diagnostics, Performance, Memory. Selector row
positions are independent of topic identifiers and internal link targets. A choice resets
both scroll positions. Compact Previous and Next icon buttons sit to the
left of the selector on the same top row and stay visible while text scrolls.
They use dedicated 13 by 11 pixel arrows from `gfx/glyphs/help_back.png`
and `help_forward.png`, with a three-pixel shaft and no audio-track bars. A disabled direction has a dotted
icon and does nothing. The installer shows these buttons without a topic selector.
Help's minimum size is 224 by 140 so its controls fit. The controls occupy
a fixed 30-pixel header spanning the full inner window width, including the
space above the scrollbar. Two black one-pixel rules separated by one white
pixel close the header. The lower rule is the vertical scrollbar's top edge,
matching the Files window. Text, scrollbar thumbs, page steps, wheel limits,
and resize clamps all use the body below the header. Generic
`UiWindow.fixed_top` / `draw_header` and `ui_window_scroll_rect` keep this
geometry in the toolkit without adding Help policy there.
Return opens the list when no link is focused;
arrows and Return select.
Up/Down, Page Up/Down, Home/End, the scrollbars, and the wheel scroll text.
Esc closes the list first, then Help. Unbroken words can scroll horizontally.

ASCII Markdown in `assets/help/` is compiled with `scripts/txt2c.py` into
the executables. `src/apps/help/markdown.c` lays out text without graphics:
`#` titles, `##` sections, paragraph spacing, `-` bullets, `**bold**`, and
internal topic links. Two-column tables use leading and trailing pipes and
a header separator with at least three dashes per column. Cells wrap
independently and align by row. A 1 px grid frames the padded cells,
with a 2 px rule below the bold header. Unsupported marks stay literal.
All text uses PC8x14;
bold repeats the same glyph one pixel right with a transparent background.

The First time use entry opens `assets/help/firstuse.md`, which introduces
desktop icons and selection, opening drives/folders, window controls,
creating a practice folder, editing and saving a note, copying/moving,
renaming, Help navigation, and quitting. It links to the detailed topics.
The topic selector includes it too. Redraw diagnostics, the performance
meter, and the memory meter are separate topics, `assets/help/redraw.md`,
`assets/help/perf.md`, and `assets/help/mem.md`, listed after License. They
describe `--debug-redraw`, `--perf`, and `--mem` and are not tied to a
window. The Help topic is the only mention in the user topics.
The installer retains its install-only
Help menu and does not link this Finder guide.

After the boot screen, session restoration, and any command-line window,
Finder opens this guide in front when `FINDER.INI` has no true `firsthelp`
record. A missing INI, a missing key, or `firsthelp=0` requests the guide;
existing installations without the key receive it once. Only a successful
Help-window open marks it shown and immediately saves `firsthelp=1`.
If restored windows leave no free slot, startup quietly leaves it pending
rather than adding a window-limit alert.
This metadata is outside `FinderPrefs`, so Settings defaults, Apply,
Cancel, and subsequent preference saves preserve it. A failed settings
write is logged and suppresses another automatic open in the current
process; a future launch can retry. No extra marker file is installed.
The ordinary menu entry always remains available. `--help` still exits
before initialization and does not mark the guide as shown.

Topics provide task instructions, shortcut lists, examples, operation
consequences, and troubleshooting, with related topics linked where useful.
Author links as `[Text editor](editor.md)`, using the exact basename from
`assets/help/`. Finder reads one topic at a time from `HELP.ZIP` beside
the executable and releases the current topic when Help closes. Finder
reports a missing archive or names the missing topic file. If the archive
cannot be read, Finder reports that error. Any open Help page and its
history are preserved. The installer uses its embedded `install.md`.
Unknown, malformed, and external targets retain their literal marks and
do not open a file or browser.

Link labels draw underlined in the same font and wrap with the surrounding
paragraph. Mouse hit testing reruns that layout with the current width and
pixel scroll offsets, so all visible parts of a wrapped label are clickable.
A click activates on release over the same link; releasing elsewhere cancels
it. Tab and Shift+Tab focus links in document order, reveal them, and Return
follows the focused link. Backspace and Alt+Left restore the previous topic
and scroll position. Previous uses the same back action; Next and Alt+Right
restore forward history, including its scroll position. Link navigation and
topic-list choices share a bounded 32-page history. Following a link or
choosing a topic after going back discards the old forward route; requesting
a fresh context topic resets both directions. Closing Help
requires no document save, and links do not invoke application commands.

Open, Save, and choose-folder pickers offer input to Help through the
optional `UiHandlers.event_filter` callback. The picker remains open. The
focused `UiState.overlay_win` is painted above picker chrome; Help calls `ui_dispatch_overlay` for its mouse gestures without changing
modal ownership or visibility. Topic
button and list-row presses use `UI_TRACK_BTN` so releases complete the
choice, including rows hanging outside the Help window. Tracking returns
to `UI_TRACK_NONE` after release, allowing the sticky list to wait at idle.
The list covers its selector like Settings and shifts upward to fit the
content pane or screen. Help links use a white hand with a black outline
(`gfx/cursors/hand.png`, 16 by 20 pixels), with the click hotspot at the
raised fingertip (5, 0). Other Help content, controls, and popup rows use
the arrow, including list rows hanging over a document. Optional
`UiWindow.cursor_at` supplies this policy without coupling the toolkit to
Help; modal, busy, menu, and popup rules retain priority. Link hit testing
uses the same wrapping and scroll offsets as activation. Page, focus, and
scroll changes refresh the cursor even when the mouse remains still. A click outside Help returns keyboard
focus to the picker. Esc dismisses Help before it can cancel the picker.
Alerts, errors, confirmations,
prompts, and progress have no help topic, and ignore F1. With no handler
the toolkit is unchanged, including the gallery's own F1 guide.

The installer links the same renderer and window with only `install.md`.
Help > Help and F1 select the License, Location, or Finished section for
its current page. File > Exit precedes Help on the installer menu bar and
uses the existing exit action (Ctrl+Q). It has no Finder topic list. Both release archives include `HELP.ZIP`.
`make test-help` checks layout, ZIP topics, and the embedded installer topic without MGRX;
`make test-help-ui` checks window and modal routing without a graphics mode.

## Menu command table

Shortcut column uses **Ctrl** as Command. Letters match Menu.png.

**Visual delta (Key Decision 22):** chrome/metrics match `Menu.png`; the item list is Mac-ordered for rows we ship, with DOS extras (Extract under Open, disabled unless a `.ZIP` file is selected; Compress under Extract, enabled when a file or folder is selected; Rename… after Duplicate; Copy To… / Move To… / Delete… **appended**), and Get Privileges / Page Setup / Print Catalog **omitted**. Get Info is a modeless Info window. Quit is on the Apple menu, not File.

### Apple menu (left glyph)

| Item | v1 | Command |
| --- | --- | --- |
| About DOS Finder | implemented | `CMD_ABOUT`. The window’s License and Attribution button opens the read-only text window. Body is `LICENSE`, compiled in. |
| separator | | |
| Pinned apps | saved order | Factory pins are Calculator, CD-Player, and Sound mixer. A pin whose app is missing is omitted. |
| Applications | submenu | Installed apps, including pinned ones. An empty list is one disabled Empty row. |
| separator | | |
| Settings | implemented | `CMD_SETTINGS`. Applications, DOS-finder menu, lists pinned apps and Open Applications Folder. |
| Search | implemented | `CMD_SEARCH`. Alt+F7. See Search above. |
| DOS Command Shell | implemented on DOS | `CMD_DOS_SHELL`. The launcher runs `COMSPEC` in the directory Finder started from. `EXIT` reloads Finder using the program-launch window snapshot and video mode. Disabled on Linux. |
| separator | | |
| Quit to DOS | Ctrl+Q | `CMD_QUIT`. Confirm before exit. |

### File (desktop / folder frontmost)

| Item | Shortcut | v1 |
| --- | --- | --- |
| New Folder | Ctrl+N | implemented |
| New text file | | opens an empty untitled text document (`editor_new_untitled`) |
| Open | Ctrl+O | implemented. When Search is front, opens the selected hit and leaves Search open. Otherwise the front folder selection, a selected desktop icon, or the Open dialog when nothing is selected. |
| Locate | | under Open on the Finder File menu. Enabled when Search is front and a result is selected. Opens the folder that holds that hit and selects the hit’s name. A folder hit opens its parent and selects that folder. Search stays open. |
| Extract | | under Locate. Disabled unless a `.ZIP` file is selected. Creates a folder named from each selected `.ZIP` (name without `.ZIP`) and writes every entry into it. A writable disk writes beside the zip. Holding Shift asks for a folder the same way as a CD-ROM or other read-only folder, and the row reads Extract to. Cancel writes nothing. A read-only choice asks again. The zip stays. Extra vs Mac. |
| Compress | | under Extract. Enabled when a file or folder is selected. Writes one zip named from the first selected item's full stem plus `.ZIP` (8.3 when LFN is unavailable). A writable disk writes beside that item and does not encrypt it. Holding Shift, or a read-only folder, opens a normal window titled Compress to. The ... button names the zip in the save dialog. An optional password encrypts a new or replaced archive with traditional PKWARE. Merge keeps the archive's password. Compress does not remember a new or replaced password, so opening that zip asks for it. The row reads Compress to. Cancel, the close box, or Esc writes nothing. A read-only choice asks again. Sources stay. An existing zip asks Merge, Cancel, or Replace. Extra vs Mac. |
| Print | | **disabled** |
| Close | Ctrl+W | close front window |
| separator | | |
| Get Privileges | | **omitted** (not a Mac privilege model) |
| Get Info | Ctrl+I | modeless Info window: icon, name, a General group (Kind, Size, Where, then Created and Modified when both times are known, otherwise Date), and File attributes (Read only, Hidden, System, Archive). A folder's Size is the item count and, when it contains a file, the total size of the files inside it, including nested folders (`12 items, 4.00KB`). With no files, Size is only the item count. When Search is front, the selected hit. Nothing selected alerts. Audio tracks have a Track group. Files and folders can show a [Comment group](ui/info.md#comment-group). A WAV, MP3, MIDI, MOD, S3M, or XM file adds a Sound group: the format, and either the length (WAV, MP3, and MIDI) or the module title. For MP3, the Sound group shows available ID3 Title, Artist, and Album rows, followed by Length and Format. For tracker modules, Title appears above Format. Opening Info does not decode or play the sound. |
| Duplicate | Ctrl+D | implemented |
| Rename… | F2 | implemented (scrolling prompt; one item; LFN when available). Extra vs Mac |
| separator | | |
| Page Setup… | | **omitted** |
| Print Catalog… | | **omitted** |
| separator | | |
| Copy To… | | implemented (folder picker) — extra vs Mac, needed for copy-without-drag |
| Move To… | | implemented |
| Delete… | Delete | Asks, then moves a hard-disk file or folder into that disk's Trash. A zip entry, a floppy, and a CD-ROM are deleted after confirm. Shift+Delete asks, then deletes the selection, including a hard-disk item. Extra vs Mac. |

Classic Finder had no Quit (it was the OS). A DOS application must quit. Put **Quit** on the Apple menu under About, with a separator above. Do not call it “Shut Down”. Confirm before exit (Cancel / Quit). Optionally keeping omitted File-menu rows as disabled lines to match PNG height is **rejected** (it would advertise features we will not ship).

### Edit (folder)

| Item | Shortcut | v1 |
| --- | --- | --- |
| Undo | Ctrl+Z | **disabled**. File operations are not undone. |
| separator | | |
| Cut | Ctrl+X | remembers the selected files and folders. The next Paste moves them, then the list is cleared. A failed or cancelled Paste leaves the cut in place. |
| Copy | Ctrl+C | remembers the selected files and folders. Paste can repeat. |
| Paste | Ctrl+V | writes into the front folder, or into `DESKTOP` when the desktop is front. Same progress, overwrite Confirm, and Cancel as Copy To / Move To. |
| Clear | | Delete alias, enabled if selection |
| Select All | Ctrl+A | implemented |

The file list is not `plat_clip`. Copying files does not replace editor text, and pasting text does not create a file. A disk cannot be cut or copied: if one is selected, Cut and Copy alert and leave the list unchanged. Nothing selected, or Paste with an empty list, beeps. Paste into the folder that already holds those items duplicates them (`Name (1).ext` with LFN, `NAME.001` otherwise; the Duplicate rule) instead of overwriting the source. A cut pasted into that same folder leaves the items there and spends the cut. Pasting a folder into itself, or into a folder inside it, alerts “Cannot copy a folder into itself.” Enabled when the command can run: Cut and Copy when a file, folder, or disk is selected in the front folder or on the desktop; Paste when the list is non-empty and a folder or the desktop is front.

### Edit (editor frontmost) — `Text Editor Or Viewer.png` has only File + Edit

| Item | Shortcut | v1 |
| --- | --- | --- |
| Undo | Ctrl+Z | enabled when a change can be reversed |
| Redo | Ctrl+Y | also Ctrl+Shift+Z. Enabled when a reversed change can be restored |
| Cut / Copy / Paste / Clear / Select All | Ctrl+X/C/V, Delete, Ctrl+A | implemented |
| Word Wrap | | separator above. Checked when soft wrap is on |
| Find | Ctrl+F | under Word Wrap, separator above. Shows the Search row. While Replace is open, hides that row and leaves Search. Esc closes it. Next, Previous, Match case, Whole word. The match is selected |
| Replace | Ctrl+R | under Find. Toggles the replace bar. Opens Search and Replace and focuses Replace. Choosing it again closes both rows. Esc closes them too |

Editor File menu: New (untitled), Open, Close, Save, Save As, Revert, separator, Print disabled. Quit is on the Apple menu.

### View

| Item | Shortcut | v1 |
| --- | --- | --- |
| Icon view | | shows the focused folder as icons |
| List view | | shows the focused folder as a details list |
| Separator | | between layout and sort |
| by Name | | sorts by Name |
| by Size | | sorts by Size |
| by Kind | | sorts by Kind |
| by Date | | sorts by Date |
| Separator | | between sort and visibility |
| Show hidden files | | toggles hidden files and folders on the desktop and in all Files windows and file dialogs |
| Show comments | | toggles the Comment column in every Files window. The column is List view only, 200 px wide, needs `DESCRIPT.ION`, and hides when the window is too narrow for that column. A multiline comment shows its first line |
| Separator | | between visibility and Refresh |
| Refresh | F5, also Ctrl+R | reloads the front folder window, or the desktop when that is front. On DOS, runs `Z:\RESCAN.COM` or `Z:\SYSTEM\RESCAN.COM` for that drive when the file exists |

### Special

| Item | v1 |
| --- | --- |
| Clean Up | **disabled** or omit |
| Empty Trash | Enabled when any hard-disk Trash folder is not empty. Asks, then deletes every such folder's contents. Each folder stays. |
| Eject | Open a selected CD-ROM tray, or confirm disconnecting the active FTP connection |
| Reboot / Shut Down | Below a separator at the bottom. Confirm, reuse the normal document close and remembered-window rules, and show a centered graphical progress panel with the computer icon on black. Both rows are disabled on Linux. |
| Erase Disk / Initialize | omitted |
| Set Startup | omitted |

After FINDUI exits, FINDER removes the temporary launch files and flushes
DOS buffers and any detected SMARTDrive 4.x cache before changing power
state. Reboot uses the reset register on a detected Intel PIIX4, with the
8042 keyboard controller as the fallback. Shut Down tries BIOS APM Off,
then the optional sibling FDAPM.COM with ACPIOFF. If both return and
the final disk flush succeeds, the launcher opens the graphical
power-off panel in the prior display mode. Its title reads "It is now safe
to turn off your computer." in PC8x14. The centered PC6x8 line "Press R to
reboot." is the only keyboard action. A failed flush has its own message.

### Window

On the Finder bar it sits after View and before Special. On the editor bar it sits after Edit. **Maximize** is the first row. **Desktop** is the second row, followed by a separator. Maximize is enabled when the focused window has a zoom box. Choosing Maximize calls the same zoom as the title bar and fills the screen below the menu bar. When that window is already zoomed the row reads Restore and choosing it returns the previous size. Choosing **Desktop** dismisses open window popups and gives the desktop keyboard focus while preserving its selection and the window stack. Windows that cover an icon or its label are restored if maximized, then moved left if still in the way. Growable windows can narrow to their minimum width to make room. Each row after the separator is one open window, ordered from the front of the stack down. The label is that window's title, cut at 31 characters. Two windows with the same title are two rows. A check marks the focused window or the **Desktop** row. Choosing a row raises that window, and the menu bar follows. With no windows open the menu shows one disabled row, Empty. The rows rebuild when a window opens, closes, or its title changes, including while a document is front.

Enablement is recomputed on each menu open (`menus_update(UiMenu *m)`): e.g. Duplicate disabled if no selection; Open disabled if nothing selected and no default.

---

### Help

Help is the last menu on the Finder and application bars.
Its **Help** item (`CMD_HELP`, F1) opens the front window's topic.
**First time use** (`CMD_FIRST_USE`) opens the beginner guide directly.
**General Shortcuts** (`CMD_SHORTCUTS`) opens the Finder shortcut
reference. Shared shortcuts appear there, and application topics list the
bindings specific to their windows.

## DOS vs Linux filesystem differences

| Topic | DOS (DJGPP) | Linux host | Shared handling |
| --- | --- | --- | --- |
| Path separator | `\` (DJGPP also accepts `/`) | `/` | Internal paths use `/`; `plat_native_path` converts for display and for libc calls |
| Roots | `C:\`, drive letters | `dosroot/C/` | `Volume.root` is native; UI shows `C:` |
| Case | FAT is case-insensitive, case-preserving if LFN | case-sensitive | Compare with `plat_pathcasecmp`; Linux sandbox preserves complete names |
| 8.3 | used when LFN is unavailable | installer and fixed program filenames | `fs_valid_83(name)` |
| LFN | `_use_lfn(path)` per volume | always enabled inside sandbox | Complete `label[256]`, `fs_valid_name(dir, name)` for writes |
| mkdir | `mkdir(path, 0755)`; mode zero can set the DOS read-only attribute | `mkdir(path, 0755)` | `plat_mkdir`; new extraction folders must be writable |
| stat size dirs | often 0 | 4096 etc. | do not show size on folders |
| delete readonly | may fail `EACCES`; `_chmod` / `_dos_setfileattr` to clear `FA_RDONLY` after Confirm | `chmod` | Confirm “The file is locked. Delete anyway?” |
| move across drives | `EXDEV` | `EXDEV` if different volume letters | copy+delete |
| cwd | per-drive cwd on DOS | one cwd | do not rely on cwd; always absolute paths |
| Memory stats | installed RAM snapshot; full program/heap plus direct DPMI allocations; host virtual totals via 050Bh, CWSDPMI r7 0500h backing-budget fallback, generic allocated-range fallback | host physical total, process VmSize, host commitment/budget | `plat_mem_stats()`; `plat_mem_info()` compatibility accessor |
| Mouse missing | `GrMouseDetect()==0` | always present under X11 | keyboard menus still work; Alert once “No mouse. Use Alt for menus.” |

`plat.h` is frozen as follows. **No `DIR *` in this header.** Folder listing is either POSIX `opendir` inside `folder.c`/`ops.c` or a callback iterator implemented in plat:

```c
int  plat_init(const char *sandbox_rel); /* realpath sandbox once; DOS: no-op sandbox */
void plat_shutdown(void);

int  plat_list_volumes(Volume *vols, int max);
int  plat_disk_free(char letter, unsigned long *total_k, unsigned long *free_k);

int  plat_mkdir(const char *path);       /* DOS mode 0; Linux 0755 */
int  plat_get_attr(const char *path, unsigned *attr);
int  plat_set_attr(const char *path, unsigned attr); /* FA_RDONLY etc. */

int  plat_pathcasecmp(const char *a, const char *b);
int  plat_path_in_sandbox(const char *path, char *canon, int canon_max);
const char *plat_sandbox_root(void);

void plat_mem_stats(PlatMemStats *stats);
void plat_mem_info(unsigned long *phys_k, unsigned long *used_k);
unsigned long plat_mem_remaining(void);
int  plat_has_lfn(void);
int  plat_is_dos(void);
void plat_beep(void);
```

`ops.c` uses POSIX `open`/`read`/`write`/`close`/`rename`/`unlink`/`rmdir`/`stat`/`lstat`/`opendir`/`readdir`/`closedir` directly (DJGPP libc provides them). `plat_remove` is **not** required.

Clipboard (GUI binary only), in `src/platform/plat_clip.h` + `plat_clip.c`:

```c
int  plat_clipboard_put(const char *buf, int len);
int  plat_clipboard_get(char **out, int *len); /* malloc; caller frees; waits GREV_CBREPLY on X11 */
```

`make test-fs` links `tests/fs_test.c`, `src/fs/*.c`, `plat_linux.c`, `plat_common.c` — **not** `plat_clip.c`, **not** MGRX.

Application code never includes `<dos.h>` or `<dpmi.h>` outside `plat_dos.c`. `mgrx.h` is not included from `src/fs/` or `plat_linux.c`.

---

## API / Interface Changes

Greenfield — no existing public API. The stable-enough interfaces for implementers are:

- `finderui.h` (structs above)
- `fs.h` / `plat.h` / `editor.h`
- MGRX 1.5.1 as documented at https://www.fgrim.com/mgrx/mgrxpm.htm — we consume, we do not patch APIs.

Critical MGRX entry points we actually call:

| API | Use |
| --- | --- |
| `finder_set_mode(w,h)` → `GrSetMode(GR_width_height_bpp_graphics, w, h, {4,8,32,24,16})` | CLI / `FINDER_RES` fallback chain; default 640×480. Settings and a saved mode use `finder_try_mode_bpp` on a reported pair only |
| `GrSetDriver("stdvga")` | **DOS only**, after a failed autodetect |
| `GrCurrentVideoDriver()->name` | log actual driver (`xwin` / `stdvga` / `VESA`) |
| `GrCreateContext` / `GrDestroyContext` / `GrSetContext` / `GrBitBlt` | backbuffer |
| `GrPatternFilledBox` / `GrFilledBox` / `GrBox` / `GrHLine` / `GrVLine` / `GrPlot` | chrome |
| `GrDrawString` / `GrTextOption` / `GrGetDefaultFont` / `GrFont_PC8x14` | text |
| `GrPlot` | icon pixels |
| `GrEventInit` / `GrEventRead` / `GrEventWait` / `GrEventUnInit` | events |
| `GrEventGenMmove` / `GrEventGenWMEnd` / `GrEventGenExpose` | enable extra events |
| `GrMouseDisplayCursor` / `GrMouseDetect` / `GrMouseBlock` / `GrMouseSetInternalCursor` | mouse |
| `GrPutClipBoard` / `GrGetClipBoard` / `GrIsClipBoardReadyToGet` | editor |
| `GrBlack` / `GrWhite` | chrome. Icons also use `GrAllocColor2(EGAR_*)` |
| `GrScreenX` / `GrScreenY` / `GrNumColors` | actual mode |
| `GrSaveContext` / `GrMouseBlock` / `GrMouseUnBlock` | blit without cursor droppings |
| `GrFontStringWidth` | title truncation, menu width |

Do not call `GUIInit` or anything in `grgui.h`.

---

## Data Model Changes

No database. On-disk format is the user’s FAT (or the Linux sandbox tree). No sidecar `.DS_Store` in v1 (icon positions in folder windows are **computed**, not saved). Desktop icon positions are hard-coded layout, not written to disk.

Transient state (in RAM only):

- Window positions/sizes
- Selection
- Editor buffer
- Clipboard (MGRX)

**Migration:** none.

**Fixture tree** committed under `dosroot/C/` and `tests/fixtures/tree/` so Step 3 can be demoed without a real DOS hard disk.

---

## Memory & performance budgets

Target machine: **4–8 MB** DPMI (386-era PC with 4 MB, or DOSBox default). VGA 640×480×16.

| Item | Budget | Notes |
| --- | --- | --- |
| VGA framebuffer | ~80 KiB | 640×480×4bpp; MGRX may pad |
| Backbuffer `GrContext` (DOS 16-color) | ~150 KiB | `GrContextSize(640,480)` at 16 colors; **one** of these. Linux 32 bpp ≈ 1.2 MiB — **not** this budget. |
| finderui pools | Static storage | 32 windows + menus + 32 desktop icons |
| FolderModel cache | Grows with entries and name bytes; no permanent entry arrays | DOS compact records are 16 B plus actual filename bytes; 260 short-name rows use 12 KiB including spare capacity; at most 16 cached paths |
| FolderView state | 16 B per listed row on DOS, plus window state | item references, selection, icon positions; empty views allocate no rows; at most 8 views |
| Search storage | Compact scratch listing plus growing result array | Results grow as hits arrive, up to 2048, and compact after the walk when memory permits; Cancel and allocation failure retain partial hits |
| Copy buffer | **32 KiB** while a copy transfers files | One block per operation, allocated at the first file transfer and released when the operation ends. DOS prefers a releasable DPMI block. |
| Pictures in 256-color mode | **1 byte per pixel** for palette indices, or 1 bit per pixel for a packed monochrome image | Color mapping uses up to 32 KiB of temporary lookup storage per load. It releases that block when mapping ends, including on cancellation. Closing the picture releases its raster. Decoder working memory varies by format and image dimensions. |
| CD tables | About **1.2 KiB** per drive read on DOS | Stored by drive letter for listing and Info during playback or pause. A failed disc read clears that drive's cache. |
| Connection profiles | Grows with saved profiles, up to 24 | An empty list owns no array. Loaded profiles remain available for remote paths during the session. |
| Editor buffer | **≤ 512 KiB** | or `remaining/4` if smaller |
| MGRX lib + .text/.data | ~300–800 KiB | static `libmgrx.a` without JPEG/PNG/GrGUI |
| CWSDPMI overhead | hundreds of KiB | |
| Headroom | ≥ 1 MB | |

Rules:

- No malloc in the per-frame paint path.
- `UiWindow` and the 16 `FolderModel` headers remain in static pools.
  Listing records, filename arenas, view rows, and search results are owned
  dynamic blocks. Large blocks prefer independently releasable DPMI storage.
  Opening a 17th folder window is **refused** with Alert “Too many windows to
  open.” (same copy as a 33rd window). Closing a folder releases its view
  rows and listing reference; the final reference frees the listing storage.
- Editor: one heap buffer, one line-index buffer.
- If `GrCreateContext` fails, Alert and run **unbuffered** (draw to screen, accept flicker) rather than abort — but still try to quit gracefully if even that fails.
- About shows installed physical memory, total Finder allocations, and host available virtual memory (RAM plus swap) from `plat_mem_stats`, on the file-size scale with a space (`1.12 MB`, `46.97 GB`). DOS program accounting includes initial program/stack, retained heap blocks and independent releasable DPMI blocks. Virtual totals use 050Bh, then the verified CWSDPMI r7 0500h backing-budget calculation or generic allocated-range data. Missing totals show `Unavailable`. Linux uses installed RAM, process VmSize, and host commitment/budget. See [About](ui/about.md) for exact rules. The DOS version and CPU are shown in the system column beside the totals.

Latency targets (soft):

- Frame blit 640×480×16 on DOSBox `cycles=max`: < 30 ms (aim 15+ fps while dragging).
- Folder of 100 entries: list + first paint < 200 ms on DOSBox.
- Copy throughput: dominated by DOS disk; 32 KiB chunks keep the UI alive.

---

## Install wizard

`INSTALL.EXE` uses a centered dialog titled "Install DOS Finder" within its
fixed 640×480 mode. Its menu bar contains File > Exit (Ctrl+Q), followed
by Help > Help (F1) for the current installer page. License and Location are 420×360; Finished shrinks to
420×180, stays centered, and shows the installer icon left of the text.
Before opening License, it checks the required source files beside the installer and requires at least one hard disk;
floppies and CD-ROM drives are excluded.

The three pages are License (the generated
`g_license_text` and Next), Location (the existing icon, Folder field,
hard-disk list, Back and Install), and Finished (destination, start command,
and Done). Cancel is available before Finished and asks "Cancel installation
and quit?" with No and Yes buttons; No keeps the current page
and choices, and Yes quits. Return invokes Next,
Install, or Done on the corresponding page, including from the folder field.
Esc, the close box, File > Exit, and Ctrl+Q ask the same confirmation until
installation succeeds, including after a failed or cancelled copy. No or
dismissing the confirmation keeps the current page and choices. After success,
all exit actions, including Done, quit without confirmation.
License text wraps within a framed
viewport; arrows, Page Up/Down, Home/End, Space, and the mouse scrollbar
scroll it without moving the navigation buttons. Returning to a page keeps
the license position and destination choice. The Location folder field exposes
an I-beam cursor region and keeps it while dragging a text selection.

In the wizard, Install starts the copy after the 8.3 check and any Replace
confirmation. One cancellable progress window covers discovery and copying
for the entire payload, including the `MODULES` folder. A failed or cancelled
copy stays on Location. Success opens Finished and enables the text-mode
`atexit` command hint. The copy set is `FINDER.EXE`, `FINDUI.EXE`, `CWSDPMI.EXE`, `HELP.ZIP`, the
required `MODULES` folder, and optional
`README.TXT` and `CACERT.PEM`; `FINDER.INI` and `DESKTOP` are not copied. `README.TXT` stays in
the installation folder. `make test-install`
checks both filesystem rules and wizard events without starting graphics.

Installer switches are case-insensitive. `/?`, `/help`, `--help`, and
`-h` print usage before logging, filesystem setup, and video setup.
`/d directory` skips the wizard and opens the same progress window and Finished.
The destination is a folder on a hard disk with an existing parent. The
installer creates it if needed. It prompts before copying into an existing
folder unless `/y` is present. `/noui` requires `/d` and `/y`, keeps
the current text mode, prints one console line per file as it is copied,
and reports success or failure with exit status 0 or 1. Both routes use
the wizard's copy set and leave the destination's settings and desktop files
in place. `/debug-redraw`, `/perf`,
and `/mem` enable Finder's graphical diagnostics in the installer. F12
forces a full redraw with redraw diagnostics on. F11 and F10 toggle
the performance and memory meters when their matching startup switches
are supplied. `/log` works in either mode.

## Testing strategy

No CI YAML is added in the design pass. Plan:

1. **Linux X11 smoke (Step 1–4).** `make bootstrap linux run-linux`. Manual: menus, windows, sandbox copy under `dosroot/`.
2. **DOSBox VGA smoke.** `make dos run-dosbox`. Confirm 640×480 16-color, mouse, no “no DPMI” error. On a FreeDOS VM, confirm `CWSDPMI.EXE` beside `FINDER.EXE`.
3. **File-op tests on a fixture tree.** `tests/fixtures/tree/` with known files (including a small text file, an empty folder, a nested folder, a read-only file, a 100 KiB binary with a NUL). Host-side: `make test-fs` builds `tests/fs_test.c` **without** MGRX, linking `src/fs/*.c` + `plat_linux.c` + `plat_common.c` (no `plat_clip.c`). Asserts copy/move/delete, empty-dir copy, cancel-does-not-unlink-completed-dest (if simulated), and sandbox reject of `../..`. `plat_init` realpath of the test sandbox is part of the assertions.
4. **Editor tests.** Load a CRLF text file, dirty, save, compare bytes (CRLF preserved). Reject a file containing a NUL in the first 512.
5. **Manual visual diff.** Screenshot Linux X11 640×480 and compare to `docs/references/ui/` (not pixel-identical because of font, but chrome geometry must match the metrics table).
6. **Negative tests.** No mouse (`GrMouseDetect` stub if we can); too-large file; copy into self; copy with Cancel mid-way; Linux path `dosroot/C/../../etc/passwd` must fail sandbox.

---

## Alternatives Considered

### 1. Native DJGPP-in-DOSBox compile vs Linux cross

| | Linux cross (`i586-pc-msdosdjgpp-gcc`) | Native DJGPP inside DOSBox/FreeDOS |
| --- | --- | --- |
| Speed | host cores, seconds | 386-era, minutes–hours |
| Repeatability | pinned tarball | requires a full DJGPP install on a DOS volume |
| MGRX `makefile.dj2` | **not Unix-friendly**; we write an overlay | works as upstream intended |
| Decision | **Linux cross is default** | keep native-DOS compile as an undocumented last resort |

MGRX 1.5.1 `makedefs.grx` has **no** `CROSS_PLATFORM` / `HAVE_UNIX_TOOLS` (those knobs existed in GRX 2.4.x). `makefile.dj2` still says “Make sure your shell is command.com!” Verified against https://github.com/malfer/mgrx/blob/master/src/makefile.dj2 and `makedefs.grx`. The overlay is therefore mandatory; setting old GRX variables is a no-op.

Building gcc from source in-tree was rejected as the default (hours, extra deps). Prebuilt `andrewwutw/build-djgpp` v3.4 / gcc 12.2.0 is the path.

### 2. GrGUI vs custom finderui

GrGUI (`GUIInit`, `GUIContextCreate`, EGA color widgets) is the MGRX mini-GUI. It looks like a 1990s PC toolkit, not System 6. Implementing Finder chrome on top of GrGUI would fight its look constantly. **Custom finderui on primitives** is more code but is the actual product. `INCLUDE_GRGUI=n` also shrinks `libmgrx.a`.

### 3. Allegro / SVGAlib / direct VESA vs MGRX

The user chose MGRX. It is still the right choice:

- Written **for DJGPP** originally (GRX by Csaba Biegl); MGRX still first-class DOS VGA/VESA.
- Same API on Linux X11 — unique among hobby DOS graphics libs.
- 1-bit / 16-color primitives and `GrBitmap` 8-wide patterns match Mac chrome.
- Input API (`GrEvent`) unifies mouse/key/X11.
- Allegro 4 is heavier and less 16-color-Mac-friendly; SVGAlib is Linux-only; raw VESA would duplicate a driver MGRX already has.

### 4. Immediate full-frame redraw vs dirty rects

The screen still has one off-screen `GrContext`. `ui_frame` paints and blits only the damaged rectangles, clipped so the rest of the backbuffer stays. Overlaps are unioned, and a large or overflowed list becomes one full-screen update. The backbuffer stays so a partial paint does not flicker. Per-window buffers remain a separate optimization.

### 5. 1-bit vs 16-color VGA

True 1-bit (`nc=2`, 640×480×2) is the Mac’s native look but is **not** a standard VGA BIOS mode (mode 12h is 16-color). It usually needs VESA. 16-color VGA is everywhere. We paint B/W + dither into a 16-color mode. Direct-color VESA (64K/16M) is rejected for v1 (driver variance, more RAM per backbuffer).

### 6. Separate editor EXE vs in-process

A TeachText-style second EXE would match classic Mac app switching but costs a second DPMI image, a second copy of MGRX, and IPC for “open this file”. **In-process** with a swapping menu bar matches `Text Editor Or Viewer.png` closely enough and stays in one 4 MB box.

### 7. Vendor tarball in git vs pin-fetch to gitignore

The user asked for a compile that is “self contained in the project.” Two readings:

| | Commit `mgrx151.tar.gz` (+ maybe DJGPP) | Fetch into gitignored trees (chosen) |
| --- | --- | --- |
| Clone-offline | yes | no, first `make bootstrap` needs network |
| Repo size | +4 MB MGRX; +77 MB DJGPP is unreasonable | small |
| Pin authority | git blob | `scripts/pins.txt` SHA-256 (now filled) |
| License | still need attribution | same |

**Decision: pin-fetch.** Self-contained means “no system-wide DJGPP/MGRX install,” not “every binary in git.” Optional: a developer may drop already-downloaded tarballs into `third_party/` / `tools/` and skip the HTTP step if checksums match. Committing the 77 MB DJGPP tarball is rejected.

---

## Security & Privacy Considerations

Local file management works offline. FTP profiles default to explicit TLS
with certificate and hostname verification on DOS and Linux. New and Edit
allow selecting a local PEM file as the trust store for one profile or
opting out of certificate and hostname verification while still requiring
TLS. They also allow plain FTP, which sends credentials and data in
cleartext. Saved connection profiles keep usernames, and passwords stay in memory for
the life of a connection. See [Connections](../assets/help/connections.md).

Threats:

| ID | Severity | Threat | Mitigation |
| --- | --- | --- | --- |
| S1 | **High** (Linux host) | Linux build deletes or overwrites host files (`rm -rf /`, copy over `~/.ssh`) | All ops rooted at `./dosroot/`; `realpath` prefix check; reject `..` and symlinks that escape; no `$HOME` mapping in v1 |
| S2 | **High** (DOS) | Recursive delete of the wrong volume | Confirm dialog names the item; no “Erase Disk” in v1; selection required |
| S3 | Medium | Path traversal in copy dest (`..\..\WINDOWS`) | Join + canonicalize before every op; component validation rejects separators, colon, glob and control characters |
| S4 | Medium | Overwrite of existing files | Confirm per name |
| S5 | Low | Running `.EXE` from the Finder | Confirm before launch; unload the UI, wait for a key after exit, restore saved windows |
| S6 | Low | Progress Cancel ignored → user thinks they aborted a delete | Cancel is checked every chunk; delete is depth-first but still checks between entries |
| S7 | Info | About box memory numbers leak nothing sensitive | OK |

There is no authentication. DOS has no permissions beyond FAT readonly. We honor readonly attributes and Confirm before clearing them.

Clipboard on Linux X11 may copy editor text to the **host** clipboard (MGRX behavior). That is acceptable for a demo; do not put sandbox file paths into the X clipboard except as the user Copied.

---

## Observability

No syslog on DOS.

- Finder and the installer log only with `--log` (case insensitive; DOS also accepts `/log`). Help exits before opening the file. This is a session option, with no INI key.
- `plat_log_open` replaces `FINDER.LOG` or `INSTALL.LOG` in `plat_install_dir` before platform initialization. Linux maps that logical directory into its DOS sandbox, including before `plat_init`. An open failure prints one line on Linux and boot continues without an alert.
- Shared calls in `plat_common.c` prefix each line with elapsed milliseconds from `plat_msec` (`gettimeofday` on Linux, `uclock` on DOS). Timed calls include duration. Each line is flushed to preserve startup diagnostics; Linux also mirrors it to stderr. Logging preserves `errno` and does nothing when disabled.
- Record startup stages, requested/actual video modes and fallbacks, folder listings, copy/move/delete results (with written bytes where known and numeric errors plus text), document/picture/zip opens, file searches (location, hit count, and error; not the search text or file contents), Settings mode changes and restoration, installer sources/disks/results, and Quit. Do not log file contents, mouse moves, key repeats, or paints.
- A picture load logs allocated kilobytes from `plat_mem_info` through `pic_log_used_kb`. Raster decoders log source, composite and color mapping steps. JPEG streams from the file and logs backing file sizes, decoded dimensions and scale, screen buffer allocation and decoder release. Before allocating coefficient arrays, `picture jpeg budget` logs installed RAM, Finder allocation and the resulting limit in KiB. The limit leaves 1 MiB outside the estimate and floors at zero. A `picture jpeg region` entry records the scale, dimensions and screen bytes of the first visible rectangle at each scale change. Picture Viewer retains one baseline or progressive JPEG coefficient session, including at full zoom. It releases that session on eviction, decoder failure, display reset or close. Replacing a picture logs `picture release previous` after those pixels are freed and before the next load. A failed or cancelled replacement logs `picture restore previous` and loads that file again; that reload cannot be cancelled. The sample is the program's allocated total, the same figure as About and `--mem`. It is not read while logging is off. The on-screen memory meter is not copied into the log.
- No metrics daemon.
- Kyushiki logs memory before each HTTP request, when the response arrives,
  after releasing the response, and when its window closes. `used_kib` is
  Finder's allocated total. `direct_bytes` counts releasable DPMI blocks across
  Finder. `app_bytes` counts live allocations attributed to Kyushiki, including
  the current raster and any retained response buffer at the sample. The app
  module image unloads after the window-close sample.

---

## Rollout Plan

The four user steps **are** the rollout. No feature flags; each step is a git tag (`step1-hello`, `step2-ui`, `step3-fs`, `step4-editor`). Rollback = git revert of the step’s PRs. Linux and DOS must both work at the end of Step 1 so later steps cannot “forget” DOS.

### Step 1 acceptance

- [ ] `scripts/pins.txt` has URL, size, MD5, **and SHA-256** for MGRX, DJGPP, and CWSDPMI (values in this design).
- [ ] `make bootstrap` on a clean tree, no system DJGPP, fetches and builds `libmgrxX.a`.
- [ ] `make bootstrap-djgpp` produces `libmgrx.a` and `CWSDPMI.EXE`; `i586-pc-msdosdjgpp-gcc -dumpversion` is 12.2.0.
- [ ] `make dos` produces `FINDER.EXE`.
- [ ] DOSBox `run-dosbox.sh` mounts `dosroot/C` as `C:` and runs `FINDER.EXE`.
- [ ] `INCLUDE_GRGUI=n`, no jpeg/png/zlib link errors.

### Step 2 acceptance

Step 2 is **chrome**, not a live filesystem. Dummy/static content is enough.

- [ ] Menu bar: **12×12 DF monogram**, File, Edit, View, Special; File pulldown uses v1 command table (disabled Print dotted). Item list may differ from `Menu.png` (Key Decision 22). View menu separates Icon view and List view from Name, Size, Kind, and Date sorting.
- [ ] Alert and Confirm can be invoked (stub menu items or a debug key) and match dialog metrics.
- [ ] Desktop dither + right-column icons with labels; selected icon inverts icon + label.
- [ ] One **dummy** folder window: close, striped title, info strip, static icon cells, both scrollbars (thumb formula), grow box. Need not list a real directory.
- [ ] Second window behind: inactive title (no stripes); overlapping, not tiling.
- [ ] Ctrl+W/Q mapped; Alt opens menus; Ctrl+letter still works while a menu is open.
- [ ] Looks like the reference PNGs at the metrics table, not like GrGUI.

### Step 3 acceptance

Step 3 is **live `FolderModel`**.

- [ ] Double-click System Tools / volume opens a **real** directory listing from `dosroot/C` (Linux) which is the same tree as DOS `C:\` under DOSBox.
- [ ] New Folder asks for a name; that folder appears and survives refresh.
- [ ] Folder **list view**: columns Name/Size/Kind/Date, header sort, per-window mode default icon; View menu switches.
- [ ] Keyboard icon walking: arrows move selection on desktop and front folder; Enter opens; Esc clears; no type-to-select.
- [ ] Multi-select, icon drag-and-drop (4 px threshold, move-vs-copy rule), Copy To… / Move To…, Delete, Progress with working Cancel (leaves completed dest, unlinks partial file).
- [ ] Overwrite Confirm; Esc aborts the whole op; errors via Alert.
- [ ] Linux: attempting to copy to `../../` fails closed; `make test-fs` passes.

### Step 4 acceptance

- [ ] Double-click Welcome! opens a document window with File+Edit menu bar. Fixture is original ≤52-col CRLF text, not Infinite Macintosh copy. Default window 440×280.
- [ ] Mouse click-to-caret, drag-to-select; scroll; type; Save As via SFPutFile homage; reload.
- [ ] Binary file with NUL → Alert, not a corrupted editor.
- [ ] About DOS Finder shows DPMI or host memory numbers, no Apple copyright.

---

## License notes

- **MGRX / GRX:** `copying.grx` — library is **LGPL** with a **DOS-only** binary exception if documentation (a) says MGRX is used and (b) tells the user how to obtain it (https://www.fgrim.com/mgrx/). Fonts: mostly MIT/X11 (`copying.mit`); `pc`/`px` families unrestricted; Terminus-derived `tmgrx*` are OFL. We ship MGRX as a **fetched tarball**, not as a silent static blob without attribution. README and License and Attribution name MGRX.
- **DJGPP gcc/binutils:** GPL. We distribute the **prebuilt cross** only inside a gitignored `tools/` tree on the developer’s machine, not as a product artifact. The DOS **binary** we ship (`FINDER.EXE`) is an application linked against DJGPP libc (GPL with the well-known DJGPP linking exception / stub — follow DJGPP `COPYING.DJ`).
- **CWSDPMI r7:** GPL-2 with a binary-redistribution exception if `CWSDPMI.EXE` is unmodified (except `CWSPARAM`) and the user is told they can get source. Primary zip: Delorie `csdpmi7b.zip`; source: `csdpmi7s.zip`. Second mirror: ibiblio FreeDOS `cwsdpmi` tree. Author page https://sandmann.dotster.com/cwsdpmi/ is a fallback index (do not pin a zip path there). Bundle the unmodified EXE; mention it in README.
- **Apple:** Screenshots in `docs/references/ui/` are **visual references only**, not redistributable product art. Do not copy Apple ROM icons (`ICN#`), Chicago/Geneva/Monaco bitmaps, or the Apple logo trademark. Draw original icons (`gfx/icons/`, 16-color VGA). Do not name the product “Macintosh Finder” or “Mac OS”. Homage chrome (striped title bars, checkerboard desktop) is a look-and-feel recreation, not a license to use Apple marks.
- **Our code:** MIT. Static LGPL MGRX still requires naming MGRX and (on Linux) relink materials; the DOS binary exception still applies. Libraries are not relicensed.
- **kuba--/zip v0.3.15:** MIT. Vendored as `third_party/zip/zip.h`, `zip.c`, and `LICENSE.txt`. **miniz 3.1.2** (public domain) is the `miniz.h` in that directory. Name both in the README. Do not relicense them.
- **libtiff 4.7.2:** the libtiff license (Sam Leffler and Silicon Graphics). Vendored under `third_party/libtiff`. The notice is `LICENSE.md` there, including the LZW Berkeley notice. Deflate uses the miniz already vendored for zip. Do not relicense libtiff. Name it in the README.
- **libcpuid 0.8.2:** BSD, copyright 2008 Veselin Georgiev. Vendored under `third_party/libcpuid`. The notice is `COPYING` there. Finder compiles the x86 identify sources only. Do not relicense libcpuid. Name it in the README.

---

## Risks

| ID | Severity | Risk | Mitigation |
| --- | --- | --- | --- |
| R1 | **High** | MGRX `makefile.dj2` is DOS-native; naive `make -f makefile.dj2` on Linux fails | Unix overlay **parses** `makefile.dj2` + `stdobjs.mak`; skip UTILP/depend.dj2 |
| R2 | **High** | VESA-only modes; X11 4 bpp unavailable | Fallback 4→8→32→24→16 bpp at 640×480; `GrSetDriver("stdvga")` **DOS only** |
| R3 | Medium | FAT 8.3 truncates “Utilities Folder” → `UTILIT~1` ugly labels | Store and display LFN when `_use_lfn(path)`; fixture names are 8.3 (`SYSTOOLS`, `README.TXT`) |
| R4 | Medium | No mouse on real DOS | `GrMouseDetect`; Alt menus; Alert once |
| R5 | Medium | “Load error: no DPMI” on FreeDOS | Bundle `CWSDPMI.EXE`; document it |
| R6 | Medium | `_dos_getdiskfree` on empty A: throws “insert disk” | Do not probe A:/B: at startup; use equipment word and DOS IOCTL 4409h |
| R7 | Medium | DPMI memory numbers lie (CWSDPMI pages on touch; `free` does not return to DPMI) | About physical is installed RAM from INT 15h AX=E801h; program allocation counts initial program/heap plus independent DPMI blocks; virtual totals use 050Bh and missing totals display Unavailable |
| R8 | Medium | Chicago font copyright | Built-in PC8x14; original homage font only if newly drawn |
| R9 | Low | MGRX LGPL compliance forgotten at ship | MGRX notice and download link in README and the distributed LICENSE |
| R10 | Low | Apple look-and-feel complaint | Homage, original assets, no marks in About; not a Mac emulator |
| R11 | Low | X11 window is 640×480 **inside** WM decorations, not full-screen | Accept; do not enable `rszwin` in v1 |
| R12 | Low | Blit cost on a real 386-40 | Dirty rects copy only changed regions; a full invalidate still copies the 16-color frame; DOSBox `cycles=max` is the dev target |
| R13 | Low | DJGPP prebuilt tarball disappears or glibc mismatch | pinned SHA-256; `-dumpversion` smoke; optional from-source script; host is Linux x86_64 Debian/Ubuntu |
| R15 | Medium | Busy-loop using `GrEventWait` “timeout” that does not exist | Progress pump is `GrEventRead` + `GrEventCheck` only |
| R14 | Info | `GrEventRead` busy-loop | `GrEventWait` when idle |

---

## Open Questions

User decisions 2026-08-28 locked name, Trash, list view, font timing, keyboard walking, and the DF monogram (see Key Decisions 10, 16, 25–28).

The only remaining placeholder:

1. **About credits names.** Product is **DOS Finder**. The About window does not print a credits line. Human names remain TBD.

---

## References

- User request: `docs/Description.md`
- Visual spec: `docs/references/ui/{Desktop,Files Window,Multiple Files Window,Menu,About Dialog,Alert Dialog,Confirm Dialog,Open Dialog,Save dialog,Text Editor Or Viewer}.png`
- MGRX: https://www.fgrim.com/mgrx/ — v1.5.1 tarball https://www.fgrim.com/mgrx/zfiles/mgrx151.tar.gz (size 4295383, MD5 `c98a6b3b6e648c23742499f33236a4c9`, SHA-256 `a2f8bf43abd2b3194172feb6f1d5ce4dc9a5f9049267f2540532aaa07f2877e4`)
- MGRX Programmer’s Manual: https://www.fgrim.com/mgrx/mgrxpm.htm
- GrGUI guide (not used): https://www.fgrim.com/mgrx/grguipm.htm
- MGRX GitHub: https://github.com/malfer/mgrx — `makedefs.grx`, `copying.grx`, `makefile.x11`, `makefile.dj2`
- DJGPP: https://www.delorie.com/djgpp/
- DJGPP libc: `_dos_getdrive`, `_dos_setdrive`, `_dos_getdiskfree`, `findfirst`, `opendir`, `_use_lfn`, `_get_volume_info`, `_go32_dpmi_remaining_physical_memory` — https://www.delorie.com/djgpp/doc/libc/
- DJGPP FAQ 15.2 (memory accounting): https://www.delorie.com/djgpp/v2faq/faq15_2.html
- Linux→DJGPP prebuilt: https://github.com/andrewwutw/build-djgpp/releases/download/v3.4/djgpp-linux64-gcc1220.tar.bz2 (size 80596981, MD5 `1f6e2178fc1e04713bacca256aa36439`, SHA-256 `8464f17017d6ab1b2bb2df4ed82357b5bf692e6e2b7fee37e315638f3d505f00`; unpacks `djgpp/bin/i586-pc-msdosdjgpp-gcc`)
- Optional from-source: https://github.com/andrewwutw/build-djgpp , https://github.com/jwt27/build-gcc
- CWSDPMI r7: https://www.delorie.com/pub/djgpp/current/v2misc/csdpmi7b.zip (size 71339, MD5 `6e9c8a7c396454031abdf586fa55b70f`, SHA-256 `deacda0488e1cdd7c4a9f32fab45662b34c0ed6b2d7d4d13bc07041b62004a8c`). Mirror: https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/system/cwsdpmi/ . Author index: https://sandmann.dotster.com/cwsdpmi/
- GrxFntConv (later fonts): https://github.com/SuperIlu/GrxFntConv

---

## PR Plan

Incremental, independently reviewable PRs mapped onto Steps 1–4. No PR dumps the entire toolkit. Each PR must keep `make linux` and `make dos` green.

### PR1 — Bootstrap Linux MGRX

- **Title:** Bootstrap pinned MGRX 1.5.1
- **Files/components:** `Makefile`, `.gitignore`, `scripts/{pins.txt,fetch.sh,fetch-mgrx.sh,patch-mgrx.sh,build-mgrx-x11.sh,bootstrap.sh}`, `patches/mgrx-1.5.1-makedefs.env`, `third_party/README`, `src/app/main.c`, `src/app/types.h`, `LICENSE`, `README.md`
- **Depends on:** none
- **Description:** `pins.txt` **must** contain the SHA-256s in this design. Fetch/verify `mgrx151.tar.gz`, apply `INCLUDE_GRGUI=n` and JPEG/PNG/zlib off, and `make -f makefile.x11`. Step 1 Linux checklist.

### PR2 — DJGPP cross + DOSBox FINDER.EXE

- **Title:** Pin DJGPP gcc 12.2 cross and CWSDPMI
- **Files/components:** `scripts/{fetch-djgpp.sh,fetch-cwsdpmi.sh,build-mgrx-djgpp.sh,run-dosbox.sh}`, `dosbox/finder.conf`, `Makefile` `bootstrap-djgpp` / `run-dosbox`
- **Depends on:** PR1
- **Description:** Overlay **parses** `makefile.dj2` + `stdobjs.mak` (full `DJ_O`, omit GrGUI/UTILP/depend.dj2). Smoke `-dumpversion`. `run-dosbox.sh` mounts `dosroot/C` as `C:`. Step 1 DOS checklist.

### PR3 — finderui core (backbuffer, event loop, patterns, fonts)

- **Title:** finderui core: backbuffer, event pump, Mac patterns
- **Files/components:** `src/ui/{finderui.h,ui_metrics.h,ui_core.c,ui_draw.c}`, `src/res/patterns.c`, `src/app/app.c`, `src/platform/{plat.h,plat_common.c,plat_linux.c,plat_dos.c}` stubs (no clip yet), `main.c` Finder event loop
- **Depends on:** PR1, PR2
- **Description:** `GrCreateContext` backbuffer, `GrEventWait` when idle, desktop dither, `GrFont_PC8x14`, `GREV_WMEND` / `GREV_EXPOSE`. Paint only `GrBlack()`/`GrWhite()`. `make linux` / `make dos` exist.

### PR4 — Alert, Confirm, and push buttons

- **Title:** finderui Alert/Confirm dialogs
- **Files/components:** `src/ui/{ui_control.c,ui_dialog.c}`, dialog metrics, `plat_beep`
- **Depends on:** PR3
- **Description:** Modal stack, double-line frame, default-button ring, Esc/Enter, outside-click beep. No Progress yet. Needed before menus/windows Alert “not implemented” / “too many windows.”

### PR5 — Menu bar + pulldowns

- **Title:** System 6 menu bar and File pulldown
- **Files/components:** `src/ui/ui_menu.c`, `src/app/menus.c`, `src/res/glyphs.c`
- **Depends on:** PR4
- **Description:** Metrics, invert-on-open, drop shadow, disabled Print, Ctrl shortcuts (work while open), Alt tracking. Stub commands call Alert from PR4. Chrome match to `Menu.png`; item list follows Key Decision 22.

### PR6 — Window chrome + dragging + scrollbars + grow/close/zoom

- **Title:** Overlapping window manager with System 6 chrome
- **Files/components:** `src/ui/{ui_window.c,ui_scroll.c}`, `src/ui/ui_cursor.c` (optional)
- **Depends on:** PR4
- **Description:** Striped vs inactive title, close box, zoom box, grow box, thumb formula, dummy white content. 33rd window / 17th folder → Alert. Drag/resize with `GREV_MMOVE`. Zoom fills the screen below the menu bar with a 2 px margin; click again restores.

### PR7 — Desktop icons

- **Title:** Desktop icon layer
- **Files/components:** `src/ui/ui_icon.c`, `src/res/icons.c`, `src/app/desktop.c`
- **Depends on:** PR3
- **Description:** Original 32×32 1-bit icons + masks, right-column layout, invert-on-select, double-click stub. Visual match to `Desktop.png`. Drag-and-drop tracking can land as a no-op drop until PR12. **Step 2 acceptance** is PR4–PR7 plus a dummy folder window (PR6 content + static icons).

### PR8 — Folder model + directory window icon view

- **Title:** FolderModel and icon-view folder windows
- **Files/components:** `src/fs/{fs.h,volume.c,folder.c,path.c}`, live `plat_*` listing, `dosroot/C/{WELCOME.TXT,SYSTOOLS/}`, `tests/fs_test.c` listing/sandbox tests
- **Depends on:** PR6, PR7
- **Description:** Linux sandbox `realpath` at init + DOS `getmntent`. Opening a disk/folder icon lists a real directory. Info strip, icon grid, 2048-entry cap, 8-folder-window cap. Dummy Step 2 window becomes live here (Step 3 start). View mode field defaults to icon.

### PR9 — Folder list view

- **Title:** List view (Name / Size / Kind / Date)
- **Files/components:** folder list drawing + header hit-test, View menu enablement, `FolderView.view/sort/sort_dir`, 16×16 list icons
- **Depends on:** PR8, PR5
- **Description:** Per-window list view as specified in § List view. Click headers to sort. The View menu chooses the layout and sort separately. Default remains icon view. No list-view marquee. Step 3 list-view acceptance.

### PR10 — Keyboard icon walking

- **Title:** Arrow-key selection on desktop and folder windows
- **Files/components:** `src/app` / folder view / `desktop.c` key path; no type-to-select
- **Depends on:** PR7, PR8, PR9
- **Description:** § Keyboard icon walking. Arrows move selection (Shift extends); Enter/Ctrl+O opens; Esc clears. Works in icon and list view. Editor still owns keys when a document is frontmost.

### PR11 — Multi-select + New Folder + Open (selected folder only)

- **Title:** Selection, New Folder, Open selected
- **Files/components:** folder view events, `src/fs/ops.c` (`mkdir` only), menu enablement
- **Depends on:** PR8, PR5, PR9
- **Description:** Click / shift-click / marquee (icon view). Ctrl+N `NEWFOLDR` algorithm. **Open selected folder or volume only** — no SFGetFile yet; Open with empty selection Alerts “Select a folder to open.” Document double-click still opens folders. Document-file double-click Alerts “Not a folder” until PR14.

### PR12 — Copy / move / delete + progress + drag-and-drop

- **Title:** Recursive copy, move, delete with progress and icon drag
- **Files/components:** `src/fs/{ops.c,progress.c,error.c}`, Progress UI in `ui_dialog.c`, `UI_TRACK_DRAG_ICON`, `make test-fs` full ops
- **Depends on:** PR11, PR4
- **Description:** Determinate progress (`GrEventRead` pump), working Cancel policy, overwrite Confirm (Esc aborts all), errno Alerts, drag drop-targets, Copy To… / Move To… **temporarily** as “drop on the front folder window” if picker is not ready — **prefer** landing choose-folder on PR13. Step 3 acceptance except picker-based Copy To.

### PR13 — Open/Save dialogs

- **Title:** SFGetFile / SFPutFile homage dialogs
- **Files/components:** `UiFilePicker`, directory-parent button (click = `..`), Drive cycle with current-drive label
- **Depends on:** PR8, PR4, PR6
- **Description:** Visual match to `Open Dialog.png` / `Save dialog.png` except the accepted parent-button delta. File → Open with no selection uses this. Copy To… / Move To… use choose-folder mode. Completes Step 3.

### PR14 — Text viewer

- **Title:** In-process text viewer
- **Files/components:** `src/editor/{editor.h,editor.c,buffer.c,fileio.c}` (read-only), original `WELCOME.TXT`
- **Depends on:** PR6, PR13
- **Description:** Document window, wrap off, mouse caret/selection, both scrollbars, CRLF load, binary sniff, size cap, 8-bit encoding. Menu bar swaps to File+Edit.

### PR15 — Text editor + save + About dialog

- **Title:** Editor typing/save and About DOS Finder
- **Files/components:** editor keys + `plat_clip.c`, Save/Save As/Revert/dirty Confirm, `src/app/about.c`
- **Depends on:** PR14
- **Description:** Typing, clipboard, always-CRLF save. About box with real DPMI/host stats, no Apple marks; credits TBD. Step 4 acceptance. Tag `v1`.

**Suggested follow-ups (not v1):** Chicago-like original `.fnt`; ancestor path popup; Yes-to-all overwrite; run EXE with Confirm. Optional VESA 800×600 / 1024×768, live desktop (KD 29), a real Trash directory, XOR-outline window drag, I-beam / custom cursors, and type-to-select are implemented post-v1.
