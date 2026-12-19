# Kyushiki

One document window titled Kyushiki, opened at 440 by 280 and cascaded
with the other document windows. The minimum is 320 by 140. Choosing
the application again raises the existing window.

The menu bar is DF, File, Edit, Navigate, Options, Window, and Help. File is Statistics
(Ctrl+I) and Close (Ctrl+W). Statistics stays disabled until a page
request has finished. The same bar stays while Statistics is in front.

Edit contains Undo, Redo, a separator, Cut, Copy, Paste, Clear, Select
All, a separator, and Keyboard (Ctrl+K). With the address focused,
these editing commands use its field. Cut, Copy, and Clear require a
selection. Undo and Redo depend on edit history. Outside the address,
Paste (Ctrl+V) posts clipboard text to `/keys` immediately, after any
unsent keys. Remote Paste and Keyboard are enabled when the page takes
keys and Kyushiki can send a request. Keyboard asks for a line of text
and posts it to `/keys` at once.

Navigate contains Back (Alt+Left), Stop (Esc), Reload (Ctrl+R), Refresh (F5), a separator,
and Address (Ctrl+L). Refresh is enabled when a
page is loaded and Kyushiki is idle. It uses WRP's `Fn=St` capture and
keeps the scroll position within the same page. Reload uses `Fn=Re`.
Typed characters in the page wait for the After typing seconds, then
go out as one `/keys` post, and the page is loaded again. Keys typed
during that request wait until it finishes.

Options is Settings, Image type, Colors, Zoom, JPEG quality, and Speed
test. Colors is enabled for GIF and AB8. JPEG quality is enabled for JPEG.
A checked row is the value stored in APPDATA/KYUSHIKI.APP/SETTINGS.INI.

Speed test is enabled when a server address is saved and Kyushiki is
idle. The shared progress dialog advances through AB8, ABM, ABM3, GIF,
PNG, and JPEG. Cancel or Esc stops the test. A result dialog
shows the fastest image type and its time, with Keep current and Apply.
Saving a new server address offers Skip and Run test after Settings closes.

The fixed 20 px header uses the double rule and 12 px PC6x8 buttons:
Back, Stop, Reload, Refresh, a scrolling address field, Go, and KB. KB is the
same width as Go and sits on its right. It is dotted unless the page
is taking keys. The address uses
the text cursor. Dragging in the address extends the selection even
when the pointer leaves the field, until the mouse button is released.
The page uses the normal cursor. Both become the
progress arrow while a page or its picture is loading. Tab cycles the
page and those controls. Enter in the address is Go. A new page
replaces the address with the URL the server landed on. A file
download shows the progress dialog while the file is received. Cancel
there stops the transfer. A 16 px status bar, the same height as a
horizontal scrollbar, sits under the page. It reads Downloading while
a page or a file is received, including the amount when that is known,
and Done with the elapsed time in seconds when the page is shown.
The time includes the page request, image request and image decoding.
A scroll update shows the time to load and decode the new image slice.
Completed file downloads read Done. Stopped, Cancelled, and Failed
replace that line when the transfer does not finish. While the page is
taking keys, the right side reads Keyboard: and echoes the characters
typed. While text is waiting to be sent, the countdown follows it in
parentheses, for example `Keyboard: hello (3s)`. New typing restarts it.
Return sends the text immediately.
A password is shown as stars. Backspace removes the last
character. The line stays through a typing refresh and clears when
another page opens.

The body shows one image slice. The vertical bar covers the page
height reported by the server. A new map resets the scroll position
except when Refresh recaptures the same page.
With Show contents while scrolling on, the cached slice moves with
the scroll position and uncovered areas stay white. With it off, the
last slice stays fixed while waiting for the update. A scroll or a
resize asks for a new picture when that gesture ends. Clicks request
the map coordinate, adding the current scroll. GIF, PNG, and JPEG use the
picture decoders. AB8,
ABM, and ABM3 are decoded in the application. The page request sends
`t=gif` for those three, and `c=2p` for ABM and ABM3. The slice
`Accept` header asks for `image/x-ab8`, `image/x-abm`, or
`image/x-abm3`. A GIF, PNG, or JPEG body is still shown.

Settings is a separate dialog and is not a bound window. It opens
centered on the screen, clamped below the menu bar. Server, Download,
and After typing share a left edge and use PC8x14, the same face as
Finder Settings field labels. Its third field is
labeled After typing. Download ends in the square folder button Search
uses, and that button opens the folder picker. A PC6x8 line under the After typing field says the number is seconds
after you stop typing, and that 0 turns it off. A 1 px rule
spans the content above OK and Cancel. Those buttons sit in that
footer the same way as Finder Settings. Statistics is a bound window
and keeps this menu. It is 400 px wide, the Info width, and as tall as
its three groups. It opens centered, clamped below the menu bar.
Request, Settings, and Response are PC8x8 group frames. Rows use the
Info colon layout: PC8x8 labels, PC6x8 values, 16 px apart. A long
value ends in an ellipsis. Closing Kyushiki closes both. F1
in any of the three opens the Kyushiki Help topic. There is no session
restore and no file association.
