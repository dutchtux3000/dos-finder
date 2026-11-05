#include <string.h>
#include "ui/finderui.h"
#include "app/prefs.h"
#ifdef __DJGPP__
#include <dpmi.h>
#endif

static int g_delay = PREFS_KEY_DELAY_DEFAULT;
static int g_rate = PREFS_KEY_RATE_DEFAULT;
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
#ifdef __DJGPP__
static int g_bios_test;

static void
bios_repeat(int delay, int rate)
{
    __dpmi_regs r;
    int i, best;
    long diff, nearest;

    /* Off requests the fastest rate the BIOS can supply. */
    if (rate == 0) {
        rate = 30;
    }
    /* BIOS rate = 240 / ((8 + low three bits) * 2^high two bits). */
    best = 0;
    nearest = 0x7fffffffL;
    for (i = 0; i < 32; i++) {
        diff = 240000L / ((8 + (i & 7)) << (i >> 3)) - rate * 1000L;
        if (diff < 0) {
            diff = -diff;
        }
        if (diff < nearest) {
            nearest = diff;
            best = i;
        }
    }
    memset(&r, 0, sizeof(r));
    r.x.ax = 0x0305;
    /* Keep the delay inside the BIOS range before encoding BH. */
    if (delay < 250) {
        delay = 250;
    }
    if (delay > 1000) {
        delay = 1000;
    }
    r.h.bh = (delay / 250) - 1;
    r.h.bl = best;
    __dpmi_int(0x16, &r);
}
#endif

static int
preview_active(void)
{
    UiState *ui;

    ui = ui_get();
    return g_owner != NULL && g_field != NULL && g_field->focused
        && g_owner->in_use && ui->active_win >= 0
        && ui->active_win < UI_MAX_WINDOWS
        && &ui->windows[ui->active_win] == g_owner
        && !ui->dialog_open && !ui->picker_open && ui->menu_open < 0;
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
#ifdef __DJGPP__
    if (test != g_bios_test) {
        /* The draft field filters the fastest BIOS stream in software. */
        bios_repeat(test ? 250 : g_delay, test ? 30 : g_rate);
        g_bios_test = test;
    }
#endif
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
#ifdef __DJGPP__
    bios_repeat(g_delay, g_rate);
    g_bios_test = 0;
#endif
}

void
ui_keyboard_preview(UiWindow *owner, UiTextField *field,
                    int delay, int rate, int blink)
{
    g_owner = owner;
    g_field = field;
    g_test_delay = delay;
    g_test_rate = rate;
    g_test_blink = blink;
    sync_context();
}

int
ui_keyboard_accept(const GrEvent *ev)
{
    int delay, rate, quiet;
    long now;

    sync_context();
#ifdef __DJGPP__
    if (!g_context) {
        return 1;
    }
#endif
    delay = g_context ? g_test_delay : g_delay;
    rate = g_context ? g_test_rate : g_rate;
    now = ev->time;
    /* Turning delay Off must not bypass a separately selected rate. */
    quiet = delay == 0 ? 250 : delay;
    if (ev->p1 != g_key || ev->kbstat != g_mod || now < g_last
        || now - g_last > quiet) {
        g_key = ev->p1;
        g_mod = ev->kbstat;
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
    if (caret_in_region(x, y, h)) {
        /* A blink boundary during a clipped paint must also update the
         * rest of the caret, which may still have the previous phase. */
        if (visible != g_visible
            && (y < g_paint_y || y + h > g_paint_y + g_paint_h)) {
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
