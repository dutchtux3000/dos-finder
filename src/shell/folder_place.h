#ifndef FINDER_FOLDER_PLACE_H
#define FINDER_FOLDER_PLACE_H

/* Default folder frame. app_open_folder uses the same width and height.
 * The origin is the Files Window.png inset: 44 px from the left and
 * 42 px from the top (22 px of desktop under the 20 px menu bar).
 * Each later window steps far enough to leave the title bar behind it
 * visible. FOLDER_PLACE_SLOTS matches APP_MAX_FOLDER_WINDOWS. */
#define FOLDER_PLACE_W      400
#define FOLDER_PLACE_H      280
#define FOLDER_PLACE_X      44
#define FOLDER_PLACE_Y      42
#define FOLDER_PLACE_DX     24
#define FOLDER_PLACE_DY     20
#define FOLDER_PLACE_SLOTS  8

/* Next free cascade corner. xs/ys are the top-left of folder and
 * document windows already open (n of them). A negative n is treated
 * as none. frame_w and frame_h are the window about to open. A step
 * that is already used, or that would hang that frame off the screen,
 * is skipped. When none remain, the origin is used again. */
void app_cascade_place(int screen_w, int screen_h, int menu_h,
                       int frame_w, int frame_h,
                       const int *xs, const int *ys, int n,
                       int *x, int *y);

#endif
