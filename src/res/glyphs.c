#include "ui/finderui.h"
#include "glyphs_data.h"

/*
 * Glyphs. Art is the PNGs in gfx/glyphs, baked into glyphs_data.h.
 * df.png is the menu-bar monogram. check.png is the menu check.
 * down.png is the arrow on the right of a pulldown button.
 * lock.png sits to the left of the item count of a read-only folder.
 * The info strip does not invert it.
 * readonly.png is a separate lock, at the lower right of a read-only
 * file or folder icon. A selected icon inverts that badge.
 * An open title, a highlighted row, a pressed button, or a
 * selected icon inverts each opaque pixel to its EGA complement.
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

int
ui_lock_glyph_w(void)
{
    return FINDER_LOCK_W;
}

int
ui_lock_glyph_h(void)
{
    return FINDER_LOCK_H;
}

void
ui_draw_lock_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_lock, FINDER_LOCK_W, FINDER_LOCK_H, invert);
}

int
ui_readonly_glyph_w(void)
{
    return FINDER_READONLY_W;
}

int
ui_readonly_glyph_h(void)
{
    return FINDER_READONLY_H;
}

void
ui_draw_readonly_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_readonly, FINDER_READONLY_W, FINDER_READONLY_H,
               invert);
}

/* Lower right of the icon. A badge taller than a 16 px list icon
 * extends above that icon. The row height stays 16. */
void
ui_draw_readonly_badge(int x, int y, int icon, int invert)
{
    int gw, gh;

    gw = FINDER_READONLY_W;
    gh = FINDER_READONLY_H;
    if (gw < 1 || gh < 1) {
        return;
    }
    draw_glyph(x + icon - gw, y + icon - gh, finder_readonly, gw, gh, invert);
}
