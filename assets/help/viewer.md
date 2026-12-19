# Viewer

Select one file in a folder, on the desktop or in [Search](search.md).
Choose **File > View file** or press **F3** to inspect it without changing
or running it. You can also choose Viewer from **File > Open With...**.

With no file selected, choose **DF > Applications > Viewer** to pick one.
You can pin Viewer to the DF menu in [Settings](settings.md). On DOS,
keep the VIEWER.APP folder in APPS alongside the other applications.

Turn on **Remember open windows** in [Settings](settings.md) to return
to the same view and position when Finder starts again. Files opened
from a remote connection are temporary and do not reopen.

**File > Open** (Ctrl+O) replaces the file in this window.
**File > File information** (Ctrl+I) opens [Info](info.md) for the
current file, including its kind, size and location. **Previous file** (P)
and **Next file** (N) follow name order in the folder, skipping folders.
Press Ctrl+W to close Viewer. Files from a connection and files inside a
ZIP need temporary disk space for a copy. Local files open directly.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| F3 | View the selected file from Finder or Search. |
| Ctrl+O | Open another file in this window. |
| Ctrl+I | Show information about the current file. |
| N / P | Open the next or previous file. |
| 1 | Switch to Text view. |
| 2 | Switch to Binary view. |
| 3 | Switch to Hex view. |
| Arrow keys | Scroll by row or sideways. |
| Page Up / Page Down | Scroll one page up or down. |
| Home / End | Show the first or last page. |
| Ctrl+G | Go to a percentage of the file. |
| Ctrl+F | Show or hide Search. |
| Return in Search | Find the next match. |
| Shift+Return in Search | Find the previous match. |
| Esc | Hide Search and keep the match selected. |
| Ctrl+A | Select the whole file. |
| Ctrl+C | Copy the selection as text. |
| Ctrl+W | Close this Viewer window. |

While typing in Search, N, P and the number keys enter text. Ctrl+A
and Ctrl+C apply to the search field. Press Esc to return to the file.

See [General Shortcuts](shortcuts.md) for shared keys.

## Views

Viewer starts in Text view unless it finds a zero byte in the first
512 bytes or recognizes a binary Word document. Those files open in
Binary view. You can switch views at any time. Restored windows keep
their saved view.

- **1 Text view** starts a line at each line break. Use **Options > Text Wrap**
  to fit long lines to the window or turn it off to scroll sideways.
  With wrapping off, lines longer than 65536 bytes continue on another row.
- **2 Binary view** shows 80 bytes on each row.
- **3 Hex view** shows the byte offset, 16 hexadecimal values and the
  corresponding characters. A block stands for a control character.

Drag the lower right corner to resize. Scroll with the bars, wheel, arrows,
Page Up and Page Down. Home and End take you to the first and last pages.
The percentage shows how far through the file the bottom of the page is.
Click it or press **Ctrl+G** and enter 0 to 100 to bring that position
into view.

## Find and copy

Choose **Edit > Find** or press **Ctrl+F** to show Search beside the
percentage. Press Ctrl+F again to hide it. Enter the exact text, including
capital letters. Use **Next** or Return to find it, **Previous** or
Shift+Return to search backwards. Searches wrap at the ends. Even in
Hex view, search for characters, not the displayed hex numbers.

Drag over bytes to select them or press **Ctrl+A** for the whole file.
Choose **Edit > Copy as Text** (Ctrl+C) to copy up to 32000 bytes.
Control bytes other than tabs and line breaks become periods.
