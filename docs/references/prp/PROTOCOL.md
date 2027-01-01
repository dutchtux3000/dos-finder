---
title: Page Render Protocol (PRP)
version: 1
status: Draft
date: 2026-12-26
---

# Page Render Protocol (PRP)
## Version 1

### Abstract

This document specifies the Page Render Protocol (PRP), a simple line-oriented protocol carried over WebSocket. PRP allows a client to control and receive a rendered view of one or more web pages hosted in a remote browser. Images and requested selection text are transferred as binary WebSocket frames. Control information uses space-separated text lines. The protocol is designed to be easy to implement on constrained clients while remaining extensible through features and preferences.

### Status of This Memo

This document is a draft specification of PRP version 1.

### 1. Introduction

PRP provides a remote-browser session in which:

- A session may contain multiple pages (tabs or windows).
- Each page has its own viewport size.
- The client sets the scroll position and receives only the visible portion of each page. A snapshot reports the scroll position the browser is showing.
- Image format, color depth, update behaviour, and other options are negotiated.
- Binary transfers (images and selection text) use WebSocket binary frames. Downloads and uploads use HTTP(S) streams whose lifetime is tied to the WebSocket session.
- A client may implement Level 1, and it may add any part of Level 2. Both are version 1. Section 6.6 defines them.

### 2. Terminology

- **Session**: A server-side browser context associated with one WebSocket connection. Identified by a `session_id`.
- **Page**: A single browser tab or window inside a session, identified by a non-negative integer `page_id`.
- **Viewport**: The rectangular region the client wishes to see for a given page.
- **Content size**: The full scrollable dimensions of a page.
- **Feature**: An optional capability advertised during handshake.
- **Level**: A client profile for version 1. Level 1 is the picture of one page. Level 2 is the further behavior in section 6.6. A level is not a protocol version and has no token on the wire.

### 3. Transport

PRP uses a single WebSocket connection per session. See section 22 for endpoint selection and section 26.1 for a first connection to the reference server.

- Senders MUST send exactly one UTF-8 line per text message, terminated by LF (`\n`, 0x0A).
- Receivers also accept CRLF, a single trailing CR, or no terminator for compatibility. After removing that optional ending, receivers MUST reject any remaining CR or LF. A message cannot contain multiple commands.
- Binary frames carry image data or requested UTF-8 selection text.
- A binary frame always immediately follows the `FRAME`, `TEST`, or nonempty `TEXT` line that describes it and contains exactly the number of bytes stated in that line.
- WebSocket message boundaries define the end of each binary transfer.

### 4. Message Format

Every text message is a single line of the form:

```
COMMAND [arg ...]
```

- Arguments are separated by single spaces.
- Numeric fields are decimal integers (or floats where noted).
- Except where explicitly noted, argument values MUST NOT contain spaces.
- Unknown commands MUST be ignored.
- Lines are processed in order.

### 5. Protocol Version

The current version is **1**.

The version is supplied as the first argument of the `HELLO` command. A server that does not support the offered version MUST send an `ERROR` and close the connection.

Level 1 and Level 2 in section 6.6 use version 1. They do not add a version number.

### 6. Handshake and Session Establishment

#### 6.1. Client → Server

```
HELLO version width height [scale] [session_id]
FEATURES feature ...
FORMATS format ...
PREFER key value
READY
```

- `version` MUST be `1`.
- `width` and `height` define the initial viewport for the first page.
- `scale`, when present, is the initial zoom for the session. `1` is normal size.
- `session_id`, if present, requests resumption of an existing session.
- `FEATURES`, `FORMATS`, and `PREFER` MAY follow `HELLO` in any order.
- The client MUST end the offer with `READY`. The server MUST NOT send `SESSION` before it receives `READY`.
- The server MAY close the connection if `READY` does not arrive before its handshake timeout.
- A server that rejects the offered version MUST send `ERROR` and close the connection without waiting for `READY`.

#### 6.2. Server → Client

```
SESSION session_id
FEATURES feature ...
FORMATS format ...
PAGE page_id url
```

- The server sends this answer after `READY`.
- The server returns the negotiated subset of features and formats.
- A new session receives an initial page (normally `about:blank`).
- On successful resume the server sends `PAGES` followed by one `PAGE` line per existing page, then a snapshot of each page.

#### 6.3. Features

Features are short tokens. Both sides advertise support; only the intersection is used.

**Base protocol (always available, no feature flag required):**

- History (`BACK`, `FORWARD`, `RELOAD`, `HISTORY`)
- Stop (`STOP`)
- JavaScript dialogs (`DIALOG`, `DIALOGDEFAULT`, `DIALOGREPLY`, `DIALOGEND`)
- Refresh (`REFRESH`)
- Ping (`PING` / `PONG`)
- Shutdown (`SHUTDOWN`, `QUIT`)

**Optional features:**

| Feature    | Meaning                                      |
|------------|----------------------------------------------|
| `scroll`   | Scrolling and `SIZE`, including the snapshot scroll position |
| `multipage`| Multiple pages                               |
| `partial`  | Partial frame updates                        |
| `resume`   | Session resumption                           |
| `selection` | Read, clear or select all text               |
| `search`   | In-page search                               |
| `updates`  | Server-initiated change notifications        |
| `newpage`  | Control of new tabs/windows                  |
| `auth`     | Authentication                               |
| `upload`   | File upload                                  |
| `darkmode` | Page color scheme preference                 |

#### 6.4. Preferences

```
PREFER key value
```

Clients MAY send repeated `PREFER` lines during the handshake and after `READY` on the same connection.

| Key       | Example values       | Meaning                                      |
|-----------|----------------------|----------------------------------------------|
| `format`  | `ab8`, `png`         | Preferred image format                       |
| `colors`  | `full`, `2`, `16`, `216`, `256` | Palette selection before encoding |
| `quality` | `75`                 | JPEG quality (1–100)                         |
| `dither`  | `d`, `n`, `p`        | Dither mode                                  |
| `scale`   | `1.0`                | Session zoom                                 |
| `updates` | `off`, `on`, `2`     | Update push policy                           |
| `darkmode` | `off`, `on` | Light or dark page color scheme |
| `newpage` | `allow`, `block`, `samepage` | New-tab/window policy               |

After `READY`, the server MUST apply each valid preference in command order. Only the named setting changes. Unknown keys, invalid values, unnegotiated formats and preferences for unnegotiated features leave the current settings unchanged. No acknowledgement or second `READY` is required.

- Picture changes apply to the next snapshot of each page. That snapshot MUST include a full frame even with `partial`. Send `REFRESH` to see the change immediately.
- A change to `scale` sets session zoom as in `VIEW`, preserves viewport dimensions and sends a fresh full snapshot of each page.
- `updates` controls subsequent spontaneous updates and `newpage` controls subsequent popups and explicit `NEWPAGE` commands (section 7). Neither triggers a snapshot.
- When `darkmode` is negotiated, `PREFER darkmode on` requests a dark `prefers-color-scheme` and `off` requests light. Each handshake, including resume, defaults to light. The preference applies to all open pages, new pages, popups and `TEST` renders. Sites choose how to respond. A live change MUST send a fresh full snapshot of every open page, even with updates off or `partial` enabled.

#### 6.5. Resume

Requires feature `resume`. The server advertises `resume` only when the client offers it.

- A fourth `HELLO` argument is `scale` when it is a decimal, and `session_id` otherwise. When both are present, `scale` is fourth and `session_id` is fifth.
- `session_id` is an unguessable bearer token for a session this server created for the same origin.
- The server retains a session only after `resume` was negotiated and the socket closes without `QUIT` or a server shutdown. That close revokes download and upload grants. The browser context, page ids, URLs, and viewports are kept for 60 seconds.
- `QUIT`, server shutdown, and a failed handshake discard the session at once.
- `HELLO` width, height, and scale are validated on resume and do not replace the retained viewports. The new offer negotiates features and formats again. The same `SESSION` id is returned, then `PAGES` and `PAGE`, then a snapshot of each page.
- A connection that presents a live session id becomes the owner. The previous socket is closed with `SHUTDOWN resumed`.
- An unknown, expired, or discarded id is `ERROR resume failed`, and the server closes the connection. The error does not distinguish those cases.
- The next disconnect is retained only when the new handshake also negotiated `resume`.

#### 6.6. Client levels

Level 1 and Level 2 are client profiles for version 1. The level has no token on `HELLO` or on any other line. A client shows its profile by the features it offers and the commands it sends. A command is accepted or rejected under the rules in the rest of this document.

**Level 1** is one page, shown as a picture of the viewport.

The client offers `scroll` when it sends `SCROLL` and reads `SIZE`. It omits `multipage`, `partial`, `resume`, `search`, `selection`, `updates`, `newpage`, `auth`, `darkmode`, and `upload`. With `newpage` not negotiated, the server closes a tab or window the browser opens, and the session keeps a single page.

`partial` is not negotiated, so every snapshot carries a full `FRAME` of the viewport. The snapshot also carries `TITLE`, `HISTORY`, `FOCUS`, and `STATUS`. It carries `SIZE` when `scroll` is negotiated. The server sends `MAP` and the `AREA` lines that follow it. A Level 1 client ignores `MAP` and `AREA`.

| Action | Lines |
|--------|-------|
| Open the session at a width, height, and zoom | `HELLO` with `version`, `width`, `height`, and `scale` |
| Change width, height, or zoom | `VIEW` |
| Choose the image type | `FORMATS` and `PREFER format` |
| Choose the palette and dither | `PREFER colors` and `PREFER dither` |
| Choose JPEG quality | `PREFER quality` |
| Open an `http` or `https` address | `NAV` |
| Open words that are not an address | `NAV` with the search text |
| Back, and forward through history | `BACK`, `FORWARD` |
| Reload the document | `RELOAD` |
| Stop the page from loading | `STOP` |
| Answer JavaScript alerts, confirmations and prompts | `DIALOG`, `DIALOGDEFAULT`, `DIALOGREPLY`, `DIALOGEND` |
| Take a new picture of the loaded page | `REFRESH` |
| Click a point in the picture | `CLICK page_id x y` |
| Move up or down by one viewport | `SCROLL` |
| Type a string | `TYPE` |
| Backspace, or Enter | `KEY backspace`, `KEY enter` |
| See whether the keyboard is in a field | `FOCUS` |
| See the size and scroll position of the page | `SIZE` |
| Take a file the page downloads | `DOWNLOAD` |
| Time a sample image | `TEST` |
| Leave | `QUIT` |

- `CLICK page_id x y` is the left button and count 1. The point may lie on a scrollbar drawn in the viewport.
- Page up and page down send `SCROLL` with `mouse_x mouse_y` set to `-1 -1`. `scroll_y` moves by the viewport height from the position the client is showing, and `scroll_x` stays the same. The first position is `0 0`. `KEY pageup` and `KEY pagedown` do not move the page. The server ignores `KEY` and `TYPE` when the latest `FOCUS` for that page is `none`.
- `FOCUS page_id none` means the keyboard is not in a field. `FOCUS page_id area_id` means it is. The area id matches an `AREA` on that page. A Level 1 client does not need the area's type.
- When the server applies `TYPE` or `KEY`, it sends a snapshot.
- The client reads a long page by sending `SCROLL` and receiving a `FRAME` of the viewport. Width and height stay positive. The server sends only content that intersects the viewport.
- `PING`, `PONG`, and `LIST` are available. A Level 1 client may omit them.

A Level 1 offer:

```
HELLO 1 1024 768 1
FEATURES scroll
FORMATS png jpeg
PREFER format png
PREFER colors 216
PREFER dither n
PREFER quality 75
PREFER scale 1
READY
```

**Level 2** is the rest of this protocol, including every base command. A Level 2 client must be able to send `STOP`. A client may use any other part of this protocol. For each part below that names a feature, the client offers that feature.

- More than one page: feature `multipage`, the commands `NEWPAGE`, `CLOSE`, and `LIST`, the replies `PAGES` and `PAGE`.
- Browser popups: feature `newpage` and `PREFER newpage` with `allow`, `block`, or `samepage`. Section 7 defines how the two features interact.
- Text selection uses feature `selection`, commands `GETSELECTION`, `CLEARSELECTION`, and `SELECTALL`, and replies `SELECTION` and `TEXT`.
- In-page find: feature `search`, the commands `SEARCH`, `NEXT`, `PREV`, and `CLEAR`, and the replies `MATCH` and `NOMATCH`.
- A notice that the page changed: feature `updates` and the line `CHANGED`.
- A picture of only the changed rectangle: feature `partial`, and `FRAME` with `x y`.
- Sign-in: feature `auth`, the line `AUTHREQ`, and the command `AUTH`.
- Sending a file to the page: feature `upload` and the line `UPLOAD`.
- Page color scheme uses feature `darkmode` and `PREFER darkmode on` or `PREFER darkmode off`.
- Reconnect: feature `resume` and `session_id` on `HELLO`.
- Pointer actions beyond one left click: `MOUSE`, `DOWN`, `UP`, a `button` other than `1`, a `count` other than `1`, and the modifiers `shift`, `ctrl`, `alt`, and `meta`.
- `KEY` names other than `enter` and `backspace`, and a modifier on `KEY`. `KEY 0 a ctrl` is one such line.
- Reading `MAP` and `AREA` for hit targets. The server sends those lines to every client.

### 7. Page Management

**Client → Server**

```
NEWPAGE
LIST
CLOSE page_id
```

**Server → Client**

```
PAGES count
PAGE page_id url
```

- `LIST` is available in every session, including one that did not negotiate `multipage`. The server sends `PAGES n` followed by exactly `n` `PAGE` lines in ascending page id order.
- `NEWPAGE` and `CLOSE` require negotiated `multipage`. Otherwise the server sends `ERROR multipage is not negotiated` and does not change the page set.
- Page ids are session-scoped integers starting at 0. A closed id is not reused. A command for an unknown id sends `ERROR unknown page`.
- The initial page uses the `HELLO` viewport. `NEWPAGE` creates `about:blank` with the current viewport and scale of page 0, or of the lowest remaining page id when page 0 is already closed. The server announces that page with one spontaneous `PAGE` line, then that page's title, history, size, frame, map, focus, and status.
- `CLOSE` of the only remaining page sends `ERROR page_id cannot close the last page`. After any other close, the server sends a `PAGES` snapshot of the pages that remain.
- A `PAGE` line that is not part of a `PAGES` batch announces a new page. A `PAGES` batch replaces the page set. The batch is the reply to `LIST` or the notice that a page closed.
- If the browser closes the last page, the server creates a replacement `about:blank` page and announces it with a spontaneous `PAGE` line.
- Only negotiated `newpage` enables `PREFER newpage`. At handshake the policy defaults to `allow` when omitted or invalid.

| `multipage` | `newpage` | Policy | Browser popup | Explicit `NEWPAGE` |
|---|---|---|---|---|
| No | No | — | Block | Error |
| Yes | No | — | Block | Create page |
| No | Yes | `allow` | Block | Error |
| No | Yes | `block` | Block | Error |
| No | Yes | `samepage` | Navigate opener | Error |
| Yes | Yes | `allow` | Create page | Create page |
| Yes | Yes | `block` | Block | Ignore |
| Yes | Yes | `samepage` | Navigate opener | Ignore |

- Error means `ERROR multipage is not negotiated`. Ignore means no action and no reply. An explicit `NEWPAGE` has no destination URL.
- Block closes the popup without announcing it. Navigate opener closes the popup and navigates its opener under the rules for `NAV`, without announcing a new page.
- A popup that creates a page inherits its opener's viewport and is announced with a spontaneous `PAGE` line. If the opener is gone, use the lowest remaining page id for navigation or viewport inheritance.
- Page limits apply only to creation. At the limit the server closes unannounced popups and MAY refuse an explicit creation with `ERROR too many pages`.

### 8. Navigation and History

**Client → Server**

```
NAV page_id target
BACK page_id
FORWARD page_id
RELOAD page_id
STOP page_id
```

**Server → Client**

```
STATUS page_id loading url
TITLE page_id text
HISTORY page_id can_back can_forward
```

- The `NAV` target is the nonempty remainder of the line and may contain spaces. The server opens HTTP(S) URLs, `about:blank`, and paths relative to the PRP origin. It rejects other schemes and embedded credentials.
- The server supplies a scheme for bare hosts such as `example.com/docs` and `localhost:8080`. It sends plain words to its configured search engine. `STATUS` reports the resolved URL.
- `loading` is `0` or `1`.
- `TITLE` text may contain spaces (remainder of the line).
- `can_back` / `can_forward` are `0` or `1`.
- `RELOAD` reloads the current document for that page. It needs no feature flag. The server sends `STATUS` with `loading` 1 and the current URL, drops any active search on that page, then sends a snapshot when the reload finishes.
- A failed reload sends `ERROR` with that page id and the text `navigation failed`, then `STATUS` with `loading` 0 and the current URL.
- `STOP` stops document loading on that page. It needs no feature flag. Level 1 and Level 2 clients must be able to send it. The server handles it immediately and does not queue it behind the load. A client keeps reading while a load is outstanding and may send `STOP` before that load finishes.
- `STOP` applies to an in-progress `NAV`, `BACK`, `FORWARD`, or `RELOAD`, including one that has not started, to a document load one of those commands is waiting on, and to the post-load settling delay. It also ends a document-load wait already started by a click, key, or type. It does not discard a click, key, or type that has not started. Other pages, downloads, and uploads are left as they are.
- The server stops the browser from loading that page and ends the navigation timer for that load. A pending Basic challenge for that page is cancelled. `STOP` does not send `ERROR navigation failed`.
- When a load is in progress, the server sends one snapshot of the document that remains. That snapshot ends with `STATUS` loading 0 and does not send `CHANGED`. If the new document never committed, the snapshot is the previous page. A `STOP` that cancels a queued `NAV`, `BACK`, `FORWARD`, or `RELOAD` before `STATUS` loading 1 was sent does nothing further.
- If that page is not loading and no `NAV`, `BACK`, `FORWARD`, or `RELOAD` for it is waiting to start, `STOP` does nothing: no error and no snapshot.
- `STOP` with any field other than the page id is `ERROR invalid STOP`.
- An unknown page id sends `ERROR unknown page`.

### 9. Viewport, Scrolling and Size

Viewport is **per page**.

**Client → Server**

```
VIEW page_id width height [scale]
SCROLL page_id scroll_x scroll_y mouse_x mouse_y
```

All five `SCROLL` arguments are required. Both modes use the existing `scroll` feature.

- With `mouse_x mouse_y` equal to `-1 -1`, `scroll_x scroll_y` are absolute document offsets in CSS pixels. The server clamps them to the document bounds. Use this mode for scrollbars, keyboard paging and clients without a pointer. For example, `SCROLL 0 0 250 -1 -1` moves page 0 to document position (0, 250).
- Otherwise, the mouse coordinates MUST identify a pixel inside the current viewport, in the same coordinate system as `CLICK`. The two scroll values are signed integer wheel deltas in viewport pixels. Positive values move right and down. For example, `SCROLL 0 0 -80 400 300` delivers an upward wheel movement of 80 pixels at (400, 300). The browser determines the target and handles scroll chaining.
- Missing or malformed arguments, mixed negative and non-negative mouse coordinates, negative pairs other than `-1 -1`, and points outside the viewport produce `ERROR invalid SCROLL`.
- Each wheel command is a separate movement, even when identical to the previous one. Clients MUST NOT clamp wheel deltas to document bounds or suppress them when `scrollable` is 0. An inner element can scroll even when the document fits.
- Both modes produce a snapshot, including when updates are off. `SIZE` describes only the document. Scrolling an element can change the picture while leaving `SIZE` unchanged.

**Server → Client**

```
SIZE page_id content_width content_height scrollable [scroll_x scroll_y]
```

- `scrollable` is `1` if the content is larger than the viewport in at least one dimension, otherwise `0`.
- `scroll_x` and `scroll_y` are the document scroll offsets, in CSS pixels, of the viewport in this snapshot. They are optional and appear together. The reference server always sends both. Each is a non-negative integer, clamped to the document bounds the same way as absolute `SCROLL`. Omit both, or send both. A receiver ignores a single extra field. When both fields are present, each MUST be a non-negative integer; otherwise the line is invalid. Further fields are ignored.
- A client that reads the offsets replaces its scroll position for that page. It does not send `SCROLL` for that update. The next absolute scroll calculation starts from the reported position. A `SIZE` line without offsets leaves the client's position in place, except when the new content size clamps it.
- Optional `scale` sets the session zoom. `1` is normal size. `2` draws every page twice as large inside its current viewport. Width and height do not change, and the frame has one pixel per viewport pixel.
- Coordinates in `FRAME`, `MAP`, and `AREA` are relative to the current viewport of that page.
- The server MUST only transmit content that intersects the current viewport.

### 10. Mouse and Keyboard

**Client → Server**

```
MOUSE page_id x y [modifier ...]
DOWN page_id x y button [count] [modifier ...]
UP page_id x y button [count] [modifier ...]
CLICK page_id x y [button [count]] [modifier ...]
TYPE page_id text with spaces allowed
KEY page_id name [modifier ...]
```

A `modifier` is `shift`, `ctrl`, `alt`, or `meta`. Zero or more may follow the other arguments. They MUST appear in that order and MUST NOT repeat. Any other trailing token makes the line invalid.

- `x` and `y` are viewport pixels.
- `button` is `1` (left), `2` (middle), or `3` (right). On `CLICK` it defaults to `1`. On `DOWN` and `UP` it is required.
- `count` is `1`, `2`, or `3`. Omitted means `1`. It is the click count of that button event (`UIEvent.detail`).
- On `CLICK`, `count` is accepted only after an explicit `button`. `CLICK 0 10 20 2` is a middle click of count 1. `CLICK 0 10 20 1 2` is a left double-click. `CLICK 0 10 20 shift` is a left click of count 1 with Shift.
- `DOWN` and `UP` each carry the count of that one press. A double-click is a press of count 1 followed by a press of count 2, and the count on `UP` matches the `DOWN` it releases. A second press with count 2 produces a double-click.
- `CLICK` is one complete press for a client that does not drag. A count of 2 or 3 includes the leading presses, so `CLICK` with count 2 is a double-click and count 3 is a triple-click. A client MUST NOT also send `DOWN` and `UP` for that same gesture.
- `MOUSE` moves the pointer and does not change which buttons are down. Clients SHOULD throttle it (for example to 20 messages per second or fewer). A drag repeats `MOUSE` between `DOWN` and `UP`.
- The server holds the named modifier keys only while it performs that command, then releases them. A gesture that needs a modifier repeats it on every line of the gesture. `TYPE` takes no modifiers.
- A point outside the viewport is ignored for `MOUSE`, `DOWN`, and `CLICK`. `UP` still releases the button, at the nearest point inside the viewport, so a button cannot stay down.
- The server sends a snapshot after `UP` and `CLICK`. It also sends a snapshot after `TYPE`, and after a `KEY` it applies. `MOUSE` and `DOWN` do not send a frame by themselves. A `TYPE` or `KEY` the server ignores does not send a snapshot. Section 6.6 lists the lines a Level 1 client sends.
- `TYPE`: everything after `page_id` is the text (spaces allowed).
- `KEY` names are `enter`, `backspace`, `tab`, `escape`, `up`, `down`, `left`, `right`, `pageup`, `pagedown`, `home`, `end`, `delete`, `space`, `shift`, `ctrl`, `alt`, `meta`, one letter `a` through `z`, or one digit `0` through `9`. A name outside that set is `ERROR unknown key`.
- When the `KEY` name is itself `shift`, `ctrl`, `alt`, or `meta`, that same modifier MUST NOT be repeated after the name. `KEY 0 shift shift` is invalid. `KEY 0 a ctrl` is Control+A.

```
DOWN 0 12 40 1 1 shift
MOUSE 0 80 40 shift
UP 0 80 40 1 1 shift
CLICK 0 12 40 1 2
KEY 0 a ctrl
```

**Server → Client**

```
FOCUS page_id area_id
FOCUS page_id none
```

- Clients SHOULD send `TYPE` and `KEY` only when the latest `FOCUS` for that page is not `none`.
- The server ignores keyboard input when focus is `none`.

#### 10.1. JavaScript dialogs

Level 1 and Level 2 clients MUST handle JavaScript dialogs. No feature or preference is required. The server sends these lines even when updates are off.

Server → Client

```
DIALOG page_id dialog_id type origin [message]
DIALOGDEFAULT page_id dialog_id [default_value]
DIALOGEND page_id dialog_id
```

Client → Server

```
DIALOGREPLY page_id dialog_id action [value]
```

- Each `dialog_id` is a non-negative integer unique on this connection. At most one dialog is pending per page. Clients can queue dialogs from different pages and present them in arrival order.
- `origin` is the top-level page origin, including a non-default port when present, or `null` for an opaque origin. Display it separately from the site's message. Treat the message and default as plain text.
- For `prompt` only, the next WebSocket message MUST be a `DIALOGDEFAULT` line with matching ids, even for an empty default. Wait for that line before showing the prompt.
- Each of `message`, `default_value` and `value` takes the rest of its line after one separator space. An absent field means the empty string. Preserve all further spaces. Encode backslash as `\\`, carriage return as `\r` and line feed as `\n`. Decode escapes once, left to right. Other escapes and a final unpaired backslash are invalid. Quotes have no special meaning.
- Reply once with the same page and dialog ids. Only `ok` for a prompt may carry a value. The client should map Escape to acknowledgement for an alert and cancellation for a confirmation or prompt.

| Type | `ok` | `cancel` |
|---|---|---|
| `alert` | Acknowledge | Acknowledge |
| `confirm` | Return `true` | Return `false` |
| `prompt` | Return the supplied string, including the empty string if omitted | Return `null` |

A prompt with a two-line message and an edited answer

```
S DIALOG 0 7 prompt https://example.org Welcome\nWhat is your name?
S DIALOGDEFAULT 0 7 Ada Lovelace
C DIALOGREPLY 0 7 ok Jane Doe
```

- The page script waits for the answer. The server MUST process the reply immediately, even during navigation or input, and suspend the navigation timer while waiting. After the script continues, the pending command's snapshot reports the result. For a dialog opened while idle the server sends a snapshot after the answer, even with updates off.
- When `STOP` interrupts a load or the page closes, the server dismisses its pending dialog and sends `DIALOGEND`. Drop that dialog without replying. A normal reply needs no `DIALOGEND`. On disconnect both sides discard all pending dialogs, including before resume. The server dismisses dialogs that open while disconnected.
- A malformed reply gives `ERROR invalid DIALOGREPLY`. An unknown page gives `ERROR unknown page`. A stale or mismatched dialog id on a known page gives `ERROR unknown dialog`. Errors leave the current dialog pending.
- This exchange excludes `beforeunload` and HTTP authentication.

### 11. Images and Maps

**Server → Client**

```
FRAME page_id format width height length [x y]
```

Immediately followed by a binary WebSocket frame of exactly `length` bytes.

- Optional `x y` indicate a partial (dirty-rectangle) update inside the viewport.
- Multiple `FRAME` lines may be sent for one logical update.
- The server advertises `partial` only when the client offers it.
- Without negotiated `partial`, `x y` is omitted and `width` and `height` are the full viewport image.
- With negotiated `partial`, the first frame for a page is a full viewport image. `VIEW` starts again with a full viewport image. After that, a snapshot whose pixels changed in a smaller rectangle sends one `FRAME`. Its `width` and `height` are the rectangle, and its `x y` is the rectangle's top-left corner in the same pixel grid as the full frame. That grid is the viewport. Zoom changes how large the page is drawn inside the viewport and does not change the grid.
- When `partial` is negotiated, a change that covers the whole viewport is a full frame, and a snapshot with no pixel change omits `FRAME` unless a full frame is required by section 6.4, by `VIEW`, or by `REFRESH` with `full`.
- The client draws a partial frame on top of the previous composite for that page and keeps the composite when it switches pages.

```
MAP page_id count
AREA page_id id x y w h type [href]
```

- Exactly `count` `AREA` lines follow a `MAP`.
- The server sends `MAP` and `AREA` to every client. A Level 1 client ignores them and clicks with `CLICK`. Section 6.6 defines that profile.
- `type` examples: `a`, `button`, `input`, `textarea`, `select`, `scroll`.
- `href` is optional and MUST NOT contain spaces.

**Format test (client → server):**

```
TEST format [width height]
```

Server replies with:

```
TEST format width height length
```

followed by a binary test image. Used by the client to measure decode speed. `width` and `height` on the request are optional and are sent together. They are the rendered size in pixels. When they are omitted, the server uses 640×480.

The reference server implements `png`, `jpeg` and `gif`. The tokens `gip`, `abm`, `abm3` and `ab8` are examples of possible extensions. Only use formats returned in the server's `FORMATS` answer.

- The server advertises the intersection of the client's `FORMATS` offer and the formats it implements, in the order `png`, `jpeg`, `gif`. An omitted offer means `png`. If the intersection is empty, the server sends `ERROR no common image format` and closes the connection.
- `gif` is one still image. With a numeric `colors` value, the frame uses that palette. With `full` or no palette preference, the frame keeps every color if there are at most 256, and otherwise uses the 256-color palette.
- `PREFER format` selects the frame format when that token was negotiated. The initial default is the first negotiated format. An unnegotiated value after `READY` leaves the selected format unchanged.
- `PREFER quality` is an integer from 1 to 100 and applies to `jpeg`. The default is 75. Any other value is ignored.
- A numeric `PREFER colors` value (`2`, `16`, `216`, or `256`) limits the palette before encoding. `PREFER colors full` removes the limit and is the default when omitted during the handshake. PNG preserves the original colors, JPEG still uses lossy compression, and GIF still supports at most 256 colors. Other values are ignored.
- `PREFER dither` is `n` (nearest, the default), `d` (Floyd–Steinberg, left to right), or `p` (4×4 ordered). The server retains the selected mode while `colors` is `full` and applies it only with a numeric palette size. Any other value is ignored.
- Palettes are fixed. `2` is black or white by rounded luminance `0.299 R + 0.587 G + 0.114 B`, with values below 128 mapping to black. `16` is red `{0, 85, 170, 255}` and green and blue `{0, 255}`. `216` is the web-safe cube `{0, 51, 102, 153, 204, 255}` on each channel. `256` is red and green `{0, 36, 73, 109, 146, 182, 219, 255}` and blue `{0, 85, 170, 255}`. Nearest color is per channel, except `2`, which uses luminance.
- `TEST` renders `/tests/article` in a browser page that is not part of the session, then encodes that viewport with the requested format and the session's color scheme, quality, colors, and dither preferences. The picture does not replace a page or change its URL. A format outside the negotiated set sends `ERROR unsupported format`. A width outside 1 through 1920, or a height outside 1 through 1080, sends `ERROR viewport is out of range`.

### 12. Search

Requires feature `search`. The server advertises `search` only when the client offers it.

**Client → Server**

```
SEARCH page_id query
NEXT page_id
PREV page_id
CLEAR page_id
```

**Server → Client**

```
MATCH page_id index total
NOMATCH page_id
```

- `query` is the rest of the line after `page_id` and MAY contain spaces. An empty query matches nothing.
- The search is a case-insensitive, non-overlapping substring over rendered text, in document order. Text in `script`, `style`, `noscript`, and `template`, and text that is not displayed, is skipped. Text-like input and textarea values are included.
- Matches are numbered from 1. `SEARCH` selects match 1. `NEXT` and `PREV` move that selection and wrap.
- The server scrolls the window by the smallest amount that places the selected match fully inside the viewport. A match larger than the viewport is aligned to the top or to the left.
- A hit sends `MATCH page_id index total` and a fresh snapshot. No hit sends `NOMATCH page_id` and clears the selection.
- `NEXT` or `PREV` with no active query sends `NOMATCH`.
- `CLEAR` drops the query and selection and has no match reply. A snapshot follows only when a query was active.
- Without negotiated `search`, these commands send `ERROR search is not negotiated`.
- An unknown page id sends `ERROR unknown page`.

#### 12.1. Text selection

The optional Level 2 feature `selection` is negotiated independently of `search`, `multipage`, and `updates`. Each page keeps its own selection. The server never accesses the client's clipboard.

**Client → Server**

```
GETSELECTION page_id
CLEARSELECTION page_id
SELECTALL page_id [document]
```

**Server → Client**

```
SELECTION page_id bytes
TEXT page_id bytes
```

- Every negotiated snapshot includes `SELECTION` after `FOCUS` and before `STATUS`, even when there is no image. It reports the UTF-8 byte count of the selected plain text, or 0 for no readable selection. No payload follows this notice. Pointer gestures and search matches use the same selection.
- `GETSELECTION` reads the current selection when the command runs. It sends `TEXT` without changing the selection or taking a snapshot. The length can differ from the last notice. A positive length requires exactly one immediately following binary WebSocket message of that many UTF-8 bytes. Preserve whitespace, including tabs and line breaks. `TEXT page_id 0` is complete by itself.
- A focused text field or textarea supplies the selected part of its value. Password selections MUST report zero bytes and MUST NOT return password contents. Document selections use the browser's plain text representation.
- `CLEARSELECTION` collapses the selection, preserving focus, scroll position and any active search query. `NEXT` and `PREV` can still continue the search. Search's `CLEAR` retains its existing meaning.
- `SELECTALL` selects the contents of the focused text field, textarea or editable region, otherwise the selectable document text including off-screen content. `SELECTALL page_id document` selects document text even when an editor has focus. Both forms and `CLEARSELECTION` send a fresh snapshot.
- Without negotiation these commands send `ERROR selection is not negotiated`. An unknown page sends `ERROR unknown page`. If retrieval exceeds the server limit, send `ERROR page_id selection too large` without truncation or a binary message. A browser operation that fails sends `ERROR page_id selection failed`.
- Clients should write to their local clipboard only for a user-requested copy on the corresponding page. Avoid recording payload contents in traffic logs.

### 13. Refresh and updates

**Refresh (base protocol)**

**Client → Server**

```
REFRESH page_id [full]
```

- `REFRESH` sends a snapshot of the page that is already loaded. It does not send `CHANGED`. It needs no feature flag.
- The frame in that snapshot follows section 11.
- Optional `full` asks for the whole image instead of the changed rectangle. The snapshot then includes one full viewport `FRAME` and omits `x y`. That frame is sent even when `partial` is negotiated and even when no pixel changed. The server keeps that image as the baseline for a later partial snapshot.
- Any other extra field is `ERROR invalid REFRESH`.
- An unknown page id sends `ERROR unknown page`.

**Change notices**

Requires feature `updates`. The server advertises `updates` only when the client offers it.

**Server → Client**

```
CHANGED page_id
```

- `PREFER updates off` is the default. `on` allows at most 4 spontaneous updates per second on each page. An integer from 1 to 30 allows that many per second. Invalid values are ignored.
- A spontaneous update is a DOM change that happens outside a client command. The server sends `CHANGED page_id` and then a snapshot. Changes that happen while a command is running are part of that command's snapshot and do not send `CHANGED`.
- Until feature `partial` is negotiated, these snapshots are full frames. When `partial` is negotiated, the frame in a snapshot follows the dirty-rectangle rules in section 11.
- An unknown page id sends `ERROR unknown page`.

### 14. Downloads and Uploads

**Downloads (base protocol)**

**Server → Client**

```
DOWNLOAD page_id id filename size url
```

- The file is streamed over HTTP(S) at `url`.
- `url` MAY be a relative path. Clients resolve a relative `url` against the HTTP(S) origin of the PRP server. Absolute URLs are also allowed.
- Web clients MUST NOT request a transfer URL that resolves to a different origin.
- `id` is an unguessable token bound to the live WebSocket session. The grant is single-use.
- Aborting the HTTP transfer or closing the WebSocket MUST stop the underlying stream and revoke the grant.
- `filename` and `url` MUST NOT contain spaces.
- `size` may be `0` if unknown.

**Uploads (feature `upload`)**

Requires feature `upload`. The server advertises `upload` only when the client offers it.

**Server → Client**

```
UPLOAD page_id id url
```

- A page opens a file chooser by activating a file input. When `upload` is negotiated, the server sends `UPLOAD` for that chooser. The grant follows the download rules: unguessable `id`, relative `url`, no spaces, single-use, and bound to the live session.
- The client submits one file with `POST`. The body is the raw file bytes. `Content-Type` is the media type; omitted or invalid means `application/octet-stream`. `Content-Disposition` carries `filename`. A missing name becomes `upload`. The server keeps letters, digits, `.`, `_`, and `-` in the name.
- A finished `POST` responds `204` and assigns that file to the input that opened the chooser.
- `DELETE` on the same URL cancels the chooser and responds `204`.
- Aborting a `POST` before it finishes, or closing the WebSocket, cancels the chooser and revokes the grant.
- A later request for a used or cancelled id is `404`. Any method other than `POST` or `DELETE` is `405` and does not consume the grant.
- A body larger than 32 MiB is `413`. The chooser is cancelled.
- Without negotiated `upload`, the server dismisses the chooser and does not send `UPLOAD`.
- A new chooser for the same page cancels the previous grant.

### 15. Authentication

Requires feature `auth`. The server advertises `auth` only when the client offers it.

**Client → Server**

```
AUTH page_id scheme value
```

**Server → Client**

```
AUTHREQ page_id scheme realm
```

- `scheme` is a token. `realm` and `value` are the rest of the line and MAY contain spaces. None of these fields contain a newline.
- The implemented scheme is `basic`, sent in lowercase. A `401` whose challenge is not Basic is delivered to the page and does not send `AUTHREQ`.
- For `basic`, `value` is `username:password`, split on the first colon. The password MAY contain colons and spaces. An empty `value` cancels the challenge and the page receives the original `401`.
- Without negotiated `auth`, the server does not send `AUTHREQ`. The page receives the `401`.
- With negotiated `auth`, a Basic `401` on an HTTP(S) document navigation to any origin sends one `AUTHREQ` for that page, origin, and realm. Later `401` responses for the same challenge wait on that answer. After `AUTH`, the server retries the request with `Authorization: Basic`. Accepted credentials are reused only on document navigations to that exact origin (scheme, host and port). Each redirect hop is checked independently. The server MUST NOT attach these credentials to subresources or API requests, or prompt for those requests.
- A `401` after credentials were sent drops those credentials and delivers that `401`. The server does not retry a failed password on its own. A later request MAY prompt again.
- `AUTH` for an unknown page is `ERROR unknown page`. Without negotiated `auth`, `AUTH` is `ERROR auth is not negotiated`. `AUTH` when nothing is pending is `ERROR no authentication is requested`. A scheme other than `basic` is `ERROR unsupported scheme` and does not answer a pending Basic challenge.
- Closing the session, or recreating the browser context, cancels a pending challenge so navigation does not stay blocked.
- The server MUST NOT log credentials or realms. The web client's Network panel masks `AUTH` values and `AUTHREQ` realms by default. Users may reveal them explicitly for debugging. Closing the panel masks them again. Raw details are held in memory until the row is removed, the log is cleared or the connection ends.

### 16. Keep-alive and Shutdown

```
PING
PONG
QUIT
SHUTDOWN reason
```

- Either side may send `PING`; the other MUST reply with `PONG`.
- `PING` is optional and may be used by the client for keepalive or latency measurement.
- After `SHUTDOWN` the server closes the WebSocket.
- `QUIT` is a polite client request to end the session.

### 17. Error Handling

```
ERROR [page_id] text
```

- `page_id` is optional (omit for session-level errors).
- Text may contain spaces.

### 18. Example Session

This abbreviated exchange omits the initial blank-page snapshot. The first block is the client offer, the second is the server answer, and the last two show a navigation and its illustrative response. Section 26 includes complete exchanges with message directions.

```
HELLO 1 1024 768
FEATURES scroll multipage search
FORMATS png jpeg
PREFER format png
PREFER colors 216
PREFER quality 75
PREFER updates off
READY
```

```
SESSION a1b2c3d4e5f6
FEATURES scroll multipage search
FORMATS png jpeg
PAGE 0 about:blank
```

```
NAV 0 https://example.com/
```

```
STATUS 0 1 https://example.com/
TITLE 0 Example Domain
HISTORY 0 1 0
SIZE 0 1024 2400 1 0 0
FRAME 0 png 1024 768 58234
<binary image>
MAP 0 2
AREA 0 0 150 80 120 30 a https://www.iana.org/domains/example
AREA 0 1 10 10 40 20 button
FOCUS 0 none
STATUS 0 0 https://example.com/
```

### 19. Security Considerations

- `session_id` values MUST be unguessable.
- Download and upload URLs SHOULD be unguessable and bound to the session.
- `AUTH` credentials and `AUTHREQ` realms are plaintext protocol fields. Use HTTPS and WSS in production. TLS on the client connection does not protect a subsequent Basic sign-in to an HTTP website.
- The reference server listens over HTTP and WS. By default a WebSocket upgrade with an `Origin` header MUST match the direct HTTP origin. Native clients may omit `Origin`.
- For a reverse proxy, set both `PRP_TRUSTED_PROXY` (the proxy's immediate peer IP as seen by the server, e.g. `127.0.0.1`) and `PRP_PUBLIC_ORIGIN` (a canonical HTTP(S) origin, e.g. `https://prp.example`, without a trailing slash). Terminate TLS at the proxy for HTTPS/WSS. Forward the original `Origin` header and support WebSocket upgrades.
- In proxy mode only that peer may upgrade. Any supplied `Origin` MUST match the configured public origin exactly. Forwarded headers do not establish trust. Restrict backend access to the proxy. The server browser must be able to reach the public origin for relative navigation.
- The server MUST abort associated HTTP streams when the WebSocket disconnects, including when the browser session is retained for resume.

### 20. Extensibility

New features and `PREFER` keys MAY be added. Receivers MUST ignore unknown commands, features, preference keys, and extra arguments.

### 21. Acknowledgements

This protocol draws inspiration from the Web Rendering Proxy (WRP) and its dedicated clients, while providing a clean, extensible, multi-page design suitable for both modern and constrained clients.

### 22. Connection and Endpoint Discovery

For a first client, start with section 26.1. It needs a WebSocket library that distinguishes text from binary messages, a PNG decoder and a way to display a 320 × 240 image. No server source code is required. The fixture examples require a running reference server.

PRP v1 defines no discovery exchange. Let the user supply a full WebSocket URL. If given the reference server's HTTP(S) origin, keep its host and port, change the scheme as shown below and use the path `/prp`.

| Deployment | WebSocket endpoint | Origin for HTTP transfers |
|---|---|---|
| Local reference server | `ws://127.0.0.1:4173/prp` | `http://127.0.0.1:4173` |
| Example TLS proxy | `wss://prp.example/prp` | `https://prp.example` |

Loopback refers to the machine running the client. A client on another device needs a reachable server address. The reference server binds to `127.0.0.1` by default. A browser client should be served from the same origin as the endpoint to pass the upgrade checks in section 19. A separate source repository does not require a separate deployment origin.

Open a standard WebSocket without a required subprotocol. Wait for the open event before sending `HELLO`. An HTTP upgrade failure occurs before PRP begins. Check the endpoint, TLS certificate and origin policy before retrying. An optional `GET /healthz` on the reference HTTP origin returns `{"ok":true}` when the browser pool is ready. This does not test the WebSocket upgrade.

### 23. Reference Server Limits and Defaults

These values describe the reference implementation. Other servers can have different operational limits. There is no limits query in v1. The rules in sections 3–20 still apply.

| Setting | Reference behavior |
|---|---|
| Viewport in `HELLO` and `VIEW` | Width 1–1920 and height 1–1080, inclusive, in whole pixels. Both are required. The web client starts at 1024 × 768. |
| Session zoom | Decimal greater than 0 and at most 4. Defaults to 1. On a new session an explicit `HELLO` scale takes precedence over `PREFER scale`. |
| Open pages | Up to 8 simultaneously. A page id can exceed 7 after pages close. |
| Handshake | 10 seconds by default to complete the offer. Send `READY` without waiting for `SESSION`. |
| WebSocket idle timeout | 120 seconds. For long idle periods a client can send a PRP `PING` every 60 seconds and handle `PONG`. |
| Selected text per retrieval | 1 MiB by default, configurable in bytes with `PRP_SELECTION_LIMIT`. |
| Incoming WebSocket payload | 1 MiB at the server. This limit does not bound image sizes received by the client. |
| Incoming control line | 65,536 UTF-16 code units after UTF-8 decoding, including the line ending. The wire encoding is UTF-8. |
| Document navigation | 15-second navigation timer, suspended during a pending Basic challenge or JavaScript dialog. `STOP` ends that timer and the settling delay for that page. With updates off, allow an additional settling delay after document load (default 2 seconds). |
| Resume | Retained for 60 seconds after an eligible disconnect. See section 6.5. |
| Formats | `png`, `jpeg`, `gif` in server preference order. Omitting `FORMATS` offers only `png`. Default JPEG quality is 75. |
| Updates | Off by default. `on` allows up to 4 per second per page. Explicit rates are 1–30. |
| Transfers | Uploads up to 32 MiB. Download size is reported as `0` (unknown). Grants are single-use. |

### 24. Client State Machine

The states below are local implementation guidance. They add no wire tokens.

| State | Event | Action and next state |
|---|---|---|
| Disconnected | User connects | Open the configured endpoint and enter Connecting. |
| Connecting | Socket opens | Send the offer through `READY` and enter Handshaking. For resume, include the previous session id after an explicit scale and offer `resume` again. |
| Handshaking | `SESSION`, `FEATURES`, `FORMATS` | Store the answer for this connection. Wait for the page announcement or page list. |
| Handshaking | New `PAGE`, or complete resume `PAGES` batch | Enter Active. Initialize each page from its snapshot before enabling pointer input on it. |
| Handshaking | Rejection and close | Return to Disconnected. On `ERROR resume failed`, discard the stale id. A fresh session requires another connection without that id. |
| Active | `ERROR` | Report the failure for the indicated page or session. Keep reading while connected. An error need not close the socket. |
| Active | Unexpected socket loss | Invalidate transfers and pending challenges. If eligible, reconnect within the retention window. Otherwise return to Disconnected. |
| Active | User stops the load | Send `STOP page_id` and keep reading. The snapshot that follows ends loading. |
| Active | User ends session | Send `QUIT`, forget the id and wait for closure. |
| Any connected state | `SHUTDOWN` | Stop sending commands and return to Disconnected on close. On `SHUTDOWN resumed`, another socket owns the session. Do not reconnect automatically. |

Use `PREFER` to change settings while connected (section 6.4). The server ignores `FEATURES` and `FORMATS` after `READY`. To change those offers, reconnect using resume when available. Use `VIEW` to resize a viewport or change zoom. Resume preserves the existing viewports and zoom. Rebuild the page list, negotiated capabilities and image buffers from the new connection. Avoid replaying clicks, typed text or uploads whose outcome is unknown.

### 25. Client Implementation Guidelines

#### 25.1. Receiving messages

Use complete WebSocket messages, reassembling transport fragments if the library exposes them. Maintain one ordered receiver per socket.

1. For a text message, apply section 3 and split only the fixed fields. Preserve the remaining text, including spaces, for fields such as titles, queries and realms. `TITLE 0` clears the title. A bare `FEATURES` means no negotiated features.
2. On `FRAME`, `TEST` or a positive-length `TEXT`, save the header. The very next message must be binary with exactly the declared byte count. Check dimensions, lengths and local memory limits before allocating. Verify decoded dimensions against the header. A `TEST` image never replaces a page.
3. On `MAP`, collect exactly the indicated number of `AREA` lines for that page, then replace its previous map. Zero clears it immediately. Level 1 can discard those lines. Apply the same counting rule to `PAGES` and `PAGE`. A standalone `PAGE` adds a page.
4. Keep processing incoming messages while a command is pending. In particular, answer `DIALOG` and `AUTHREQ` before waiting for navigation to finish, and send `STOP` to end a load that is still running. Reply to a received PRP `PING` with `PONG` even if the client never initiates a ping.

If a binary payload is missing, unexpected or the wrong length, discard the pending data. For an invalid image, out-of-bounds patch or interrupted batch, a safe recovery is to close and reconnect, using resume if available. Discard stale asynchronous decode results from the old connection. A `REFRESH` without `full`, when `partial` is negotiated, can omit the image. `REFRESH page_id full` replaces the page picture with a full viewport frame.

#### 25.2. Rendering and input

- Track each page by id, including its URL, title, history, viewport, focus, scroll target and last complete picture. Decode and apply images in receive order per page. A late decode must not overwrite a newer image.
- A full frame replaces the picture. A patch at `(x, y)` replaces only that rectangle. Check that the entire rectangle fits before drawing. Continue updating background pages. Preserve the picture when a snapshot omits `FRAME`.
- The reference snapshot order is `TITLE`, `HISTORY`, optional `SIZE`, image messages if any, `MAP` and its areas, `FOCUS`, optional `SELECTION`, then `STATUS` with loading 0. Keep reading after `FRAME`. Several commands have no snapshot or acknowledgement.
- For a scaled display, subtract the displayed image's top-left position from the pointer position. Multiply each coordinate by the corresponding viewport dimension divided by the displayed image dimension and round down. Exclude letterboxing. Do not apply session zoom a second time.
- `SCROLL` takes absolute document offsets with `-1 -1` or relative wheel deltas with a viewport point. When `SIZE` includes `scroll_x` and `scroll_y`, those offsets are the position shown in that snapshot. Apply them locally and do not send them back as `SCROLL`. A `SIZE` line without offsets leaves the last local position in place, except when the new content size clamps it.
- Treat session ids and transfer URLs as secrets. Resolve relative transfers against the PRP HTTP(S) origin, independent of the page being viewed. Keep the socket open until the HTTP transfer finishes.

### 26. Complete Protocol Examples

`C` marks a client text message and `S` a server message. Remove the direction and following space and append one LF to each text line. Each `[binary N bytes]` represents one actual binary message. `H` marks a separate HTTP exchange. Never send these annotations as PRP text.

The examples use the reference server at `127.0.0.1:4173`. Session ids, grant ids, image lengths and dirty rectangles are illustrative. Use the values received on your connection. The test pages and their colors are reference fixtures, independent of the wire protocol.

#### 26.1. Level 1 from connection to keyboard input

Open `ws://127.0.0.1:4173/prp`. Wait for the initial snapshot, navigate to the fixture and click its text field. After `FOCUS 0 1`, typing `ab` turns the upper-right green square black.

```
C HELLO 1 320 240 1
C FEATURES scroll
C FORMATS png
C READY
S SESSION bf18cb5f9b747af3f1b604dbf5706673
S FEATURES scroll
S FORMATS png
S PAGE 0 about:blank
S TITLE 0
S HISTORY 0 0 0
S SIZE 0 320 240 0 0 0
S FRAME 0 png 320 240 2082
S [binary 2082 bytes]
S MAP 0 0
S FOCUS 0 none
S STATUS 0 0 about:blank
C NAV 0 /tests/fixture
S STATUS 0 1 http://127.0.0.1:4173/tests/fixture
S TITLE 0 PRP Fixture
S HISTORY 0 1 0
S SIZE 0 320 400 1 0 0
S FRAME 0 png 320 240 2947
S [binary 2947 bytes]
S MAP 0 2
S AREA 0 0 90 88 140 28 button
S AREA 0 1 90 120 140 24 text
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/fixture
C CLICK 0 160 132
S TITLE 0 PRP Fixture
S HISTORY 0 1 0
S SIZE 0 320 400 1 0 0
S FRAME 0 png 320 240 3099
S [binary 3099 bytes]
S MAP 0 2
S AREA 0 0 90 88 140 28 button
S AREA 0 1 90 120 140 24 text
S FOCUS 0 1
S STATUS 0 0 http://127.0.0.1:4173/tests/fixture
C TYPE 0 ab
S TITLE 0 PRP Fixture
S HISTORY 0 1 0
S SIZE 0 320 400 1 0 0
S FRAME 0 png 320 240 3473
S [binary 3473 bytes]
S MAP 0 2
S AREA 0 0 90 88 140 28 button
S AREA 0 1 90 120 140 24 text
S FOCUS 0 1
S STATUS 0 0 http://127.0.0.1:4173/tests/fixture
C QUIT
```

#### 26.2. Level 2 with a partial update

Open a fresh socket. The click presses Paint. Apply the 230 × 152 patch at (90, 88) over the existing picture. Pixel (280, 200) turns orange. For the next example, close this socket without sending `QUIT`.

```
C HELLO 1 320 240 1
C FEATURES scroll multipage partial auth upload resume
C FORMATS png
C READY
S SESSION a62090af6d8d666718f8a55684e2a1db
S FEATURES scroll multipage partial upload auth resume
S FORMATS png
S PAGE 0 about:blank
S TITLE 0
S HISTORY 0 0 0
S SIZE 0 320 240 0 0 0
S FRAME 0 png 320 240 2082
S [binary 2082 bytes]
S MAP 0 0
S FOCUS 0 none
S STATUS 0 0 about:blank
C NAV 0 /tests/fixture
S STATUS 0 1 http://127.0.0.1:4173/tests/fixture
S TITLE 0 PRP Fixture
S HISTORY 0 1 0
S SIZE 0 320 400 1 0 0
S FRAME 0 png 320 240 2947
S [binary 2947 bytes]
S MAP 0 2
S AREA 0 0 90 88 140 28 button
S AREA 0 1 90 120 140 24 text
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/fixture
C CLICK 0 160 102
S TITLE 0 PRP Fixture
S HISTORY 0 1 0
S SIZE 0 320 400 1 0 0
S FRAME 0 png 230 152 1218 90 88
S [binary 1218 bytes]
S MAP 0 2
S AREA 0 0 90 88 140 28 button
S AREA 0 1 90 120 140 24 text
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/fixture
```

#### 26.3. Resume and answer a Basic challenge

Reconnect within 60 seconds. Use the id from section 26.2. The page list precedes a full snapshot of the retained page. The credentials below belong only to the reference test page. To test cancellation instead, send `AUTH 0 basic` with no value.

```
C HELLO 1 320 240 1 a62090af6d8d666718f8a55684e2a1db
C FEATURES scroll multipage partial auth upload resume
C FORMATS png
C READY
S SESSION a62090af6d8d666718f8a55684e2a1db
S FEATURES scroll multipage partial upload auth resume
S FORMATS png
S PAGES 1
S PAGE 0 http://127.0.0.1:4173/tests/fixture
S TITLE 0 PRP Fixture
S HISTORY 0 1 0
S SIZE 0 320 400 1 0 0
S FRAME 0 png 320 240 2957
S [binary 2957 bytes]
S MAP 0 2
S AREA 0 0 90 88 140 28 button
S AREA 0 1 90 120 140 24 text
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/fixture
C NAV 0 /tests/auth
S STATUS 0 1 http://127.0.0.1:4173/tests/auth
S AUTHREQ 0 basic PRP Lab. User ada. Password secret prp
C AUTH 0 basic ada:secret prp
S TITLE 0 PRP Auth
S HISTORY 0 1 0
S SIZE 0 320 240 0 0 0
S FRAME 0 png 320 240 5825
S [binary 5825 bytes]
S MAP 0 0
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/auth
C QUIT
```

#### 26.4. Download and upload over HTTP

Start a fresh session with the offer from section 26.2 and wait for the blank page snapshot. Use each grant URL exactly once. The `GET` returns ten bytes, the ASCII text `hello prp` followed by LF. Send those same ten bytes as the raw `POST` body with `Content-Type: text/plain` and `Content-Disposition: attachment; filename="hello.txt"`. The upload response has no body on success. HTTP completion and WebSocket snapshots can arrive in either order.

```
C NAV 0 /tests/download
S STATUS 0 1 http://127.0.0.1:4173/tests/download
S TITLE 0 Downloads
S HISTORY 0 1 0
S SIZE 0 320 240 0 0 0
S FRAME 0 png 140 74 1080 10 10
S [binary 1080 bytes]
S MAP 0 2
S AREA 0 0 10 10 140 32 a http://127.0.0.1:4173/files/hello.txt
S AREA 0 1 10 52 140 32 a http://127.0.0.1:4173/files/slow/none
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/download
C CLICK 0 80 26
S DOWNLOAD 0 c0568a26afa92de3270e6bd43cdfad18 hello.txt 0 /transfers/download/c0568a26afa92de3270e6bd43cdfad18
H GET /transfers/download/c0568a26afa92de3270e6bd43cdfad18
H 200 "hello prp\n"
S TITLE 0 Downloads
S HISTORY 0 1 0
S SIZE 0 320 240 0 0 0
S MAP 0 2
S AREA 0 0 10 10 140 32 a http://127.0.0.1:4173/files/hello.txt
S AREA 0 1 10 52 140 32 a http://127.0.0.1:4173/files/slow/none
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/download
C NAV 0 /tests/upload
S STATUS 0 1 http://127.0.0.1:4173/tests/upload
S TITLE 0 PRP Upload
S HISTORY 0 1 0
S SIZE 0 320 240 0 0 0
S FRAME 0 png 275 84 2425 0 0
S [binary 2425 bytes]
S MAP 0 1
S AREA 0 0 100 20 180 32 file
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/upload
C CLICK 0 130 35
S UPLOAD 0 78531c6fdb0cb9f270663bee2107c569 /transfers/upload/78531c6fdb0cb9f270663bee2107c569
H POST /transfers/upload/78531c6fdb0cb9f270663bee2107c569
H 204 ""
S TITLE 0 PRP Upload
S HISTORY 0 1 0
S SIZE 0 320 240 0 0 0
S FRAME 0 png 275 80 1976 0 0
S [binary 1976 bytes]
S MAP 0 1
S AREA 0 0 100 20 180 32 file
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/upload
S TITLE 0 PRP Upload
S HISTORY 0 1 0
S SIZE 0 320 240 0 0 0
S MAP 0 1
S AREA 0 0 100 20 180 32 file
S FOCUS 0 none
S STATUS 0 0 http://127.0.0.1:4173/tests/upload
C QUIT
```

#### 26.5. Failed handshake

This client offers only a format the reference server does not implement. The server closes after the error. To try PNG, open a fresh socket and repeat section 26.1 if the client can decode PNG.

```
C HELLO 1 320 240 1
C FORMATS ab8
C READY
S ERROR no common image format
```

### 27. Client Conformance Checklist

Use this checklist for interoperability testing. Record the server version, offer and negotiated answer. Mark optional features that the client does not implement as out of scope. Run the pixel checks with a 320 × 240 viewport, zoom 1, PNG and no palette reduction.

#### 27.1. Level 1 and shared behavior

- [ ] Send one LF-terminated line per text message. Handle a title containing spaces, an empty title and an unknown command without losing the next message.
- [ ] Follow section 26.1 through navigation. Display the initial frame and then the fixture. Verify red at (40, 40), green at (280, 40), blue at (40, 200) and yellow at (280, 200) before typing.
- [ ] Click the field, wait for focus and type `ab`. Check that (280, 40) turns black. Send `KEY 0 backspace` while focused. With focus `none`, avoid sending text.
- [ ] With `scroll`, send `SCROLL 0 0 160 -1 -1` on the fixture. Check that (32, 112) is magenta and that the following `SIZE` reports `scroll_y` 160. Return to the top with `SCROLL 0 0 0 -1 -1`.
- [ ] At 1024×768 and scale 1, open `/tests/scroll`. Send `SCROLL 0 0 80 620 90` twice. The right pane advances two rows while the left pane and document stay in place. Send `SCROLL 0 0 -80 620 90` to move back one row.
- [ ] Open a document that scrolls itself, such as a fragment link. Show the position from `SIZE`. Do not send `SCROLL` until the user moves.
- [ ] Send `VIEW 0 640 480 1` and verify the full frame dimensions. Navigate to `/tests`, then exercise `BACK 0`, `FORWARD 0`, `RELOAD 0` and `REFRESH 0`. Check the URL and history flags.
- [ ] At both levels, exercise `/tests/dialogs`. Check alert acknowledgement, both confirmation answers and the difference between an empty prompt answer and cancellation.
- [ ] While a document is loading, send `STOP` with that page id. The server stops the load and answers with a snapshot whose `STATUS` has loading 0. It does not send `navigation failed`. `STOP` needs no feature flag.
- [ ] For each negotiated format, decode its `TEST` response without changing the displayed page. An omitted size is 640×480. Check download handling with the first transfer in section 26.4.
- [ ] Simulate a truncated image and an unexpected binary message. Verify safe recovery. Exercise section 26.5, answer an incoming `PING` and end a live session with `QUIT`.

#### 27.2. Level 2 additions

- [ ] **Pointer and map** — Replace maps on receipt, clear them on `MAP 0 0` and verify a drag sends `DOWN`, `MOUSE`, `UP` without an extra `CLICK`.
- [ ] **Multipage and popups** — With `multipage` and no `newpage`, open a page, list both ids, close one and verify the replacement list. Check the applicable popup rows in section 7 using `/tests/popup`.
- [ ] **Partial images** — Run section 26.2. Verify unchanged pixels survive the patch. On an unchanged `REFRESH`, preserve the picture even without a frame. `REFRESH page_id full` replaces that picture with one full viewport frame and does not send `CHANGED`.
- [ ] **Selection** — On `/tests/search`, double-click alpha, expect `SELECTION 0 5`, then request `GETSELECTION 0`. Expect `TEXT 0 5` and the five bytes of `alpha`. After `CLEARSELECTION 0`, expect `SELECTION 0 0` and verify a read sends no binary message. Try `SELECTALL 0 document` to include off-screen text.
- [ ] **Search** — On `/tests/search`, send `SEARCH 0 alpha` and expect `MATCH 0 1 3`. Verify wraparound with `PREV 0`, then clear with `CLEAR 0`.
- [ ] **Updates** — With `PREFER updates on`, activate the button on `/tests/updates`. Verify `CHANGED 0` precedes the spontaneous snapshot.
- [ ] **Authentication** — Test success, wrong password and cancellation on `/tests/auth`. Check that the resulting page appears even with updates off.
- [ ] **Transfers** — Verify section 26.4, cancellation by `DELETE` on a fresh upload grant and rejection of a reused grant.
- [ ] **Resume** — Run section 26.3. Verify that retained pages keep their viewports and that an expired id produces `ERROR resume failed` followed by closure.

---

This document specifies the Page Render Protocol (PRP) version 1.
