# DOS Finder documentation

DOS Finder is a 32-bit DPMI DOS graphical file manager whose chrome matches classic Macintosh System 6/7 Finder, as captured in `docs/references/ui/`. The shipping binary is `FINDER.EXE` (DJGPP + CWSDPMI). Linux X11 is a development host only. The implementation contract is [DESIGN.md](DESIGN.md).

**Steps 1–3 are implemented** (`make linux` / `make dos` are a live file manager on `dosroot/C` = DOS `C:\\`). The text editor is Step 4.

## Reading order

1. [../README.md](../README.md) — repo one-pager.
2. [Description.md](Description.md) — original user request.
3. Visual spec (authoritative pictures): [references/ui/](references/ui/).
4. [SPEC.md](SPEC.md) — product goals, in/out of scope, per-step behavior and acceptance.
5. [DECISIONS.md](DECISIONS.md) — Key Decisions (including 2026-08-28 user locks). About credit names still TBD.
6. [DESIGN.md](DESIGN.md) — full technical design (implementation contract).
7. [BUILD-PLAN.md](BUILD-PLAN.md) — 15 PRs mapped onto Steps 1–4.
8. [TOOLCHAIN.md](TOOLCHAIN.md) — pins, bootstrap, DOSBox mounts.
9. [UI-SPEC.md](UI-SPEC.md) — shared pixels, widgets, and window chrome. Application windows are [ui/](ui/).
10. Step specs: [specs/01-bootstrap.md](specs/01-bootstrap.md) → [02-ui-library.md](specs/02-ui-library.md) → [03-file-management.md](specs/03-file-management.md) → [04-file-viewer-editor.md](specs/04-file-viewer-editor.md). Post-v1: [specs/05-live-desktop.md](specs/05-live-desktop.md).

If a later doc disagrees with [DESIGN.md](DESIGN.md) about product behavior, **DESIGN.md wins**. For a pixel or a widget, `src/ui/ui_metrics.h` and [UI-SPEC.md](UI-SPEC.md) win over a duplicated table in DESIGN.md. An application window’s layout is the matching file in [ui/](ui/). Which directory owns a window or a menu is [APPS.md](APPS.md). When that file and an older path in DESIGN.md disagree, APPS.md wins.

## File map

| File | Purpose |
| --- | --- |
| [Description.md](Description.md) | Raw request (DJGPP, MGRX, four steps, planning-only). Do not overwrite. |
| [DESIGN.md](DESIGN.md) | Approved implementation contract (C structs, overlay rule, PR plan). |
| [SPEC.md](SPEC.md) | Product specification without every struct. |
| [DECISIONS.md](DECISIONS.md) | Locked architectural choices + remaining taste questions. |
| [BUILD-PLAN.md](BUILD-PLAN.md) | Sequential work items (PR1–PR13). |
| [TOOLCHAIN.md](TOOLCHAIN.md) | Pins, makedefs flags, Makefile target names. |
| [UI-SPEC.md](UI-SPEC.md) | Shared chrome, metrics, and widgets. An agent reads this before drawing. |
| [UI-AGENT-CONTRACT.md](UI-AGENT-CONTRACT.md) | Agent rules, current UI catalog, and verification checks. |
| [APPS.md](APPS.md) | Shell and hosted-window boundaries. One program. |
| [KYUSHIKI-BOOKMARKS-DRILLDOWN.md](KYUSHIKI-BOOKMARKS-DRILLDOWN.md) | Kyushiki bookmarks editor, shared PRP and WRP list, menu and storage. |
| [PRP-LEVEL-2-DRILLDOWN.md](PRP-LEVEL-2-DRILLDOWN.md) | Kyushiki PRP Level 2 features, negotiation, recovery and acceptance tests. |
| [PRP-PAGE-SWAP-DRILLDOWN.md](PRP-PAGE-SWAP-DRILLDOWN.md) | Kyushiki PRP page swapping, recovery and DOS memory measurements. |
| [PRP-PAGE-SWAP-COMPRESSION.md](PRP-PAGE-SWAP-COMPRESSION.md) | Proposed cache settings, compression measurements and DOS CPU trade-offs. |
| [PRP-DRILLDOWN.md](PRP-DRILLDOWN.md) | Kyushiki PRP Level 1 support alongside WRP, settings migration and acceptance tests. |
| [MGRX-APP-INVENTORY.md](MGRX-APP-INVENTORY.md) | Direct MGRX calls in application code and related host dependencies. |
| [ui/settings.md](ui/settings.md) | Settings window. |
| [ui/calculator.md](ui/calculator.md) | Calculator window. |
| [ui/search.md](ui/search.md) | Search window. |
| [ui/about.md](ui/about.md) | About and License windows. |
| [ui/info.md](ui/info.md) | Info window. |
| [DESCRIPTION-DRILLDOWN.md](DESCRIPTION-DRILLDOWN.md) | DESCRIPT.ION comments in Get Info and Total Commander multiline support. |
| [specs/01-bootstrap.md](specs/01-bootstrap.md) | Step 1 bootstrap MGRX and DJGPP. |
| [specs/02-ui-library.md](specs/02-ui-library.md) | Step 2 `finderui` (chrome + dummy window). |
| [specs/03-file-management.md](specs/03-file-management.md) | Step 3 live file manager. |
| [specs/04-file-viewer-editor.md](specs/04-file-viewer-editor.md) | Step 4 viewer/editor and About. |
| [specs/05-live-desktop.md](specs/05-live-desktop.md) | Post-v1 live volumes + `DESKTOP` folder. |
| [references/ui/*.png](references/ui/) | Authoritative look. Homage references, not shippable Apple art. |

## Visual spec (PNGs)

| PNG | What it specifies |
| --- | --- |
| `Desktop.png` | Checkerboard desktop, menu bar, right-column icons, Trash. |
| `Files Window.png` | Folder window chrome, info strip, icon view, scrollbars, grow box, zoom box. |
| `Multiple Files Window.png` | Overlapping windows; active striped title vs inactive white title. |
| `Menu.png` | Pulldown chrome (border, shadow, disabled Print). Item list is **not** copied item-for-item — see Key Decision 22. |
| `About Dialog.png` | Historical reference. Shipping About is a single column: icon, bold version, credits, MGRX, mode, physical memory and memory used by the program. No Apple marks. |
| `Alert Dialog.png` | Modal alert, icon, default OK ring. |
| `Confirm Dialog.png` | Two-button confirm (Cancel left, default right); selected-icon invert. |
| `Open Dialog.png` | SFGetFile homage (v1 directory control is a parent-walk button). |
| `Save dialog.png` | SFPutFile homage + filename field. |
| `Text Editor Or Viewer.png` | Document window; File+Edit menu bar while editor is frontmost. |
| `Scrollbar-display.png` | Idle scrollbar = white track; active = 50% dither + white thumb with black border. |
