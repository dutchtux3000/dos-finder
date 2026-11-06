#include <string.h>
#include <mgrx.h>
#include "platform/plat_input.h"
#ifdef __DJGPP__
#include <dpmi.h>

static int g_mouse_hidden;

void
plat_keyboard_repeat(int delay, int rate)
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

#else
void
plat_keyboard_repeat(int delay, int rate)
{
    (void)delay;
    (void)rate;
}
#endif

int
plat_keyboard_repeat_is_hardware(void)
{
#ifdef __DJGPP__
    return 1;
#else
    return 0;
#endif
}

void
plat_mouse_driver_hide(void)
{
#ifdef __DJGPP__
    __dpmi_regs r;

    /* The DOS mouse interrupt can redraw its arrow over our busy sprite.
     * GrMouseDetect does not reset the driver after GrEventInit. */
    if (g_mouse_hidden || !GrMouseDetect()) {
        return;
    }
    memset(&r, 0, sizeof(r));
    r.x.ax = 2;
    __dpmi_int(0x33, &r);
    g_mouse_hidden = 1;
#endif
}

int
plat_mouse_driver_show(void)
{
#ifdef __DJGPP__
    __dpmi_regs r;

    if (!g_mouse_hidden || !GrMouseDetect()) {
        return 0;
    }
    memset(&r, 0, sizeof(r));
    r.x.ax = 1;
    __dpmi_int(0x33, &r);
    g_mouse_hidden = 0;
    return 1;
#else
    return 0;
#endif
}

void
plat_cursor_present(void)
{
#ifdef __DJGPP__
    /* delay(0) cannot present a sprite before the next blocking read. */
    GrSleep(20);
#else
    /* X11 GrSleep flushes the display even for zero milliseconds. */
    GrSleep(0);
#endif
}
