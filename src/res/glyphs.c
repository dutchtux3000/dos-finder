#include "ui/finderui.h"

/*
 * Original 12x12 "DF" monogram (not a fruit).
 * Rows packed in the high 12 bits of a 16-bit word (MSB = left).
 *
 *  #### ##
 *  #  # #
 *  #  # ##
 *  #  # #
 *  #  # #
 *  #### #
 */
static const unsigned short df_bits[12] = {
    0x0000,
    0xF6C0, /* 1111 0110 1100 */
    0x9240, /* 1001 0010 0100 */
    0x9240,
    0x96C0, /* 1001 0110 1100  F crossbar */
    0x9240,
    0x9200, /* 1001 0010 0000 */
    0xF200, /* 1111 0010 0000 */
    0x0000,
    0x0000,
    0x0000,
    0x0000
};

static const unsigned char cmd_bits[7] = {
    0x3E,
    0x22,
    0x2A,
    0x22,
    0x3E,
    0x08,
    0x08
};

void
ui_draw_df_glyph(int x, int y, int invert)
{
    int r, c;
    unsigned short row;
    GrColor on, off;

    on  = invert ? GrWhite() : GrBlack();
    off = invert ? GrBlack() : GrWhite();
    GrFilledBox(x, y, x + 11, y + 11, off);
    for (r = 0; r < 12; r++) {
        row = df_bits[r];
        for (c = 0; c < 12; c++) {
            if (row & (unsigned short)(0x8000u >> c)) {
                GrPlot(x + c, y + r, on);
            }
        }
    }
}

void
ui_draw_cmd_glyph(int x, int y)
{
    int r, c;
    unsigned char row;

    for (r = 0; r < 7; r++) {
        row = cmd_bits[r];
        for (c = 0; c < 7; c++) {
            if (row & (unsigned char)(0x40u >> c)) {
                GrPlot(x + c, y + r, GrBlack());
            }
        }
    }
}
