# UI specification — finderui

This is the specification for drawing DOS Finder. Read it with the [UI agent contract](UI-AGENT-CONTRACT.md) before adding a window, a control, or a menu row. Pixel tokens live in `src/ui/ui_metrics.h`. Drawing lives in `src/ui/`. Product behavior (what a command does to a file) lives in [DESIGN.md](DESIGN.md). Individual window layouts live in [ui/](ui/).

When a number in this file and `ui_metrics.h` disagree, the header wins. When a PNG in [references/ui/](references/ui/) and this file disagree by 2 px or less, this file wins. Standard dialogs are centered on the live screen. Progress uses a fixed top anchor. Use the window catalog for application placement.

## How to build a screen

1. Pick a window kind from the table below. Call `app_window_create` from `shell/window.h` for Finder defaults and limits. The generic `ui_window_create` interprets no kind tags and starts without scrolling, grow, zoom, or information-strip capabilities. Set `has_grow` and `has_zoom` only when the window must resize.
2. Paint inside `ui_window_content_rect`. Use the primitives in this file. Do not draw a second frame, a second title bar, or a control the toolkit does not already have.
3. One control owns the keys. When no menu is open, the eligible front window's `capture_key` runs before menu shortcuts. Every window has a keyboard path to its interactive controls. Tab and Shift+Tab walk the local chain and wrap. Document initial focus and the default action for the window. Follow the [keyboard traversal rules](UI-AGENT-CONTRACT.md#5-keyboard-handling).
4. A second open of the same window raises the existing one. Remember-open-windows stores folders, documents, and pictures. It skips `UI_WK_DIALOG`.
5. Register policy through `UiHandlers` after `ui_init`. `src/ui/` does not call Finder, the editor, or a viewer.
6. Copy an existing layout in [ui/](ui/) when the new screen is the same kind of tool. Change metrics in `ui_metrics.h` when the token is shared. A private pad stays in that one file and is named.

Toolkit: custom finderui on MGRX. Do not use GrGUI. Paint with `GrBlack()`, `GrWhite()`, `icons_ega` for a swatch, and an 8 px `GrBitmap` pattern. Opaque icon pixels are the 16 EGA colors. Alpha below 128 is transparent. Default video is 640×480. Optional modes are 800×600 and 1024×768. `INSTALL.EXE` always opens 640×480.

## Do not invent

- A new ink, font, corner radius, button height, or scrollbar width.
- A push button that is square, or a pulldown that is rounded. `ui_draw_button` uses `UI_ROUND_R`. `ui_draw_popup` uses square corners and a dotted focus outline.
- A checkbox, group, or slider drawn a different size. The recipes below are the sizes Settings and Info already share.
- A modal that is not Alert, Confirm, Prompt, or Progress. A tool window is modeless.
- Apple marks, ROM fonts, or `ICN#` art. The menu glyph is `gfx/glyphs/df.png`.
- Direct calls from `src/ui/` into `src/shell/` or `src/apps/`.

`FINDER_INSTALL` still compiles the shared toolkit. That build keeps disk, alert, info, and error icons only.

## Application windows

| Window | File | Kind | Outer size |
| --- | --- | --- | --- |
| Settings | [ui/settings.md](ui/settings.md) | `UI_WK_DIALOG` | `UI_SETTINGS_W` × `UI_SETTINGS_H` (448×380) |
| Calculator | [ui/calculator.md](ui/calculator.md) | `UI_WK_DIALOG` | 146×229, from the keypad constants |
| Search | [ui/search.md](ui/search.md) | `UI_WK_DIALOG` | 600×420, minimum 360×220, grow and zoom |
| About, License | [ui/about.md](ui/about.md) | dialog, then `UI_WK_TEXT` | 360×222 (210 without the CPU line); license 560×320 |
| Info | [ui/info.md](ui/info.md) | `UI_WK_DIALOG` | 400×198 with General alone when Created and Modified are both shown, or 400×182 with the Date row. File attributes, Image, or Track below General is 400×276 or 400×260. File attributes and Image is 400×354 or 400×338. Sound is 10 px shorter at two rows and adds 16 px per MP3 tag shown. Comment adds 104 px, reduced in 10 px steps to a minimum of 64 px when needed. |

These windows follow the same primitives. Use a linked layout file when available; otherwise match the source, then the notes in `AGENTS.md`.

| Window | Source | Chrome |
| --- | --- | --- |
| Text editor | `src/apps/editor/editor.c` | `UI_WK_DOCUMENT`, 440×280, close, zoom, both scrollbars |
| Picture | `src/apps/picture/picture.c` | `UI_WK_PICTURE`, same chrome as a document |
| Sound | `src/apps/sound/sound.c` | `UI_WK_DIALOG`, 320 px wide, close, no grow or zoom |
| CD player | `src/apps/cd/cdplay.c` | its own dialog, close, no grow or zoom |
| Sound mixer | [ui/mixer.md](ui/mixer.md), `src/apps/mixer/mixer.c` | `UI_WK_DIALOG`, 240 px wide, close, no grow or zoom |
| Installer | `src/install/install.c` | one dialog, 640×480 only |

The UI gallery (`src/uitest/gallery.c`) showcases shipping icons and glyphs in **Icons and Glyphs** and working controls in **Controls** and related examples. Add new icons, glyphs, and controls to the gallery in the same change, using the shipping assets and control implementation. Follow the [gallery showcase rules](UI-AGENT-CONTRACT.md#1-component-behavior-and-rendering).

## Opening a window

A new window zooms open before it is drawn. Twelve dotted rectangles step from a small rectangle to the window frame. Three of those rectangles stay on the screen at once. Each step waits 1/60 second, so the zoom lasts 1/5 second. The small rectangle is the icon that was opened (32 px in icon view, the 16 px list glyph in list view). A window that was not opened from an icon starts from a 32 px square at the pointer. Bringing an existing window to the front does not zoom. Restoring saved windows at startup does not zoom. The outlines are drawn on the screen with XOR and erased before the window paints.

## Closing a window

Closing a window erases it, then plays that zoom in reverse. Twelve dotted rectangles step from the frame back to a small rectangle. Three stay on the screen at once, and each step waits 1/60 second, so this zoom also lasts 1/5 second. The small rectangle is the window's icon when that icon is on the desktop or in another open folder. When that folder is already closed, the rectangles go to the closest other folder window, measured from window center to window center, and land on that window's frame. A tie prefers the front window. With no other folder window open, they go to that volume's drive icon on the desktop. With none of those, the target is the rectangle the window opened from, or a 32 px square at the center of the frame. Quit does not zoom. A window closed because its folder was deleted does not zoom. The outlines are drawn on the screen with XOR and erased when the zoom ends.

## Reference pictures

| PNG | What to match |
| --- | --- |
| `Desktop.png` | Dithered desktop, menu bar, right-column icons, Trash at the bottom |
| `Files Window.png` | Folder chrome, info strip, icon grid, scrollbars, grow box, zoom box |
| `Multiple Files Window.png` | Overlap. Active title is pinstriped. Inactive title is white |
| `Menu.png` | Pulldown border, 2 px shadow, inverted title, dotted disabled row |
| `Alert Dialog.png` | Double-line frame, icon on the left, default OK ring |
| `Confirm Dialog.png` | Cancel on the left, default on the right, selected-icon invert |
| `Open Dialog.png` | File list. The directory control is a parent-walk button |
| `Save dialog.png` | Same navigator, plus the name field |
| `Scrollbar-display.png` | Idle track is white. Active track is 50% dither. Thumb is white with a black border |
| `Text Editor Or Viewer.png` | Document window |
| `file and folder info.png` | Info rows. Omit Version. Use the multiline Comment group |
| `About Dialog.png` | Historical only. Shipping About is [ui/about.md](ui/about.md) |
| `Folder structure.png` | Ancestor rows of the directory button |

Menu item lists are not copied from `Menu.png`. Each bar is built beside its window. `src/host/menubar.c` chooses the front bar. Finder-bar enablement is `src/shell/menu_state.c`. Which window owns which bar is [APPS.md](APPS.md). What each command does is [DESIGN.md](DESIGN.md).

## Tokens

Logical pixels. `UI_SCREEN_W` and `UI_SCREEN_H` are `GrScreenX()` and `GrScreenY()`.

| Token | Px | Use |
| --- | --- | --- |
| `UI_MENUBAR_H` | 20 | White bar. The 1 px rule is inside the 20 |
| `UI_MENU_PAD_X` | 8 | Gap before the first title |
| `UI_MENU_HILITE_PAD` | 4 | Title pill hangs this far past the glyphs. The pulldown shares that left edge |
| `UI_MENU_TITLE_GAP` | 12 | Gap between titles |
| `UI_MENU_ITEM_H` / `UI_MENU_SEP_H` | 16 / 6 | Row and separator |
| `UI_MENU_MIN_W` | 160 | |
| `UI_TITLEBAR_H` | 19 | |
| `UI_CLOSEBOX` / `UI_ZOOMBOX` | 11 | 8 px from the inner frame, 3 px from the title top |
| `UI_CLOSEBOX_INSET` / `UI_ZOOMBOX_INSET` | 8 | 1 px gap, 6 px stripe, 1 px gap |
| `UI_ZOOMBOX_INNER_W` / `_H` | 7 / 7 | Inner square shares the outer top-left. Its bottom sits on a pinstripe |
| `UI_ZOOM_MARGIN` | 2 | Inset of a zoomed window, below the menu bar |
| `UI_FRAME` | 1 | Outer black frame |
| `UI_INFOSTRIP_H` | 20 | Counts, then black / white / black |
| `UI_SCROLL_W` / `UI_ARROW` / `UI_GROWBOX` | 16 | |
| `UI_SCROLL_ARROW_DELAY` / `_REPEAT` | 250 / 50 | First repeat, then the repeat, in ms |
| `UI_SCROLL_THUMB_MIN` | 16 | |
| `UI_WINDOW_MIN_W` / `_H` | 128 / 80 | Default minimum from `ui_window_create` |
| `UI_SHADOW` | 2 | Drop shadow |
| `UI_ICON` | 32 | |
| `UI_ICON_LABEL_GAP` | 4 | Under the bitmap |
| `UI_ICON_LABEL_PAD_X` / `_Y` | 4 / 2 | Inside the caption plate |
| `UI_ICON_LABEL_H` | 24 | |
| `UI_ICON_GRID_W` / `_H` | 80 / 64 | Folder icon cell |
| `UI_ICON_VIEW_PAD` / `_X` | 16 / 40 | Top gap, and the first icon after it is centered in the cell |
| `UI_DESK_RIGHT` / `UI_DESK_GAP` | 24 / 8 | Desktop column inset and gap |
| `UI_DIALOG_FRAME` | 5 | 1 px black, 2 px white, 2 px black |
| `UI_DIALOG_W` | 420 | Alert and Confirm |
| `UI_DIALOG_H_ALERT` / `_CONFIRM` / `_PROMPT` | 140 / 140 / 160 | |
| `UI_DIALOG_ICON` | 32 | |
| `UI_DIALOG_ICON_X` / `TEXT_X` / `TEXT_Y` | 20 / 64 / 24 | |
| `UI_DIALOG_BTN_Y_OFF` / `BTN_GAP` | 28 / 16 | |
| `UI_BTN_H` / `UI_BTN_W` | 20 / 62 | |
| `UI_DEFAULT_RING` | 4 | 3 px ring plus 1 px white gap |
| `UI_ROUND_R` | 4 | Push-button corner radius |
| `UI_FIELD_H` | 16 | One-line field in a dialog |
| `UI_PROGRESS_W` / `_H` / `BAR_H` / `BAR_X` | 360 / 100 / 12 / 16 | `UI_PROGRESS_H` is the token. Copy and Move grow by the 12 px From/To step |
| `UI_BOOT_W` / `_H` / `BAR_X` | 360 / 108 / 24 | |
| `UI_PICKER_W` / `_H` | 420 / 280 | Save is taller by the name field |
| `UI_PICKER_LIST_H` | 16 | |
| `UI_PICKER_DIRBTN_W` / `_H` | 160 / 20 | |
| `UI_PICKER_BTN_W` | 80 | |
| `UI_LIST_ROW_H` / `UI_LIST_HEADER_H` | 16 / 16 | |
| `UI_LIST_ICON` | 16 | |
| `UI_LIST_COL_NAME` / `_SIZE` / `_KIND` / `_DATE` / `_COMMENT` | 200 / 72 / 98 / 72 / 200 | Date is ten characters. Comment is at most 200 px, and is omitted when the row is too narrow |
| `UI_DESK_PATTERNS` | 10 | |

Document windows open at 440×280. **Edit > Find** shows a 20 px Search bar under the title. **Edit > Replace** adds a second 20 px row, 40 px in all. Find while that row is open returns to the 20 px bar. The scrolling text then starts below that bar. A picture starts with the same frame and sizes it to the image and zoom within the available screen. A folder window opens at 400×280. The first folder or document window opens at (44, 42). Each later folder or document steps 24 px right and 20 px down. They share those steps. A step that already holds one of them, or that would leave that window's frame off the screen, is skipped. At most 32 windows, and at most 16 of those are folders. The next one alerts “Too many windows to open.” and is refused. Info has its own pool of 8, with the same alert.

Measure the app name's reserved space in the same geometry used for title
placement, menu hits, and pulldowns.

## Ink, type, and pattern

Paint black and white for chrome. A desktop color is one of the 16 EGA indexes through `icons_ega`. Ink on that desktop is black, or white when the background is black.

| Face | Where |
| --- | --- |
| `GrFont_PC8x14` | `ui_text`. Menus, titles, buttons, dialogs, field text, and field labels. File/Folder Info, About, Playback statistics, and the read-only IP information in Settings → Network use `PC8x8` labels and `PC6x8` values |
| `GrFont_PC8x8` | List headers, picker rows and drive line, About’s labels and year, slider end labels, playback time |
| `GrFont_PC6x8` | Icon captions, list rows, the folder info strip, the editor Search and Replace bar, progress detail lines, the boot status line, and About’s values. Cell is 6 px wide and 8 px tall |
| `GrFont_PC8x14t` | Editor and Finder License text. Light 8×14 cells |

| Pattern | Bits | Where |
| --- | --- | --- |
| Desktop | 8×8, default `AA` / `55`, ten choices | Screen-aligned. Settings picks the pattern and the EGA background |
| Title stripes | Six 1 px lines | Active title only. Not an 8 px bitmap fill. See Windows |
| Scroll track | `AA` / `55` | Active track. An idle track is white |
| Disabled text | `ui_draw_disabled_text` | Black glyphs, then white on every other pixel |

Selection of a 16-color icon remaps each opaque pixel to its EGA complement. Transparent pixels stay transparent. The caption becomes a black plate with white text.

## Primitives

Shared draws are in `src/ui/ui_controls.c`, `ui_draw.c`, `ui_field.c`, and `ui_scroll.c`. Use `ui_draw_checkbox`, `ui_draw_slider`, and `ui_draw_group`; application windows and the gallery call the same implementations. Do not copy a control recipe into a window or add a third size.

### Push button

`ui_draw_button(x, y, w, h, label, pressed, is_default)`.

- Face is `UI_BTN_H` (20) and usually `UI_BTN_W` (62). A label wider than that grows the width and stays on one line.
- Corners use `UI_ROUND_R`.
- Idle is a white face and a black label. Pressed is a black face and a white label. The pointer paints pressed only while it is inside the button.
- `is_default` draws a 3 px black ring and a 1 px white gap (`UI_DEFAULT_RING`). Leave that ring inside the window.
- The label is `PC8x14`, centered.
- `ui_draw_button_font` is the same face with a caller-supplied font. A NULL font is `PC8x14`. The editor Search and Replace bar passes `GrFont_PC6x8` and a 12 px height. It leaves `is_default` clear and draws a 2 px dotted outline for focus, because a 4 px default ring does not fit in the 20 px row. The Replace row uses that same button.

### Tab strip

Use `UiTabs` with `ui_draw_tabs`, `ui_tabs_hit` and `ui_tabs_release`.
The caller supplies stable ids, labels, selected id, a width cap and
optional close and add actions. Reserve 4 px on each side of the strip,
2 px between tabs, at least 24 px per tab and 20 px for Add. Leave the
gaps outside the clickable areas. Inset titles 10 px from the sloped
sides, reducing the inset to 6 px on narrow tabs.
The strip is 20 px high. The selected tab has black PC6x8 text on white
and joins the content below. Inactive tabs sit 2 px lower with black text
on light gray. Use sloped sides and a single baseline that opens under
the selected tab. Anchor Add 4 px from the right edge of the strip
regardless of tab count. Edit the
artwork in `gfx/glyphs/tab_add.png` and `gfx/glyphs/tab_close.png`.
Press and release on the same action and id to activate. A drag away
or removal of that id cancels the gesture. See Controls in the gallery.

### Popup button

`ui_draw_popup` is the same face with square corners and `gfx/glyphs/down.png` on the right. Four pixels sit between the glyph and the right border, and between the label and the glyph. A pressed face inverts the glyph.

When the popup button has focus, draw a single dotted outline 2 px outside
the face, leaving one clear pixel between the face border and the outline.
Disabled popup buttons omit the outline.

The list covers the button. The click that opens it does not choose a row. A drag onto a later row, or a later click, does. Esc or a click outside closes the list and consumes that click. Up, Down, Home, End, and Return move in the list. Any other key is consumed while it is open. A chosen row blinks with the menu blink count before the list closes and the choice is applied. Off does not blink. Esc and a click outside do not blink.

An open Settings list marks the current row with `gfx/glyphs/check.png`, 2 px inside the left edge. Every label starts after that square. A highlighted row inverts the check. The Open/Save ancestor list keeps folder and volume icons and does not draw the check.

`UiWindow.pop_open` and `pop_dismiss` host the list. `ui_dismiss_popups` closes it. The menu bar, the clock, and a shortcut dismiss it first. Idle mouse moves still reach `event_content` so the loop can wait.

Window pulldowns use `ui_choice_popup_layout` and set `pop_x`, `pop_y`,
`pop_w`, `pop_h`, and `draw_popup`. Their lists use PC8x14 and paint after
the window content, clipped to their rectangle plus the 2 px shadow.
A list opens downward from its button, shifts up when it reaches the
screen bottom, and can extend beyond the window frame. It stays below
the menu bar. When the rows exceed the available screen space, the list
shows whole rows between top and bottom scroll arrows. Click an arrow to
move one row and keep the list open. At either end its arrow is dotted
and does nothing. Menu-bar menus and submenus use the same arrow strips.
A point on the overlay reaches the owning
window even outside its frame. Escape or an outside click closes it and
redraws its old rectangle. The Open/Save picker uses the same overlay
behavior through its separate modal surface.

### Multiline field

Use `ui_area_draw` and `ui_area_event` for the [Info comment](ui/info.md#comment-group)
and gallery samples. Use the same border, caret, selection, editing history
and word navigation as a text field. PC6x8 cells use a 10 px row pitch.
Reserve 16 px on the right for the vertical scrollbar only on overflow.
A wrapped row break is visual. Enter inserts an LF. Read-only fields
permit selection and Copy, with a normal pointer and no insertion caret.

### Text field

`ui_field_draw`, `ui_field_key`, `ui_field_press`, `ui_field_drag` in `src/ui/ui_field.c`.

- White fill, 1 px black border. The default cells are `PC8x14` (8×14). `face`, `cell_w`, and `cell_h` override that cell. NULL and zero keep the default. The editor Search and Replace fields use `PC6x8` at 6 by 8 inside a 12 px row. The two fields are the same width. Their labels, **Search** and **Replace**, are `PC6x8` and share one right edge.
- Keep the 1 px border identical in both focus states. The caret or inverted selection shows text field focus. Omit an extra focus ring around the field or its surrounding control while the field owns focus.
- The caret is a 1 px vertical line when the field is focused and the selection is empty. Blink follows Settings → Keyboard → Blink rate. Off leaves the caret visible.
- The selection inverts only while `focused` is set.
- Home/End and Ctrl+Home/End move to the ends of the field. `ui_field_key` returns 0 for Up and Down. The focused window may use those keys for local navigation or ignore them. Desktop navigation requires desktop focus.
- Drag to select text, double-click to select a word, or extend the selection with Shift+Left/Right or Shift+Home/End. Delete and Backspace remove the selection. Ctrl+A selects all. Ctrl+X, Ctrl+C, and Ctrl+V use the text clipboard (`plat_clip`). Follow the [text editing and keyboard ownership rules](UI-AGENT-CONTRACT.md#5-keyboard-handling) for routing and masked fields.
- Ctrl+Left/Right uses the text editor's word boundaries. Shift extends the selection with character, word, or endpoint movement. Ctrl+Z undoes an edit in the focused field. Ctrl+Y or Ctrl+Shift+Z redoes it. A field keeps up to eight edit groups and restores the caret and selection with the text.
- Ordinary fields have a 256-byte ceiling (`UI_FIELD_N`). Each field supplies its buffer capacity to `ui_field_set`; the installer explicitly uses a 13-byte buffer and short-name policy. A name field scrolls horizontally. It does not widen the window.
- For longer values, `ui_field_set_long` accepts up to `UI_LONG_FIELD_N`
  (512 bytes including the terminator). Keep a separate `UiLongHistory`
  alive for each such field. Kyushiki uses 480-byte buffers for its
  address and bookmark URL. Both retain all eight undo groups.
- Hover over the visible editing area shows the I-beam before the field has focus. Wire the cursor callback and use the same hit area as caret placement. See [editable field hover](UI-AGENT-CONTRACT.md#4-mouse-cursor-usage).

### Checkbox

12×12. White fill, 1 px black border. Checked draws both diagonals from `(x+2, y+2)` to `(x+9, y+9)`. The label is `PC8x14`, 8 px to the right of the box in Settings. Info uses `PC8x8`, 6 px to the right, centered on the box. The hit target includes the label.

While pressed inside, the box fills black and its mark is white. Release inside toggles it.

Use the [dotted focus outline](UI-AGENT-CONTRACT.md#1-component-behavior-and-rendering) for the focused checkbox. Draw one rectangular outline with alternating black and white pixels, outset by `UI_DEFAULT_RING`. Button rings keep their own treatment.

### Group

`ui_draw_group` draws a 1 px dotted frame, alternating one black pixel and one white pixel. The dots stay aligned to the group when the window moves. The title is `PC8x14`, drawn 7 px above the top edge, with a white gap so the border does not strike the letters. Settings wipes from `x+6` and draws the title at `x+10`. Info calls `ui_draw_group_font` with `PC8x8`, which seats the title at half the cell height (4 px). Do not put a second frame around the page.

### Slider

Track is one horizontal black line, 120 px (`SET_TRACK_W`) in Settings, at `y+10`. The thumb is a white 11×16 box with a black border. `tx = x + value * (track - 11) / last`. End labels are `PC8x8`. Left and Right change the step. Home and End go to the ends. The value text sits to the right of the fast label.

### Icon and caption

Hidden files and folders use a 50% checkerboard on both icon sizes in Files windows, on the desktop, in Open and Save lists and in Search results. Draw pixels where the sum of the icon-relative coordinates is even. Leave the other pixels untouched. Invert the drawn pixels on selection as usual. Draw lock badges and text at full strength.

`ui_icon_blit` is 32×32. `ui_icon_blit16` is 16×16. `ui_draw_label` centers a `PC6x8` caption under the bitmap at `UI_ICON + UI_ICON_LABEL_GAP`. A name wider than `UI_ICON_GRID_W` wraps on the first space, or hard-cuts at 15 cells and ends with `...`. The plate always has 4 px horizontal and 2 px vertical padding, selected or not, so the desktop dither does not touch the letters. A desktop caption slides horizontally so the plate stays on the screen. A caption in a window stays under its icon and clips with that window. The icon is centered in its cell, so that caption keeps the same gap on the left as the icon has above it. The dirty rectangle, the click target, and the marquee are the bitmap union that plate, including a two-line caption wider than the icon cell and a desktop caption after it slides.

### List

White body. Header is 16 px, `PC8x8`, with a 1 px rule under it and vertical rules between columns. Underline the full active sort label and draw a 5×3 triangle 4 px inside the column's right edge. The triangle points up for ascending and down for descending. Rows are 16 px, `PC6x8`, with a 16×16 icon in the name column. Paint the header after the rows, and clip the rows to the body, so a scrolled row cannot cover the titles.

A selected row inverts the full row. There is no second focus ring on the row. Clicking a header sorts. The first click on a column sets ascending. The same column toggles direction. Folders stay above files in either direction.

A framed list of rows always reserves the 16 px scrollbar on its right and draws it on every paint. The rows stop before that strip. When every row fits, the track is white and there is no thumb. Manage Connections, the installer drive list, Open/Save, Search results, the Settings section list, and the About memory list are framed lists. A popup choice list is not.

### Scrollbar

`ui_draw_vscroll`. Width 16. Arrow buttons are 16 px. The thumb is `max(UI_SCROLL_THUMB_MIN, track * visible / content)`, white with a 1 px black border. In windows, lists and pickers the thumb shares the track sides and any touching arrow border. When the content fits, the track is white and there is no thumb. When it does not, the track has staggered EGA dark gray dots on EGA light gray. Dots repeat every 4 px horizontally on every row, offset 2 px between adjacent rows (bitmap rows `22 88`).

Page click steps by `visible - 16` on a pixel bar, or by one less than the visible rows on a framed list. Arrow click steps 16 px on a pixel bar, or one row on a framed list. Holding an arrow repeats until that end or the button is released: 250 ms, then every 50 ms. The held arrow is black and its triangle is white. The thumb stays white. A framed list always draws the bar. The Settings page omits its bar when the page fits.

**Show contents while scrolling** (`FINDER.INI` `livescroll`, default on) moves a folder, a picture, a document, the license text, or a framed list with the thumb. That list is Open/Save, Search results, Manage Connections, the installer drive list, or the Settings section list. Off, the thumb moves and the content jumps on release. Arrow clicks and page clicks still move on that click.

A window can opt into movement and three-button events with
`ui_window_set_pointer_input`. The active window receives events over
its visible area and during its own button capture. Menus, popups and
modal input keep priority. Returning zero leaves the event for normal
Finder handling. Closing the window clears the callback.

**Scroll with the mouse wheel** (`FINDER.INI` `wheel`, default on) is the Mouse-page checkbox under Double-click. One notch scrolls the view under the pointer and does not raise that window. A folder list, Search results, an Open/Save list, Manage Connections, and the installer drive list move three rows when the pointer is over that list. Icon view moves one icon row. A document, a picture, the license window, or the Settings pane moves 48 px. The Settings section list moves one of its rows. The content moves on the notch. Off, a notch does nothing.

Window controls share a single 1 px line with the outer frame. This applies to the horizontal bar at the left and bottom, the vertical bar at the right and the grow box at the right and bottom. Arrows and thumbs share adjoining borders. The 16 px control areas exclude the outer frame. For an embedded list flush with the right window frame, use `ui_draw_window_vscroll`.

The grow box keeps its full 1 px outline with either, both, or neither scrollbar present. Each adjoining scrollbar shares that outline as its end border. A window with only a vertical scrollbar can put the grow box directly below the bar, leaving the full height available to the rows beside it. A list drawn inside a dialog stops its down arrow `UI_GROWBOX - UI_FRAME` short of the bottom when that window has a grow box.

## Windows

Overlapping. The front window draws six 1 px black pinstripes, the close box, the zoom box, and a white lozenge around the centered title. A long title ends with `...`. A back window has a white title and hides both boxes. A click on a back window brings it forward. A click on the hidden close or zoom rect starts a title drag. It does not close or zoom.

The six lines start 3 px under the top frame, one white pixel apart. They stop for the title and for a 1 px gap around each box. A 6 px piece of each line sits between the frame and each box. The lines are window-aligned. They are not the screen-aligned `FF`/`00` bitmap. The bottom line sits one pixel lower than `Multiple Files Window.png`.

Close and zoom are press-inside, release-inside. While the pointer is down inside either box, that 11×11 control is the pressed glyph: a full black border, a center column broken by a 3×3 white gap, and a two-pixel diagonal tick in each interior corner. Dragging outside restores the idle box. Idle close is an empty square. Idle zoom is the 7×7 inner square.

Title drag and the grow box draw the same dotted rectangle as the window zoom: one pixel on, one pixel off, aligned so `(x + y)` is even, XOR with white on the screen (`GrXorModeColor(GrWhite())`). The window moves or changes size on release. The outline cannot cross above the menu bar. **Show window while dragging** (`livedrag`, default off) moves and resizes the real window on every step and draws no outline. The size is clamped to the window minimum, to `max_w` and `max_h` when those are set, and to the screen. A picture sets that maximum from the chosen size: half, full, double, or the largest fit. Fill screen does not set one, because the picture scales to cover the frame. Fit sets the content aspect, and a smaller frame shrinks so the picture fills it. Zoom fills the screen below the menu bar with `UI_ZOOM_MARGIN` on every side and remembers the previous rect. An axis limited by `max_w` or `max_h` stops at that size and keeps its place. A second click, or a title drag of a zoomed window, restores that rect and then moves it. Window → Maximize and Window → Restore call the same toggle. The row is enabled when the front window has a zoom box.

Folder info strip (`UI_INFOSTRIP_H`): `N items`, `X in disk`, and `Y available` in `PC6x8`, left, center, and right, with an 8 px pad. A read-only folder or drive draws `gfx/glyphs/folder_lock.png` at the left pad, before the count, with 4 px after the glyph. The strip does not invert that glyph. The Trash folder, and every folder inside it, draws `gfx/glyphs/folder_trash.png` in that place, the same 8×8 size as the lock. The strip does not invert the can. Icons inside that window do not draw a second lock. A read-only file or folder in a window that can be written draws `gfx/glyphs/icon_lock.png` at the lower right of the 32×32 icon. In a list, a folder draws `folder_lock.png` and a file draws `gfx/glyphs/icon_lock_16.png`. A selected icon inverts the badge. A floppy or CD-ROM that has not been listed leaves the center and the right of the strip blank.

Clicks on the title, the boxes, the scrollbars, the grow box, and the info strip are chrome. They do not start a marquee.

After **Edit > Find** or Ctrl+F, a document window uses that same 20 px band for Search (`fixed_top` = `UI_INFOSTRIP_H`). **Edit > Replace** or Ctrl+R sets `fixed_top` to twice that and adds the Replace row under Search. Choosing Replace again closes the bar. A Search-only bar gains the Replace row. Find, while the Replace row is open, sets `fixed_top` back to `UI_INFOSTRIP_H` and hides Replace. The band is white. The Search and Replace labels, both fields, the buttons, and the checkbox labels are `PC6x8`, and the same two rules close the bottom of the header. It is `fixed_top`. The scrolling text starts under the band. The caret that blinks is the focused field, or the document caret when the document has focus. Blink Off leaves that caret steady.

`fixed_bottom` reserves that many pixels under the scroll viewport and inside the content. Zero leaves the viewport on the bottom frame. A vertical-only scrollbar already stops above the grow box. A footer at least `UI_GROWBOX` tall takes that place, so the scrollbar ends on the footer instead of stopping short a second time. The window paints the band through `draw_footer`.

## Menu bar

The bar is the full screen width and 20 px, at (0, 0). The DF glyph is first. The desktop and folder bar then draws File, Edit, View, Window, and Special. A document or Calculator draws File, Edit, and Window. A picture draws File, Image, and Window. A sound window draws File, Controls, and Window. A CD window draws File, Controls, Tracks, and Window. Each of these bars ends with Help. The DF menu is About DOS Finder, a separator, pinned apps, Applications, a separator, Settings, Search (Alt+F7), DOS Command Shell, a separator, and Quit to DOS (Ctrl+Q). Applications lists installed apps. An empty list is one disabled Empty row. Open Applications Folder is a button under DOS-finder menu on the Applications page of Settings. The gallery DF menu is About, Boot screen, and Quit. The installer has its own menu bar.

The active program title is hidden by default. Set `menutitle=1` in `FINDER.INI` to show it after the DF glyph in regular `PC8x8`, centered vertically in the bar. It reads **DOS-Finder** unless the app opts in to displaying its name. The title has no menu action.

The clock is on the right, only as wide as its text. The default is local 24-hour `HH:MM`. A click switches to `DD-MM-YYYY`. Another click switches back. That choice is not saved. **Show seconds** appends `:SS` while the time is showing. A click while a pulldown is open dismisses the menu and does not toggle. A time change blits that rectangle alone and does not mark the screen dirty.

A pulldown opens on click and stays open after release. The same title toggles it. The panel is white, 1 px border, 2 px shadow drawn first. Its left edge lines up with the inverted title pill (`UI_MENU_HILITE_PAD`), not with the word. `UI_TRACK_MENU` is set only while the button is down. Leaving it set after release busy-polls. A row can open one submenu beside that row. That row draws `gfx/glyphs/submenu.png` in the shortcut column, with the same 12 px right inset as a shortcut. A highlighted row inverts it. A pulldown taller than the space under the menu bar scrolls, including with the wheel. A menu that fits keeps its natural height.

Disabled rows are dotted. The highlighted row inverts. A disabled row beeps and does not run. Ctrl+letter runs and closes the menu. Alt opens the DF menu with no row highlighted. Left and Right switch menus and clear the highlight. Up and Down move the highlight, skipping separators and disabled rows. With nothing highlighted, Down selects the first row that can run and Up selects the last. Home and End jump to those ends. Return runs the highlighted row. Return with nothing highlighted does nothing. Esc closes.

A shortcut is the text `Ctrl+` and the letter, with 12 px of clear space to the right of the letter. A function key is the key name (`F2`, `F5`). Delete is `Del`, and Space is the word `Space`, with the same inset. The check is `gfx/glyphs/check.png`, 2 px inside the left edge. Every label starts 2 px after that square, checked or not. A highlighted row inverts each opaque check pixel. Menu labels are at most 31 characters. The gallery sample shortcut is `Ctrl+Q`.

Window starts with Maximize, then Desktop, then a separator. When the focused window is zoomed, the first row reads Restore. Open windows follow in front-to-back order. A check marks the focused window or Desktop. Choosing a window row raises it. With no open windows, the list after the separator shows a disabled Empty row.

Desktop focus is `active_win == -1`. Keep that when a window is still at the top of the z-order. The menu bar returns to the Finder bar. That window’s title goes inactive.

A chosen menu row blinks before it runs. The same count blinks a chosen row in every popup list. The count is Off, 1, 2, or 3 (`FINDER.INI` `menublink`, default 3). One blink is 50 ms normal and 50 ms inverted. Shortcuts, disabled rows, separators, Esc, and a click outside do not blink.

## Standard modals

New and Edit save forms use [Save, then Cancel](UI-AGENT-CONTRACT.md#2-window-and-component-placement) in their footer.

All of these use `UI_DIALOG_FRAME` and the 2 px shadow. Alert, Confirm, and Prompt are centered. Progress is horizontally centered and anchors its body at `UI_PROGRESS_Y` (42 px). Alert, Confirm, and Prompt stay open after an outside click and beep.

Text wraps on spaces and on newlines. Measure only the current span. The wrap width is the inner width minus `UI_DIALOG_TEXT_X` minus 16. Stop above the button row, and above a prompt field.

Confirmation and prompt rows put Cancel first on the left, alternate actions
in the middle, and the confirmation last on the right. Button labels have
8 px padding on each side; the existing width is the minimum (90 px for
three-button confirmations, otherwise `UI_BTN_W`). Widen the dialog when
needed to fit the row without overlap. Keyboard traversal follows the visual
order. Open/Save/Select file pickers keep their existing button column.

- **Alert** (`ui_alert`, `ui_error`). One default OK. Enter is OK. Information uses `info.png`. An error uses `error.png`. Confirm and Prompt keep `alert.png`.
- **Confirm** (`ui_confirm`, `ui_confirm3`, `ui_confirm4`). Cancel is the left result. The ring starts on the default, on the right. Tab, Right, and Down move to the next button. Left, Up, and Shift+Tab move to the previous. The row wraps. Return uses the button that has the ring. Esc cancels. A single OK does not move.
- **Authenticate** (`ui_authenticate`) uses the Confirm frame, fixed
  yellow key, a title and wrapped description. Username stays visible.
  Password shows one star per character and blocks copying. The optional
  third argument, `initial_user`, prefills Username. When it contains text,
  focus starts in Password. Shift+Tab returns to the selected username.
  With `NULL` or an empty string, focus starts in Username.
  Password always opens empty.
  Tab and Shift+Tab cycle through the two fields, Cancel
  and Login. Enter in a field chooses Login. Esc cancels. Only Login
  supplies output. Dismissal clears both fields and their edit history.
  The optional idle callback returns zero to dismiss a stale request.
- **Prompt** (`ui_prompt` and the name and volume helpers). Confirm chrome plus a field. The field starts focused and keeps its editing keys. Tab and Shift+Tab walk the field and available buttons. Return in the field accepts a valid name on the default button. Clicking a button focuses that button. Esc cancels. An empty or invalid name beeps and stays open. The field holds one path component and scrolls.
- **Progress** (`src/ui/ui_progress.c`). Copy, Move, Delete, and Discovering. The headline is the verb plus “N of the M files”. Copy and Move show From and To, with the colons in one column. Those two lines are 12 px apart, and the window grows by that step. Delete and Discovering show one “File :” line. Cancel sits on the bar’s row at the right. Discovering fills the bar with EGA light gray and black 1 px diagonal lines, spaced 8 px apart, moving right by 1 px every 100 ms inside the black frame. All progress detail lines (File, From, To, or load step) use PC6x8; the headline stays PC8x14. The path lines are drawn 1 px to the right of the headline cell so their ink shares the headline’s left edge. Search uses the same window with the headline “Found in N of the M files.” A path wider than the text inset (width minus 24) is cut from the middle. That character budget uses the PC6x8 cell, the same face as From, To, and File. Pump events. Do not call `GrEventWait` with a timeout. Redraw the window when it opens, when the line count, the bar kind, or Cancel changes, when it closes, and at most every 500 ms between those. Every update stores the latest counts and paths; a skipped paint shows them on the next redraw. Discovery stripes still advance 1 px per 100 ms of elapsed time, applied on that redraw, so a 500 ms refresh moves them 5 px. Opening a picture that runs for a second or longer uses this window. The headline is Opening and the file name. The next line is the step (Reading the file, Decoding the picture, Preparing the picture, or Mapping colors). The bar is how far the whole load has gone. Cancel is enabled only while the load can stop. A click, Esc, or closing the window stops that load and leaves the previous picture in place. While the load cannot stop, Cancel is drawn disabled, and those clicks do nothing. A load that finishes sooner keeps the hourglass and does not open the window. A headline wider than the text inset is cut at the end.

### Open, Save, and choose folder

`src/fileui/picker.c`, using generic toolkit controls and a modal surface. Directory popup, drive line, file list, and Drive / Desktop / Open, Save, or Select / Cancel. Desktop, directly under Drive, opens the Desktop folder. Save adds “Save this document as:” and a scrolling name field. One control owns the keys. Tab walks the directory button, the list, the Save name, Drive, Desktop, the action, and Cancel. On a button, Right and Down move next and Left, Up, and Shift+Tab move back. While the Save name is focused, the ring stays on Save and Return still saves. Up and Down stay in that name. A click selects a row. A double-click or Return on a folder opens it and leaves the dialog up. In choose-folder, Select confirms the folder on screen. The list uses the scrollbar rules above. With **Show contents while scrolling** off, the thumb moves and the rows jump on release.

### Boot

After the mode is set, the desktop pattern fills the screen and a centered dialog-chrome panel (360×108, double frame, 2 px shadow) shows the 32×32 program icon, “DOS Finder”, a `PC6x8` status line, and a determinate bar. Later steps dirty only the status line and the bar. The panel is gone before the first desktop frame.

## Desktop and folder interaction

Desktop icons stand in a right column. Volumes first, then the `DESKTOP` folder, then Trash at `UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4`. The Trash icon shows paper in the can while any Trash folder has something in it, and the empty can when every Trash folder is empty. Overflow wraps left. Hard disks, floppies, and CD-ROM drives each have their own 32×32 icon. Drive icons do not draw the lock badge.

Arrows move the selection. Shift extends. Enter or Ctrl+O opens the primary item. Esc clears the selection. The first arrow with nothing selected picks the first item. Walk the desktop when it has focus. Walk the folder when it owns the keys. A document uses the editor keys. Alt+Tab and Ctrl+Tab switch windows, with Shift for reverse order. Plain Tab is available to the focused window or modal. Tab and Ctrl+I share key code 0x09, so Get Info runs only when Ctrl is held.

Icon view can marquee. List view cannot. The marquee is that same dotted XOR rectangle, drawn on the screen. Shift-click selects the range from the anchor. Ctrl-click toggles. Ctrl+Shift-click adds the range. A drag of 4 px or more from a selected icon is `UI_TRACK_DRAG_ICON`. One selected icon draws the dotted XOR outline of its 32 px art, centered on the pointer. The caption under it is outlined with the same plate `ui_draw_label` fills. Several selected icons draw one outline each. Each outline sits where that icon sits, shifted by how far the pointer has moved since the press. The caption under each of those icons is outlined the same way. Several list rows outline each 16 px icon and do not outline the names. Outline shapes outside the screen are skipped. The drop still applies to the whole selection. An icon with no art keeps a rectangle. The outline is the opaque pixels that touch transparency, and only the pixels whose `(x + y)` is even. Under 4 px is a click. No modifier moves on the same volume and copies across. Ctrl forces a copy. Drop targets, front to back, are Trash, a desktop volume, a desktop folder, a folder icon, folder-window content, and the empty desktop. Anything else cancels. A drop into the folder that already holds every source also cancels, including that folder's window and an empty desktop. Dropping on Trash asks, then moves each hard-disk item into the Trash folder at the root of that item's disk. The folder is created on that move. Startup does not create an empty Trash folder. It does not delete that item. A file inside a zip is deleted after confirm. A floppy or CD-ROM is refused. File → Delete asks, then does that same move for a hard-disk file or folder. A zip entry, a floppy, and a CD-ROM are deleted after confirm. Shift+Delete asks, then deletes the selection. A hard-disk file or folder is removed and is not moved to the Trash.

List and icon Page Up, Page Down, Home, and End move the selection and reveal it. The rules are in `src/shell/folder_view.c` and `src/shell/app.c`.

## Redraw

`ui_frame` paints damaged rectangles into the backbuffer and blits those rectangles with `GrMouseBlock`. `ui_mark_dirty` invalidates the screen. `ui_invalidate` names a rectangle. A move includes `UI_SHADOW`. A window whose rectangle and shadow are fully covered by higher windows adds no damage. Picture drawing walks only the clipped rows and columns. The clock blit runs after the frame and does not set `dirty`. A caret blink invalidates only the caret. Do not full-repaint for a clock tick or a caret blink.

Wait when idle. Poll while tracking, while a menu is open, and while Progress is up. Cursors are software `GrCursor`s: arrow, I-beam, hourglass (`UI_CUR_WAIT`), the progress arrow (`UI_CUR_PROGRESS`), and a pointing hand (`UI_CUR_HAND`)
over Help links. Switch with erase, `GrMouseSetCursor`, then display.

## Shared control implementation

Repeated controls are drawn by `src/ui/ui_controls.c`: X-mark checkboxes,
horizontal and vertical sliders, glyph buttons, disabled buttons and popup
faces, and choice lists. Application windows supply values, labels, layout,
focus order, and actions. Reuse the same drawing, hit testing, and input
behavior across callers, including the gallery and installer. Document
any shared variant in the [UI agent contract](UI-AGENT-CONTRACT.md#1-component-behavior-and-rendering).

Choice lists share the check column, vertically centered labels and marks,
and clipped labels. Row height is supplied by the caller. The one-pixel
frame is not selectable. A scrolled list returns absolute item indices.
Disabled controls use one screen-aligned white stipple and never draw a
pressed face. A disabled glyph button stipples only the glyph; a disabled
popup face stipples its interior. Sliders share pointer-to-value mapping
and keyboard stepping. They use an 11-pixel thumb, clamp to their range,
and put zero at the left or top. The caller chooses continuous values or
nearest-step snapping and supplies any reversal, as when volume is
highest at the top. Color and pattern swatches share the same selection
frame and dotted focus outline.

## Application policy boundary

`UiWindow.kind` and `context_tag` are opaque application values. The
window defaults and 16-folder limit live in `src/shell/window.c`. The
raw toolkit window pool has sixteen slots and returns failure when full;
the application chooses the error message. `has_scroll`, `has_grow`,
`has_zoom`, `has_info`, wheel steps, and `content_cursor` explicitly select
chrome and input behavior. A callback can override wheel or cursor handling.

`src/fileui/` owns filesystem presentation: LFN/8.3 and volume-label field
filters and final validation, file-type icon selection, file/folder pickers,
removable-media notification, and file-operation progress text. Picker
seeding uses any live window's location callback, regardless of kind, and
falls back to `C:/` in this filesystem layer. A file path seeds its parent
folder. The toolkit does not acquire
folder models or interpret paths and operation names.

Plain fields accept ordinary single-byte text within their explicit
capacity. Optional `accept`/`accept_ctx` callbacks validate edits, and
`ui_prompt_field` accepts a separate final validator. Keyboard timing has
standalone toolkit defaults; Finder applies saved preferences explicitly.

Progress receives an owner identity, preformatted text lines, a numeric
range, indeterminate state, and cancellation availability. The filesystem
adapter formats Copy, Move, Delete, Extract, Compress, and Search; picture
loading supplies its own status messages. Unrelated owners cannot replace
an active panel. Updating its lines preserves cancellation already taken.

Menus, information strips, and desktop icons accept generic glyphs for
title marks, leading marks, and badges. Resource declarations live in
`res/resources.h`; the application chooses the DF and lock art. Desktop paths, volume/folder/Trash metadata, and drag destinations live
in application models and controllers. They set only the desktop highlight
index in the toolkit; it does not decide which file-manager targets accept
a drop.

Application modal surfaces supply draw, hit-test, cursor, and wheel
callbacks. `UiHandlers.event_filter` offers events to application policy.
`ui_dispatch_overlay` routes an overlay gesture while the modal remains
open and drawable. Help uses this path without changing modal ownership.
