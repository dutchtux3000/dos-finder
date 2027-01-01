# Kyushiki and Page Render Protocol Level 1

Development proposal against the [PRP v1 draft of 24 December 2026](references/prp/PROTOCOL.md).
Phase 1 separated WRP and enabled WebSockets. Phase 2 added the PRP
protocol core and headless tests. Phase 3 connects Settings, Debug and
PNG snapshot viewing to the browser. Phase 4 adds interactive Level 1
controls, image preferences, diagnostics and streaming downloads. WRP
remains the default.
Section numbers below refer to the draft.
Compare the [WRP plan](WRP-DRILLDOWN.md), [current window](ui/kyushiki.md),
[Help](../assets/help/kyushiki.md) and [application boundaries](APPS.md).

## Product contract

- Keep WRP. Choose **WRP** or **PRP** in Kyushiki's **Options > Settings**.
- Keep two independent sets of preferences. **Download** is the only
  shared preference. Changing protocols must never send a page address,
  typed text or a request to the other server.
- Ship PRP v1 Level 1 first. One window, one live protocol, at most one
  PRP session and one current page. No level token goes on the wire.

The approved Settings, PRP browser and Debug layouts are part of this contract.
Everything the contract and draft leave open is a
proposed implementation decision. In particular, default to WRP, connect
on demand and require an explicit action to start over after connection loss.

### What changes for a user

An existing installation starts exactly as before. In Settings choose
PRP, enter a server, and press OK. Type a URL or search words in Address
and press Enter. Kyushiki connects, receives the blank page, then opens
the target. Type when the server reports focus and use Page Down to
request the next screen. Switching back to WRP restores
the previous WRP options and leaves the shared download folder in place.
It does not restore a browser session.

Keep the existing bundle ID, launch paths, single-window raising, F1,
bound Statistics window and lack of file associations or session restore.
The manifest displays **Kyushiki (Web renderer)** and names both
protocols in its description. WRP keeps the browser title **Kyushiki**.
Settings shows the selected protocol. The shared Debug window labels
each row with its protocol. PRP Statistics shows the last completed page.

## Existing implementation and proposed boundaries

Paths in this table are under [src/apps/kyushiki](../src/apps/kyushiki/).

| Current owner | Keep | Change for PRP |
| --- | --- | --- |
| `kyushiki.c`, `Kyu`, `KyuForm` | Window, address editing, layout, status, progress, display conversion, scheduled work | Own selected profile and a disposable PRP session. Dispatch actions before building a WRP request. Separate connection, page readiness, pending action and transfer state. |
| `menu.c`, `internal.h` | Bound menus, app-local command IDs and shortcut routing | Add Debug, Forward and separate dither selection. Synchronize visible rows, checks, enablement and shortcuts on profile and session changes. Audit existing ID ranges. |
| `wrp_proto.c`, `wrp_proto.h` | WRP query, map, slice, key encoding and option tokens | Isolate settings persistence and reusable download destination rules. Keep WRP wire parsing separate. |
| `wrp_http.c`, `wrp_http.h` | WRP buffered single exchange, redirect reporting and 4 MiB body limit | Give PRP a persistent WebSocket and a separate streaming HTTP handle. Never pass a live socket through the WRP exchange loop. |
| `wrp_picfmt.c`, `wrp_picfmt.h`, `decode_view`, `map_view`, `free_image` | WRP native formats and shared standard picture path | Feed validated standard image bytes directly to the decoder. Separate staging, commit and disposal from slice addressing. |

### Protocol-specific names

Use `wrp_` and `prp_` for protocol-specific source files, headers and
functions, including static helpers. Reserve `kyu_` for shared Kyushiki
code. Use corresponding `Wrp`, `Prp` and `Kyu` type prefixes. The table
above names the current files.

| Responsibility | WRP | PRP |
| --- | --- | --- |
| Wire syntax and message parsing | `wrp_proto.c`, `wrp_proto.h` | `prp_proto.c`, `prp_proto.h` |
| Page actions, state and timers | `wrp_session.c` | `prp_session.c` |
| HTTP exchanges or WebSocket transport | `wrp_http.c`, `wrp_http.h` | `prp_transport.c` |
| Download handling | `wrp_download.c` | `prp_download.c` |
| WRP-only image formats | `wrp_picfmt.c`, `wrp_picfmt.h` | None |

The WRP parser and transport now expose `wrp_parse_page` and
`wrp_http_exchange`. `wrp_session.c` handles view scheduling decisions
and key buffering. `wrp_download.c` parses the suggested download name.
The window still owns the WRP action callbacks and timers. Shared filename
rules, file saving, status formatting and pointer choice live in
`kyu_common.c`. [Profile storage](../src/apps/kyushiki/kyu_profiles.c) migrates legacy
settings in a single commit.

Keep the PRP parser testable without networking or graphics. Give the
session typed inputs such as Go, click, view and received message. Return
effects such as send, decode, invalidate and ask about a download. Only
the window owner opens dialogs. Keep socket callbacks free of nested UI
dispatch.

WRP retains its map URL, image URL, document-coordinate click, `/keys`,
`/dl/`, recapture and slice requests. A PRP snapshot has no image URL.
A PRP connection can receive messages while idle, while typing and
during a download.

## Approved Settings layout

![Kyushiki Settings with WRP selected on the left and PRP on the right](references/prp/kyushiki-settings.png)

The mockup predates the Typing delay row. Both views use the same
**Settings** dialog. Center WRP at **432 × 268** and Level 1 at **432 × 296**
pixels, with the title, close box, dotted group frames, PC8x14 field
labels, horizontal footer rule, Cancel and default OK in fixed positions.
The addresses and folder in the mockup are examples.

- **General** stays visible. **Protocol to use** is a pulldown with
  **Web Rendering Proxy (WRP)** and **Page Render Protocol (PRP)**.
  **Download location** is a shared path field with the folder button.
- Show exactly one group below General. Repeat the full selected name
  and abbreviation in its frame. Changing the pulldown swaps this group
  in place. Hidden controls leave the Tab order and cannot receive input.
- **Web Rendering Proxy (WRP)** contains **Server** and **After typing**
  in seconds. Show “0 sends each character immediately.” below the field.
- **Page Render Protocol (PRP)** contains **Server**, a **Level** pulldown,
  **Use TLS (WSS)** and **Typing delay**. Level defaults to **Level 1** and also
  offers [Level 2](PRP-LEVEL-2-DRILLDOWN.md). The level selects client
  behavior locally and never appears as a wire token.
- Both server fields accept an IP address and port such as
  `192.168.1.20:4173`. Keep image type, colors, dither where applicable,
  zoom and JPEG quality in Options, scoped to the selected protocol.

## Settings and migration

Keep `APPDATA/KYUSHIKI.APP/SETTINGS.INI`. Group both profiles with
matching `wrp_` and `prp_` key prefixes inside `[Settings]`.
[AppStorage](../src/host/app_storage.c) currently reads and writes only
that INI section. Keep `protocol` and `download` at the top level of that
section. Never create protocol-specific copies of the folder.

| Meaning | Legacy key | Migrated WRP key | PRP key and initial value |
| --- | --- | --- | --- |
| Server | `host` | `wrp_host` | `prp_host` empty |
| Image type | `type` | `wrp_type` | `prp_type` png |
| Colors | `colors` | `wrp_colors` | `prp_colors` full |
| Dither | part of colors | part of `wrp_colors` | `prp_dither` n |
| Zoom | `zoom` | `wrp_zoom` | `prp_zoom` 1.0 |
| JPEG quality | `quality` | `wrp_quality` | `prp_quality` 75 |
| After typing, seconds | `refresh` | `wrp_refresh` | — |
| Typing delay, milliseconds | — | — | `prp_debounce` 500 |
| Level | — | — | `prp_level` 1 |
| Use TLS (WSS) | — | — | `prp_tls` 0 (off) |

### First load and migration

1. Read `protocol=wrp` or `protocol=prp`. A missing or unknown selector
   means WRP. Read `download` once. Empty still means DOWNLOAD inside the
   desktop.
2. Load each WRP value from its prefixed key. Only if that key is absent,
   import its legacy value using the existing WRP parser. Preserve WRP
   color-mode defaults for missing or invalid values. Load PRP solely
   from its own keys and defaults, even when PRP is selected on first load.
3. When legacy keys exist, stage both profiles, selector and folder, and
   remove the six obsolete keys in the same AppStorage commit. Preserve
   unrelated keys. Do not remove `download`. A read error must never cause
   a rewrite from defaults.
4. If migration fails, retain the original file and continue with the
   imported values in memory. Report the failure and retry on the next
   save or launch. A successful migration leaves no legacy profile keys,
   so reopening the file requires no further migration.

### Editing and saving

- Use named tokens, independent of menu indices. Keep WRP zoom at 0.7
  through 1.3. PRP offers 0.5 through 1.3 in tenths, then 1.5, 1.75,
  2.0, 2.5, 3.0 and 4.0. Track integer percentages and write decimal
  scale tokens in the profile, HELLO and VIEW. Quality is 1–100.
  WRP After typing is 0–60 seconds. Colors are Full, 2, 16, 216 or 256. Dither is
  nearest (n), Floyd–Steinberg (d) or ordered (p). PRP's 16 colors differ
  from Finder's EGA palette. Map decoded pixels through Finder.
- AppStorage permits 31-character keys and 127 printable ASCII bytes per
  value. Show an error for an overlong endpoint or path. Do not truncate.
  Keep endpoint, editable address and server-reported URL separate.
  `UI_FIELD_N` is 256 and `KYU_URL_N` is 480. Clip long reported URLs for
  display, flag incomplete values and prevent Go from submitting a clipped
  URL as if complete. Reload and history use page IDs.
- Keep both drafts on toggles, including invalid edits. Changing the
  pulldown alone neither connects nor changes the running session.
  Validate changed drafts on OK. Reveal and focus any invalid field.
  Empty server allows offline setup. Go with no server opens Settings.
- Save both profiles, selector and folder in one AppStorage commit. On
  failure retain the drafts, current connection, old menus and runtime
  values. Cancel or Esc discards all drafts. Apply the same rollback to
  immediate Options saves. Keep WRP's server-change speed-test prompt
  confined to WRP. Never run it for a PRP endpoint.
- After a successful switch cancel old work, discard queued input, clear
  address, page, image, history, scroll, focus and statistics, and close
  the old transport before enabling the new one. Guard late events with
  a generation number. Changing the active PRP endpoint also ends its
  session. A folder or delay change alone keeps the session. Capture a
  download's destination at acceptance. Disable switching during transfer
  until Cancel or completion.
- Save image preferences before sending changed PREFER lines followed
  by one REFRESH on the current page. Never reconnect for these changes.
  PNG and GIF expose Colors and Dither independently. A palette change
  reapplies its dither hint. JPEG uses quality and omits the palette.
  Zoom uses VIEW. Keep the original negotiated format set.
- Live preferences and PREFER colors full to remove a palette are
  extensions. The reference server in §24 ignores preferences after
  READY. It receives the saved settings at the next handshake.
  Statistics reports the actual format of the received frame.

## Transport feasibility comes first

[The build script](../scripts/build-ftp.sh) sets
`CURL_DISABLE_WEBSOCKETS=OFF` for the pinned Linux and DJGPP libcurl
8.23.0 builds. Each supports FTP, FTPS, HTTP, HTTPS, WS and WSS.
The existing [CurlApi](../src/platform/curl_dxe.h) layout is unchanged.

1. Acquire the shared curl reference with `finder_curl_acquire`. While
   holding it, borrow `CurlWsApi` with `finder_curl_websocket`.
   [ftp.c](../src/net/ftp.c) supplies the Linux binding and checks the
   separate DOS export and its size. A missing or short extension returns
   NULL. The PRP UI must report that PRP is unavailable and keep
   WRP usable. This is a private native import with no public SDK change.
2. Use `CURLOPT_CONNECT_ONLY=2` on a multi handle. Leave the WebSocket easy
   handle attached after the upgrade, use the same multi handle for a
   separate HTTP transfer and remove both before cleanup. Drop all
   borrowed pointers before releasing curl. Bound all waits. DOS uses
   Watt-32 without a threaded resolver, so measure DNS stalls separately
   when integrating the event loop.
3. [The transport test](../tests/websocket_test.c) runs on Linux and
   against real DOS modules. The [local peer](../tests/websocket_fixture.py)
   withholds the second HTTP byte until it gets a WebSocket reply.
   This checks concurrency, split sends, fragmented text, control ping,
   binary data, close, hostname rejection and recovery. The DOS test holds
   FTP open and verifies DPMI page release after the last owner closes.
   The [Kyushiki UI test](../tests/kyushiki_app_dos_test.c) still uses
   mocked curl. Neither test establishes PRP conformance.

On the phase 1 DOSBox Staging run, CURL.DXE grew from 1,277,654 to
1,299,210 bytes. The two shared modules occupied 2,035,712 bytes of
direct allocations. One local WS upgrade took 24 ms and WSS took 538 ms.
The guest used host-provided entropy. Peak browser memory and physical
hardware performance remain unmeasured.

### User choice of connection security

Use **Server** for the host and port and **Use TLS (WSS)** for PRP
transport security. Save the checkbox independently of the address.
For the reference server, derive the standard `/prp` path (§22).
The approved dialog targets that path and has no custom path field.
Keep WRP's existing server parsing and HTTP/HTTPS behavior.

| PRP Server | Use TLS (WSS) | WebSocket | Download origin |
| --- | --- | --- | --- |
| `192.168.1.20:4173` | Off | `ws://192.168.1.20:4173/prp` | `http://192.168.1.20:4173` |
| `home:443` | On | `wss://home:443/prp` | `https://home:443` |

Validate the PRP host and port (1–65535). Reject credentials, schemes,
paths, queries, fragments and controls in this field. Preserve the port
when toggling TLS. Applying a TLS change counts as an endpoint change.
Loopback refers to the client machine. A DOS guest needs a reachable
host address. No discovery, health check, custom subprotocol or fabricated
Origin is needed.

Plain WS needs no CA file. Explain in Help that plain connections expose
input, page content and grants. For WSS and HTTPS use Finder's CA setup
and verify peer and host. Never upgrade or downgrade automatically.

## Session and wire behavior

### Phase 2 integration boundary

Start with a zeroed [PrpTransport](../src/apps/kyushiki/prp_transport.h).
Call `prp_begin` with the offer, optional target, synchronous event sink
and current millisecond count. Then call `prp_connect` with the server,
TLS choice and Finder's borrowed curl interfaces. The owner keeps the
curl module loaded through `prp_transport_dispose`. Each `prp_pump` call
attempts at most 12 sends and 16 reads of up to 4096 bytes each.
A positive result means schedule again, zero means closed and a negative
result means lost. Call `prp_quit` once and keep pumping for up to two
seconds on a normal close. Dispose directly on forced teardown.

The [session](../src/apps/kyushiki/prp_session.h) accepts one action at
a time through `prp_request` when `prp_ready` is true. Its sink borrows
strings and binary data only for the duration of the callback. Copy any
download metadata needed later. The [parser](../src/apps/kyushiki/prp_proto.c)
checks image signatures and header dimensions. The window decodes PNG, JPEG or still GIF, checks the
raster and stages it until the final idle STATUS. A sink failure ends the
session. Defer dialogs and further commands until the pump returns.

### Opening and scheduling (§§3–7, 16–17, 23–25)

| State | Event and response |
| --- | --- |
| Disconnected | Go retains one explicit target. Speed test may open a blank session. Acquire networking and start connection. |
| Connecting | Complete the WebSocket upgrade before HELLO. Distinguish DNS, TLS and HTTP upgrade failures from PRP errors. |
| Offering | Send through READY immediately. Accept early ERROR. Collect SESSION, FEATURES, FORMATS and PAGE. Require a common format. |
| Initializing | Record the announced page ID. Consume the full initial snapshot through idle STATUS before sending queued NAV or accepting pointer input. |
| Active | Keep receiving independently of commands. Process page changes, results, errors and downloads in order. Report recoverable errors without blocking subsequent input, TEST or VIEW. Suppress automatic retries of a rejected VIEW. A replacement PAGE resets old page state and requires a fresh snapshot. |
| Closing | End local work, abort transfers, send QUIT once on intentional live exit, retry a blocked write and wait up to two seconds for closure and release resources. After SHUTDOWN stop sending. Force cleanup if the window must unload. |
| Lost | Invalidate all pending work and grants. Mark any retained picture offline and inert. Go starts fresh. Never replay a click, key, transfer or navigation automatically. |

Example offer for a 320 by 240 body. Each line is a separate UTF-8 text
message ending in LF. Omit colors and dither for full color.

```text
HELLO 1 320 240 1
FEATURES scroll
FORMATS png jpeg gif
PREFER format png
PREFER quality 75
READY
```

Offer only decodable formats. Add `PREFER colors 216` and `PREFER dither n`
for that palette choice, for example. HELLO carries scale once. Only use
the returned intersection. If the preference is absent, show the actual
format and keep the saved preference. A bare FEATURES means no scrolling.
Disable scroll commands and report that limitation. Never offer multipage,
partial, resume, search, updates, newpage, auth or upload. Use map entries
only for cursor hints. No extra pointer actions, modifiers or extended remote keys.
Search words in NAV are independent of Level 2 in-page search.

Use a dedicated scheduled work token alongside `TOK_TYPE`, `TOK_SIZE` and
`TOK_SLICE`. Reuse the normal, modal and screensaver work contexts.
Bound bytes and messages per turn, reschedule promptly while busy and
back off when idle. Do not block waiting for a frame. Keep one ordered
reader and a bounded write queue. Prevent reentry during dialogs. Never
retain a pointer to a disposed window. Cancel work before module release.

The reference offer timeout is 10 seconds, idle expiry 120 seconds and
navigation normally allows 15 seconds plus 2 seconds settling. The core
allows 10 seconds each for upgrade and negotiation, 30 seconds for a
response, fragmented message or outstanding ping, and sends PRP PING
after 60 idle seconds.
Answer PRP PING with PONG even during transfers. Handle WebSocket control
frames separately. Keep transfer inactivity, navigation and close timers
independent. An active ERROR with optional page ID reports a failed action,
releases its wait and keeps reading. A failed reload may still end in
idle STATUS. Preserve its error. Do not assume one reply per command.

### Ordered receiver and picture ownership (§§11, 20, 25)

1. Assemble WebSocket messages across reads and fragments. Accept one
   optional LF, CRLF, CR or no ending. Reject embedded CR/LF, NUL, invalid
   UTF-8, numeric overflow and missing required fields. Split fixed fields
   only. Preserve spaces in remainders. Ignore unknown commands, features
   and harmless trailing extensions. Empty TITLE clears it.
2. Track TITLE, HISTORY flags, SIZE when negotiated, FRAME, MAP and its
   counted AREA lines, FOCUS and STATUS. Stage up to 4096 link and text
   rectangles per snapshot. Replace them with the image at completion.
   Show a hand for links, an I-beam for text fields and an arrow elsewhere.
   Discard hrefs and keep sending viewport CLICK commands. Ignore unknown
   commands without consuming an AREA. Reject an interruption by another
   known command. Keep page-local data tied to the announced ID. Handle loading STATUS separately from snapshot completion.
3. FRAME carries page, format, width, height and length. Require negotiated
   format and the full expected viewport. Ignore extra fields, including
   numeric suffixes. Never use them to apply a patch in Level 1.
   TEST carries format, width, height and length without page ID. The
   very next data message must be binary of exactly that length. Reject
   stray binary, interruptions and mismatches. Validate actual encoding,
   dimensions and allocation products before decoding, then verify output.
4. Stage a complete replacement and publish only valid pixels. Continue
   through focus and final status before enabling input. Apply successive
   full frames in order. On corrupt data or allocation failure discard
   staging, disable stale interaction and close cleanly. Leave no stale
   callbacks. On display-mode changes discard obsolete palette mappings
   and obtain a fresh VIEW or REFRESH before accepting clicks.
5. Enforce a 256 KiB UTF-8 text cap and 4 MiB encoded image cap per
   message, allocated incrementally. These are client limits. The server's
   1 MiB incoming limit does not bound its replies. A 640 × 480 color
   picture occupies 153,600 bytes at 16 display colors and 307,200 bytes
   at 256. Decoding can still require 1,228,800 bytes of temporary RGBA.
   Budget old and new pictures, compressed data, decoder
   scratch, TLS and the app together. Never allocate a full document from
   SIZE. Measure peak and release on DOS before fixing final caps.

## Window actions and observable results

### Approved PRP browser layout

The approved browser combines the icon toolbar below with the Option B
scrollbar layout. Open at 440 × 280 pixels with a minimum of 320 × 140.
The sample page is illustrative.

For PRP Level 1, set the browser window title to `<title> - Kyushiki`
when the page snapshot completes. For example, `TITLE 0 The DOS Archive`
displays **The DOS Archive - Kyushiki**. Show **Kyushiki** alone before
the first title, after an empty TITLE or when the page is cleared. Shorten
long page titles as needed to keep the ` - Kyushiki` suffix visible.
The mockups below show the fallback caption.

**Page loaded — Refresh**

![Kyushiki with Back, Forward, Reload and the Refresh camera](references/prp/kyushiki-browser.png)

**Page loading — Stop**

![Kyushiki with the Stop square in the same position as Refresh](references/prp/kyushiki-browser-loading.png)

- Reserve a 16-pixel bottom row. From left to right, place the fixed
  **136-pixel status area**, horizontal scrollbar and lower-right resize
  handle. Give the scrollbar the remaining width as the window resizes.
- Keep the vertical scrollbar on the right, ending above the resize
  handle. Reserve its 16 pixels from the first request, even when the
  page fits or scrolling is unavailable. The bottom row stays in place.
- Show the horizontal scrollbar for horizontal overflow. When hidden,
  leave its space clear. Keep the status area anchored at the bottom left.
- Use PC6x8 for the protocol label (WRP, PRP L1 or PRP L2) and draw a
  vertical divider before the status, such as Downloading or Done 0.42 s. Keep detailed transfer counts in the progress
  dialog. Omit the keyboard indicator, local echo and typing countdown
  from the PRP footer. The toolbar KB button still reflects remote focus.

### Toolbar and commands

Keep the 20-pixel toolbar and double rule. From left to right, place
four icon buttons, the scrolling address field, **Go** and **KB**.
The icon buttons are 23 × 15 pixels with 4-pixel gaps. At the default
width the address field gains 80 pixels over the original text toolbar.
Keep Go and KB as PC6x8 text buttons.

| Position | Icon | Command | Shortcut |
| --- | --- | --- | --- |
| 1 | Left arrow | Back | Alt+Left |
| 2 | Right arrow | Forward | Alt+Right |
| 3 | Circular arrow | Reload the document | Ctrl+R |
| 4, idle | Camera | Refresh the rendered image | F5 |
| 4, loading | Black square | Stop the pending load | Esc |

Refresh and Stop share one button, hit target and Tab stop. Switch to
Stop when a load begins. Restore the camera on completion, failure or
cancellation. Disable Refresh until a page is ready. Keep the address,
focus and button geometry stable during the switch. If the action changes
between press and release, cancel the press. Reload remains separate.

Add Forward to Navigate in PRP mode. Use HISTORY to enable Back and
Forward independently. Keep toolbar, menu and shortcut enablement in
sync. WRP shares the icon layout with Forward disabled and the same
Stop/Refresh slot. Preserve its navigation menu and shortcuts. Follow the
[UI contract](UI-AGENT-CONTRACT.md) for focus, pressed and disabled
states. Reuse the Help arrows and Stop glyph where they fit. Showcase
the new Reload and Refresh glyphs in the UI gallery in the same change.

| Action | PRP behavior |
| --- | --- |
| Go or Enter in Address | Send `NAV id target` with the nonempty remainder intact. Let the server resolve hosts, relative paths, HTTP(S), about:blank and search words. No WRP escaping or scheme prefix. Update the landed address from STATUS without overwriting an active edit. |
| Back / Forward | Send `BACK id` or `FORWARD id` only when HISTORY permits. No local URL stack. |
| Ctrl+R / F5 | `RELOAD id` reloads the document. `REFRESH id` captures the loaded page. Neither resubmits the address. |
| Stop / Esc | Cancel a local connection attempt or test. On an active page send `STOP page_id` without waiting for readiness. Clear queued navigation on that page and keep reading. A navigation cancelled before loading starts can have no reply. Dialog Esc stays local. |
| Resize / Zoom | Use the settled body dimensions excluding chrome and scrollbars. Send `VIEW id width height scale`. Keep one outstanding geometry change, coalesce newer changes and wait for its full frame before targeting the next size. |
| Scroll | Use `SCROLL id x y -1 -1` for absolute offsets and `SCROLL id dx dy mouse_x mouse_y` for wheel input. Never send page keys. With live scrolling on, move the cached frame with the thumbs and leave uncovered areas white. Otherwise keep it fixed. Keep it inert until replacement. |
| Click | One `CLICK id x y` per plain left click, including a scrollbar pictured by the server. AREA affects only the cursor. Lock keys do not modify clicks. Exclude Finder chrome and blank margins. |
| Page typing / Paste / KB | Require current remote FOCUS and local page input. Use `TYPE id text`, `KEY id backspace` and `KEY id enter`. Address editing and Finder shortcuts stay local. |
| Speed test | Send `TEST format width height` once per negotiated format in sequence. Time receipt and decode separately. Show the viewport size and timings and offer the fastest combined time. Change format only on Apply. |
| Close | End the session and dispose Settings, Statistics, Debug, transfers, queued work, pictures, palette holds and decoder/network references. |

### Geometry and scroll

Use positive viewport pixels, capped at the reference 1920 × 1080.
Skip empty layouts. Prefer 1:1 display. For any scaled display subtract
the image origin, multiply by viewport size, divide by displayed size
and round down per axis. Never add scroll offsets or apply zoom twice.
For example a click at (160,132) in an unscaled image after scrolling
160 pixels still sends `CLICK 0 160 132` on page 0.

Start at (0,0). Track the last sent target separately from a thumb drag
and from the displayed frame. Read SIZE id width height scrollable
[scroll_x scroll_y]. When both offsets arrive, validate both as non-negative
integers and replace the local position with the completed snapshot's
position. Move the thumbs without sending SCROLL. Ignore a lone extra
field and any fields after a valid pair. Without a pair, preserve the
local position subject to the new bounds.
Clamp each axis to zero through max(0, content minus viewport) with
overflow-safe arithmetic. Page Up/Down changes y by exactly one viewport
height, preserving x. In a 320 × 240 viewport on 320 × 400 content the
first Page Down sends y=160. Further Page Down does nothing. Support
horizontal overflow with Finder's horizontal scrollbar, checking the
footer and any resulting body-size change. Send one absolute SCROLL after scrollbar
movement pauses for one second, even during a live thumb drag. Restart
the timer on either axis and preserve newer movement across incoming SIZE
updates. Keyboard scrolling stays immediate. Avoid a VIEW loop when scrollbars appear. Reset targets on PAGE.
Use reported positions for fragment links and history restoration.

For each wheel notch, send a separate signed movement at the viewport
point under the pointer. Use Finder's 48-pixel document step on either
axis. Queue movements in order while a snapshot is outstanding. Do not
clamp deltas, merge identical movements or require document overflow.
An inner pane can move without changing SIZE or the scrollbar thumbs.

### Focus and text

A numeric area ID including zero means focused. `none` disables remote
keys, Paste and KB. Clear pending input on focus loss, page replacement,
navigation or disconnect. Keep pending text bound to the same page and
focus generation. While awaiting a click snapshot, inhibit typing until
focus is known. Serialize submitted batches, keep reading and bound
queued input. Do not silently drop excess text.

Preserve spaces. Convert supported DOS text to UTF-8 before measuring
wire length. Start with printable ASCII if there is no reliable code-page
conversion. Reject unsupported input and multiline paste visibly before
sending anything. Use a display fallback for unsupported title glyphs.
Keep the existing 255-character input budget. Send TYPE when the buffer fills or
after the selected delay without another printable character. Accept 100,
250, 500, 750 or 1000 ms. Missing or unsupported values default to 500 ms.
Flush pending text before KEY backspace or KEY enter and recheck focus after the TYPE snapshot.
Only WRP uses After typing. Paste and KB flush earlier text in order. Never issue WRP's
follow-up refresh. Applied TYPE and KEY already return snapshots.

**Privacy:** KB shows plain text even for passwords. FOCUS cannot
distinguish a password. Do not echo remote input in the PRP footer.
Never retain typed content in Statistics or persistent logs. Clear buffers on disposal.

### JavaScript dialogs (§10.1)

Both levels accept DIALOG without a feature flag. Queue one dialog per
page in arrival order. A prompt waits for DIALOGDEFAULT as the very next
message, even when empty. Match both IDs. Decode backslash, CR and LF
escapes once and preserve remaining spaces. Reject invalid escapes.

Show the origin above the plain message. Present dialogs outside the
socket callback. Pump the connection while waiting, including PING.
Pause only the affected page timeout, then wait for the command or idle
snapshot after DIALOGREPLY. DIALOGEND, removal from the page list and
disconnect discard pending questions without a reply. Resume starts
without dialogs. Debug masks defaults and answers even with Show auth.

### Feedback and diagnostics

Keep connecting, loading, done, stopped, cancelled and failed states in
the footer. Measure a page action through decode and snapshot completion.
Do not claim the page is ready at the first binary message. Show title,
page ID, negotiated format, byte count, viewport, content size, scroll
position, focus present, history flags and elapsed time in PRP Statistics
within the existing grouped layout. Omit WRP map and slice fields.
Use a sanitized host and omit URL queries, credentials, session IDs,
grant IDs, transfer URLs and remote text from persistent logs. A TEST result must
leave page pixels, focus, history, scroll and last page statistics intact.
Use the maximized page area for the current resolution, including the
space normally occupied by the vertical scrollbar. Ignore Find. Subtract
the Level 2 tab row where applicable. Limit width to 1920 and height to
1080. The renderer uses an isolated `/tests/article` page. Validate its
header and decoded dimensions against the requested size. If a protocol
caller omits both dimensions the expected reply is 640 × 480.

### Approved Debug window for WRP and PRP

Revision 2 is the layout reference for implementation.

**Default size, 576 × 344 pixels**

![Kyushiki Debug with compact filters and message columns](references/prp/kyushiki-debug.png)

**Resized example, 752 × 424 pixels**

![Expanded Debug showing more rows and the full STATUS line](references/prp/kyushiki-debug-expanded.png)

Add **File > Debug** beside Statistics. It opens or raises one modeless
Kyushiki-owned window, available before connecting so the user can see
the first request or handshake. Keep Kyushiki's menu bar while Debug is
front. Closing Debug leaves browsing and transfers running. Closing
Kyushiki closes Debug and frees its buffer.

#### Controls and resizing

- Use the browser toolbar's PC6x8 font for the **In**, **Out** and
  **Images** checkboxes and the **Clear** button. Follow Finder's file
  list for column layout and fonts, superseding the mockup typography.
  Use the shared PC8x8 heading painter and the normal arrow cursor.
  Keep Clear aligned to the right. All three filters start checked.
- In and Out control incoming and outgoing protocol messages. Images
  independently controls image receipt notifications. FRAME and TEST
  control lines follow their direction filter. Filtering changes only
  visibility. Clear removes all captured rows, including hidden ones,
  without changing the filters or interrupting the connection.
- Use Finder's title-bar zoom box and bottom-right resize handle.
  Put the double rule below the filters. Start the list and its scrollbar
  together beneath that rule. As in Finder folders, the headings form the
  fixed first row of the list with a single rule below them. Keep **Time**,
  **Prot.** and **In/Out** at fixed widths. Give **Message** the remaining
  width. Wrap long messages within that column. Reflow on resize.
  Show time, protocol and direction on the first line only.
- Draw read-only rows in PC6x8, 16 pixels apart. Show elapsed time to
  milliseconds, WRP or PRP, direction (IN or OUT) and message text.
  Keep Debug open across protocol changes. Mark a local switch with a
  dash in the direction column.
- Show the newest message at the bottom. Follow incoming rows while at
  the bottom and preserve the reading position when scrolled up.
  Returning to the bottom resumes automatic scrolling.

#### Message content

- **WRP** shows HTTP method, full URL with query, posted form data,
  response status, content type, size and parsed page events.
- **PRP** shows sent and received control lines, including negotiation,
  navigation, history, size, focus, errors and shutdown. Show FRAME and
  TEST headers. When the binary message finishes, append one image receipt
  with format, dimensions and actual byte count. Flag short or failed
  images. Apply the same receipt rule to WRP image responses.
- **Level 2 selection** shows the SELECTION and TEXT control lines only.
  Keep selected bytes out of Debug, including partial or failed transfers.
  Never count a TEXT payload as an image.
- **Images** appear only as notifications. Never display a thumbnail,
  encoded bytes, hex dump or pixel data. Never retain a second image
  buffer for debugging. Summarize file downloads by status and byte count.

Illustrative rows from two sessions follow.

```text
00:00.010 WRP OUT  GET /  w=320 h=240
00:00.130 WRP IN   HTTP 200 text/html
00:00.240 WRP IN   Image GIF 320x240 18342 bytes
00:03.000 PRP -    Switched from WRP
00:03.020 PRP OUT  HELLO 1 320 240 1
00:03.060 PRP IN   SESSION example-session
00:03.110 PRP IN   FRAME 0 png 320 240 2082
00:03.115 PRP IN   Image PNG 320x240 2082 bytes
```

Capture only while Debug is open. Use a shared `kyu_debug` interface and
a bounded in-memory ring of up to 128 messages and 512 KiB of text.
Discard the oldest messages first. Clear or close releases captured text.
Show ordinary PRP text, including unknown commands. Mask session
and grant secrets. Show auth temporarily reveals Basic credentials and
realms. URLs, passwords typed into pages and other text remain visible.
Filters affect visibility only. Do not write a transcript to disk.
If storage runs out, keep browsing operational.

## Download lifetime (§§14, 19, 26.4)

1. Parse `DOWNLOAD page_id id filename size url` independently of snapshot
   completion. Size zero is unknown. Associate the grant with the live
   generation. Prompt once with the offered filename. Allow one active transfer and
   decline additional offers visibly. Declining sends no GET or DELETE.
2. Resolve against the endpoint's HTTP(S) origin, never the displayed
   site. Accept relative and same-origin absolute URLs. Compare normalized
   scheme, host and effective port. Reject cross-origin targets, credentials,
   fragments, redirects and TLS downgrade. This is a deliberate native
   client restriction beyond the draft's web-client requirement.
3. Reuse destination creation, `kyu_clean_download_name`, volume-aware
   filename checks and duplicate naming. Treat the filename as untrusted.
   Keep files under the selected folder. Use a unique temporary sibling
   and publish without overwriting only after successful completion.
4. Stream one GET to disk while servicing the WebSocket. Use shared
   progress with the destination filename, Cancel and an animated bar
   for unknown sizes. The server may fetch the entire source before
   sending the first byte. Allow 60 seconds for that wait, then time
   out after 30 seconds without more bytes. Check HTTP success,
   declared nonzero size, short writes, close and final rename. Test files
   above 4 MiB. No whole-file buffer or automatic retry of a single-use URL.
5. On Cancel abort HTTP and keep the page usable. On socket loss, shutdown
   or app close abort HTTP immediately. Remove incomplete files and release
   handles on every failure, including disk full. Report cleanup errors.
   A retry requires a new grant. HTTP completion and the next snapshot can
   arrive in either order. Neither should overwrite the other's error.

## Delivery sequence and acceptance gates

Keep WRP usable at every step.

1. **Baseline and transport proof (complete).** The WRP split retains
   the original settings round trip and DOS window checks. The shared
   curl implementation and transport tests are described above.
2. **Protocol core (complete).** The [transcript tests](../tests/prp_test.c)
   use a fake clock and split reads and writes to check the offer, page
   replacement, bounds, errors, timers, close and recovery. The local
   [WebSocket peer](../tests/websocket_fixture.py) exercises WS and WSS
   on Linux and DOS through two fragmented PNG snapshots, navigation,
   control and PRP pings and QUIT. The reference server run remains a
   separate Level 1 acceptance gate.
3. **Profiles and first picture (complete).** Settings, migration and Debug now use
   the existing browser. The DOS bundle test supplies a WebSocket test
   double, exercises switching both ways, and checks blank and navigated
   pixels through STB.DXE. It verifies Debug filters, clearing hidden
   messages, WRP traffic after switching back and cleanup while connecting,
   offering, waiting for binary data, holding a staged PNG, browsing,
   shutting down and recovering from loss. The separate network tests
   use live WS and WSS.
   Phase 3 used the text toolbar, PNG and a fixed viewport.
4. **Interactive Level 1 (implemented).** History, viewport, scrolling, focus, typing,
   JPEG, still GIF, preferences, TEST, Statistics and progress are wired
   into the browser. The [DOS bundle test](../tests/kyushiki_app_dos_test.c)
   covers all four scrollbar combinations, live zoom, focus zero, input,
   history and sample decoding. It interleaves PING with a simulated HTTP
   transfer through completion and Cancel. The [Linux fixture](../tests/kyushiki_test.c)
   checks a 5 MiB HTTP transfer, unknown length, cancellation, redirects
   and short responses. The separate [reference test](../tests/prp_reference.c)
   covers the Level 1 scenarios below against a running server.
   The Level 2 Phase 2 work also applies the approved PRP title bar to
   Level 1 pages.
5. **Ship and document.** Update [Makefile](../Makefile) Linux sources,
   curl includes and prerequisites, allocation ownership, DOS exclusions
   and bundle dependencies together with [sdk/kyushiki.mk](../sdk/kyushiki.mk).
   Verify `bin/APPS/KYUSHIKI.APP/MAIN.APP`, network modules, STB.DXE and JPEG.DXE.
   Keep app code out of FINDUI.EXE. Update manifest, APPS, window spec,
   Help, shortcut table and related user-facing references with behavior.

### Test matrix

| Layer | Cases and evidence |
| --- | --- |
| Settings | Old seven-key file, mixed old/new keys, failed migration and retry, idempotent restart, missing/corrupt selector, distinct servers and values for every option, fixed geometry in both states, full group titles, hidden fields skipped on Tab, Level 1 as the default pulldown choice, draft retention on toggles before OK, folder picker, Cancel, failed commit, restart, 127/128-byte boundary. Inspect saved keys and outgoing requests after each switch. |
| Parser | LF, CRLF, CR, no ending, blank title, spaces, unknown extensions, invalid UTF-8, embedded newline, oversized tokens, zero and overflow dimensions, wrong ID, interrupted MAP, unexpected binary, truncated or excess payload, wrong codec, patch without negotiation. Verify disposal and fresh connection. |
| Transport | Plain WS and HTTP without a CA file, WSS and HTTPS verification, IP:port validation, /prp path, TLS checkbox persistence, no automatic upgrade or downgrade, slow upgrade, rejected version, no common format (§26.5), missing scroll, partial sends, fragmented text and binary, incoming PING during transfer, idle timeout, nonfatal ERROR, SHUTDOWN, QUIT and disconnect at each receive stage. Assert no replay. |
| Toolbar | Compare both approved states at default and minimum widths. Check all HISTORY combinations, keyboard shortcuts, distinct RELOAD and REFRESH messages, Stop during loading, completion during a press, recovery after failure or cancellation, and stable focus and address geometry. |
| Window title | Check the initial Kyushiki caption, a title with spaces, title changes after navigation, empty TITLE, a long title at minimum width and switching back to WRP. |
| Window | Minimum and default sizes, resize storm, zoom, all four scrollbar visibility combinations, fixed left status width, page boundaries, late frame, disabled clicks, FOCUS zero/none, direct typing without footer echo, paste ordering, visible KB text, AREA cursors and empty maps, modal input, mode change, Statistics and pending close. |
| Debug | Compare both approved sizes, check zoom and restore, fixed columns, message wrapping and row count. Toggle each filter independently, restore hidden rows and clear while filtered. Open before Go, inspect both directions and protocol switches, check one receipt per image including TEST, malformed payloads, full message text, bounded history, scrolling, Clear and close during transfer. Confirm no binary data or file output. |
| Files | Decline, duplicate, traversal, reserved DOS names, LFN off/on, unknown and mismatched sizes, foreign origin, redirects, expired grant, cancellation, disk full, socket loss and both completion orders. Verify exact bytes and no partial files. |
| Ownership | Repeat connect, decode, switch and close with another STB or curl user alive. Track owner counts, shared references, DPMI pages, temporary files and callbacks after last close. |
| WRP regression | Existing form, speed test, native formats, slice scrolling, map clicks, password handling, typing delay, refresh, downloads and old settings still work. No PRP traffic in WRP mode. |

### Reference interoperability run (§27.1)

Run the reference server locally at `127.0.0.1:4173`, then run
`make test-kyushiki PRP_REFERENCE=1`. This includes the deterministic
protocol tests for malformed messages, unknown commands, PING and recovery.
The live test uses the client transport, picture decoders and download
code in a fresh test directory. It checks handshake rejection and a new
connection, fixture pixels, input, anchor scrolling, history, TEST,
hello.txt and peer closure. The regular test group needs no reference
server. Use `make test-kyushiki-dos` for the native window tests.

Record server revision, sanitized offer and answer, platform and memory
peak. Use a local reference server when available. Keep deterministic
fixtures independent of it. Check source pixels before display palette
conversion and separately verify mapped output.

- At 320 × 240, zoom 1, PNG, no palette reduction, follow §26.1 through
  the blank snapshot and `NAV 0 /tests/fixture`. Expect red (40,40),
  green (280,40), blue (40,200), yellow (280,200).
- Click (160,132), wait for focus 1, type `ab`. Expect black at (280,40).
  Exercise Backspace and Enter. Verify no remote typing with focus none.
- Send `SCROLL 0 0 160 -1 -1`. Expect magenta at (32,112) and a SIZE
  offset of 160. Return to (0,0). Follow the link on `/tests/anchor` and
  check that SIZE moves the page to y=400 without a second SCROLL.
  VIEW 640 × 480 at scale 1 must yield a full matching image.
- At both levels, open `/tests/dialogs`. Acknowledge the alert, accept
  and cancel the confirmation, and distinguish an empty prompt answer
  from cancellation. Check that spaces and backslashes survive the reply.
- At 1024 × 768 and scale 1, send `SCROLL 0 0 80 620 90` twice on
  `/tests/scroll`. The right pane advances twice. Reverse one step and
  check horizontal movement in the lower pane. The left pane and document
  offsets stay unchanged.
- Navigate to `/tests`, check Back, Forward, Reload and Refresh against
  STATUS and HISTORY. Test each negotiated format at the maximized
  viewport size without changing the page. Exercise the first download in §26.4 at the fixture geometry.
  Expect ten bytes, `hello prp` followed by LF. That example negotiates
  partial updates. Use full images for this Level 1 run.
- Inject the §27.1 failures, verify recovery, answer PING and finish with
  QUIT. Exclude §27.2 from Level 1 acceptance.

### Repository checks for implementation

Run `make test-list` before changes. The Kyushiki and network groups
include `test-kyushiki`, `test-prp`, `test-kyushiki-dos`, `test-websocket` and
`test-ftp-dos`. The latter runs the NE2000 WebSocket guest mode.
Register new targets in
[tests/tests.mk](../tests/tests.mk) and [tests/manifest.csv](../tests/manifest.csv),
run individually and by group, then run `make check-test-tools`.

Run `make linux`, `make dos`, `make test-group GROUP='kyushiki network'`,
affected picture, memory, UI and Help checks, and the repository
clang-format 22.1.8 check. Inspect Make exit status and `make test-report`,
including KYUAPP.OUT and new guest reports. Follow the UI contract for
shared callers and gallery additions. Keep interactive Finder, gallery
and MCP workflows opt-in. Record any unavailable reference server or
native test as a gap. Do not claim conformance from mocks alone.

## Decisions to verify before release

- Check live preferences, including restoring full color, against a server
  supporting the extension. Check that Stop preserves the session and other tabs.
- Measure viewport, encoded-image and text limits on the smallest supported
  DOS configuration. Verify that long map batches do not starve input.
- Verify what non-ASCII input can round-trip through Finder's actual
  keyboard, clipboard and fonts. Keep any supported subset explicit in Help.
