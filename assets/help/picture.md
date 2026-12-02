# Pictures

The picture window displays an image without editing the source file.
Open an image from a [folder](folder.md), the [Open picker](open.md), a
zip archive, or an [FTP folder](connections.md). The window zooms out from
the icon, or from the pointer when the Open picker starts it, in 1/5
second. Closing it shrinks the same
rectangles back to that icon, or to the pointer, in 1/5 second. When the
folder that held the icon is closed, they shrink to the closest open
folder window, or to the drive icon on the desktop. Pictures require a screen with at least 256 colors; change
screen depth in [Settings](settings.md) if the 16-color warning appears.

## Size and navigation
Use the **Image** menu to choose a display size:
- **Ctrl+0** shows half-size.
- **Ctrl+1** shows full-size.
- **Ctrl+2** shows double size.
- **Ctrl+3** fills the screen area.
- **Ctrl+4** fits the image to the available area.

Scrollbars and the wheel move through an image larger than the view.
The zoom box changes the window size; the Image commands change how the
picture is displayed. **Ctrl+[** and **Ctrl+]** rotate counterclockwise
and clockwise. These rotations do not save a modified image.

Choose **Image > Previous image** or **Next image**, or press
**Ctrl+Left** or **Ctrl+Right**. The image changes in the same window.
Finder releases the picture on screen before it decodes the next file,
so both are not in memory together. If that file does not open, or the
load is cancelled, Finder opens the previous file again and that reload
runs to the end. For an FTP picture, Finder downloads the previous or
next image by name from the same server folder. The connection must
remain open.
**Ctrl+I** opens [image information](info.md), including available source
size, dimensions, and format details.

## Fullscreen
Choose **Image > Fullscreen** or press **F4** to fit the whole image to
the screen. The area around the image stays black. Move the pointer to
the top edge to reveal the menu bar. The bar stays visible while a menu
is open.

Use the same Image menu commands and shortcuts to step through images or
rotate them. Return to the picture window with **Esc**, **F4**, or
**Image > Exit fullscreen**. Choosing a display size or switching to
another window also exits fullscreen.

## Slideshow
Choose **Image > Slideshow**, then **5 sec**, **10 sec**, **30 sec**, or
**1 min**. The slideshow opens fullscreen on the current picture and
advances through images in the same folder, wrapping back to the first
one. Choosing another duration starts a fresh countdown.

Previous and Next still work and give the new picture its full
interval. The slideshow waits while a menu or dialog is open. It stops
if it cannot load another picture. Choose **Stop slideshow** from the
Slideshow submenu to keep viewing the current picture fullscreen, or
press **Esc** to stop and return to the picture window.

## Several pictures and archives
Opening a picture already on screen raises that window. Up to five picture
windows can be open. Opening a sixth asks whether to close the one opened
first; Cancel keeps all existing pictures and opens nothing new.

Inside a zip, Finder extracts the image to a temporary file. Closing the
picture removes that temporary copy. The original archive is unchanged.
A password may be needed for a protected entry. A corrupt or unsupported
image reports an error instead of leaving an empty viewer.

## Closing
Use the close box or **Ctrl+W**. Viewing, scaling, and rotating require
no save step. To choose a different file, use **File > Open**.

## Memory while loading
Start Finder with **--log** to record how much memory is allocated at
each step of opening a picture, including the buffers a JPEG takes and
then releases. Replacing a picture records when the previous one is
released, and when a failed load opens that file again. The reading is
the same one described in [Memory](mem.md).
