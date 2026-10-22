# Build plan — DOS Finder

**Goal:** a dual-target Finder-like file manager: Linux X11 for iteration, DJGPP `FINDER.EXE` for 32-bit DPMI DOS. Implementation contract: [DESIGN.md](DESIGN.md). Step specs: [specs/](specs/).

**PR1–PR13 (Steps 1–3) are implemented.** Remaining work is PR14–PR15 (viewer/editor). Keep `make linux`, `make dos`, and `make test-fs` green.

**Bootstrap model:** pin-fetch into gitignored trees (`third_party/mgrx-1.5.1/`, `tools/djgpp/`). Do not commit MGRX or the DJGPP tarball. Pins: [TOOLCHAIN.md](TOOLCHAIN.md). Optional: drop already-downloaded tarballs in place if checksums match.

## Host packages (Debian/Ubuntu)

```
sudo apt-get install build-essential make gcc libx11-dev pkg-config \
    wget ca-certificates unzip tar bzip2 coreutils dosbox libfl2
```

`libfl2` provides `libfl.so.2` for the pinned DJGPP `ar` and `ranlib` (`make bootstrap-djgpp`). Fedora: `sudo dnf install libfl2`. `nasm` is not required. `dosbox` is required for Step 1 DOS acceptance.

## Makefile targets (eventual)

| Target | Meaning |
| --- | --- |
| `make bootstrap` | MGRX X11 only (`libmgrxX.a`) |
| `make bootstrap-djgpp` | DJGPP tarball + CWSDPMI + `libmgrx.a` |
| `make hello-linux` / `hello-dos` | Step 1 (`-DFINDER_HELLO`) |
| `make linux` / `dos` | Full app (never defines `FINDER_HELLO`) |
| `make test-fs` | Host fs tests; **no** MGRX, **no** `plat_clip.c` |
| `make run-linux` / `run-dosbox` | Run demos; DOSBox mounts `dosroot/C` as `C:` |

## Step 1 — Bootstrap (PR1–PR2)

### PR1 — Bootstrap pinned MGRX 1.5.1 and Linux X11 hello

- **Files:** `Makefile`, `.gitignore`, `scripts/{pins.txt,fetch.sh,fetch-mgrx.sh,patch-mgrx.sh,build-mgrx-x11.sh,bootstrap.sh}`, `patches/mgrx-1.5.1-makedefs.env`, `third_party/README`, `src/app/main.c` (`-DFINDER_HELLO`), `src/app/types.h`, `LICENSE`, `README.md`
- **Depends on:** none
- **Done when:** `pins.txt` has the SHA-256s from [TOOLCHAIN.md](TOOLCHAIN.md); `make bootstrap` builds `libmgrxX.a`; `make hello-linux` is 640×480 checkerboard + “DOS Finder”; GrGUI/JPEG/PNG/zlib off; bpp fallback if 4 bpp unavailable. See [specs/01-bootstrap.md](specs/01-bootstrap.md).

### PR2 — Pin DJGPP gcc 12.2 cross and CWSDPMI; DOS hello

- **Files:** `scripts/{fetch-djgpp.sh,fetch-cwsdpmi.sh,build-mgrx-djgpp.sh,run-dosbox.sh}`, `dosbox/finder.conf`, Makefile `bootstrap-djgpp` / `hello-dos` / `run-dosbox`
- **Depends on:** PR1
- **Done when:** overlay **parses** `makefile.dj2` + `stdobjs.mak` (full `DJ_O`, omit GrGUI/UTILP/`depend.dj2`); `-dumpversion` is 12.2.0; `make bootstrap-djgpp hello-dos` produces `FINDER.EXE` + `CWSDPMI.EXE`; DOSBox mounts `dosroot/C` as `C:` and shows the same hello.

## Step 2 — UI library (PR3–PR7)

Step 2 is **chrome**, not a live filesystem. Acceptance: [specs/02-ui-library.md](specs/02-ui-library.md).

### PR3 — finderui core: backbuffer, event pump, Mac patterns

- **Files:** `src/ui/{finderui.h,ui_metrics.h,ui_core.c,ui_draw.c}`, `src/res/patterns.c`, `src/app/app.c`, `src/platform/{plat.h,plat_common.c,plat_linux.c,plat_dos.c}` stubs (no clip yet), `main.c` real loop without `FINDER_HELLO`
- **Depends on:** PR1, PR2
- **Done when:** full-frame backbuffer; `GrEventWait` when idle; desktop dither; `PC8x14`; paint only black/white; `make linux` and `make dos` exist.

### PR4 — finderui Alert/Confirm dialogs

- **Files:** `src/ui/{ui_control.c,ui_dialog.c}`, dialog metrics, `plat_beep`
- **Depends on:** PR3
- **Done when:** modal stack, double-line frame, default-button ring, Esc/Enter, outside-click beep. No Progress yet.

### PR5 — System 6 menu bar and File pulldown

- **Files:** `src/ui/ui_menu.c`, `src/app/menus.c`, `src/res/glyphs.c`
- **Depends on:** PR4
- **Done when:** chrome matches `Menu.png`; item list follows Key Decision 22; disabled Print dotted; Ctrl shortcuts work while open; stubs Alert via PR4.

### PR6 — Overlapping window manager with System 6 chrome

- **Files:** `src/ui/{ui_window.c,ui_scroll.c}`, optional `ui_cursor.c`
- **Depends on:** PR4
- **Done when:** striped vs inactive title, close, grow, thumb formula, dummy content; 9th folder / 17th window Alert “Too many windows to open.”

### PR7 — Desktop icon layer

- **Files:** `src/ui/ui_icon.c`, `src/res/icons.c`, `src/app/desktop.c`
- **Depends on:** PR3
- **Done when:** original 32×32 icons, right-column layout, invert-on-select; visual match to `Desktop.png`; DF monogram in the menu bar (PR5). **Step 2 acceptance = PR4–PR7 plus dummy folder window (PR6).** View menu lists by Icon (checked); list-sort items may stay disabled until PR9.

## Step 3 — File management (PR8–PR13)

Live `FolderModel`, list view, keyboard walking. Acceptance: [specs/03-file-management.md](specs/03-file-management.md).

### PR8 — FolderModel and icon-view folder windows

- **Files:** `src/fs/{fs.h,volume.c,folder.c,path.c}`, live `plat_*`, `dosroot/C/{WELCOME.TXT,SYSTOOLS/}`, `tests/fs_test.c` listing/sandbox tests
- **Depends on:** PR6, PR7
- **Done when:** opening a disk/folder lists a real directory; info strip; 512-entry cap; 8-folder cap; `plat_init` realpath sandbox.

### PR9 — Folder list view

- **Files:** list drawing, column headers, View menu, `FolderModel.view/sort/sort_dir`, 16×16 list icons
- **Depends on:** PR8, PR5
- **Done when:** per-window list view Name/Size/Kind/Date; header click sorts; default still icon view; no list-view marquee.

### PR10 — Keyboard icon walking

- **Files:** desktop + folder key path
- **Depends on:** PR7, PR8, PR9
- **Done when:** arrows move selection (Shift extends) on desktop and front folder (icon and list); Enter/Ctrl+O opens; Esc clears; no type-to-select; editor still owns document keys.

### PR11 — Selection, New Folder, Open selected

- **Files:** folder view events, `src/fs/ops.c` (`mkdir` only), menu enablement
- **Depends on:** PR8, PR5, PR9
- **Done when:** click / shift-click / marquee (icon view); Ctrl+N `NEWFOLDR`; **Open selected folder/volume only** (documents Alert until PR14).

### PR12 — Recursive copy, move, delete with progress and icon drag

- **Files:** `src/fs/{ops.c,progress.c,error.c}`, Progress UI, `UI_TRACK_DRAG_ICON`, `make test-fs` full ops
- **Depends on:** PR11, PR4
- **Done when:** determinate progress, working Cancel, overwrite Confirm, drag drop-targets, `test-fs` passes. Copy To… may wait for PR13.

### PR13 — SFGetFile / SFPutFile homage dialogs

- **Files:** `UiFilePicker`; directory-parent button (click = `..`); Drive cycle; Eject disabled
- **Depends on:** PR8, PR4, PR6
- **Done when:** Open with no selection uses the dialog; Copy To…/Move To… choose-folder mode. **Step 3 complete.**

## Step 4 — Viewer/editor (PR14–PR15)

Acceptance: [specs/04-file-viewer-editor.md](specs/04-file-viewer-editor.md).

### PR14 — In-process text viewer

- **Files:** `src/editor/{editor.h,editor.c,buffer.c,fileio.c}` (read-only), original `WELCOME.TXT`
- **Depends on:** PR6, PR13
- **Done when:** 440×280 document window, wrap off, mouse caret/selection, CRLF load, binary sniff, 8-bit encoding, File+Edit menu bar.

### PR15 — Editor typing/save and About DOS Finder

- **Files:** editor keys + `plat_clip.c`, Save/Save As/Revert/dirty Confirm, `src/app/about.c`
- **Depends on:** PR14
- **Done when:** typing, clipboard, always-CRLF save; About with real memory stats, no Apple marks; credits TBD. Tag `v1`.

## Follow-ups (not v1)

### PR16 — Live desktop (done)

- **Title:** Live volumes plus `DESKTOP` folder
- **Files:** `src/app/desktop.c`, `src/app/app.c`, `src/fs/{path,folder,ops}.c`, `src/platform/plat_*.c`
- **Done when:** every present volume (including A:/B: if listed, never probed); `DESKTOP` next to `FINDER.EXE`; empty-desktop drop; first-run `WELCOME.TXT` seed; `make test-fs` covers path/seed/list.

Remaining: Chicago-like original `.fnt`; real Trash directory; ancestor path popup; Yes-to-all; type-to-select; Tab among windows; run EXE with Confirm. Optional VESA 800×600 / 1024×768 is implemented. I-beam / custom cursors are implemented. XOR-outline window drag is implemented.
