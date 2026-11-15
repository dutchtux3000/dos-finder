#include "res/resources.h"
#include "ui/finderui.h"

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
