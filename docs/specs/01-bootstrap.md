# Step 1 — Bootstrap everything

Show a 640×480 MGRX window (Linux X11 and DOS) with a 50% checkerboard and the text “DOS Finder”. Lay the DJGPP cross path so `FINDER.EXE` runs under DOSBox/FreeDOS.

Contract: [DESIGN.md](../DESIGN.md) § Toolchain & bootstrap. Pins and overlay: [TOOLCHAIN.md](../TOOLCHAIN.md). PRs: [BUILD-PLAN.md](../BUILD-PLAN.md) PR1–PR2.

## What to build

- Pin-fetch MGRX 1.5.1, apply makedefs (`INCLUDE_GRGUI=n`, JPEG/PNG/zlib off, static).
- `make bootstrap` → `libmgrxX.a`; `make hello-linux` with `-DFINDER_HELLO`.
- `make bootstrap-djgpp` → parse `makefile.dj2` + `stdobjs.mak` (full `DJ_O`), `libmgrx.a`, `CWSDPMI.EXE`; `make hello-dos`.
- Shared helper `finder_set_mode()`: request 640×480×4 bpp; if fail or `GrNumColors() < 2`, retry **8** then **32**. `GrSetDriver("stdvga")` **DOS-only**. Log geometry, colors, driver name. Paint only `GrBlack()` / `GrWhite()`.

## Hello program (normative)

1. `finder_set_mode()`.
2. `GrEventInit()`; `GrMouseDisplayCursor()`.
3. 8-wide `GrBitmap` checker (`AA`/`55`) via `GrPatternFilledBox` — not nested `GrPlot`.
4. White chip + centered `"DOS Finder"` with `GrGetDefaultFont()` / `PC8x14`, `GR_BYTE_TEXT`.
5. `GrEventWaitKeyOrClick`.
6. Tear down to text mode.

If MGRX substitutes geometry, still draw; do not abort.

## DOSBox

`run-dosbox.sh` mounts **`dosroot/C` as `C:`** (Linux `dosroot/C` **is** DOS `C:\`). Do not mount `bin/` as `C:` or the `dosroot/` parent as `D:`. Copy `FINDER.EXE` + `CWSDPMI.EXE` into `dosroot/C/`.

## Acceptance

- [ ] `scripts/pins.txt` has URL, size, MD5, **and SHA-256** for MGRX, DJGPP, CWSDPMI.
- [ ] `make bootstrap` on a clean tree (no system DJGPP) builds `libmgrxX.a`.
- [ ] `make hello-linux` opens 640×480 X11, checkerboard, “DOS Finder”, waits for key/click (bpp fallback if needed).
- [ ] `make bootstrap-djgpp hello-dos` produces `FINDER.EXE` + `CWSDPMI.EXE`; `-dumpversion` is 12.2.0.
- [ ] DOSBox `run-dosbox.sh` mounts `dosroot/C` as `C:` and shows the same hello.
- [ ] `INCLUDE_GRGUI=n`; no jpeg/png/zlib link errors.
