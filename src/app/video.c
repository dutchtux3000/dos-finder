/*
 * Video mode and input setup shared by Finder, the hello screen, and the
 * UI gallery.
 */

#include <stdio.h>
#include <string.h>

#include <mgrx.h>

#include "app/types.h"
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
    fprintf(stderr, "DOS Finder: %dx%d, %lu colors, driver %s\n",
            GrScreenX(), GrScreenY(),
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

static void
select_driver(int width, int height)
{
#ifdef __DJGPP__
    if (width != FINDER_RES_VGA_W || height != FINDER_RES_VGA_H) {
        if (!GrSetDriver("VESA")) {
            fprintf(stderr, "DOS Finder: GrSetDriver(\"VESA\") failed\n");
        }
    }
#else
    (void)width;
    (void)height;
#endif
}

static int
try_one_bpp(int w, int h, int bpp)
{
    if (GrSetMode(GR_width_height_bpp_graphics, w, h, bpp)
        && mode_matches(w, h)
        && screen_bpp() == bpp) {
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

int
finder_try_mode(int width, int height)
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
            fprintf(stderr, "DOS Finder: GrSetDriver(\"stdvga\") failed\n");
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
finder_try_mode_bpp(int width, int height, int bpp)
{
    if (width <= 0 || height <= 0) {
        width = FINDER_RES_VGA_W;
        height = FINDER_RES_VGA_H;
    }
    if (bpp != 4 && bpp != 8 && bpp != 16 && bpp != 32) {
        return finder_try_mode(width, height);
    }

    select_driver(width, height);
    if (try_one_bpp(width, height, bpp)) {
        log_mode();
        return FINDER_TRUE;
    }

#ifdef __DJGPP__
    if (width == FINDER_RES_VGA_W && height == FINDER_RES_VGA_H) {
        if (!GrSetDriver("stdvga")) {
            fprintf(stderr, "DOS Finder: GrSetDriver(\"stdvga\") failed\n");
        }
        if (try_one_bpp(width, height, bpp)) {
            log_mode();
            return FINDER_TRUE;
        }
    }
#endif

    return FINDER_FALSE;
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
        fprintf(stderr, "DOS Finder: cannot set %dx%d, trying %dx%d\n",
                width, height, FINDER_RES_VGA_W, FINDER_RES_VGA_H);
        if (finder_try_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H)) {
            return FINDER_TRUE;
        }
    }

    fprintf(stderr, "DOS Finder: cannot set %dx%d graphics mode\n",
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
    GrSetDefaultFont(&GrFont_PC8x14);
#ifndef FINDER_HELLO
    /* EGAR_* values are allocated in the current mode. */
    icons_init();
    ui_cursors_rebuild();
#else
    GrMouseSetInternalCursor(GR_MCUR_TYPE_ARROW, GrBlack(), GrWhite());
    GrMouseDisplayCursor();
#endif
#ifdef __XWIN__
    {
        char wt[] = "DOS Finder";
        GrSetWindowTitle(wt);
    }
#endif
}
