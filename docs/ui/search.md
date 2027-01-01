# Search

Modeless window in `src/apps/search/search.c`. The walk is `fs_search` in `src/fs/search.c`. DF menu, between Settings and DOS Command Shell, on the Finder, editor, picture, and calculator bars. The shortcut is Alt+F7. The gallery DF menu does not have the row. A second **Search** raises the existing window. Remember-open-windows skips it. The Finder menu bar stays while it is front, so File → Open, File → Get Info, and File → Locate apply to the selected hit.

Follow [UI-SPEC.md](../UI-SPEC.md) for the field, the push button, the list header, and the scrollbar.

## Frame

`ui_window_create(UI_WK_DIALOG, "Search", …)`, centered, clamped so the top is not above the menu bar. Outer size is `SRCH_W` × `SRCH_H` (600×420). Minimum is 360×220. This dialog opts in: `has_grow` and `has_zoom` are 1. A dialog does not otherwise draw a grow box, because `ui_window_has_scroll` is false for `UI_WK_DIALOG`. The vertical bar stops `UI_GROWBOX - UI_FRAME` short so the grow box does not cover the down arrow.

## Layout

Constants in `search.c`: pad 8, label column 128, field height 18, row pitch 24, button gap 4, list gap 16, Location column 168.

From the content origin:

- A 32×32 icon, `gfx/icons/search.png`, at the pad. Its top lines up with the first field. Replacing the PNG and rebuilding changes it.
- Three `PC8x14` labels, 128 px: “Find filename:”, “Location:”, and “Search in text:”.
- Three `ui_field_draw` fields. Location is shorter so a square browse button fits on its row.
- The browse button is `UI_BTN_H` × `UI_BTN_H`, square, with the 16×16 folder icon centered. It sits 8 px (`SRCH_PAD`) left of the right edge of the fields above and below. It opens the folder picker, seeded with Location when that path is a folder or a zip folder.
- Locate, then Search, on the right. The gap from the bottom of the text field to the buttons is 10 px (`SRCH_ROW - SRCH_FIELD_H + SRCH_BTN_GAP`). Each button is `UI_BTN_W`. Locate is dithered until a row is selected.
- The details list meets the left, right, and bottom of the content. It starts 16 px below the buttons, then a double rule (two 1 px lines, 1 px apart), the same rule as a file-window header. Columns are Name, Size, Kind, Date, and Location. Size and Kind use the same labels as a folder list. Kind stays 98 px wide so even QuickTime movie fits. At narrower sizes Name, Location, Size and Date shrink to keep all five headers visible. The Size column keeps room for `1023.99KB` at the minimum window width. Row text clips to its column.

## Keys

One chain, and it wraps: Find filename, Location, the browse button, Search in text, Locate, Search, the list. It skips disabled Locate and an empty list.

On a button, Right and Down move next and Left and Up move back. The fields keep Left, Right, Home, End, Backspace, and Delete. Return on Search runs the search. Return on Locate locates the selected row. Return on the list opens that row.

## List

Click a header to sort. A new column is ascending. The same column toggles. Folders stay above files. The active column's full label is underlined, and the triangle at its right edge shows the direction. Location sorts by the parent path. The default is Name ascending. Name is the file name. Digits in a name compare as a number, so 2 comes before 10. Location is the parent’s full logical path, ellipsized with `fs_fit_path`. A numbered folder in that path uses the same number order.

Double-click and File → Open use the same open path as a folder window. Search stays open. File → Get Info (Ctrl+I) opens the Info window for the selected hit. Nothing selected alerts. An audio-CD track beeps. Locate, and File → Locate, open the parent and select the hit’s name. The menu row is enabled only while this window is front and a row is selected.

## What a search matches

Find filename is a case-insensitive substring. `*` or `?` matches the whole name, so `*.txt` lists names ending in `.txt`. Empty matches every name.

Location is the folder to walk, including the folders inside it. The default is the front files window when that window is a folder, otherwise the topmost files window, otherwise the drive root of the install directory.

Search in text is a case-insensitive substring of the file’s bytes, including a NUL. Empty does not open files. A folder matches by name only. A hit has to match every filled field. Both filename and text empty beeps and does not walk.

A `.ZIP` matches by name like any other file, and by its own bytes when text is set. Entries inside it are searched only when Location is already that zip.

A playing sound file pauses when the walk starts and resumes when it ends, including Cancel. A file that was already paused stays paused. A disc keeps playing.

The walk shows the wait cursor. Progress uses the shared progress window. The headline is “Found in N of the M files.” N is the hits so far. M is the files and folders examined so far. Cancel keeps the hits already found. Each hit is added to the results list as soon as it is found, in the current sort order, and the list scrolls to that row. Previous results are cleared when the search starts. When the walk finishes, the first row is selected and the list is scrolled to the top. At 2048 hits the list uses the same truncation alert as a folder listing.
