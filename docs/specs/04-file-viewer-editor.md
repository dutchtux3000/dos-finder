# Step 4 — File viewer / editor

In-process text viewer then editor, matching `Text Editor Or Viewer.png`. Open/Save dialogs. About DOS Finder with real memory stats.

Contract: [DESIGN.md](../DESIGN.md) § Editor. PRs: [BUILD-PLAN.md](../BUILD-PLAN.md) **PR14–PR15** (Open/Save dialogs are PR13 in Step 3). Encoding/wrap: Key Decisions 12 and 23. When a document is frontmost, icon-walking keys are **off** (editor handles arrows).

## In-process

Not a second EXE. When a document window is frontmost the menu bar is **File + Edit** only; folder/desktop frontmost restores File/Edit/View/Special.

## Window and wrap

- Default outer size **440×280**. Content width 422 px = **52** columns of `PC8x14`.
- Wrap **off**. Horizontal scrollbar is real chrome; idle track (no thumb) when lines fit.
- Both scrollbars always drawn (inactive = white track, no thumb).
- Zoom box on the title bar (same as folder windows): click to fill the screen below the menu bar with a 2 px margin; click again to restore the previous size.

## Fixture `dosroot/C/WELCOME.TXT`

- **Original** project copy. Do **not** ship the Infinite Macintosh paragraph visible in `Text Editor Or Viewer.png` (copyright).
- Hard-wrapped **≤52 columns**, **CRLF**.
- Design’s boxed text (already ≤51 characters) is the normative content.

```
Welcome to DOS Finder!

A 32-bit DPMI file manager for DOS, with a
desktop inspired by classic Macintosh System 6.

Tips
- This file lives on volume C: (Linux: dosroot/C).
- Drag icons onto folders to move or copy them.
- Use Ctrl as Command. Alt opens the menus.
- Save writes CRLF so the file round-trips to DOS.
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
- I-beam cursor over document content (`gfx/cursors/textcursor.png`, hot 4,9). Arrow elsewhere; wait cursor during Progress.
- Keys: arrows, Home/End, PageUp/Down, Backspace, Delete, Enter (LF stored). Tab → 4 spaces.
- **Encoding:** CP437 / `GR_BYTE_TEXT`. Insert `0x20–0x7E`; ignore most C0 except Tab/Enter; drop UTF-8 multi-byte keys on Linux; store single-byte `0x80–0xFF`.
- Clipboard: `plat_clip.h` / `plat_clip.c` (MGRX API; X11 `GREV_CBREPLY` wait). Not linked into `test-fs`.
- Read-only if not writable. No hex editor.

## About

Modeless `UiWindow` (`UI_WK_DIALOG`). Title **“About DOS Finder”**. Close box; no scrollbars, grow box, or zoom box. A second About command raises the existing window. Single column: 32×32 icon at the top left, normal PC8x14 “DOS Finder version 1.0.0” to its right, then PC8x8 lines (file-window header face): “DOS Finder contributors”, “Graphics: MGRX (mgrx.fgrim.com)”, the live mode (`640 x 480 4-bit (16 colors)` / `800 x 600 8-bit (256 colors)` / `… 32-bit`), and Used / Free / Total memory on the file-size scale (`1.12 MB`, `46.97 GB`) from `plat_mem_info()` (approximate; DJGPP FAQ 15.2). **No** memory bars, “32-bit DPMI” line, Apple copyright, “Macintosh”, or “Finder 6.1”. Credits: **TBD** (print “DOS Finder contributors” until named). Must mention MGRX (https://www.fgrim.com/mgrx/). Menu bar uses the DF monogram, not a fruit.

## Acceptance

- [ ] Double-click Welcome! opens a 440×280 document window with File+Edit menu bar. Fixture is original ≤52-col CRLF, not Infinite Macintosh copy.
- [ ] Mouse click-to-caret, drag-to-select; scroll; type; Save As via SFPutFile homage; reload (CRLF preserved).
- [ ] Binary file with NUL → Alert, not a corrupted editor.
- [ ] About DOS Finder shows DPMI or host memory numbers, no Apple copyright.
