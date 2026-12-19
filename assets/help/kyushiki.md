# Kyushiki

Kyushiki shows web pages through a WRP server. Choose
**DF > Applications > Kyushiki (WRP client)**. You can pin it in
[Settings](settings.md). Finder opens one Kyushiki window. Choosing it
again brings that window forward. On DOS, keep the KYUSHIKI.APP folder
in APPS alongside the other applications.

Download the WRP server from its GitHub releases page.
https://github.com/tenox7/wrp/releases

The first time the server is empty, Settings opens before the page.
Enter the server as a host or host and port, such as `wrp.example:8080`.
Type `https://` when the server uses HTTPS. Leave the scheme off for
HTTP. An empty server cannot load a page. Cancel leaves the window open.
When you save a new server address, choose **Run test** to check image
speed or **Skip** to start browsing.

Type an address and press **Go** or Return. **KB**, next to Go, sends
text when the page is taking keys. A name without `http://` or
`https://` is sent as you typed it. The server may treat that as a
search. When a page opens, the address changes to that page.
The **Navigate** menu includes **Back**, **Stop**, **Reload**, and
**Refresh**. Choose
**Navigate > Address** to focus the address field. **Refresh** takes
a fresh picture of the current page and keeps your scroll position
without reloading the site. **Reload** asks the server to reload the
site. **Stop** cancels a transfer that is still running. While a page
is loading, the pointer is the progress arrow. Drag the corner to
resize. A loaded page is captured again when you finish resizing.

Click the page to follow a link. The scrollbar, Space, Page Up, and
Page Down move through the captured image when the page is not asking
for typed keys. When **Show contents while scrolling** is on in
[Settings](settings.md), the captured image moves as you scroll and
newly exposed areas stay white. A fresh image loads when you finish
scrolling. When
the page is asking for typed keys, letters and numbers wait. After you
stop for the After typing seconds, Kyushiki sends them and loads the
page again. The status bar shows the seconds until the text is sent,
like `Keyboard: hello (3s)`. Typing again restarts the countdown. Keys
you type during that request wait until it finishes, and then the pause
starts again. A password is shown as stars along the bottom of the page.

**Options > Settings** stores the server, the download folder, and
After typing. After typing is how many seconds Kyushiki waits after
you stop typing before it sends those keys and refreshes the page.
0 sends each character at once and does not refresh. The
folder button beside Download opens [Choose a folder](pickdir.md). An
empty download folder uses DOWNLOAD inside the desktop. The folder is created
when the first file is saved. **Options** also chooses the image type,
colors, zoom, and JPEG quality. Those choices are saved and the page is
captured again. Colors apply to GIF and AB8. AB8, ABM, and ABM3
are taken from a GIF capture. ABM and ABM3 are always two colors.
Two colors with AB8 comes back as a GIF. **Edit > Keyboard**
(Ctrl+K) and the **KB** button ask for a line of text when the page is
taking keys. Send posts that line now. The page refreshes after you
stop typing. Cancel, or Send with an empty box, sends nothing. KB is
dotted, and a click does nothing, until the page is taking keys. That
is the same rule as the Keyboard menu row. A password is shown as
stars.

Focus the address field to use **Undo**, **Redo**, **Cut**, **Copy**,
**Paste**, **Clear**, and **Select All** from **Edit**. Cut, Copy, and
Clear use the selection in the address. Drag across the text to select
part of the address. Undo and Redo depend on the
address field's edit history.

With focus outside the address, **Edit > Paste** sends clipboard text
immediately to the field on the web page that is taking keys. Any
waiting keystrokes go first. With **After typing** above zero, the page
refreshes after the configured pause. An empty clipboard sends nothing.

**Options > Speed test** times the download and decoding of AB8, ABM,
ABM3, GIF, PNG, and JPEG images. PNG and JPEG use the current page on
the WRP server. The other types use the server's sample picture.
Cancel or Esc stops the test. The result shows the fastest image type and its
time. ABM and ABM3 are black and white. Choose **Apply** to save that
image type or **Keep current** to keep your choice. The result includes
the formats the server could provide.

**File > Statistics** shows the last request after one has finished.
Request, Settings, and Response are groups laid out like [Info](info.md).
Statistics uses the same menu as the page. Closing Kyushiki closes
Statistics and Settings.

A download asks once before it is saved. Cancel on that question
leaves the page in place and does not create the folder. While the
file is received, a progress dialog shows how much has arrived.
Cancel or Esc on that dialog stops the download. A status line under
the page reads Downloading while the page or a file is arriving, and
Done with the elapsed time in seconds when the page is on screen.
That time includes loading and decoding the page image. Stop, cancel,
and a failed save show Stopped, Cancelled, or Failed. While the page is
taking keys, the right side of that line reads Keyboard: and echoes
the text you typed. A password is shown as stars. Backspace removes
the last character.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Ctrl+L | Move to the address field. |
| Return in the address | Open the address. |
| Ctrl+R | Reload the page. |
| F5 | Refresh the picture of the current page. |
| Alt+Left | Go back. |
| Esc | Stop the transfer, or ask the server to stop. |
| Ctrl+I | Show statistics for the last request. |
| Ctrl+Z / Ctrl+Y or Ctrl+Shift+Z | Undo or redo an edit in the address field. |
| Ctrl+X / Ctrl+C | Cut or copy the selection in the address field. |
| Ctrl+V | Send clipboard text to the page, or paste into the focused address field. |
| Ctrl+A | Select all text in the address field. |
| Ctrl+K | Send a line of text when the page is taking keys. |
| Ctrl+W | Close this window. |
| Tab / Shift+Tab | Move through the page and the toolbar. |
| Space / Page Down | Scroll down one page when the page is not taking keys. |
| Page Up | Scroll up one page when the page is not taking keys. |
| Arrow keys | Scroll a short step when the page is not taking keys. |

While the address field is focused, typing edits the address. The
shortcuts above still work. While the page is taking keys, typed
characters wait until you stop. Kyushiki then sends them and loads
the page again. Keys typed during that request wait until it finishes.
The arrow keys do not scroll.

See [General Shortcuts](shortcuts.md) for shared keys.
