# Step 3 — File management

Real file manager: open folder/drive, create folders, copy/move/delete one or many, progress with working Cancel.

Contract: [DESIGN.md](../DESIGN.md) § File manager. PRs: [BUILD-PLAN.md](../BUILD-PLAN.md) **PR8–PR13**. Drag/chrome/list view/keyboard: [UI-SPEC.md](../UI-SPEC.md).

## Volumes

- DOS: BIOS floppy count for `A:` / `B:` (no media probe); MSCDEX for CD-ROM letters; `getmntent` for other `C`–`Z`. Desktop caption is the volume label (`C: (MS-DOS)`).
- Linux: subdirectories of `dosroot/` named `A`…`Z` that exist. **`dosroot/C` is DOS `C:\`.**
- `plat_init` `realpath`s the sandbox **once**. Every later path must remain a prefix of that root. No `$HOME`. Reject `..` and escaping symlinks (`FS_ERR_SANDBOX`).

## Folder windows

Live `FolderModel` (max 2048 entries, 16 open folder windows). Default **icon view** on `UI_ICON_GRID_*`. **List view** (PR9) is per-window: columns Name (16×16 + label), Size, Kind (`Folder`/`Text`/`Application`/`Picture`/`Document`), Date `MM/DD/YYYY`; header click sorts; Shift-click is a **range** and Ctrl-click toggles one row; no list-view marquee. Info strip: `n items    xK in disk    yK available`. One window per path (raise if already open).

Selection: click (single), Shift-click (range from the anchor in icon and list view), Ctrl-click (toggle one item), Ctrl+Shift-click (add the range), marquee on empty icon-view content and on the empty desktop (Shift or Ctrl adds). Double-click: folder/volume opens; documents wait for Step 4 (PR9 Alerts “Not a folder” until PR12).

Open in PR11: **selected folder/volume only**. Empty selection: Alert “Select a folder to open.” SFGetFile is **PR13**.

## Keyboard walking (PR10)

Arrows move the **selection** (inverted icon or list row) on the desktop or the frontmost folder. Shift+arrows extend (icon: union in that direction; list: range). Enter / Ctrl+O opens. Esc **clears selection**. Type-to-select skipped. Tab among windows skipped. Editor owns keys when a document is frontmost. See [DESIGN.md](../DESIGN.md) § Keyboard icon walking.

17th folder window: Alert **“Too many windows to open.”** and refuse.

## Naming (8.3 only)

- **New Folder:** prompt for an 8.3 name, prefilled with `NEWFOLDR`, then `mkdir` that name. Cancel or empty creates nothing. Existing name Alerts; no `NEWFOLD1` substitute. Display = directory entry. Select the new icon. Duplicate’s temporary directory still uses `NEWFOLDR`… and does not ask.
- **Duplicate:** `NAME.EXT` → `NAME.001`…`999` (replace extension; directories included). Collision loop. Not `COPYOF~1`.
- **Rename:** File → Rename… (F2). Exactly one selected file or folder. Prompt with 8.3 field pre-filled (selected). Cancel left, Rename default right. Same name is a no-op. Dest exists → Alert, no overwrite. Invalid 8.3 → beep, stay in the prompt. Not volumes, Trash, or the Desktop folder. Open folder/document windows whose path is the source (or under it) are retargeted.
- **Refresh:** View → Refresh (F5 or Ctrl+R). Reloads the front folder window, whatever path it shows, or the desktop when the desktop is front. Names that are still there stay selected. On DOS, when `Z:\RESCAN.COM` or `Z:\SYSTEM\RESCAN.COM` exists, Refresh runs that program for the window's drive and sends its output to NUL before the reload. Copy, Move, and Delete do not.

## Copy / move / delete

Primary UI: **icon drag-and-drop** (Key Decision 21) plus File → Copy To… / Move To… / Delete….

| Op | Rule |
| --- | --- |
| Copy | Drag onto folder/volume/folder icon, or Copy To… (choose-folder picker, PR13) |
| Move | `rename` same volume; else copy+delete. Unmodified drag: move same letter, copy across |
| Delete | Asks, then moves a hard-disk file or folder into that disk's Trash. A zip entry, a floppy, and a CD-ROM are deleted after confirm. Shift+Delete asks, then deletes the selection. A hard-disk file or folder is removed and is not moved to the Trash. |
| Trash drop | Asks, then moves the item into the Trash folder at the root of that same hard disk. The folder is created on that move. Startup does not create an empty Trash folder. A name already there is kept under another name. A floppy or CD-ROM is refused. A file inside a zip is deleted after confirm. |
| Put Away | File → Put Away (Ctrl+Y), only in a Trash window. Moves the selection back to the recorded folder on that disk. |
| Empty Trash | Special → Empty Trash. Asks, then deletes the contents of every hard disk's Trash folder. Each folder stays. |

**Prescan** includes directories; create empty dirs; detect copy-into-self.

**Progress:** determinate bar (bytes, or counts if only empty dirs). Pump **`GrEventRead` + `GrEventCheck`** only. Cancel: leave completed dest; unlink partial current file; do **not** delete unmoved sources. Overwrite Confirm per name; Esc aborts the **whole** op. No “Yes to all”.

`ops.c` uses POSIX `open`/`read`/`write`/`rename`/`unlink`/… Copy buffer 32 KiB static.

## Errors

Map `errno` to Alert copy ([DESIGN.md](../DESIGN.md) error table). Do not spawn `.EXE`/`.COM`/`.BAT`.

## Tests

`make test-fs`: `tests/fs_test.c` + `src/fs/*.c` + `plat_linux.c` + `plat_common.c` — **no** MGRX, **no** `plat_clip.c`. Must reject `dosroot/C/../../etc/passwd`. Empty-dir copy covered.

## Acceptance (live `FolderModel`)

- [ ] Double-click System Tools / volume lists **real** `dosroot/C` (Linux) = DOS `C:\` under DOSBox.
- [ ] New Folder asks for a name, creates that folder, and it survives refresh.
- [ ] Rename… (one item): prompt, 8.3, dest-exists Alert, folder window path retarget.
- [ ] List view: Name/Size/Kind/Date, header sort, per-window mode, View menu.
- [ ] Keyboard icon walking: arrows, Shift-extend, Enter opens, Esc clears; no type-to-select.
- [ ] Multi-select; drag-and-drop (4 px, move-vs-copy); Copy To… / Move To…; Delete; Progress with working Cancel.
- [ ] Overwrite Confirm; Esc aborts the whole op; errors via Alert.
- [ ] Linux `../../` fails closed; `make test-fs` passes.
