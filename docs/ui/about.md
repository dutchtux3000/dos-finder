# About and License

Both windows are opened from `src/shell/about.c`. The DF menu item is **About DOS Finder**. Startup `--about` (DOS `/about`) opens the same window. License and Attribution is a button on that window, not a menu row. A second About, or a second press of the button, raises the existing window.

Follow [UI-SPEC.md](../UI-SPEC.md) for the controls and scrollbar.
`About Dialog.png` is a historical reference for the summary above the
memory list. Use Finder's own chrome, icon, typography, and progress bars.

## About

The shell opens a centered `UI_WK_DIALOG` with a close box and a grow box.
Its initial size is `UI_ABOUT_W` × `UI_ABOUT_H` (480×234). The width is
fixed and the lower-right grow box changes the height. The minimum
height leaves room for Finder and shared and two app rows. There is one
vertical scrollbar and no zoom box.

- The 32×32 Finder icon stays at `(16, 8)`. The version in `PC8x14`,
  the build date and short commit hash, and the copyright year stay
  to its right.
- The left column shows **Screen**, **DOS**, and **CPU**. The right
  column shows **Physical RAM**, **Current usage**, and **Virtual RAM**.
  Labels use `PC8x8` and values use `PC6x8`. The memory labels align
  right, 8 px from the value column. The Screen value uses the active resolution and bit depth
  (for example, `800 x 600 16-bit`).
- A 14 px **License and Attribution** button with a `PC6x8` label
  aligns right with 14 px of space above it and 12 px below it.
  A one-pixel rule spans the window and begins the app list.
- The list fills the area below the rule and has no headings or icons.
  The first row, **Finder and shared**, stays fixed. Loaded apps appear
  beneath it by their manifest names. The scaled values align on the right
  and the adjacent solid-fill bars use the same painter and integer-pixel
  rounding as determinate progress. Each bar uses **Current usage**
  as its full scale.
- The shared vertical scrollbar and grow box stay at the right edge.
  The wheel scrolls three rows when over the list. Up, Down, Page Up,
  Page Down, Home, and End also scroll the apps. Return or Space opens
  the attribution window.

The DOS version is `_get_dos_version(1)`: the high byte is the major version and the low byte is the minor, printed with two minor digits (`5.00`, `7.10`). The processor line is libcpuid’s brand string when that string is not empty, otherwise the codename. Its value may extend to the gap before the Virtual RAM label. About puts an available clock speed at the end and shortens the model name with `...` when needed. A processor without the CPUID instruction keeps 80286, 80386, 80486, or Pentium or higher. CPUID is not executed unless the ID bit says the instruction exists. On Linux a failed identification uses `model name` from `/proc/cpuinfo`. If both fail, the line is omitted. On DOS, when that name has no `MHz` or `GHz`, the first About open busy-waits about 100 ms and appends the nearest integer speed, such as ` @ 33 MHz` or ` @ 300 MHz`. A 386 or 486 is timed with a NOP / DEC / Jcc loop (12 cycles on a 386, 5 on a 486). A Pentium or later, including the label Pentium or higher, uses the time-stamp counter. DOS skips timing when the name already contains a clock speed or the processor is an 80286. On Linux, About uses the speed from the processor name when present.

Memory totals come from `plat_mem_stats`. The totals and app rows use Finder's file-size scale with a space and an explicit unit (`512 B`, `256.00 KB`, `1.12 MB`). The physical line keeps the startup snapshot: installed RAM from BIOS INT 15h AX=E801h, then AH=88h, then DPMI remaining physical when both fail. Despite the historical label, this is installed RAM, not live free RAM.

On DOS, Finder's total includes the initial executable/stack allocation, all DJGPP program/heap blocks (`__djgpp_memory_handle_size`), and page-rounded independent `plat_block_alloc` DPMI blocks. Malloc fallbacks are already in the heap total and are not counted again. Shrinking a block retains its original allocation; freeing a direct block removes it. Heap storage retained by DJGPP remains counted. This is allocated memory backed by RAM or swap, not physical residency or bytes swapped out.

The remaining virtual-memory row is the DPMI-host available allocation budget from AX=050Bh, not a client or virtual-machine total. It includes RAM and swap; it is not free swap space alone. Allocated virtual memory is no longer displayed. When either total is missing, query AX=0500h. For the bundled CWSDPMI r7, identify the host through AX=0401h (`CWSDPMI`, release 7.0). Its source defines remaining virtual pages as physical capacity plus paging capacity minus reserved virtual pages. Thus allocated pages = `total_number_of_physical_pages + size_of_paging_file_partition_in_pages - maximum_unlocked_page_allocation_in_pages`, and available pages = `maximum_unlocked_page_allocation_in_pages`. Multiply by the queried page size, using wide arithmetic before converting to KiB. Zero paging capacity is valid when swapping is disabled. Reject missing fields and inconsistent totals. This calculation is specific to verified CWSDPMI r7; it is not assumed for arbitrary DPMI hosts. Source: [original r7 source archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/system/cwsdpmi/csdpmi7s.zip), `exphdlr.c` case 0500h and `paging.c` `cant_ask_for`.

Other hosts can supply allocated linear ranges through AX=0500h by subtracting free linear pages from total linear pages, multiplied by the queried page size. Missing, invalid, and failed readings display `Unavailable`. Neither the largest free block nor free address space is substituted for the total RAM/swap-backed allocation budget. A supported zero displays as zero.

Linux shows host physical total and process `VmSize` (heap growth only if `/proc` cannot be read). Host virtual figures use `/proc/meminfo` `Committed_AS` and `max(0, CommitLimit - Committed_AS)`: these are commitment/budget estimates, affected by Linux overcommit policy. The allocated virtual/commitment figure remains available internally for platform diagnostics but is not displayed. About samples the displayed figures every 500 ms while it is open and
redraws when they change. The per-app breakdown uses the same accounting
and rounding as the optional memory meter. About reads live app data
regardless of the meter's state.

## License and Attribution

`ui_window_create(UI_WK_TEXT, "License and Attribution", …)` at `UI_LICENSE_W` × `UI_LICENSE_H` (560×320). Close box, grow box, zoom box, and both scrollbars. The body is read-only light `PC8x14`, the same face as the editor. Up, Down, Left, Right, Page Up, Page Down, Home, and End scroll it. The I-beam shows over the content the same way as a document. This window is not an editor document.

The text is the repo `LICENSE` file, generated by `scripts/txt2c.py` into `build/gen/license_text.h` (`g_license_text`) and linked into the executable. A license edit needs a rebuild. The body is the DOS Finder MIT license plus short notices for the libraries the program uses.
