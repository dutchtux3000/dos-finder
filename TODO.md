# DOS Finder — post-v1 TODO

This file is the backlog after v1.
Authoritative look: [docs/references/ui/](docs/references/ui/). Metrics:
[docs/UI-SPEC.md](docs/UI-SPEC.md). Follow-ups listed in
[docs/DESIGN.md](docs/DESIGN.md) and [docs/BUILD-PLAN.md](docs/BUILD-PLAN.md).

Homage is chrome and metrics. Do **not** copy Apple ROM fonts, `ICN#` icons,
or trademarks. Keep the DF monogram (not a fruit) and original icons.

## Rendering

- [ ] **Add TrueType (TTF) font rendering.** Finder currently uses bitmap
      fonts throughout the UI. Look for a TrueType replacement that matches
      their appearance and spacing, starting with the
      [Oldschool PC Fonts collection](https://int10h.org/oldschool-pc-fonts/fontlist/).
      Later, use the renderer to display UTF-8 text in Finder by decoding
      it to Unicode code points and drawing the corresponding glyphs.

      Compare Finder's current fonts with candidates from the
      [Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/).

      - **`pc8x8` (8×8 grid).** Test at 8, 16 and 24 px.
        - **Normal.** Try the native 8×8 ROM fonts `Px437_IBM_BIOS.ttf`
          and `Px437_IBM_CGA.ttf`.
        - **Light.** Try `Px437_IBM_CGAthin.ttf`.
        - **Bold.** Try `Px437_Tandy1K-II_200L-2x.ttf` or overstrike
          the normal glyph one pixel to the right.
      - **`pc6x8` (6×8 grid).** Native 6×8 VGA fonts are rare because
        VGA hardware padded six-pixel characters to eight pixels.
        Try `Px437_Amstrad_PC.ttf` (narrow six-pixel glyphs in an 8×8
        cell) or `Px437_AT&T_PC6300.ttf`. Check that text still fits
        at six pixels per character. Another option is to convert the
        existing `pc6x8` bitmap array directly to a TTF file.

      For 8×16 and 9×16 VGA cells, evaluate these fonts at native size.

      - **Light (Thin-Stroke VGA).** Try `Px437_CompaqThin_8x16.ttf` or
        `Px437_OlivettiThin_9x16.ttf`. These DOS PC BIOS fonts use
        single-pixel strokes where IBM VGA uses two-pixel verticals.
      - **Normal (Standard IBM VGA).** Try `Px437_IBM_VGA_9x16.ttf` for
        classic 720×400 DOS text mode or `Px437_IBM_VGA_8x16.ttf` for
        640×480 square-pixel VGA.
      - **Bold (Heavy VGA).** Try `Px437_CL_Stingray_8x16_bold.ttf` from
        the Cirrus Logic VGA BIOS. Also test the DOS graphics-mode
        technique of drawing the normal IBM VGA glyph twice, shifting
        the second copy one pixel to the right.

      See the [IBM VGA 8×16 specimen](https://int10h.org/oldschool-pc-fonts/fontlist/font?ibm_vga_8x16)
      and the [FreshPorts package listing](https://www.freshports.org/x11-fonts/oldschool-pc-fonts/).

- [ ] **Optimize transfers from the RAM backbuffer to the VESA framebuffer.**
      Use the existing `GrBitBlt` timings to measure the cost of screen
      copies during windowed and fullscreen video playback on DOS.
      Compare transfer time, FPS and dropped frames before and after
      optimization using the same movie and display mode. Preserve
      dirty-rectangle updates and check that audio stays in sync.

- [ ] **Buffer the front window, the background, and the open menu.**
      Dirty-rect updates already paint and blit only what changed.
      On top of that, keep three pictures and redraw one only when it
      changes. The front window has its own buffer. A second buffer
      holds everything behind that window. A third holds the menu
      that is open. When a window in the background changes, build
      that window in a buffer and copy only its rectangle into the
      background. When the front window changes, update only the
      parts of its buffer that changed. The open menu works the same
      way.

## Features (from the v1 follow-up list)

- [ ] **Automatic daylight saving time on DOS.** Consider a regional
      time zone choice with seasonal rules for converting the DOS clock
      to UTC. The fixed offset picker currently lets the user adjust the
      offset manually.

- [ ] **Disk swapping, off by default.** CWSDPMI r7 pages to
      `c:\cwsdpmi.swp` (up to 128 MB) when a request does not fit in
      physical memory (`build/cwsdpmi-unpack/bin/cwsdpmi.doc`,
      `cwsparam.doc`). Finder never chooses that. A large picture
      (`pic_block_alloc` in `src/picture/picload.c`) can start that
      paging, and `PIC_MAX_OPEN` is 5 because more than that pages
      to the swap file (`src/picture/picture.c`). On 86Box the
      pointer stays the arrow while the disk runs. A full swap
      disk exits with CWSDPMI's "Swap disk full!" instead of the
      "There is not enough memory." alert. `plat_mem_remaining`
      reports physical memory only.

      Improve that paging, and add a Finder Settings checkbox so
      the user can turn it on. Off is the default. A missing
      `FINDER.INI`, and a missing key, stay off. Store it as
      `swap` (0 or 1), the same way `seconds` and `livedrag` are
      stored. Put the box on the General page, after Show window
      while dragging. Label it "Use a swap file". Add it to the
      Tab walk.

      Off: do not page. An allocation that does not fit in
      physical memory fails with "There is not enough memory."
      Do not create or grow a swap file. Previous image and Next
      image already release the picture on screen before the next
      file is decoded, and open the previous file again when that
      load fails or is cancelled (`swap_picture`). The five-picture
      cap stays. The bundled `CWSDPMI.EXE` starts with paging
      disabled (`-s-`, or a paging-file name of `""` via CWSPARAM).
      CWSPARAM is the allowed edit of that image.

      On: page large picture buffers to a swap file next to
      `FINDER.EXE` (the install directory), an 8.3 name, not always
      `C:\`. Cap the size. Show the wait cursor before a request
      that may page. The picture on screen is already released
      before the next one loads. A full disk
      uses the same not-enough-memory alert and does not drop to
      the CWSDPMI text error. Linux stores the key and does not page.

      CWSDPMI reads `-s` when it starts, before `main`. OK and
      Apply save the box. Cancel, the close box, and Esc put the
      saved choice back. The running session keeps the swap mode
      it started with. The saved mode is used the next time Finder
      starts. A plain `FINDER` with the setting off must not page.
      When the setting is on, that next start has to run CWSDPMI
      with `-s` and the install-directory file before the stub
      loads a host of its own (`cwsdpmi` with no parameters stays
      resident for one DPMI process).

## Picture Viewer

- [ ] **Keep JPEG coefficients in RAM across progressive scans.**
      Keep part of each component in RAM and stream the remaining rows
      through smaller buffers. Preserve the [dynamic memory budget](third_party/libjpeg/FINDER.md#memory-budget)
      and 1 MiB reserve. After the preview, let the zoom cache reuse those
      buffers. Save any rows without a backing copy before evicting them.
      Verify identical pixels across strip boundaries and after eviction.

      On the 5464 x 8192 progressive fixture in 64 MiB DOSBox-X, the
      prototype reduced temporary-file traffic from 513 to 303 MiB and
      open time from 69.2 to 42.7 seconds. Retest with a real photo too.

- [ ] **Show a first-scan preview of large progressive JPEGs.**
      For a 1/8-scale preview, use the first DC scan when it covers all
      components. Fall back to the current decoder for other scan layouts.
      The prototype produced mapped pixels in 1.32 seconds on the same
      fixture. Measure time until the preview is visible and interactive.

- [ ] **Finish progressive JPEG decoding during idle time.**
      After showing the first scan, process the remaining scans in small
      steps. Prioritize a pending zoom and replace the preview with the
      final image without losing zoom, scroll position or rotation.
      Keep the source available, including ZIP entries. Test cancellation,
      read errors and cleanup when closing or switching pictures.

## Hosted applications

- [ ] **Migrate bundled apps to the public SDK.** Move Text Editor, Picture
      Viewer, Sound Player, CD Player, and Viewer over one at a time.
      Identify the window, menu, document, and media services each app still
      uses through `NativeABI`. Add reusable public SDK services where needed
      and preserve compatibility with SDK apps built against released versions.
      Preserve existing menus, shortcuts, and window behavior. Finder supplies
      the DF menu automatically.
      Remove `NativeABI` from each migrated manifest and retire the internal
      imports and bridge callbacks once their last caller has moved. Verify
      launch, app behavior, and cleanup after final close in the affected
      Linux and native DOS tests. See [the app host audit](docs/APP-HOST-AUDIT.md#common-dos-entry-and-standalone-sdk).

# Done

## Features (from the v1 follow-up list)

- [x] **Search file comments.** In addition to file names, match the
      search text against comments in each folder's `DESCRIPT.ION` file.
      Include the corresponding files in the search results.

- [x] **Show a Comment column in folder windows.** Add a **Show comments**
      toggle immediately after **Show hidden files** in the View menu.
      Use one setting for all folder windows. When enabled, show **Comment**
      as the last column only in folders that contain `DESCRIPT.ION`.
      Read each file's comment from that folder's `DESCRIPT.ION`.
      Hide the column when the window is too narrow for a 200 px Comment
      column beside Name, Size, Kind, and Date. The column is at most
      200 px wide. A multiline comment shows only its first line.
