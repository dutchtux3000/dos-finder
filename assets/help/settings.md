# Settings

Choose **DF > Settings** to change Finder appearance and input behavior.
Choose a page on the left. Pages with more controls than fit can be scrolled;
use the pane scrollbar or mouse wheel to reach the lower groups.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Up or Down in page list | Switch Settings pages. |
| Left or Right | Adjust a focused slider or choose a swatch. |
| Up, Down, +, or - | Adjust the focused screensaver minutes field. |

See [General Shortcuts](shortcuts.md) for shared keys.

## Applying, saving, and cancelling
The footer keeps Defaults, OK, Cancel, and Apply vertically centered below
the page separator, visible while the page scrolls.

**Apply** saves the current choices and keeps Settings open. **OK** saves
and closes it. **Cancel** and the close box restore changes since
the last Apply or save, including settings that previewed immediately.

**Defaults** resets the current page's controls. Review them and choose
Apply or OK to keep them. Pulldowns show a dotted outline when they have
keyboard focus.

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
The choice previews immediately. Cancel and the close box restore
the saved choice. Apply or OK saves it.

In **Files Windows**, **Default view** offers **Icon view** and lists
sorted by Name, Size, Kind, or Date. Each preset starts in ascending
order. Apply or OK sets the preset for locations without a saved choice.
See [Folders](folder.md).

Use **Clear saved views...** on the right to choose which locations to
clear. **All** clears every saved view. **Remote / Media** clears views
for FTP folders, floppies, and CDs. The chosen reset takes effect
immediately. Open Files windows keep
their current view. The affected locations use the default on reopening
unless a new change has been saved.

**Remember open windows** restores folders and documents in apps that
support session restore, including the editor, Picture Viewer, and
[Viewer](viewer.md). A document reopens in the app that displayed it
when you quit. For saved FTP folders, Finder asks once per connection.
See [Connections](connections.md).

## Applications
**DOS-finder menu** lists the apps pinned in the DF menu, in menu order.
Select a pin. The arrow buttons on the right move it up or down.
**Add** lists installed applications that are
not pinned yet. Choose one and **Add** to pin it. **Remove** drops the
selected pin.
**Open Applications Folder** sits under the group, on the right, and
opens that folder. Copy an application's .APP folder there to install
it. Apply or OK saves the pins.

**File Associations** lists each extension and the application that
opens it. Select an extension and press Enter, or double-click it.
Choose an application, or **Use Finder Default** to clear a saved
choice. An application that is not installed is shown so the choice
can be removed. Apply or OK saves the list. **Defaults** on this page
restores the original pins and clears saved associations.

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
Choose **DVD** to bounce one Finder icon across the black screen.
The icon changes each time it hits an edge. A white outline, two
pixels wide, keeps the icon visible. Choose Apply or OK to save.
Press a key, click, or move the mouse to return to Finder.

In **Performance**, **Show window while dragging** and **Show contents
while scrolling** control whether windows and their contents move while
you drag. Audio CDs keep playing either way. A sound file follows the
choice in its Controls menu. See [Sound](sound.md).

## Mouse and Keyboard
At the top of the Mouse group, **Swap left and right mouse buttons** makes
the right button the primary button for clicking, double-clicking, and
dragging. Use **Apply** or **OK** to save and switch buttons.
**Scroll with the mouse wheel**, just below it, controls wheel scrolling across
Finder. A notch affects the scrolling view beneath the pointer; it does
not raise a background window.
The Mouse page also adjusts double-click timing and has a test area.

The Keyboard page groups repeat delay and repeat rate together, with
separate groups for caret blinking and the test field.
Use its test field to judge the preview before saving. A timing preview in
that field does not require changing a document.

## Date and Time
Choose the clock and date formats and whether the menu-bar clock shows
seconds. Clicking the clock switches between its time and date displays.

On DOS, **Time zone** below **Show seconds** tells Finder which local time
the DOS clock shows. Choose a UTC offset. Click the up or down arrow at
the end of the list to scroll, or use the wheel or Page Up and Page Down.

Choose the current offset for your DOS clock. For Amsterdam, choose
**UTC +01:00** in winter and **UTC +02:00** in summer. Update the offset
when the local clocks change. Apply or OK saves your choice. Finder uses
the converted UTC time when checking FTPS and HTTPS certificates.

**System default** uses the DOS TZ setting if present and UTC otherwise.
On Linux, Finder gets UTC directly from the system clock.

## Network
Choose **Network** to see the MAC address, IPv4 address,
subnet mask, default gateway, and DNS servers in use by Finder.
The page reads them each time you return to Network.
Choose **Refresh** below the network information to read the values again.
Choose **Refresh** to read the values again.

Finder starts Watt-32 if needed, using the DOS packet driver and
WATTCP.CFG. With `my_ip = dhcp`, getting an address can take a moment.
No FTP connection is opened. Unconfigured values show **Not set**.
If network information is unavailable, the page shows a status message.
Keep the MODULES folder from the Finder download beside FINDER.EXE.
See [Connections](connections.md) for packet driver setup.

Return to [Desktop](desktop.md) or see [Help navigation](help.md).
