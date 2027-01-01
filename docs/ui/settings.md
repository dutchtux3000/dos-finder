# Settings

Modeless window in `src/apps/settings/settings.c`. `FINDER.INI` stays `src/shell/prefs.c`. Opened from the DF menu on the Finder, editor, picture, and calculator bars. A second **Settings** raises the existing window. The gallery and the installer do not link this file.

Follow [UI-SPEC.md](../UI-SPEC.md) for the button, popup, field, checkbox, group, slider, and scrollbar. This file is only the layout and the draft.

## Frame

`ui_window_create(UI_WK_DIALOG, "Settings", …)` at `UI_SETTINGS_W` × `UI_SETTINGS_H` (448×380), centered. If the top would sit above the menu bar, clamp it to `UI_MENUBAR_H`. `has_grow` and `has_zoom` stay 0. `min_w` and `min_h` are the same size. Close box only.

The fixed window contains two independently scrolling panes, a separator, and a footer.

- A framed icon column on the left, `SET_COLUMN` (96) wide, from `SET_MARGIN` (8) under the title to the separator. Seven 72 px rows: General, Applications, Screen, Mouse, Keyboard, Date and Time, and Network. The 84 px frame includes a standard 16 px scrollbar; icons and labels use the remaining width. Each row has a 32×32 settings icon and a centered `PC6x8` name. Applications wraps as Applica / tions. Date and Time wraps its label over two lines and uses its own calendar-and-clock icon (`gfx/icons/settings_datetime.png`). The Applications icon is `gfx/icons/settings_applications.png`. The chosen row inverts. Rows clip inside the list and cannot be clicked outside it. The column is the first stop in every Tab chain. The section list draws no focus ring; the selected row stays inverted and keyboard navigation still works. Wheel, scrollbar arrows/repeat, track paging, and thumb dragging scroll the list independently of the right pane. Thumb dragging follows **Show contents while scrolling**. Keyboard selection reveals the selected row.
- A right pane. Groups start at `SET_MARGIN + SET_COLUMN`. The pane width leaves `UI_SCROLL_W` and 8 px for the scrollbar. The scrollbar is drawn only when that page is taller than the viewport. Clicks in an empty gutter do nothing.
- A 1 px separator across the content, `SET_IN + UI_DEFAULT_RING + UI_BTN_H + 8` above the content bottom.
- Footer. **Defaults** (`SET_DEFAULT_W`, 80) is on the left at `SET_IN` (12). **OK**, **Cancel**, and **Apply** (`UI_BTN_W`) sit on the right, 12 px apart. OK is the default. The button row is vertically centered between the separator and the content bottom, with room for the OK ring inside the frame.

The window opens on General with the ring on OK. Return or Space runs the focused control until the ring moves.

## Pages

Content heights, from the content origin, are General 400, Applications 364, Screen 312, Mouse 266, Keyboard 256, Date and Time 156, and Network 284. Each page keeps its scroll until the window closes. Tab reveals the focused control. A control clipped by the footer cannot be clicked. Wheel, Page Up, Page Down, arrows, track paging, and the thumb scroll the pane. The thumb follows **Show contents while scrolling**.

Group titles and the checkbox, popup, and slider recipes are the shared ones. Pads inside a group are `SET_IN` (12).
Standard Settings pulldowns are 144 px wide and align 12 px inside the group's
right edge. Their labels start at the left pad, with at least 12 px
between label and button. Open lists use the same horizontal alignment.

### General

| Group | Top | Height | Rows |
| --- | --- | --- | --- |
| Desktop | 16 | 176 | Color, Pattern, preview, Dark mode |
| Files Windows | 208 | 112 | Default view, Clear saved views, Remember open windows |
| Menu blinking | 336 | 48 | Off … 3, default 3 |

Color swatches are 16×16 (`SET_SW`) in two rows of eight, gap 3. Pattern swatches are 28×16 (`SET_PW` × `SET_PH`) in two rows of five, gap 4. The preview is a 64×64 square of the draft color and pattern with a 7 px white menu-bar strip and a black line under it. The shared dotted focus outline sits 3 px outside the focused swatch.

**Dark mode** is a checkbox under the pattern swatches. It previews immediately. Cancel, Esc, and the close box restore the saved value. Apply or OK writes `dark` (0 or 1, default 0). Checked, windows, controls, text, and lines swap black and white. Glyphs swap black and white. The DOS Finder mark in the menu bar does not. Icons, shadows, the desktop color and pattern, picture pixels, and the mouse pointer stay. The pointer keeps the hardware black and white from before the swap. The screensaver stays black, and a fullscreen picture stays on a black field. Drag and zoom outlines keep the hardware white XOR pen. The preview's menu strip follows the choice. The desktop sample keeps the chosen color and pattern.

The Default view popup offers Icon view with Name ascending and four list presets with their chosen sort ascending. Its selected value and Remember open windows stay in the draft until OK or Apply. Clear saved views shares the popup's right edge and opens a confirmation with **All**, **Cancel**, and **Remote / Media**. Clearing acts immediately on saved location views. Open Files windows retain their current view, and their pending changes are cleared for the selected locations.

### Applications

The page starts at 16. **DOS-finder menu** is a group of height 158. Its list shows the draft pins in menu order, six rows of 16 px, and always reserves a 16 px scrollbar. A missing pin reads `id (missing)`. Up and down glyph buttons (`gfx/glyphs/move_up.png` and `move_down.png`) sit on the right of the list and move the selected pin earlier or later. They are disabled at the ends and when fewer than two pins are present. **Add** and **Remove** sit on the left under the list. **Open Applications Folder** sits under the group, aligned to the group's inner right edge. The click opens the APPS folder and does not change the draft. The scrollbar and the wheel move the list and leave the selection where it is. Up, Down, Home, and End move the selection and bring that row into view.

**Add** opens a modal titled Add. The list is the APPS folder minus apps already pinned. OK is labeled Add. An empty APPS folder alerts "No installed applications." When every app is already pinned, Add alerts "Every application is already pinned." At 12 pins, Add alerts "Remove a pin before adding another."

**File Associations** is the next group, height 130, 16 px below the folder button. The extension list is inside the group, same row height and scrollbar. The scrollbar and the wheel move that list and leave the selection where it is. Click selects a row. Enter, Space, or a double-click opens the claimant chooser for that extension, including **Use Finder Default**. The chooser list is always eight rows, and the pointer stays the arrow on its rows, checkbox, and buttons. Pins and associations stay in the draft until OK or Apply.

### Screen

Screen group at 16, height 96. Resolution and Colors are stacked popups (`SET_POP_W` 144), with field labels in `PC8x14`. The lists come from `finder_modes_scan`: modes at least 640×480, smallest first, labeled `640 x 480`. Colors lists only the depths that size has: 16 colors, 256 colors, 16-bit, 24-bit, or 32-bit. Linux keeps 640×480, 800×600, and 1024×768. A size on screen that is missing reads Custom and is not a row. An empty list beeps and does not open. A failed mode restores the previous mode and leaves the window open.

Screensaver group at 128, height 88. An unchecked **Screensaver** checkbox and a minutes field with minus and plus buttons. Align the complete minutes control, including the `min` unit label, to the same right inset as the Screen pulldowns. The field starts at 15, accepts digits, a caret, and Backspace and Delete, and clamps to 1–60. Up and Down change the value without leaving the field. Empty or out-of-range text is normalized on leaving the field or on commit. The **Style** popup is on the next row at 180, aligned with Resolution and Colors. It offers **Blank**, **Random Icons**, and **DVD** and can be set while the checkbox is off. Enter or Space opens the focused popup. Arrow keys highlight a choice, Enter selects it, and Esc closes the list. **DVD** bounces one Finder icon on the black screen, changes that icon when it hits an edge, and draws a two-pixel white outline around the icon's opaque pixels.

Performance is at 232, height 72. **Show window while dragging** and **Show contents while scrolling** are 24 px apart. Both preview immediately and roll back on Cancel, Esc, or the close box. Continue playing out of focus is the last row of the sound player Controls menu and saves immediately.

### Mouse

Mouse group at 16, height 150. The first checkbox is **Swap left and right mouse buttons**. Apply or OK saves it and exchanges left and right button input throughout Finder. **Scroll with the mouse wheel** is directly below it and previews immediately. Speed and Double-click are sliders. Speed is the `GrMouseSetSpeed` step, index 4 at 1:1. Double-click is 100–900 ms in 100 ms steps. The left end is Slow (900). The right end is Fast (100). The default is 500.

Double-click test is its own group at 182, height 76. The target is a 44×44 square (`SET_TEST`). Two clicks report whether the draft threshold counts, within 4 px. The square is mouse only. It is not in the Tab chain, and a click does not move the ring. The page scroll moves the square with the rest of the page.

### Keyboard

Key repeat at 16, height 108: Delay until repeat, then Key repeat rate, with sliders at 48 and 92. Blink rate is its own group at 140, height 48, with its slider at 156. Test is a group at 204, height 52, with a 24 px plain field at 220. Each group leaves 12 px below its last control and 16 px before the next group.

| Slider | Steps | Default | Off |
| --- | --- | --- | --- |
| Delay until repeat | 1000, 750, 500, 250 ms | 250 | 0, labeled Off. Left is Long |
| Key repeat rate | 2, 6, 10, 15, 20, 30 per second | 20 | 0. Left is Slow |
| Blink rate | 800, 500, 300, 200 ms | 500 | 0, first step. Left is Slow |

The test field uses the draft delay, rate, and blink. Other controls keep the saved timing until OK or Apply. On DOS, Apply sets the BIOS typematic. The test field filters the BIOS repeat stream and restores the saved rate when it loses focus. Linux filters repeated keys and does not change the X server.

Menu blinking is the General slider. It is not this blink rate. The same count blinks a chosen row in every popup list.

### Date and Time

Time format offers **24-hour** (default) and **12-hour (AM/PM)**. Date
format offers **DD-MM-YYYY** (default), **DD/MM/YYYY**, **MM/DD/YYYY**,
**YYYY-MM-DD**, **DD.MM.YYYY**, and **YYYY/MM/DD**. The Date and Time group
starts at 16 px and is 140 px high. The format popups are at 36 and 68 px.
They preview immediately in the menu clock, folder lists, Search, and
open Info windows. File timestamps display in local time and unknown
dates show `-`.

**Show seconds** at 100 px previews immediately and controls the menu clock.
**Time zone** at 124 px uses the standard pulldown and PC8x14 overlay.
It lists **System default** and numeric offsets such as **UTC +01:00**.
Click the top or bottom scroll arrow to move the list one row. The wheel
and Page Up/Down also scroll. Home and End go to the ends.

Time zone stays in the draft until OK or Apply. On DOS, choose the current
UTC offset and update it when the local offset changes. **System default**
uses DOS `TZ` when present and UTC otherwise. Linux uses the OS clock.

### Network

The Network section follows Date and Time. The Network group starts at
16 px and shows `gfx/icons/settings_network.png` beside the MAC address,
IPv4 address, subnet mask, default gateway, and configured DNS servers
from Watt-32. Match File/Folder Info typography with `PC8x8` labels and
`PC6x8` values. Rows are 14 px high and each DNS server gets its own row
in the same value font.
**Refresh** sits 12 px below the group.

Selecting the section reads the values. The page keeps that snapshot
while selected, and **Refresh** reads the values again. On DOS the page
holds a Watt-32 reference until another section is selected or Settings
closes. A missing packet driver, a module load or Watt-32 startup failure,
or the Linux build shows a status message inside the group. Defaults is
disabled on this page.

## Keys

One chain per page. It wraps. On a button, popup, or checkbox, Right and Down move next and Left and Up move back. On a slider, Left and Right change the value. On a color or pattern row, Left and Right change the swatch and Up and Down leave the row. A click focuses that control, except the double-click square. An open popup keeps every key. Esc closes the popup first, then discards the draft.

| Page | Order |
| --- | --- |
| General | icon column, Color, Pattern, Dark mode, Default view, Clear saved views, Remember open windows, Menu blinking, Defaults, OK, Cancel, Apply |
| Applications | icon column, pin list, move earlier, move later, Add, Remove, Open Applications Folder, file associations, Defaults, OK, Cancel, Apply |
| Screen | icon column, Resolution, Colors, Screensaver, minutes, Style, Show window while dragging, Show contents while scrolling, Defaults, OK, Cancel, Apply |
| Mouse | icon column, Swap left and right mouse buttons, Scroll with the mouse wheel, Speed, Double-click, Defaults, OK, Cancel, Apply |
| Keyboard | icon column, Delay, Rate, Blink, test field, Defaults, OK, Cancel, Apply |
| Date and Time | icon column, Time format, Date format, Show seconds, Time zone, Defaults, OK, Cancel, Apply |
| Network | icon column, Refresh, OK, Cancel, Apply |

With the icon column focused, Up and Down cycle through all seven pages and reveal the chosen row. On the pin list and the file-association list, Up, Down, Home, and End move the row. Enter or Space on a file association opens its chooser. Enter or Space on the pin list does nothing. Left and Right leave either list. Page Up and Page Down scroll the section list without changing the selected page; elsewhere they scroll the right pane. A wheel notch over a list that overflows scrolls that list by one row. An open popup consumes keys until dismissed.

## Commit

**Defaults** loads factory values for the visible page only. General, Screen, and Date and Time controls with live previews apply immediately. Dark mode is one of those General previews, and General Defaults turns it off at once. Applications Defaults restores the factory pins and clears saved file associations. Date and Time Defaults resets the two formats, time zone, and Show seconds. Mouse Defaults turns wheel scrolling back on immediately. Button swapping, screen size, keyboard timing, and the screensaver stay in the draft until OK or Apply. Screen Defaults does not change background sound. Cancel still restores the saved values.

OK and Apply write `FINDER.INI` and apply. Cancel, the close box, and Esc discard the draft. A failed mode still saves mouse and desktop and leaves the window open.

| Control | Key | Notes |
| --- | --- | --- |
| Resolution, Colors | `width`, `height`, `bpp` | 15 is stored as 16. 24 and 32 are stored separately |
| Swap left and right mouse buttons | `swapbuttons` | 0 or 1, default 0. Applied with OK or Apply |
| Speed | `mouse` | 0–8 |
| Double-click | `dblclick` | milliseconds |
| Scroll with the mouse wheel | `wheel` | 0 or 1, default 1. Applied immediately |
| Color, pattern | `color`, `pattern` | 0–15 and 0–9. Out of range pattern becomes 0 |
| Dark mode | `dark` | 0 or 1, default 0. Applied immediately |
| Time format | `hour12` | 0 = 24-hour (default), 1 = 12-hour with AM/PM |
| Date format | `dateformat` | 0–5 in the order above; missing/invalid values use 0 |
| Show seconds | `seconds` | 0 or 1 |
| Time zone | `timezone` | Signed offset such as `+01:00` or `system` (default) |
| Show window while dragging | `livedrag` | 0 or 1, default 0 |
| Show contents while scrolling | `livescroll` | 0 or 1, default 1 |
| Default view | `folderview` | 0 for Icon view, 1–4 for lists by Name, Size, Kind, and Date. Default 0 |
| Menu blinking | `menublink` | 0–3, default 3 |
| Delay, rate, blink | `keydelay`, `keyrate`, `blink` | 0 is Off |
| Screensaver | `saver`, `savermin`, `saverstyle` | Off by default. Minutes 1–60, default 15. Style 0 for Blank (default), 1 for Random Icons, 2 for DVD |
| Remember open windows | `FINDER.WIN` | not `FINDER.INI`. Default off |

Word Wrap stays on the editor Edit menu. The Text Editor saves that value, and Settings does not draw that checkbox.
