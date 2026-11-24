# Redraw diagnostics

Start Finder with **--debug-redraw** to inspect screen repainting. For
example, run **FINDER.EXE --debug-redraw**. On Linux, use
**make run-linux ARGS='--debug-redraw'** from the source directory.
Restart without the option to turn the overlay off. These diagnostics
show painted regions, not the original invalidation requests.

The [performance meter](perf.md) can be on at the same time. Its lines
sit under the two redraw lines, and **F12** still forces a full redraw.
The [memory meter](mem.md) can be on as well. Its line is last.

## The overlay
Magenta borders show the final merged repaint rectangles. Red borders
mean a full-screen repaint. Borders last 200 milliseconds or until the
next painted frame. A panel at the bottom left shows the frame count,
rectangle count, painted screen percentage, paint time, and screen-copy
time in milliseconds. Small updates can measure 0 ms. The panel also
shows why a full repaint happened: explicit invalidation, a whole-screen
request, at least 75 percent coverage, rectangle capacity plus coverage,
or a dirty flag without rectangles. It shows the most recent frame while
idle. Overlay drawing and cleanup are excluded from these measurements.

The panel covers the screen below it but does not capture mouse clicks.
Clock copies, the hardware cursor, and drag outlines bypass normal frame
painting and are not counted or highlighted.

Press **F12** in this mode to force a full redraw. The shortcut also
works during dialogs. If that clears an artifact, a missing invalidation
is a likely cause.

## What is painted
Covered window content is skipped during frame painting. A partially
covered window paints only portions exposed around higher window frames
and their solid shadows. Hanging popup lists remain visible when they
extend beyond a covered window. Popup callbacks can be transparent, so
painting beneath popup-only areas is retained. The overlay still shows
the final dirty rectangle copied to the screen; a flash over a covered
window does not mean its hidden content was drawn.

Local Settings controls, About and Info button feedback, Help popup
highlighting, and Open/Save picker navigation request only their own
window or picker area. Closing a hanging list also restores the area it
covered. A large window or several merged regions can still reach the
75 percent threshold and become a full redraw. Screen restoration, video
mode changes, desktop changes, and shared date/time formatting can also
require broader repainting.

## Text editor
Typing and deleting normally highlight only the affected text rows, plus
the title or scrollbars when they change. This also applies to maximized
[editor](editor.md) windows. Wrapped edits repaint through the affected
paragraph. Adding or removing display rows repaints the following visible
text, including rows that become empty. Scrolling to reveal the caret
changes the whole text viewport and can still cause a full redraw.

## Settings
Switching sections, scrolling their controls, moving focus, and editing
the test fields repaint [Settings](settings.md) without refreshing an
unchanged document behind it. These actions should highlight the Settings
window. Applying desktop or screen changes and previewing date/time
formats can repaint more: those changes also affect the desktop, menu-bar
clock, or timestamps in other windows.

Return to the [desktop](desktop.md) for ordinary Finder commands.
