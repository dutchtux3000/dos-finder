#include "res/resources.h"
/*
 * Video mode and input setup shared by Finder and the UI gallery.
 */

#include <stdio.h>
#include <string.h>

#include <mgrx.h>

#include "app/types.h"
#include "platform/plat.h"
#include "ui/finderui.h"

static int
arg_eq(const char *a, const char *b)
{
    unsigned char ca, cb;

    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a || *b) {
        ca = (unsigned char)*a;
        cb = (unsigned char)*b;
        if (ca >= 'a' && ca <= 'z') {
            ca = (unsigned char)(ca - 'a' + 'A');
        }
        if (cb >= 'a' && cb <= 'z') {
            cb = (unsigned char)(cb - 'a' + 'A');
        }
        if (ca != cb) {
            return 0;
        }
        if (*a) {
            a++;
        }
        if (*b) {
            b++;
        }
    }
    return 1;
}

int
finder_parse_geometry(const char *s, int *width, int *height)
{
    if (s == NULL || s[0] == '\0' || width == NULL || height == NULL) {
        return FINDER_FALSE;
    }
    if (s[0] == '-' && s[1] == '-') {
        s += 2;
    } else if (s[0] == '-' || s[0] == '/') {
        s += 1;
    }
    if (arg_eq(s, "640x480") || arg_eq(s, "640")) {
        *width = FINDER_RES_VGA_W;
        *height = FINDER_RES_VGA_H;
        return FINDER_TRUE;
    }
    if (arg_eq(s, "800x600") || arg_eq(s, "800")) {
        *width = FINDER_RES_SVGA_W;
        *height = FINDER_RES_SVGA_H;
        return FINDER_TRUE;
    }
    if (arg_eq(s, "1024x768") || arg_eq(s, "1024")) {
        *width = FINDER_RES_XGA_W;
        *height = FINDER_RES_XGA_H;
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

static void
log_mode(void)
{
    const GrVideoDriver *drv;
    const char *name;

    drv = GrCurrentVideoDriver();
    name = (drv != NULL && drv->name != NULL) ? drv->name : "(unknown)";
    plat_log("DOS Finder: %dx%d %d-bit, %lu colors, driver %s",
            GrScreenX(), GrScreenY(), finder_screen_bpp(),
            (unsigned long)GrNumColors(), name);
}

static int
mode_matches(int w, int h)
{
    return GrScreenX() == w && GrScreenY() == h && GrNumColors() >= 2;
}

static int
screen_bpp(void)
{
    const GrVideoMode *vm;

    vm = GrCurrentVideoMode();
    if (vm == NULL) {
        return 0;
    }
    return (int)(unsigned char)vm->bpp;
}

int
finder_screen_bpp(void)
{
    return screen_bpp();
}

int
finder_bpp_label(int raw_bpp)
{
    if (raw_bpp == 4 || raw_bpp == 8) {
        return raw_bpp;
    }
    if (raw_bpp == 15 || raw_bpp == 16) {
        return 16;
    }
    if (raw_bpp == 24 || raw_bpp == 32) {
        return 32;
    }
    return 0;
}

/* One row per size. Banked and linear modes of the same depth share it.
 * depths bits: 1 = 4, 2 = 8, 4 = 16 (15 or 16), 8 = 32 (24 or 32). */
#define FINDER_MODE_MAX 48
#define MODE_D4  1
#define MODE_D8  2
#define MODE_D16 4
#define MODE_D32 8

typedef struct FinderModeSlot {
    short w;
    short h;
    unsigned char depths;
} FinderModeSlot;

static FinderModeSlot g_modes[FINDER_MODE_MAX];
static int g_mode_n;

static int
driver_user_res(void)
{
    const GrVideoDriver *drv;

    drv = GrCurrentVideoDriver();
    if (drv == NULL) {
        return 0;
    }
    return (drv->drvflags & GR_DRIVERF_USER_RESOLUTION) != 0;
}

static int
user_size_ok(int w, int h)
{
    if (w == FINDER_RES_VGA_W && h == FINDER_RES_VGA_H) {
        return 1;
    }
    if (w == FINDER_RES_SVGA_W && h == FINDER_RES_SVGA_H) {
        return 1;
    }
    if (w == FINDER_RES_XGA_W && h == FINDER_RES_XGA_H) {
        return 1;
    }
    return 0;
}

static unsigned char
depth_bit(int label)
{
    if (label == 4) {
        return MODE_D4;
    }
    if (label == 8) {
        return MODE_D8;
    }
    if (label == 16) {
        return MODE_D16;
    }
    if (label == 32) {
        return MODE_D32;
    }
    return 0;
}

static void
mode_add(int w, int h, int label)
{
    int i;
    unsigned char bit;

    bit = depth_bit(label);
    if (bit == 0) {
        return;
    }
    for (i = 0; i < g_mode_n; i++) {
        if (g_modes[i].w == (short)w && g_modes[i].h == (short)h) {
            g_modes[i].depths = (unsigned char)(g_modes[i].depths | bit);
            return;
        }
    }
    if (g_mode_n >= FINDER_MODE_MAX) {
        return;
    }
    g_modes[g_mode_n].w = (short)w;
    g_modes[g_mode_n].h = (short)h;
    g_modes[g_mode_n].depths = bit;
    g_mode_n++;
}

static void
mode_sort(void)
{
    int i, j;
    FinderModeSlot tmp;

    for (i = 1; i < g_mode_n; i++) {
        tmp = g_modes[i];
        j = i;
        while (j > 0
               && (g_modes[j - 1].h > tmp.h
                   || (g_modes[j - 1].h == tmp.h && g_modes[j - 1].w > tmp.w))) {
            g_modes[j] = g_modes[j - 1];
            j--;
        }
        g_modes[j] = tmp;
    }
}

static int
mode_slot(int width, int height)
{
    int i;

    for (i = 0; i < g_mode_n; i++) {
        if (g_modes[i].w == (short)width && g_modes[i].h == (short)height) {
            return i;
        }
    }
    return -1;
}

static int
depth_nth(unsigned char depths, int index)
{
    static const int order[4] = { 4, 8, 16, 32 };
    static const unsigned char bits[4] = {
        MODE_D4, MODE_D8, MODE_D16, MODE_D32
    };
    int i, n;

    n = 0;
    for (i = 0; i < 4; i++) {
        if (depths & bits[i]) {
            if (n == index) {
                return order[i];
            }
            n++;
        }
    }
    return 0;
}

static int
depth_n(unsigned char depths)
{
    int n;

    n = 0;
    if (depths & MODE_D4) {
        n++;
    }
    if (depths & MODE_D8) {
        n++;
    }
    if (depths & MODE_D16) {
        n++;
    }
    if (depths & MODE_D32) {
        n++;
    }
    return n;
}

int
finder_modes_scan(void)
{
    int fm, user, w, h, label;
    const GrVideoMode *mp;

    g_mode_n = 0;
    user = driver_user_res();
    /* GrFirstVideoMode skips present == 0 and walks inherited drivers,
     * so stdvga modes are included when VESA is current. */
    for (fm = (int)GR_firstGraphicsFrameMode;
         fm <= (int)GR_lastGraphicsFrameMode; fm++) {
        mp = GrFirstVideoMode((GrFrameMode)fm);
        while (mp != NULL) {
            w = (int)mp->width;
            h = (int)mp->height;
            label = finder_bpp_label((int)(unsigned char)mp->bpp);
            if (mp->present && label != 0
                && w >= FINDER_RES_VGA_W && h >= FINDER_RES_VGA_H
                && (!user || user_size_ok(w, h))) {
                mode_add(w, h, label);
            }
            mp = GrNextVideoMode(mp);
        }
    }
    mode_sort();
    return g_mode_n;
}

int
finder_mode_count(void)
{
    return g_mode_n;
}

void
finder_mode_size(int index, int *width, int *height)
{
    if (width == NULL || height == NULL) {
        return;
    }
    if (index < 0 || index >= g_mode_n) {
        *width = 0;
        *height = 0;
        return;
    }
    *width = (int)g_modes[index].w;
    *height = (int)g_modes[index].h;
}

int
finder_mode_depth_count(int width, int height)
{
    int i;

    i = mode_slot(width, height);
    if (i < 0) {
        return 0;
    }
    return depth_n(g_modes[i].depths);
}

int
finder_mode_depth_at(int width, int height, int index)
{
    int i;

    i = mode_slot(width, height);
    if (i < 0) {
        return 0;
    }
    return depth_nth(g_modes[i].depths, index);
}

int
finder_mode_has(int width, int height, int bpp)
{
    int i, n;

    n = finder_mode_depth_count(width, height);
    for (i = 0; i < n; i++) {
        if (finder_mode_depth_at(width, height, i) == bpp) {
            return FINDER_TRUE;
        }
    }
    return FINDER_FALSE;
}

#ifdef __DJGPP__
static int
driver_is(const char *name)
{
    const GrVideoDriver *drv;

    drv = GrCurrentVideoDriver();
    if (drv == NULL || drv->name == NULL) {
        return 0;
    }
    return arg_eq(drv->name, name);
}
#endif

static void
select_driver(int width, int height)
{
#ifdef __DJGPP__
    (void)width;
    (void)height;
    /* Install VESA before the mode, including 640x480. A stdvga boot
     * hides every larger mode. Skip when VESA is already current:
     * GrSetDriver resets the screen. This does not probe modes. */
    if (!driver_is("VESA")) {
        if (!GrSetDriver("VESA")) {
            plat_log("DOS Finder: GrSetDriver(\"VESA\") failed");
        }
    }
#else
    (void)width;
    (void)height;
#endif
}

static void
ensure_driver(int width, int height)
{
    select_driver(width, height);
#ifndef __DJGPP__
    /* X11 fills the present flags in init. The window is mapped
     * later, in setmode, so this does not show a mode. */
    if (GrCurrentVideoDriver() == NULL) {
        if (!GrSetDriver(NULL)) {
            plat_log("DOS Finder: GrSetDriver(NULL) failed");
        }
    }
#endif
}

static int
try_raw_bpp(int w, int h, int raw, int label)
{
    int got;

    if (!GrSetMode(GR_width_height_bpp_graphics, w, h, raw)) {
        return FINDER_FALSE;
    }
    if (!mode_matches(w, h)) {
        return FINDER_FALSE;
    }
    got = finder_bpp_label(screen_bpp());
    if (got != label) {
        return FINDER_FALSE;
    }
    return FINDER_TRUE;
}

static int
try_one_bpp(int w, int h, int bpp)
{
    if (bpp != 4 && bpp != 8 && bpp != 16 && bpp != 32) {
        return FINDER_FALSE;
    }
    if (try_raw_bpp(w, h, bpp, bpp)) {
        return FINDER_TRUE;
    }
    /* The driver may store 16-bit as 15 and 32-bit as 24. */
    if (bpp == 16 && try_raw_bpp(w, h, 15, 16)) {
        return FINDER_TRUE;
    }
    if (bpp == 32 && try_raw_bpp(w, h, 24, 32)) {
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

static int
try_bpp_chain(int w, int h)
{
    /* VGA 12h is 4 bpp. VESA 800x600x4 is often missing; asking for 4 bpp
     * then lets MGRX pick inherited stdvga 640x480x4 as the closer match. */
    static const int vga_bpps[4] = { 4, 8, 32, 16 };
    static const int vesa_bpps[4] = { 8, 4, 32, 16 };
    const int *bpps;
    int i;

    if (w == FINDER_RES_VGA_W && h == FINDER_RES_VGA_H) {
        bpps = vga_bpps;
    } else {
        bpps = vesa_bpps;
    }
    for (i = 0; i < 4; i++) {
        if (GrSetMode(GR_width_height_bpp_graphics, w, h, bpps[i])
            && mode_matches(w, h)) {
            return FINDER_TRUE;
        }
    }
    return FINDER_FALSE;
}

static int
finder_try_mode_impl(int width, int height)
{
    if (width <= 0 || height <= 0) {
        width = FINDER_RES_VGA_W;
        height = FINDER_RES_VGA_H;
    }

    select_driver(width, height);

    if (try_bpp_chain(width, height)) {
        log_mode();
        return FINDER_TRUE;
    }

#ifdef __DJGPP__
    if (width == FINDER_RES_VGA_W && height == FINDER_RES_VGA_H) {
        if (!GrSetDriver("stdvga")) {
            plat_log("DOS Finder: GrSetDriver(\"stdvga\") failed");
        }
        if (try_bpp_chain(width, height)) {
            log_mode();
            return FINDER_TRUE;
        }
    }
#endif

    return FINDER_FALSE;
}

int
finder_try_mode(int width, int height)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = finder_try_mode_impl(width, height);
    plat_log_step(started, "video mode requested %dx%d: %s",
                  width, height, result ? "ok" : "failed");
    return result;
}

static int
finder_try_mode_bpp_impl(int width, int height, int bpp)
{
    if (width <= 0 || height <= 0) {
        width = FINDER_RES_VGA_W;
        height = FINDER_RES_VGA_H;
    }
    if (bpp != 4 && bpp != 8 && bpp != 16 && bpp != 32) {
        return finder_try_mode(width, height);
    }

    /* A saved size or depth the driver did not report falls back.
     * The scan needs a current driver. CLI sizes stay on the chain
     * in finder_try_mode and are not checked here. */
    ensure_driver(width, height);
    finder_modes_scan();
    if (!finder_mode_has(width, height, bpp)) {
        return FINDER_FALSE;
    }
    if (try_one_bpp(width, height, bpp)) {
        log_mode();
        return FINDER_TRUE;
    }

#ifdef __DJGPP__
    if (width == FINDER_RES_VGA_W && height == FINDER_RES_VGA_H) {
        if (!GrSetDriver("stdvga")) {
            plat_log("DOS Finder: GrSetDriver(\"stdvga\") failed");
        }
        if (try_one_bpp(width, height, bpp)) {
            log_mode();
            finder_modes_scan();
            return FINDER_TRUE;
        }
    }
#endif

    return FINDER_FALSE;
}

int
finder_try_mode_bpp(int width, int height, int bpp)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = finder_try_mode_bpp_impl(width, height, bpp);
    plat_log_step(started, "video mode requested %dx%d %d-bit: %s",
                  width, height, bpp, result ? "ok" : "failed");
    return result;
}

int
finder_set_mode(int width, int height)
{
    if (width <= 0 || height <= 0) {
        width = FINDER_RES_VGA_W;
        height = FINDER_RES_VGA_H;
    }

    if (finder_try_mode(width, height)) {
        return FINDER_TRUE;
    }

    if (width != FINDER_RES_VGA_W || height != FINDER_RES_VGA_H) {
        plat_log("DOS Finder: cannot set %dx%d, trying %dx%d",
                width, height, FINDER_RES_VGA_W, FINDER_RES_VGA_H);
        if (finder_try_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H)) {
            return FINDER_TRUE;
        }
    }

    plat_log("DOS Finder: cannot set %dx%d graphics mode",
            FINDER_RES_VGA_W, FINDER_RES_VGA_H);
    return FINDER_FALSE;
}

void
finder_init_input(void)
{
    GrEventInit();
    GrEventGenMmove(GR_GEN_MMOVE_ALWAYS);
    GrMouseSetLimits(0, 0, GrMaxX(), GrMaxY());
    GrMouseWarp(GrScreenX() / 2, GrScreenY() / 2);
#ifdef __XWIN__
    GrEventGenWMEnd(GR_GEN_YES);
    GrEventGenExpose(GR_GEN_YES);
#endif
}

void
finder_restore_gfx(void)
{
    unsigned long started;

    started = plat_msec();
    GrSetDefaultFont(&GrFont_PC8x14);
    /* EGAR_* values are allocated in the current mode. */
    icons_init();
    ui_cursors_rebuild();
    plat_log_step(started, "icons and cursors");
#ifdef __XWIN__
    {
        char wt[] = "DOS Finder";
        GrSetWindowTitle(wt);
    }
#endif
}
