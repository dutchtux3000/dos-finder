# Memory

Start Finder with **--mem** to show how much memory the program is
using. For example, run **FINDER.EXE --mem**. The choice is for this run
only. The panel stays on the screen. It is not copied into FINDER.LOG.

## Turning the meter on

With **--mem** at startup, press **F10** to turn the meter on or off.
F10 also works during a dialog and during Copy, Move, Delete, Extract,
and Compress. A held key toggles once. Turning the meter off clears the
peak. Turning it on starts the peak from the memory in use at that moment.

## The panel

The panel sits at the bottom left, in the same place as the
[performance meter](perf.md). It draws no borders. **--perf** and
[redraw diagnostics](redraw.md) can be on at the same time. Their
lines appear above the memory readings. A click passes through to the
[desktop](desktop.md).

The readings update while Finder is working, including when a copy or
picture load is running. An app appears by name when it loads. Closing
its final window removes its row once Finder releases the app.

## Readings

**Memory** is the memory DOS Finder currently has allocated. It is the
same figure as **Current usage** in [About DOS Finder](about.md). The
parentheses are that total in kilobytes, so a change smaller than the
rounded size still shows. **Peak** is the highest reading since the
meter was turned on, with its own kilobyte count.

On DOS the total includes the program, the heap, and large blocks that
can be released on their own. Storage the system keeps after a free
stays in the total. The reading is allocated memory. Physical RAM in
About stays the startup snapshot.

Each app row includes the text or pictures the app has open. The row
can change when you open or close a file even if **Memory** stays the
same. A picture can use more memory than its file takes up on disk.
**Finder and shared** shows the rest of the total.

## Picture loads

Start Finder with **--log** (**/log** on DOS) to write that same
allocated total into FINDER.LOG at each picture-load step. Each of
those lines ends with **used=** and the kilobyte count. A JPEG also
records the decoded dimensions, scale, screen buffer size and
decoder release. Backing file sizes describe temporary disk space
and do not count toward the memory total. A JPEG reuse line means
Finder used saved data to zoom without reading the original file again. Replacing a picture also records the
release of the one on screen before the next file is decoded. The
on-screen meter is still not copied into the log.
