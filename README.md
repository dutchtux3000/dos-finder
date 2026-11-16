# DOS Finder

A 32-bit DPMI DOS graphical file manager that looks like classic Macintosh
System 6/7 Finder. Start with `FINDER.EXE`, the launcher for `FINDUI.EXE` (DJGPP + CWSDPMI). Linux X11
is a development host, not the product.

Language: GNU C11 (`-std=gnu11`). Graphics: [MGRX 1.5.1](https://www.fgrim.com/mgrx/) (no
GrGUI, no JPEG/PNG/zlib). Dual target: Linux X11 for iteration, DJGPP for DOS.

## Status

**Steps 1–3** are implemented: Finder chrome plus a live file manager
(open disks/folders, New Folder, copy/move/delete with progress, list
view, keyboard walking). The in-window text editor is Step 4.

## Build (Linux x86_64)

Host packages (Debian/Ubuntu-class):

```
sudo apt-get install build-essential make gcc libx11-dev pkg-config \
    wget ca-certificates unzip tar bzip2 coreutils dosbox libfl2
```

`libfl2` provides `libfl.so.2`. The pinned DJGPP `ar` and `ranlib` need it. `make bootstrap-djgpp` checks for the library and stops with install instructions if it is missing. On Fedora: `sudo dnf install libfl2`.

```
make bootstrap          # fetch/verify MGRX 1.5.1, build libmgrxX.a
make linux              # bin/finder-linux  (Finder chrome)
make run-linux
make run-linux ARGS='--800x600'   # optional VESA sizes; default 640x480
make run-linux ARGS='--1024x768'

make bootstrap-djgpp    # DJGPP gcc 12.2 + CWSDPMI + libmgrx.a
make dos                # bin/FINDER.EXE, bin/FINDUI.EXE, and bin/INSTALL.EXE
make release            # build/finder-<FINDER_VERSION>.zip, builds DOS first
make run-dosbox         # mounts dosroot/C as C:\
                        # copies INSTALL.EXE next to FINDER.EXE
make install            # bin/install-linux
make install-dos        # bin/INSTALL.EXE
make test-install       # install rules and wizard events, no graphics
make run-dosbox ARGS='--800x600'
                        # uses dosbox on PATH, else Flatpak
                        # DOSBox Staging or DOSBox-X

make test-fs                   # sandbox + copy/mkdir/delete tests
make test-zip-lfn              # native DOS LFN extraction; Flatpak DOSBox-X, no Finder UI
make test-volume-dos           # native DOS CD labels + MSCDEX fallback, headless DOSBox-X
make uitest                    # bin/ui-gallery — call each UI piece
make run-uitest
make run-uitest ARGS='--800x600'
make uitest-dos                # bin/UITEST.EXE, the same gallery for DOS
make test-gallery              # gallery geometry and interactions, no graphics
```

The gallery's **Windows** menu opens **Controls** (one example per control,
including buttons, pulldown, text field, slider, swatches, selection list,
stepper, scrollbars, and progress bar), **Widgets** (all icons in both sizes,
glyphs, labels, and fills), **Cursors** (select a pointer for the preview area),
and **Fonts** (the three fonts Finder uses plus four built-in alternatives).
Scroll the font viewer for samples, dimensions, and hexadecimal glyph maps;
empty character slots are not provided by that font. No font files are needed
on either Linux or DOS.

`INSTALL.EXE` is its own program. It opens a three-page wizard: a scrolling License, Location, and Finished. License uses Next; Back returns from Location to License without copying. Location asks which hard disk to use, then Install copies `FINDER.EXE`, `FINDUI.EXE`, `CWSDPMI.EXE`, and `WELCOME.TXT` when that file sits beside the installer into a folder on that hard disk. The folder name starts as `FINDER`. The user can change it; the name has to be 8.3, and an empty or invalid name does not copy. `FINDER.INI` and `DESKTOP` stay behind so the installed copy creates its own. If that folder already contains `FINDER.EXE`, Install asks before replacing it. Cancel asks for confirmation before quitting the wizard. No returns to the current page and keeps the destination choice; Yes quits. The copy progress dialog is shown while the files are written. After a successful install, Finished shows the destination and the command that starts that copy. Done exits to the text screen, which also shows the command, such as `D:\FINDER\FINDER`. On Linux, `install-linux` reads those files from sandbox `C:` (`dosroot/C`). `make run-dosbox` still starts Finder; run `INSTALL` at the DOS prompt to copy onto another hard disk.

Default video is 640×480. **DF → Settings…** lists the graphics modes the
machine has and saves the choice in `FINDER.INI` next to the program
(`C:\FINDER.INI`; on Linux, `dosroot/C/FINDER.INI`). Resolution is each
reported size of at least 640×480. Colors is the depths that size has
(16 colors, 256 colors, 16-bit, or 32-bit). On Linux the sizes stay
640×480, 800×600, and 1024×768. `--800x600` / `--1024x768` (DOS also
accepts `/800` / `/1024`) and `FINDER_RES` override the saved size for
that session and do not add a row. If a saved or requested mode fails
at startup, Finder uses 640×480.

The Screen page also has a **Screensaver** checkbox, off by default, and
a timeout of 1–60 minutes (default 15). Click or Tab into the number field to type minutes; Up/Down or the
minus/plus buttons adjust the value. OK or Apply saves `saver` and `savermin` in
`FINDER.INI`. When enabled, idle time blanks the screen and hides the
pointer. A key, mouse button, or mouse move restores the desktop and is
consumed. Drags and open menus keep the screen awake.

Start Finder or the installer with `--log` (DOS also accepts `/log`) to
write `FINDER.LOG` or `INSTALL.LOG` beside the program for this run.
The switch ignores case. Each logged start replaces the previous file;
a start without the switch writes no log. Linux uses the simulated install
directory, `dosroot/C`, and also sends log lines to stderr. The log includes
startup and file operation timings, including zip extraction, copy, move,
and delete. Compression and extraction include both overall and file-processing
times, with individual archive entry timings (including temporary extractions
during compression). Drive enumeration, kind, space, label, media, and eject calls
are recorded before the query. `--help` exits without opening a log.

Start Finder with `--debug-redraw` to flash merged repaint regions for
200 ms (magenta for partial updates, red for full updates). A bottom-left
panel shows frame/rectangle counts, screen coverage, paint/copy times,
and the full-redraw reason. Press F12 in this mode to force a full repaint.
For Linux: `make run-linux ARGS='--debug-redraw'`. The overlay never writes
to the application backbuffer or invalidates the screen. Clock copies,
hardware cursors, and drag outlines are outside the frame measurements.

Start Finder with `--perf` (DOS also accepts `/perf`) to show task timings
in that same bottom-left panel. F11 turns the meter on and off, including
during a dialog or a file operation. The panel reports paint and screen-copy
time, picture drawing inside that paint, player ticks, input dispatch, and
the last folder listing, file operation, and search. Each line is the latest
sample. Peaks last until the meter is turned off. The switch is not saved.
The meter draws no borders, and `--debug-redraw` can be on at the same time.

Checksums live in `scripts/pins.txt`. Fetch refuses a mismatch.

`i586-pc-msdosdjgpp-gcc -dumpversion` after bootstrap-djgpp must be `12.2.0`.

## Documentation

- [docs/README.md](docs/README.md) — map and reading order
- [docs/DESIGN.md](docs/DESIGN.md) — implementation contract
- [docs/BUILD-PLAN.md](docs/BUILD-PLAN.md) — PR1–PR15
- [docs/TOOLCHAIN.md](docs/TOOLCHAIN.md) — pins and overlay rule
- [docs/references/ui/](docs/references/ui/) — visual spec (homage; not Apple art)

## Long filenames

Select a floppy or hard-disk icon and press F2 (File → Rename) to change its volume label. Labels allow 1–11 characters with internal spaces and are stored uppercase. CD-ROM labels are read-only. The drive letter and file paths stay the same.

Finder uses long names when the destination DOS volume supports DJGPP's LFN API (for example, Windows 9x DOS or DOSLFN on MS-DOS/FreeDOS). Without that support, New Folder, Rename, and Save keep 8.3 rules. The Linux sandbox supports long names. Name fields scroll within their existing dialogs; file operations retain complete names up to the volume and 259-character path limits. DOS names use the active code page. Duplicate preserves the stem and extension (`Read me (1).txt`) with LFN, and uses `NAME.001` otherwise. Program filenames and the installer folder field remain 8.3. ZIP Extract checks names before writing. When names cannot fit the destination, it asks whether to rename them and continue; Cancel writes nothing. Renamed entries get unique names while preserving their folder relationships. Dragging ZIP entries out uses the same confirmation for the entire selection, and keeps the original archive unchanged.

`make release` uses Python 3 and its standard-library ZIP support. It reads
`FINDER_VERSION` from `src/app/types.h` and writes
`build/finder-1.0.0.zip` for version 1.0.0. The archive contains only
`FINDER.EXE`, `FINDUI.EXE`, `INSTALL.EXE`, `CWSDPMI.EXE`, `WELCOME.TXT`, and
`LICENSE` at its root.
Extract the archive into one directory on the DOS machine, then run
`INSTALL` to install onto a hard disk, or `FINDER` to run directly.
Finder creates its own `FINDER.INI` and `DESKTOP` there. Missing runtime
files stop packaging. `make clean` removes the release ZIPs.

On DOS, opening an EXE, COM, or BAT asks before running it. BAT also offers
Edit. Finder unloads its interface and buffers, runs the program in its own
folder, and waits for a fresh key before restoring folder, saved document,
and picture windows. A small launcher remains resident. `FINDER.EXE`
starts the separate `FINDUI.EXE` beside it; always run `FINDER.EXE`.
Startup needs writable temporary space for return state (TEMP, TMP,
install directory, C:/TEMP, or C:/). See [Open help](assets/help/open.md)
for saved-state limits. Linux supports BAT editing only.

## License

MIT for DOS Finder source. See [LICENSE](LICENSE). The About window
has a License and Attribution button that shows that file from inside
the program.
Third-party libraries keep their own licenses: MGRX (LGPL) and CWSDPMI (GPL)
must be named in the shipped About box and README. Linux MIDI is synthesized
with [Nuked OPL3](https://github.com/nukeykt/Nuked-OPL3) v1.8 by Nuke.YKT
(LGPL-2.1), named here next to MGRX. The notice is
`third_party/nuked-opl3/LICENSE`.
MPEG Layer III is decoded with [minimp3](https://github.com/lieff/minimp3)
by Lieff (CC0). The notice is `third_party/minimp3/LICENSE`. MIDI instruments
come from an original General MIDI two-operator bank in `third_party/gm`
(CC0). The notice is `third_party/gm/LICENSE`. BMP, JPEG, PNG, GIF, TGA, and Softimage PIC (`.PIC`) pictures are decoded with
[stb_image](https://github.com/nothings/stb) v2.30 by Sean Barrett and
contributors (public domain or MIT). The notice is in
`third_party/stb/stb_image.h`. PCX and Kodak Photo CD base (`.PCD`, 768×512, turned upright from the orientation byte) are decoded by DOS Finder. TIFF (`.TIF` and `.TIFF`) is the first image, drawn upright, decoded with [libtiff](https://libtiff.gitlab.io/libtiff/) 4.7.2 by Sam Leffler and Silicon Graphics. The notice is `third_party/libtiff/LICENSE.md`. Zip archives
are read and written with [kuba--/zip](https://github.com/kuba--/zip)
v0.3.15 (MIT), which includes miniz 3.1.2 by Rich Geldreich (public domain).
The notices are in `third_party/zip/LICENSE.txt` and `third_party/zip/miniz.h`.
The processor name in About comes from [libcpuid](https://github.com/anrieff/libcpuid)
v0.8.2 by Veselin Georgiev (BSD). The notice is `third_party/libcpuid/COPYING`.
Screenshots
under `docs/references/ui/` are visual references only — do not copy Apple
ROM fonts, icons, or trademarks.

Icons in `gfx/icons/` come from
[Retro computer icons set (110 icons)](https://gdainti.itch.io/retro-computer-icons-set-110-icons)
by gdainti, which includes the DOS Finder icon, and from
[Canberra95](https://codeberg.org/irasponsible/canberra95) for some of the icons.
The Date and Time settings icon is original project artwork.
