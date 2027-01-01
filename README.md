# DOS Finder

![DOS Finder desktop at 800×600, with the About window open](assets/screenshot.png)

DOS Finder is a graphical file manager for DOS, in the style of classic Macintosh System 6/7 Finder. It is a 32-bit DPMI program. Start `FINDER.EXE`. That launcher runs `FINDUI.EXE` from the same directory (DJGPP and CWSDPMI).

Linux X11 (`bin/finder-linux`) is the development host. The program you ship and install is the DOS build.

Press **F1** in the program for help on the window in front.
Run `FINDER.EXE /?` at the DOS prompt or `bin/finder-linux --help` on Linux to list the startup options.

## What it does

- A desktop of disks, folders, and files, with Trash on each hard disk
- Icon view and list view, sorted by name, size, kind, or date
- New folder, new text file, open, rename, duplicate, copy, move, and delete, with progress
- A text editor, including word wrap
- A picture viewer for BMP, PCX, JPEG, PNG, GIF, TGA, Kodak Photo CD (`.PCD`), Softimage PIC (`.PIC`), Photoshop PSD (`.PSD`), and TIFF
- ZIP archives that open as folders, with Extract and Compress
- FTP folders with saved connections, new remote folders, file and folder transfers, and optional explicit TLS
- Playback of WAV, MP3, MIDI, and tracker modules (MOD, S3M, and XM), a separate audio CD player, and a sound mixer
- Search, a calculator, and Settings for the screen, mouse, keyboard, and desktop
- `INSTALL.EXE`, a wizard that copies the program onto a hard disk

Pictures need 256 colors or more. Long file names are used when the DOS volume supports them (Windows 9x DOS, or DOSLFN on MS-DOS and FreeDOS). Without that support, new names stay in 8.3 form. The Linux sandbox accepts long names.

## Run a copy

`make release` builds the DOS programs and writes `build/finder-<version>.zip` for a normal download and `build/FINDER.ZIP` for the FreeDOS package manager. The version comes from `FINDER_VERSION` in `src/shell/types.h`. The normal download contains these files at its root:

- `FINDER.EXE`
- `FINDUI.EXE`
- `INSTALL.EXE`
- `CWSDPMI.EXE`
- `HELP.ZIP`
- `README.TXT`
- `LICENSE`
- `CACERT.PEM`
- `MODULES/` with the sound, picture, and FTP modules

Extract them into one directory on the DOS machine. Run `INSTALL` to copy the program onto a hard disk, or `FINDER` to start it in that directory. Finder creates its own `FINDER.INI` and `DESKTOP` there. Always start `FINDER.EXE`. Keep `HELP.ZIP` and the `MODULES` folder beside it for Help, sound, pictures, and FTP connections.

On bare DOS the stub loads `CWSDPMI.EXE` from beside `FINDER.EXE`. DOSBox supplies its own DPMI and skips that file.

### FreeDOS package

Download `FINDER.ZIP` and run `FDINST INSTALL FINDER.ZIP` at the FreeDOS prompt, or use `FDNPKG INSTALL FINDER.ZIP`. Start `FINDER.EXE` from the installed `FINDER` folder. FreeDOS can redirect the `PROGS` category to another location. `FDNPKG LISTFILES FINDER` shows the installed paths. `HELP.ZIP`, `README.TXT`, and `CACERT.PEM` are installed in that program folder. Press **F1** in Finder for Help. The package also includes `APPINFO/FINDER.LSM`, the license, and the project source in `SOURCE/FINDER/SOURCE.ZIP`. Use a Git checkout to build the release archives.

### Installer

`INSTALL.EXE` opens at 640×480. The wizard has three pages: License, Location, and Finished. License uses Next. Back returns from Location to License and does not copy anything.

Location asks which hard disk to use and what to name the folder. The name starts as `FINDER`. It has to be a valid 8.3 name. An empty or invalid name does not copy. Install requires and copies `FINDER.EXE`, `FINDUI.EXE`, `CWSDPMI.EXE`, and `HELP.ZIP`. It also copies `README.TXT` and `CACERT.PEM` when those files sit beside the installer. `CACERT.PEM` is optional. It leaves `FINDER.INI` and `DESKTOP` behind so the installed copy creates its own. `README.TXT` stays in the installation folder and is not copied onto the desktop. If that folder already contains `FINDER.EXE`, Install asks before replacing it.

Cancel asks before quitting. No stays on the current page and keeps the destination. Yes quits. A progress dialog is shown while the files are written. After a successful install, Finished shows the destination and the command that starts that copy, such as `D:\FINDER\FINDER`. Done returns to the text screen and prints the same command.

Run `INSTALL /?` or `INSTALL /HELP` for the command-line options.
`INSTALL /D C:\FINDER /Y` starts the graphical copy immediately and
replaces existing installation files without prompting. The destination
must be on a hard disk and its parent must exist. Add `/NOUI` to use the
console, show each file as it is copied, and return DOS ERRORLEVEL 0 on
success or 1 on error. `/NOUI` requires both `/D` and `/Y`. In graphical
mode, `/DEBUG-REDRAW`, `/PERF`, and `/MEM` use the same diagnostics as
Finder (F12, F11, and F10 respectively).

On Linux, `bin/install-linux` reads those files from sandbox `C:` (`dosroot/C`). `make run-dosbox` starts Finder. At the DOS prompt, run `INSTALL` to copy onto another hard disk.

### Screen

The default video mode is 640×480. **DF → Settings** lists the graphics modes the machine has and saves the choice in `FINDER.INI` next to the program (`C:\FINDER.INI`; on Linux, `dosroot/C/FINDER.INI`). Resolution is each reported size of at least 640×480. Colors is the depth that size has: 16 colors, 256 colors, 16-bit, 24-bit, or 32-bit. On Linux the sizes stay 640×480, 800×600, and 1024×768.

`--800x600` and `--1024x768` (DOS also accepts `/800` and `/1024`) and `FINDER_RES` override the saved size for that session. They do not add a row to Settings. If a saved or requested mode fails at startup, Finder uses 640×480.

The Screen page has a **Screensaver** checkbox, off by default, and a timeout of 1–60 minutes (default 15). Choose **Blank** for a black screen, **Random Icons** to show an icon at a random spot on black, changing every two seconds, or **DVD** to bounce one icon across the black screen. Random Icons sits on a patch of the desktop background with two pixels of padding. DVD changes the icon each time it hits an edge and draws a two-pixel white outline so a dark icon stays visible. OK or Apply saves `saver`, `savermin`, and `saverstyle` in `FINDER.INI` (`saverstyle` 0 is Blank, 1 is Random Icons, and 2 is DVD). The screensaver hides the pointer. A key, a mouse button, or a mouse move restores the desktop and is consumed. A drag or an open menu keeps the screen awake.

### Log

Start Finder or the installer with `--log` (DOS also accepts `/log`) to write `FINDER.LOG` or `INSTALL.LOG` beside the program for this run. The switch ignores case. Each logged start replaces the previous file. A start without the switch writes no log. Linux uses `dosroot/C` and also sends the same lines to stderr. The log records startup, drive queries, and file operations, including zip extraction, copy, move, and delete. `--help` exits without opening a log.

A path on the command line opens that file or folder after the desktop is ready. A full path includes the drive (`C:\DIR\FILE` or `C:/DIR/FILE`). `C:` is that drive's current directory, and `C:FILE` is a name in it. An absolute path starts at the current drive (`\DIR\FILE`). A relative path starts in the current directory. A folder opens a folder window. On Linux, a path inside `dosroot` is accepted as well. When the process is not already inside a sandbox volume, the current directory is `C:\`.

## Names, archives, and programs

Select a floppy or hard-disk icon and press F2 (File → Rename) to change its volume label. Labels allow 1–11 characters, may contain spaces, and are stored in uppercase. CD-ROM labels are read-only. The drive letter and file paths stay the same.

Name fields hold 255 bytes and scroll. Installer fields stay 12 characters. Paths are limited to 259 characters. DOS names use the active code page. Duplicate keeps the stem and extension (`Read me (1).txt`) when long names are available, and uses `NAME.001` otherwise. Program filenames and the installer folder field stay 8.3.

ZIP Extract checks names before it writes. When a name cannot fit the destination, Finder asks whether to rename it and continue. Cancel writes nothing. Renamed entries get unique names and keep their folder relationships. Dragging ZIP entries out uses the same question for the whole selection and leaves the archive unchanged.

On DOS, opening an EXE, COM, or BAT file asks before running it. BAT also offers Edit. Finder unloads its interface and buffers, runs the program in its own folder, and waits for a key before restoring folder, document, and picture windows. A small launcher stays resident. Startup needs writable temporary space for return state (`TEMP`, `TMP`, the install directory, `C:\TEMP`, or `C:\`). On Linux, a BAT file opens in the editor.

## FTP connections

**Special → Manage Connections…** saves FTP profiles in `CONNECT.INI`
beside Finder. In **New** or **Edit**, choose **FTP (explicit TLS)** or
**FTP (no TLS)**. Explicit TLS is the default. Plain FTP sends
credentials and file data in cleartext. Choose **Connect** to open the
server as a folder.
**Special → Eject** disconnects the front remote folder or the server
selected on the desktop or in Manage Connections. See [Connections](assets/help/connections.md)
for file operations and window restore.

On DOS, load your network adapter's packet driver and supply a Watt-32
`WATTCP.CFG`. Check the active settings under **DF → Settings → Network**.
For explicit TLS, put a trusted PEM CA bundle named
`CACERT.PEM` beside `FINDER.EXE` and set the DOS date and time. The release
archives include the bundle from <https://curl.se/ca/cacert.pem>, stored as
`CACERT.PEM`. The installer copies it when that file is beside the installer. TLS needs a cryptographic
random source. DOS uses the CPU's RDRAND instruction when available or
a trusted DOS `URANDOM$` character device. Linux uses the host TLS
trust store when a bundle is absent.

For DOSBox Staging on Linux, put `ne2000.zip` in `dosroot/C/driver`
and run `make run-dosbox`. You can also put the extracted `NE2000.COM`
there or under `dosroot/C/driver/ne2000`. The launcher prefers DOSBox
Staging when it finds the package, enables NE2000, and loads the driver.
It uses DHCP if there is no `dosroot/C/WATTCP.CFG` and supplies live
host randomness through `dosroot/C/FINDRNG.BIN`. Put the CA bundle in
`dosroot/C`.

## Build

Host packages on Debian and Ubuntu:

```
sudo apt-get install build-essential make gcc libx11-dev pkg-config \
    wget ca-certificates unzip tar bzip2 coreutils dosbox libfl2 python3 \
    cmake patch xz-utils
```

`libfl2` provides `libfl.so.2`. The pinned DJGPP `ar` and `ranlib` need it. `make bootstrap-djgpp` stops with install instructions when the library is missing. On Fedora: `sudo dnf install libfl2`. Icon and cursor scripts need Python 3 and its standard-library `zlib` module. `make release` uses Python 3 and its standard-library ZIP support, and downloads `CACERT.PEM` from <https://curl.se/ca/cacert.pem>.

The Finder build fetches the pinned FTP dependencies on first use.
`make bootstrap-djgpp` builds the pinned host assembler from source in
`tools/nasm/bin/nasm`. The DOS FTP dependency build also sets it up on
demand for existing checkouts. No system NASM package is required.
Use `tools/nasm/bin/nasm -v` to verify version 2.16.03. To use another
NASM explicitly, export `W32_NASM_` with its absolute executable path.
`make test-doctor` checks the same selection without installing anything.

The installer and UI gallery
have no FTP runtime dependency. To run the local DOS FTP and FTPS regression,
install Python's pyftpdlib and pyOpenSSL, install the DOSBox Staging
Flatpak and OpenSSL, then run `make test-ftp-dos` with the driver in
`dosroot/C/driver`.

Checksums live in `scripts/pins.txt`. A fetch stops on a mismatch. After `make bootstrap-djgpp`, `i586-pc-msdosdjgpp-gcc -dumpversion` must print `12.2.0`.

```
make bootstrap          # fetch and build MGRX 1.5.1 (libmgrxX.a)
make linux              # bin/finder-linux
make run-linux
make run-linux ARGS='--800x600'
make run-linux ARGS='--1024x768'

make bootstrap-djgpp    # DJGPP gcc 12.2.0, NASM 2.16.03, CWSDPMI and libmgrx.a
make dos                # bin/FINDER.EXE, bin/FINDUI.EXE, bin/INSTALL.EXE, bin/HELP.ZIP
make release            # build/finder-<version>.zip and build/FINDER.ZIP
make run-dosbox         # mount dosroot/C as C:\ and start Finder
make run-dosbox ARGS='--800x600'

make install            # bin/install-linux
make install-dos        # bin/INSTALL.EXE
```

`make linux` builds the Linux host and does not replace the DOS executables. `make dos` leaves the Linux binaries as they are. `make run-dosbox` uses `dosbox` on `PATH` when it is there, and otherwise Flatpak DOSBox Staging or DOSBox-X. Set `DOSBOX` to pick the engine. `make clean` removes the release ZIPs. A missing runtime file stops `make release`.

The [GitHub Actions release workflow](.github/workflows/release.yml) starts from the Actions tab. Select the tag `v` plus `FINDER_VERSION` on a commit that contains the workflow. The job builds the DOS and FreeDOS archives and exports the [public app SDK](sdk/README.md) with `make app-sdk`. Before publishing, it unpacks the SDK outside the checkout and builds, checks, and packages Calculator with DJGPP. The GitHub Release for that version includes both runtime ZIPs and `finder-app-sdk.zip` as three separate downloads.

Graphics are [MGRX 1.5.1](https://www.fgrim.com/mgrx/). The MGRX build leaves GrGUI, JPEG, PNG, and zlib off. Application sources are GNU C11 (`-std=gnu11`).

## Development

The UI gallery draws each control, icon, cursor, and font without the file manager:

```
make uitest                    # bin/ui-gallery
make run-uitest
make run-uitest ARGS='--800x600'
make uitest-dos                # bin/UITEST.EXE
make test-gallery              # geometry and interactions, no graphics
```

The gallery **Windows** menu opens **Controls**, **Widgets**, **Cursors**, and **Fonts**. The font viewer scrolls every `pc` and `px` face, including a light, bold, or italic style when that face has one, with samples, sizes, and hexadecimal glyph maps. Empty character slots are not in that font. No separate font files are required on Linux or DOS.

Run `make test` for fast Linux unit checks, `make test-linux` for all host
tests or `make test-dos` for the native DOSBox suite. Run `make test-doctor`
to check local prerequisites for both platforms, including clean builds.
Use `make test-report` after DOS tests for the latest guest modes and their
JSON and JUnit reports. Check Make output for build failures.
Run `make test-list` for the complete Linux and DOS inventory. Preview
a feature with `make test-list GROUP=editor` and run its Linux and DOS
targets with `make test-group GROUP=editor`. Combine groups with spaces,
for example `make test-group GROUP='editor documents'`. A missing or
unknown group fails before execution.

For opt-in [DOS workflows](docs/TESTING-DRILLDOWN.md#running-dos-workflows),
run `make bootstrap-automation` once on Linux x86-64. Use `make test-smoke`
for Finder file operations and editor saves, `make test-workflows` for
additional application and installer checks, and `make test-ui-regression`
for desktop comparisons and repeated editor closes. These use DOSBox
Automation and MCP and run separately from the standard DOS tests.

Run `make test-all` to include every registered Linux, native DOS and
MCP target, including the ten-run editor pilot. This explicitly drives
Finder and the installer. `make test-release` runs the same suite before
calling the existing local `make release` build. It fetches the CA bundle
and replaces the local release ZIPs on success. Package acceptance tests
are planned separately. Neither command publishes a release.

Individual test targets build one or more programs and run every case. There is no name filter. The commands below are examples.

```
make test-fs                   # filesystem sandbox
make test-zip                  # zip list, copy, password, method
make test-zip-lfn              # DOS long names, headless DOSBox-X
make test-install              # installer copy rules, no graphics
make test-app                  # selection, clipboard, drag, archives
make test-help                 # help topics
make test-editor               # editor buffer
make test-picture              # picture codecs
make test-picdxe               # DOS picture codecs and module lifetime in DOSBox-X
make test-audio                # WAV, MP3, MIDI, and tracker modules
make test-settings             # settings and FINDER.INI
make test-volume-dos           # DOS volume labels, headless DOSBox-X
make test-cd-dos               # MSCDEX player calls, headless DOSBox-X
make test-plat                 # DOS paths, version, CPU label
make test-kbd                  # INT 15h hook, DOSBox Staging
```

Start Finder with `--debug-redraw` (DOS also accepts `/debug-redraw`) to flash merged repaint regions for 200 ms (magenta for a partial update, red for a full update). A bottom-left panel shows frame and rectangle counts, screen coverage, paint and copy times, and the full-redraw reason. F12 in this mode forces a full repaint. On Linux: `make run-linux ARGS='--debug-redraw'`. The overlay does not write the application backbuffer. Clock copies, the hardware cursor, and drag outlines sit outside the frame measurements.

Start Finder with `--perf` (DOS also accepts `/perf`) to show task timings in that same panel. F11 turns the meter on and off, including during a dialog or a file operation. The panel reports paint and screen-copy time, picture drawing inside that paint, player ticks, input dispatch, the time for one event-loop pass without screen drawing or the input wait, and the last folder listing, file operation, and search. Each line is the latest sample. Peaks last until the meter is turned off. The switch is not saved. The meter draws no borders, and `--debug-redraw` can be on at the same time.

Start Finder with `--mem` (DOS also accepts `/mem`) to show the same allocated memory total as About and the peak since the meter was turned on. F10 turns the meter on and off, including during dialogs and file operations. Each loaded app has a row for memory Finder can attribute to it, and **Finder and shared** shows the rest. The switch applies to this run. `--perf` and `--debug-redraw` can be on at the same time.

Design notes:

- [docs/README.md](docs/README.md) — map and reading order
- [docs/DESIGN.md](docs/DESIGN.md) — implementation contract
- [docs/TOOLCHAIN.md](docs/TOOLCHAIN.md) — pins and the DOSBox mount
- [docs/references/ui/](docs/references/ui/) — visual references (homage; not Apple artwork)

*Note: This project is created with the use of AI coding assistance.*

## License

DOS Finder source is MIT. See [LICENSE](LICENSE). The About window has a License and Attribution button that shows that file from inside the program.

Third-party libraries keep their own licenses. MGRX (LGPL) and CWSDPMI (GPL) are credited here and in **License and Attribution**.

- [MGRX](https://www.fgrim.com/mgrx/) 1.5.1 (LGPL)
- FTP uses [curl](https://curl.se/) 8.23.0 (curl license) and [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 3.6.7 (Apache-2.0). See their notices in the fetched source trees.
- DOS TCP/IP uses [Watt-32](https://github.com/gvanem/Watt-32). See `src/copyrigh.h` and individual notices in the fetched Watt-32 tree.
- CWSDPMI r7 (GPL), shipped beside the program and not linked into it
- Linux MIDI uses [Nuked OPL3](https://github.com/nukeykt/Nuked-OPL3) v1.8 by Nuke.YKT (LGPL-2.1). The notice is `third_party/nuked-opl3/LICENSE`
- MPEG Layer III uses [minimp3](https://github.com/lieff/minimp3) by Lieff (CC0). The notice is `third_party/minimp3/LICENSE`
- Tracker modules (MOD, S3M, and XM) are played with IBXM from [micromod](https://github.com/martincameron/micromod) (BSD-3-Clause). The notice is `third_party/micromod/licence.txt`
- MIDI instruments are an original General MIDI two-operator bank in `third_party/gm` (CC0). The notice is `third_party/gm/LICENSE`
- JPEG uses [IJG libjpeg 10](https://ijg.org/). This software is based in part on the work of the Independent JPEG Group. See [the distribution notes](third_party/libjpeg/FINDER.md).
- BMP, PNG, GIF, TGA, Softimage PIC, and Photoshop PSD are decoded with [stb_image](https://github.com/nothings/stb) v2.30 by Sean Barrett and contributors (public domain or MIT). The notice is in `third_party/stb/stb_image.h`
- PCX and Kodak Photo CD base (`.PCD`, 768×512, turned upright from the orientation byte) are decoded by DOS Finder
- TIFF (`.TIF` and `.TIFF`) is the first image, drawn upright, decoded with [libtiff](https://libtiff.gitlab.io/libtiff/) 4.7.2 by Sam Leffler and Silicon Graphics. The notice is `third_party/libtiff/LICENSE.md`
- Zip archives are read and written with [kuba--/zip](https://github.com/kuba--/zip) v0.3.15 (MIT), which includes miniz 3.1.2 by Rich Geldreich (public domain). The notices are `third_party/zip/LICENSE.txt` and `third_party/zip/miniz.h`
- The processor name in About comes from [libcpuid](https://github.com/anrieff/libcpuid) v0.8.2 by Veselin Georgiev (BSD). The notice is `third_party/libcpuid/COPYING`

Screenshots under `docs/references/ui/` are visual references only. Do not copy Apple ROM fonts, icons, or trademarks.

Icons in `gfx/icons/` are original DOS Finder artwork, or they come from [Retro computer icons set (110 icons)](https://gdainti.itch.io/retro-computer-icons-set-110-icons) by gdainti, which includes the DOS Finder icon and the power-screen computer icon, and from [Canberra95](https://codeberg.org/irasponsible/canberra95).
