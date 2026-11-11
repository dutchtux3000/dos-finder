#include "ui/finderui.h"

/* Disabled ink uses one screen-aligned pattern in every control. */
static void
dither(int x, int y, int w, int h)
{
    int px, py;

    for (py = y; py < y + h; py++) {
        for (px = x; px < x + w; px++) {
            if ((px + py) & 1) GrPlot(px, py, GrWhite());
        }
    }
}

void
ui_draw_checkbox(int x, int y, int size, int on, int pressed)
{
    GrColor ink;

    if (size < 5) return;
    ink = pressed ? GrWhite() : GrBlack();
    if (pressed) ui_fill_black(x, y, x + size - 1, y + size - 1);
    else ui_fill_white(x, y, x + size - 1, y + size - 1);
    GrBox(x, y, x + size - 1, y + size - 1, GrBlack());
    if (on) {
        GrLine(x + 2, y + 2, x + size - 3, y + size - 3, ink);
        GrLine(x + size - 3, y + 2, x + 2, y + size - 3, ink);
    }
}

void
ui_draw_slider(int x, int y, int length, int vertical,
                unsigned long value, unsigned long maximum)
{
    int span, pos, thumb;

    if (length < 1) return;
    thumb = length < UI_SLIDER_THUMB ? length : UI_SLIDER_THUMB;
    span = length - thumb;
    if (value > maximum) value = maximum;
    /* long double also avoids overflow when host unsigned long is 64 bits. */
    pos = maximum ? (int)((long double)value * span / maximum) : 0;
    if (vertical) {
        GrLine(x + 10, y, x + 10, y + length - 1, GrBlack());
        ui_fill_white(x + 2, y + pos, x + 17, y + pos + thumb - 1);
        GrBox(x + 2, y + pos, x + 17, y + pos + thumb - 1, GrBlack());
    } else {
        GrLine(x, y + 10, x + length - 1, y + 10, GrBlack());
        ui_fill_white(x + pos, y + 2, x + pos + thumb - 1, y + 17);
        GrBox(x + pos, y + 2, x + pos + thumb - 1, y + 17, GrBlack());
    }
}

void
ui_draw_glyph_button(int x, int y, int w, int h, UiGlyphDraw draw,
                      int gw, int gh, int pressed, int disabled)
{
    int gx, gy;

    if (disabled) pressed = 0;
    ui_draw_button(x, y, w, h, "", pressed, 0);
    gx = x + (w - gw) / 2;
    gy = y + (h - gh) / 2;
    ui_clip_push(x + 1, y + 1, x + w - 2, y + h - 2);
    if (draw != NULL) draw(gx, gy, pressed);
    if (disabled) dither(gx, gy, gw, gh);
    ui_clip_pop();
}

void
ui_draw_button_disabled(int x, int y, int w, int h, const char *label)
{
    ui_draw_button(x, y, w, h, label, 0, 0);
    dither(x + 2, y + 2, w - 4, h - 4);
}

void
ui_draw_popup_disabled(int x, int y, int w, int h, const char *label)
{
    ui_draw_popup(x, y, w, h, label, 0, 0);
    dither(x + 1, y + 1, w - 2, h - 2);
}

int
ui_choice_row_at(int x, int y, int w, int row_h, int count,
                  int top, int rows, int mx, int my)
{
    int row;

    if (row_h < 1 || top < 0 || rows < 1 || count <= top) return -1;
    if (!ui_in_rect(mx, my, x + 1, y + 1, w - 2, rows * row_h)) return -1;
    row = top + (my - y - 1) / row_h;
    return row < count ? row : -1;
}

void
ui_draw_choice_list(int x, int y, int w, int row_h, int count,
                     int top, int rows, int selected, int hilite,
                     UiChoiceLabel label, void *ctx)
{
    int i, iy, h, on, gh, lx;
    GrColor fg, bg;

    if (w < 3 || row_h < 1 || rows < 1 || top < 0) return;
    h = rows * row_h + 2;
    ui_drop_shadow(x, y, w, h);
    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    gh = ui_check_glyph_h();
    lx = x + 2 + ui_check_glyph_w() + 2;
    ui_clip_push(x + 1, y + 1, x + w - 2, y + h - 2);
    for (i = top; i < count && i - top < rows; i++) {
        iy = y + 1 + (i - top) * row_h;
        on = i == hilite;
        fg = on ? GrWhite() : GrBlack();
        bg = on ? GrBlack() : GrWhite();
        if (on) ui_fill_black(x + 1, iy, x + w - 2, iy + row_h - 1);
        ui_clip_push(lx, iy, x + w - 2, iy + row_h - 1);
        ui_text(lx, iy + (row_h - ui_text_height()) / 2, label(ctx, i), fg, bg);
        ui_clip_pop();
        if (i == selected) ui_draw_check_glyph(x + 2, iy + (row_h - gh) / 2, on);
    }
    ui_clip_pop();
}
