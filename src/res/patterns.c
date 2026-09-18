#include "ui/finderui.h"

static unsigned char pat_desk[2]    = { 0xAAu, 0x55u };
static unsigned char pat_stripe[2]  = { 0xFFu, 0x00u };
/* Active scrollbar track: 50% dither reads as dark gray. Idle tracks stay white. */
static unsigned char pat_scroll[2]  = { 0xAAu, 0x55u };

static GrBitmap bmp_desk;
static GrBitmap bmp_stripe;
static GrBitmap bmp_scroll;
static GrPattern gp_desk;
static GrPattern gp_stripe;
static GrPattern gp_scroll;
static int patterns_ready;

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

void
patterns_init(void)
{
    prep_bitmap(&bmp_desk, pat_desk, 2);
    prep_bitmap(&bmp_stripe, pat_stripe, 2);
    prep_bitmap(&bmp_scroll, pat_scroll, 2);
    gp_desk.gp_bitmap   = bmp_desk;
    gp_stripe.gp_bitmap = bmp_stripe;
    gp_scroll.gp_bitmap = bmp_scroll;
    patterns_ready = 1;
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
