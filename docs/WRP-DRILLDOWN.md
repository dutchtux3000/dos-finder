# Kyushiki (WRP client) drilldown

Drilldown, 2026-12-15. This records how a Web Rendering Proxy client
fits into DOS Finder. No application code is part of this step.

The protocol comes from
[the dedicated client specification](references/wrp/wrp_dedicated_client_specification.md)
and
[the Archaic technical reference](references/wrp/wrp_archaic_technical_reference.md).
Those describe `tenox7/wrp` current master and the native `tenox7/archaic`
client. File download is the server's `/dl/` redirect, which those notes
leave out and which this client must handle.

Finder stays one program. The client is an on-demand app, the same shape
as Viewer and the Text Editor. [APPS.md](APPS.md) and
[ON-DEMAND-APPS.md](ON-DEMAND-APPS.md) stay the boundary.

## Recommendation

Ship one window, `APPS/KYUSHIKI.APP`, that talks to a WRP server the user
names inside the app. The application name is Kyushiki (WRP client).
Draw the page as an image in the window body. Scroll that image locally.
Send clicks and keystrokes back to the server.

Use the curl library Finder already builds. Turn HTTP and HTTPS back on
in that library. Leave FTP as it is. The WRP host is an app setting in
`APPDATA/KYUSHIKI.APP/SETTINGS.INI`. It does not appear in the Settings
window.

The first version is graphical ISMAP with row slices (`sl=1`). The page
image can be ABM, ABM3, AB8, GIF, PNG, or JPEG. Simple HTML mode stays
out of this version. Proxy mode and Archaic's self-update stay out as well.

## What this client is

WRP runs on a modern machine. It loads the real page in Chromium and
sends the DOS machine a picture of that page, plus a click map. Finder
does not parse HTML, run JavaScript, or speak TLS to the web site. It
speaks ordinary HTTP or HTTPS to the WRP host only.

One WRP process has one browser tab. A second Finder window would fight
that same tab. Opening Kyushiki again raises the window that is already open.

The app does not claim file extensions and does not appear in Open With.
It is not a factory pin. The user starts it from DF > Applications, from
a pin they add themselves, or by opening the bundle.

## Application shape

| Piece | Choice |
| --- | --- |
| Bundle | `APPS/KYUSHIKI.APP/` with `MANIFEST.INI` and `MAIN.APP` |
| DOS | `sdk/kyushiki.mk` builds `MAIN.APP`. `FINDUI.EXE` does not link the window |
| Linux | `finder-linux` links the provider, the same way it links Viewer |
| ABI | `NativeABI=1`, same as Viewer. The public SDK still cannot blit a picture or host a text field |
| Export | `_finder_app_v1` |
| Display name | `Kyushiki (WRP client)` |
| Window title | `Kyushiki` |
| Menu bar | DF, File, Options, Window, Help |
| Settings file | `APPDATA/KYUSHIKI.APP/SETTINGS.INI` through `app_storage` |
| Help | `assets/help/kyushiki.md`, linked from General Shortcuts |

`KYUSHIKI.APP` is a legal 8.3 directory name. `KYUSHIKI` is eight
characters. Linux discovery and the DOS catalog use that id. The
Applications list and the catalog keep the full display name,
Kyushiki (WRP client). A long menu row clips, and the full name stays
in the catalog. A missing bundle stays missing. There is no resident
fallback and no synthetic catalog row.

The full menu is defined under [Menus](#menus). Settings… is a window
owned by the app. It holds the WRP host, the download folder, and the
typing refresh. Window and Help stay the shared menus from
`src/host/menuutil.c`.

Sources live in `src/apps/kyushiki/`. The installer file list, `scripts/run-dosbox.sh`,
and `scripts/release.py` gain the bundle the same way they gained Viewer.
The gallery and `INSTALL.EXE` do not link it.

## Curl

`scripts/build-ftp.sh` builds one static libcurl for Linux and one for
DOS. The DOS image is `MODULES/CURL.DXE`, loaded with `NETWORK.DXE`.
The configure step turns protocols off in a loop:

```sh
for proto in DICT FILE GOPHER HTTP IMAP LDAP LDAPS MQTT POP3 RTSP \
             SMTP IPFS TELNET TFTP WEBSOCKETS; do
    set -- "$@" "-DCURL_DISABLE_$proto=ON"
done
```

`CURL_DISABLE_HTTP` removes HTTP and HTTPS together. FTP and FTPS stay,
which is why the FTP client works. Mbed TLS and `CACERT.PEM` are already
in the build. The easy API in `src/platform/curl_dxe.h` can already set
options, perform a transfer, read info, and build a header list.

The library change is to drop `HTTP` from that disable list and rebuild
both libcurl archives and `CURL.DXE`. Proxy, dict, file, mail, and the
other protocols stay disabled. `CURL_DISABLE_PROXY` stays on. This client
connects to the WRP host. It does not use `/proxy.pac` and it does not
act as an HTTP proxy.

FTP already reference-counts `CURL.DXE` inside `src/net/ftp.c`. Kyushiki uses
that same acquire and release path so a browser session and an FTP
session share one image, one `curl_global_init`, and one cleanup when
the last user finishes. A second copy of the curl globals would fight
the first.

HTTPS to the WRP host uses the CA bundle FTP already points at. Plain
`http://` to the host skips certificate checks. The pages the user types
may themselves be `https://`. Chromium on the WRP server fetches those.
Finder only fetches the WRP host.

A transfer that the user stops returns from the progress callback. The
existing easy handle is enough for that. No new curl symbols are required
for GET, POST, headers, or the redirect URL.

## Window

The frame is a normal document window: title bar, close box, grow box,
zoom box, and a vertical scrollbar when the page is taller than the
body. The first open uses the document size, 440×280, and the shared
cascade. The minimum stays large enough for the toolbar.

The content header is the same 20 px strip as a folder info strip and
the Viewer header (`UI_INFOSTRIP_H`). It uses PC6x8, the editor's double
rule, and compact controls inset 3 px from the top of the strip. Dialog
buttons are 20 px tall and would consume the strip, so these controls
stay the compact header size.

Left to right:

1. Back
2. Stop
3. Reload
4. The address field, taking the remaining width
5. Go
6. KB, the same 28 px width as Go, immediately to its right

The address field is a normal `UiTextField`. It holds 255 bytes and
scrolls, the same limit as other Finder name fields. Enter in the field
is Go. The field shows the URL of the page WRP last landed on after each
response.

The body under the strip is the decoded slice. Clicks in the body are
page clicks. Clicks on the toolbar are the buttons and the field.

The status bar is the bottom 16 px of the content, the same height as
a horizontal scrollbar. The page ends above it. The bar reads
Downloading while a page or a file is arriving, and adds the received
size when that is known. It reads Done in with the elapsed time in
seconds when the page is shown. That time covers the page request,
slice request and decoding. A scroll update times the slice alone. Stopped,
Cancelled, and Failed replace that line when the transfer does not
finish.

The title is `Kyushiki`. While a page is loading the title stays `Kyushiki` and
Stop is the control that abandons the transfer.

## Toolbar actions

Each navigation is one request to `GET /` on the WRP host. The client
always sends `sl=1`, `m=ismap`, the current `w`, `h`, `c`, `t`, and `z`.
`w` and `h` are the body size in pixels, measured after the strip, the
status bar, and the scrollbar. Resizing the window sends a new capture at the new size.

| Control | Request |
| --- | --- |
| Go, or Enter in the address field | `url=` set to the field. A value that does not start with `http` is sent as typed. WRP treats that as a search. |
| Back | `Fn=Bk` |
| Stop | Aborts the curl transfer in progress. A finished press with no transfer in flight sends `Fn=St`, which recaptures the current page. |
| Reload | `Fn=Re` |

The response is the small HTML wrapper. The client reads three things
out of it and ignores the rest of the page:

- `href` of the `<a>` that points at `/map/...`
- `src` and `height` of the `<img ... ismap>`
- `value` of the input named `url` (the visible address field, or a hidden field). When that value is empty, the `Url:` text in the image `alt`
- `value` of the hidden input `name="kb"` (`text`, `password`, or `none`)

`height` is the full page height, `total_h`. The scrollbar runs from 0
to `max(0, total_h - body_height)`. Scroll position resets to 0 when the
map URL changes.

The picture itself is a second request,
`GET <img src>?y=<scroll>&h=<body height>`, with
`Accept` set from the Options image type. The decoder trusts the height
in the image header. A short image means the slice hit the bottom of the
page.

A click at `(x, y)` in the body sends
`GET <map href>?<x>,<y + scroll>`. The response is a new HTML wrapper.
The client repeats the parse and fetches the top slice.

The server can answer a Go, Back, Reload, Stop, or click with
`302` and `Location: /dl/<id>` instead of HTML. That path is the
download flow below. Finder does not follow that redirect inside the
page request.

## Keyboard

When `kb` is `text` or `password`, typed characters stay local until
the typing pause ends. They are not posted on each key. The right side
of the status bar reads `Keyboard:` and those characters as they are
typed. The whole seconds until the pending keys are posted appear in
parentheses after the text, as in `Keyboard: hello (3s)`. The countdown
restarts when the user types again. A password is stars
there and along the bottom of the page.
Backspace removes the last unsent character, or queues a backspace when
that character was already sent. After the user stops for the
typing-refresh seconds (default 3), the client posts one
`application/x-www-form-urlencoded` body to `POST /keys` with `k` set
to the unsent characters. WRP types them into the focused box and does
not return a new picture. The client then sends `Fn=St` and recaptures.
Keys typed while a request is in progress stay in the buffer. When the
request finishes, the pause starts again. Zero sends the buffer at once
and does not recapture. Return flushes the buffer, sends `Fn=Rt`, and
recaptures without waiting. The settings window sets that delay, under
the download folder.

Edit > Keyboard, Ctrl+K, and the KB button beside Go ask for a line
of text when `kb` is `text` or `password`. Send appends that line and
posts the buffer at once, with the same percent-encoding as typed keys.
Cancel and an empty line send nothing. The line does not press Return.
The idle recapture starts after the post. The post does not change the
Downloading line and does not show the progress arrow. The keyboard
text stays on the right of the status bar. KB is drawn
disabled, and a click does nothing, when `kb` is `none`. That is the
page condition used by the Keyboard menu row.

Outside the address field, Edit > Paste posts clipboard text as `k`
to `/keys` immediately, with unsent keys before the pasted text. An
empty clipboard leaves the typing countdown alone. Edit > Paste and
Ctrl+V paste into the local address when it has focus.

When `kb` is `none`, Space, Page Up, and Page Down scroll the local
picture. Arrow keys scroll one step. Those keys are not posted to `/keys`.

Ctrl+L focuses the address field. Ctrl+R is Reload. Alt+Left is Back.
Ctrl+I opens Statistics. Ctrl+K opens Keyboard. Ctrl+W closes the
window. Esc is Stop.

The Help topic gets a Shortcut / Action table for this set, linked from
General Shortcuts.

## Menus

The bar while Kyushiki is front is DF, File, Edit, Navigate, Options,
Window, and Help. DF, Window, and Help are the shared menus.
A checked Options row is written to `SETTINGS.INI`
when chosen. A failed write reports `Cannot save Kyushiki settings.`
and keeps the previous value.

### DF

The glyph menu from `menu_build_df`:

| Item | Shortcut | Action |
| --- | --- | --- |
| About DOS Finder | | Opens About. |
| Pinned apps, then Applications | | Pins in saved order. Applications opens the submenu of every installed app. |
| Settings | | Opens Finder Settings. |
| Search | Alt+F7 | Opens Search. |
| DOS Command Shell | | Disabled when Finder is not on DOS. |
| Quit to DOS | Ctrl+Q | Quits Finder. |

Separators sit where `menu_build_df` already draws them: under About,
under the application list, and under DOS Command Shell.

### File

| Item | Shortcut | Action |
| --- | --- | --- |
| Statistics | Ctrl+I | Opens the Statistics dialog. Disabled until a page request has finished. |
| Close | Ctrl+W | Closes Kyushiki. |

A separator sits between Statistics and Close.

### Edit

| Item | Shortcut | Action |
| --- | --- | --- |
| Undo | Ctrl+Z | Undoes an edit when the address has focus and has an undo step. |
| Redo | Ctrl+Y or Ctrl+Shift+Z | Redoes an edit when the address has focus and has a redo step. |
| Cut | Ctrl+X | Cuts the selection in the focused address. |
| Copy | Ctrl+C | Copies the selection in the focused address. |
| Paste | Ctrl+V | Pastes into the focused address. Outside the address it posts to `/keys` when the page takes keys and the client is idle. |
| Clear | | Deletes the selection in the focused address. |
| Select All | Ctrl+A | Selects the text in the focused address. |
| Keyboard | Ctrl+K | Asks for a line of text and posts it to `/keys`. Enabled when the page takes keys and the client is idle. |

Separators sit after Redo and Select All.

### Options

| Item | Shortcut | Action |
| --- | --- | --- |
| Settings… | | Opens the Kyushiki settings window. |
| Image type | | Submenu. The current type is checked. |
| Colors | | Submenu. The current colors value is checked. Disabled unless the type is GIF or AB8. |
| Zoom | | Submenu. The current zoom is checked. |
| JPEG quality… | | Asks for 1–100. Disabled unless the type is JPEG. |
| Speed test | | Times the download and decoding of AB8, ABM, ABM3, GIF, PNG, and JPEG. Enabled once a server is saved. |

A separator sits under Settings…. Another sits under JPEG quality….

Image type rows, in order: AB8, ABM, ABM3, GIF, PNG, JPEG. Stored as
`type` and sent as `t` and `Accept`.

Colors rows, in order: `2p`, `2d`, `2n`, `16d`, `16n`, `216n`, `256d`.
Stored as `colors` and sent as `c`. ABM and ABM3 ignore this value
because they are 1-bit.

Zoom rows, in order: `0.7`, `0.8`, `0.9`, `1.0`, `1.1`, `1.2`, `1.3`.
Stored as `zoom` and sent as `z`.

JPEG quality is stored as `quality` and sent as `q`. The default is 75.

Speed test requests `/archaic-test` at the current viewport size for
AB8, ABM, ABM3, and GIF. PNG and JPEG use the top slice of a fresh
capture of the current WRP page. The benchmark times the slice transfer
and decode after the capture prepares the image URL. The progress bar advances
as each format is tested. Cancel or Esc stops it. Invalid or fallback
images are skipped. The result shows the fastest successful type and
its time. Apply saves it as the image type. Keep current leaves the type
as it was. With no valid result, Kyushiki shows an error.

### Window

The shared Window menu. The zoom row, then Desktop, then a separator,
then one row for each open window. The front window is checked. An empty
list shows one disabled Empty row.

### Help

| Item | Shortcut | Action |
| --- | --- | --- |
| Help | F1 | Opens the Kyushiki Help topic. |
| First time use | | Opens the first-use guide. |
| General Shortcuts | | Opens the shortcuts topic. |

## Settings window

Settings… opens the app's settings window. It is not a page in Finder's
Settings window, and it writes no key in `FINDER.INI`. The dialog is
centered on the screen. If that would cover the menu bar, the top stops
at the menu bar. A 1 px rule spans the content above OK and Cancel, and
those buttons are centered in the footer the same way as Finder Settings.
The fields are in this order:

1. Server. `host` or `host:port`. The scheme is `http` unless the user
   types `https://`. An empty host refuses Go. The first time the app
   opens with an empty `host`, it opens this window before it shows an
   empty page. Cancel leaves the Kyushiki window open and leaves Go
   unable to run until a host is saved. Saving a new address asks whether
   to run the speed test. Skip keeps the server and current image type.
2. Download. A logical folder path. The button is the square folder
   button Search uses, and it calls `fileui_pick_folder`. An empty
   field means the default below. The field is stored as `download`.
3. After typing. Whole seconds after the last key before the unsent
   characters are posted and the page is recaptured. The label is
   After typing, in PC8x14. Under the field, PC6x8 reads
   "Seconds after you stop typing. 0 turns this off."
   Stored as `refresh`. The default is 3. `0` sends each key at once
   and does not recapture. A value that is not a whole number from 0
   through 60 keeps the previous value. This number is not sent to WRP.

Width, height, and `sl=1` come from the window. They are not menu rows.
The form's `K` box, Backspace, and Return buttons are the keyboard path
above. Up and Down on the server form stay unused because `sl=1` scrolls
locally.

Default image type is AB8 when `GrNumColors()` is greater than 2, and
ABM on a monochrome screen. Default colors follow the screen: `16n`
when `GrNumColors()` is below 256, and `216n` otherwise. Default zoom
is `1.0`. Default typing refresh is 3 seconds.

Changing type, colors, zoom, or JPEG quality recaptures the current page
when one is loaded. Changing typing refresh waits for the next pause in
typing.

## Statistics

File > Statistics opens one dialog titled Statistics. Choosing it again
raises that dialog. It is 400 px wide, the Info width, and tall enough
for its groups. It opens centered and stays below the menu bar. It has
a close box and no grow box. Request, Settings, and Response are the
Info group frames. The rows use the Info colon layout. An unknown value
is a dash. A long value ends in an ellipsis.

The dialog shows the latest finished page request and updates when a
later request finishes while it is open. A request that fails still
fills the rows that are known and puts the error in Status.

| Group | Rows |
| --- | --- |
| Request | Host, Action, URL, Status, Time |
| Settings | Image type, Colors, Zoom, Width, Height, Mode, Slices, Typing refresh |
| Response | Page URL, Page height, Image, Format, Image size, Focus |

Action is Go, Back, Stop, Reload, Click, or Recapture. Mode is ISMAP.
Slices is Yes. Typing refresh is the seconds stored in settings, or Off
when that value is 0. Format is the slice `Content-Type`. Image size
uses the Finder size form (`40B`, `64.00KB`). Focus is `text`,
`password`, or `none`. Time
is the page request duration. Width and Height are the `w` and `h` that
were sent.

## Download

WRP's `navigate` watches Chromium for a file download. On a hit it
answers the page request with `302` and `Location: /dl/<id>`. That
`Location` is only the id. The file name arrives later, on
`GET /dl/<id>`, in `Content-Disposition`. The server then drops its copy.

Because the redirect has no file name, Finder does not open a save
dialog. It asks once, then writes the file into the download folder from
the settings window.

1. Ask with `ui_confirm`: `Download this file?` Buttons are Cancel and Download.
2. Cancel leaves the server copy in place and leaves the picture that is
   already on screen. The page request does not follow `/dl/`.
3. Download fetches `GET /dl/<id>` into a buffer owned by the Kyushiki window. The progress dialog stays up during that fetch. Its bar follows the received bytes when the length is known. Cancel or Esc aborts the transfer and discards the partial buffer. The dialog closes before a save error is shown.
4. The file name comes from `Content-Disposition` `filename`. A missing
   header uses `DOWNLOAD.BIN`. Directory parts are removed. Characters
   Finder rejects in a file name are replaced. The result is clipped with
   `fs_name_max` for the download folder, then checked with `fs_valid_name`.
   Without long names that means a legal 8.3 name, built with
   `fs_fit_copy_name` when the server name does not fit. The name is at
   most 255 bytes either way.
5. The folder is the `download` setting. When that setting is empty, the
   folder is `DOWNLOAD` inside the desktop directory from `fs_desktop_path`
   (`<install>/DESKTOP/DOWNLOAD`). `DOWNLOAD` is a legal 8.3 name.
6. The folder is created on this write, and only then. Opening Kyushiki,
   opening Settings, and saving the path do not create it. `fs_mkdir`
   reports `EEXIST` when the folder is already there, and that is success.
   A custom path whose parent is missing fails with `Cannot save the download.`
   and the buffer is freed.
7. An existing file of the same name is not replaced. The next free name
   comes from `fs_duplicate_name`. The buffer is written and then freed.

A failure after the GET shows `Cannot save the download.` The server
copy is already gone in that case. Stop during the GET aborts curl and
discards the partial buffer.

Copy, Move, and Delete elsewhere in Finder do not pause this transfer.
There is no playback stream.

## Picture data

`Accept` follows the image type:

| Type | Accept |
| --- | --- |
| AB8 | `image/x-ab8` |
| ABM | `image/x-abm` |
| ABM3 | `image/x-abm3` |
| GIF | `image/gif` |
| PNG | `image/png` |
| JPEG | `image/jpeg` |

GIF and PNG decode through `pic_codec_acquire` / `pic_decode_view` on
`STB.DXE`. JPEG uses the JPEG codec. The Kyushiki bundle does not link stb
or libjpeg. Those decoder images stay under Finder and shared.

ABM, ABM3, and AB8 are decoded in `src/apps/kyushiki/`. They are not picture
codecs and they are not files Picture Viewer opens. The wire layouts are
the ones in the dedicated client specification: the 10-byte ABM header,
ABM3 packing `'3'` with the MQ coder, and the AB8 header plus its five
byte opcodes. The decoded pixels are charged to Kyushiki. The height
field in the header is the slice height the client trusts.

The client keeps the last decoded slice only. With Show contents while
scrolling on, it moves that slice with the current scroll position
and fills uncovered areas with white. With the setting off, it holds the
last slice in place. The client fetches the final position after the
thumb is released or keyboard or wheel scrolling settles.
Caching the whole page would hold a
tall bitmap in DPMI memory for every long article. A slice that fails
to decode shows `Cannot show this page.` in the body and leaves the
previous slice up when there is one.

Like Picture Viewer, Kyushiki maps colors when a slice loads and draws
only the pixels inside the repaint region. Color GIF, PNG and JPEG
slices reuse the decoded buffer for display pixels. AB8 keeps its
byte indices and maps its palette for each dither position. One-bit
images stay packed. After a display mode change, Kyushiki fetches a
fresh color slice to map it to the new display.

## What stays out of the first version

- Simple HTML mode (`m=html`). That needs a second renderer for the
  simplified page, its links, and its forms.
- `/proxy.pac`, HTTP proxy mode, VNC, and Sixel.
- `/archaic-update` and `/archaic-download`.
- `/shutdown/`. The DOS app must not shut down the user's WRP server.
- A page in Finder's Settings window, and any new key in `FINDER.INI`.
  The host and the download folder stay in the Kyushiki settings window.
- File associations, Open With, and session restore of the last URL.
  The WRP process owns the tab. Finder cannot reload it after a quit
  unless the server still has it, and that is not guaranteed.
- More than one Kyushiki window.

## Tests

Headless, without MGRX and without a real WRP server:

- HTML scrape of `img`, `map`, and `kb` from a fixture wrapper, including
  a missing attribute and an empty page.
- Query builder for Go, Back, Stop, Reload, click coordinates, and slice
  `y`/`h`, with `sl=1` on every page request.
- A local HTTP fixture that answers a page with `302 Location: /dl/abc`
  and no file name. The page fetcher records the redirect and does not
  GET `/dl/abc`. After Download, a second fetch writes the body under
  the desktop `DOWNLOAD` folder. The folder is absent before that write
  and present after it. A second file of the same name gets a
  `fs_duplicate_name` result. Cancel does not create the folder and does
  not GET `/dl/abc`.
- Suggested names: a long name, a name with a directory, a name that is
  illegal in 8.3, and a missing disposition. With long names off, the
  result passes `fs_valid_83`. With long names on, the result is at most
  255 bytes and passes `fs_valid_name`.
- ABM, ABM3, and AB8 fixtures: magic, width, height, a short final slice,
  and one payload that decodes to a known bitmap. A bad magic fails.
- Settings round trip for `host`, `download`, `type`, `colors`, `zoom`,
  `quality`, and `refresh` in an isolated `APPDATA`. An empty `download`
  resolves to `<install>/DESKTOP/DOWNLOAD`. A typing-refresh value other
  than a whole number from 0 through 60 is rejected.
- Statistics after a fixture page request records the host, the action,
  the settings that were sent, the page height, the format, and the
  focus. Before any request the File row is disabled.

The curl change is covered by a request to a local `http://` fixture
through the rebuilt library, plus the existing FTP suite so FTP still
loads `CURL.DXE`. HTTPS is a local server with the test certificate
already used by the FTP suite, or a recorded gap if that fixture is
FTP-only.

DOS acceptance, when implementation reaches it, is a native launch of
`APPS/KYUSHIKI.APP/MAIN.APP` that discovers the bundle, opens the window, and
releases the image after the window closes. The native fixture also checks
the setup prompt, progress, cancellation, failure, and saving the fastest
image type. It verifies that PNG and JPEG can each win.

For a live check, save the address of a WRP server that serves
`/archaic-test`. Choose Run test, verify that the progress bar advances,
and choose Keep current. Run Options > Speed test again and choose Apply.
Check the selected Image type and load a page.

Register the new target in `tests/tests.mk` and `tests/manifest.csv`.

## Files the implementation will touch

This list is the map. Nothing here is edited for the drilldown.

- `scripts/build-ftp.sh` removes `HTTP` from the disable list.
- `src/net/ftp.c` exposes the shared curl acquire and release.
- `src/apps/kyushiki/` window, toolbar, menu, protocol, download, and settings.
- `sdk/kyushiki.mk`, `Makefile` bundle rule, DOS object list, and clean target.
- `src/host/native_imports.h` gains `fileui_pick_folder`, `fs_desktop_path`,
  `fs_mkdir`, and `fs_duplicate_name` if the DXE calls them directly.
- `src/host/` catalog only if discovery needs a hook. A normal bundle
  needs none.
- `src/install/files.c`, `scripts/run-dosbox.sh`, `scripts/release.py`.
- `assets/help/kyushiki.md` and the application row in `assets/help/shortcuts.md`.
- `docs/APPS.md` and `docs/ui/` for the window.
- `tests/` for the fixture client, the ABM decoders, and the name rules.
