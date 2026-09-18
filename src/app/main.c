/*
 * DOS Finder — entry point.
 *
 * FINDER_HELLO (Step 1): checkerboard + "DOS Finder".
 * Default video is 640x480; optional VESA 800x600 and 1024x768.
 * make linux / make dos never define FINDER_HELLO; they run finderui.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgrx.h>
#include <mgrxkeys.h>

#include "app/types.h"
#include "app/app.h"
#include "app/menus.h"
#include "ui/finderui.h"
#include "platform/plat.h"
#include "editor/editor.h"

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

#ifdef __DJGPP__
    if (width != FINDER_RES_VGA_W || height != FINDER_RES_VGA_H) {
        if (!GrSetDriver("VESA")) {
            fprintf(stderr, "DOS Finder: GrSetDriver(\"VESA\") failed\n");
        }
    }
#endif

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

static void
pick_startup_mode(int argc, char **argv, int *width, int *height,
                  const char **open_path, int *show_about)
{
    int i;
    const char *env;

    *width = FINDER_RES_VGA_W;
    *height = FINDER_RES_VGA_H;
    *open_path = NULL;
    *show_about = 0;

    env = getenv("FINDER_RES");
    if (env != NULL && env[0] != '\0') {
        finder_parse_geometry(env, width, height);
    }

    for (i = 1; i < argc; i++) {
        if (argv[i] == NULL || argv[i][0] == '\0') {
            continue;
        }
        if (arg_eq(argv[i], "--about")) {
            *show_about = 1;
            continue;
        }
        if (finder_parse_geometry(argv[i], width, height)) {
            continue;
        }
        if (*open_path == NULL) {
            *open_path = argv[i];
        }
    }
}

#ifdef FINDER_HELLO

static void
draw_checkerboard(void)
{
    static unsigned char checker_bits[2] = { 0xAAu, 0x55u };
    GrBitmap checker;
    GrPattern checker_pat;

    checker.bmp_ptype    = GR_PTYPE_BITMAP;
    checker.bmp_height   = 2;
    checker.bmp_data     = (char *)checker_bits;
    checker.bmp_fgcolor  = GrWhite();
    checker.bmp_bgcolor  = GrBlack();
    checker.bmp_memflags = 0;
    checker_pat.gp_bitmap = checker;
    GrPatternFilledBox(0, 0, GrMaxX(), GrMaxY(), &checker_pat);
}

static void
draw_title_chip(void)
{
    GrTextOption grt;
    char msg[] = "DOS Finder";
    int tw, th, cx, cy, pad, x1, y1, x2, y2;

    grt.txo_font    = GrGetDefaultFont();
    grt.txo_fgcolor = GrBlack();
    grt.txo_bgcolor = GrWhite();
    grt.txo_chrtype = GR_BYTE_TEXT;
    grt.txo_direct  = GR_TEXT_RIGHT;
    grt.txo_xalign  = GR_ALIGN_CENTER;
    grt.txo_yalign  = GR_ALIGN_CENTER;

    GrStringSize(msg, (int)strlen(msg), &grt, &tw, &th);
    cx  = GrSizeX() / 2;
    cy  = GrSizeY() / 2;
    pad = 12;
    x1  = cx - tw / 2 - pad;
    y1  = cy - th / 2 - pad;
    x2  = cx + tw / 2 + pad;
    y2  = cy + th / 2 + pad;
    if (x1 < 0) {
        x1 = 0;
    }
    if (y1 < 0) {
        y1 = 0;
    }
    if (x2 > GrMaxX()) {
        x2 = GrMaxX();
    }
    if (y2 > GrMaxY()) {
        y2 = GrMaxY();
    }

    GrFilledBox(x1, y1, x2, y2, GrWhite());
    GrBox(x1, y1, x2, y2, GrBlack());
    GrDrawString(msg, (int)strlen(msg), cx, cy, &grt);
}

int
main(int argc, char **argv)
{
    GrEvent ev;
    int width, height, show_about;
    const char *open_path;

    pick_startup_mode(argc, argv, &width, &height, &open_path, &show_about);
    (void)open_path;
    (void)show_about;
    if (!finder_set_mode(width, height)) {
        return 1;
    }

    GrEventInit();
    GrMouseDisplayCursor();

    draw_checkerboard();
    draw_title_chip();

    GrEventWaitKeyOrClick(&ev);

    GrMouseEraseCursor();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    return 0;
}

#else /* !FINDER_HELLO */

int
main(int argc, char **argv)
{
    GrEvent ev;
    UiState *ui;
    int width, height, show_about;
    const char *open_path;

    plat_set_exe(argv[0]);
    if (plat_init() != 0) {
        fprintf(stderr, "DOS Finder: plat_init failed\n");
        return 1;
    }
    pick_startup_mode(argc, argv, &width, &height, &open_path, &show_about);
    if (!finder_set_mode(width, height)) {
        return 1;
    }

    finder_init_input();
    finder_restore_gfx();

    boot_begin();
    boot_step("Setting video mode...", 1, 5);
    boot_step("Starting sandbox...", 2, 5);

    if (!ui_init()) {
        fprintf(stderr, "DOS Finder: ui_init failed (backbuffer)\n");
        boot_end();
        GrEventUnInit();
        GrSetMode(GR_default_text);
        return 1;
    }
    boot_step("Loading icons and cursors...", 3, 5);
    app_init();
    boot_step("Scanning Desktop folder...", 4, 5);
    desktop_init();
    menus_init();
    app_sync_menus();
    boot_step("Building desktop...", 5, 5);
    boot_end();
    if (show_about) {
        app_about();
    } else if (open_path != NULL) {
        editor_open_path(open_path);
    }
    ui_frame();

    ui = ui_get();
    for (;;) {
        if (app_should_quit()) {
            break;
        }
        if (ui->dirty || ui_is_tracking()) {
            GrEventRead(&ev);
        } else {
            GrEventWait(&ev);
        }
        if (ev.type != GREV_NULL) {
            ui_dispatch(&ev);
        }
        if (ui->dirty || ui_is_tracking()) {
            ui_frame();
        }
    }

    ui_shutdown();
    GrMouseEraseCursor();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    return 0;
}

#endif /* FINDER_HELLO */
