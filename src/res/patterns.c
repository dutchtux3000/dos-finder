#include "res/resources.h"
#include "ui/finderui.h"

/* The headless control test paints through GrPatternFilledBox directly. */
#ifndef FINDER_DESK_CACHE
#define FINDER_DESK_CACHE 1
#endif
#if FINDER_DESK_CACHE
#include "platform/plat.h"
#endif

/* Gallery swatch. Window titles draw six lines in ui_window.c instead. */
static unsigned char pat_stripe[2]  = { 0xFFu, 0x00u };
/* Staggered dark gray dots on light gray. Idle tracks stay white. */
static unsigned char pat_scroll[2] = { 0x22u, 0x88u };

/* 8x8, one byte per row, 1 = ink, 0 = background. High bit is the left pixel.
 * 0 = 50% (the v1 dither), 1 = solid, 2 = 25%, 3 = 75%,
 * 4 = horizontal, 5 = vertical, 6 = dots, 7 = grid,
 * 8 = diagonal down-right, 9 = diagonal down-left. */
static const unsigned char k_desk[UI_DESK_PATTERNS][8] = {
    { 0xAAu, 0x55u, 0xAAu, 0x55u, 0xAAu, 0x55u, 0xAAu, 0x55u },
    { 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u },
    { 0x88u, 0x22u, 0x88u, 0x22u, 0x88u, 0x22u, 0x88u, 0x22u },
    { 0x77u, 0xDDu, 0x77u, 0xDDu, 0x77u, 0xDDu, 0x77u, 0xDDu },
    { 0x00u, 0xFFu, 0x00u, 0xFFu, 0x00u, 0xFFu, 0x00u, 0xFFu },
    { 0xAAu, 0xAAu, 0xAAu, 0xAAu, 0xAAu, 0xAAu, 0xAAu, 0xAAu },
    { 0x88u, 0x00u, 0x00u, 0x00u, 0x88u, 0x00u, 0x00u, 0x00u },
    { 0xFFu, 0xAAu, 0xFFu, 0xAAu, 0xFFu, 0xAAu, 0xFFu, 0xAAu },
    { 0x88u, 0x44u, 0x22u, 0x11u, 0x88u, 0x44u, 0x22u, 0x11u },
    { 0x11u, 0x22u, 0x44u, 0x88u, 0x11u, 0x22u, 0x44u, 0x88u }
};

static unsigned char g_desk_bits[8];
static unsigned char g_prev_bits[8];

static GrBitmap bmp_desk;
static GrBitmap bmp_stripe;
static GrBitmap bmp_scroll;
static GrPattern gp_desk;
static GrPattern gp_stripe;
static GrPattern gp_scroll;
static int patterns_ready;
static int g_desk_color = 15;
static int g_desk_pat;

static void
prep_bitmap(GrBitmap *b, unsigned char *bits, int height)
{
    b->bmp_ptype    = GR_PTYPE_BITMAP;
    b->bmp_height   = height;
    b->bmp_data     = (char *)bits;
    b->bmp_fgcolor  = GrBlack();
    b->bmp_bgcolor  = GrWhite();
    b->bmp_memflags = 0;
}

static void
clamp_choice(int *color, int *pat)
{
    if (*color < 0) {
        *color = 0;
    }
    if (*color > 15) {
        *color = 15;
    }
    if (*pat < 0 || *pat >= UI_DESK_PATTERNS) {
        *pat = 0;
    }
}

static void
copy_bits(unsigned char *dst, int pat)
{
    int i;

    for (i = 0; i < 8; i++) {
        dst[i] = k_desk[pat][i];
    }
}

static GrColor
desk_ink(int color)
{
    /* Black ink on the chosen background. Black backgrounds use white ink
     * so a dither stays visible. */
    if (color == 0) {
        return icons_ega(15);
    }
    return icons_ega(0);
}

static void
fill_choice(int x1, int y1, int x2, int y2, unsigned char *bits,
            int color, int pat)
{
    GrBitmap bmp;
    GrPattern gp;

    clamp_choice(&color, &pat);
    copy_bits(bits, pat);
    bmp.bmp_ptype    = GR_PTYPE_BITMAP;
    bmp.bmp_height   = 8;
    bmp.bmp_data     = (char *)bits;
    bmp.bmp_fgcolor  = desk_ink(color);
    bmp.bmp_bgcolor  = icons_ega(color);
    bmp.bmp_memflags = 0;
    gp.gp_bitmap = bmp;
    GrPatternFilledBox(x1, y1, x2, y2, &gp);
}

static void
rebuild_desk(void)
{
    int color, pat;

    color = g_desk_color;
    pat = g_desk_pat;
    clamp_choice(&color, &pat);
    g_desk_color = color;
    g_desk_pat = pat;
    copy_bits(g_desk_bits, pat);
    prep_bitmap(&bmp_desk, g_desk_bits, 8);
    bmp_desk.bmp_fgcolor = desk_ink(color);
    bmp_desk.bmp_bgcolor = icons_ega(color);
    gp_desk.gp_bitmap = bmp_desk;
}

#if FINDER_DESK_CACHE
/* One screen of the current pattern, only for 16-color and 256-color
 * modes. A mixed row there is one drawpixel per pixel, and the screen is
 * banked, so a 486 repaints the whole desktop on every damaged rectangle.
 * Later fills copy from this picture instead. Deeper modes are linear and
 * keep the direct pattern fill. A solid pattern is already one hline. */
static GrContext *g_desk_cache;
static int g_cache_w;
static int g_cache_h;
static int g_cache_color;
static int g_cache_pat;
static GrColor g_cache_fg;
static GrColor g_cache_bg;
static GrFrameMode g_cache_frame;
static int g_fail_w;
static int g_fail_h;
static int g_fail_color;
static int g_fail_pat;
static GrColor g_fail_fg;
static GrColor g_fail_bg;
static GrFrameMode g_fail_frame;

static int
desk_cache_matches(int w, int h)
{
    return g_desk_cache != NULL
        && g_cache_w == w && g_cache_h == h
        && g_cache_frame == GrCoreFrameMode()
        && g_cache_color == g_desk_color && g_cache_pat == g_desk_pat
        && g_cache_fg == bmp_desk.bmp_fgcolor
        && g_cache_bg == bmp_desk.bmp_bgcolor;
}

static int
desk_fail_matches(int w, int h)
{
    return g_fail_w == w && g_fail_h == h
        && g_fail_frame == GrCoreFrameMode()
        && g_fail_color == g_desk_color && g_fail_pat == g_desk_pat
        && g_fail_fg == bmp_desk.bmp_fgcolor
        && g_fail_bg == bmp_desk.bmp_bgcolor;
}

static void
desk_cache_free(void)
{
    if (g_desk_cache != NULL) {
        GrDestroyContext(g_desk_cache);
        g_desk_cache = NULL;
    }
    g_cache_w = 0;
    g_cache_h = 0;
}

/* 4 bpp is 16 colors and 8 bpp is 256. Pattern 1 is the solid tile. */
static int
desk_cache_wanted(void)
{
    const GrVideoMode *vm;
    int bpp;

    if (g_desk_pat == 1) {
        return 0;
    }
    vm = GrCurrentVideoMode();
    if (vm == NULL) {
        return 0;
    }
    bpp = (int)(unsigned char)vm->bpp;
    return bpp == 4 || bpp == 8;
}

static int
desk_cache_ensure(void)
{
    GrContext saved;
    int w, h;
    unsigned long started;

    if (GrCurrentMode() == GR_default_text) {
        return 0;
    }
    w = GrScreenX();
    h = GrScreenY();
    if (w <= 0 || h <= 0) {
        return 0;
    }
    if (!desk_cache_wanted()) {
        desk_cache_free();
        g_fail_w = 0;
        g_fail_h = 0;
        return 0;
    }
    if (desk_cache_matches(w, h)) {
        return 1;
    }
    if (desk_fail_matches(w, h)) {
        return 0;
    }
    desk_cache_free();
    started = plat_msec();
    g_desk_cache = GrCreateContext(w, h, NULL, NULL);
    if (g_desk_cache == NULL) {
        g_fail_w = w;
        g_fail_h = h;
        g_fail_frame = GrCoreFrameMode();
        g_fail_color = g_desk_color;
        g_fail_pat = g_desk_pat;
        g_fail_fg = bmp_desk.bmp_fgcolor;
        g_fail_bg = bmp_desk.bmp_bgcolor;
        plat_log("desktop cache %dx%d failed", w, h);
        return 0;
    }
    GrSaveContext(&saved);
    GrSetContext(g_desk_cache);
    GrPatternFilledBox(0, 0, w - 1, h - 1, &gp_desk);
    GrSetContext(&saved);
    g_cache_w = w;
    g_cache_h = h;
    g_cache_frame = GrCoreFrameMode();
    g_cache_color = g_desk_color;
    g_cache_pat = g_desk_pat;
    g_cache_fg = bmp_desk.bmp_fgcolor;
    g_cache_bg = bmp_desk.bmp_bgcolor;
    g_fail_w = 0;
    g_fail_h = 0;
    plat_log_step(started, "desktop cache %dx%d pattern %d color %d",
                  w, h, g_desk_pat, g_desk_color);
    return 1;
}

static int
desk_cache_blit(int x1, int y1, int x2, int y2)
{
    if (!desk_cache_ensure()) {
        return 0;
    }
    /* NULL destination is the context the caller is already painting. */
    GrBitBlt(NULL, x1, y1, g_desk_cache, x1, y1, x2, y2, GrWRITE);
    return 1;
}
#endif

void
patterns_cache_drop(void)
{
#if FINDER_DESK_CACHE
    desk_cache_free();
    g_fail_w = 0;
    g_fail_h = 0;
#endif
}

void
patterns_init(void)
{
    patterns_rebind();
    patterns_ready = 1;
}

void
patterns_set_desktop(int color, int pattern)
{
    g_desk_color = color;
    g_desk_pat = pattern;
    rebuild_desk();
#if FINDER_DESK_CACHE
    desk_cache_ensure();
#endif
}

void
patterns_rebind(void)
{
    prep_bitmap(&bmp_stripe, pat_stripe, 2);
    prep_bitmap(&bmp_scroll, pat_scroll, 2);
    bmp_scroll.bmp_fgcolor = icons_ega(8);
    bmp_scroll.bmp_bgcolor = icons_ega(7);
    gp_stripe.gp_bitmap = bmp_stripe;
    gp_scroll.gp_bitmap = bmp_scroll;
    rebuild_desk();
#if FINDER_DESK_CACHE
    desk_cache_ensure();
#endif
}

void
patterns_preview(int x1, int y1, int x2, int y2, int color, int pattern)
{
    fill_choice(x1, y1, x2, y2, g_prev_bits, color, pattern);
}

void
ui_fill_desktop(int x1, int y1, int x2, int y2)
{
    if (!patterns_ready) {
        patterns_init();
    }
#if FINDER_DESK_CACHE
    if (desk_cache_blit(x1, y1, x2, y2)) {
        return;
    }
#endif
    GrPatternFilledBox(x1, y1, x2, y2, &gp_desk);
}

void
ui_fill_stripes(int x1, int y1, int x2, int y2)
{
    if (!patterns_ready) {
        patterns_init();
    }
    GrPatternFilledBox(x1, y1, x2, y2, &gp_stripe);
}

void
ui_fill_scroll(int x1, int y1, int x2, int y2)
{
    if (!patterns_ready) {
        patterns_init();
    }
    GrPatternFilledBox(x1, y1, x2, y2, &gp_scroll);
}
