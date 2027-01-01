# Kyushiki

Choose **DF > Applications > Kyushiki (Web renderer)** to open or
raise the browser. Pin it in [Settings](settings.md). On DOS, keep
KYUSHIKI.APP in APPS.

Kyushiki saves window size, position and maximized state on close or quit.
**Window > Restore** restores the previous size and position.

In **Options > Settings**, choose **Web Rendering Proxy (WRP)** or
**Page Render Protocol (PRP)**. Each has its own server and controls.
Both share the **Download location**. **OK** saves both profiles.
Switching protocols closes the page. **Cancel** keeps the page and settings.

If a page fails, check the address and choose Go to retry.

Press Ctrl+D or click the outlined star left of the address to save a page.
Click a filled star to remove a bookmark. See [Bookmarks](bookmarks.md)
for editing the list and choosing the first five menu entries.

## Page Render Protocol

Enter a PRP server such as `192.168.1.20:4173`. **Level 1** (default)
opens one page. **Level 2** adds tabs, Find, live updates, sign-in and
uploads. Check **File > Statistics** for the level and supported features.
Enable **Use TLS (WSS)** if supported. Otherwise traffic is unencrypted.

Press Ctrl+L, type an address or search words and press Return.
Pages start blank. The title bar reads "Kyushiki" or the page title
followed by " - Kyushiki". Failed requests keep the session open.
Disconnecting takes up to two seconds.

Changing level, server or TLS closes all pages. **Cancel** keeps them.
**Apply** starts blank. Offline changes leave you offline.

After a dropped connection, Level 2 tries once to resume if supported.
**Stop** cancels recovery. Press **Go** for a new session if offline.
Check the page before retrying. Input and transfers are never replayed.

After a resolution or color depth change, press **Go** without editing
the address. Level 2 servers with resume keep your tabs for 60 seconds.
Expired sessions reopen blank. A different address starts a new session.

Back and Forward follow page history. Reload fetches the document again.
The camera requests a new picture and becomes Stop during a load.
Scrolling and live updates keep navigation available. Commands wait
for the current reply. Pending Reload or Refresh requests count once.
Go replaces pending navigation. Click Stop or use **Navigate > Stop**
or Esc to stop loading this page and clear its queued navigation.
Other tabs and transfers continue. A picture update can still finish.

Check the site shown above a JavaScript message. Esc acknowledges an
alert or cancels a question. In a prompt, **OK** sends your answer
even if blank. **Cancel** sends no text.

Resize or zoom to change the viewport. The vertical scrollbar stays
visible even when the page fits. Use the wheel over a pane to scroll
it independently. Both bars track the page position.

With **Show contents while scrolling** on in [Settings](settings.md),
dragging a scrollbar moves the picture and exposes white edges. Pause
for one second to update the picture, even while holding the thumb.
With it off, release to scroll. Wait for the picture before clicking.
Page Up and Page Down move one screen immediately.

The pointer becomes a hand over links and an I-beam over text fields
when the server identifies them. Other page areas use the arrow.

Click a text field and wait for **KB** to become available. Type directly,
paste a single line or use **KB**. The KB dialog shows everything you
type, including passwords. PRP accepts printable
ASCII, Backspace and Return.

In **Settings**, choose **Typing delay** for either PRP level. Choose
100, 250, 500 (default), 750 or 1000 ms (1 second). Each character
restarts the delay. Kyushiki sends the text together when the delay
expires or the 255-character buffer fills. A special key such as Return
sends pending text first. Paste and KB send immediately. PRP never
echoes typed text in the footer.

Under **Options**, choose PNG, JPEG or still GIF. PNG and GIF have
separate **Colors** and **Dither** menus. Choose a palette to see the
effect of dithering. JPEG has a quality setting from 1 to 100.
Kyushiki saves each change and asks for a fresh picture without
disconnecting. Servers that ignore live preferences use the saved
settings on the next connection. **Zoom** offers 15 steps from 0.5
to 4.0, including 1.75. It updates the current view and saves your choice.
**Speed test** recommends the image format with the shortest combined
receive and decode time. It tests the same article in each format at the
largest page size for your screen. Your open page stays in place.
Choose **Apply** to save and use the format or **Keep current** to leave
your settings unchanged. **File > Statistics** shows the last page,
history, viewport, scroll position and image details.

The download prompt shows the filename. Confirm to save it in the
shared folder. Kyushiki only accepts downloads from the PRP server.
The progress dialog blocks other Finder actions until the download
finishes or you cancel it. While the server prepares the file, it shows **Waiting for
server...** for up to 60 seconds. Once data arrives, a 30-second
pause stops the transfer. Cancel or Esc removes the partial file and
keeps the page open.

## PRP Level 2

With a server configured, Kyushiki opens a blank page automatically
when you start it. To open another page, press Ctrl+N, click + at the
right of the tabs or choose **File > New Page**.
Select a tab or use **Navigate > Pages**. The active tab is white and
checked in the menu. Other tabs are light gray. **Refresh Page List**
requests the latest list.

Click x on a tab or use **File > Close Page** for the active tab.
The last tab stays open. **File > Close** ends the session. With multiple
pages open, choose **Close** to close all or **Cancel** to keep browsing.

The footer shows the protocol (WRP, PRP L1 or PRP L2) and status.

In **Options > Settings**, **OK** applies Level 2 changes without
reconnecting. **Cancel** discards them.

**Popup policy** controls new pages. Allow selects a popup after its
first snapshot. Block prevents popups. Same page opens the destination
in the requesting tab. You can have up to eight pages open.

Press Ctrl+F for **Edit > Find** below the tabs. Return searches or
advances. Previous goes back. Search wraps. Esc hides the bar. Clear
removes the query and highlight. Each tab remembers its query and bar.

If the server supports text selection, drag across page text and press
Ctrl+C to copy it to Finder. To copy a Find match, press Esc to return
to the page first. **Edit > Clear** removes the selection and keeps the
search. It does not delete text.

Ctrl+A selects the focused web field or, outside a field, the whole
document. **Edit > Select Document** includes off-screen text even
when a web field has focus. Cut is unavailable on the page.

Copy keeps tabs and line breaks. Empty selections, password fields and
selections over 32,000 UTF-8 bytes leave the clipboard unchanged.
Some programs may display non-ASCII text differently.

**Page updates** defaults to four per second. Choose Off for manual
refresh with F5. **Mouse updates** defaults to 20 per second. Off
suppresses hover but still allows clicks and drags.

**Inactive tabs in memory** keeps All (default) or the 0 to 7 most
recent background pictures in RAM. Choose 0 to keep only the current
picture. Older pictures move to disk at every display depth.
Lower display depths reduce memory use and disk traffic. Kyushiki
gives the selected tab priority while saving other pictures in the
background. Background updates still use network bandwidth. Close
tabs to free memory.

Only the selected tab updates its picture. Background titles still
update. Returning to a changed tab shows its saved picture while
Kyushiki requests a full update. During **Refreshing** you can switch
tabs. Wait to interact with the page. At **Retry F5**, press F5.

Failed saves keep the picture in RAM. Check Debug for details. If a
restore runs out of memory, free memory and reselect the tab.
Cache files contain page content. After a crash, close all Finder
instances before removing leftover KYnnnnnn.SWP files from
APPDATA/KYUSHIKI.APP/CACHE. Leave SETTINGS.INI and other files alone.

Open **File > Debug** and choose **Send input** beside Clear to send
a special key or set the button, click count and modifiers for the next
page click. Esc cancels an armed click.

A Basic sign-in prompt shows the realm supplied by the renderer. Check
the renderer and requesting page before entering credentials. The
username stays visible. Password shows a star for each character.
Choose Login to submit or Cancel to dismiss the request.

When a page asks for an upload, select a file up to 32 MiB and choose
**Upload**. Esc closes the picker without sending a file. During transfer,
Cancel stops sending data. The server may already have received part of
the file.

## Debug

Open **File > Debug** before connecting to see up to 128 recent messages.
**In**, **Out** and **Images** show or hide incoming messages, outgoing
messages and image receipts independently. The list shows image sizes
and byte counts. Long messages wrap. Scroll to the bottom to follow new
messages.

Debug shows PRP messages, WRP request URLs and posted text.
Page input can include passwords. Debug hides tokens, prompt defaults
and answers. **Show auth** reveals any retained PRP sign-in details.
Disconnecting discards those details. **Clear** removes all rows,
including hidden ones, and turns off Show auth.

Only sign in through a renderer you trust. The PRP server receives
the username and password. WSS protects the connection to the renderer.
The renderer may still connect to the website over plain HTTP.

Close Debug before sharing your screen. This discards the list
and leaves the page open.

## Web Rendering Proxy

Download the WRP server from its GitHub releases page.
https://github.com/tenox7/wrp/releases

The first time the server is empty, Settings opens before the page.
Enter the server as a host or host and port, such as `wrp.example:8080`.
Type `https://` when the server uses HTTPS. Leave the scheme off for
HTTP. An empty server cannot load a page. Cancel leaves the window open.
When you save a new WRP server address, choose **Run test** to check image
speed or **Skip** to start browsing.

Type an address and press **Go** or Return. **KB**, beside Go, sends
text when the page is taking keys. A name without `http://` or
`https://` is sent as you typed it. The server may treat that as a
search. When a page opens, the address changes to that page.
The toolbar uses the same icons as PRP. Forward stays disabled
because WRP has no Forward command. The camera changes to Stop
while loading. The **Navigate** menu includes **Back**, **Stop**,
**Reload**, and **Refresh**. Choose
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
colors, dither, zoom, and JPEG quality. Those choices are saved and the
page is captured again. For GIF, PNG and AB8, choose the color count
and whether to dither all pixels, photos only or none. AB8, ABM, and ABM3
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

These shortcuts work with both protocols unless marked otherwise.

| Shortcut | Action |
| --- | --- |
| Ctrl+D | Add the displayed page as a bookmark. |
| Ctrl+L | Move to the address field. |
| Return in the address | Open the address. |
| Ctrl+R | Reload the page. |
| F5 | Refresh the picture of the current page. |
| Alt+Left | Go back. |
| Alt+Right | Go forward (PRP). |
| Esc | Stop loading, acknowledge an alert or cancel a question. |
| Ctrl+I | Show statistics for the last request. |
| Ctrl+Z / Ctrl+Y or Ctrl+Shift+Z | Undo or redo an edit in the address or Find field. |
| Ctrl+X | Cut selected text in the address or Find field. |
| Ctrl+C | Copy selected address, Find or PRP Level 2 page text. |
| Ctrl+V | Send clipboard text to the page, or paste into the address or Find field. |
| Ctrl+A | Select all in the address, Find, focused web field or PRP Level 2 page. |
| Ctrl+N | Open a new page (PRP Level 2). |
| Ctrl+1 through Ctrl+8 | Select a tab from left to right (PRP Level 2). |
| Ctrl+0 | Select the last open tab (PRP Level 2). |
| Ctrl+F | Find in the current page (PRP Level 2). |
| Return in Find | Search or advance to the next match. |
| Esc in Find | Hide Find and keep the query. |
| Ctrl+K | Send a line of text when the page is taking keys. |
| Ctrl+W | Close this window. |
| Tab / Shift+Tab | Move through the page and the toolbar. |
| Space | Scroll down when the WRP page is not taking keys. |
| Page Down | Scroll down one page. |
| Page Up | Scroll up one page. |
| Arrow keys | Scroll a short step when the page is not taking keys. |

While the address field is focused, typing edits the address. The
shortcuts above still work. On WRP pages that take keys, typed
characters wait until you stop. Kyushiki then sends them and loads
the page again. Keys typed during that request wait until it finishes.
The arrow keys do not scroll.

See [General Shortcuts](shortcuts.md) for shared keys.
