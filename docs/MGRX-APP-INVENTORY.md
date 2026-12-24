# Direct MGRX calls in Finder applications

At `a76e28d`, Finder applications made **266 direct calls across 22 MGRX
API names**. The toolkit migrations below reduced the count in tracked
`src/apps/` C sources and headers to **zero**. The backend still uses MGRX.

A site is one invocation explicitly written as code in a tracked `src/apps/`
C source or header. The count includes nested calls and source in conditional
branches. It reflects source occurrences before preprocessing. The
supporting-source totals use the same scan for the rest of `src/` and `sdk/`.

| Moved behind the toolkit | Former application sites | Current entry point |
| --- | --- | --- |
| `GrScreenX()`, `GrScreenY()` | 3 each, in Settings | [`ui_screen_width()` and `ui_screen_height()`](../src/ui/ui_draw.c#L12) |
| `GrFontStringWidth()` | 8, across CD Player, Text Editor, Kyushiki, Settings, and Sound Player | [`ui_text_measure()`](../src/ui/ui_draw.c#L346) |
| `GrMsecTime()` | 10, across Kyushiki, Picture Viewer, and Settings | [`ui_now_ms()`](../src/ui/ui_core.c#L1272) |
| `GrBlack()`, `GrWhite()` | 186 across 16 files | [`ui_color_black()` and `ui_color_white()`](../src/res/icons.c#L167) |
| `GrBox()` | 5 | [`ui_rect()`](../src/ui/ui_draw.c#L240) |
| `GrFilledBox()` | 6 | [`ui_fill_rect()` and `ui_fill_black()`](../src/ui/ui_draw.c#L178) |
| `GrLine()`, `GrHLine()`, `GrVLine()` | 15 | [`ui_line()`, `ui_hline()`, and `ui_vline()`](../src/ui/ui_draw.c#L246) |
| `GrGetClipBox()` | 3 | [`ui_clip_get()`](../src/ui/ui_draw.c#L150) |
| `GrEventCheck()`, `GrEventRead()` | 2 in Kyushiki | [`ui_poll_input()`](../src/ui/ui_core.c#L1278) |
| `GrPutScanline()` | 4 across Picture Viewer and Kyushiki | [`ui_draw_scanline()`](../src/ui/ui_draw.c#L184) |
| `GrNumColors()` | 9 across Picture Viewer and Kyushiki | [`ui_get_color_mode()`](../src/ui/ui_color.c#L4) |
| `GrAllocCell()`, `GrFreeCell()`, `GrSetColor()` | 4 in Picture Viewer | [Writable palette cells](../src/ui/ui_color.c#L29) |
| `GrAllocColor()`, `GrFreeColor()` | 6 across Picture Viewer and Kyushiki | [Shared colors](../src/ui/ui_color.c#L16) and [RGBA mapping](../src/ui/ui_color.c#L61) |
| `GrAllocColorID()` | 2 in Picture Viewer | [Direct-color row packing](../src/ui/ui_color.c#L71) |

## Dependencies visible outside the direct call list

- Eight application areas use `UI_SCREEN_W` and `UI_SCREEN_H` for window
  layout or drawing. Those macros now call the toolkit's screen accessors.
  The accessors read the current framebuffer dimensions on each call.
  [Screen metrics](../src/ui/ui_metrics.h#L6)
- Application windows register toolkit input callbacks and their menu shortcuts
  use Finder key IDs. The toolkit converts backend events and retains raw
  callback slots for old native bundles. Applications draw with `UiColor`
  and choose fonts with `UiFontFace`. The toolkit resolves those IDs to
  bitmap faces, including the editor's `PC8x14t`.
  [Toolkit input](../src/ui/input.h)
  [Window callbacks](../src/ui/finderui.h#L114)
  [Drawing interface](../src/ui/finderui.h)
- `ui_color_black()` and `ui_color_white()` follow Finder's dark-mode swap. Callers
  use `ui_hw_black()` and `ui_hw_white()` for physical colors such as the
  fullscreen picture background and Kyushiki's viewport background.
  [Theme and hardware colors](../src/res/icons.c#L139)
- Picture Viewer and Kyushiki use toolkit display-mode, palette, and
  scanline APIs. Picture Viewer owns its writable cells and updates their
  colors for the front picture. Kyushiki keeps shared palette references
  for its current image and polls toolkit input during downloads.
  [Display mode and palette](../src/ui/ui_color.c#L4)
  [Scanline drawing](../src/ui/ui_draw.c#L184)
  [Input polling](../src/ui/ui_core.c#L1278)
- The six DOS bundles marked `NativeABI=1` use the host's private window
  and drawing imports and have zero `Gr*` imports. Calculator and Sound Mixer
  use the public app SDK. The private import table retains deprecated raw
  input, font, color, palette, and scanline exports for older bundles.
  [Native import list](../src/host/native_imports.h#L1)
  [Native import resolver](../src/host/app_module.c#L196)
  [Public header](../sdk/finder_app.h)

## Calls in supporting sources

The supporting sources contain **809 sites across 81 API names**. These
include the shell, shared UI and resources, installer, and gallery. Shared
source files count once even when several binaries compile them.

| Area | API names | Sites | Files with direct sites |
| --- | --- | --- | --- |
| [File UI](../src/fileui/) | 5 | 29 | 3 |
| [App host](../src/host/) | 4 | 11 | 2 |
| [Installer](../src/install/) | 10 | 37 | 1 |
| [Platform](../src/platform/) | 8 | 10 | 2 |
| [Resources](../src/res/) | 15 | 28 | 3 |
| [Screen savers](../src/saver/) | 12 | 14 | 3 |
| [Finder shell](../src/shell/) | 41 | 181 | 10 |
| [UI toolkit](../src/ui/) | 49 | 356 | 12 |
| [UI gallery](../src/uitest/) | 16 | 143 | 1 |

## Verification

The source totals were checked against an independent `git grep` pass and
the names against the pinned MGRX headers. DJGPP `dxe3gen --show-unres`
confirmed zero `Gr*` imports in all six rebuilt native DOS bundles.
