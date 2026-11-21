#include <assert.h>
#include <stdio.h>
#include "app/folder_place.h"

static void
at(int screen_w, int screen_h, const int *xs, const int *ys, int n,
   int expect_x, int expect_y)
{
    int x, y;

    x = y = -1;
    app_folder_cascade(screen_w, screen_h, 20, xs, ys, n, &x, &y);
    if (x != expect_x || y != expect_y) {
        fprintf(stderr, "cascade %d,%d on %dx%d with %d windows, got %d,%d\n",
                expect_x, expect_y, screen_w, screen_h, n, x, y);
        assert(x == expect_x && y == expect_y);
    }
}

int
main(void)
{
    int xs[FOLDER_PLACE_SLOTS], ys[FOLDER_PLACE_SLOTS];
    int i, x, y;

    at(640, 480, NULL, NULL, 0, FOLDER_PLACE_X, FOLDER_PLACE_Y);

    xs[0] = FOLDER_PLACE_X;
    ys[0] = FOLDER_PLACE_Y;
    at(640, 480, xs, ys, 1,
       FOLDER_PLACE_X + FOLDER_PLACE_DX, FOLDER_PLACE_Y + FOLDER_PLACE_DY);

    xs[1] = FOLDER_PLACE_X + FOLDER_PLACE_DX;
    ys[1] = FOLDER_PLACE_Y + FOLDER_PLACE_DY;
    at(640, 480, xs, ys, 2,
       FOLDER_PLACE_X + 2 * FOLDER_PLACE_DX,
       FOLDER_PLACE_Y + 2 * FOLDER_PLACE_DY);

    /* A gap is reused. The third window must not sit on the second. */
    xs[1] = FOLDER_PLACE_X + 2 * FOLDER_PLACE_DX;
    ys[1] = FOLDER_PLACE_Y + 2 * FOLDER_PLACE_DY;
    at(640, 480, xs, ys, 2,
       FOLDER_PLACE_X + FOLDER_PLACE_DX, FOLDER_PLACE_Y + FOLDER_PLACE_DY);

    /* A window that was moved does not consume a cascade step. */
    xs[0] = 100;
    ys[0] = 100;
    at(640, 480, xs, ys, 1, FOLDER_PLACE_X, FOLDER_PLACE_Y);

    x = y = 0;
    for (i = 0; i < FOLDER_PLACE_SLOTS; i++) {
        app_folder_cascade(640, 480, 20, xs, ys, i, &x, &y);
        assert(x == FOLDER_PLACE_X + i * FOLDER_PLACE_DX);
        assert(y == FOLDER_PLACE_Y + i * FOLDER_PLACE_DY);
        assert(x + FOLDER_PLACE_W <= 640);
        assert(y + FOLDER_PLACE_H <= 480);
        xs[i] = x;
        ys[i] = y;
    }
    /* Every step is taken, so the next window returns to the origin. */
    at(640, 480, xs, ys, FOLDER_PLACE_SLOTS, FOLDER_PLACE_X, FOLDER_PLACE_Y);

    /* Larger modes keep the same staircase. The first two steps are taken. */
    at(800, 600, NULL, NULL, 0, FOLDER_PLACE_X, FOLDER_PLACE_Y);
    at(1024, 768, xs, ys, 2,
       FOLDER_PLACE_X + 2 * FOLDER_PLACE_DX,
       FOLDER_PLACE_Y + 2 * FOLDER_PLACE_DY);

    /* A step that would leave the frame off the screen is skipped. */
    xs[0] = FOLDER_PLACE_X;
    ys[0] = FOLDER_PLACE_Y;
    xs[1] = FOLDER_PLACE_X + FOLDER_PLACE_DX;
    ys[1] = FOLDER_PLACE_Y + FOLDER_PLACE_DY;
    xs[2] = FOLDER_PLACE_X + 2 * FOLDER_PLACE_DX;
    ys[2] = FOLDER_PLACE_Y + 2 * FOLDER_PLACE_DY;
    at(500, 400, xs, ys, 3, FOLDER_PLACE_X, FOLDER_PLACE_Y);

    printf("folder place ok\n");
    return 0;
}
