#ifndef FINDER_PREFS_H
#define FINDER_PREFS_H

#include "app/types.h"

#define PREFS_SPEED_N   9
#define PREFS_DBL_MIN   100
#define PREFS_DBL_MAX   900

/* mouse 0 is slowest, 4 is 1:1 (the v1 speed), 8 is fastest.
 * dblclick_ms is snapped to 100 ms steps from 100 to 900. Default 500.
 * color is an EGA index 0..15. pattern is 0..UI_DESK_PATTERNS-1.
 * pattern 0 on white is the v1 50% dither.
 * seconds is 1 when the menu-bar clock shows seconds.
 * wrap is 1 when document windows soft-wrap to the window width.
 * livedrag is 1 when a title-bar drag or grow-box resize changes the
 * window every frame. 0 draws an XOR outline and applies it on release.
 * livescroll is 1 when a scrollbar thumb moves the content with the
 * pointer. 0 moves the thumb and updates the content on release.
 * Folders, pictures, documents, the license window, and the Open/Save
 * list follow it. The default is 1. */
typedef struct FinderPrefs {
    int width;
    int height;
    int bpp;
    int mouse;
    int dblclick_ms;
    int color;
    int pattern;
    int seconds;
    int wrap;
    int livedrag;
    int livescroll;
} FinderPrefs;

void prefs_defaults(FinderPrefs *p);
void prefs_sanitize(FinderPrefs *p);
void prefs_get(FinderPrefs *out);
void prefs_set(const FinderPrefs *in);
void prefs_load(void);
int  prefs_save(void);
/* Mouse speed, double-click, and desktop pattern. Call after GrEventInit
 * and after icons_init. GrEventInit resets the speed to 1:1. */
void prefs_apply(void);

#endif
