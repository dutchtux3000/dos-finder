# DESCRIPT.ION comments in Get Info

[Get Info](ui/info.md#comment-group) stays in [the shell](../src/shell/info.c)
with the Finder menu bar. The [description module](../src/fs/description.c)
owns the file format and local updates. See [design decision 22](DESIGN.md).

## What the format supports

The [supplied JP Software note](references/4dos-description/Technical-notes-4dos%20description.md)
defines one hidden DESCRIPT.ION per directory, one physical record per
described item, and optional application data after the text. A folder's
own comment lives in its parent. The file inside that folder describes
its children.

The [2013 Stack Overflow answer](https://stackoverflow.com/questions/1810398/descript-ion-file-spec#15808848)
is correct about the marker for single-byte files. The [Total Commander
7.50 history, 16 January 2008](https://ghisler.ch/wiki/index.php?title=List_of_changes_%28version_7.04a_-_7.50%29)
also specifies how to escape a literal backslash. [Total Commander's
encoding explanation](https://www.ghisler.ch/board/viewtopic.php?t=45843)
distinguishes the ID character from its UTF-8 representation. Multiline
text is a Total Commander extension to the base format.

In the examples, angle brackets stand for hex bytes. All backslashes
are literal bytes on disk.

~~~text
NOTE.TXT C:\new<0D 0A>
"Trip notes.txt" First\nSecond at C:\\new<04 C2><0D 0A>
PHOTO.JPG Sunset<04 41>opaque<04 42>more<0D 0A>
~~~

The first comment displays the path unchanged. The second displays two
lines, ending in the same path. The third displays only "Sunset".

- Read binary records terminated by CRLF, lone CR, lone LF, DOS EOF
  (decimal 26, hex 1A), or physical EOF. Stop at DOS EOF and preserve
  that byte and any tail. Append before it. Separate an unterminated
  last record before appending. Emit CRLF for new and rewritten rows.
- Parse the basename, quoting names containing spaces. Write one space
  after the name. Accept a tab separator and preserve significant spaces
  in text. Match complete names using DOS case rules on local disks.
  Resolve actual sidecar spelling on Linux. Avoid guessing an 8.3 alias
  from an LFN. Match ZIP names case-insensitively and FTP names exactly.
- Split at the first 04. Each 04 starts a section with a one-byte ID.
  Recognize an empty C2 section even among other sections. Only then
  decode `\n` as a line break and `\\` as one backslash, left to right
  in one pass. Preserve unknown escapes literally. Never globally replace
  `\n`. For multiline output escape every backslash and encode each
  logical break as bytes 5C 6E. Add one 04 C2 section. For single-line
  output use raw text and remove the empty C2 section.
- Preserve foreign sections in order, byte for byte. Clearing the text
  removes the row only if no foreign data remains. Preserve untouched
  rows, spelling, ordering and terminators. Reject ambiguous edits such as
  duplicate matches, broken quotes or unexpected data in a C2 section.
- Write using the active DOS code page. UTF-8 with
  BOM uses 04 C3 82 for the marker. Detect BOMs before byte parsing.
  UTF-8 and UTF-16 BOM files are read-only. Display ASCII and substitute
  question marks for unsupported glyphs. Unmarked ANSI,
  OEM and UTF-8 cannot reliably be distinguished.
- Limit a written record to 4096 **bytes** including quoted name, space,
  escaped text, all sections and CRLF. For NOTE.TXT that leaves 4085
  plain bytes or 4083 escaped bytes with the marker. Reject overflow
  and reserved NUL, 04 and 1A in input. Keep the draft and explain the
  limit. Never truncate a foreign row or treat an oversized row as absent.

## Visibility and ownership

| Selected item | Where to look | Comment group |
| --- | --- | --- |
| Hard disk or floppy file or folder, including Desktop and Search hits | Real parent directory | Always present, initially blank if missing. Editable when the directory and sidecar permit writes. |
| ZIP file selected on disk | Directory containing the archive | Same as any local file. |
| ZIP member, including a folder | Sibling entry at the same archive level | Read-only if the sidecar exists, even in a writable archive. |
| Data CD or other nonlocal drive | Parent on that volume | Read-only if present. |
| FTP or FTPS item | Same remote directory on the active connection | Read-only if present. |
| Volume root, synthetic audio track or connection icon | No parent file record | Omit. |

Presence refers to **the sidecar**, even when it is empty or has no
matching row. Show a blank read-only field in that case. Distinguish an
unreadable file from a missing file. Show an error for a known but
unreadable sidecar and prevent replacement. The item's Read only checkbox
controls the item itself. It need not prevent editing a writable sibling.

Use the original logical path for open documents, never a downloaded
or extracted temporary path. Resolve hidden files independently of
Finder's visibility settings. Read on open or explicit refresh, never
during painting, folder enumeration or background drive polling.
Do not probe an empty drive or read a disc during audio playback.
The three [platform drive kinds](../src/platform/plat.h) alone cannot
identify a mapped network drive. Check DOS redirection before permitting
writes and fall back to read-only when the drive type is uncertain.

## Search

Search reads a directory's sidecar when Search in text is filled in. It
uses the decoded comment, the same text Get Info shows, and includes the
named file or folder when that text contains the pattern. A filename
pattern applies to names only and does not open the sidecar. A missing
sidecar is skipped. A malformed record stops that sidecar after the rows
already accepted; other matches in the directory continue. Read errors
are logged. The pattern and the comment text are not logged. Zip
directories read the member at that level, with the same 1 MiB limit.
The Trash folder hides the sidecar from its listing; search still reads
it. The walk does not fetch FTP sidecars.

## Interaction and fit

Append **Comment** below the last visible group. Example with three
visible lines and the existing 16 px group gap and side margins.

~~~text
+-- Comment -----------------------------------+
| +-----------------------------------------+-+ |
| |First line                               |^| |
| |Second line                              |#| |
| |                                         |v| |
| +-----------------------------------------+-+ |
+-----------------------------------------------+
~~~

Keep the 400 px width and existing groups. Use a PC8x8 title, PC6x8
text, 1 px field frame, soft wrap and a 16 px internal vertical scrollbar
on overflow. Wrapping never inserts stored breaks. Use an 88 px group
for six lines with a 10 px bottom inset. Reduce the height by one 10 px
line at a time to fit the screen. With both dates, attributes and five media rows, the current
height is 392 px. At 640×480 use a 48 px group with two visible lines
in that case. The result is 392 + 16 + 48 = 456 px, fitting below the
20 px menu with room for the 2 px shadow. Base the choice on remaining
work area and clamp the cascade and refreshed frame including shadow.
When omitted, keep today's dimensions.

- Tab and Shift+Tab traverse attributes and Comment. Enter inserts a
  newline. Support arrow and word movement, Home/End, page movement,
  Shift selection, mouse drag, double-click, clipboard, Undo and Redo.
  Keep the caret visible. Read-only text permits selection, copy and
  scrolling. Use the I-beam only for editable text. Route Edit commands
  and Delete to the focused field before desktop or file operations.
- Attribute toggles still apply immediately. Raising the same Info or
  refreshing a volume must preserve dirty text, selection and history.
- The [shared field](../src/ui/ui_field.c) is single-line. Provide a
  multiline toolkit control with shared editing primitives, following
  the [UI contract](UI-AGENT-CONTRACT.md). Showcase editable and read-only
  states in the gallery. Keep path and save policy in Info. Allocate
  draft and history on demand and free on close or failed open. Avoid
  eight permanent full-sized buffers or a dependency on the editor bundle.

## Saving comments

Save changes automatically when Info loses focus to another window or
the desktop, and when Info closes. Finish the write before releasing
the window. Successful saves need no prompt. Ctrl+S forces a save while
Info is active, without closing it or moving focus. Keep this shortcut
hidden from menus, buttons and Help.

Moving between controls within Info, opening a menu or displaying a
temporary alert does not count as leaving the window. Track changes to
`active_win`, including desktop focus, independently of stacking order.
Keep the save action in the shell. Use `info_close` for normal close and
check all pending Info edits in the [quit path](../src/shell/app.c)
before shutdown, since that path does not close each Info individually.

Compare against the last successful save. Never rewrite unchanged text,
create an empty sidecar or repeat a successful save on subsequent close.
On failure, report the error once, retain the draft and allow retry with
Ctrl+S. Block close or quit until saved or explicitly discarded. Guard
against the error alert itself triggering another save.

## Storage and file operations

1. Put the byte parser and streaming rewrite in a graphics-free module
   under `src/fs/`. Keep DOS attributes and drive queries behind platform
   functions. Use bounded reads for ZIP and the connection layer for
   FTP/FTPS. Do not fetch a whole unbounded file into the Info model.
   Release streams and temporary documents on success, error or cancellation.
2. On save verify the target still exists on the same media and re-read
   the current sidecar. Merge unrelated changes. Refuse a changed target
   row or a change to the recorded file identity. Compare the floppy serial
   when DOS supplies one. A failed close offers Discard, Cancel and Retry.
   Never silently save a stale draft against a replacement item.
3. Stream to an exclusive sibling temporary file, check writes and close,
   then replace with rollback on DOS. Preserve existing attributes, including
   a user-cleared Hidden bit. Set Hidden on first creation. If removing
   the final record leaves no other data except an optional EOF marker,
   delete the sidecar. Preserve unknown bytes, orphan rows and foreign-only
   records. On failure retain the original or report a recoverable backup.
   Notify directory views after commit. No recursive metadata updates
   for the internal temporary, backup or sidecar writes.
4. The technical note also requires file operations to carry complete
   records. Integrate with [filesystem operations](../src/fs/ops.c) at
   per-item success, including Duplicate, actual collision names, rename,
   move, delete and [Trash and Put Away](../src/fs/trash.c). Within one
   directory rename only the key. Check write permission, record size and
   conflicts before transfer. Copy destination metadata before deleting
   the source row. A filesystem rename and a sidecar update are separate
   writes. Check both locations if an I/O failure interrupts a move.
5. For whole folders distinguish the folder's parent record from internal
   sidecars. Process each sidecar once. Merge by successful child names
   when copying into existing folders. Avoid both copying a raw sidecar
   over destination records and separately replaying its rows. Never
   write back to read-only providers.

## Compatibility limits

- Replacement keeps the destination comment when the source has none.
  Conflicting records require confirmation. A successful replacement
  carries the entire source record, including foreign sections.
- Local index reads stream one record at a time. ZIP and FTP sidecars
  have a 1 MiB size limit. FTP requires an active connection and a
  visible entry in the remote listing. Archive and network operations
  do not synchronize descriptions back to those providers.
- The standalone tests use byte fixtures for Total Commander escaping.
  For an interoperability check, save the two-line example in Get Info,
  open it in Total Commander, edit it and reopen Info. Check the literal
  path, both line breaks and any foreign sections in a binary viewer.

## Acceptance plan

- Test binary fixtures for the examples, blank lines, trailing breaks,
  literal `\\n` in marked text, all terminators, quotes and mixed case,
  multiple IDs, clear-with-foreign-data, 4095/4096/4097-byte records,
  malformed input, BOMs and untouched-byte preservation. Round-trip a
  Finder-created file through Total Commander and back.
- Exercise creation, hidden and unhidden replacement, final removal,
  write protection, full disk, failed close and rename, external edits,
  two Info windows in one directory and swapped media. Verify cleanup
  and retry. Cover LFN on/off, nested merges, skip, cancellation, Trash,
  restore, and a missing versus present-but-unmatched ZIP/CD/FTP sidecar.
- Headless Info tests should cover all entry paths, tall media layouts,
  focus, Edit enablement, read-only copy, scrolling, dirty refresh,
  cancelled quit and failed-save recovery. Verify persisted bytes after
  switching windows, clicking the desktop, Ctrl+S, close and quit.
  Check that Tab, menus and alerts do not save, closing after a successful
  save does not write twice, and retry preserves edits after a failed
  focus-loss save. Check all three screen modes
  and native DOSBox with isolated hard disk and floppy fixtures.
- Preview with `make test-list`. Start with groups `filesystem finder ui
  zip network picture sound video` and add affected callers. Register any
  new tests, run `make check-test-tools` for inventory changes, build Linux,
  DOS and both galleries, run formatting and Help checks. Update Design,
  Info layout, UI contract and embedded Help with implementation. Reserve
  interactive Finder and gallery runs for an explicit request.
