#include <mgrxkeys.h>

#include "ui/finderui.h"
#include "ui/input_backend.h"
#include "res/resources.h"

int
ui_input_tab_direction(const UiInputEvent *ev)
{
    if (ev->modifiers & (GRKBS_CTRL | GRKBS_ALT)) return 0;
    if (ev->key == GrKey_BackTab) return -1;
    if (ev->key != GrKey_Tab && ev->key != '\t') return 0;
    return (ev->modifiers & GRKBS_SHIFT) ? -1 : 1;
}

int
ui_tab_direction(const GrEvent *ev)
{
    UiInputEvent input = ui_input_from_event(ev);

    return ui_input_tab_direction(&input);
}

int
ui_focus_next(const int *order, int count, int current, int direction)
{
    int i;

    if (count < 1 || direction == 0) return current;
    for (i = 0; i < count; i++) {
        if (order[i] == current) {
            return order[(i + (direction > 0 ? 1 : count - 1)) % count];
        }
    }
    return order[direction > 0 ? 0 : count - 1];
}

void
ui_draw_focus_outline(int x, int y, int w, int h, int outset)
{
    int left, right, top, bottom, px, py;
    GrColor ink[2];

    if (w < 1 || h < 1) return;
    left = x - outset;
    right = x + w - 1 + outset;
    top = y - outset;
    bottom = y + h - 1 + outset;
    ink[0] = GrBlack();
    ink[1] = GrWhite();
    for (px = left; px <= right; px++) {
        GrPlot(px, top, ink[(px + top) & 1]);
        GrPlot(px, bottom, ink[(px + bottom) & 1]);
    }
    for (py = top + 1; py < bottom; py++) {
        GrPlot(left, py, ink[(left + py) & 1]);
        GrPlot(right, py, ink[(right + py) & 1]);
    }
}

int
ui_choice_navigate(long key, int count, int *row)
{
    int next;

    if (key != GrKey_Up && key != GrKey_Down && key != GrKey_Home && key != GrKey_End) {
        return 0;
    }
    if (count < 1) {
        next = -1;
    } else if (key == GrKey_Home) {
        next = 0;
    } else if (key == GrKey_End) {
        next = count - 1;
    } else if (key == GrKey_Up) {
        next = *row < 0 ? count - 1 : *row - 1;
    } else {
        next = *row + 1;
    }
    if (count > 0 && next < 0) {
        next = 0;
    }
    if (count > 0 && next >= count) {
        next = count - 1;
    }
    *row = next;
    return 1;
}

int
ui_choice_release(int row, int opening_press, int over_button)
{
    if (row == UI_CHOICE_SCROLL_UP || row == UI_CHOICE_SCROLL_DOWN
        || (opening_press && (over_button || row == 0))) {
        return UI_CHOICE_KEEP;
    }
    return row;
}

/* Disabled ink uses one screen-aligned pattern in every control. */
static void
dither(int x, int y, int w, int h)
{
    int px, py;

    for (py = y; py < y + h; py++) {
        for (px = x; px < x + w; px++) {
            if ((px + py) & 1) {
                GrPlot(px, py, GrWhite());
            }
        }
    }
}

void
ui_draw_checkbox(int x, int y, int size, int on, int pressed)
{
    GrColor ink;

    if (size < 5) return;
    ink = pressed ? GrWhite() : GrBlack();
    if (pressed) {
        ui_fill_black(x, y, x + size - 1, y + size - 1);
    } else {
        ui_fill_white(x, y, x + size - 1, y + size - 1);
    }
    GrBox(x, y, x + size - 1, y + size - 1, GrBlack());
    if (on) {
        GrLine(x + 2, y + 2, x + size - 3, y + size - 3, ink);
        GrLine(x + size - 3, y + 2, x + 2, y + size - 3, ink);
    }
}

int
ui_slider_offset(int length, unsigned long value, unsigned long maximum)
{
    int span;

    if (length <= UI_SLIDER_THUMB || !maximum) return 0;
    span = length - UI_SLIDER_THUMB;
    if (value >= maximum) return span;
    /* Avoid overflow even when unsigned long is 64 bits. */
    return (int)((long double)value * span / maximum);
}

void
ui_draw_slider(int x, int y, int length, int vertical, unsigned long value,
               unsigned long maximum)
{
    int pos, thumb;

    if (length < 1) return;
    thumb = length < UI_SLIDER_THUMB ? length : UI_SLIDER_THUMB;
    pos = ui_slider_offset(length, value, maximum);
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

int
ui_slider_key(long key, unsigned long maximum, unsigned long step, unsigned long *value)
{
    unsigned long current;

    current = *value < maximum ? *value : maximum;
    if (key == GrKey_Home) {
        current = 0;
    } else if (key == GrKey_End) {
        current = maximum;
    } else if (key == GrKey_Left) {
        current = current > step ? current - step : 0;
    } else if (key == GrKey_Right) {
        current = maximum - current > step ? current + step : maximum;
    } else {
        return 0;
    }
    *value = current;
    return 1;
}

unsigned long
ui_slider_value_at(int position, int length, unsigned long maximum, int snap_nearest)
{
    int span, offset;
    unsigned long long remainder;

    if (length <= UI_SLIDER_THUMB || position <= UI_SLIDER_THUMB / 2) return 0;
    span = length - UI_SLIDER_THUMB;
    offset = position - UI_SLIDER_THUMB / 2;
    if (offset >= span) return maximum;
    /* Split the product so even a full-width unsigned long range is safe. */
    remainder = (unsigned long long)(maximum % span) * offset;
    if (snap_nearest) {
        remainder += span / 2;
    }
    return (maximum / span) * offset + (unsigned long)(remainder / span);
}

void
ui_draw_swatch(int x, int y, int w, int h, int color, int pattern, int selected,
               int focused)
{
    if (selected) {
        GrBox(x - 2, y - 2, x + w + 1, y + h + 1, GrBlack());
    }
    if (pattern < 0) {
        GrFilledBox(x + 1, y + 1, x + w - 2, y + h - 2, icons_ega(color));
    } else {
        patterns_preview(x + 1, y + 1, x + w - 2, y + h - 2, color, pattern);
    }
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    if (focused) {
        ui_draw_focus_outline(x, y, w, h, 3);
    }
}

int
ui_swatch_key(long key, int count, int *selected)
{
    if (count < 1) return 0;
    if (key == GrKey_Home) {
        *selected = 0;
    } else if (key == GrKey_End) {
        *selected = count - 1;
    } else if (key == GrKey_Left) {
        *selected = (*selected + count - 1) % count;
    } else if (key == GrKey_Right) {
        *selected = (*selected + 1) % count;
    } else {
        return 0;
    }
    return 1;
}

void
ui_draw_glyph_button(int x, int y, int w, int h, UiGlyphDraw draw, int gw, int gh,
                     int pressed, int disabled, int focused)
{
    int gx, gy;

    if (disabled) {
        pressed = 0;
    }
    ui_draw_button(x, y, w, h, "", pressed, focused && !disabled);
    gx = x + (w - gw) / 2;
    gy = y + (h - gh) / 2;
    ui_clip_push(x + 1, y + 1, x + w - 2, y + h - 2);
    if (draw != NULL) {
        draw(gx, gy, pressed);
    }
    if (disabled) {
        dither(gx, gy, gw, gh);
    }
    ui_clip_pop();
}

void
ui_draw_button_disabled(int x, int y, int w, int h, const char *label)
{
    ui_draw_button(x, y, w, h, label, 0, 0);
    dither(x + 2, y + 2, w - 4, h - 4);
}

void
ui_draw_button_font_disabled(int x, int y, int w, int h, const char *label,
                             GrFont *font)
{
    if (font == NULL) {
        ui_draw_button_disabled(x, y, w, h, label);
        return;
    }
    ui_draw_button_font(x, y, w, h, label, 0, 0, font);
    dither(x + 2, y + 2, w - 4, h - 4);
}

void
ui_draw_popup_disabled(int x, int y, int w, int h, const char *label)
{
    ui_draw_popup(x, y, w, h, label, 0, 0);
    dither(x + 1, y + 1, w - 2, h - 2);
}

int
ui_popup_scroll_hit(const UiBox *box, int mx, int my)
{
    if (ui_in_rect(mx, my, box->x + 1, box->y + 1, box->w - 2, UI_POPUP_SCROLL_H)) {
        return UI_CHOICE_SCROLL_UP;
    }
    if (ui_in_rect(mx, my, box->x + 1, box->y + box->h - 1 - UI_POPUP_SCROLL_H,
                   box->w - 2, UI_POPUP_SCROLL_H)) {
        return UI_CHOICE_SCROLL_DOWN;
    }
    return -1;
}

static void
draw_scroll_arrow(int x, int center_y, int dir, int enabled)
{
    int row, y, px;

    for (row = 0; row < 4; row++) {
        y = center_y + dir * (row - 2);
        if (enabled) {
            GrLine(x - row, y, x + row, y, GrBlack());
        } else {
            for (px = x - row; px <= x + row; px++) {
                if ((px + y) % 2 == 0) GrPlot(px, y, GrBlack());
            }
        }
    }
}

void
ui_draw_popup_scroll(const UiBox *box, int can_up, int can_down)
{
    int x;

    x = box->x + box->w / 2;
    draw_scroll_arrow(x, box->y + 1 + UI_POPUP_SCROLL_H / 2, 1, can_up);
    draw_scroll_arrow(x, box->y + box->h - 1 - UI_POPUP_SCROLL_H / 2, -1, can_down);
}

int
ui_choice_popup_scroll(int hit, int count, int rows, int *top)
{
    if (hit == UI_CHOICE_SCROLL_UP) {
        if (*top > 0) (*top)--;
        return 1;
    }
    if (hit == UI_CHOICE_SCROLL_DOWN) {
        if (*top < count - rows) (*top)++;
        return 1;
    }
    return 0;
}

void
ui_choice_popup_reveal(int row, int rows, int *top)
{
    if (row < 0 || rows < 1) return;
    if (row < *top) {
        *top = row;
    } else if (row >= *top + rows) {
        *top = row - rows + 1;
    }
}

int
ui_choice_popup_layout(UiBox *box, int screen_w, int screen_h, int row_h, int count)
{
    int right, bottom, rows, reserved;

    right = screen_w - UI_SHADOW;
    bottom = screen_h - UI_SHADOW;
    if (row_h < 1 || right < 3 || bottom - UI_MENUBAR_H < row_h + 2 || count < 1) {
        box->h = 0;
        return 0;
    }
    rows = (bottom - UI_MENUBAR_H - 2) / row_h;
    reserved = 0;
    if (count > rows) {
        reserved = 2 * UI_POPUP_SCROLL_H;
        rows = (bottom - UI_MENUBAR_H - 2 - reserved) / row_h;
        if (rows < 1) {
            box->h = 0;
            return 0;
        }
    } else {
        rows = count;
    }
    if (box->w > right) {
        box->w = right;
    }
    if (box->x > right - box->w) {
        box->x = right - box->w;
    }
    if (box->x < 0) {
        box->x = 0;
    }
    box->h = rows * row_h + 2 + reserved;
    if (box->y > bottom - box->h) {
        box->y = bottom - box->h;
    }
    if (box->y < UI_MENUBAR_H) {
        box->y = UI_MENUBAR_H;
    }
    return rows;
}

int
ui_choice_row_at(int x, int y, int w, int row_h, int count, int top, int rows, int mx,
                 int my)
{
    int row;

    if (row_h < 1 || top < 0 || rows < 1 || count <= top) return -1;
    if (!ui_in_rect(mx, my, x + 1, y + 1, w - 2, rows * row_h)) return -1;
    row = top + (my - y - 1) / row_h;
    return row < count ? row : -1;
}

int
ui_choice_popup_hit(const UiBox *box, int row_h, int count, int top, int rows, int mx,
                    int my)
{
    int y, hit;

    y = box->y;
    if (count > rows) {
        hit = ui_popup_scroll_hit(box, mx, my);
        if (hit != -1) return hit;
        y += UI_POPUP_SCROLL_H;
    }
    return ui_choice_row_at(box->x, y, box->w, row_h, count, top, rows, mx, my);
}

static void
draw_choice_list(int x, int y, int w, int row_h, int count, int top, int rows,
                 int selected, int hilite, UiChoiceLabel label, void *ctx, int shadow)
{
    int i, iy, h, on, gh, lx, margin;
    UiBox box;
    GrColor fg, bg;

    if (w < 3 || row_h < 1 || rows < 1 || top < 0) return;
    margin = shadow && count > rows ? UI_POPUP_SCROLL_H : 0;
    h = rows * row_h + 2 + 2 * margin;
    if (shadow) {
        ui_drop_shadow(x, y, w, h);
    }
    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    gh = ui_check_glyph_h();
    lx = x + 2 + ui_check_glyph_w() + 2;
    if (margin != 0) {
        box = (UiBox){.x = x, .y = y, .w = w, .h = h};
        ui_draw_popup_scroll(&box, top > 0, top < count - rows);
    }
    ui_clip_push(x + 1, y + 1 + margin, x + w - 2, y + h - 2 - margin);
    for (i = top; i < count && i - top < rows; i++) {
        iy = y + 1 + margin + (i - top) * row_h;
        on = i == hilite;
        fg = on ? GrWhite() : GrBlack();
        bg = on ? GrBlack() : GrWhite();
        if (on) {
            ui_fill_black(x + 1, iy, x + w - 2, iy + row_h - 1);
        }
        ui_clip_push(lx, iy, x + w - 2, iy + row_h - 1);
        ui_text(lx, iy + (row_h - ui_text_height()) / 2, label(ctx, i), fg, bg);
        ui_clip_pop();
        if (i == selected) {
            ui_draw_check_glyph(x + 2, iy + (row_h - gh) / 2, on);
        }
    }
    ui_clip_pop();
}

void
ui_draw_choice_list(int x, int y, int w, int row_h, int count, int top, int rows,
                    int selected, int hilite, UiChoiceLabel label, void *ctx)
{
    draw_choice_list(x, y, w, row_h, count, top, rows, selected, hilite, label, ctx, 1);
}

void
ui_draw_inline_choice_list(int x, int y, int w, int row_h, int count, int top, int rows,
                           int selected, int hilite, UiChoiceLabel label, void *ctx)
{
    draw_choice_list(x, y, w, row_h, count, top, rows, selected, hilite, label, ctx, 0);
}
