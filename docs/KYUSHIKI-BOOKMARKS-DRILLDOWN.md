# Kyushiki bookmarks editor

This describes the Bookmarks window and its
browser commands. See the [current browser](ui/kyushiki.md), [window ownership](APPS.md)
and [UI contract](UI-AGENT-CONTRACT.md).

## 1. Bookmarks window

Choose **Bookmarks > Bookmarks** to open or raise one window owned by
Kyushiki. WRP and PRP Levels 1 and 2 share the same ordered list. The first
row has the highest priority. Every row can be opened from this window.

```text
+[-]====================== Bookmarks =========================+
| (Add) (Remove) (Edit)                               (↑) (↓) |
|-------------------------------------------------------------|
| Name                 | URL                              | ^ |
|----------------------|----------------------------------|---|
| DOS Finder           | https://example.org/finder/      |   |
| FreeDOS              | https://www.freedos.org/         | # |
| Manuals              | https://example.org/docs/        |   |
| Search               | https://example.org/search       |   |
| News                 | https://example.org/news/        |   |
| Reference            | https://example.org/ref/         |   |
|                      |                                  | v |
+-------------------------------------------------------------+
```

Initial frame **520 × 249 px**, centered in the desktop work area on
first open. Use standard movable, titled chrome with close and zoom boxes.
Drag the lower-right corner to resize down to 320 × 137 px (five rows).
Scale both columns with the viewport. Keep the selection visible on
height changes and clamp scrolling when more rows fit. Keep the
window nonmodal so the user can return to the page. Raising an existing
editor preserves its selection and scroll position. Closing the browser
closes its children. Closing Bookmarks alone leaves the session running.

- Use the address bar's 20 px toolbar and double rule. Inset the two
  button groups 4 px from the frame, with 4 px between buttons.
  Add, Remove and Edit sit on the left in PC6x8, 12 px high and
  34, 52 and 40 px wide. On the right, Up and Down use the Settings
  pin-order arrows in 23 × 15 px glyph buttons above the scrollbar edge.
- At opening size the frame encloses a 518 × 208 px list. The fixed 16 px
  headings span the width. Below them, reserve 16 px for the vertical
  scrollbar. The other 502 px hold 12 rows of 16 px each. Split Name and URL at
  204 px. Use the same rectangles for drawing, hit testing and reveal.
- Match [folder List view](../src/shell/folder_view.c) with
  `ui_draw_list_heading`, a vertical column rule, PC6x8 row text inset
  4 px and full-width selection inversion up to the scrollbar. Use text
  alone in both cells. Clip each cell independently and show an ellipsis
  on overflow. Edit exposes both complete values. Headings are static
  without sort marks so the visible order always matches menu priority.
- Always draw the scrollbar. When everything fits, show the white track
  without a thumb. Arrows step one row and repeat after 250 ms at 50 ms
  intervals. Track clicks page one less than the visible row count. Respect live scrolling for thumb
  drags and the wheel preference for three-row scrolling over the list.
- On first open select and focus the first row. With no entries show
  **No bookmarks** in the body as nonselectable text and focus Add.
  A single click selects one row across either column. Blank space leaves
  selection unchanged. Double-click or Return on a row opens its URL.

## 2. Editing and priority

| Header action | Available when | Result after a successful save |
| --- | --- | --- |
| Add | The list is writable | Open a blank form. Append and reveal the new row. |
| Remove | A row is selected | Confirm removal by name. Select the next row or the preceding one at the end. |
| Edit | A row is selected | Open the populated form. Replace the row in place. |
| Up | Selection is below the first row | Swap with the previous row. Follow the moved bookmark. |
| Down | Selection is above the last row | Swap with the next row. Follow the moved bookmark. |

All mutations require a successfully loaded list. Stipple disabled controls,
skip them in the focus chain and ignore activation. Commit buttons on release
inside. Keep the moved row visible. Keep focus on Up or Down for repeated
moves until disabled, then return to the list. After Add, Edit or Remove
focus the resulting row, or Add if empty. Cancel restores the invoking
control and selection. There is no final Apply step on close.

For example, moving **Reference** up once in the sketch puts it fifth.
**News** remains accessible in the editor and drops out of the menu. Removing
**Reference** brings **News** back. The change survives a restart.

### Add bookmark and Edit bookmark

Use one owned modal form with the appropriate title, centered over the
caller and clamped below the menu bar. A 432 × 136 px titled
frame fits both single-line fields and the footer at 640 × 480.

```text
+================= Add bookmark =================+
| Name  [FreeDOS                                ] |
| URL   [https://www.freedos.org/               ] |
|                          (( Save )) ( Cancel ) |
+------------------------------------------------+
```

Focus Name initially and select any prefilled name. Use shared scrolling
text fields with normal selection, clipboard, undo, redo and caret behavior.
Trim outer whitespace. Require a name and a complete HTTP or HTTPS URL with
a host. Preserve path, query, escapes and fragment exactly. Reject control
characters, embedded credentials and overlong input without truncation.
The limits are 255 bytes for Name and 479 for URL, matching the PRP
title and common address buffers. Allow duplicate names and URLs. Identify
the chosen row by position even when labels match.

Save validates both fields. On error explain the problem and focus the
invalid field without losing either value. Cancel or Esc discards the draft.
Remove uses the standard confirmation with Cancel on the left and Remove
on the right. Esc cancels it.

### Keyboard and focus

| Focus | Keys and behavior |
| --- | --- |
| Manager | Tab and Shift+Tab wrap through Add, Remove, Edit, Up, Down and the populated list in visual order. Return or Space activates a focused button. Esc, Ctrl+W or the close box closes the manager. |
| List | Up/Down move selection only. Home/End and Page Up/Page Down select and reveal a row. Return opens it. Delete asks to remove it. Use the header buttons to change priority. |
| Form | Tab and Shift+Tab wrap through Name, URL, Save, Cancel. Return in either field invokes Save. Return or Space on a button activates it. Esc cancels. |

The focused child owns input. Keep browser shortcuts and remote keystrokes
out of the form. Route Edit commands to the active field. Preserve Help
overlay routing and restore focus to the caller on dismissal.

## 3. Browser commands

Place **Bookmarks** between **Navigate** and **Options**. With the example
list above, the menu reads as follows.

```text
DF  File  Edit  Navigate  Bookmarks  Options  Window  Help
                          +-----------------+
                          | Add as bookmark |
                          | Bookmarks       |
                          |-----------------|
                          | DOS Finder      |
                          | FreeDOS         |
                          | Manuals         |
                          | Search          |
                          | News            |
                          +-----------------+
```

Show the first five saved names in order, fewer for short lists. Omit the
separator when empty. Shorten long menu labels to 31 bytes with a middle ellipsis without changing the saved
name. Refresh the labels and destinations together after each successful
mutation. Keep the browser bar when the manager is front. File > Close
targets the front window.

- Place the **star** between Refresh and Address. Fill it for an exact match
  anywhere in the saved list. Otherwise show the outline. Match the
  23 × 15 px navigation buttons and 4 px gaps. Reclaim 27 px from Address,
  leaving 111 px at the 320 px minimum width. Include it in Tab order.
  Keep the PRP tab **+** exclusively for new pages.
- A filled star asks before removing the first exact URL match. Cancel
  leaves the list unchanged. A remaining match keeps the star filled.
- The outlined star and **Add as bookmark** (Ctrl+D) invoke the same form. Capture the
  displayed page's complete destination at invocation, after redirects.
  Use the active PRP page title when present, otherwise the URL as the
  suggested name. Leave Name empty if the fallback exceeds its limit.
  Ignore unsubmitted address edits, proxy image links and background tabs.
  Disable both commands without a usable destination, including clipped PRP
  URLs. Manual Add remains available offline.
- Choosing a menu name or opening a list row uses the browser's normal Go
  path in the current WRP view or selected PRP tab. Bring the browser
  forward and leave the manager open behind it. Respect Go's busy state
  and existing error handling. A failed navigation leaves bookmarks intact.
  Never switch protocols, change servers or create a tab implicitly.

## 4. Separate file and failure handling

File location **`APPDATA/KYUSHIKI.APP/BOOKMARK.INI`**, alongside
`SETTINGS.INI`. The singular basename fits DOS 8.3. Keep the list independent
of settings, page cache, session and server. Store only Name and URL in
plain text. Warn in Help that saved URLs may include private query values.

```ini
[Bookmark1]
Name=DOS Finder
URL=https://example.org/finder/

[Bookmark2]
Name=FreeDOS
URL=https://www.freedos.org/
```

Read sequential sections in file order. Write consecutive numbers starting
at one after every change. An empty file represents zero entries. Preserve
equals signs inside URL values. Use the host app data directory and
[shared INI API](../src/fs/ini.h) with native paths, CRLF and sibling
`BOOKMARK.BAK`. Try the backup only when the primary is missing. Only when
both files are missing, save these three bookmarks in one transaction
in the following order.

| Name | URL |
| --- | --- |
| GitHub - dutchtux3000/dos-finder | `https://github.com/dutchtux3000/dos-finder` |
| Github - Page Render Protocol | `https://github.com/dutchtux3000/prp` |
| Github - Web Rendering Proxy | `https://github.com/tenox7/wrp` |

An existing empty file stays empty. A malformed section, duplicate key, missing
field, invalid line, allocation failure or read error must never cause a
partial list to overwrite the file. Show the error, block changes and
retry loading on the next manager open.

Build a candidate change and publish it only after `ini_save` succeeds.
On failure preserve the last committed rows, menu and selection. Keep the
draft available for correction or retry. For a failed move or removal,
return to the unchanged manager after the alert. Log timing and file errors
only through Finder diagnostics. Omit names and URLs.

## 5. Implementation and acceptance checks

Keep the model, editor and commands in the existing Kyushiki bundle.
Use the shell's bound-window path and release list storage with the browser.
Reuse toolkit controls and expose any missing private host imports for DOS.
Check both [menu construction](../src/apps/kyushiki/menu.c) and
[menu synchronization](../src/apps/kyushiki/kyushiki.c). The new bar uses
all eight `UI_MAX_MENUS` slots. Verify title and clock clearance at 640 px.
Show both star glyphs in the gallery. Update the browser spec, app
inventory and linked Help topics with the implementation.

- Exercise 0, 1, 5, 6, 12 and 13 rows. Check both priority boundaries,
  crossing fifth place, removal of first, last and only rows, duplicate
  labels, clipping, scroll reveal, restart and protocol changes.
- Test both add paths, manual entry, redirects, inactive tabs, long titles,
  clipped addresses, busy navigation and failed loads. Check the URL byte
  limit and one beyond it, query values containing equals signs, malformed
  files, backup recovery, failed writes and successful retry.
- Check keyboard and pointer operation, focus return, field editing,
  confirmation cancellation, scrollbar repeat and both thumb policies.
  Verify light and dark modes, the minimum browser with tabs and Find,
  640 × 480 and larger modes. Close the parent with the manager open and
  verify cleanup and bundle unload.
- Extend portable tests and native DJGPP bundle tests with local fixtures.
  Run `make linux`, `make dos`, `make uitest`, `make uitest-dos`,
  `make test-group GROUP=kyushiki`, `make test-report`, `make test-help`
  and `make test-help-ui`. Include affected shared-control groups and the
  repository formatting check. Keep interactive Finder and gallery runs
  opt-in.
