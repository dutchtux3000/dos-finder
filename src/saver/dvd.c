#include <stdlib.h>

#include <mgrx.h>

#include "platform/plat.h"
#include "saver/dvd.h"
#include "saver/saver.h"
#include "saver/styles.h"
#include "shell/types.h"
#include "ui/finderui.h"

enum { SAVER_DVD_TILE = ICON_SIZE + 2 * SAVER_DVD_BORDER, SAVER_DVD_DT_MAX = 60000 };

static SaverDvd g_dvd;
static int g_ready;
static int g_mask_icon = -1;
static int g_frame = -1;
static int g_sprite_failed;
static int g_patch_failed;
static int g_patch_w;
static int g_patch_h;
static unsigned long g_last_ms;
static unsigned char g_mask[SAVER_DVD_TILE * SAVER_DVD_TILE];
static GrContext *g_sprite;
static GrContext *g_patch;

/* Unfold one axis into a straight line. Even multiples of `max` travel
 * with the positive sign and odd multiples travel back. Crossing a
 * multiple of `max` is a wall. */
static void
move_axis(int *pos, int *sign, int delta, int max, int *bounced)
{
    long u0, sum, span, u;

    if (max <= 0) {
        if (*pos != 0) {
            *bounced = FINDER_TRUE;
        }
        *pos = 0;
        *sign = 1;
        return;
    }
    if (delta < 0) {
        delta = 0;
    }
    if (*pos < 0) {
        *pos = 0;
    }
    if (*pos > max) {
        *pos = max;
    }
    if (*pos == 0 && *sign < 0) {
        *sign = 1;
        *bounced = FINDER_TRUE;
    } else if (*pos == max && *sign > 0) {
        *sign = -1;
        *bounced = FINDER_TRUE;
    }
    if (*sign < 0) {
        u0 = (long)max + ((long)max - *pos);
    } else {
        u0 = *pos;
    }
    sum = u0 + delta;
    span = (long)max * 2;
    if (delta > 0 && sum / max != u0 / max) {
        *bounced = FINDER_TRUE;
    }
    u = span > 0 ? sum % span : 0;
    if (u < max) {
        *pos = (int)u;
        *sign = 1;
    } else if (u == max) {
        *pos = max;
        *sign = -1;
    } else {
        *pos = (int)(span - u);
        *sign = -1;
    }
}

void
saver_dvd_place(SaverDvd *d, int x, int y, int vx, int vy, int icon, int nicons)
{
    if (d == NULL) {
        return;
    }
    d->x = x;
    d->y = y;
    d->x_rem = 0;
    d->y_rem = 0;
    d->vx = vx < 0 ? -1 : 1;
    d->vy = vy < 0 ? -1 : 1;
    d->nicons = nicons > 0 ? nicons : 0;
    if (d->nicons < 1) {
        d->icon = 0;
    } else {
        if (icon < 0) {
            icon = 0;
        }
        d->icon = icon % d->nicons;
    }
}

int
saver_dvd_advance(SaverDvd *d, int screen_w, int screen_h, int tile, int dt_ms)
{
    long rem;
    int max_x, max_y, pixels, bounced;

    if (d == NULL || dt_ms <= 0) {
        return FINDER_FALSE;
    }
    if (dt_ms > SAVER_DVD_DT_MAX) {
        dt_ms = SAVER_DVD_DT_MAX;
    }
    if (tile < 1) {
        tile = 1;
    }
    max_x = screen_w - tile;
    max_y = screen_h - tile;
    if (max_x < 0) {
        max_x = 0;
    }
    if (max_y < 0) {
        max_y = 0;
    }
    bounced = FINDER_FALSE;
    rem = (long)d->x_rem + (long)SAVER_DVD_SPEED * dt_ms;
    pixels = (int)(rem / 1000);
    d->x_rem = (int)(rem % 1000);
    move_axis(&d->x, &d->vx, pixels, max_x, &bounced);
    rem = (long)d->y_rem + (long)SAVER_DVD_SPEED * dt_ms;
    pixels = (int)(rem / 1000);
    d->y_rem = (int)(rem % 1000);
    move_axis(&d->y, &d->vy, pixels, max_y, &bounced);
    if (bounced && d->nicons > 0) {
        d->icon = (d->icon + 1) % d->nicons;
    }
    return bounced ? FINDER_TRUE : FINDER_FALSE;
}

int
saver_dvd_border_pixel(const unsigned char *px, int n, int border, int x, int y)
{
    int ix, iy, dx, dy, sx, sy, tile;

    if (px == NULL || n < 1 || border < 1) {
        return FINDER_FALSE;
    }
    tile = n + 2 * border;
    if (x < 0 || y < 0 || x >= tile || y >= tile) {
        return FINDER_FALSE;
    }
    ix = x - border;
    iy = y - border;
    if (ix >= 0 && iy >= 0 && ix < n && iy < n && px[(iy * n) + ix] != 0) {
        return FINDER_FALSE;
    }
    for (dy = -border; dy <= border; dy++) {
        for (dx = -border; dx <= border; dx++) {
            sx = ix + dx;
            sy = iy + dy;
            if (sx < 0 || sy < 0 || sx >= n || sy >= n) {
                continue;
            }
            if (px[(sy * n) + sx] != 0) {
                return FINDER_TRUE;
            }
        }
    }
    return FINDER_FALSE;
}

static void
rebuild_mask(void)
{
    const UiIcon *ic;
    const unsigned char *px;
    int x, y;

    ic = saver_icon(g_dvd.icon);
    px = ic != NULL ? ic->px : NULL;
    for (y = 0; y < SAVER_DVD_TILE; y++) {
        for (x = 0; x < SAVER_DVD_TILE; x++) {
            g_mask[(y * SAVER_DVD_TILE) + x] = (unsigned char)saver_dvd_border_pixel(
                px, ICON_SIZE, SAVER_DVD_BORDER, x, y);
        }
    }
    g_mask_icon = g_dvd.icon;
}

static void
drop_contexts(void)
{
    if (g_sprite == NULL && g_patch == NULL) {
        g_mask_icon = -1;
        g_frame = -1;
        return;
    }
    /* Current context is a copy, so switch away before freeing the frames. */
    GrSetContext(GrScreenContext());
    if (g_sprite != NULL) {
        GrDestroyContext(g_sprite);
        g_sprite = NULL;
    }
    if (g_patch != NULL) {
        GrDestroyContext(g_patch);
        g_patch = NULL;
    }
    g_patch_w = 0;
    g_patch_h = 0;
    g_frame = -1;
    g_mask_icon = -1;
}

static void
contexts_match_mode(void)
{
    if (g_sprite == NULL && g_patch == NULL) {
        return;
    }
    if (g_frame != (int)GrCoreFrameMode()) {
        drop_contexts();
    }
}

/* Draw the halo and icon into the current context. */
static void
paint_at(int x, int y)
{
    const UiIcon *ic;
    int sx, sy;

    if (g_mask_icon != g_dvd.icon) {
        rebuild_mask();
    }
    for (sy = 0; sy < SAVER_DVD_TILE; sy++) {
        for (sx = 0; sx < SAVER_DVD_TILE; sx++) {
            if (g_mask[(sy * SAVER_DVD_TILE) + sx]) {
                GrPlot(x + sx, y + sy, ui_hw_white());
            }
        }
    }
    ic = saver_icon(g_dvd.icon);
    if (ic != NULL) {
        ui_icon_blit(x + SAVER_DVD_BORDER, y + SAVER_DVD_BORDER, ic, 0);
    }
}

static int
ensure_sprite(void)
{
    GrContext saved;
    int fresh;

    contexts_match_mode();
    fresh = 0;
    if (g_sprite == NULL) {
        g_sprite = GrCreateContext(SAVER_DVD_TILE, SAVER_DVD_TILE, NULL, NULL);
        if (g_sprite == NULL) {
            if (!g_sprite_failed) {
                plat_log("screensaver: DVD sprite context failed");
                g_sprite_failed = 1;
            }
            return 0;
        }
        g_sprite_failed = 0;
        g_frame = (int)GrCoreFrameMode();
        fresh = 1;
    }
    if (!fresh && g_mask_icon == g_dvd.icon) {
        return 1;
    }
    GrSaveContext(&saved);
    GrSetContext(g_sprite);
    GrFilledBox(0, 0, SAVER_DVD_TILE - 1, SAVER_DVD_TILE - 1, ui_hw_black());
    paint_at(0, 0);
    GrSetContext(&saved);
    return 1;
}

static int
ensure_patch(int w, int h)
{
    if (w < 1 || h < 1) {
        return 0;
    }
    if (g_patch != NULL && g_patch_w >= w && g_patch_h >= h
        && g_frame == (int)GrCoreFrameMode()) {
        return 1;
    }
    if (g_patch != NULL) {
        GrDestroyContext(g_patch);
        g_patch = NULL;
        g_patch_w = 0;
        g_patch_h = 0;
    }
    g_patch = GrCreateContext(w, h, NULL, NULL);
    if (g_patch == NULL) {
        if (!g_patch_failed) {
            plat_log("screensaver: DVD patch context failed");
            g_patch_failed = 1;
        }
        return 0;
    }
    g_patch_failed = 0;
    g_patch_w = w;
    g_patch_h = h;
    g_frame = (int)GrCoreFrameMode();
    return 1;
}

static void
blit_sprite(GrContext *dst, int x, int y)
{
    GrBitBlt(dst, x, y, g_sprite, 0, 0, SAVER_DVD_TILE - 1, SAVER_DVD_TILE - 1,
             GrWRITE);
}

/* The screen is already hardware black, so the sprite is the only update. */
static void
present_on_black(void)
{
    if (!ensure_sprite()) {
        paint_at(g_dvd.x, g_dvd.y);
        return;
    }
    blit_sprite(GrScreenContext(), g_dvd.x, g_dvd.y);
}

/* One blit covers the old tile and the new one, so the icon does not
 * flash black while the halo is plotted. */
static void
present_move(int old_x, int old_y)
{
    GrContext saved;
    int x0, y0, x1, y1, ux, uy, uw, uh;

    if (!ensure_sprite()) {
        GrFilledBox(old_x, old_y, old_x + SAVER_DVD_TILE - 1,
                    old_y + SAVER_DVD_TILE - 1, ui_hw_black());
        paint_at(g_dvd.x, g_dvd.y);
        return;
    }
    x0 = old_x < g_dvd.x ? old_x : g_dvd.x;
    y0 = old_y < g_dvd.y ? old_y : g_dvd.y;
    x1 = old_x > g_dvd.x ? old_x : g_dvd.x;
    y1 = old_y > g_dvd.y ? old_y : g_dvd.y;
    ux = x0;
    uy = y0;
    uw = x1 - x0 + SAVER_DVD_TILE;
    uh = y1 - y0 + SAVER_DVD_TILE;
    if (!ensure_patch(uw, uh)) {
        GrFilledBox(old_x, old_y, old_x + SAVER_DVD_TILE - 1,
                    old_y + SAVER_DVD_TILE - 1, ui_hw_black());
        blit_sprite(GrScreenContext(), g_dvd.x, g_dvd.y);
        return;
    }
    GrSaveContext(&saved);
    GrSetContext(g_patch);
    GrFilledBox(0, 0, uw - 1, uh - 1, ui_hw_black());
    blit_sprite(NULL, g_dvd.x - ux, g_dvd.y - uy);
    GrSetContext(&saved);
    GrBitBlt(GrScreenContext(), ux, uy, g_patch, 0, 0, uw - 1, uh - 1, GrWRITE);
}

static void
place_random(void)
{
    int sw, sh, max_x, max_y, n;

    sw = GrSizeX();
    sh = GrSizeY();
    max_x = sw - SAVER_DVD_TILE;
    max_y = sh - SAVER_DVD_TILE;
    if (max_x < 0) {
        max_x = 0;
    }
    if (max_y < 0) {
        max_y = 0;
    }
    n = saver_icon_count();
    saver_dvd_place(&g_dvd, max_x > 0 ? rand() % (max_x + 1) : 0,
                    max_y > 0 ? rand() % (max_y + 1) : 0, (rand() & 1) ? 1 : -1,
                    (rand() & 1) ? 1 : -1, n > 0 ? rand() % n : 0, n);
    g_ready = 1;
    g_last_ms = (unsigned long)GrMsecTime();
}

void
saver_dvd_init(void)
{
    drop_contexts();
    g_ready = 0;
    g_sprite_failed = 0;
    g_patch_failed = 0;
}

void
saver_dvd_draw(int transition, int exposed)
{
    unsigned long now, elapsed;
    int old_x, old_y, dt, bounced, changed;

    if (!g_ready || transition == SAVER_START) {
        saver_blank_draw();
        place_random();
        present_on_black();
        return;
    }
    bounced = FINDER_FALSE;
    changed = FINDER_FALSE;
    old_x = g_dvd.x;
    old_y = g_dvd.y;
    if (transition == SAVER_FRAME) {
        now = (unsigned long)GrMsecTime();
        elapsed = now - g_last_ms;
        /* A stall resumes from here. Catching up the whole gap would jump. */
        if (elapsed > 100UL) {
            elapsed = 100UL;
        }
        g_last_ms = now;
        dt = (int)elapsed;
        bounced = saver_dvd_advance(&g_dvd, GrSizeX(), GrSizeY(), SAVER_DVD_TILE, dt);
        changed = bounced || g_dvd.x != old_x || g_dvd.y != old_y;
    }
    if (exposed) {
        saver_blank_draw();
        present_on_black();
    } else if (changed) {
        present_move(old_x, old_y);
    }
}
