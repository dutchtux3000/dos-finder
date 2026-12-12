# About DOS Finder

Choose **DF > About DOS Finder** to identify the Finder version and inspect
basic system information.
Opening About again raises the existing window.
**Screen** shows the current resolution and color depth, such as
`800 x 600 16-bit`.
**DOS** shows the detected DOS version.
The processor line uses the name reported by the CPU when available.
When a clock speed is available, it appears at the end of the line
even if Finder needs to shorten the processor name.
Finder can also identify some older processors by their model.
A processor without the CPUID instruction keeps the 80286, 80386, 80486,
or Pentium or higher label. On DOS, Finder adds the speed in megahertz when that
name does not already include it. A 386 or 486 is timed with a short
instruction loop. A Pentium or later uses the time-stamp counter.
An 80286 keeps the name alone.

## Reading the memory figures
**Physical RAM** is the installed memory reported by the system.
**Current usage** is Finder's allocation, not just the size of the currently
open picture. It can include executable, stack, and retained heap storage.
**Virtual RAM** is the host's available virtual-memory budget and may
include swap as well as RAM.

These figures answer different questions and need not add up to the
installed RAM. On DOS, large folder listings, search buffers, editor
buffers, and picture buffers prefer independent allocations that return memory when released.
The C allocator may retain smaller blocks or fallback allocations for reuse.
Folder listings store filenames at their actual length; equally sized
folders with shorter names need less storage. Folder views and search
results allocate space for the rows present.
Unavailable data is shown as unavailable rather than guessed.

The list below **License and Attribution** shows how much memory Finder
can attribute to each loaded app. **Finder and shared** stays at the
top and shows the rest of **Current usage**. Sizes use B, KB, MB, GB, or TB.
Each bar shows that row's share of **Current usage**. The list is
available without turning on the [memory meter](mem.md).

Scroll the apps with the vertical bar, the mouse wheel over the list,
or Up, Down, Page Up, Page Down, Home, and End. Drag the lower-right
corner to change the window's height and show more or fewer rows.

## Licenses and settings
Press Enter or Space from About to open License and Attribution.
The **License and Attribution** button opens the read-only
[license window](license.md). It does not leave Finder or open a web browser.
For display, mouse, keyboard, and playback preferences use
[Settings](settings.md), not About.

Close About with its close box. The **Window** menu can bring it back to
the front while it remains open. [Help](help.md) explains the other ways
to move between documentation topics.
