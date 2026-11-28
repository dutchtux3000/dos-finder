# About DOS Finder

Choose **DF > About DOS Finder** to identify the Finder version and inspect
basic system information. The year is printed under the version line.
Opening About again raises the existing window.
The processor line names the CPU when it can be identified. A processor
without the CPUID instruction keeps the 80286, 80386, 80486, or Pentium
or higher label. On DOS, Finder adds the speed in megahertz when that
name does not already include it. A 386 or 486 is timed with a short
instruction loop. A Pentium or later uses the time-stamp counter.
An 80286 keeps the name alone.

## Reading the memory figures
**Physical RAM** is the installed memory reported by the system.
**Finder memory** is Finder's allocation, not just the size of the currently
open picture. It can include executable, stack, and retained heap storage.
**Virtual available** is the host's available virtual-memory budget and may
include swap as well as RAM.

These figures answer different questions and need not add up to the
installed RAM. On DOS, large folder listings, search buffers, editor
buffers, and picture buffers prefer independent allocations that return memory when released.
The C allocator may retain smaller blocks or fallback allocations for reuse.
Folder listings store filenames at their actual length; equally sized
folders with shorter names need less storage. Folder views and search
results allocate space for the rows present.
Unavailable data is shown as unavailable rather than guessed.

## Licenses and settings
Press Enter or Space from About to open License and Attribution.
The **License and Attribution** button opens the read-only
[license window](license.md). It does not leave Finder or open a web browser.
For display, mouse, keyboard, and playback preferences use
[Settings](settings.md), not About.

Close About with its close box. The **Window** menu can bring it back to
the front while it remains open. [Help](help.md) explains the other ways
to move between documentation topics.
