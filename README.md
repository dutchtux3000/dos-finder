# DOS Finder

A 32-bit DPMI DOS graphical file manager that looks like classic Macintosh System 6/7 Finder. Shipping binary: `FINDER.EXE` (DJGPP + CWSDPMI). Linux X11 is a development host, not the product.

**Status: documentation only.** There is no application source, Makefile, or vendored toolchain in this repository yet. Do not expect `make` to work.

Start here:

- [docs/README.md](docs/README.md) — documentation map and reading order
- [docs/DESIGN.md](docs/DESIGN.md) — implementation contract (approved 2026-08-28)
- [docs/Description.md](docs/Description.md) — original request
- [docs/references/ui/](docs/references/ui/) — authoritative screenshots

Language: GNU C89. Graphics: MGRX 1.5.1 (no GrGUI, no JPEG/PNG/zlib). Dual target: Linux X11 for iteration, DJGPP for DOS.

License for the eventual application is GPL-2.0-or-later; MGRX and CWSDPMI attribution is required. Screenshots under `docs/references/ui/` are visual references only — do not copy Apple ROM fonts, icons, or trademarks into the product.
