# Kyushiki PRP Level 2 — swapping inactive pages to disk

**Status** — Phases 1 through 3 implement picture state, the retention
preference, [disk storage](../src/apps/kyushiki/prp_swap.c) and active-only
rendering. Phase 4 passed the [DOS acceptance matrix](#9-dos-acceptance-measurements)
with offline and server-captured images.

## 1. Agreed behavior

**Only the selected tab updates its picture.** On leaving a tab, freeze its
last complete picture. Keep it in memory if the user's allowance permits,
otherwise save it to disk immediately. Background updates mark the tab as
needing a fresh render. They never repaint, wake or rewrite its saved picture.

On returning to a tab, show its last picture first. Load it from disk if
necessary. If the tab missed an update, send `REFRESH page_id full` to the
server. Keep the saved picture visible until a complete replacement is ready.

This applies to PRP Level 2, including when all pictures fit in RAM. The
selected tab stays active when another Finder window comes to the front.
WRP, PRP Level 1, the shared download location and the server limit of eight
open pages stay unchanged.

## 2. Settings and memory allowance

Add a standard pulldown to the PRP Level 2 group in **Options > Settings**.
Follow [Finder's pulldown behavior](UI-AGENT-CONTRACT.md#standard-window-pulldowns).

```text
Inactive tabs in memory   [ All (default)  v ]
```

The setting counts **inactive pictures only**. The selected tab is always
in RAM when it has a picture. All tabs keep their lightweight page state
in memory, including title, URL, Find state, scroll position and palette
ownership. The setting does not close pages or change the server update rate.

| Choice | Behavior with eight tabs open and a picture for every tab |
| --- | --- |
| All (default) | Keep all eight pictures in RAM. Create no swap files. |
| 0 | Keep only the selected picture in RAM. Save the seven inactive pictures to disk. |
| 1 | Keep the selected picture and the most recently used inactive picture in RAM. Save six to disk. |
| 2 through 6 | Keep the selected picture plus that many recently used inactive pictures in RAM. |
| 7 | Keep all seven inactive pictures in RAM at the current server limit. |

Offer each number separately. **All** follows the supported page limit if it
changes later. The [profile key](../src/apps/kyushiki/kyu_profiles.c)
`prp_inactive_tabs` accepts `all` or `0` through `7`. Missing or invalid
values use `all`. Preserve the choice across level and protocol changes.

Apply on **OK** without reconnecting. **Cancel** leaves residency untouched.
On a decrease, queue writes for the least recently selected inactive pictures
over the new limit. On an increase, cancel unnecessary writes and restore
eligible pictures one at a time, most recent first. Switching to **All**
stops new writes and retires files after successful reads. These reads
only move saved bytes. They never render or request updates for inactive
pages. If RAM is insufficient, keep the valid file and report the shortfall.

### Example with a limit of 1

1. Switch from A to B. A is the most recently used inactive tab and stays in RAM.
2. Switch from B to C. Keep B in RAM and save A to disk.
3. Updates arrive for A and B. Mark both stale. Leave their pictures untouched.
4. Select A. Save B to disk, keep C in RAM, read A, show its saved picture,
   then send `REFRESH 7 full` if A has page ID 7. B stays stale until
   selected.

With **0**, queue a write for the outgoing picture on every switch. With
**All**, the same stale-picture and refresh rules apply without disk access.

### Estimated savings

[Kyushiki](../src/apps/kyushiki/kyushiki.c) stores [packed pixels](../src/apps/kyushiki/kyu_pixels.h).
For eight equal-sized color pages with **0** inactive pictures in RAM, seven
pictures move to disk. With a numeric allowance of N and P pictured tabs
including the selected one, the number moved is `max(0, P − 1 − N)`.

| Display | Maximized Level 2 page | One picture at 16 colors | One at 256 colors | RAM freed at 16 / 256 colors |
| --- | --- | ---: | ---: | ---: |
| 640 × 480 | 618 × 379 | 117,111 B | 234,222 B | 0.78 MiB / 1.56 MiB |
| 800 × 600 | 778 × 499 | 194,111 B | 388,222 B | 1.30 MiB / 2.59 MiB |
| 1024 × 768 | 1002 × 667 | 334,167 B | 668,334 B | 2.23 MiB / 4.46 MiB |

These estimates reserve the vertical scrollbar and assume Find is closed.
Monochrome uses one bit per pixel. Color pictures retain mapped display
values in RAM and on disk. For 15- and 16-bit displays use two bytes per
pixel, for 24-bit use three and for 32-bit use four. Fall back to four if
the display's channel layout needs more bits. A 778 × 499 color picture
uses 776,444, 1,164,666 or 1,552,888 bytes respectively, plus a 48-byte
header on disk. Changing the server image format does not change this
storage depth.

Account separately for the decoder's
temporary RGBA buffer, staging, protocol input and allocator rounding.
[Finder's allocator](../src/platform/plat_memory.c) may return small blocks
to its heap without returning physical pages to DOS.

## 3. Deactivation and disk scheduling

Use the same transition for tab clicks, Ctrl+digits, Navigate > Pages,
New Page, automatic popup selection and selection after a confirmed close.
[prp_session.c](../src/apps/kyushiki/prp_session.c) can exchange page records
without a local click. Identify work by session, page ID, slot generation
and picture revision. Page IDs can exceed seven and slots can be reused.

1. When selection changes, freeze the outgoing page's last successfully
   committed picture. Never save a partial snapshot. If a replacement was
   incomplete, discard staging, finish consuming the messages and mark the
   page stale. A removed page goes straight to cleanup.
2. Update recency by selection only. Remove the incoming tab from the
   inactive list. Insert the outgoing picture first and immediately queue
   any excess pictures for disk, oldest first. No idle timer, size cutoff
   or update-frequency exception applies.
3. Pin the source until the write succeeds. Release only its pixel block.
   Keep the dimensions, storage depth and palette references. The existing
   `free_image` also resets dimensions and releases colors, so eviction
   needs a separate operation.
4. If the user switches back before a write finishes, cancel the candidate
   and use the resident picture. When selection changes again, cancel
   obsolete reads and recheck the allowance. Never let a late result
   change the wrong tab.

Use one disk job at a time. Process 16 KiB chunks for up to 16 ms per
pass, checking elapsed time after each chunk. An individual DOS I/O call
can run longer. Resume on the next Finder pass with zero scheduled delay.
Service input, network traffic and timers between batches. Recheck the
selected tab first so its read can interrupt an obsolete write. Keep I/O out of
painting, cursor lookup and network callbacks. Temporarily exceeding the
allowance during a write or an I/O failure is safer than losing a picture.

## 4. Inactive updates

Track three independent facts per page in `KyuView`:

- **Saved picture** — none, RAM or disk, with its own immutable revision.
- **Needs render** — set when an update is skipped or the picture becomes
  unusable. Track a change counter so an old reply cannot clear a newer mark.
- **Pending work** — saving, restoring or awaiting a complete server picture.
  Keep the protocol's snapshot completion state separate from local freshness.

| Incoming event for an inactive page | Client action |
| --- | --- |
| `CHANGED id` | Mark the page stale immediately. Coalesce repeated notices. |
| Full or partial `FRAME` | Mark stale even without `CHANGED`. Consume the matching binary without decoding, mapping, patching or saving it. |
| Metadata-only snapshot | Process metadata normally. Preserve any existing stale mark, including one set by `CHANGED`. |
| Session zoom, viewport or picture preference invalidates the image | Keep the saved preview and mark it stale. |
| First snapshot of a page that remains inactive | Finish protocol initialization. Record that no preview exists and request a full picture when selected. |
| `PAGES` removes the page | Cancel jobs and release its RAM, palette references and owned file. |

**Ignore the rendering work only.** [The transport](../src/apps/kyushiki/prp_transport.c)
must still consume ordered messages, fragments and exact binary lengths.
Preserve format, dimension, patch-bound and payload checks. Initially reuse
the bounded receive buffer and existing encoded-image validation. Skip the
call to `prp_stage` for inactive frames. Do not retain a queue of patches.
A later streaming discard optimization must preserve the same checks.

Continue handling title, history, size, focus, maps, search results, page
management, prompts, transfers, errors and keep-alives. Keep new metadata
separate from the preview's dimensions and revision. Never use newer hit
targets against an older picture. A background update neither triggers a
disk read nor cancels a write of the frozen picture.

At final `STATUS`, `prp_sink` accepts a protocol-complete inactive page
with a disk picture or no preview. A popup selected only at the end of
its first snapshot needs a fresh picture. A page discovered through
`LIST` also waits for selection before requesting its first picture.

## 5. Restore first, then refresh

1. Select the destination and restore its per-tab chrome. If a disk read is
   needed, show a neutral viewport and **Restoring**. Never leave another
   tab's picture beneath the destination's title.
2. Load and validate the saved picture, or reuse its RAM copy. Draw it
   before requesting a fresh render. Retire a disk file after successful
   restoration. Keep a stale preview visible with **Refreshing** and
   block page input until the picture and cursor map agree. Keep the tab
   controls usable. If no preview exists, use a neutral viewport.
3. A clean picture matching the current viewport is ready immediately.
   For a stale, missing or unreadable picture, send **one** `REFRESH page_id full`
   at the next safe command boundary. Finish consuming any older snapshot
   under its original skip decision first. Use the same rule for RAM and disk.
4. Stage the complete replacement. Publish its pixels and matching metadata
   together at successful final `STATUS`. Clear the stale mark only if no
   newer update was skipped. If the user leaves during refresh, drain the
   reply, keep the previous committed picture and mark the tab stale again.
5. Reserve `VIEW` for actual viewport or zoom changes. If a resize is already
   required, its full snapshot can satisfy the pending redraw. Wait until
   the window size settles. Opening and closing Find before that point
   preserves a clean baseline. Never send a same-size `VIEW` as a recovery
   step or replay navigation or input.

### Full refresh contract

[PRP §§11, 13 and 25](references/prp/PROTOCOL.md) distinguish ordinary
`REFRESH page_id` from `REFRESH page_id full`. Ordinary refresh can omit
the image or deliver a patch when `partial` is negotiated. Keep that behavior
for ordinary refreshes with a valid baseline. After skipped background
updates, the saved picture is a preview only. Request `full` directly,
without a preliminary ordinary refresh or a new feature negotiation.

The server returns one full viewport `FRAME` without `x y`, even when
no pixels changed. The refresh itself sends no `CHANGED`. An unrelated
`CHANGED` snapshot cannot acknowledge the request. Validate the page ID,
viewport dimensions, format, binary length and decoded image before commit.
Both peers then use that picture as the baseline for subsequent patches.

If the server rejects `full`, omits the frame or returns only a patch,
keep the tab stale and page input disabled. Report the failure and allow
manual retry if the session remains usable. Follow normal protocol error
handling for malformed messages. Never apply a patch to the preview or
loop through alternative commands.

## 6. Safe storage and ownership

**Location.** Store swap files in `APPDATA/KYUSHIKI.APP/CACHE` under
Finder's installation directory. Resolve Kyushiki's existing AppData
directory through [AppStorage](../src/host/app_storage.c). Create `CACHE`
beside `SETTINGS.INI` only when the first picture needs to be written.
For example, the first file could be `APPDATA/KYUSHIKI.APP/CACHE/KY000123.SWP`.

If the cache directory cannot be created or written, keep the picture in
RAM and report the problem once. Never fall back to a temporary directory,
drive root or the shared download folder. Check logical path lengths, use
`plat_host_path` for host I/O, and isolate Linux tests under a sandbox.

**File format.** Use generated DOS 8.3 names such as `KY000123.SWP` with
exclusive binary creation. Never derive paths from a URL, title or server
token. The in-memory descriptor owns the exact path and expected fields.
Use a small versioned header with fixed-width little-endian fields:

- Magic, format version, local session generation, page ID, slot generation,
  committed picture revision and display generation.
- Actual width, height, storage depth, payload length and a checksum for
  accidental corruption. Never store the server session token.
- The packed bytes in display order. For `n = width × height`, use
  `(n + 7) / 8` or `(n + 1) / 2` for 1 or 4 bits. For 8, 16, 24 or 32
  bits use `n × (bits / 8)` bytes. Store 16- and 24-bit values low byte first.
  Rows share boundary bytes. Clear unused trailing bits. Skip unsupported
  storage modes. Do not serialize C structs, pointers, palette handles,
  credentials, URLs, maps or transfer grants.

Validate the header against RAM before allocation. Enforce protocol bounds,
checked arithmetic, exact length and checksum. A checksum cannot protect
against deliberate replacement. Keep the directory private where supported.
The pixels themselves can reveal sensitive content. Normal deletion provides
no secure-erasure guarantee.

**Write transaction.** Stream from the pinned block, check short writes and
close errors, then reopen and verify in chunks without allocating a second
picture. Publish only if the page is still outside the RAM allowance and its saved
picture revision, display and session still match. A background change
sets the redraw flag without changing that saved picture revision.
On failure delete only the candidate and keep RAM. A unique candidate can
become the committed file by updating its descriptor in RAM. No rename over
a live file is necessary. Limit scratch space to seven inactive pictures plus
one in-flight replacement. Include pending deletes in the limit.

**Cleanup.** Retire a file only after a successful replacement or confirmed
removal. Check ownership before deletion. Track failed deletes for a bounded
retry and report leftovers. A crash can strand files. Never wildcard-delete
`*.SWP`, assume another Finder instance is dead, or restore a previous
session's pictures. Until stale ownership can be established safely, document
manual cleanup of leftover swap files in `APPDATA/KYUSHIKI.APP/CACHE`
with Finder closed. Leave `SETTINGS.INI` and unrelated files untouched.

## 7. Problems and recovery

| Problem | Response |
| --- | --- |
| Disk full, unavailable directory, short write or close failure | Keep the last RAM picture, remove the candidate and report once. Retry on an explicit settings change or a later safe opportunity with backoff. |
| Missing, truncated or wrong-generation file | Reject it. Show a neutral viewport and send `REFRESH page_id full` on activation. |
| Rapid switching or a late server reply | Recheck selection and generation before publication. Invalidate obsolete work while continuing to drain protocol messages. |
| New metadata no longer matches an old preview | Disable input and cursor hit testing until the active tab receives a synchronized snapshot. |
| Allocation fails during restore or decode | Free temporary work, retain a valid saved copy and offer retry after freeing memory. |
| Display mode or connection changes | Invalidate file generations and cancel jobs. Never reuse palette indices across display modes. Resume with fresh snapshots. |
| Close rejected | Keep the picture until the authoritative page list confirms removal. |
| Many background updates | Keep one stale mark per tab. Network bytes still arrive, but no background decoder, disk rewrite or refresh runs. |

## 8. Implementation order and acceptance

1. **Model and settings.** Add separate storage and freshness state, the
   retention pulldown and profile persistence. Test All, every number,
   malformed settings, Cancel, restart and protocol switching. Test the
   standard popup's click, drag, keyboard and dismissal behavior.
2. **Freeze and restore.** Add a private Kyushiki storage module. Review
   [native imports](../src/host/native_imports.h), AppStorage directory
   access and the [DOS build](../sdk/kyushiki.mk). Verify lazy creation of
   `CACHE`, a read-only AppData folder, packed round trips, odd widths,
   short I/O, collisions, corruption and cleanup that preserves settings.
3. **Active-only rendering.** Separate wire validation from image publication.
   Implement inactive skipping and full-picture recovery together. Test
   RAM and disk previews, an initially inactive page, automatic selection,
   interrupted snapshots, authentication and transfers.
4. **DOS acceptance.** Update Help and exercise the real bundle at 640 × 480,
   800 × 600 and 1024 × 768 in 16 and 256 colors. Measure resident and peak
   bytes, reads, writes, skipped decodes, refresh commands and switch delay.
   Run the Kyushiki, memory, Help and UI groups and check guest and Make results.

### Required regression scenarios

- With eight pictured tabs, **All** creates no files, **0** leaves only
  the active picture in RAM, and **1** saves six pictures. Check the same
  counts after changing the setting while connected.
- Run `/tests/updates` on an inactive tab in RAM and another on disk.
  Verify zero background pixel changes, decodes, disk rewrites or refresh
  commands after the initial saves. Multiple updates require one
  `REFRESH page_id full` on selection. A clean switch requires none.
- Verify file read, preview paint, `REFRESH page_id full` and final paint
  in order. With unchanged dimensions, expect no `VIEW`. Confirm one full
  frame without offsets even for unchanged pixels with `partial` enabled.
  Apply the next patch and compare pixels and hit targets with a continuously
  rendered control.
- Test rejection of `full`, a patch-only reply, a missing frame and an
  interleaved `CHANGED`. Verify that no stale preview becomes interactive.
  Separately verify ordinary refresh can still omit unchanged pixels.
- Switch during a write, read and refresh. Close a tab during each phase,
  reuse its slot with a different page ID and simulate loss of the disk.
  Verify no stale publication, leaked handles, accidental deletion or
  unexpected reconnect.

## 9. DOS acceptance measurements

Run `make test-kyushiki-swap-dos` for the offline cases. To capture new
PNGs from a running reference server at `ws://127.0.0.1:4173/prp`, install
Python `websockets` 15 and run `make test-kyushiki-swap-dos KYU_SWAP_LIVE=1`.
Use `KYU_SWAP_WIDTHS=800` to exercise 16 and 256 colors plus 16-bit,
24-bit (when available) and 32-bit display modes at 800 × 600. The default
uses only the Python standard library to generate equivalent red and blue
swatches.

The [fixture generator](../tests/kyushiki_swap.py) opens `/tests/updates`
in live mode. It clicks Later, captures a full red picture and the subsequent
80 × 80 blue patch, then checks two full refreshes of the blue page. Both
must include one viewport-sized PNG without offsets, even with partial
updates enabled and no further change.

The [DJGPP guest](../tests/kyushiki_app_dos_test.c) loads the built
`KYUSHIKI.APP/MAIN.APP`, `STB.DXE` and `JPEG.DXE`. A scripted WebSocket peer replays the
payloads across eight page IDs and supplies a link for cursor checks. Only
the host capture uses a live network connection. The guest uses VESA at
640 × 480 and for all 256-color runs. For the larger 16-color cases it
uses MGRX's RAM4 screen and back buffer inside DOSBox-X. These two cases
exercise the packed pixels and allocator without testing planar video hardware.

### Reading the results

Each row measures one guest run with Find closed and no scrollbars.
**All**, **1** and **0** are settled Kyushiki bytes from Finder's memory
accounting after changing the inactive allowance on the same connection.
**Peak** is the highest sampled app usage through the **0** checkpoint.
Probes sample after block reallocations and image decode. Shorter-lived
allocations within a codec and memory charged to Finder can be absent.
The guest times selection through the first painted preview in milliseconds,
including scheduled 16 KiB read steps. These single samples depend on guest
timing and host load. They exclude the subsequent server round trip.

### Adaptive I/O and native color storage

The 800 × 600 offline guest used a 794 × 499 viewport. The old run scheduled
one 16 KiB chunk per pass and stored all three high depths at four bytes
per pixel. The new run resumes immediately on the next Finder pass and
checks the clock between chunks. The test stops timing after the first
preview paint in both runs. It now tracks the actual payload instead of
assuming a fixed number of event-loop passes.

| Depth | Payload (B) | All (B) | 1 (B) | 0 (B) | Peak (B) | Old disk (ms) | New disk (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 16-bit | 792,412 | 6,565,435 | 1,797,691 | 1,003,067 | 8,150,538 | 5,511 | 387 |
| 24-bit | 1,188,618 | 9,743,931 | 2,592,315 | 1,400,379 | 11,329,034 | 5,839 | 472 |
| 32-bit | 1,584,824 | 12,889,659 | 3,378,747 | 1,793,595 | 12,906,075 | 5,637 | 455 |

| Depth | Read chunks | Passes | Payload reads (ms) | Scheduler wait (ms) | Paint (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| 16-bit | 49 | 9 | 99 | 0 | 249 |
| 24-bit | 73 | 13 | 146 | 0 | 270 |
| 32-bit | 97 | 16 | 196 | 0 | 170 |

The full group run repeated the same three disk previews in 315, 471 and
447 ms respectively. These timings cover the local preview only.

Read timing covers payload `fread` calls. The remaining time includes
selection, file setup, verification and dispatch. A zero wait means the
guest measured no delay waiting for scheduled work. Individual reads
can still block. The test delays chunks in the interruption cases to
ensure a fast guest still exercises cancellation before completion.

### Baseline before adaptive I/O and native color storage

**Offline swatches**

| Display | Colors | All (B) | 1 (B) | 0 (B) | Peak (B) | RAM (ms) | Disk (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 640 × 480 | 16 | 1,190,748 | 453,468 | 330,588 | 2,153,259 | 153 | 514 |
| 640 × 480 | 256 | 2,141,020 | 691,036 | 449,372 | 3,103,531 | 66 | 862 |
| 800 × 600 | 16 | 1,814,075 | 609,851 | 409,147 | 3,399,178 | 128 | 1,053 |
| 800 × 600 | 256 | 3,386,939 | 1,003,067 | 605,755 | 4,972,042 | 61 | 1,368 |
| 1024 × 768 | 16 | 2,929,412 | 889,604 | 549,636 | 5,649,107 | 216 | 1,707 |
| 1024 × 768 | 256 | 5,649,156 | 1,569,540 | 889,604 | 8,368,851 | 95 | 2,635 |

**High-color and true-color offline swatches**

For explicit 24-bit VESA coverage, run the following in Bash with DOSBox-X.
Finder groups 15-bit modes under its 16-bit choice. The guest used native
16-bit VESA here. All three baseline rows used 32-bit picture storage.

```sh
dos_config=$'[video]\nallow explicit 24bpp vesa modes=true\nallow 24bpp vesa modes=true' \
    make test-kyushiki-swap-dos KYU_SWAP_WIDTHS=800
```

| Display | Depth | All (B) | 1 (B) | 0 (B) | Peak (B) | RAM (ms) | Disk (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 800 × 600 | 16-bit | 12,889,659 | 3,378,747 | 1,793,595 | 12,906,075 | 91 | 5,511 |
| 800 × 600 | 24-bit | 12,889,659 | 3,378,747 | 1,793,595 | 12,906,075 | 117 | 5,839 |
| 800 × 600 | 32-bit | 12,889,659 | 3,378,747 | 1,793,595 | 12,906,075 | 93 | 5,637 |

**Captured reference-server images**

| Display | Colors | All (B) | 1 (B) | 0 (B) | Peak (B) | RAM (ms) | Disk (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 640 × 480 | 16 | 1,189,260 | 451,980 | 329,100 | 2,157,436 | 140 | 434 |
| 640 × 480 | 256 | 2,139,532 | 689,548 | 447,884 | 3,107,708 | 48 | 897 |
| 800 × 600 | 16 | 1,811,852 | 607,628 | 406,924 | 3,405,439 | 126 | 1,033 |
| 800 × 600 | 256 | 3,384,716 | 1,000,844 | 603,532 | 4,978,303 | 65 | 1,476 |
| 1024 × 768 | 16 | 2,925,964 | 886,156 | 546,188 | 5,658,988 | 216 | 1,574 |
| 1024 × 768 | 256 | 5,645,708 | 1,566,092 | 886,156 | 8,378,732 | 79 | 2,663 |

At 1024 × 768 in 256 colors, changing **All** to **0** freed 4,759,552
bytes (4.54 MiB). The disk preview took 2.66 seconds versus 79 ms for
RAM. Keep **All** as the default. Choose a smaller allowance when the
memory saved matters more than switching speed.

### What the guest checks

- **All → 1 → 0 → All** leaves 0, 6, 7 and 0 cache files. By the **0**
  checkpoint the guest has saved eight pictures, verified each save by
  reading it back and restored one picture. Returning to **All** reads the
  seven remaining pictures. Counts are whole pictures, excluding identity
  checks during deletion.
- Three pushes each to one RAM tab and one disk tab skip six decodes
  without extra cache traffic. The active control applies the patch.
  Selecting each changed tab paints red with input disabled, then issues
  one full refresh and shows blue with the link cursor enabled. A follow-up
  patch on the restored tab matches the control. A clean switch adds no
  request. The two recovery requests exclude seven initial page fetches.
- At 640 × 480 in 16 colors the server also replaces a page during a save,
  a read and an outstanding full refresh. A replacement in the outgoing
  slot must appear in the tab list immediately and fetch its own picture.
  Reconciliation uses the new active page to determine visibility and
  avoids copying an address draft into a reused slot.
- Each case checks a single connection, cache cleanup, module unload and
  return to the original direct allocation count. The regular
  `test-kyushiki-dos` and Linux tests cover missing files, failed saves,
  cancellation, interrupted updates and recovery errors.

Run `make test-report` to locate the guest reports. Each `KYUAPP.OUT`
contains the measured `SWAP` rows and per-check results.
