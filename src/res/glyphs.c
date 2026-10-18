#include "ui/finderui.h"
#include "df_data.h"

/*
 * Menu-bar DF monogram. Art is gfx/glyphs/df.png, baked into df_data.h.
 * The command-key mark below stays a small bitmap in this file.
 */

static const unsigned char cmd_bits[7] = {
    0x3E,
    0x22,
    0x2A,
    0x22,
    0x3E,
    0x08,
    0x08
};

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
    int r, c;
    unsigned char v;

    for (r = 0; r < FINDER_DF_H; r++) {
        for (c = 0; c < FINDER_DF_W; c++) {
            v = finder_df[(r * FINDER_DF_W) + c];
            if (v != 0) {
                GrPlot(x + c, y + r, icon_color(v, invert));
            }
        }
    }
}

void
ui_draw_cmd_glyph(int x, int y, GrColor c)
{
    int r, col;
    unsigned char row;

    for (r = 0; r < 7; r++) {
        row = cmd_bits[r];
        for (col = 0; col < 7; col++) {
            if (row & (unsigned char)(0x40u >> col)) {
                GrPlot(x + col, y + r, c);
            }
        }
    }
}
