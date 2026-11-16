#include "platform/plat.h"

#ifdef __DJGPP__
#include <dpmi.h>
#include <string.h>

/* BIOS shift flags. Bits 0 and 1 are the right and left Shift keys,
 * the same bits MGRX stores in GRKBS_SHIFT. */
int
plat_shift_down(void)
{
    __dpmi_regs r;

    memset(&r, 0, sizeof(r));
    r.h.ah = 0x12;
    if (__dpmi_int(0x16, &r) != 0) {
        return 0;
    }
    return (r.h.al & 0x03) != 0;
}
#else
#include <X11/Xlib.h>

/* A second display connection. MGRX does not report Shift by itself,
 * and the menu has to change while that key is held. */
static Display *g_dpy;

int
plat_shift_down(void)
{
    Window root, child;
    int rx, ry, wx, wy;
    unsigned int mask;

    if (g_dpy == NULL) {
        g_dpy = XOpenDisplay(NULL);
        if (g_dpy == NULL) {
            return 0;
        }
    }
    if (!XQueryPointer(g_dpy, DefaultRootWindow(g_dpy),
                       &root, &child, &rx, &ry, &wx, &wy, &mask)) {
        return 0;
    }
    (void)root;
    (void)child;
    (void)rx;
    (void)ry;
    (void)wx;
    (void)wy;
    return (mask & ShiftMask) != 0;
}
#endif
