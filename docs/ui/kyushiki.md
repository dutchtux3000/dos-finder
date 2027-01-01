# Kyushiki

One document window, initially titled Kyushiki, first opened at 440 by 280 and cascaded
with the other document windows. The minimum is 320 by 140. Choosing
the application again raises the existing window.

On close or Finder shutdown, save the normal frame and maximized state
in Kyushiki's SETTINGS.INI as `window=x,y,width,height,maximized`. Both
protocols share this setting. On launch, fit the normal frame to the current
screen before applying maximization so Restore stays on screen.

The menu bar is DF, File, Edit, Navigate, Bookmarks, Options, Window, and Help. File is Statistics
(Ctrl+I), Debug and Close (Ctrl+W). Statistics becomes available after a WRP request finishes or a PRP
snapshot is displayed. Statistics, Debug and Bookmarks retain the browser bar.

PRP uses `<title> - Kyushiki` for the displayed page. Shorten the title
to keep the suffix visible. WRP and untitled pages use Kyushiki alone.

When launched with PRP Level 2 and a saved server, Kyushiki connects
immediately. The initial PAGE supplies the first blank tab. Raising an
existing window keeps its session and tabs. WRP and PRP Level 1 still
wait for Go.

PRP Level 2 adds **File > New Page** (Ctrl+N) and **File > Close Page**.
**Navigate > Pages** follows Address and a separator. It lists Refresh Page
List and up to eight page titles with a check beside the active page.
The shared tabs below the address use a maximum width of 128 px each.
Click a title or press Ctrl+1 through Ctrl+8 in visual order. Ctrl+0
selects the last tab. The + at the right edge of the window opens a page. Each x closes its own
page after server confirmation and is hidden on the last remaining tab. **Popup policy** offers Allow, Block and Same page.
Allow selects each new popup after its first complete snapshot.
File > Close in the browser ends the whole session. With more than one
page open, closing the browser or quitting Finder asks "Close Kyushiki
and all open pages?" Cancel or Esc keeps the session open. Close or
Return ends it.

**Page updates** offers Off and 1 through 30 updates per second
per page. The default row reads **4 (default)**. A change applies to the
current connection if the server supports updates. Zoom changes all pages
while preserving each viewport size. Image settings refresh the visible
page and require a full picture on each other page's next snapshot.

**Mouse updates** sets the local hover rate from 1 through 30
per second, with 20 as the default. Off suppresses hover. Press and drag
still sends movement and releases at the page edge if the pointer leaves.
Links show a hand and text fields show an I-beam. The server handles clicks.

In **File > Debug**, **Send input** opens a dialog for a button, click count, key and
Shift, Ctrl, Alt or Meta. With Pointer selected, Send arms the next page
click. Esc cancels it. A named key needs a focused remote field.

**Edit > Find** (Ctrl+F) opens a row below the tabs when the server
offers search. Each page remembers whether its Find row is open.
Find appears above a separator and Keyboard in Edit.
Enter searches, then advances. Previous and Next wrap.
Clear removes the highlight and empties the field. Esc hides the row and
retains that page's query and match count. The server draws the highlight.

When Level 2 negotiates selection, **Edit > Select All** (Ctrl+A) selects
the focused web editor or the whole page. **Select Document** follows
Select All and always targets the document. **Copy** (Ctrl+C) and **Clear**
require a nonempty selection on the ready page. Clear collapses it without
deleting text or clearing Find. Cut stays disabled on the page. Address
and Find fields retain local editing priority.

Only a requested Copy on the active page writes to Finder's clipboard.
Preserve UTF-8 bytes, tabs and line breaks. Ignore late replies after focus
moves away. Empty replies, embedded NULs and replies over 32,000 bytes
leave the clipboard unchanged.

Only the selected tab applies patches. Kyushiki keeps the displayed image
until the snapshot completes. Background tabs still process titles, controls,
cursor maps and scroll positions. A background change notice or frame marks
the tab for a full refresh on selection. A clean tab needs no new request.

While **Refreshing**, the last saved picture is a preview. Page input
stays disabled until a complete replacement and matching map arrive.
Tab selection remains available. **Retry F5** requests another full frame
if recovery failed.
PRP stores color pictures at 4 bits per pixel in 16-color modes and
8 bits in 256-color modes. 15- and 16-bit displays use two bytes per pixel.
24-bit displays use three and 32-bit displays use four.
Exact black-and-white pictures can use one bit.
A display mode change drops the stored pictures. Press Go to reconnect.
With Level 2 resume negotiated, the browser disconnects without QUIT and
keeps the session ID and page views in memory. Go with the unchanged
address requests fresh snapshots of the retained tabs. If the server
rejects the ID, start a blank session. Changing the address, server,
TLS setting or level, or closing the window, bypasses recovery.

At Level 2 the address bar identifies the requesting
page number and renderer while a prompt is open. Authentication uses
the shared Login dialog with a visible username and a masked password.
The realm comes from the renderer and does not verify the destination. The file picker uses
**Upload** for its action. Select one local file up to 32 MiB. Esc before
submission cancels the chooser. Cancel during progress stops the POST.

When the Level 2 server supports resume, unexpected loss shows **Resuming**.
**Stop** cancels the attempt. The browser restores the selected page if
it survives and waits for fresh pictures. Pending input and transfers
are discarded. After expiry or takeover, **Go** starts a fresh session.

## Bookmarks

The outlined star between Refresh and Address opens the same form as
**Bookmarks > Add as bookmark** (Ctrl+D). A filled star asks to remove
the first matching bookmark. WRP and both PRP levels share the
list. The star fills when the displayed URL matches any saved entry.
The first five saved names follow **Bookmarks > Bookmarks** and a
separator. With no entries, omit the separator.

**Bookmarks > Bookmarks** opens or raises a resizable window. It opens at
520 by 249, with a minimum of 320 by 137 and a zoom box.
The 20 px toolbar has compact Add, Remove and Edit buttons on the left
and the Settings Up and Down arrows on the right. Name and URL stay fixed
above the rows.
The viewport initially shows 12 rows and always has a vertical scrollbar. Double-click
or Return opens the selection in the browser. Delete asks to remove it.
Esc or Ctrl+W closes the list. In Add and Edit, Return in a field saves
and Esc cancels. F1 opens the Bookmarks topic. See the
[editor drilldown](../KYUSHIKI-BOOKMARKS-DRILLDOWN.md) for focus, priority
and file handling.

## Page load errors

WRP and PRP draw load errors in a nonmodal box centered in the visible
page area below the toolbar, tabs and Find. Use Finder's modal frame and
shadow with centered PC8x8 text. Wrap long messages and truncate the last
line with an ellipsis when space runs out. The box hides pointer targets
under it. Keep the rendered pixels intact for repaint, scrolling and tab
restoration. Status and keyboard feedback belong in the footer.

## Settings and protocol selection

The centered Settings dialog has a General group with the
protocol pulldown and shared Download location field and folder picker.
The second group swaps in place. Web Rendering Proxy (WRP) shows Server
and After typing in seconds. Page Render Protocol (PRP) shows Server,
a Level pulldown with Level 1 (default) and Level 2, and Use TLS (WSS).
WRP uses 432 by 268. PRP uses 432 by 296 for Level 1 and 432 by 408
for Level 2. Level 2 adds Popup policy, Page updates and Mouse updates
below TLS. Both levels include **Typing delay**. Choose 100, 250,
500 (default), 750 or 1000 ms (1 second). The change applies to new
typing without reconnecting. Level 2 ends with **Inactive tabs in memory**.
Choose All (default) or 0 through 7. The preference persists across levels
and protocols. The active picture is excluded from the count. Older pictures
move to the [page cache](../PRP-PAGE-SWAP-DRILLDOWN.md) at every depth.
A tab awaiting disk I/O shows a neutral viewport and **Restoring**.
These pulldowns each use the standard choice list. Rate lists scroll
on small displays. OK applies supported changes live. Cancel discards them.
Tab skips hidden controls. Applying a change of level, server or TLS
to a live PRP connection asks before closing all pages. Cancel returns
to Settings. Apply starts a fresh blank session if a server is configured.
Lists open over their buttons when space permits with 16 px rows. Click a row or
drag directly to it. Arrow keys move the highlight and Return selects
the highlighted row. Esc dismisses an open list. With the lists closed,
OK saves both drafts and Cancel or Esc discards them. See the
[approved layout](../PRP-DRILLDOWN.md#approved-settings-layout).

## Debug

File > Debug opens or raises a 576 by 344 modeless document window.
It resizes down to 416 by 120. The read-only list uses the normal arrow
cursor. The toolbar uses PC6x8 for In, Out, Images, Show auth,
Send input and Clear. Send input is enabled for a ready Level 2 page. The list
uses Finder's PC8x8 headings and PC6x8 rows with 4 px left padding.
Time, Prot. and In/Out occupy 64, 48 and 56 px. Message fills the rest.
The 20 px toolbar ends with a full-width double rule. Clear sits 8 px
from the right frame. The list starts below the toolbar with a 16 px
heading row beside the scrollbar's up arrow. A single rule separates
the headings from the 16 px message rows. The dividers run continuously
through the headings and messages. Only the message rows scroll.
Wrap long messages within the Message column. Keep ordinary PRP text
and WRP requests visible. Mask session and grant secrets, prompt defaults and answers. Show auth
temporarily reveals PRP AUTH and AUTHREQ details. Clear, close and
disconnect discard those details and reset Show auth. Retain up to 128
messages and 512 KiB of text in memory until cleared or closed. Image rows are receipts. Closing the browser
also closes Debug.

## JavaScript dialogs at both PRP levels

Use the standard modal frame. Put the site origin, including its port,
on a separate line above the plain message. Alerts have OK. Confirmations
and prompts have Cancel and OK. Select the prompt default for replacement.
Return in the field accepts even an empty value. Esc acknowledges an alert
and cancels either question. Dismiss a withdrawn dialog without replying.

The dialog uses Finder's 239-byte message area and 255-byte single-line
field. Mark shortened messages with an ellipsis. Reject an oversized
origin or default with a warning. Preserve the original value when a
default containing characters outside the display alphabet is unchanged.

## PRP Level 1

The 20 px toolbar has four 23 by 15 px glyph buttons with 4 px gaps,
the bookmark star, Address, Go and KB. Back and Forward follow HISTORY. Reload requests
a document reload. The Refresh camera requests a new capture and
becomes Stop during connection, explicit navigation, manual capture and
recovery. Both PRP levels use the last complete snapshot for history,
bookmark and keyboard availability. Scroll, mouse, typing, resize and
automatic updates keep the camera visible. Navigate > Stop and Esc also
cover pending replies during these updates. On an active connection,
Stop sends `STOP page_id` immediately without confirmation. Clear only
that tab's queued navigation. Continue reading the remaining document,
including any picture already in flight. Other tabs and transfers stay open.
A cancelled navigation before loading starts may have no reply.

Queue navigation on its own tab until the protocol can send it. Go replaces
pending navigation. Combine repeated pending Reload or Refresh requests.
Dispatch navigation before hover, scroll and resize. Keep page clicks
blocked on incomplete or displaced pictures.

The fixed 16 px footer reserves 136 px for PRP status. A drawn rule separates
WRP, PRP L1 or PRP L2 from the message. A
horizontal scrollbar can share the rest with the resize box. The
vertical scrollbar always occupies 16 px, including before the first
request. A change in page height alone never triggers VIEW.
Settled size and zoom changes request VIEW. With live scrolling on,
move the cached frame from its SIZE position along both axes and leave
uncovered areas white. Otherwise keep it fixed. Send one SCROLL after
one second without scrollbar movement, including a pause during
a live drag. With live scrolling off, thumb release commits the position
and starts the delay. Keyboard scrolling remains immediate. Preserve newer
local movement across incoming frames. Otherwise apply both SIZE offsets
without sending SCROLL. Older servers can omit the offsets. In that case
keep the local position within the new document bounds.

When scroll is negotiated, send each wheel notch over the rendered page
as a signed 48-pixel movement at the pointer's viewport coordinates.
Both axes work even when the document fits. Leave the picture and thumbs
in place until the server reports a change. Ignore wheel input over chrome.

Display PNG, JPEG or still GIF after the complete snapshot. Send
viewport clicks and focus-gated single-line ASCII input. KB shows plain text.
Use the displayed frame's AREA rectangles for the hand over links and
the I-beam over text inputs. Other page areas use the normal arrow.
Statistics shows the selected profile, the features accepted by both
peers and the last completed page. Feature names wrap to a second row.
The session id stays private. Speed test asks for the same article in each
negotiated format. Use the maximized window's page area, excluding the
frame, title, address row, Level 2 tabs and footer. Ignore temporary Find
and scrollbar space. Cap the result at 1920 by 1080 and keep it fixed for
the run. On a 640 by 480 screen this gives 634 by 399 at Level 1 and
634 by 379 at Level 2. The dialog shows the size, receive and decode
times and offers the format with the lowest total. Ties favor the current
format. Keep current leaves preferences unchanged. Apply uses the same
live preference change as the Image type menu. PNG and GIF enable Colors
and Dither. JPEG enables quality. Saved changes send live PREFER lines
and one REFRESH without disconnecting. Servers that only read preferences
during the handshake apply them on the next connection. Zoom uses VIEW. PRP has its own
zoom menu with 0.5 through 1.3 in steps of 0.1, then 1.5, 1.75, 2.0,
2.5, 3.0 and 4.0. WRP retains its original menu. A failed VIEW does
not repeat on idle. A new zoom or resize can proceed immediately.

Accept one same-origin file grant at a time. Show the offered filename
in the confirmation and the destination filename during the GET.
Show Waiting for server... until data arrives, then the received byte
count. Animate the progress bar when the size is unknown. Keep progress
modal between transfer steps, including while waiting for data. Cancel or Esc discards
the temporary file while the browser keeps servicing PRP.

## WRP controls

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

Options is Settings, Image type, Colors, Zoom, JPEG quality, Dither and
Speed test. Colors and Dither are enabled for GIF, PNG and AB8. WRP
combines the palette and dither hint in one wire value. JPEG enables quality.
A checked row is the value stored in APPDATA/KYUSHIKI.APP/SETTINGS.INI.

Speed test is enabled when a server address is saved and Kyushiki is
idle. The shared progress dialog advances through AB8, ABM, ABM3, GIF,
PNG, and JPEG. Cancel or Esc stops the test. A result dialog
shows the fastest image type and its time, with Keep current and Apply.
Saving a new server address offers Skip and Run test after Settings closes.

The fixed 20 px header uses the same double rule and five glyph buttons
as PRP. Forward stays disabled. Refresh becomes Stop while loading.
The scrolling address, Go and KB use PC6x8. KB is the
same width as Go and sits to the right of Go. It is dotted unless the page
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

Statistics is a bound window
and keeps this menu. It is 400 px wide, the Info width, and as tall as
its three groups. It opens centered, clamped below the menu bar.
Request, Settings, and Response are PC8x8 group frames. Rows use the
Info colon layout: PC8x8 labels, PC6x8 values, 16 px apart. A long
value ends in an ellipsis. Closing Kyushiki closes both. F1
in any of the three opens the Kyushiki Help topic. There is no session
restore and no file association.
