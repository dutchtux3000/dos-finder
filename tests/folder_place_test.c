#include <assert.h>
#include <stdio.h>
#include "shell/folder_place.h"

/* Document windows use the editor's 440 by 280 frame on the same steps. */
#define DOC_W 440
#define DOC_H 280

static void
at(int screen_w, int screen_h, int frame_w, int frame_h, const int *xs, const int *ys,
   int n, int expect_x, int expect_y)
{
    int x, y;

    x = y = -1;
    app_cascade_place(screen_w, screen_h, 20, frame_w, frame_h, xs, ys, n, &x, &y);
    if (x != expect_x || y != expect_y) {
        fprintf(stderr,
                "cascade %d,%d on %dx%d frame %dx%d with %d windows, got %d,%d\n",
                expect_x, expect_y, screen_w, screen_h, frame_w, frame_h, n, x, y);
        assert(x == expect_x && y == expect_y);
    }
}

int
main(void)
{
    int xs[FOLDER_PLACE_SLOTS], ys[FOLDER_PLACE_SLOTS];
    int i, x, y;

    at(640, 480, FOLDER_PLACE_W, FOLDER_PLACE_H, NULL, NULL, 0, FOLDER_PLACE_X,
       FOLDER_PLACE_Y);

    xs[0] = FOLDER_PLACE_X;
    ys[0] = FOLDER_PLACE_Y;
    at(640, 480, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, 1,
       FOLDER_PLACE_X + FOLDER_PLACE_DX, FOLDER_PLACE_Y + FOLDER_PLACE_DY);

    xs[1] = FOLDER_PLACE_X + FOLDER_PLACE_DX;
    ys[1] = FOLDER_PLACE_Y + FOLDER_PLACE_DY;
    at(640, 480, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, 2,
       FOLDER_PLACE_X + 2 * FOLDER_PLACE_DX, FOLDER_PLACE_Y + 2 * FOLDER_PLACE_DY);

    /* A gap is reused. The third window must not sit on the second. */
    xs[1] = FOLDER_PLACE_X + 2 * FOLDER_PLACE_DX;
    ys[1] = FOLDER_PLACE_Y + 2 * FOLDER_PLACE_DY;
    at(640, 480, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, 2,
       FOLDER_PLACE_X + FOLDER_PLACE_DX, FOLDER_PLACE_Y + FOLDER_PLACE_DY);

    /* A window that was moved does not consume a cascade step. */
    xs[0] = 100;
    ys[0] = 100;
    at(640, 480, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, 1, FOLDER_PLACE_X,
       FOLDER_PLACE_Y);

    x = y = 0;
    for (i = 0; i < FOLDER_PLACE_SLOTS; i++) {
        app_cascade_place(1024, 768, 20, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, i, &x,
                          &y);
        assert(x == FOLDER_PLACE_X + i * FOLDER_PLACE_DX);
        assert(y == FOLDER_PLACE_Y + i * FOLDER_PLACE_DY);
        assert(x + FOLDER_PLACE_W <= 1024);
        assert(y + FOLDER_PLACE_H <= 768);
        xs[i] = x;
        ys[i] = y;
    }
    /* Every step is taken, so the next window returns to the origin. */
    at(1024, 768, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, FOLDER_PLACE_SLOTS,
       FOLDER_PLACE_X, FOLDER_PLACE_Y);

    /* VGA fits only eight steps. Larger modes keep the same spacing. */
    at(640, 480, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, 8, FOLDER_PLACE_X,
       FOLDER_PLACE_Y);
    at(800, 600, FOLDER_PLACE_W, FOLDER_PLACE_H, NULL, NULL, 0, FOLDER_PLACE_X,
       FOLDER_PLACE_Y);
    at(1024, 768, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, 2,
       FOLDER_PLACE_X + 2 * FOLDER_PLACE_DX, FOLDER_PLACE_Y + 2 * FOLDER_PLACE_DY);

    /* A step that would leave the frame off the screen is skipped. */
    xs[0] = FOLDER_PLACE_X;
    ys[0] = FOLDER_PLACE_Y;
    xs[1] = FOLDER_PLACE_X + FOLDER_PLACE_DX;
    ys[1] = FOLDER_PLACE_Y + FOLDER_PLACE_DY;
    xs[2] = FOLDER_PLACE_X + 2 * FOLDER_PLACE_DX;
    ys[2] = FOLDER_PLACE_Y + 2 * FOLDER_PLACE_DY;
    at(500, 400, FOLDER_PLACE_W, FOLDER_PLACE_H, xs, ys, 3, FOLDER_PLACE_X,
       FOLDER_PLACE_Y);

    /* A document uses the same steps. A folder on the origin pushes it on. */
    at(640, 480, DOC_W, DOC_H, NULL, NULL, 0, FOLDER_PLACE_X, FOLDER_PLACE_Y);
    xs[0] = FOLDER_PLACE_X;
    ys[0] = FOLDER_PLACE_Y;
    at(640, 480, DOC_W, DOC_H, xs, ys, 1, FOLDER_PLACE_X + FOLDER_PLACE_DX,
       FOLDER_PLACE_Y + FOLDER_PLACE_DY);

    /* Steps 0 through 6 fit a 440-wide frame on 640. Step 7 does not. */
    for (i = 0; i < 7; i++) {
        xs[i] = FOLDER_PLACE_X + i * FOLDER_PLACE_DX;
        ys[i] = FOLDER_PLACE_Y + i * FOLDER_PLACE_DY;
        assert(xs[i] + DOC_W <= 640);
    }
    at(640, 480, DOC_W, DOC_H, xs, ys, 7, FOLDER_PLACE_X, FOLDER_PLACE_Y);
    assert(FOLDER_PLACE_X + 7 * FOLDER_PLACE_DX + DOC_W > 640);

    printf("folder place ok\n");
    return 0;
}
