#include <string.h>
#include "ui/finderui.h"
#include "ui/input_backend.h"
#include "platform/plat_input.h"

static int g_repeat_preview;
static int g_delay = 250;
static int g_rate = 20;
static int g_blink = 500;
static UiWindow *g_owner;
static UiTextField *g_field;
static int g_test_delay, g_test_rate, g_test_blink;
/* MGRX has no release event on X11. A different key or a quiet gap
 * starts a fresh press; only events supplied by the host can be kept. */
static long g_key = -1, g_start, g_last, g_emit, g_epoch;
static int g_mod, g_context = -1;
static int g_seen, g_visible = 1;
static int g_caret_x, g_caret_y, g_caret_h;
static int g_paint_x, g_paint_y, g_paint_w, g_paint_h;

static int
caret_in_region(int x, int y, int h)
{
    return h > 0 && x >= g_paint_x && x < g_paint_x + g_paint_w
           && y < g_paint_y + g_paint_h && y + h > g_paint_y;
}

static int
preview_active(void)
{
    UiState *ui;

    ui = ui_get();
    return g_owner != NULL && g_field != NULL && g_field->focused && g_owner->in_use
           && ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS
           && &ui->windows[ui->active_win] == g_owner && !ui->dialog_open
           && !ui->modal.open && ui->menu_open < 0;
}

static void
sync_context(void)
{
    int test;

    test = preview_active();
    if (test != g_context) {
        g_context = test;
        g_key = -1;
    }
    if (test != g_repeat_preview) {
        /* The draft field filters the fastest BIOS stream in software. */
        plat_keyboard_repeat(test ? 250 : g_delay, test ? 30 : g_rate);
        g_repeat_preview = test;
    }
}

void
ui_keyboard_activity(void)
{
    g_epoch = GrMsecTime();
    g_visible = 1;
}

void
ui_keyboard_set(int delay, int rate, int blink)
{
    g_delay = delay;
    g_rate = rate;
    g_blink = blink;
    g_key = -1;
    ui_keyboard_activity();
    plat_keyboard_repeat(g_delay, g_rate);
    g_repeat_preview = 0;
}

void
ui_keyboard_preview(UiWindow *owner, UiTextField *field, int delay, int rate, int blink)
{
    g_owner = owner;
    g_field = field;
    g_test_delay = delay;
    g_test_rate = rate;
    g_test_blink = blink;
    sync_context();
}

int
ui_input_keyboard_accept(const UiInputEvent *ev)
{
    int delay, rate, quiet;
    long now;

    sync_context();
    if (!g_context && plat_keyboard_repeat_is_hardware()) {
        return 1;
    }
    delay = g_context ? g_test_delay : g_delay;
    rate = g_context ? g_test_rate : g_rate;
    now = ev->time;
    /* Turning delay Off must not bypass a separately selected rate. */
    quiet = delay == 0 ? 250 : delay;
    if (ev->key != g_key || ev->modifiers != g_mod || now < g_last
        || now - g_last > quiet) {
        g_key = ev->key;
        g_mod = ev->modifiers;
        g_start = g_emit = g_last = now;
        return 1;
    }
    g_last = now;
    if (now - g_start < delay || (rate > 0 && (now - g_emit) * rate < 1000)) {
        return 0;
    }
    g_emit = now;
    return 1;
}

int
ui_keyboard_accept(const GrEvent *ev)
{
    UiInputEvent input = ui_input_from_event(ev);

    return ui_input_keyboard_accept(&input);
}

static int
blink_period(void)
{
    return preview_active() ? g_test_blink : g_blink;
}

int
ui_caret_visible(const UiTextField *field, int x, int y, int h)
{
    int period, visible;

    period = (field == g_field && preview_active()) ? g_test_blink : g_blink;
    visible = period == 0 || ((GrMsecTime() - g_epoch) / period) % 2 == 0;
    /* An unrelated partial paint must not consume a pending blink or
     * replace the registered caret with one outside the paint region. */
    if (caret_in_region(x, y, h) && ui_clip_hits(x, y, x, y + h - 1)) {
        /* A blink boundary during a clipped paint must also update the
         * rest of the caret, which may still have the previous phase. */
        if (visible != g_visible && (y < g_paint_y || y + h > g_paint_y + g_paint_h)) {
            ui_invalidate(x, y, 1, h);
        }
        g_seen = 1;
        g_caret_x = x;
        g_caret_y = y;
        g_caret_h = h;
        g_visible = visible;
    }
    return visible;
}

void
ui_keyboard_begin_region(int x, int y, int w, int h)
{
    g_paint_x = x;
    g_paint_y = y;
    g_paint_w = w;
    g_paint_h = h;
    /* Repainting the old caret removes it unless a draw registers it
     * again. Preserve it across damage elsewhere on the screen. */
    if (g_seen && caret_in_region(g_caret_x, g_caret_y, g_caret_h)) {
        g_seen = 0;
    }
}

long
ui_keyboard_wake_ms(long until)
{
    int period;
    long now, next;

    sync_context();
    period = blink_period();
    if (!g_seen || period == 0) {
        return until;
    }
    now = GrMsecTime();
    next = now + period - (now - g_epoch) % period;
    return next - until < 0 ? next : until;
}

void
ui_keyboard_tick(void)
{
    int period, visible;

    sync_context();
    if (!g_seen) {
        return;
    }
    period = blink_period();
    visible = period == 0 || ((GrMsecTime() - g_epoch) / period) % 2 == 0;
    if (visible != g_visible) {
        ui_invalidate(g_caret_x, g_caret_y, 1, g_caret_h);
    }
}
