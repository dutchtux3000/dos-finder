# Pictures

The picture window displays an image without editing the source file.
Open an image from a [folder](folder.md), the [Open picker](open.md), a
zip archive, or an [FTP folder](connections.md). On DOS, choose
**DF > Applications > Picture Viewer** to open the picture picker directly.
The window zooms out from
the icon, or from the pointer when the Open picker starts it, in 1/5
second. Closing it shrinks the same
rectangles back to that icon, or to the pointer, in 1/5 second. When the
folder that held the icon is closed, they shrink to the closest open
folder window, or to the drive icon on the desktop. Pictures require a screen with at least 256 colors; change
screen depth in [Settings](settings.md) if the 16-color warning appears.

Finder opens BMP, PCX, JPEG, PNG, GIF, TGA, Kodak Photo CD, Softimage
PIC, TIFF, and Photoshop PSD. A PSD shows the saved RGB composite.
8-bit samples may be plain or RLE. 16-bit samples must be plain, and
they are drawn as 8-bit. Layers stay inside the composite. Grayscale,
indexed, CMYK, Lab, ZIP compression, and PSB large documents do not
open.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| N | Show the next image. |
| P | Show the previous image. |
| Ctrl+0 | Show at half size. |
| Ctrl+1 | Show at full size. |
| Ctrl+2 | Show at double size. |
| Ctrl+3 | Fill the available area. |
| Ctrl+4 | Fit the whole image. |
| Ctrl+[ | Rotate counterclockwise. |
| Ctrl+] | Rotate clockwise. |
| F4 | Toggle fullscreen. |
| Esc in fullscreen | Return to the picture window and stop any running slideshow. |

See [General Shortcuts](shortcuts.md) for shared keys.

## Size and navigation
Use the **Image** menu to choose a display size.

Large JPEGs open in Fit screen. Finder reads a smaller preview first.
Zoom in to load more detail. Press Esc during loading to keep the
previous view. If memory runs low, Finder can enlarge the preview
instead. Image information always shows the original dimensions.

Finder keeps temporary data for one large baseline or progressive JPEG
so it can show detail just for the area in the window. Scrolling keeps
the part still in view and loads the newly exposed edges. If you see the
enlarged preview after memory runs low, choose the size again to retry.

Finder uses RAM first and sets aside 1 MB when calculating how much
to use. If the data does not fit, Finder uses temporary files.
When you zoom or scroll, Finder reads the rows it needs and keeps
recently viewed rows in RAM. The files can be much larger than the JPEG.
They stay open even at full size. Close the picture to free the space.
Opening another large JPEG also releases the previous temporary data.

If temporary space runs out, Finder can still open most baseline JPEGs
and reread the file when you zoom in. For progressive JPEGs, check
free space and write access in your temporary folder, then try again.

Scrollbars and the wheel move through an image larger than the view.
Drag the grow box to make the window smaller. It cannot grow past the
picture at the size you chose. Half size, full size, and double size use
that many pixels. Fit screen uses the largest frame that shows the whole
picture. A smaller fit window keeps the picture's shape, so the picture
still fills the frame. Fill screen scales the picture to cover the
window, so that window can still fill the screen. A picture smaller than
the smallest window stays at that size. The zoom box grows the window up
to that same limit, and a second click restores the previous size.
Rotation changes how the picture is displayed. The original file stays
as saved.

Choose **File > Next image** or **File > Previous image**. The image
changes in the same window.
Finder releases the picture on screen before it decodes the next file,
so both are not in memory together. If that file does not open, or the
load is cancelled, Finder opens the previous file again and that reload
runs to the end. For an FTP picture, Finder downloads the previous or
next image by name from the same server folder. The connection must
remain open.
**File > Image information** opens [image information](info.md), including available source
size, dimensions, and format details.

## Fullscreen
Choose **Image > Fullscreen** to fit the whole image to
the screen. The area around the image stays black. Move the pointer to
the top edge to reveal the menu bar. The bar stays visible while a menu
is open.

Use the File menu to step through images and the Image menu to rotate
them. The shortcuts also work in fullscreen. Choose
**Image > Exit fullscreen** to return to the picture window. Choosing
a display size or switching to another window also exits fullscreen.

## Slideshow
Choose **Image > Slideshow**, then **5 sec**, **10 sec**, **30 sec**, or
**1 min**. The slideshow opens fullscreen on the current picture and
advances through images in the same folder, wrapping back to the first
one. Choosing another duration starts a fresh countdown.

Previous and Next still work and give the new picture its full
interval. The slideshow waits while a menu or dialog is open. It stops
if it cannot load another picture. Choose **Stop slideshow** from the
Slideshow submenu to keep viewing the current picture fullscreen.

The arrow pointer hides after five seconds without mouse movement.
Move the mouse to bring it back. Other cursor shapes stay visible.

## Several pictures and archives
Opening a picture already on screen raises that window. Up to five picture
windows can be open. Opening a sixth asks whether to close the one opened
first; Cancel keeps all existing pictures and opens nothing new.

Inside a zip, Finder extracts the image to a temporary file. Closing the
picture removes that temporary copy. The original archive is unchanged.
A password may be needed for a protected entry. A corrupt or unsupported
image reports an error instead of leaving an empty viewer.

If Finder reports a missing picture decoder, restore the MODULES\PIC
folder from the Finder download beside FINDER.EXE.

## Closing
Use the close box. Viewing, scaling, and rotating require
no save step. To choose a different file, use **File > Open**.

## Memory while loading
Start Finder with **--log** to record how much memory is allocated at
each step of opening a picture, including the buffers a JPEG takes and
then releases. Replacing a picture records when the previous one is
released, and when a failed load opens that file again. The reading is
the same one described in [Memory](mem.md).
