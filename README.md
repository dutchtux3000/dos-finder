# DOS Finder

A 32-bit DPMI DOS graphical file manager that looks like classic Macintosh
System 6/7 Finder. Shipping binary: `FINDER.EXE` (DJGPP + CWSDPMI). Linux X11
is a development host, not the product.

Language: GNU C89. Graphics: [MGRX 1.5.1](https://www.fgrim.com/mgrx/) (no
GrGUI, no JPEG/PNG/zlib). Dual target: Linux X11 for iteration, DJGPP for DOS.

## Status

**Steps 1–2** are implemented: pinned MGRX + DJGPP, and Finder chrome
(menu bar, desktop icons, overlapping dummy windows). File management
and the editor are still ahead (Steps 3–4).

## Build (Linux x86_64)

Host packages (Debian/Ubuntu-class):

```
sudo apt-get install build-essential make gcc libx11-dev pkg-config \
    wget ca-certificates unzip tar bzip2 coreutils dosbox
```

```
make bootstrap          # fetch/verify MGRX 1.5.1, build libmgrxX.a
make linux              # bin/finder-linux  (Finder chrome)
make run-linux

make bootstrap-djgpp    # DJGPP gcc 12.2 + CWSDPMI + libmgrx.a
make dos                # bin/FINDER.EXE
make run-dosbox         # mounts dosroot/C as C:\
                        # uses dosbox on PATH, else Flatpak
                        # DOSBox Staging or DOSBox-X

make hello-linux / hello-dos   # Step 1 checkerboard only
```

Checksums live in `scripts/pins.txt`. Fetch refuses a mismatch.

`i586-pc-msdosdjgpp-gcc -dumpversion` after bootstrap-djgpp must be `12.2.0`.

## Documentation

- [docs/README.md](docs/README.md) — map and reading order
- [docs/DESIGN.md](docs/DESIGN.md) — implementation contract
- [docs/BUILD-PLAN.md](docs/BUILD-PLAN.md) — PR1–PR15
- [docs/TOOLCHAIN.md](docs/TOOLCHAIN.md) — pins and overlay rule
- [docs/references/ui/](docs/references/ui/) — visual spec (homage; not Apple art)

## License

GPL-2.0-or-later. See [LICENSE](LICENSE). MGRX and CWSDPMI must be named in
the shipped About box and README. Screenshots under `docs/references/ui/` are
visual references only — do not copy Apple ROM fonts, icons, or trademarks.
