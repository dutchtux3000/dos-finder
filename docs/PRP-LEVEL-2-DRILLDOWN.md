# Kyushiki and Page Render Protocol Level 2

**Phase 7 enables Level 2 in Kyushiki Settings.** Level 1 remains the
default PRP profile. The implementation covers the Level 2 features in
[PRP v1 §6.6](references/prp/PROTOCOL.md#66-client-levels) and the
[§27.2 checklist](references/prp/PROTOCOL.md#272-level-2-additions).
The server negotiates the available subset on each connection.

WRP and [Level 1](PRP-DRILLDOWN.md) remain available. Level 2 keeps
up to eight pages and requests four updates per second by default.

## 1. Selecting the profile

Expand the [Level 1 dialog](ui/kyushiki.md#settings-and-protocol-selection).
Only the selected protocol's group appears. Level 2 adds four rows in
the PRP group and increases the height from 296 to 408 pixels.
Both levels share the local Typing delay setting. Open the existing Level popup
with the same selection, press-drag-release, keyboard, focus and dismissal
rules as the Protocol popup. These sketches show the closed and open states.

```text
+------------------- Settings -------------------+
| General                                        |
|   Protocol to use   [ PRP                 v ]  |
|   Download location [ C:/FILES          ] [...]|
|                                                |
| Page Render Protocol (PRP)                     |
|   Server            [ 127.0.0.1:4173        ]  |
|   Level             [ Level 2  v ]             |
|                     [ ] Use TLS (WSS)          |
|   Popup policy      [ Allow         v ]        |
|   Page updates      [ 4 (default)   v ] / sec  |
|   Mouse updates     [ 20 (default)  v ] / sec  |
|   Typing delay      [ 500 ms (default) v ]     |
|   Inactive tabs in memory [ All (default) v ]  |
|                              Cancel      OK    |
+------------------------------------------------+

                      +------------+
                      |   Level 1  |
                      | * Level 2  |
                      +------------+
```

- [PrpSettings](../src/apps/kyushiki/kyu_profiles.h) stores the selected
  level. [kyu_profiles.c](../src/apps/kyushiki/kyu_profiles.c) reads and
  writes `prp_level=1` or `2` through AppStorage in
  `APPDATA/KYUSHIKI.APP/SETTINGS.INI`. Missing, malformed or unsupported
  values select Level 1. Both profiles use the same download location.
- [Settings](../src/apps/kyushiki/kyushiki.c) lists both levels. Keep edits
  across WRP/PRP toggles. Cancel discards them. Failed validation or save
  leaves the current connection and settings intact. Saving an inactive
  PRP profile leaves WRP alone.
- Level, endpoint or TLS changes require a new offer. If connected, explain
  that the session and its pages will close before committing the change.
  On acceptance save, end the old session with `QUIT`, clear its state and
  open a fresh session using the selected profile. Never forward a token or
  automatically repeat a form submission. No connection just to save settings.
- The Level 2 PRP group includes **Popup policy** (Allow, Block, Same page).
  Store the choice in `prp_newpage`, defaulting to `allow`.
- **Page updates** lists **Off** followed by each whole number from 1 to 30
  updates per second per page. Label the fourth rate **4 (default)**.
  There are no On or Custom entries. Store `off` or the selected number in
  `prp_updates`. Missing or invalid values select `4`. Preserve explicit Off.
- **Mouse updates** lists **Off** and rates from 1 to 30 per second.
  Store the local preference in `prp_mouse`. Label 20 as the default.
- Keep all three choices across profile changes. Disable unsupported actions
  once negotiated. A limited server never changes the saved level.
  Save these preferences only on OK. Apply negotiated policy and update
  changes through PREFER and the mouse rate locally without reconnecting.
- Keep the existing WS/WSS choice. Verify certificates on WSS and HTTPS.
  No silent fallback to plaintext. Keep transfer origins tied to the endpoint.

## 2. Connection and negotiation (§§3–6, 16–17, 20, 22–25)

Both profiles send **HELLO 1**. There is no level argument or Level 2 token.
One WebSocket owns every page. For example, with all three decoders available,
send each line below as its own LF-terminated UTF-8 message.

```text
HELLO 1 320 240 1
FEATURES scroll multipage partial resume search updates newpage auth upload selection
FORMATS png jpeg gif
PREFER format png
PREFER updates 4
PREFER newpage allow
READY
```

Use the actual body size, zoom, available formats and saved preferences.
Finish the offer without waiting for the server. Parse `SESSION`, `FEATURES`
and `FORMATS` before the page announcements. Store offered and accepted sets
separately. A bare FEATURES accepts nothing. Ignore extensions and use only
the intersection. No common image format or rejected handshake ends this
attempt. Show the selected level and actual negotiated capabilities in
Statistics, without printing the bearer token.

| Accepted feature | Enabled behavior | If absent |
| --- | --- | --- |
| scroll | SIZE offsets, absolute and wheel SCROLL | Inactive vertical bar, no horizontal bar or SCROLL |
| multipage | NEWPAGE and CLOSE | Keep LIST, disable explicit creation and closing a page |
| newpage | PREFER newpage | Browser popups blocked, explicit creation follows multipage |
| partial | Composite patches and snapshots without pixels | Require full viewport images |
| search | SEARCH, NEXT, PREV, CLEAR | Disable Find controls |
| updates | PREFER updates and CHANGED | Manual REFRESH still works |
| auth | AUTHREQ and AUTH | Display the server's 401 page |
| upload | UPLOAD and HTTP submission | No local chooser, downloads still work |
| selection | Per-page counts, GETSELECTION, CLEARSELECTION and SELECTALL | Omit selection commands |
| resume | Retain token on eligible loss | Offer a fresh connection |

Extended input and maps have **no feature tokens**. Keep history, reload,
refresh, TYPE, TEST, downloads, PING/PONG and shutdown behavior. Level 1
retains its own offer, single-page behavior, click handling and cursor hints.
Do not send FEATURES or FORMATS after READY. A changed capability offer
requires another handshake, using resume when appropriate for the same profile.

### Live preferences

Send just the changed valid `PREFER` lines in order. Never wait for an ACK.
Preserve negotiated PNG, JPEG and still GIF, colors full/2/16/216/256,
JPEG quality 1–100 and dither n/d/p. A picture change requires a full
image on **each** page's next snapshot. Refresh the visible page immediately
and track that obligation independently for background pages. Preserve the
selected dither when colors are full. Invalid or unnegotiated settings have
no effect on the server.

Resize with `VIEW id width height` for one page. Change session zoom once
with `PREFER scale value` to preserve all viewport dimensions and receive
full snapshots for every page. A scale on VIEW also changes session zoom.
Avoid sending both commands for one zoom action. Popup and update changes
affect future events only and produce no snapshot.

## 3. Replace single-page assumptions before adding commands

| Current boundary | Planned change |
| --- | --- |
| [prp_proto.c](../src/apps/kyushiki/prp_proto.c) and header | Extend typed messages, requests, capabilities, optional coordinates and argument validation. Keep parsing independent of curl and UI. |
| [prp_session.c](../src/apps/kyushiki/prp_session.c) and header | Replace the sole page, waiting flag and mandatory frame completion rule with a session and keyed page records. Separate handshake, batches, command progress and snapshot completion. |
| [prp_transport.c](../src/apps/kyushiki/prp_transport.c) | Keep one ordered receiver and bounded send queue. Tag callbacks by connection generation. Handle loss, reconnect deadlines and cancellation without nested curl dispatch. |
| [kyushiki.c](../src/apps/kyushiki/kyushiki.c) | Move snapshot, staging, mapped pixels, cursors, pending input, geometry and statistics from the singleton browser model to their owning pages. Bind browser chrome to the selected page. |
| [menu.c](../src/apps/kyushiki/menu.c) and internal commands | Gate page, find, input and preference actions by profile, negotiated support and current state. Preserve the existing browser, Debug and Statistics ownership. |
| [prp_download.c](../src/apps/kyushiki/prp_download.c) | Share origin validation, progress and HTTP lifecycle with a separate PRP upload path. Keep file sources and download sinks distinct. |
| [kyu_debug.c](../src/apps/kyushiki/kyu_debug.c) | Identify page and direction, report frame size and offsets, and handle sensitive fields before storing log rows. |

Use `prp_` for new protocol-specific units. Preserve the hosted app boundary
and Linux/DJGPP build parity. Follow [APPS](APPS.md) and the
[UI contract](UI-AGENT-CONTRACT.md) for all new commands and dialogs.

### Ownership and ordering

- **Connection** owns generation, endpoint, token, negotiated sets, zoom,
  timers, outbound messages, pending binary header, batch counters, pages
  and selected id. The page table is keyed by id, never indexed by id.
- **Page** owns URL, title, history, loading, viewport, document bounds,
  requested and committed scroll offsets, focus, map, find state, pending
  challenge/chooser, snapshot generation and image storage. Distinguish
  the displayed snapshot from the one under construction.
- **Window** owns toolbar focus, screen geometry and pointer capture. Save
  per-page drafts. A background change cannot steal focus, rewrite the front
  address or apply a queued keystroke to another page.
- Parse complete messages in order. Preserve existing line ending tolerance,
  reject embedded newlines, split fixed fields only and preserve remainder
  spaces. Ignore unknown extensions outside mandatory sequences. A FRAME,
  TEST or positive-length TEXT header owns the next complete binary message. A MAP or
  PAGES batch owns its exact count and expected line type. Reject interrupted
  batches and mismatched page ids. No dispatch from a partially received line.
- Keep receiving while commands are pending. Serialize actions with ambiguous
  outcomes per page. Never treat another page's STATUS or an unsolicited
  update as a generic acknowledgement. Keep PONG, AUTH and pointer release
  sendable while navigation is pending. Service transfers and socket work
  during modal UI through existing idle hooks. Queue UI work for the owner
  after callbacks return.
- Handle `ERROR [page_id] text` at the indicated scope. Keep reading after
  ordinary errors. A failed reload may end with STATUS 0 and no snapshot.
  Preserve the last good picture, clear failed work and allow retry. Time
  out genuine stalls separately from commands that have no response.

## 4. Pages and popups (§§7–9)

Level 2 adds File > New Page (Ctrl+N) and File > Close Page.
File > Close ends the session. Navigate > Pages follows Address and
a separator. It contains Refresh Page List and a checked list of page
titles (URL or id when empty). Use shared tabs under the address bar,
capped at 128 pixels each. The + creates a page. A close button targets
its own page without selecting it. Ctrl+1 through Ctrl+8 select tabs in
display order. Ctrl+0 selects the last tab.

Follow the [Level 1 window title rule](PRP-DRILLDOWN.md#approved-prp-browser-layout).
Show `<title> - Kyushiki` for the selected page, for example
**The DOS Archive - Kyushiki**. Use **Kyushiki** alone when the selected
page has no title. On page switch or close, immediately use the newly
selected page's stored title. Update the caption when its snapshot
commits, even without a FRAME. Background TITLE messages update only
their own page records, tabs and menu entries.

1. Initial PAGE creates the first record. A standalone `PAGE id url` adds
   a page. Both explicit New Page and popups under Allow select the new
   page once its first snapshot commits. A list or a background update
   alone does not change the selection. The wire has no
   opener or request id. Serialize explicit creates and reconcile ambiguous
   arrivals via LIST. If the browser replaces its final page with a standalone
   blank page, use LIST to remove stale ids.
2. `LIST` works even without multipage. Stage `PAGES n` followed by exactly
   n PAGE entries in ascending unique id order. Atomically replace membership,
   preserving surviving records and pictures. Never expect fresh snapshots
   for an ordinary list. A newly discovered page without a preview requests
   a full frame on selection. On resume wait for each rebuilt page's snapshot.
3. `NEWPAGE` opens about:blank with page 0's viewport and scale, or those
   of the lowest remaining id. A popup inherits its opener's viewport with
   the same lowest-id fallback. PAGE does not encode geometry. Establish
   actual dimensions from the first full image and reconcile with VIEW
   after selection. Do not resize every background page on a switch.
4. Send `CLOSE id` only with multipage and more than one page. Wait for
   replacement membership before freeing records. Cancel removed pages'
   queued work, captures and transfers. Select a surviving neighbor when
   necessary. Handle unknown id, last-page refusal and too many pages
   without losing existing pages.

### Eight-page limit

Kyushiki allows **at most eight open pages per session**, including the initial
page, background pages and popups. Count live pages by membership. Page ids
are never reused and may exceed seven. The limit matches the reference
server (§23).

- Reserve a slot for a pending NEWPAGE. At capacity disable New Page and
  reject the command from every input path. Release the reservation on
  announcement or refusal. A pending CLOSE still counts until the server
  confirms removal. Re-enable creation only when capacity and policy allow.
- At eight pages with negotiated newpage and policy Allow, temporarily send
  `PREFER newpage block`. Restore Allow when a slot opens. Preserve the
  saved choice and leave Block or Same page in effect when selected.
- A popup may already be in flight. If a standalone PAGE would exceed
  eight, keep the current eight, consume the extra page's messages without
  allocating a composite, and request CLOSE for that extra id when supported.
  Reconcile membership with LIST if the last page may have been replaced.
- For LIST and resume, validate the entire PAGES batch before applying
  membership. If more than eight survive, keep existing ids first, then
  fill free slots in ascending id order. Consume excess snapshots safely
  and reconcile excess ids as above. If the server cannot close them,
  report the limit and stop recovery rather than silently opening a ninth page.

### Popup behavior below capacity

| multipage | newpage | Policy | Browser popup | Explicit NEWPAGE |
| --- | --- | --- | --- | --- |
| No | No | — | Block | Error |
| Yes | No | — | Block | Create |
| No | Yes | allow | Block | Error |
| No | Yes | block | Block | Error |
| No | Yes | samepage | Navigate opener | Error |
| Yes | Yes | allow | Create and select | Create and select |
| Yes | Yes | block | Block | Ignore |
| Yes | Yes | samepage | Navigate opener | Ignore |

Disable New Page in error and ignore rows. Ignored commands receive no
reply. Same page applies NAV rules to the opener. The server owns popup
policy and its own creation limits. Never navigate locally from an AREA href.

## 5. Snapshots, live scrolling and updates (§§9, 11, 13, 25)

Process TITLE, HISTORY, optional SIZE, zero or more image pairs, MAP and
its areas, FOCUS, negotiated SELECTION and terminal STATUS with loading 0.
Commit a coherent snapshot per page. Loading 1, a standalone error
completion and a complete metadata-only snapshot are distinct. A title can
be empty. Continue parsing after each image. TEST images remain separate
from page pictures.

| Incoming image state | Required behavior |
| --- | --- |
| First snapshot of a page, resume, VIEW or required preference reset | Require a full baseline. A resumed viewport can differ from HELLO. |
| Full FRAME without coordinates | Replace the entire composite. Check negotiated format, length and decoded dimensions. |
| FRAME with both x and y under partial | Copy only the rectangle onto that page's previous composite, in wire order. Zero coordinates are valid. |
| No FRAME with partial and a valid baseline | Retain all pixels and still publish map, focus, history, scroll and status changes. |
| Intentionally skipped baseline | Request a full refresh on selection. Keep the saved preview until the full snapshot commits. |
| Lone coordinate, out-of-bounds patch, malformed binary or failed decode | Discard staging, disable stale input and recover the connection. |

Validate positive dimensions and bounds before allocation. Check width
against viewport width minus x, and similarly for height, after validating
origins. Use checked sizes and row strides. Keep patch pixels aligned to
viewport coordinates including ordered dithering and non-byte-aligned
monochrome edges. Follow the [page swap plan](PRP-PAGE-SWAP-DRILLDOWN.md)
for inactive pages. Validate their frame data and defer decoding until a
fresh full picture arrives after selection. Commit active rectangles
together, invalidate only visible damage where possible, and discard stale
results after page removal or reconnection.

Keep one retained composite per page plus bounded staging. Store mapped
display indices in both buffers using 4 bits per pixel at 16 colors and
8 bits at 256 colors. Pack consecutive pixels across row boundaries.
Keep monochrome at one bit until a color patch requires promotion.
Expand only the visible span into the shared drawing row. Eight 640 × 480
color pictures use 1.17 MiB at 16 colors or 2.34 MiB at 256 colors, before
allocator overhead and temporary decode buffers. Use tracked releasable
allocations.
Never evict a live baseline and accept another patch against blank pixels.
On allocation failure release incomplete work, report the limit and offer
a fresh lower-memory session. Test cleanup on close and display mode change.

Preserve Level 1 live scrolling on both axes. Shift the displayed composite
only at paint time, leaving exposed pixels white. Keep the patch baseline
unchanged. Send one absolute SCROLL after either scrollbar has been
still for one second, including pauses during live drags. Block clicks
on a displaced frame. Forward each wheel notch at its viewport point
as in Level 1, including on pages with no document overflow. A partial
snapshot can update an inner pane without moving the document.
Apply SIZE's paired CSS offsets without echo, ignore a lone extra field,
clamp absent offsets to bounds and reject invalid pairs. Keep an active drag
target separate from arriving updates. Keep the vertical scrollbar visible across
page changes so overflow alone never triggers VIEW.

Send `PREFER updates 4` by default because the server defaults to Off when
the preference is omitted. Send the selected numeric rate directly for
1–30 or `PREFER updates off` to disable spontaneous updates. Apply changes
live without reconnecting. `CHANGED id` announces an incoming
snapshot. Do not send REFRESH in response. Changes during commands arrive
in their snapshots without CHANGED. Consume every patch message. Apply
patches only to the synchronized active picture. Continue processing
background pages while menus, prompts and transfers are active.

## 6. Maps, pointer and keyboard (§§10–11)

Replace each page's map after exactly the announced AREA count. Clear
immediately on MAP count zero. Keep id, viewport rectangle, type and
optional space-free href. Clip hit targets to the viewport. Use the hand
for links, I-beam for text fields and arrow otherwise. AREA supplies hit
hints only. Always let the server handle the action, even outside a map.
An area id of zero is valid. Only FOCUS determines keyboard eligibility.

Translate screen positions relative to the displayed image, excluding
letterboxing. Multiply by viewport extent, divide by displayed extent
and round down per axis. Never add scroll offsets or apply zoom twice.
Capture the page id, button and geometry at press. Exclude toolbar,
scrollbars and Finder chrome. Do not start input until a valid snapshot.

| Gesture | Wire behavior |
| --- | --- |
| Hover | Add **Mouse updates** to the Level 2 PRP group in Settings (Off or 1–30 per second, default 20). Coalesce MOUSE to the selected rate and skip duplicates and outside points. When Off, send no hover MOUSE messages. |
| Physical press, movement and release | DOWN, throttled MOUSE, then matching UP. Flush the last movement before UP. No extra CLICK. |
| Complete click without a press stream | CLICK with optional button and count. A count of 2 or 3 includes the earlier presses. Never replay those presses separately. |
| Double or triple press stream | Increment counts 1, 2, 3 for successive presses of that button using Finder timing and distance. Each UP repeats its own DOWN count. |

Support left 1, middle 2 and right 3. DOWN and UP require a button.
CLICK defaults to left, count 1. Always include a button before an explicit
count. Repeat applicable modifiers in unique `shift ctrl alt meta` order
on each gesture line. Reject outside starts. On pointer exit, focus change
or capture loss finish a held button with UP at the nearest valid point
when the page is still live. Clear local capture on disconnect. MOUSE and
DOWN do not promise frames. UP and CLICK produce snapshots.

Use TYPE for literal text including spaces, without modifiers. Batch direct
typing until the selected pause (default 500 ms) or 255 characters.
Send pending TYPE before KEY in wire order without waiting for an optional snapshot. Use KEY for
`enter backspace tab escape up down left right pageup pagedown home end
delete space shift ctrl alt meta`, letters a–z and digits 0–9. Apply
modifiers in the same order and never repeat the named modifier itself.
For example, send `KEY 0 a ctrl` for remote Select All. Keep Finder modal,
menu, address and local field shortcuts local. When the page has remote
focus, route eligible editing keys there. Without focus keep local scrolling
and never queue remote typing. Drop stale input on focus or page change.
Ignored keys need no snapshot. Reuse normal visible KB input for page
typing. Basic authentication uses the shared dialog in §8.

Audit Linux and DOS event delivery for middle/right presses, modifiers
and reserved keys. Where the hardware cannot express a gesture, provide a
Level 2 **Send input** dialog with button, count, key and modifier choices.
Open it from Debug using the button to the left of Clear.
For pointer emulation arm the next page gesture and visibly indicate
capture. Esc cancels an unstarted gesture. Exercise Meta and triple-click
through this path as well as native events where available.

## 7. Find in page (§12)

### Approved Find bar

![Kyushiki with the Find bar below the address bar and the second of two matches for utilities highlighted](references/prp/kyushiki-find.png)

Use the [text editor's Find bar](../src/apps/editor/find.c) as the layout
reference. Store visibility, query and match state per page. Place Find
above a separator and Keyboard in Edit. Show one row below the tabs, above the
page and its vertical scrollbar. Use the editor's row height and PC6x8
font for the **Search** label, query field, **Previous**, **Next**, match
counter (for example **2 of 2**) and **Clear**, in that order. Let the
field absorb width changes. Omit Match case and Whole word because §12
does not offer those options.

Opening the bar reduces the page viewport by one row. Hiding it restores
that space. Keep the outer window and footer fixed. Recalculate the page
origin, scrollbar geometry and pointer coordinates, then use the existing
VIEW settling rules for the changed viewport.

| Action | Behavior |
| --- | --- |
| Edit > Find or Ctrl+F | Show the bar and focus the query field. Require negotiated `search`. No remote input focus is needed. |
| Enter in the field | Send SEARCH for a new or edited query. For an unchanged query with an active match, advance with NEXT. |
| Previous or Next | Send PREV or NEXT for the selected page and wrap at either end. |
| Clear | Send CLEAR, empty the field and reset the counter. Keep the bar open. The server removes the highlight. |
| Esc in the bar | Hide the bar and return focus to the page. Preserve that page's query and result without sending CLEAR. |

Keep editing keys local while the field has focus. Restore the selected
page's own query and counter when switching pages. The mockup illustrates
a highlight supplied by the server in the page image.

### Search messages and results

- `SEARCH id query` preserves spaces. Empty matches nothing. The server
  searches rendered text case-insensitively in document order without
  overlap, including text inputs and textareas, excluding hidden text,
  script, style, noscript and template. Do not search the map or image.
- `MATCH id index total` is one-based, starts at 1 and precedes a snapshot.
  Validate the range. NEXT and PREV wrap. Accept the server's minimal scroll
  or top/left alignment for oversized matches via SIZE.
- `NOMATCH id` clears the selection and ends the wait, including NEXT or
  PREV with no active query. CLEAR has no match reply and produces a
  snapshot only for an active query. Reset stale search state on document
  replacement and reload. REFRESH alone does not reload the document.

### Text selection (§12.1)

Negotiate `selection` independently of Find. Commit the UTF-8 byte count
from `SELECTION` between FOCUS and STATUS on every snapshot, including
updates without pixels. An empty or password selection reports zero.

`GETSELECTION` waits for TEXT on the requested page. Its length can differ
from the snapshot count. Zero completes immediately. Otherwise deliver
the complete validated UTF-8 body once, preserving tabs and line breaks.
Keep selected text out of logs. Drain replies over the client's 1 MiB
limit and report an error without delivering a prefix.

`SELECTALL` targets the focused editor or the document. Use
`SELECTALL id document` to include off-screen document text even with
an editor focused. Both forms and `CLEARSELECTION` wait for a snapshot.
Clearing a selection preserves the active Find query.

## 8. Basic authentication (§§15, 19, 23)

### Approved shared dialog — `ui_authenticate()`

![Authentication required dialog with a yellow key, realm, visible username and password, Cancel and Login](references/prp/ui-authenticate.png)

The mockup illustrates the original layout. The password now uses stars.
Use Finder's
actual fonts, spacing, fields and button rings at native resolution.

- Add `ui_authenticate()` to the shared toolkit in `src/ui/` alongside
  `ui_confirm()` and `ui_prompt()`. The caller supplies `title`,
  `description`, optional `initial_user` and bounded username and password
  output buffers. Focus Password for a prefilled username. Kyushiki passes `NULL`
  for a blank username. Password always starts empty. Return
  the dialog result and supply credentials only on Login. The caller owns
  validation and authentication. Keep the toolkit independent of PRP.
- Always show the same **32 × 32 yellow key** in the upper left. Use the
  existing EGA icon style with a black outline and pixel highlights.
  Callers cannot override the icon. Place the title beside the key and
  the read-only description below it. Wrap long descriptions without
  covering the input fields or buttons.
- Show **Username** and **Password** together in aligned, single-line
  fields. Show the username as typed and one star per password character.
  Block copying from Password. Do not retain field contents after dismissal.
- Center the modal using Confirm's double frame and shadow. Omit the
  title bar, close box and resize handle. Block menu and window interaction
  behind it. Outside clicks beep and leave the dialog open.
- Start focus in Username when it is empty. Tab and Shift+Tab cycle through Username,
  Password, Cancel and Login. Place Cancel on the left and Login on the
  right with the default ring. Return in either field activates Login.
  Return on a focused button activates it. Esc cancels. Restore the
  caller's focus on dismissal.

Showcase the dialog and key in the UI gallery when implemented. Test
caller-supplied text, long descriptions, password masking, keyboard
and pointer focus, blocked background dragging, cancellation and clean
reopening at 640 × 480 on Linux and DOS. Use dummy credentials only.

### Kyushiki's Basic challenge

An `AUTHREQ id basic realm` can interrupt navigation. Preserve the realm
including spaces. Queue one owned dialog for the requesting page. Keep
the socket active and suspend that page's navigation deadline while it
waits. Never wait for the final STATUS before presenting the prompt.

Kyushiki supplies **Authentication required** as the title and formats
the description as **Realm: Restricted access**, replacing the example
with the actual realm. Treat the realm as untrusted display text. Identify
the requesting page and PRP endpoint in Kyushiki's browser chrome. The
challenge does not include a verified target origin. Redirects can change
it. Warn in Help that the PRP server receives credentials and that WSS
cannot secure the server's next HTTP hop.

- Accept a username without a colon and a password that may contain
  spaces and colons. Reject line breaks. Send `AUTH id basic user:password`
  once, without client-side Base64 encoding. Cancel sends `AUTH id basic`
  with no value. Do not substitute empty credentials for cancellation.
- The server handles challenge deduplication, exact scheme/host/port reuse
  on document navigation and each redirect, never subresources or APIs.
  A non-Basic challenge or failed password displays the resulting 401.
  Never automatically resend. Test wrong scheme, unknown page, missing
  negotiation and no pending request. Never answer an unrelated challenge.
- Cancel stale prompts on page loss, context replacement or disconnect.
  Clear credential buffers after use. Never persist credentials, realms,
  session tokens or grants in settings, diagnostic files or test reports.

**Debug for sensitive fields.** Preserve ordinary full messages
and image notifications. Mask AUTH values and AUTHREQ realms by default
as in §15. Allow explicit temporary reveal in Debug, reset on close and
erase retained sensitive data on row eviction, Clear or disconnect.
Protect SESSION, resumed HELLO and grant secrets per §25.2. Keep page,
direction, command, filename, byte count and status useful. **Show auth**
only reveals retained authentication fields. It never reveals session
or file grant tokens.

## 9. Transfers (§§14, 19, 26.4)

Keep the existing confirmed GET downloads, filename display, shared folder,
temporary file cleanup, unknown-size animation, 60-second first-byte wait
and 30-second stall timeout. Both transfer directions block ordinary Finder
input like Copy/Move, including title dragging, while keeping Cancel, Esc,
redraw, WebSocket traffic and cleanup responsive.

1. Accept `UPLOAD page_id id url` only with upload negotiated and a live
   page. Bind the single-use grant to connection generation and page.
   Resolve against the PRP HTTP(S) origin, never the displayed site.
   Enforce same scheme, host and effective port for all transfers. Reject
   credentials, fragments and off-origin redirects before sending any bytes.
2. A new chooser on that page supersedes its earlier grant. Abort obsolete
   work and ignore late completions. Serialize modal interaction across
   pages, rechecking ownership after each dialog. Show who requested the
   file. Require an explicit single-file choice with Finder's Open picker.
3. On dismissal before submission send DELETE to the grant URL and expect
   204. Reject unreadable files and files over 32 MiB before POST, cancel
   the unused grant and explain why. Support empty files and exactly 32 MiB.
4. Stream raw bytes from the selected file using POST, never multipart or
   a WebSocket image. Send a valid Content-Type or application/octet-stream
   and Content-Disposition with a quoted basename. Keep letters, digits,
   dot, underscore and hyphen, fallback to `upload`. Never send a local path.
5. A 204 assigns the file. A 404 means spent or cancelled, 405 leaves a
   grant unused, and 413 cancels an oversized upload. Report HTTP failures
   without replay. On cancellation during POST abort the stream. Closing
   the socket invalidates all grants even on resume. Close every local file
   and HTTP handle. A snapshot can arrive before or after HTTP completion.

## 10. Disconnect, resume and shutdown (§§6.5, 16–17, 22–25)

| Event | Decision |
| --- | --- |
| Unexpected loss after negotiating resume | Invalidate outstanding work and grants. Retain the bearer token in memory for the same endpoint only. Try once immediately within the reference 60-second retention window. Show Resuming and let Stop cancel. |
| Resume attempt | Send `HELLO 1 width height scale session_id` with explicit scale to avoid numeric id ambiguity. Reoffer resume, all supported features, formats and preferences, then READY. |
| Same SESSION id returned | Rebuild negotiated sets, consume PAGES and PAGE batch, then initialize each page from a new full snapshot. Preserve selected id when present. Retained viewports and zoom override HELLO geometry. Never issue an automatic NAV. |
| ERROR resume failed or failed handshake | Forget the id. Await closure and offer a fresh connection without it. Do not loop with a stale token. |
| SHUTDOWN reason | Stop sending, cancel pending work and forget the token. On resumed, another socket owns the session. Never reconnect automatically. |
| User ends session, changes server/profile or explicitly abandons it | Send QUIT when possible, forget the token and complete bounded teardown. Do not resume intentional closure. |

A successful resume is eligible for another retention period only when
resume was negotiated again. Keep protocol resume separate from Finder's
startup window restore. Never replay uncertain clicks, typing, AUTH,
navigation or uploads. Maintain PING/PONG during idle, decoding and modal
work. The reference handshake deadline is 10 seconds, idle timeout 120
seconds and suggested ping interval 60 seconds. Navigation allows 15
seconds plus settling time and any pending Basic challenge. Treat §23
values as reference behavior. There is no limits query.

## 11. Implementation sequence and acceptance gates

Phase 1 stores the level, popup policy and page update rate.
Phase 2 adds the Navigate > Pages submenu and popup policy.
Phase 3 adds partial frames, live zoom and page update rates.
Phase 4 adds pointer capture, extended keyboard input, Send input and
per-page Find. Mouse updates uses the local `prp_mouse` key, with `off`
or 1 through 30 and a default of 20.
Phase 5 adds Basic authentication and raw HTTP uploads.
Phase 6 adds automatic session recovery.
Phase 7 enables both profiles in the installed application. Level 2 offers
`FEATURES scroll multipage partial resume search updates newpage auth upload selection` and sends
`PREFER updates 4` by default. Level 1 offers only scroll.
Both PRP levels use the selected page title in the window caption.
The page table keeps eight picture slots. It stages up to 32 LIST entries
before changing membership and rejects larger batches to bound DOS memory.

Run `make test-kyushiki-dos` to test the installed
`bin/APPS/KYUSHIKI.APP/MAIN.APP` bundle in DOSBox. The fixture selects
Level 2 through Settings, cancels and then confirms a live switch,
checks QUIT and the new offer, verifies the Statistics text at both
levels and reopens the application to check persistence and cleanup.

The live Linux suite repeats the shared navigation, pixel, keyboard,
scroll, history, TEST and download checks with both profiles. At
320 × 240 and 100% zoom the reference server accepts the complete
feature sets above and PNG, JPEG and GIF. PNG is preferred with full
colors. Level 2 permits unchanged frames and multiple patches. For TYPE
the test waits for the fixture's visible change. The server may finish
processing input after the send queue empties.

Run `make test-prp` for ordered messages, negotiation, sparse ids, list
validation and capacity races. With the reference server on localhost:4173,
`make test-kyushiki PRP_REFERENCE=1` also exercises all eight popup rows,
LIST, NEWPAGE and CLOSE. With Allow selected it fills the reference server’s eight slots,
verifies that further popups are blocked automatically, closes a
page and verifies that the next page has a higher id. The live Linux
suite also verifies takeover and rejection after 62 seconds with
`PRP_TEST_EXPIRY=1`. Native DOS uses the installed bundle with a scripted
transport and real image decoder in a 640 × 480 DOSBox guest.

For the Phase 3 fixture run, the Linux client
offers and negotiates `scroll partial updates` with PNG, 320 × 240, zoom
1 and full colors at `ws://127.0.0.1:4173/prp`. The server revision is
not reported by PRP. The test verifies the 230 × 152 patch at (90, 88),
the unchanged REFRESH, full frames after color and scale changes, and
the delayed swatch change on `/tests/updates`.

The input test negotiates `scroll partial search selection` at the same
endpoint and viewport. It checks DOWN, MOUSE and UP against the color
change on `/tests/fixture`. On `/tests/search`, double-clicking `alpha`
selects five bytes. GETSELECTION returns those bytes, then returns zero
after CLEARSELECTION. Select All reads the focused field. Clearing it
keeps focus, and Select Document includes the off-screen paragraph.

Find starts at match 1 of 3. PREV wraps to the off-screen third match.
Read and clear that selection without losing the scroll position or
query. NEXT returns to match 1. An absent phrase gives NOMATCH and
zero selected bytes.

The DOS bundle tests cover pointer coordinates, hover suppression, a Meta
triple-click, remote focus, keyboard shortcuts and Find bar geometry.
The 640 × 480 case in `make test-kyushiki-swap-dos` also exercises Copy,
Clear and both selection commands. Check the actual TEXT length against
the 32,000-byte clipboard limit. Empty, oversized and delayed replies
must leave a newer local copy intact.

The DOS client consumes every AREA line and keeps up to 4,096 visible
cursor hints per map. Type and href strings share a 64 KiB budget per map.
If storage runs out, clicks still go to the server by viewport position.

The Phase 5 reference test negotiates scroll, auth and upload at
320 × 240 with PNG. On `/tests/auth` it compares cancellation and a wrong
password with a successful sign-in using dummy credentials. It then
sends the ten bytes from the download fixture to `/tests/upload`,
dismisses a second chooser and checks that both spent grants return 404.
The local HTTP fixture checks raw binary bytes, filenames, empty files,
the 32 MiB selection boundary, oversize and missing files, 405 and 413.
The DOS fixture checks the shared modal, Login, Esc, Debug masking,
replacement grants, picker cancellation, raw file reads, modal progress,
blocked browser movement and interruption during POST.

Phase 6 keeps the session id in memory only. An id longer than 511 bytes
disables recovery instead of sending a truncated credential. On loss, the
client cancels old work, closes transfer handles, drops images and reconnects
to the same endpoint. It waits for full snapshots of all retained pages.
The ten-second connection and handshake timeouts still apply. Go starts
a fresh session if the attempt fails.

The Linux reference test opens two pages with PNG and negotiates
`scroll multipage resume`. It reconnects with a 400 × 300 viewport at
125%, adds `partial` to the negotiated set and verifies fresh pictures
at the original 320 × 240 and 100%. A second live socket takes ownership
and the old socket receives `SHUTDOWN resumed`. QUIT invalidates the id.
Run `PRP_TEST_EXPIRY=1 make test-kyushiki PRP_REFERENCE=1` to also leave
a disconnected session idle for 62 seconds and check rejection on return.
The deterministic tests cover eight pages, changed capabilities, malformed
batches, failed handshakes and selection fallback. The DOS fixture
drops the socket during POST and checks that progress closes, the page
returns and neither the upload nor navigation is replayed.

The DOS fixture samples the app's memory with two pages open, during a
two-patch snapshot and after publication. It checks non-byte-aligned
black-and-white patches, promotion to color, a background title change,
display mode cleanup and release after closing the browser. The staging
sample excludes short-lived decoder scratch space.

In the 640 × 480 DOSBox fixture each 422 × 223 picture needs 11,764 bytes
for monochrome, 47,053 bytes at 16 colors or 94,106 bytes at 256 colors.
Check the increase on promotion and the cost of staging against these
sizes, allowing for DPMI page rounding. After commit, the temporary
copy must be gone. A replacement color frame must use the same space.

| Phase | Deliverable | Exit check |
| --- | --- | --- |
| 1 | Profile persistence, level popup, typed wire grammar and feature sets | Old INI, corrupt level, Cancel, save failure, restart, exact offers and feature subsets. No level token. |
| 2 | Ordered receiver, page table, Pages menu and popup policy | LIST with and without multipage, sparse ids, all eight policy rows, eight-page limit, close and background updates. |
| 3 | Composite rendering, live preferences and update scheduling | Full, partial, multiple and absent images, color modes, scroll drag, invalid baselines, DOS memory release. |
| 4 | Maps, input capture, extended keyboard and inline Find bar | Exact gestures, no duplicate clicks, focus changes, reserved keys, search wrap and no-reply actions. |
| 5 | Shared `ui_authenticate()`, key icon, Basic challenge and upload lifecycle | Navigation unblocks, secrets stay scoped, raw file round trip, cancel, expiry, replacement and modal progress. |
| 6 | Resume and loss recovery | Retained geometry, changed capabilities, revoked grants, stale callbacks, takeover, expiry and deliberate QUIT. |
| 7 | Enable Level 2 in Settings and finish documentation | Full §27 matrix on Linux and native DOS, Help, UI and regression checks below. |

### Interoperability matrix

Extend [prp_test.c](../tests/prp_test.c), [prp_reference.c](../tests/prp_reference.c)
and [kyushiki_app_dos_test.c](../tests/kyushiki_app_dos_test.c).
Use deterministic tests for faults and a running local reference server
for interoperability. Record server revision, sanitized offer and answer,
profile, platform and results. Run §27.1 separately with Level 1. Repeat
shared behavior with Level 2, allowing patches and unchanged images.
Use 320 × 240, zoom 1, PNG, colors full for pixel comparisons.

| §27.2 case | Required evidence |
| --- | --- |
| Pointer and map | Replace and clear maps, id zero, empty regions, drag outside, DOWN/MOUSE/UP without CLICK, buttons 1–3, counts 1–3 and all modifiers. |
| Window title | Switch between titled and untitled pages, close the selected page and resume. Verify a metadata-only title change updates the caption only for the selected page. |
| Multipage and popups | NEWPAGE, LIST, CLOSE without newpage, then every §7 combination on `/tests/popup`. Open eight pages, try a ninth via menu and popup, close one and reopen with a higher id. Verify policy restoration, spontaneous close, final replacement and refused creation. |
| Partial images | §26.2 on `/tests/fixture`. Click (160,102), apply 230 × 152 at (90,88), verify orange at (280,200) and unchanged pixels outside. Unchanged REFRESH retains the picture. |
| Search | On `/tests/search`, submit alpha with Enter and expect MATCH 0 1 3. PREV wraps to 3, Enter advances to 1. Check NEXT, edited queries, repeated CLEAR, empty text, spaces and NOMATCH. |
| Find bar | Check Ctrl+F focus, local typing, per-page counts, Esc and reopen versus Clear. At minimum and default widths verify the viewport shrinks and restores, clicks align, and the window and footer stay fixed. |
| Updates | Verify **4 (default)**, no On or Custom entries and `PREFER updates 4` on first use. On `/tests/updates` check CHANGED before the spontaneous snapshot, Off, 1, 30, invalid settings, persistence, background pages and command-triggered changes. |
| Authentication | `/tests/auth` success, cancellation and wrong password with updates off. Check delayed answer, realm spaces, password colons, failure page and Debug lifetime. |
| Transfers | §26.4 GET `hello.txt` from `/tests/download`, POST the same ten bytes to `/tests/upload`, verify 204. DELETE a fresh grant, check reuse 404 and test both completion orders. |
| Resume | §26.3 close without QUIT, reconnect within 60 seconds, verify pages, dimensions and fresh pictures. Test eight retained pages, an oversized list, expired id, failure and close, takeover and no duplicate input. |

Add fragmented messages, empty FEATURES, unknown extensions, interrupted
lists/maps, oversized counts, wrong binary length, bounds overflow, stale
decode, allocation failure, lost socket during POST and repeated open/close.
Verify disabled features do not block unrelated work. Check 640 × 480 at
minimum and default window sizes, keyboard-only operation, menu focus,
session switches and cleanup after the last hosted window closes.

### Repository checks for implementation

Run `make test-list` before behavior changes. Start with
`make test-group GROUP='kyushiki ui help'`, include other affected groups,
and use `make test-kyushiki PRP_REFERENCE=1` for the extended live fixture
run. Check native guest output and `make test-report` as well as Make's
exit status. Build `make linux` and `make dos`, verify the actual
`bin/APPS/KYUSHIKI.APP/MAIN.APP` bundle and run repository formatting checks.
Register additional test targets in both inventories and run
`make check-test-tools` if changed. Follow the UI contract for any new
shared controls or gallery work. Update [Kyushiki Help](../assets/help/kyushiki.md),
shortcuts, [window documentation](ui/kyushiki.md) and application contracts
alongside user-visible changes.
