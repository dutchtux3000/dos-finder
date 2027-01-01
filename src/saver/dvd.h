#ifndef FINDER_SAVER_DVD_H
#define FINDER_SAVER_DVD_H

/* Pixels per second on each axis. The tile includes the white outline. */
enum { SAVER_DVD_BORDER = 2, SAVER_DVD_SPEED = 100, SAVER_DVD_FRAME_MS = 33 };

typedef struct SaverDvd {
    int x, y;
    int x_rem, y_rem;
    int vx, vy; /* -1 or +1. Zero is stored as +1. */
    int icon;
    int nicons;
} SaverDvd;

void saver_dvd_place(SaverDvd *d, int x, int y, int vx, int vy, int icon, int nicons);
/* Move for dt_ms. Returns 1 when the step hits an edge and the icon advances. */
int saver_dvd_advance(SaverDvd *d, int screen_w, int screen_h, int tile, int dt_ms);
/* 1 when (x, y) is outline around an opaque icon pixel, in a tile of
 * n + 2 * border. Opaque icon pixels and empty space return 0. */
int saver_dvd_border_pixel(const unsigned char *px, int n, int border, int x, int y);

#endif
