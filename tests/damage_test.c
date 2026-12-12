#include <stdio.h>
#include <stdlib.h>
#include "ui/damage.h"

static int g_fail;

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "fail: %s\n", msg);
        g_fail = 1;
    }
}

static void
test_clip_and_full(void)
{
    UiDamageList d;

    ui_damage_reset(&d);
    ui_damage_add(&d, -4, -4, 10, 8, 100, 80);
    expect(d.all == 0 && d.n == 1, "clip negative origin");
    expect(d.r[0].x == 0 && d.r[0].y == 0, "clipped origin");
    expect(d.r[0].w == 6 && d.r[0].h == 4, "clipped size");

    ui_damage_reset(&d);
    ui_damage_add(&d, 0, 0, 100, 80, 100, 80);
    expect(d.all == 1 && d.n == 0, "exact screen is full");
    expect(d.reason == UI_DAMAGE_SCREEN, "screen request reason");

    ui_damage_reset(&d);
    ui_damage_add(&d, 0, 0, 90, 80, 100, 80);
    expect(d.all == 1, "three quarters becomes full");
    expect(d.reason == UI_DAMAGE_COVERAGE, "coverage reason");
    ui_damage_reset(&d);
    expect(d.reason == UI_DAMAGE_NONE, "reset clears reason");
}

static void
test_merge(void)
{
    UiDamageList d;

    ui_damage_reset(&d);
    ui_damage_add(&d, 10, 10, 20, 20, 200, 200);
    ui_damage_add(&d, 25, 15, 20, 20, 200, 200);
    expect(d.n == 1, "overlap merges");
    expect(d.r[0].x == 10 && d.r[0].y == 10, "union origin");
    expect(d.r[0].w == 35 && d.r[0].h == 25, "union size");

    ui_damage_reset(&d);
    ui_damage_add(&d, 0, 0, 8, 8, 200, 200);
    ui_damage_add(&d, 40, 40, 8, 8, 200, 200);
    expect(d.n == 2, "disjoint stay separate");

    ui_damage_reset(&d);
    ui_damage_add(&d, 0, 0, 10, 10, 200, 200);
    ui_damage_add(&d, 10, 0, 10, 10, 200, 200);
    expect(d.n == 2, "edge touch does not merge");
}

static void
test_overflow(void)
{
    UiDamageList d;
    int i;

    ui_damage_reset(&d);
    for (i = 0; i < UI_DAMAGE_MAX + 4; i++) {
        /* Far apart so they do not merge until the list is full. */
        ui_damage_add(&d, (i % 8) * 20, (i / 8) * 20, 4, 4, 400, 400);
    }
    expect(d.all == 0, "scattered overflow stays partial");
    expect(d.n == 1, "overflow collapses to one rect");
    expect(d.r[0].w > 4 && d.r[0].h > 4, "collapsed rect covers the set");

    ui_damage_reset(&d);
    for (i = 0; i <= UI_DAMAGE_MAX; i++) {
        ui_damage_add(&d, (i % 8) * 50, (i / 8) * 90, 4, 4, 400, 400);
    }
    expect(d.all && d.reason == UI_DAMAGE_CAPACITY, "capacity coverage reason");
}

static void
test_overlap_helper(void)
{
    expect(ui_damage_overlap(0, 0, 10, 10, 9, 9, 2, 2) == 1, "overlap corner");
    expect(ui_damage_overlap(0, 0, 10, 10, 10, 0, 2, 2) == 0, "touch is outside");
    expect(ui_damage_overlap(0, 0, 0, 10, 0, 0, 5, 5) == 0, "empty");
}

static void
test_clip_span(void)
{
    int a, b;

    expect(ui_clip_span(100, 10, 50, 100, 139, &a, &b) == 1, "span inside clip");
    expect(a == 10 && b == 50, "inside keeps the indexes");

    expect(ui_clip_span(100, 10, 50, 105, 110, &a, &b) == 1, "clip cuts both ends");
    expect(a == 15 && b == 21, "cut indexes");

    expect(ui_clip_span(100, 10, 50, 80, 99, &a, &b) == 0,
           "clip ends on the pixel before");
    expect(ui_clip_span(100, 10, 50, 140, 150, &a, &b) == 0,
           "clip starts after the span");
    expect(ui_clip_span(100, 10, 50, 5, 4, &a, &b) == 0, "empty clip");
    expect(ui_clip_span(100, 10, 10, 0, 200, &a, &b) == 0, "empty span");
}

int
main(void)
{
    test_clip_and_full();
    test_merge();
    test_overflow();
    test_overlap_helper();
    test_clip_span();
    if (g_fail) {
        return 1;
    }
    printf("damage_test ok\n");
    return 0;
}
