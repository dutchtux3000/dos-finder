#include "app/folder_place.h"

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
slot_fits(int x, int y, int screen_w, int screen_h, int menu_h)
{
    if (x < 0 || y < menu_h) {
        return 0;
    }
    if (x > screen_w - FOLDER_PLACE_W || y > screen_h - FOLDER_PLACE_H) {
        return 0;
    }
    return 1;
}

static void
clamp_origin(int screen_w, int screen_h, int menu_h, int *ox, int *oy)
{
    *ox = FOLDER_PLACE_X;
    *oy = FOLDER_PLACE_Y;
    if (*oy < menu_h) {
        *oy = menu_h;
    }
    if (screen_w < FOLDER_PLACE_W) {
        *ox = 0;
    } else if (*ox > screen_w - FOLDER_PLACE_W) {
        *ox = screen_w - FOLDER_PLACE_W;
    }
    if (screen_h - menu_h < FOLDER_PLACE_H) {
        *oy = menu_h;
    } else if (*oy > screen_h - FOLDER_PLACE_H) {
        *oy = screen_h - FOLDER_PLACE_H;
    }
}

void
app_folder_cascade(int screen_w, int screen_h, int menu_h,
                   const int *xs, const int *ys, int n,
                   int *x, int *y)
{
    int k, sx, sy, ox, oy;

    clamp_origin(screen_w, screen_h, menu_h, &ox, &oy);
    for (k = 0; k < FOLDER_PLACE_SLOTS; k++) {
        sx = ox + k * FOLDER_PLACE_DX;
        sy = oy + k * FOLDER_PLACE_DY;
        if (!slot_fits(sx, sy, screen_w, screen_h, menu_h)) {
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
