# About and License

Both windows are opened from `src/app/about.c`. The DF menu item is **About DOS Finder**. Startup `--about` (DOS `/about`) opens the same window. License and Attribution is a button on that window, not a menu row. A second About, or a second press of the button, raises the existing window.

Follow [UI-SPEC.md](../UI-SPEC.md) for the button, the text window, and the scrollbars. `About Dialog.png` is a historical reference. Do not copy its marks or its two-column layout.

## About

`ui_window_create(UI_WK_DIALOG, "About DOS Finder", …)`. Outer size is `UI_ABOUT_W` × `UI_ABOUT_H` (360×206). When the CPU line cannot be read the window is 194 px tall, 12 px shorter. Centered. Close box. No grow box, no zoom box, no scrollbars. `min_w` is 360.

Content, from the content origin:

- 32×32 program icon at `(16, 8)`.
- “DOS Finder version ” plus `FINDER_VERSION`, in `PC8x14` (`ui_text`), 12 px to the right of the icon. The year `2026` is `PC8x8`, 2 px under that cell and on the same left edge. The pair is 24 px tall and centered on the icon.
- Under the icon, 4 px below it, on that same column. Labels are `PC8x8`. Values are `PC6x8`. Rows in a group are 12 px apart. “Graphics:” and “MGRX (mgrx.fgrim.com)” with 8 px between them; the live mode, such as `800 x 600 8-bit (256 colors)`, with no comma, drawn 1 px to the right so its ink lines up with the labels. An extra 8 px, then “DOS version:” and the version on DOS, or “There is no DOS” in `PC8x8` on Linux; “CPU:” and the processor when the name was read. Another extra 8 px, then “Physical RAM:”, “Finder memory:”, and “Virtual available:”. The memory labels share a left edge; values are right-aligned in one column, with at least 16 px between labels and values. When the CPU line is omitted, that extra 8 px sits between the DOS line and Physical RAM.
- A 1 px rule across the content, 8 px under the Virtual available glyphs. **License and Attribution**, a `ui_draw_button` (`PC8x14`) on the text column, 8 px under the rule. The width is the label plus 16, and at least `UI_BTN_W`. It is not the default. Press draws the face down. Release inside opens the license window.

The DOS version is `_get_dos_version(1)`: the high byte is the major version and the low byte is the minor, printed with two minor digits (`5.00`, `7.10`). The processor line is libcpuid’s brand string when that string is not empty, otherwise the codename, cut with `...` when it is wider than the column (16 px before the content’s right edge). A processor without the CPUID instruction keeps 80286, 80386, 80486, or Pentium or higher. CPUID is not executed unless the ID bit says the instruction exists. On Linux a failed identification uses `model name` from `/proc/cpuinfo`. If both fail, the line is omitted. On DOS, when that name has no `MHz` or `GHz`, the first About open busy-waits about 100 ms and appends the nearest integer speed, such as ` @ 33 MHz` or ` @ 300 MHz`. A 386 or 486 is timed with a NOP / DEC / Jcc loop (12 cycles on a 386, 5 on a 486). A Pentium or later, including the label Pentium or higher, uses the time-stamp counter. A name that already contains a speed is left as it is. An 80286 is left as it is. Linux is unchanged.

Memory figures come from `plat_mem_stats` and use the file-size scale with a space before the unit (`256.00 K`, `1.12 MB`). The physical line keeps the startup snapshot: installed RAM from BIOS INT 15h AX=E801h, then AH=88h, then DPMI remaining physical when both fail. Despite the historical label, this is installed RAM, not live free RAM.

On DOS, Finder's total includes the initial executable/stack allocation, all DJGPP program/heap blocks (`__djgpp_memory_handle_size`), and page-rounded independent `plat_block_alloc` DPMI blocks. Malloc fallbacks are already in the heap total and are not counted again. Shrinking a block retains its original allocation; freeing a direct block removes it. Heap storage retained by DJGPP remains counted. This is allocated memory backed by RAM or swap, not physical residency or bytes swapped out.

The remaining virtual-memory row is the DPMI-host available allocation budget from AX=050Bh, not a client or virtual-machine total. It includes RAM and swap; it is not free swap space alone. Allocated virtual memory is no longer displayed. When either total is missing, query AX=0500h. For the bundled CWSDPMI r7, identify the host through AX=0401h (`CWSDPMI`, release 7.0). Its source defines remaining virtual pages as physical capacity plus paging capacity minus reserved virtual pages. Thus allocated pages = `total_number_of_physical_pages + size_of_paging_file_partition_in_pages - maximum_unlocked_page_allocation_in_pages`, and available pages = `maximum_unlocked_page_allocation_in_pages`. Multiply by the queried page size, using wide arithmetic before converting to KiB. Zero paging capacity is valid when swapping is disabled. Reject missing fields and inconsistent totals. This calculation is specific to verified CWSDPMI r7; it is not assumed for arbitrary DPMI hosts. Source: [original r7 source archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/system/cwsdpmi/csdpmi7s.zip), `exphdlr.c` case 0500h and `paging.c` `cant_ask_for`.

Other hosts can supply allocated linear ranges through AX=0500h by subtracting free linear pages from total linear pages, multiplied by the queried page size. Missing, invalid, and failed readings display `Unavailable`. Neither the largest free block nor free address space is substituted for the total RAM/swap-backed allocation budget. A supported zero displays as zero.

Linux shows host physical total and process `VmSize` (heap growth only if `/proc` cannot be read). Host virtual figures use `/proc/meminfo` `Committed_AS` and `max(0, CommitLimit - Committed_AS)`: these are commitment/budget estimates, affected by Linux overcommit policy. The allocated virtual/commitment figure remains available internally for platform diagnostics but is not displayed. All displayed figures refresh when About is drawn.

There is no memory bar and no “32-bit DPMI” line.

## License and Attribution

`ui_window_create(UI_WK_TEXT, "License and Attribution", …)` at `UI_LICENSE_W` × `UI_LICENSE_H` (560×320). Close box, grow box, zoom box, and both scrollbars. The body is read-only light `PC8x14`, the same face as the editor. Up, Down, Left, Right, Page Up, Page Down, Home, and End scroll it. The I-beam shows over the content the same way as a document. This window is not an editor document.

The text is the repo `LICENSE` file, generated by `scripts/txt2c.py` into `build/gen/license_text.h` (`g_license_text`) and linked into the executable. A license edit needs a rebuild. The body is the DOS Finder MIT license plus short notices for the libraries the program uses.
