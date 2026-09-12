/*
 * DOS Finder — entry point.
 *
 * FINDER_HELLO (Step 1): 640x480 checkerboard + "DOS Finder".
 * make linux / make dos never define FINDER_HELLO; they run finderui.
 */

#include <stdio.h>
#include <string.h>

#include <mgrx.h>
#include <mgrxkeys.h>

#include "app/types.h"
#include "app/app.h"
#include "app/menus.h"
#include "ui/finderui.h"
#include "platform/plat.h"
#include "editor/editor.h"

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
try_bpp_chain(void)
{
    static const int bpps[3] = { 4, 8, 32 };
    int i;

    for (i = 0; i < 3; i++) {
        if (GrSetMode(GR_width_height_bpp_graphics, 640, 480, bpps[i])
            && GrNumColors() >= 2) {
            return FINDER_TRUE;
        }
    }
    return FINDER_FALSE;
}

int
finder_set_mode(void)
{
    if (try_bpp_chain()) {
        log_mode();
        return FINDER_TRUE;
    }

#ifdef __DJGPP__
    if (!GrSetDriver("stdvga")) {
        fprintf(stderr, "DOS Finder: GrSetDriver(\"stdvga\") failed\n");
    }
    if (try_bpp_chain()) {
        log_mode();
        return FINDER_TRUE;
    }
#endif

    fprintf(stderr, "DOS Finder: cannot set 640x480 graphics mode\n");
    return FINDER_FALSE;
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
main(void)
{
    GrEvent ev;

    if (!finder_set_mode()) {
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

    plat_set_exe(argv[0]);
    if (plat_init() != 0) {
        fprintf(stderr, "DOS Finder: plat_init failed\n");
        return 1;
    }
    if (!finder_set_mode()) {
        return 1;
    }

    GrEventInit();
    GrEventGenMmove(GR_GEN_MMOVE_ALWAYS);
#ifdef __XWIN__
    GrEventGenWMEnd(GR_GEN_YES);
    GrEventGenExpose(GR_GEN_YES);
    {
        char wt[] = "DOS Finder";
        GrSetWindowTitle(wt);
    }
#endif
    GrMouseDisplayCursor();
    GrMouseSetInternalCursor(GR_MCUR_TYPE_ARROW, GrBlack(), GrWhite());
    GrSetDefaultFont(&GrFont_PC8x14);

    if (!ui_init()) {
        fprintf(stderr, "DOS Finder: ui_init failed (backbuffer)\n");
        GrEventUnInit();
        GrSetMode(GR_default_text);
        return 1;
    }
    app_init();
    desktop_init();
    menus_init();
    app_sync_menus();
    if (argc > 1 && argv[1] != NULL && argv[1][0] != '\0') {
        if (strcmp(argv[1], "--about") == 0) {
            ui_frame();
            app_about();
        } else {
            editor_open_path(argv[1]);
        }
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
