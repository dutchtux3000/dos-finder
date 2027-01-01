# DOS Finder UI agent contract

Use this contract when adding or changing a Finder, installer, or UI gallery
surface. [DESIGN.md](DESIGN.md) owns product behavior.
[UI-SPEC.md](UI-SPEC.md) and [ui_metrics.h](../src/ui/ui_metrics.h) own shared
pixels and widget recipes. [Window specifications](ui/) own individual
layouts. The catalog below records the current implementation from source.
Application boundaries are [APPS.md](APPS.md).

Each rule applies across Finder and the installer, including existing
windows, owned child windows, modal prompts, pickers, and the gallery's
examples of shared controls. A report from one window is a regression
example. For a correction to shared behavior, trace the shared dispatch
and control paths and review every caller before choosing the fix. Put
shared behavior in the shared owner and address any caller-specific gaps
in the same pass.

## Application boundaries

[APPS.md](APPS.md) maps the shell and the hosted windows. Follow it when
adding a window, a menu, or a command.

Finder is one program. The shell starts every window. Do not build a
second executable for the editor, the picture viewer, the sound player,
the CD player, the mixer, Search, the calculator, Settings, or Help
unless a task asks for that.

An application includes another application only through that
application's public header. Opening a file goes through `editor_open_path`
in `src/host/open.c`. The text editor does not include the picture viewer
or the sound player.

Finder supplies DF at the start of every bar. Bundles can register
menus through the SDK or through callbacks for existing private windows.
Search, Settings, the mixer, Help, About, and Get Info keep the Finder bar.
Shared controls stay in `src/ui/`. The gallery and the installer do not
link these applications.

Write application text and bundled Help for people using DOS Finder.
Keep Linux preview, DOSBox setup, development commands, and sandbox paths
in developer documentation. License text is an explicit exception,
including when the application displays it. Describe unavailable features
in terms of what the user can see or do.

Use the original DOS Finder art and MGRX bitmap faces. The screenshots in
[references/ui](references/ui/) guide chrome and spacing. Apple ROM fonts,
marks, and icons stay reference material.

## 1. Component behavior and rendering

**A reused control behaves the same everywhere.** Share its rendering,
hit testing, and interaction in the toolkit. The same input in the same
control state must produce the same feedback and state transition across
windows. This includes cursor, focus feedback, keyboard operation,
pointer press and release, selection, cancellation, and disabled behavior
where they apply. When an existing control gets a second caller, move its
reusable logic into the toolkit and use it from both places.

The caller supplies geometry, content, available choices, validation,
focus order, and the action to run. If a control needs a genuine variant,
name it in the shared API, document when to use it, and use the same
variant wherever those conditions apply. Keep filesystem and application
policy behind callbacks. Shared sources must compile for Finder, the
gallery, and `FINDER_INSTALL` wherever their existing build targets use
them.

**Showcase new icons, glyphs, and controls in the UI gallery in the same
change.** Add new icons and glyphs to **Icons and Glyphs**. Show each
supported icon size and the glyph's normal and inverted states where
supported. Add a working example of each new control to **Controls** or
the gallery window that best demonstrates it. Use the shipping asset or
control implementation and show its applicable focus, pressed, selected,
and disabled states. Reuse the gallery's existing enumeration when it
already picks up an asset and verify the new entry is reachable.
[Gallery source](../src/uitest/gallery.c)

**Dark mode is a preference, not a new control.** `FINDER.INI` `dark`
swaps MGRX black and white for chrome, text, and lines. Glyphs swap
black and white, except the DOS Finder menu-bar mark. Icon pixels,
shadows, desktop color and pattern, and picture pixels stay. The
mouse pointer keeps the hardware black and white from before the swap.
The screensaver and a fullscreen picture stay hardware black, and XOR
outlines stay hardware white. Settings, General, Desktop holds the checkbox. The gallery and
the installer stay light.

| Component | Current rendering and behavior | Implementation |
| --- | --- | --- |
| Push button and glyph button | White, rounded face, normally 20 px high. A pressed face inverts. Release inside commits. A default ring uses 4 px of clearance. `ui_draw_button_font` draws that face in a caller font. The editor Search and Replace bar uses `PC6x8` at 12 px and a 2 px dotted focus outline. Disabled variants stipple the text or glyph and their callers suppress the action. | [ui_draw.c](../src/ui/ui_draw.c), [ui_controls.c](../src/ui/ui_controls.c) |
| Tab strip | Use UiTabs, ui_draw_tabs, ui_tabs_hit and ui_tabs_release. Keep ids stable across press and release. A close click targets its own tab. Inactive tabs are light gray. Anchor Add 4 px inside the right edge of the strip regardless of tab count. Close and add art are `tab_close.png` and `tab_add.png`. Application code owns selection and page lifetime. | [ui_draw.c](../src/ui/ui_draw.c), [gallery.c](../src/uitest/gallery.c) |
| Popup and choice list | Square face with a down glyph and a single dotted focus outline 2 px outside the face. Opening and choosing are distinct. Settings, CD, and the picker support a drag from the opened list to a row. A chosen row can blink before applying. Escape and an outside click dismiss. The generic row helpers clip labels, reserve a check column, and map visible rows to absolute indices. Window pulldowns use shared screen-bounded overlay placement and PC8x14. The kit draws and hit-tests the top and bottom arrows when the list overflows. Callers supply their anchors and own their selection. The picker uses ancestor icons in its modal overlay. | [ui_draw.c](../src/ui/ui_draw.c), [ui_controls.c](../src/ui/ui_controls.c), [ui_core.c](../src/ui/ui_core.c), [picker.c](../src/fileui/picker.c), [cdplay.c](../src/apps/cd/cdplay.c) |
| Text field | White with a 1 px border. Holds one line, scrolls horizontally, and inverts the selection while focused. A 1 px caret blinks when the selection is empty. Click places the caret, drag extends the selection, and double-click selects a word. Each caller supplies capacity and optional input validation. NULL `face` and zero `cell_w` and `cell_h` keep `PC8x14` at 8 by 14. The editor Find field sets `PC6x8` at 6 by 8. | [ui_field.c](../src/ui/ui_field.c) |
| Multiline field | Soft-wrapped PC6x8 text, selection, clipboard, editing history and an internal scrollbar. Read-only fields allow selection and Copy. | [ui_field.c](../src/ui/ui_field.c) |
| Checkbox | Shared 12×12 X mark. Callers place the label and handle focus, pressed state, and activation. Settings and Info include the label in the hit target. Info inverts the marked box while pressed. | [ui_controls.c](../src/ui/ui_controls.c), [settings.c](../src/apps/settings/settings.c), [info.c](../src/shell/info.c) |
| Group and slider | The group has a box-aligned dotted frame with a gap for its title. A horizontal slider has a 1 px track and an 11×16 thumb. A vertical slider rotates the thumb. The painter puts zero at the left or top. The mixer inverts the display value so louder is higher. | [ui_draw.c](../src/ui/ui_draw.c), [ui_controls.c](../src/ui/ui_controls.c), [mixer.c](../src/apps/mixer/mixer.c) |
| List, icon, and caption | Folder and Search detail tables use 16 px rows and headers, 16 px icons, full-row selection, and a sort mark in the header. Folder icon view uses 32 px art centered in 80×64 cells, with the same gap above the icon and to the left of its caption; selected EGA art uses complementary colors and its caption inverts. Those captions stay under the icon and clip with the window. Desktop captions slide so the plate stays on the screen. The dirty rectangle, the click target, and the marquee use that plate, including a two-line caption and the desktop slide. Icon view supports marquee. List view uses row selection. Picker and connection lists have their own layouts and actions. A framed list always reserves a 16 px scrollbar and draws it on every paint, including when every row fits. | [folder_view.c](../src/shell/folder_view.c), [search.c](../src/apps/search/search.c), [ui_icon.c](../src/ui/ui_icon.c), [ui_draw.c](../src/ui/ui_draw.c), [connections.c](../src/shell/connections.c), [install.c](../src/install/install.c) |
| Scrollbar and wheel | Bars, arrows, and grow box are 16 px. The thumb has a 16 px minimum when the content overflows. Arrow repeat is 250 ms then 50 ms. With live scrolling off, thumb drag previews the thumb and commits content on release. A framed row list always draws that bar. A popup choice list does not. A scrolling form may omit the bar when its content fits. The wheel targets the surface under the pointer without raising it and obeys the wheel preference. | [ui_scroll.c](../src/ui/ui_scroll.c), [ui_wheel.c](../src/ui/ui_wheel.c) |
| Window chrome | Active titles use six pinstripes and show the available close and zoom boxes. An inactive title shows white and hides the boxes. A click raises a back window; a click on a hidden title box can begin a drag. Window drag and grow use XOR outlines unless live drag is enabled. Chrome owns its hit areas before content. | [ui_window.c](../src/ui/ui_window.c), [ui_core.c](../src/ui/ui_core.c) |
| Menu bar and pulldown | Bar height is 20 px. Pulldowns use square 1 px borders, a 2 px shadow, inverted highlight, and stippled disabled rows. A menu stays open after mouse-up, while `UI_TRACK_MENU` ends with the press. Tall menus and choice pulldowns use the toolkit's top and bottom scroll arrows. Clicking an arrow moves the list and keeps it open. Menu and popup blink timing is shared. Each hosted window supplies its own labels and shortcuts. Finder-bar enablement stays in `menu_state.c`. See [APPS.md](APPS.md). | [ui_menu.c](../src/ui/ui_menu.c), [menubar.c](../src/host/menubar.c), [menu_state.c](../src/shell/menu_state.c) |
| Titleless modal chrome | Every modal without a window title bar uses the alert-style frame from `ui_draw_modal_frame`. The 5 px frame has a 1 px black outer line, a 2 px white gap, and a 2 px black inner line, with a white body and a 2 px drop shadow. This applies to custom choosers such as Open With as well as alerts, confirmations, prompts, pickers, and progress panels. | [ui_draw.c](../src/ui/ui_draw.c), [ui_dialog.c](../src/ui/ui_dialog.c), [openwith.c](../src/host/openwith.c) |
| Modal controls | Confirm and prompt put Cancel on the left and the primary action on the right. Pickers have a right-side button column. Progress owns its caller-supplied lines and cancellation state, and coalesces routine paint updates to 500 ms. | [ui_dialog.c](../src/ui/ui_dialog.c), [ui_progress.c](../src/ui/ui_progress.c), [picker.c](../src/fileui/picker.c) |

Draw state and hit-test state must agree. Derive them from the same
rectangles and enabled flags. Apply the viewport clip to drawing and hit
testing. Cover popup edges, shadows, and old positions when invalidating a
move or dismissal. Keep caret blink, clock updates, and control changes
local to the affected pixels. Let `ui_frame` compose damaged regions.
Preserve modal ownership and route Help through the existing overlay path.

**Text field focus is shown inside the field.** Keep the normal 1 px
border identical in focused and unfocused states. Show the caret when
the selection is empty and invert selected text while focused. Follow
the caret blink preference, including a steady caret when blink is Off.
In the editor, the registered caret is the focused Search field, the
focused Replace field, or the document. A focused find-bar button
registers none. Omit any extra focus border or ring around the editable field or a
compound control while its text field owns focus. A default action
button may still show its own ring.

**Use a dotted focus outline on pulldowns and non-button controls that need a border.**
Draw one rectangular outline with alternating black and white pixels.
Use it for controls such as checkboxes, sliders, and swatches when they
own keyboard focus. Popup buttons (dropdowns or pulldowns) use the shared
`ui_draw_popup` painter. Place the outline 2 px outside the square face,
leaving one clear pixel between the face border and the outline. Disabled
popup buttons omit the outline. Push and glyph buttons keep their existing
rings.
Text fields use their caret or selection. Controls that already
show focus through an inverted selection, such as list rows, need no
second indicator. Share the dotted outline painter in the toolkit when
applying this rule.

Connections uses the standard 20 px push button height. Calculator's
24 px keypad and spanning keys use the shared painter at its own size.

**Share one 1 px line wherever window scrollbars, the grow box and the
frame meet.** Use the shared painter in [ui_scroll.c](../src/ui/ui_scroll.c).
The frame supplies the left and bottom edges of a full horizontal bar,
the right edge of a vertical bar and the bottom and right edges of the
grow box. The grow box keeps its top and left edges even when either or
both scrollbars disappear. Arrows and thumbs share adjoining borders.
Every thumb shares both sides of its track and the arrow border at
either end, including Settings, embedded lists and file or folder pickers.
Use `ui_draw_window_vscroll` for lists flush with the right window frame,
as Search does. Keep the 16 px reservations and hit areas intact.

**A framed list always draws its scrollbar.** A framed list is a bordered
set of rows: Manage Connections, the installer drive list, Open/Save,
Search results, and the Settings section list. Reserve `UI_SCROLL_W` on
the right and call `ui_draw_vscroll` on every paint, including when every
row fits. The fitting track is white and has no thumb. Rows, selection,
and status stop before the bar, and pointer hits use that same rectangle.
An arrow click moves one row and repeats after 250 ms, then every 50 ms,
while the pointer stays on that arrow. A click in the track pages by one
less than the visible rows. The thumb follows **Show contents while
scrolling**. The wheel over the list moves three rows. The Settings
section list keeps its one-row wheel step. The scrollbar is a pointer
control, so Tab stays on the list and the footer. A popup choice list
and a menu pulldown are not framed lists. A scrolling form, such as the
Settings page, may omit its bar when the content fits.

### Standard window pulldowns

Use [Finder Settings](../src/apps/settings/settings.c) as the interaction
reference for window choice lists, including single-choice lists. Keep
the current choice marked separately from the highlighted row.

- Anchor the overlay at the button's top-left corner so it opens over
  the face. Use PC8x14 in 16 px rows. Use `ui_choice_popup_layout` for
  screen bounds and the same rectangle for `ui_draw_choice_list` and
  `ui_choice_popup_hit`.
- Open on mouse-down. Track the opening press separately from a later
  row press. Use `ui_choice_release` so releasing over the button or first
  visible row on the opening click keeps the list open. Allow dragging
  directly to another row and releasing to select it. A subsequent click
  can select any row. Ignore releases without a matching press.
- Space or Return opens a focused pulldown. While open, route keys to
  the list first. Use `ui_choice_navigate` for Up, Down, Home and End.
  Return selects the highlighted row. Use the same `ui_choice_blink`
  and commit path for keyboard and mouse. Escape or an outside click
  dismisses the list without changing the value or closing the dialog.

## 2. Window and component placement

Use `app_window_create` for Finder defaults and limits. The raw toolkit
has 32 window slots, and Finder allows 16 folder windows. Place child
controls from `ui_window_content_rect` or the actual modal body. The
content origin includes the 1 px outer frame, 19 px title bar, and optional
20 px info strip. Window scrollbars reserve 16 px on the right and bottom.
Use `ui_window_scroll_rect` for a scrolled body beneath a fixed header.

For a titleless modal, inset the body by `UI_DIALOG_FRAME` on all sides.
Measure component padding from that inner edge. Fit labels, lists,
checkboxes, buttons, and their focus rings inside the body. Clip ordinary
content to the body and use the existing overlay path for any popup that
extends beyond it. Draw embedded choice lists with a 1 px border and no
shadow. Include the modal frame and its shadow in redraw and dismissal
damage. Modals with title bars use standard window chrome.

Reuse calculated rectangles for draw, pointer hits, focus reveal, popup
anchors, and damage. At 640×480 the default action, its ring, and the
smallest usable viewport must fit. Check larger modes and each growable
window's minimum as well. Leave the menu bar and parent chrome clear.

**Align Settings pulldowns to the right.** In the Settings window, keep
labels on the left and align the right edges of pulldown buttons and their
open lists to the group's right padding when the overlay fits the screen. Leave at least one inner padding
width between each label and its button. Use the same geometry for drawing
and hit testing. The Screensaver minutes control, including its unit
label, and the Files Windows Clear saved views button use the same inset.

**Save forms put Save before Cancel.** Place **Save** to the left of
**Cancel** in the footer of a New or Edit form, and visit them in that
order in the keyboard focus chain. Save is the default action. Use the
standard modal recipes for confirmations and prompts.

| Surface | Current window and component placement |
| --- | --- |
| Desktop | 20 px top bar. Volume icons, then Desktop, begin in the right column and wrap left when needed. Trash anchors at the bottom right. [desktop.c](../src/shell/desktop.c) |
| Folder and editor | Folder opens at 400×280 and editor at 440×280. They share a cascade from (44, 42), stepping (+24, +20) and skipping occupied or offscreen slots. Folder has an info strip above the icon grid or list. A read-only folder draws the lock before the item count. The Trash folder, and every folder inside it, draws the 8×8 trash can there. Editor text fills the scrolling viewport. **Edit > Find** adds a 20 px Search bar under the title. **Edit > Replace** adds a second row, 40 px in all, and choosing it again removes the bar. Find while that row is open removes the second row and leaves the Search bar. [folder_place.c](../src/shell/folder_place.c), [folder_view.c](../src/shell/folder_view.c), [editor.c](../src/apps/editor/editor.c), [find.c](../src/apps/editor/find.c) |
| Viewer | Centered 636×400, minimum 288×160. A fixed 20 px row above a double rule shows the view and position button. Find toggles Search and both match buttons in place of the view label. Both scrollbars remain visible. [Viewer layout](ui/viewer.md) |
| Picture | Attaches with a 440×280 frame at (80, 60), stepping (+16, +16) by picture count. The initial displayed frame is then sized from the image, zoom, window minimum, and available screen. Half, full, double, and fit cannot grow past that frame. Fit keeps a smaller frame matched to the picture. Fill screen can still fill the screen. Both window scrollbars are reserved. [picture.c](../src/apps/picture/picture.c) |
| Settings | Centered 448×380. Independently scrolling page selector on the left and controls on the right. Separator and fixed footer, Defaults left and OK, Cancel, Apply right. [Settings layout](ui/settings.md) |
| Search | Centered 600×420, minimum 360×220. Icon and three label/field rows above Locate and Search on the right. The results table fills the bottom, with the down arrow above the grow box. [Search layout](ui/search.md), [search.c](../src/apps/search/search.c) |
| Calculator | Centered 146×229. Readout above a four-column, five-row keypad, with wide Zero and tall Plus and Equals. [Calculator layout](ui/calculator.md) |
| Info | 400×198 with General alone when Created and Modified are both shown, or 400×182 with the Date row. One File attributes, Image, or Track group is 400×276 or 400×260. Image after File attributes is 400×354 or 400×338. Video adds a 100 px group and a 16 px gap for the open movie. Sound is 400×266 or 400×344 with File attributes when both times are shown, and 400×250 or 400×328 with Date, plus 16 px per displayed MP3 tag. Starts centered, then repeats five placements at (+20, +16), clamped to the screen. Icon and name above General, then File attributes when available and Image, Video, Sound, or Track. Comment adds a 16 px gap and an 88 px group with a 10 px bottom inset, reduced in 10 px steps to 48 px when needed. [Info layout](ui/info.md), [info.c](../src/shell/info.c) |
| About and License | About opens centered at 480×234 with a fixed width. System and memory columns sit above a compact License and Attribution button and a vertically scrolling memory list. The button opens a centered 560×320 scrolling text window. [About layout](ui/about.md) |
| Help | Centered 560×320, minimum 224×140. Fixed header with Back, Forward, and topic popup above a scrolling article. Help can open over an existing modal. The first-use guide is a Help topic. [window.c](../src/apps/help/window.c) |
| Sound and CD | Sound opens centered at 320×85, plus 10 px per metadata row and 4 px of clearance when any row is present. CD is 320×113 and starts 16 px right and down from center, clamped to the screen. Sound shows the stored title, artist, and album above the position slider as available. CD puts its drive and track popups above the slider, with a quarter of the usable row for the drive. Below the slider, transport controls lead into status and a right-aligned clock. CD adds Previous and Next around Play/Pause and Stop. Its open lists keep the frame at its closed height. [sound.c](../src/apps/sound/sound.c), [cdplay.c](../src/apps/cd/cdplay.c) |
| Sound mixer | Centered 240×209. Four equal columns with 120 px vertical sliders, then channel captions and Mute checkboxes. [Mixer layout](ui/mixer.md) |
| Manage and edit connections | Centered 432×243 manager. A ten-row list with a standard scrollbar sits above four footer buttons. The 432×286 editor is an owned child, starts 24 px right and down from its parent, and is clamped with shadow space. Type and fields share a label column. TLS adds certificate options and a PEM row. The footer shows Save, then Cancel. [connections.c](../src/shell/connections.c) |
| Compress to | 400×169, centered in the desktop area below the menu bar. Destination and browse at the top, optional password beneath, then Cancel and Compress. [compressdlg.c](../src/fileui/compressdlg.c) |
| Open, choose folder, and Save | Centered 420×280, or 420×320 for Save. Directory popup above the list, drive/status and action column to the right. Save adds the name and label under the list. [picker.c](../src/fileui/picker.c) |
| Alerts, confirms, prompts, boot, and progress | Alert and Confirm nominally 420×140, Prompt 420×160; long action labels can widen a dialog. Boot is a centered 360×108 panel. Progress is horizontally centered with its 360 px body at y=42, an outer frame around it, and height calculated from the lines. [ui_dialog.c](../src/ui/ui_dialog.c), [boot.c](../src/shell/boot.c), [ui_progress.c](../src/ui/ui_progress.c) |
| Installer | One centered 420×360 window in a 640×480 mode, with a 420×180 finish size. Page-specific content above the footer. The destination page has a short name field and a drive list with a standard scrollbar. [install.c](../src/install/install.c) |

Search keeps all five headers visible at 360×220, shrinks its columns
within measured minimums, and clips row values to those same columns.
Drawing, sort hit testing, and clipping use one geometry calculation.

## 3. Font usage

**Match About when showing memory in Finder windows.** Use
[`fs_format_memory`](../src/fs/fs.h) for memory amounts in About, Video
Player's Playback statistics and future windows. Pass byte counts directly.
Set `in_kb` only for readings already supplied in kilobytes. Sum the original
counts before formatting a total. Use Finder's 1024-based scale with one
space before the unit. Show whole bytes (`0 B`, `512 B`) and truncate larger
values to two decimal places (`1.50 KB`, `1.00 MB`, `2.00 GB`, `3.99 TB`).
Keep the diagnostic meter and log formats separate.

**Use `PC8x14` for field labels throughout the application.** This covers
the caption that identifies a field, including text and numeric inputs
and form popups. File/Folder Info, About and Playback statistics use
`PC8x8` labels and `PC6x8` values. Read-only IP information in Settings →
Network uses the same pair for MAC address, IP address, subnet mask, gateway, and DNS
rows. List headers, scale annotations, and status text keep the faces assigned to their roles.
Measure labels in `PC8x14` and adjust the label column or row spacing
where needed so the text fits at the smallest supported window size.
[Info layout](ui/info.md) · [About layout](ui/about.md)

| Face | Current roles |
| --- | --- |
| `PC8x14` | Default `ui_text` face. Menu, clock, titles, buttons, general labels, alerts, fields, progress headline, Help article, and installer license. |
| `PC8x8` | Compact list headers, picker rows and drive line, Settings scale annotations and read-only network labels, Info and Playback statistics group titles and labels, About labels, mixer channel captions, Sound titles, and Sound/CD elapsed and total time. |
| `PC6x8` | Icon captions, folder, Search, and Connections rows, folder info strip, editor Search and Replace bar, progress details, boot status, compact Info, About, Playback statistics and read-only network values, Sound artist and album lines, and Sound/CD status. |
| `PC8x14t` | Light 8×14 fixed cells in editor and Finder License text. Generated from the MGRX font. |
| Gallery font samples | The gallery also previews `PC8x16` and `PX8x18`, `PX11x22`, and `PX14x28`. These are gallery samples. |

Pick the face by role. Use the drawn face when measuring width, truncating,
aligning, or calculating a hit rectangle. Keep a default field's 8 px cells.
A field that sets `cell_w` and `cell_h` uses those cells for its caret,
selection, and hit column. Keep document line and caret dimensions, and
Help line and link geometry, in sync with their respective painters. Use an
ellipsis or a scroll viewport for long data. Measure buttons against their
actual label and padding.

[Text drawing](../src/ui/ui_draw.c) · [Editor font](../src/ui/font_backend.h) ·
[Gallery samples](../src/uitest/gallery.c)

The Connections list measures and clips names and status within their
own columns, stops those columns before the scrollbar, and keeps its
16 px row pitch.

## 4. Mouse cursor usage

**Editable field hover is required.** Every enabled, editable text field
shows the I-beam as soon as the pointer enters its visible editing area,
including empty space inside the field and password fields. Hover works
before any click and while another control has keyboard focus. Idle hover
returns to the arrow over labels, adjacent controls, and read-only or
disabled fields, unless the surface has another cursor rule. A popup,
menu, or modal that covers a field owns cursor feedback in the covered area.

For every new or changed form, wire cursor routing alongside drawing and
pointer input. Set `UiWindow.ibeam_at`, return `UI_CUR_IBEAM` from
`UiWindow.cursor_at` if the window supplies that callback, or use the
modal's cursor hook. `ui_field_draw` only paints the field. Reuse the
caret-click rectangle, visibility, and editability checks for hover.
Refresh the cursor when scrolling, popup dismissal, or a form change
exposes or covers a field under a stationary pointer.

| Cursor | Current use | Hotspot |
| --- | --- | --- |
| Arrow | Default, chrome, menus, desktop, folders, picture, normal controls, and blank Help space. Per-window callbacks can specialize content. | (1, 1) |
| I-beam | Editor and Finder License content, including blank space in those viewports. Editable field hit regions in Settings, Search, installer, connection editor, archive compression, and modal prompts or Save. Text selection tracking can retain it during a drag. | (4, 9) |
| Pointing hand | A Help link when the Help topic popup is closed. | (4, 0) |
| Hourglass | Explicit wait scope for blocking work. Size-gated I/O starts a wait at 8192 bytes. | (8, 12) |
| Progress arrow | Visible Progress panel, and a Kyushiki page while that page or its picture is loading. A standard dialog takes cursor priority while active. | (1, 1) |

`ui_cursor_at` chooses the shape. Standard dialogs take precedence, then
progress/wait, a visible hanging window popup, an application modal, caret
tracking, menu/chrome rules, then eligible window callbacks or its default
content cursor. Idle window chrome uses the arrow. The screensaver
blanks the physical cursor through the toolkit and restores it on wake.
Pair every wait begin with its end, including errors and cancellations.
Present the wait before blocking. Keep BIOS/driver operations in the
platform layer.

[Cursor dispatch](../src/ui/ui_cursor.c) · [Hotspots](../gfx/cursors/hotspots.txt) ·
[Platform input](../src/platform/plat_input.c)

The Save picker uses the ancestor popup bounds when resolving the name
field cursor. Repainting a changed surface refreshes cursor feedback even
when the pointer stays still.

## 5. Keyboard handling

**Keyboard ownership follows focus.** A focused window owns navigation,
selection, and editing keys. Route them to its active popup or focused
control. If the control leaves a key unhandled, the same window may use it
for documented local navigation or ignore it. In particular, Up and Down
in a single-line field must never change the desktop selection. Route
desktop navigation, selection, and editing only when the desktop owns
keyboard focus (`active_win == -1`). Selecting a desktop item gives the
desktop focus. A desktop selection that persists behind a focused window
does not receive keys. Keep the documented global shortcuts and modal
priority.

**Every window is reachable and operable by keyboard.** Use the Window
menu or the existing window-switch shortcuts to reach modeless windows.
An owned child window or modal takes focus when it opens and returns
focus to its invoking window and control when it closes, if they still
exist. Keep traversal inside the active window or modal.

Give each window a predictable initial focus and a documented local focus
order. Tab moves forward and Shift+Tab moves backward, wrapping at the
ends. Include every enabled, visible interactive control, including the
content area when it supports keyboard interaction. Skip disabled or
hidden controls, labels, and decorative chrome. A window whose content
is its only interaction uses that content as its single focus target.
Keep the focused control visible when scrolling. Every application action
needs a keyboard path through a control, menu command, or shortcut.
Document which keys activate each control and which command closes or
dismisses the window.

**Every editable field supports text selection and editing.** Use
`ui_field_press` and `ui_field_drag` for mouse selection. In the shared
field key handler, Left/Right moves by character and Ctrl+Left/Right uses
the text editor's word boundaries. Home/End and Ctrl+Home/End move to the
ends of the field. Add Shift to extend the selection with any of these
movements. Support these chords on DOS and X11.

Keep the selection visible in the focused field. Delete and Backspace
remove the selected range. Typing or pasting replaces it. Route
Ctrl+A (Select All), Ctrl+X (Cut), Ctrl+C (Copy), and Ctrl+V (Paste)
through the shared field API and text clipboard. In masked fields,
allow selection, deletion, and paste. Cut removes the selection while
leaving the clipboard untouched, and Copy leaves it untouched.

Ctrl+Z undoes and Ctrl+Y or Ctrl+Shift+Z redoes an edit. Keep up to eight
edit groups per field and restore the caret and selection with the text.
Group consecutive typing through the next space and group consecutive
Backspaces or Deletes. Cut and paste are individual steps. An edit
after Undo drops the redo history. Setting a fresh value with
`ui_field_set` clears history. Clear masked field history when its
dialog closes. When Finder's Edit menu targets a field, route its
actions to that same field and use its history to enable Undo and Redo.
[Shared field handler](../src/ui/ui_field.c) · [Word boundaries](../src/text/word.h)

One active owner handles each key. For the main UI, the application event
filter gets first refusal. The toolkit applies repeat policy and handles
global window switching and standard dialogs. An eligible front window's
`capture_key` gets the key before menu shortcuts when no menu is open.
Next come menu handling, front-window `event_content`, and finally the
application key callback. The application callback checks focus before
running desktop commands. Picker and Progress use the common event filter.
Progress stays modal when a job yields to the main loop. Route input through
the same progress handler between steps, unless a dialog above it owns input.
Verify that dragging a window is blocked and Cancel and Esc still work.
Preserve this priority and route only the keys the focused control owns.

| Focus or surface | Current handling |
| --- | --- |
| Window switching and desktop | Alt+Tab or Ctrl+Tab switches in stable window-slot order, Shift reverses. Modal work and pointer tracking block switching. Plain Tab is reserved for local handling. Window > Desktop gives the desktop focus and clears space for its icons. Desktop focus is `active_win == -1` even when a window is still at the top of the stack. |
| Menus and popup lists | Menu arrows move between menus and eligible rows. Home/End go to the ends, Return chooses, Escape closes. A popup consumes its navigation while open; common lists use Up/Down, Home/End and Return, with local exceptions. Keyboard and pointer commit the same choice. |
| Generic field and standard dialogs | The shared field API owns character, word, and endpoint movement, Shift selection, deletion, clipboard actions, and Undo/Redo. It yields Up/Down to the caller. Confirm walks buttons with Tab and arrows, Return uses the ring, Escape cancels. Prompt traverses the field and available buttons. Return in the field validates the default action. Progress Escape, Enter, and Space cancel when enabled. |
| Desktop, folder and Search | Desktop and folder arrows walk selection, Shift extends, and Return opens; Escape clears. Typing a name prefix selects the first match on the focused desktop or folder. Folders reveal the match in either view. Folder Page Up/Down and Home/End move and reveal selection. Search has a wrapping focus chain from fields and browse through Locate, Search, and results. List keys move selection; Return acts on the current focus. Search captures field Delete and clipboard keys ahead of menu accelerators. |
| Settings and mixer | Settings has a wrapping chain per page, reveals focus, and gives an open popup priority over the page. Arrows adjust the focused slider, Space toggles a checkbox, and Escape dismisses the popup before canceling the draft. Mixer Tab walks slider and Mute pairs. Left/Right changes channel. Up/Down and Home/End act on its slider. Space toggles the current channel's mute. |
| Open, Save, and choose folder | Tab walks directory, list, Save name when present, Drive, Desktop, action, and Cancel, skipping unavailable stops. List arrows and page keys move selection. Return on a folder opens it; the focused Save field keeps the default Save action. Escape dismisses the open popup first. |
| Editor, License and Help | Editor owns document navigation, selection and editing, with menu shortcuts for file and edit commands. License uses line, page and end navigation. Help walks the available header controls and links with Tab/Shift+Tab. Enter or Space activates the focused control. Backspace or Alt+Left goes back. Escape closes. |
| Picture, Sound and CD | Picture menus own zoom, rotation, previous/next image, and information shortcuts. Sound and CD expose the position slider and enabled buttons through Tab. Ctrl+S stops playback and CD has Ctrl+Left/Right for tracks. CD also traverses the drive and track popups. |
| Calculator, Info and About | Calculator captures number and operator input before menus, Return for Equals and Escape for Clear. Info traverses available attributes and Comment. Enter in Comment inserts a line break. Enter or Space opens License from About. |
| Connections and Compress | Manager Up/Down and Home/End select in the list, and Return on the list invokes Connect or opens the Disconnect confirmation for the selected connected profile. Tab also reaches the footer. The list scrollbar is a pointer control. The editor traverses its fields, protocol-specific controls, then Save and Cancel. Compress has a local chain for browse, password, Cancel, and Compress. |
| Installer | Tab traverses each page and its footer. Return activates the focused button or the default action from content. Escape initiates quit. License supports line and page navigation, with Space paging down. The drive-list scrollbar is a pointer control. Up and Down still move the selected drive. |

Match focus order to the visual reading order and keep focus visible while
scrolling. A disabled control must not run from a pointer, Return or Space,
or its accelerator. Name which action Return takes and which layer Escape
dismisses in the window spec. Preserve local text clipboard ownership
separately from the file clipboard. Ctrl+I and Tab can share raw code
`0x09`; check modifiers before assigning Get Info. Keep DOS scan
normalization in the platform adapter and hook. DOS uses BIOS repeat
outside the Settings preview. X11 filters the repeat events it receives,
using key changes and quiet gaps because MGRX supplies no release event.

[Dispatcher](../src/ui/ui_core.c) · [Window capture](../src/ui/ui_window.c) ·
[Repeat and blink](../src/ui/ui_keyboard.c) · [DOS hook](../src/platform/kbdhook.S)

## Verifying an application change

### Application-wide input review

Use this inventory for changes to keyboard ownership or text field behavior.
Review the normal entry points for each affected surface. Include new
callers by finding uses of `ui_field_draw`, cursor callbacks, and keyboard
handlers. Check reused surfaces in each mode that changes their controls.

| Surface | Coverage |
| --- | --- |
| Desktop, folder windows, and Finder window dispatch | Exercise desktop focus, folder focus, other window kinds, an owned child, an open menu, and a modal with a Help overlay. Confirm an unhandled window key cannot change desktop selection through the application callback. |
| Connection editor, Search, and Settings | Check each enabled connection field for each protocol, all three Search fields, and both the Settings keyboard test and screensaver minutes fields. Preserve documented local arrow behavior in the minutes field. |
| Save picker, standard prompts, and Compress to | Check the Save name, modal name and credential prompts, and the optional compression password. Cover a popup overlapping a field and the masked clipboard rules wherever masking is enabled. |
| Text editor and installer | Check editing in the document viewport through its own input path, and the installer destination name through the shared field. Preserve the installer's drive-list focus rules and name validation. |
| UI gallery | Check both the Controls and Focus examples so they demonstrate the same shared field behavior. Check both multiline states in Controls and Info. |

For each new or changed form, verify cursor routing through the window or
modal at every editable field before clicking it. Check an unfocused or
empty field, the area just outside the field, and any read-only field.
Where the form scrolls or opens a popup, check covered and newly exposed
fields with the pointer held still. For connection forms, repeat the
checks for each protocol that changes which fields are available.

Compare each field before and after focus. Its frame must look the same
with an empty selection, with selected text, and while the caret blink
preference is Off. Check mouse focus and Tab focus.

For keyboard routing, select a desktop item, focus a field in another
window, and press Up and Down. Check that the desktop selection is
untouched. Return focus to the desktop and check that the arrows walk its
items again. In each new or changed editable field, verify drag selection
and Shift selection, delete the selected range with Delete and Backspace,
and exercise Select All, Cut, Copy, and Paste. Check word and endpoint
navigation with and without Shift. Verify grouped typing and deletion,
Undo restoring a replaced selection, both Redo shortcuts, and a new
edit discarding Redo. Switch between fields to check that each keeps its
own history. Check the resulting text and clipboard through the form's
normal input routing, including Edit menu actions and enablement where
available.

For each window, reach it by keyboard and traverse its controls in both
directions. Check initial focus, wrapping, skipped controls, scrolling
the focused control into view, and activation without a mouse. Open and
close a modal or owned child and verify that focus returns to the caller.

### Checks for other UI changes

When adding another use of a shared control or changing its behavior,
review all callers. Verify the changed interaction through the shared
control and each affected window or modal route. Include the gallery
and installer wherever they use the control.

For [window pulldowns](#standard-window-pulldowns), add or extend a
regression test in the calling window. Check the overlay position and
row height, opening click, second click, drag selection, keyboard
selection and cancellation. Verify that dismissal leaves the previous
value intact and focus in the dialog. Cover a single-row list when
present. See [Kyushiki's DOS checks](../tests/kyushiki_app_dos_test.c)
for pointer and keyboard examples.

At 640×480, verify that a titleless modal shows both frame lines and
the shadow, with clear space between the inner line and its controls.
Check the default button ring, the mouse targets at their painted
positions, and the full redraw when the modal closes.

For changes to resizable windows or scrollbars, run `make test-ui-handlers`
and check the calling window at the bottom right. Verify all four grow
box edges and a single shared line with each adjoining arrow. Check the
outer frame beside each arrow, track and thumb for duplicate lines. Cover both
bars, each bar alone, and neither bar in the toolkit. In applications
with a changing footer, check before and after the horizontal bar appears.

A framed list always draws its scrollbar. Check the bar when every row
fits and when they overflow, single thumb borders at the start, middle
and end of the track, arrow repeat, track paging, both thumb
policies, row hits beside the bar, and the wheel: three rows over the
list and no movement outside it. `make test-app` covers Manage
Connections. `make test-install` covers the installer drive list. Popup
choice lists and the Settings page are not that rule. The gallery already
shows the shared scrollbar, so a new list does not add a gallery sample.

For New and Edit save forms, verify Save appears to the left of Cancel,
Tab reaches them in that order, and Return in the text fields uses Save.

When changing field typography, check every form affected by the change
for label font, alignment, and clipping at its minimum size. Compare
File/Folder Info, About, Playback statistics and Settings → Network to
confirm that the information rows use `PC8x8` labels and `PC6x8` values.

Review changed application strings and bundled Help for development
references. Preserve license text verbatim, including when displayed
in the application.

For memory rows, check zero, sub-kilobyte amounts, unit transitions and
the sum of unrounded values. Verify that the displayed text fits its column.
Run `make test-fs` for the shared formatter and `make test-video-app` and
`make test-video-app-dos` for the rendered Playback statistics rows.

When adding an icon, glyph, or control, build the gallery with
`make uitest` and verify that the showcase uses the new asset or control.
Use `make uitest-dos` when the change affects the DOS gallery build.

When changing focus rendering, use Tab and Shift+Tab to check that the
dotted outline follows the focused control. Verify one dotted line 2 px
outside each popup face and one clear pixel between the line and the
face. Check enabled and disabled popup buttons, the existing rings on
push and glyph buttons, and the caret or selection indicators on fields
and list rows.

Match the check to the behavior changed. Use `make test-ui-controls` for
shared control pixels and hit tests, `make test-ui-handlers` for modal,
window and popup routing, `make test-damage` for invalidation,
`make test-folder-place` for cascades, and `make test-settings` or
`make test-editor-view` for geometry or focus in those windows. Use
`make test-platform` for repeat policy, and `make test-kbd` for changes to
DOS scan handling. Update the affected help topics alongside behavior
changes and run `make test-help`. Run `make test-help-ui` when Help
navigation or overlay routing changes. Drive Finder or the gallery only
when requested. For a requested visual pass, compare the smallest window
state and default mode first, then larger modes and any changed overlays.
