# Step 2 — UI library (`finderui`)

Make UI like the reference images: menu bar, desktop icons, overlapping windows. This is a custom toolkit **on MGRX primitives, not GrGUI**.

Contract: [DESIGN.md](../DESIGN.md) § finderui. Metrics/chrome: [UI-SPEC.md](../UI-SPEC.md). PRs: [BUILD-PLAN.md](../BUILD-PLAN.md) **PR3–PR7**.

## Scope

Step 2 is **chrome**. Dummy/static folder-window content is enough. Live directories are Step 3 (PR8+).

- Backbuffer, event loop, patterns, `PC8x14` (PR3).
- Alert + Confirm **before** menus need them (PR4). Progress stays with file ops (PR12).
- Menu bar + pulldowns (PR5). File **chrome** matches `Menu.png`; **items** follow Key Decision 22. View menu: by Icon (checked) plus by Name/Size/Kind/Date (may stay disabled until PR9). Glyph: **12×12 DF monogram**.
- Window chrome, drag title, scrollbars, grow/close/zoom (PR6).
- Desktop icons, invert-on-select (PR7).

Do **not** use `GUIInit` / `grgui.h`. `INCLUDE_GRGUI=n`.

## Event loop (from DESIGN)

`plat_init` → `finder_set_mode()` → `GrEventInit` + `GrEventGenMmove(GR_GEN_MMOVE_ALWAYS)` + X11 `GrEventGenWMEnd(GR_GEN_YES)` → mouse cursor → backbuffer → `ui_init` / desktop / menus → wait when idle, poll while tracking → `ui_frame` full blit.

Hit-test front-to-back: pulldown → modal → window chrome → content → desktop icons → background.

## Widgets (v1)

Menu bar, pulldown, overlapping `UiWindow`, 16 px Mac scrollbars, grow/close/zoom, desktop `UiDeskIcon`, Alert/Confirm (`UiDialog`), push buttons with default ring. Caps: 32 windows, 16 folder windows, 32 desktop icons.

17th folder or 33rd window: Alert **“Too many windows to open.”** and refuse.

## Keyboard

Ctrl = Command. Alt opens the Apple menu with no row highlighted. Up, Down, Home, and End move through items that can run. Return runs the highlighted item. Ctrl+letter works while a pulldown is open. Esc closes menus / Cancel on Confirm.

**Icon walking (v1, lands in PR10 / Step 3):** arrows move selection on desktop and folder windows; specified in [UI-SPEC.md](../UI-SPEC.md) and [DESIGN.md](../DESIGN.md). Step 2 only needs menu shortcuts; walking is accepted in Step 3.

## Acceptance (chrome + dummy folder window)

- [ ] Menu bar: **12×12 DF monogram**, File, Edit, View, Special; File pulldown uses v1 command table (disabled Print dotted). Item list may differ from `Menu.png`. View menu lists by Icon (checked) and by Name/Size/Kind/Date (may be disabled until PR9).
- [ ] Alert and Confirm can be invoked and match [UI-SPEC.md](../UI-SPEC.md) dialog metrics.
- [ ] Desktop dither + right-column icons with labels; selected icon inverts icon + label (`Desktop.png`, `Confirm Dialog.png`).
- [ ] One **dummy** folder window: close, zoom, striped title, info strip, static icon cells, both scrollbars (thumb formula), grow box (`Files Window.png`). Need not list a real directory.
- [ ] Second window behind: inactive title (no stripes); overlapping (`Multiple Files Window.png`).
- [ ] Ctrl+W/Q mapped; Alt opens menus; Ctrl+letter still works while a menu is open.
- [ ] Looks like the reference PNGs at the metrics table, **not** like GrGUI.
