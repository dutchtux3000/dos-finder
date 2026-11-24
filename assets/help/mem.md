# Memory

Start Finder with **--mem** to show how much memory the program is
using. For example, run **FINDER.EXE --mem**. On Linux, use
**make run-linux ARGS='--mem'** from the source directory. The choice
is for this run only. Finder
keeps this reading on the screen and out of FINDER.LOG.

## Turning the meter on

Press **F10** to turn the meter on or off. F10 also works during a
dialog and during Copy, Move, Delete, Extract, and Compress. A held
key toggles once. Turning the meter off clears the peak. Turning it
on starts the peak from the memory in use at that moment.

## The panel

The panel sits at the bottom left, in the same place as the
[performance meter](perf.md). It draws no borders. **--perf** and
[redraw diagnostics](redraw.md) can be on at the same time. Their
lines appear above the memory line. A click passes through to the
[desktop](desktop.md).

The line updates while Finder is working. A copy, a picture load, and
the desktop all refresh it, so the number moves as memory is taken
and released.

## Readings

**Memory** is the memory DOS Finder currently has allocated. It is the
same figure as Finder memory in [About DOS Finder](about.md). The
parentheses are that total in kilobytes, so a change smaller than the
rounded size still shows. **Peak** is the highest reading since the
meter was turned on, with its own kilobyte count.

On DOS the total includes the program, the heap, and large blocks that
can be released on their own. Storage the system keeps after a free
stays in the total. The reading is allocated memory. Physical RAM in
About stays the startup snapshot.
