# DOS Finder — post-v1 TODO

Steps 1–4 (PR1–PR15) are implemented. This file is the backlog after v1.
Authoritative look: [docs/references/ui/](docs/references/ui/). Metrics:
[docs/UI-SPEC.md](docs/UI-SPEC.md). Follow-ups listed in
[docs/DESIGN.md](docs/DESIGN.md) and [docs/BUILD-PLAN.md](docs/BUILD-PLAN.md).

Homage is chrome and metrics. Do **not** copy Apple ROM fonts, `ICN#` icons,
or trademarks. Keep the DF monogram (not a fruit) and original icons.

## Visual fidelity

- [ ] **Match the UI to the screenshot references.** Walk every PNG in
      `docs/references/ui/` against a live `make linux` / `make dos` frame
      and close the gaps in chrome, spacing, and widget drawing (not
      item-for-item File menu contents — that delta is Key Decision 22).
      At least:
      - `Desktop.png` — dither, 20 px menu bar, right-column icons, Trash
        at the bottom, label wrapping
      - `Files Window.png` / `Multiple Files Window.png` — striped vs
        inactive title, close box, zoom box, info strip, icon grid, scroll
        arrows, grow box overlapping both bars
      - `Menu.png` — pulldown border, 2 px shadow, inverted title, dotted
        disabled items, Command-key column
      - `Alert Dialog.png` / `Confirm Dialog.png` — double-line frame,
        left icon, rounded buttons, default-button ring
      - `Open Dialog.png` / `Save dialog.png` — list + Eject/Drive/Open
        (or Save)/Cancel column, name field on Save
      - `About Dialog.png` — historical reference; shipping About is a
        single column (icon, version, credits, MGRX, mode, memory)
      - `Text Editor Or Viewer.png` — 440×280 document chrome, File+Edit
        while the editor is frontmost, both scrollbars always drawn

## Rendering

- [ ] **Dirty-rect updates instead of a full-frame blit.** v1 redraws
      the whole 640×480 backbuffer and `GrBitBlt`s it to the screen on
      every dirty frame (`ui_frame`). Only invalidate and blit the
      regions that actually changed (moved window, caret, menu, dialog,
      icon invert). Keep the off-screen context if it still helps with
      flicker, but do not composite the entire desktop + all windows
      when a small rect is enough. Overlapping windows, drop shadows,
      and pulldowns must still clip correctly.

- [ ] **Speed up screen rendering with per-window buffers.** Give every
      window its own buffer, used to render that window, and a flag
      that says whether the window needs to be redrawn. Extend the same
      idea to the menu and to other elements that hover over the
      screen. When a draw is needed, render only the dirty buffers,
      then copy only the changed parts of the backbuffer to the screen.

## Features (from the v1 follow-up list)

- [x] **Boot screen with status.** Show a startup screen after graphics
      mode is up, with a short status line for each step (set video
      mode, sandbox/volumes, load icons and cursors, scan Desktop
      folder, build the desktop). Stay on that screen until the Finder
      is ready to draw the desktop, then dismiss it. Keep it 1-bit
      homage chrome (no Apple marks).

- [x] **Live desktop: drives plus a Desktop folder.** Show every present
      volume as a disk icon (not only hardcoded `C:` / `D:`). Let the
      user put files and folders on the desktop; those items come from a
      `DESKTOP` directory in the Finder installation folder (the
      directory that contains `FINDER.EXE`, e.g. `C:\DESKTOP` next to
      the binary). Dropping onto empty desktop copies or moves into that
      folder; removing a desktop icon deletes or moves the file there.
      Refresh the icon list when the folder or volume set changes. Keep
      Trash as chrome (until real Trash is implemented).

- [x] **Compile-time 16-color icons.** Mouse cursors stay as they are
      (`gfx/cursors/`, baked by `scripts/png2cursor.py`). Icons are
      32×32 16-color PNGs in `gfx/icons/` (exact VGA/EGA colors,
      transparent background). `scripts/png2icon.py` writes
      `build/gen/icons_data.h` and the program links that in. Nothing
      is loaded from disk at runtime. Replace a PNG and rebuild.
      List view uses `name_16.png` when that 16×16 file is present,
      otherwise a 2×2 reduction. Original art, not Apple `ICN#`.
      The DF monogram and command glyph stay in `glyphs.c`.

- [ ] **Chicago-like original `.fnt`.** Load an original proportional
      bitmap (MGRX `.fnt` via `GrLoadFont`). Do not dump Chicago from a
      ROM or a copyrighted font file. v1 stays on `PC8x14`.
- [ ] **Real Trash directory.** Put Away / Empty Trash; Trash is a folder
      on disk, not immediate delete-after-Confirm.
- [x] **I-beam cursor** in the editor (`GrMouseSetCursor`). Baked from
      `gfx/cursors/` at compile time with arrow and wait shapes.
- [ ] **Ancestor path popup** on the Open/Save directory control (replace
      the v1 parent-walk button accepted as a delta vs `Open Dialog.png`).
- [ ] **XOR-outline window drag.** v1 live-moves the window every frame.
- [x] **Yes to all / No to all** on overwrite Confirm during multi-item
      copy/move. Cancel still aborts the whole op. OK still replaces
      this name and asks again. **Yes to all** replaces this name and
      every later conflict without asking. **No to all** skips this name
      and every later conflict (leave the existing destination) and
      continues the rest of the copy/move. A single file stays
      Cancel / OK. A directory counts as multi-item, because names
      inside it can conflict one by one.
- [x] **Show Copy/Move progress immediately on drop.** `fs_copy` walks
      the whole tree (`scan_one`) to count files, folders, and bytes
      before `ui_progress_begin`, so dropping a large folder looks frozen
      until the scan finishes. Open the Copy/Move window right after
      drop, with a discovering status (files and folders found so far)
      while the tree is scanned, then switch to the existing determinate
      progress for the actual copy/move. Cancel should work during
      discovery too. Same pattern for Copy To… / Move To… (and Delete,
      which also scans before the dialog).
- [ ] **Truncate long paths in the Copy window.** Copy, Move, and Delete
      draw the current path on the progress window (`p->filename` in
      `ui_draw_progress`, `src/ui/ui_progress.c`) with `ui_text` and no
      width check. A long location runs past the 360 px window and
      paints over the frame. Fit the path to the text inset (`p->w - 24`)
      and truncate it from the middle, keeping the start of the location
      and the file name, with an ellipsis between them. A path that
      already fits stays unchanged.
- [ ] **Type-to-select** in folder windows and on the desktop.
- [ ] **Tab among windows.**
- [ ] **Run EXE / COM / BAT** from Open / double-click, with a Confirm
      before spawn.
- [x] **Optional VESA 800×600 and 1024×768** (keep 640×480 as the default).
      Command line `--800x600` / `--1024x768` (or `/800`, `/1024`);
      `FINDER_RES`; Finder Settings. Falls back to 640×480 if the mode fails.
- [x] **Finder settings window.** A modeless window to change Finder
      preferences, opened from the DF menu (Settings…, with About).
      Persist in an INI file next to `FINDER.EXE` (same installation
      folder as `DESKTOP/`; 8.3 name `FINDER.INI`). Load on boot before
      the first desktop paint so the saved mode and desktop look apply
      immediately. When this window exists, drop the Special menu
      resolution items (`640 x 480` / `800 x 600` / `1024 x 768`).
      Command line / `FINDER_RES` remain as session overrides. Cover
      at least:
      - Screen resolution and color depth (the live VESA sizes plus
        bpp; keep 640×480 as the default if the INI is missing or the
        mode fails).
      - Mouse speed.
      - Mouse double-click speed, with an on-window test (click the
        sample twice to see whether the current threshold counts as a
        double-click). v1 is a fixed 500 ms.
      - Desktop background color and pattern (replace the hardcoded
        50% dither in `patterns.c`). Preview in the window; apply to
        the desktop on OK/Apply.

### Settings window

- [ ] **Resolution and color-depth pulldowns.** Replace the Screen
      radio rows in Finder Settings with pulldowns like the folder
      control in the Open and Save dialogs. One pulldown lists the
      screen resolutions. One lists the color depths. Keep the same
      choices and the same fallback when a mode fails.
- [ ] **Square double-click test.** Make the Test control a square and
      place it next to the Speed and Double-click sliders. Clicking
      it twice still reports whether the draft threshold counts as a
      double-click.
- [ ] **Desktop preview square.** The background preview is a simple
      square of the chosen color and pattern. A small white bar across
      the top of the square stands in for the menu bar.

### Editor

- [ ] **Word wrap.** Add a word-wrap command on the Edit menu (editor
      menu bar). The choice is saved in `FINDER.INI` and restored on
      boot.
- [ ] **Move by word.** Ctrl+Left and Ctrl+Right move the caret to the
      previous or next word. Ctrl+Shift+Left and Ctrl+Shift+Right
      extend the selection by that word.

### Info window

- [x] **DOS file attributes.** Remove the Locked checkbox. Under the
      Modified label, add a group named "File attributes" with
      checkboxes for Read only, Hidden, System, and Archive. Each box
      reads and writes that DOS attribute on the item.

### UI chrome

- [x] **Scrollbar arrows keep scrolling.** While a scrollbar arrow is
      pressed, keep scrolling in that direction until the file or list
      reaches that end.
- [x] **Scrollbar button turns black.** While the scrollbar button is
      pressed, fill it black.
- [x] **Command glyph inverts with the row.** A selected menu item that
      shows the Ctrl icon inverts that icon with the rest of the row.
- [x] **Remove Put Away.** Drop the Put Away item from the File menu.
- [x] **Eject CD-ROM from Special.** Make Eject work for CD-ROM drives
      and move it from the File menu to the Special menu.
- [x] **Close and zoom boxes show pressed.** While the pointer is
      down inside the close box or the zoom box, replace that 11×11
      box with the glyph below (`#` black, `.` white). The zoom box
      drops its inner square for this glyph. Dragging outside restores
      the normal box. Releasing inside still closes or zooms.

      ```
      ###########
      #....#....#
      #.#..#..#.#
      #..#.#.#..#
      #.........#
      ####...####
      #.........#
      #..#.#.#..#
      #.#..#..#.#
      #....#....#
      ###########
      ```

      The border is the existing frame. A vertical stroke runs down
      the center column and a horizontal stroke runs across the middle
      row. Both stop for a 3×3 white gap in the center. Each corner of
      the interior has a two-pixel diagonal tick.
