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
#include "app/prefs.h"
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

/* Help exits before plat_init and before any video mode. */
static int
is_help_switch(const char *s)
{
    if (arg_eq(s, "--help") || arg_eq(s, "-h")) {
        return 1;
    }
#ifdef __DJGPP__
    if (arg_eq(s, "/help") || arg_eq(s, "/?")) {
        return 1;
    }
#endif
    return 0;
}

static int
help_requested(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        if (is_help_switch(argv[i])) {
            return 1;
        }
    }
    return 0;
}

static void
print_help(void)
{
    fputs(
        "DOS Finder\n"
        "\n"
        "Usage: finder [options] [path]\n"
        "\n"
        "  --640x480, --800x600, --1024x768\n"
        "      Screen size for this session. Also --640, --800, --1024,\n"
        "      and the DOS forms /640, /800, /1024. Falls back to 640x480\n"
        "      if the mode fails.\n"
        "  --about\n"
        "      Open the About window.\n"
        "  path\n"
        "      Open that file or folder.\n"
        "  --help, -h\n"
        "      Print this text and exit. On DOS, /help and /? do the same.\n"
        "\n"
        "FINDER_RES is the same size override from the environment.\n",
        stdout);
}

static void
pick_startup_mode(int argc, char **argv, int *width, int *height,
                  const char **open_path, int *show_about, int *video_override)
{
    int i;
    const char *env;

    *width = FINDER_RES_VGA_W;
    *height = FINDER_RES_VGA_H;
    *open_path = NULL;
    *show_about = 0;
    if (video_override != NULL) {
        *video_override = 0;
    }

    env = getenv("FINDER_RES");
    if (env != NULL && env[0] != '\0'
        && finder_parse_geometry(env, width, height)) {
        if (video_override != NULL) {
            *video_override = 1;
        }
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
            if (video_override != NULL) {
                *video_override = 1;
            }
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

    if (help_requested(argc, argv)) {
        print_help();
        return 0;
    }
    pick_startup_mode(argc, argv, &width, &height, &open_path, &show_about, NULL);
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
    FinderPrefs saved;
    int width, height, show_about, video_override;
    const char *open_path;

    if (help_requested(argc, argv)) {
        print_help();
        return 0;
    }
    plat_set_exe(argv[0]);
    if (plat_init() != 0) {
        fprintf(stderr, "DOS Finder: plat_init failed\n");
        return 1;
    }
    prefs_load();
    pick_startup_mode(argc, argv, &width, &height, &open_path, &show_about,
                      &video_override);
    if (video_override) {
        if (!finder_set_mode(width, height)) {
            return 1;
        }
    } else {
        prefs_get(&saved);
        if (!finder_try_mode_bpp(saved.width, saved.height, saved.bpp)) {
            if (saved.width != FINDER_RES_VGA_W
                || saved.height != FINDER_RES_VGA_H) {
                fprintf(stderr,
                        "DOS Finder: saved %dx%d %d-bit failed, trying %dx%d\n",
                        saved.width, saved.height, saved.bpp,
                        FINDER_RES_VGA_W, FINDER_RES_VGA_H);
            }
            if (!finder_set_mode(FINDER_RES_VGA_W, FINDER_RES_VGA_H)) {
                return 1;
            }
        }
    }

    finder_init_input();
    finder_restore_gfx();
    /* After GrEventInit, which resets mouse speed to 1:1. */
    prefs_apply();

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
            long wake, rep;
            wake = ui_clock_wake_ms();
            rep = ui_scroll_repeat_ms();
            if (rep >= 0 && (long)(rep - wake) < 0) {
                wake = rep;
            }
            ui_wait_event(&ev, wake);
        }
        if (ev.type != GREV_NULL) {
            ui_dispatch(&ev);
        }
        ui_scroll_repeat_tick();
        if (ui->dirty || ui_is_tracking()) {
            ui_frame();
        } else {
            ui_clock_refresh();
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
