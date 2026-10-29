# Step 1 — Bootstrap everything

Pin-fetch MGRX and the DJGPP cross compiler so Finder builds for Linux X11 and for DOS. `FINDER.EXE` runs under DOSBox/FreeDOS.

Contract: [DESIGN.md](../DESIGN.md) § Toolchain & bootstrap. Pins and overlay: [TOOLCHAIN.md](../TOOLCHAIN.md). PRs: [BUILD-PLAN.md](../BUILD-PLAN.md) PR1–PR2.

## What to build

- Pin-fetch MGRX 1.5.1, apply makedefs (`INCLUDE_GRGUI=n`, JPEG/PNG/zlib off, static).
- `make bootstrap` → `libmgrxX.a`.
- `make bootstrap-djgpp` → parse `makefile.dj2` + `stdobjs.mak` (full `DJ_O`), `libmgrx.a`, `CWSDPMI.EXE`.
- Shared helper `finder_set_mode()`: request 640×480×4 bpp; if fail or `GrNumColors() < 2`, retry **8** then **32**. `GrSetDriver("stdvga")` **DOS-only**. Log geometry, colors, driver name. The checkerboard hello program is gone; `main` runs Finder.

## DOSBox

`run-dosbox.sh` mounts **`dosroot/C` as `C:`** (Linux `dosroot/C` **is** DOS `C:\`). Do not mount `bin/` as `C:` or the `dosroot/` parent as `D:`. Copy `FINDER.EXE` + `CWSDPMI.EXE` into `dosroot/C/`.

## Acceptance

- [ ] `scripts/pins.txt` has URL, size, MD5, **and SHA-256** for MGRX, DJGPP, CWSDPMI.
- [ ] `make bootstrap` on a clean tree (no system DJGPP) builds `libmgrxX.a`.
- [ ] `make bootstrap-djgpp` produces `libmgrx.a` and `CWSDPMI.EXE`; `-dumpversion` is 12.2.0.
- [ ] `make dos` produces `FINDER.EXE`.
- [ ] DOSBox `run-dosbox.sh` mounts `dosroot/C` as `C:` and runs `FINDER.EXE`.
- [ ] `INCLUDE_GRGUI=n`; no jpeg/png/zlib link errors.
