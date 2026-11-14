#include <stddef.h>
#include "ui/damage.h"

void
ui_damage_reset(UiDamageList *d)
{
    if (d == NULL) {
        return;
    }
    d->n = 0;
    d->all = 0;
    d->reason = UI_DAMAGE_NONE;
}

int
ui_damage_overlap(int ax, int ay, int aw, int ah,
                  int bx, int by, int bw, int bh)
{
    if (aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0) {
        return 0;
    }
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static void
union_rect(int *x, int *y, int *w, int *h, int ox, int oy, int ow, int oh)
{
    int x2, y2, ox2, oy2;

    x2 = *x + *w;
    y2 = *y + *h;
    ox2 = ox + ow;
    oy2 = oy + oh;
    if (ox < *x) {
        *x = ox;
    }
    if (oy < *y) {
        *y = oy;
    }
    if (ox2 > x2) {
        x2 = ox2;
    }
    if (oy2 > y2) {
        y2 = oy2;
    }
    *w = x2 - *x;
    *h = y2 - *y;
}

static int
covers_most(int w, int h, int sw, int sh)
{
    /* Three quarters of the framebuffer is not worth a partial blit. */
    return (long)w * (long)h * 4 >= (long)sw * (long)sh * 3;
}

int
ui_clip_span(int origin, int start, int end,
             int clip_lo, int clip_hi,
             int *out_start, int *out_end)
{
    int a, b;

    if (out_start == NULL || out_end == NULL) {
        return 0;
    }
    if (end <= start || clip_lo > clip_hi) {
        return 0;
    }
    a = start;
    b = end;
    if (clip_lo > origin) {
        a += clip_lo - origin;
    }
    /* Screen of the last index is origin + (index - start). */
    if (origin + (b - start) - 1 > clip_hi) {
        b = start + (clip_hi - origin) + 1;
    }
    if (a < start) {
        a = start;
    }
    if (b > end) {
        b = end;
    }
    if (b <= a) {
        return 0;
    }
    *out_start = a;
    *out_end = b;
    return 1;
}

void
ui_damage_add(UiDamageList *d, int x, int y, int w, int h, int sw, int sh)
{
    int i, merged;

    if (d == NULL || d->all) {
        return;
    }
    if (sw < 1 || sh < 1) {
        return;
    }
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x >= sw || y >= sh) {
        return;
    }
    if (x + w > sw) {
        w = sw - x;
    }
    if (y + h > sh) {
        h = sh - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }
    if (x == 0 && y == 0 && w == sw && h == sh) {
        d->all = 1;
        d->reason = UI_DAMAGE_SCREEN;
        d->n = 0;
        return;
    }

    /* Fold every overlapping entry into this rect, then append it. */
    merged = 1;
    while (merged) {
        merged = 0;
        for (i = 0; i < d->n; i++) {
            if (!ui_damage_overlap(x, y, w, h,
                                   d->r[i].x, d->r[i].y, d->r[i].w, d->r[i].h)) {
                continue;
            }
            union_rect(&x, &y, &w, &h,
                       d->r[i].x, d->r[i].y, d->r[i].w, d->r[i].h);
            d->r[i] = d->r[d->n - 1];
            d->n--;
            merged = 1;
            break;
        }
    }
    if (covers_most(w, h, sw, sh)) {
        d->all = 1;
        d->reason = UI_DAMAGE_COVERAGE;
        d->n = 0;
        return;
    }
    if (d->n >= UI_DAMAGE_MAX) {
        for (i = 0; i < d->n; i++) {
            union_rect(&x, &y, &w, &h,
                       d->r[i].x, d->r[i].y, d->r[i].w, d->r[i].h);
        }
        d->n = 0;
        if (covers_most(w, h, sw, sh)) {
            d->all = 1;
            d->reason = UI_DAMAGE_CAPACITY;
            return;
        }
    }
    d->r[d->n].x = x;
    d->r[d->n].y = y;
    d->r[d->n].w = w;
    d->r[d->n].h = h;
    d->n++;
}
