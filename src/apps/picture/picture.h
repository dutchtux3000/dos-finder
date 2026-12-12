#ifndef PICTURE_H
#define PICTURE_H

#include "apps/picture/picmeta.h"
struct UiWindow;
/* Original logical path (including archive entries) and current scale. */
int picture_window_state(const struct UiWindow *w, char *path, int n, int *scale);

/* Source metadata, using the open picture when available. */
void picture_get_info(const char *logical, PicInfo *info);
int picture_cached_info(const char *logical, PicInfo *info);

/* Open a picture in its own window. Not a text document.
 * Returns the window index, or -1 after an alert. */
int picture_open_path(const char *logical);
/* Replace the image in this window, keeping its zoom. Returns 1 on success. */
int picture_replace_path(struct UiWindow *w, const char *logical);
/* Release archive spills before unloading the UI for a program launch. */
void picture_shutdown(void);

/* The screen mode changed and the palette was rebuilt. Icons are
 * already allocated again. Remap open pictures, or close them when
 * the screen has fewer than 256 colors. */
void picture_rebind(void);

/* 256-color mode: write the focused picture's colors into the palette
 * slots past the 16 UI colors. A different picture replaces them.
 * The 16 UI colors are left alone. 16-bit and 32-bit do nothing. */
void picture_sync_palette(void);

/* A renamed path. Same prefix rule as open folders and documents. */
void picture_retarget(const char *oldp, const char *newp);

/* 1 when the front window is a picture. Desktop focus is 0. */
int picture_front_is(void);

/* Scale of the picture in front. Half is 50, full is 100, double is
 * 200, fill covers the window, and fit shows the whole picture.
 * Half, full, double, and fit size the window to that picture when
 * the frame fits, and the window cannot grow past that frame.
 * A smaller fit frame stays matched to the picture.
 * Fill leaves the window zoomed to the screen. The picture scales
 * to cover it, so that window can still fill the screen. */
#define PIC_ZOOM_HALF   0
#define PIC_ZOOM_FULL   1
#define PIC_ZOOM_DOUBLE 2
#define PIC_ZOOM_FILL   3
#define PIC_ZOOM_FIT    4

/* 1 when that scale is the one showing. */
int picture_zoom_matches(int mode);
void picture_set_zoom(int mode);

/* File → Open while a picture is front: pick another picture. */
void picture_open_another(void);
/* Previous (-1) or next (+1) picture in the same folder, in this window.
 * The neighbor opens upright. A turn on the picture that was showing
 * does not carry over. */
void picture_step(int dir);
/* A positive interval starts fullscreen playback. Zero stops playback. */
void picture_slideshow_set(int seconds);
int picture_slideshow_running(void);
/* Quarter turn of the picture in front. Clockwise is 1. The file is
 * not written. Previous and Next do not keep the turn. */
void picture_rotate(int clockwise);
/* File → Image information for the picture in front. */
void picture_show_info(void);

#endif
