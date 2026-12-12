# Toolchain & bootstrap — DOS Finder

Implementation contract: [DESIGN.md](DESIGN.md) § Toolchain & bootstrap. Step 1 spec: [specs/01-bootstrap.md](specs/01-bootstrap.md).

## Host assumption

**Linux x86_64**, Debian/Ubuntu-class, glibc. No system-wide DJGPP. Self-contained means pin-fetch into gitignored trees, not “every tarball in git.”

```
sudo apt-get install build-essential make gcc libx11-dev pkg-config \
    wget ca-certificates unzip tar bzip2 coreutils dosbox libfl2 cmake patch xz-utils
```

- `pkg-config` + `libx11-dev`: MGRX `makefile.x11`.
- `libfl2`: pinned DJGPP `ar` and `ranlib` load `libfl.so.2`. `scripts/fetch-djgpp.sh` exits if it is missing. Fedora: `sudo dnf install libfl2`.
- `make bootstrap-djgpp` builds NASM 2.16.03 locally for Watt-32. No system NASM package is required.
- `dosbox` required for Step 1 DOS acceptance.

Optional gcc-from-source (`scripts/build-djgpp-from-source.sh`, andrewwutw/build-djgpp `12.2.0`) is **not** the default (hours, extra deps).

## Pins (`scripts/pins.txt`)

Verified by live download on 2026-08-28 (NASM on 2026-12-12). Fetch must check **both** MD5 and SHA-256; mismatch is fatal. PR1 cannot merge without this file.

| Artifact | URL | Size | MD5 | SHA-256 |
| --- | --- | --- | --- | --- |
| MGRX 1.5.1 | https://www.fgrim.com/mgrx/zfiles/mgrx151.tar.gz | 4 295 383 | `c98a6b3b6e648c23742499f33236a4c9` | `a2f8bf43abd2b3194172feb6f1d5ce4dc9a5f9049267f2540532aaa07f2877e4` |
| DJGPP Linux64 GCC 12.2.0 | https://github.com/andrewwutw/build-djgpp/releases/download/v3.4/djgpp-linux64-gcc1220.tar.bz2 | 80 596 981 | `1f6e2178fc1e04713bacca256aa36439` | `8464f17017d6ab1b2bb2df4ed82357b5bf692e6e2b7fee37e315638f3d505f00` |
| NASM 2.16.03 source | https://www.nasm.us/pub/nasm/releasebuilds/2.16.03/nasm-2.16.03.tar.xz | 1 032 388 | `2b8c72c52eee4f20085065e68ac83b55` | `1412a1c760bbd05db026b6c0d1657affd6631cd0a63cddb6f73cc6d4aa616148` |
| CWSDPMI r7 | https://www.delorie.com/pub/djgpp/current/v2misc/csdpmi7b.zip | 71 339 | `6e9c8a7c396454031abdf586fa55b70f` | `deacda0488e1cdd7c4a9f32fab45662b34c0ed6b2d7d4d13bc07041b62004a8c` |

**Layout:**

- MGRX tarball top-level `mgrx151/` → `third_party/mgrx-1.5.1/`.
- DJGPP tarball top-level `djgpp/` → `tar -xjf … -C tools/` → `tools/djgpp/bin/i586-pc-msdosdjgpp-gcc`.
- `scripts/fetch-nasm.sh` builds the host tool at `tools/nasm/bin/nasm`. Export `W32_NASM_` to select an existing NASM executable instead.
- CWSDPMI zip `bin/CWSDPMI.EXE` → `bin/CWSDPMI.EXE` and into `dosroot/C/` for DOSBox.

**CWSDPMI mirrors:** (1) Delorie URL above; (2) https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/system/cwsdpmi/csdpmi7b.zip ; (3) https://sandmann.dotster.com/cwsdpmi/ (HTML index only — do not pin a zip path). Source: Delorie `csdpmi7s.zip`.

After DJGPP unpack: `tools/djgpp/bin/i586-pc-msdosdjgpp-gcc -dumpversion` must print `12.2.0`.

## MGRX makedefs flags

Change only these lines in `makedefs.grx` (`scripts/patch-mgrx.sh`):

```
INCLUDE_GRGUI=n
HAVE_LIBJPEG=n
HAVE_LIBPNG=n
NEED_ZLIB=n
INCLUDE_SHARED_SUPPORT=n
BUILD_I386=n
BUILD_X86_64=y
BUILD_ARM=n
```

Leave MGRX `CCOPT` (`-std=gnu11`). Application CFLAGS are `-std=gnu11`.

Linux X11:

```
cd third_party/mgrx-1.5.1/src
make -f makefile.x11
# lib/unix/libmgrxX.a
gcc -std=gnu11 -D__XWIN__ -o bin/finder-linux $(objs) \
    -Lthird_party/mgrx-1.5.1/lib/unix -lmgrxX -lX11 -lm
```

## DJGPP overlay (mandatory)

Upstream `src/makefile.dj2` is **native DOS** (`command.com`, `del`, `copy`). MGRX 1.5.1 `makedefs.grx` has **no** `CROSS_PLATFORM` / `HAVE_UNIX_TOOLS`. Setting those knobs is a no-op.

**Normative rule:** `scripts/build-mgrx-djgpp.sh` **parses** `makefile.dj2` + `stdobjs.mak`. Do **not** transcribe an abbreviated `DJ_O` list.

1. `CC`/`AR`/`RANLIB` = `i586-pc-msdosdjgpp-*`.
2. Compile `STD_*` (or `STD_Oa`/`STD_Ob`), omit `GRGUI_1`, compile `DJ_O` **in full**, plus `NOJPG_1`/`NOPNG_1`. MGRX 1.5.1 `DJ_O` includes `fdrivers/egavga1.o`, `ega4.o`, all `lfb*` / `svga*` / `vga8x.o` / `lfbblt*`, `input/grev_dj2.o`, `input/clb_gen.o`, `misc/dj2delay.o`, `misc/dosmisc.o`, `vdrivers/stdega.o`, `stdvga.o`, `u_egavga.o`, `u_vesa.o`, `u_vsvirt.o`, `vesa.o`, plus JPEG/PNG stubs. Missing any of these breaks `GrSetMode`.
3. `CCOPT` from MGRX, `GRXVDJ2=y`, archive `lib/dj2/libmgrx.a`.
4. Do **not** build `UTILP`. Do **not** `include depend.dj2`. Do **not** run `del` clean rules.
5. Compile objects into `src/dj2obj/` (not next to the X11 `.o` files). Mixing host gcc objects into `libmgrx.a` produces an un-linkable DOS library.
5. Comment: generated from MGRX **1.5.1**; a tarball bump requires regeneration.

```
i586-pc-msdosdjgpp-gcc -std=gnu11 -o bin/FINDER.EXE $(objs) \
    -Lthird_party/mgrx-1.5.1/lib/dj2 -lmgrx -lm
```

Always bundle `CWSDPMI.EXE` next to `FINDER.EXE` (required on FreeDOS; optional under DOSBox’s built-in DPMI).

## Video mode

Shared helper `finder_set_mode(width, height)`:

- Default request `GrSetMode(GR_width_height_bpp_graphics, 640, 480, 4)`.
- Optional session sizes **800×600** and **1024×768** (`--800x600` / `--1024x768`, `/800` / `/1024`, `FINDER_RES`). Finder Settings lists modes the driver reports (at least 640×480; 16 colors, 256 colors, 16-bit, 32-bit). Linux keeps 640×480, 800×600, and 1024×768. A saved pair that is not listed falls back to 640×480.
- If fail, `GrNumColors() < 2`, **or the actual `GrScreenX/Y` is not the requested size**, retry bpp. 640×480 tries **4**, then **8**, **32**, **16**. Higher sizes try **8** first (VESA 800×600×4 is often missing; MGRX would otherwise pick inherited VGA 640×480×4).
- If a non-default size still fails, fall back to 640×480.
- DOS: `GrSetDriver("VESA")` runs before the mode, including 640×480, unless VESA is already current. After a failed 640×480 set: `GrSetDriver("stdvga")` then retry. Never `stdvga` on Linux (`xwin`).
- After a live mode change: `GrEventUnInit` / `GrEventInit` and `GrMouseSetLimits` so the DOS mouse is not stuck on the previous size.
- Log `GrScreenX/Y`, `GrNumColors()`, `GrCurrentVideoDriver()->name`.
- Paint window chrome with `GrBlack()` / `GrWhite()` / 2-color `GrBitmap` patterns. The desktop pattern uses one EGA background color (default white) and black ink, or white ink when the background is black.
- Saved size, depth, mouse speed, double-click speed, desktop pattern, menu-bar seconds, title-bar drag (`livedrag`), thumb scrolling (`livescroll`), background sound (`soundbg`, default 0), and mouse-wheel scrolling (`wheel`, default 1) live in `FINDER.INI` beside the program (`C:\FINDER.INI`; Linux `dosroot/C/FINDER.INI`). **DF → Settings…** writes that file. `livedrag` 0 (the default) is an XOR outline for moving and resizing; 1 changes the window every frame. `livescroll` 1 (the default) moves folder, picture, document, license, and Open/Save list content with the scrollbar thumb; 0 moves the thumb and updates the content on release. `wheel` 1 scrolls the view under the pointer; 0 drops the notch. Command line and `FINDER_RES` override the saved size for one session.
- Chrome layout uses `GrScreenX()` / `GrScreenY()`, not a baked 640×480.

## DOSBox mounts

**Linux `dosroot/C` is DOS `C:\`.** Do not mount `bin/` as `C:`. Do not mount the `dosroot/` parent as `D:`.

`scripts/run-dosbox.sh` copies `FINDER.EXE` + `CWSDPMI.EXE` into `dosroot/C/` (gitignored) and launches a DOSBox engine. Search order: `$DOSBOX`, then `dosbox` / `dosbox-staging` / `dosbox-x` on `PATH`, then Flatpak `io.github.dosbox-staging`, then Flatpak `com.dosbox_x.DOSBox-X`. Flatpak runs with `--filesystem=host` so the mount path is visible in the sandbox.

Uses:

```
mount C path/to/repo/dosroot/C
mount D path/to/repo/dosroot/D
C:
FINDER.EXE
```

Omit `D:` if `dosroot/D` is absent. `machine=svga_s3`, `cycles=max`. `[mouse] builtin_dos_mouse_driver_model=wheel` makes DOSBox Staging's built-in driver report CuteMouse wheel notches. Other engines ignore that key.

Put `ne2000.zip` or the extracted `NE2000.COM` in `dosroot/C/driver`
to enable networking with `make run-dosbox`. The launcher prefers DOSBox
Staging for that setup and loads the guest driver before starting Finder.

## Makefile targets (eventual)

| Target | What |
| --- | --- |
| `make bootstrap` | Fetch+build **MGRX X11 only** |
| `make bootstrap-djgpp` | DJGPP tarball + NASM + CWSDPMI + `libmgrx.a`; `-dumpversion` smoke |
| `make linux` | Full `bin/finder-linux`; `-D__XWIN__ -lmgrxX -lX11 -lm` |
| `make dos` | DOS executables, `CWSDPMI.EXE`, and the decoder and networking modules under `bin/MODULES` |
| `make test-fs` | `tests/fs_test.c` + `src/fs/*.c` + `plat_linux.c` + `plat_common.c` — **no** MGRX, **no** `plat_clip.c` |
| `make test-ftp-dos` | Loopback FTP and FTPS in headless DOSBox Staging, including networking module loading, shared references, and unload |
| `make run-linux` | `./bin/finder-linux` |
| `make run-dosbox` | Stage EXE; mount `dosroot/C` as `C:` |
| `make clean` / `distclean` | Objects/binaries; distclean also drops fetched trees, not `pins.txt` |
| `make release` | `build/finder-<FINDER_VERSION>.zip` and `build/FINDER.ZIP` via `scripts/release.py`. Both archives include the full `MODULES` folder. Downloads `https://curl.se/ca/cacert.pem` and stores it as `CACERT.PEM` in both archives |

`.github/workflows/release.yml` publishes both archives. It starts only from a manual Actions run (`workflow_dispatch`). A push does not start it, including a push of tag `v` plus `FINDER_VERSION`. The selected ref must be that tag, and the tagged commit must contain the workflow. `scripts/release.py --check-ref` rejects any other ref before `make bootstrap-djgpp`. The job then runs `make bootstrap-djgpp` and `make release` and uploads both ZIPs to a GitHub Release titled with `FINDER_VERSION`.

Build from a Git checkout. The FreeDOS package bundles project source from the tracked checkout files in `SOURCE/FINDER/SOURCE.ZIP`. The nested archive preserves the source filenames while the outer package uses DOS 8.3 names.

Application `CFLAGS`: `-std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes -Wstrict-prototypes -Werror=implicit-function-declaration -fno-common -O2 -Ithird_party/mgrx-1.5.1/include -Isrc`. Linux stays at `-O2`. `FINDUI.EXE` compiles with `-Os` and `-ffunction-sections`, and its link adds `-Wl,--gc-sections`. `-fdata-sections` is left off that compile because the DJGPP linker script places `.bss.*` in the loadable `.data` section. The installer and the DOS test programs stay at `-O2`.
