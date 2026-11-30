#include "shell/folder_place.h"

static int
slot_used(int x, int y, const int *xs, const int *ys, int n)
{
    int i;

    if (n <= 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (xs[i] == x && ys[i] == y) {
            return 1;
        }
    }
    return 0;
}

static int
slot_fits(int x, int y, int screen_w, int screen_h, int menu_h,
          int frame_w, int frame_h)
{
    if (x < 0 || y < menu_h) {
        return 0;
    }
    if (x > screen_w - frame_w || y > screen_h - frame_h) {
        return 0;
    }
    return 1;
}

static void
clamp_origin(int screen_w, int screen_h, int menu_h,
             int frame_w, int frame_h, int *ox, int *oy)
{
    *ox = FOLDER_PLACE_X;
    *oy = FOLDER_PLACE_Y;
    if (*oy < menu_h) {
        *oy = menu_h;
    }
    if (screen_w < frame_w) {
        *ox = 0;
    } else if (*ox > screen_w - frame_w) {
        *ox = screen_w - frame_w;
    }
    if (screen_h - menu_h < frame_h) {
        *oy = menu_h;
    } else if (*oy > screen_h - frame_h) {
        *oy = screen_h - frame_h;
    }
}

void
app_cascade_place(int screen_w, int screen_h, int menu_h,
                  int frame_w, int frame_h,
                  const int *xs, const int *ys, int n,
                  int *x, int *y)
{
    int k, sx, sy, ox, oy;

    clamp_origin(screen_w, screen_h, menu_h, frame_w, frame_h, &ox, &oy);
    for (k = 0; k < FOLDER_PLACE_SLOTS; k++) {
        sx = ox + k * FOLDER_PLACE_DX;
        sy = oy + k * FOLDER_PLACE_DY;
        if (!slot_fits(sx, sy, screen_w, screen_h, menu_h, frame_w, frame_h)) {
            continue;
        }
        if (slot_used(sx, sy, xs, ys, n)) {
            continue;
        }
        *x = sx;
        *y = sy;
        return;
    }
    *x = ox;
    *y = oy;
}
