#include "ui/finderui.h"

int
ui_get_color_mode(UiColorMode *mode)
{
    if (GrColorInfo == NULL) {
        *mode = (UiColorMode){0};
        return 0;
    }
    mode->colors = GrNumColors();
    mode->indexed = !GrColorInfo->RGBmode;
    return 1;
}

int
ui_color_acquire(int r, int g, int b, UiColor *color)
{
    *color = GrAllocColor(r, g, b);
    return *color != GrNOCOLOR;
}

void
ui_color_release(UiColor color)
{
    GrFreeColor(color);
}

int
ui_palette_reserve(UiColor *cells, int capacity)
{
    int count;
    UiColor cell;

    for (count = 0; count < capacity; count++) {
        cell = GrAllocCell();
        if (cell == GrNOCOLOR) {
            break;
        }
        cells[count] = cell;
    }
    return count;
}

void
ui_palette_set(UiColor cell, int r, int g, int b)
{
    GrSetColor(cell, r, g, b);
}

void
ui_palette_release(const UiColor *cells, int count)
{
    int i;

    for (i = 0; i < count; i++) {
        GrFreeCell(cells[i]);
    }
}

void
ui_color_map_rgba(UiColor *dst, const unsigned char *rgba, unsigned count)
{
    unsigned i;

    for (i = 0; i < count; i++, rgba += 4) {
        dst[i] = GrAllocColor(rgba[0], rgba[1], rgba[2]);
    }
}

void
ui_color_pack_rgba(UiColor *dst, const unsigned char *rgba, unsigned count)
{
    unsigned i;

    for (i = 0; i < count; i++, rgba += 4) {
        dst[i] = GrAllocColorID(rgba[0], rgba[1], rgba[2]);
    }
}

void
ui_color_pack_rgba16(unsigned short *dst, const unsigned char *rgba, unsigned count)
{
    unsigned i;

    for (i = 0; i < count; i++, rgba += 4) {
        dst[i] = (unsigned short)GrAllocColorID(rgba[0], rgba[1], rgba[2]);
    }
}

void
ui_draw_rgba_row(int x, int y, const unsigned char *rgba, int width)
{
    GrContext *c = GrCurrentContext();
    int skip;

    if (width <= 0 || y < GrLowY() || y > GrHighY() || x > GrHighX()
        || GrLowX() > GrHighX() || x <= GrLowX() - width) {
        return;
    }
    if (x < GrLowX()) {
        skip = GrLowX() - x;
        rgba += (size_t)skip * 4;
        width -= skip;
        x += skip;
    }
    if (width > GrHighX() - x + 1) {
        width = GrHighX() - x + 1;
    }
    /* MGRX's RAM16 putscanline calls the driver once per pixel. Pack
     * directly into the clipped backbuffer, never into video memory. */
    if (!c->gc_onscreen && GrCurrentFrameMode() == GR_frameRAM16) {
        char *base = c->gc_baseaddr[0] + (y + c->gc_yoffset) * c->gc_lineoffset;

        ui_color_pack_rgba16((unsigned short *)base + x + c->gc_xoffset, rgba, width);
    } else {
        UiColor row[256];
        int n;

        while (width > 0) {
            n = width > 256 ? 256 : width;
            ui_color_pack_rgba(row, rgba, n);
            ui_draw_scanline(x, y, row, n);
            x += n;
            rgba += n * 4;
            width -= n;
        }
    }
}
