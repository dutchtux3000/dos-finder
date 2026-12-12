#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "platform/plat_input.h"

static UiState state;
static int hardware, repeat_calls, last_delay, last_rate;
static long now;

UiState *
ui_get(void)
{
    return &state;
}
long
GrMsecTime(void)
{
    return now;
}
/* This headless keyboard harness has no drawing clip. */
int
ui_clip_hits(int x1, int y1, int x2, int y2)
{
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    return 1;
}
void
ui_invalidate(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
int
plat_keyboard_repeat_is_hardware(void)
{
    return hardware;
}
void
plat_keyboard_repeat(int delay, int rate)
{
    repeat_calls++;
    last_delay = delay;
    last_rate = rate;
}

static int
press(int key, long time)
{
    GrEvent event;

    memset(&event, 0, sizeof(event));
    event.type = GREV_KEY;
    event.p1 = key;
    event.time = time;
    now = time;
    return ui_keyboard_accept(&event);
}

int
main(void)
{
    UiTextField field;
    int calls;

    memset(&state, 0, sizeof(state));
    memset(&field, 0, sizeof(field));
    state.active_win = 0;
    state.menu_open = -1;
    state.windows[0].in_use = 1;
    hardware = 0;
    ui_keyboard_set(500, 10, 500);
    assert(last_delay == 500 && last_rate == 10);
    assert(press('a', 0) && !press('a', 100) && press('a', 500));
    hardware = 1;
    ui_keyboard_set(500, 10, 500);
    assert(press('a', 600) && press('a', 601));
    field.focused = 1;
    ui_keyboard_preview(&state.windows[0], &field, 750, 4, 200);
    assert(last_delay == 250 && last_rate == 30);
    calls = repeat_calls;
    assert(press('x', 1000) && !press('x', 1100) && !press('x', 1300));
    assert(!press('x', 1600) && press('x', 1750));
    assert(repeat_calls == calls);
    field.focused = 0;
    assert(press('x', 1751));
    assert(last_delay == 500 && last_rate == 10 && repeat_calls == calls + 1);
    field.focused = 1;
    assert(press('y', 2000));
    assert(last_delay == 250 && last_rate == 30);
    state.active_win = -1;
    assert(press('y', 2001));
    assert(last_delay == 500 && last_rate == 10);
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
    puts(
        "Keyboard backend policy: host filtering, hardware repeat, preview timing, and focus restoration passed");
    return 0;
}
