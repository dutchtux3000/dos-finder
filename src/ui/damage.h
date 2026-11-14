#ifndef FINDER_DAMAGE_H
#define FINDER_DAMAGE_H

/* Damaged screen rectangles. No MGRX calls: the list is pure geometry
 * so a host test can coalesce it. Coordinates are pixels, origin top-left.
 * A rect is half-open: [x, x+w) by [y, y+h). */

#define UI_DAMAGE_MAX 32

enum {
    UI_DAMAGE_NONE, UI_DAMAGE_EXPLICIT, UI_DAMAGE_SCREEN,
    UI_DAMAGE_COVERAGE, UI_DAMAGE_CAPACITY, UI_DAMAGE_FALLBACK
};

typedef struct {
    int x, y, w, h;
} UiDamage;

typedef struct {
    UiDamage r[UI_DAMAGE_MAX];
    int n;
    int reason; /* Why the list became a full-screen repaint. */
    int all; /* 1: the whole screen, r[] is empty */
} UiDamageList;

void ui_damage_reset(UiDamageList *d);
/* Clip to the screen and merge overlaps. A rect that covers most of the
 * screen, or a list that will not fit, becomes d->all. */
void ui_damage_add(UiDamageList *d, int x, int y, int w, int h, int sw, int sh);
int  ui_damage_overlap(int ax, int ay, int aw, int ah,
                       int bx, int by, int bw, int bh);
/* Intersect content indexes [start, end) drawn at screen `origin`
 * with the inclusive clip [clip_lo, clip_hi]. One content step is one
 * screen pixel. Returns 0 when the intersection is empty. */
int  ui_clip_span(int origin, int start, int end,
                  int clip_lo, int clip_hi,
                  int *out_start, int *out_end);

#endif
