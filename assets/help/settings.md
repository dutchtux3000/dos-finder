# Settings

Choose **DF > Settings** to change Finder appearance and input behavior.
Choose a page on the left. Pages with more controls than fit can be scrolled;
use the pane scrollbar or mouse wheel to reach the lower groups.

## Applying, saving, and cancelling
The footer keeps Defaults, OK, Cancel, and Apply vertically centered below
the page separator, visible while the page scrolls.

**Apply** saves the current choices and keeps Settings open. **OK** saves
and closes it. **Cancel**, Esc, and the close box restore changes since
the last Apply or save, including settings that previewed immediately.

**Defaults** resets the current page's controls. Review them and choose
Apply or OK to keep them. Use Tab to move between controls, arrows to
adjust a focused control, and Space for a focused checkbox.
Pulldowns show a dotted outline when they have keyboard focus.

## General
Choose a desktop color and pattern and inspect the preview. Menu blinking
controls the flash when a menu or popup choice is selected.

**Dark mode** sits under the desktop color and pattern. It turns window
and control backgrounds black and draws text and lines in white. Shadows,
the desktop color and pattern, and other colors stay as they are. Icons,
pictures, and the mouse pointer keep their own black and white. A
fullscreen picture stays on a black field. Glyphs swap black and white,
except the DOS Finder mark in the menu bar. The preview menu strip
follows the choice.
The choice previews immediately. Cancel, Esc, and the close box restore
the saved choice. Apply or OK saves it.

In **Files Windows**, **Default view** offers **by Icon**, **by Name**,
**by Size**, **by Kind**, and **by Date**. Lists start in ascending order.
Apply or OK sets the view for locations without their own saved choice.
See [Folders](folder.md).

Use **Clear saved views...** on the right to choose which locations to
clear. **All** clears every saved view. **Remote / Media** clears views
for FTP folders, floppies, and CDs. The chosen reset takes effect
immediately. Open Files windows keep
their current view. The affected locations use the default on reopening
unless a new change has been saved.

**Remember open windows** restores supported folder, editor, and picture
windows next time. For saved FTP folders, Finder asks once per connection.
See [Connections](connections.md).

## Screen
Choose a **Resolution**, then select one of its supported **Colors**.
**24-bit** selects a mode that uses three bytes per pixel. **32-bit**
uses four bytes per pixel. Each choice appears only when the graphics
driver supports it at that resolution. Use **Apply** or **OK** to switch
and save the mode. [Pictures](picture.md) need at least 256 colors.
Scrollbar tracks use staggered dark gray dots on light gray and keep their colors
when changing modes or opening pictures.
Check **Screensaver** and set the idle delay with the minutes control
on the right. Choose **Blank** for a black screen or **Random Icons**
to show one Finder icon at a time on black. Each icon sits on a patch
of your desktop color and pattern with two pixels of padding on every
side. Every two seconds a different icon appears at a random position.
Choose Apply or OK to save. Press a key, click, or move the mouse to
return to Finder.

In **Performance**, **Show window while dragging** and **Show contents
while scrolling** control whether windows and their contents move while
you drag. **Continue playing out of focus** keeps [sound files](sound.md)
playing when another window is front. Audio CDs keep playing either way.

## Mouse and Keyboard
The Mouse page adjusts double-click timing and has a test area.
**Scroll with the mouse wheel** enables or disables wheel scrolling across
Finder. A notch affects the scrolling view beneath the pointer; it does
not raise a background window.

The Keyboard page groups repeat delay and repeat rate together, with
separate groups for caret blinking and the test field.
Use its test field to judge the preview before saving. A timing preview in
that field does not require changing a document.
Use Ctrl+Left and Ctrl+Right to move by word, with Shift to select by
word. Ctrl+Z undoes a text edit, and Ctrl+Y or Ctrl+Shift+Z redoes it.

## Date and Time
Choose the clock and date formats and whether the menu-bar clock shows
seconds. Clicking the clock switches between its time and date displays.

## Network
Choose **Network** to see the MAC address, IPv4 address,
subnet mask, default gateway, and DNS servers in use by Finder.
The page reads them the first time you select it after opening Settings.
Choose **Refresh** below the network information to read the values again.
Use Tab to focus **Refresh** and Enter or Space to activate it.

Finder starts Watt-32 if needed, using the DOS packet driver and
WATTCP.CFG. With `my_ip = dhcp`, getting an address can take a moment.
No FTP connection is opened. Unconfigured values show **Not set**.
If network information is unavailable, the page shows a status message.
See [Connections](connections.md) for packet driver setup.

Return to [Desktop](desktop.md) or see [Help navigation](help.md).
