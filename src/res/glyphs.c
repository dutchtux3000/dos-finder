#include "ui/finderui.h"
#include "glyphs_data.h"

/*
 * Glyphs. Art is the PNGs in gfx/glyphs, baked into glyphs_data.h.
 * df.png is the menu-bar monogram. check.png is the menu check.
 * down.png is the arrow on the right of a pulldown button.
 * An open title, a highlighted row, or a pressed button
 * inverts each opaque pixel to its EGA complement, same as an icon.
 */

static void
draw_glyph(int x, int y, const unsigned char *px, int w, int h, int invert)
{
    int r, c;
    unsigned char v;

    for (r = 0; r < h; r++) {
        for (c = 0; c < w; c++) {
            v = px[(r * w) + c];
            if (v != 0) {
                GrPlot(x + c, y + r, icon_color(v, invert));
            }
        }
    }
}

int
ui_df_glyph_w(void)
{
    return FINDER_DF_W;
}

int
ui_df_glyph_h(void)
{
    return FINDER_DF_H;
}

void
ui_draw_df_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_df, FINDER_DF_W, FINDER_DF_H, invert);
}

int
ui_check_glyph_w(void)
{
    return FINDER_CHECK_W;
}

int
ui_check_glyph_h(void)
{
    return FINDER_CHECK_H;
}

void
ui_draw_check_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_check, FINDER_CHECK_W, FINDER_CHECK_H, invert);
}

int
ui_down_glyph_w(void)
{
    return FINDER_DOWN_W;
}

int
ui_down_glyph_h(void)
{
    return FINDER_DOWN_H;
}

void
ui_draw_down_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_down, FINDER_DOWN_W, FINDER_DOWN_H, invert);
}
