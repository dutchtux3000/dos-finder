# Performance

Start Finder with **--perf** to show how long work takes. For example,
run **FINDER.EXE --perf**.
The choice is for this run only. Finder keeps these timings on the
screen and out of FINDER.LOG.

## Turning the meter on
With **--perf** at startup, press **F11** to turn the meter on or off.
F11 also works during a dialog and during Copy, Move, Delete, Extract,
and Compress. A held key toggles once. Turning the meter off clears the
numbers. Turning it on starts the peaks again.

## The panel
The panel sits at the bottom left, in the same place as the
[redraw diagnostics](redraw.md) panel, and stays until **F11** turns
the meter off.
It draws no borders. **--debug-redraw** can be on at the same time. Its
two lines appear above the meter, and **F12** still forces a full redraw.
The [memory meter](mem.md) can be on as well. Its readings appear under
the timings.

Each line is the latest sample. Peaks last until the meter is turned
off. The panel covers the screen under it. A click passes through to
the [desktop](desktop.md).

A line for a listing, a file operation, a search, or a picture load
appears after that work has run once.

## Readings
- **Paint** is the time to draw the damaged rectangles. **Copy** is the time to put those rectangles on the screen.
- **Pic** is the part of Paint spent drawing pictures. The size and percent after it are the picture area walked against the scaled picture. **Other** is Paint minus Pic.
- **Players** is the sound refill and CD position check. **Dispatch** is the time spent handling the last input.
- **Loop** is one pass through Finder without drawing the screen and without waiting for the next input. A dialog, a folder choice, and Open With time each pass of their own. A file operation counts on the pass that started it, apart from drawing. The peak is the slowest pass since the meter was turned on.
- After a picture opens, one line shows the file read, the decode, and the color map.
- A folder or zip listing shows its time, the item count, and whether it was a folder or a zip.
- The last Copy, Move, Delete, Extract, or Compress shows its time and byte count.
- Search shows its time and how many files and folders were walked.
