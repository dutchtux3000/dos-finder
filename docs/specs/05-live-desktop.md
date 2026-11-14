# Live desktop — volumes plus a Desktop folder

Post-v1. Contract: [DESIGN.md](../DESIGN.md) KD 21 (amended) and KD 29. Backlog item in [TODO.md](../../TODO.md).

## Goal

Replace hardcoded desktop icons with:

1. An icon for **every present volume** (`A`–`Z` if listed): hard disk, floppy, or CD-ROM.
2. Files and folders from a `DESKTOP` directory next to `FINDER.EXE`.
3. The Trash icon stays pinned at the bottom of the column. It shows paper in the can while any Trash folder has something in it, and the empty can when every Trash folder is empty. Each connected hard disk gets a real TRASH folder at its root when an item is first moved there. Startup does not create an empty Trash folder.

## Volumes

- DOS: BIOS equipment word (INT 11h) for floppy count — show `A:` if the machine has a floppy, `B:` only if it has two. MSCDEX `INT 2Fh AX=1500h` / `_is_cdrom_drive` for CD-ROM letters. Then `getmntent` for other letters. Startup and the desktop scan do not probe floppy or CD media (`_dos_getdiskfree` / `FA_LABEL` skipped for A, B, and CD-ROM). A listing that succeeds reads total space, free space, and any volume label and stores them on the volume. A later open reads them again. A failed listing of the drive clears them.
- Linux: subdirectories of `dosroot/` named `A`…`Z`. `A:` and `B:` use the floppy icon. A file `dosroot/D.CD` (same folder as `D.VOL`) marks `D:` as a CD-ROM. Other letters use the hard-disk icon. The scan does not apply a floppy or CD `.VOL` sidecar or `statvfs` size; the open that lists the drive does.
- Labels come from the drive’s volume name. Caption is `C: (MS-DOS)` when the label is `MS-DOS`; unlabeled disks show `C:` only. Linux sandbox: `dosroot/C.VOL` (first line, 11 chars); `plat_init` seeds `C.VOL` with `MS-DOS` if missing. DOS: `findfirst` `FA_LABEL`. A floppy or CD-ROM stays `A:` / `D:` with blank sizes until that open. The desktop caption is then `A: (LABEL)` when the disc has a label.
- Volume icons are **open-only**. Copy / Move / Delete / Duplicate of a disk Alerts and refuses (must not recurse `C:/`).

## `DESKTOP` folder

- Path: `<install-dir>/DESKTOP`.
- DOS install dir: directory of `FINDER.EXE` (`argv[0]` / `_fixpath`).
- Linux install dir: always `C:/` (sandbox; never `bin/` next to `finder-linux`).
- Create the directory if missing. On **first create only**, copy sibling `WELCOME.TXT` into it if that file exists. Do not re-seed after the user deletes it. Do not seed System Tools.
- Desktop file labels are directory-entry names (`WELCOME.TXT`).
- The `DESKTOP` directory itself is not an icon on the desktop; opening volume `C:` still lists it as a normal folder.

## Layout

Right column: volumes (letter order), then `DESKTOP` items (folders first, then name). Trash pinned at `y = UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4`. Overflow wraps to a column on the left. Cap `UI_MAX_DESK_ICONS` including Trash (omit extra files first). Positions are not saved.

## Drop

Empty desktop (below the menu bar, not on a window or icon) is `UI_DROP_DESKTOP`: copy or move into `DESKTOP` using KD 21 move-vs-copy. Sources already in `DESKTOP` cancel (no reposition). Desktop **file** icons are not drop targets. Rebuild the icon list after file ops (`app_refresh_folders`).

## Commands with the desktop focused

- New Folder → prompt, then that folder in `DESKTOP`.
- Duplicate / Open / Get Info → selected desktop file or folder (not volumes for Duplicate).
- Delete asks, then moves a desktop file into that hard disk's Trash. A drop on Trash does the same. Shift+Delete asks, then deletes that file and does not move it to the Trash.

## Tests

`make test-fs`: install dir `C:/`, `fs_desktop_path` is `C:/DESKTOP`, first `fs_ensure_desktop` seeds `WELCOME.TXT`, second call after delete does not re-seed, `fs_list_dir` sees desktop files, volume `A` appears if `dosroot/A` exists.

## Acceptance

- [ ] Every present volume is a disk icon; extra `dosroot/E` shows as `E:`; `dosroot/A` shows as `A:` without a floppy probe.
- [ ] First run creates `C:/DESKTOP` and copies `WELCOME.TXT` there. No pinned System Tools / Welcome! shortcut.
- [ ] Drop onto empty desktop copies or moves into `DESKTOP`; the icon appears after refresh.
- [ ] Delete / move of a desktop file updates `DESKTOP` and the icon list.
- [ ] Selecting a volume icon and Delete does not delete that drive.
- [ ] New Folder with the desktop focused asks for a name and creates that folder in `DESKTOP`.
- [x] The Trash icon stays pinned. It shows paper in the can while any Trash folder has something in it. Each connected hard disk gets a TRASH folder at its root when an item is moved there, and a drop moves into the folder on that same disk. Startup does not create an empty Trash folder.
