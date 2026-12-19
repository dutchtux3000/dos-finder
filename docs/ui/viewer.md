# Viewer

Finder enables File > View file (F3) for exactly one selected file.
DF > Applications > Viewer opens the file picker without a selection.
The window starts centered at 636×400. Its minimum is 288×160.
The title shows only `Viewer - <filename>`. The File, Edit and Options menus
are followed by the shared Window and Help menus. File information
(Ctrl+I) follows Open and shows Finder's Info window for the current file.

The fixed 20 px header has the editor's double rule and 12 px PC6x8
controls. Controls start 3 px below the top of the strip. Search uses
the editor's label column and 4 px gaps. The 36 px percentage button
stays 8 px from the right edge and 8 px from Next. Initially the body has
focus and the header shows the view
label and a percentage button on the right that opens Go to.
Edit > Find (Ctrl+F) toggles the Search field and Previous and Next
match buttons in place of the label. Esc hides Search.
Tab and Shift+Tab cycle through the body and visible controls.

The body uses PC8x14 on a 16 px pitch, with 4 px side insets.
Each open, including Next and Previous, uses the editor's text check
on the first cached block. An OLE signature or a NUL in the first 512
bytes selects Binary. Other files, including empty files, start in Text.
Session restore reapplies the saved mode after opening.
Binary shows 80 bytes per row. Hex shows an eight-digit byte address,
two groups of eight bytes and the character column. Each vertical divider
has a blank cell on both sides. Both representations
highlight the same byte range. Text recognizes CR, LF and CRLF. Wrap
fits whole cells. With wrap off, a row continues after 65536 bytes.

The vertical thumb represents byte position. Arrows step one displayed
row, track clicks page with one row of overlap and wheel notches step
three rows. The percentage measures the last visible row's end relative
to file length. Empty files and the final page show 100%. Go to places
the row containing the requested byte at the top when enough rows
remain to fill the window.

Viewer holds a document reader, one 4096-byte block and visible row
offsets. Line alignment may scan back to a line break. Search reads in
either direction without retaining the file. Select All stores endpoints.
Only Copy allocates selection text, subject to the 32000-byte clipboard
limit. ZIP members and remote documents use Finder's temporary files.
