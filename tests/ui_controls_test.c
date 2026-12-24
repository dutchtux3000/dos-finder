#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"

#undef GrBlack
#undef GrWhite
static GrColor test_black;
static GrColor test_white = 1;
static GrColor test_gray = 7;
static GrColor test_dark_gray = 8;
#define GrBlack() test_black
#define GrWhite() test_white
#include "../src/ui/ui_controls.c"
/* Keep the direct pattern fill so color rebinding stays visible. */
#define FINDER_DESK_CACHE 0
#include "../src/res/patterns.c"

static GrBitmap last_pattern;

GrColor
icons_ega(int index)
{
    return index == 8
               ? test_dark_gray
               : (index == 7 ? test_gray : (index == 0 ? test_black : test_white));
}

void
GrPatternFilledBox(int x, int y, int xx, int yy, GrPattern *p)
{
    (void)x;
    (void)y;
    (void)xx;
    (void)yy;
    last_pattern = p->gp_bitmap;
}

static void
test_pattern_rebind(void)
{
    patterns_init();
    ui_fill_scroll(0, 0, 7, 7);
    assert(last_pattern.bmp_fgcolor == 8 && last_pattern.bmp_bgcolor == 7);
    /* A mode change can assign different cells to the UI colors.
     * The old cells may subsequently belong to a picture palette. */
    test_black = 22;
    test_white = 23;
    test_gray = 24;
    test_dark_gray = 25;
    patterns_rebind();
    ui_fill_scroll(0, 0, 7, 7);
    assert(last_pattern.bmp_fgcolor == 25 && last_pattern.bmp_bgcolor == 24);
    assert(last_pattern.bmp_height == 2);
    assert((unsigned char)last_pattern.bmp_data[0] == 0x22u);
    assert((unsigned char)last_pattern.bmp_data[1] == 0x88u);
    ui_fill_stripes(0, 0, 7, 7);
    assert(last_pattern.bmp_fgcolor == 22 && last_pattern.bmp_bgcolor == 23);
    ui_fill_desktop(0, 0, 7, 7);
    assert(last_pattern.bmp_fgcolor == 22 && last_pattern.bmp_bgcolor == 23);
    test_black = 0;
    test_white = 1;
    test_gray = 7;
    test_dark_gray = 8;
    patterns_rebind();
}

/* A tiny clipped framebuffer checks shared control pixels without graphics. */
static unsigned char pixels[160][160];
static int clips[8][4], depth;
static int face_pressed, glyph_pressed, labels, checks;

void
GrPlot(int x, int y, GrColor color)
{
    if (x < 0 || y < 0 || x >= 160 || y >= 160) return;
    if (depth
        && (x < clips[depth - 1][0] || y < clips[depth - 1][1]
            || x > clips[depth - 1][2] || y > clips[depth - 1][3])) {
        return;
    }
    pixels[y][x] = (unsigned char)color;
}
void
GrLine(int x, int y, int xx, int yy, GrColor color)
{
    int dx, dy, n, i;

    dx = xx - x;
    dy = yy - y;
    n = dx < 0 ? -dx : dx;
    if ((dy < 0 ? -dy : dy) > n) {
        n = dy < 0 ? -dy : dy;
    }
    for (i = 0; i <= n; i++) {
        GrPlot(x + (n ? i * dx / n : 0), y + (n ? i * dy / n : 0), color);
    }
}
void
GrBox(int x, int y, int xx, int yy, GrColor color)
{
    GrLine(x, y, xx, y, color);
    GrLine(xx, y, xx, yy, color);
    GrLine(xx, yy, x, yy, color);
    GrLine(x, yy, x, y, color);
}
static void
fill(int x, int y, int xx, int yy, GrColor color)
{
    int px, py;
    for (py = y; py <= yy; py++) {
        for (px = x; px <= xx; px++) {
            GrPlot(px, py, color);
        }
    }
}
void
GrFilledBox(int x, int y, int xx, int yy, GrColor color)
{
    fill(x, y, xx, yy, color);
}
void
ui_fill_white(int x, int y, int xx, int yy)
{
    fill(x, y, xx, yy, 1);
}
void
ui_fill_black(int x, int y, int xx, int yy)
{
    fill(x, y, xx, yy, 0);
}
void
ui_clip_push(int x, int y, int xx, int yy)
{
    if (depth) {
        if (x < clips[depth - 1][0]) {
            x = clips[depth - 1][0];
        }
        if (y < clips[depth - 1][1]) {
            y = clips[depth - 1][1];
        }
        if (xx > clips[depth - 1][2]) {
            xx = clips[depth - 1][2];
        }
        if (yy > clips[depth - 1][3]) {
            yy = clips[depth - 1][3];
        }
    }
    assert(depth < 8);
    clips[depth][0] = x;
    clips[depth][1] = y;
    clips[depth][2] = xx;
    clips[depth][3] = yy;
    depth++;
}
void
ui_clip_pop(void)
{
    assert(depth > 0);
    depth--;
}
void
ui_draw_button(int x, int y, int w, int h, const char *s, int pressed, int def)
{
    (void)s;
    (void)def;
    face_pressed = pressed;
    fill(x, y, x + w - 1, y + h - 1, 0);
}
void
ui_draw_button_font(int x, int y, int w, int h, const char *s, int pressed, int def,
                    GrFont *font)
{
    (void)font;
    ui_draw_button(x, y, w, h, s, pressed, def);
}
void
ui_draw_popup(int x, int y, int w, int h, const char *s, int pressed, int def)
{
    ui_draw_button(x, y, w, h, s, pressed, def);
}
static int shadows;
void
ui_drop_shadow(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    shadows++;
}
int
ui_check_glyph_w(void)
{
    return 8;
}
int
ui_check_glyph_h(void)
{
    return 8;
}
void
ui_draw_check_glyph(int x, int y, int invert)
{
    (void)x;
    (void)y;
    (void)invert;
    checks++;
}
int
ui_text_height(void)
{
    return 14;
}
void
ui_text(int x, int y, const char *s, GrColor fg, GrColor bg)
{
    (void)s;
    (void)bg;
    labels++;
    /* Simulate an excessively long label to exercise the list clip. */
    GrLine(x, y, 159, y, fg);
}
int
ui_in_rect(int x, int y, int rx, int ry, int w, int h)
{
    return x >= rx && y >= ry && x < rx + w && y < ry + h;
}
static void
mark(int x, int y, int invert)
{
    glyph_pressed = invert;
    fill(x, y, x + 7, y + 7, 0);
}
static const char *
label(void *ctx, int index)
{
    assert(ctx == pixels && index >= 3 && index < 5);
    return "Long label";
}

int
main(void)
{
    int x, y, row;
    unsigned long value;

    test_pattern_rebind();
    memset(pixels, 1, sizeof(pixels));
    ui_draw_checkbox(10, 10, UI_CHECKBOX_SIZE, 1, 0);
    assert(pixels[10][10] == 0 && pixels[12][12] == 0 && pixels[11][11] == 1);
    ui_draw_checkbox(10, 10, UI_CHECKBOX_SIZE, 1, 1);
    assert(pixels[10][10] == 0 && pixels[12][12] == 1 && pixels[11][11] == 0);

    memset(pixels, 1, sizeof(pixels));
    ui_draw_focus_outline(10, 10, 8, 8, 2);
    assert(pixels[8][8] == 0 && pixels[8][9] == 1 && pixels[8][10] == 0);
    assert(pixels[9][8] == 1 && pixels[10][8] == 0 && pixels[10][10] == 1);
    row = -1;
    assert(ui_choice_navigate(GrKey_Up, 4, &row) && row == 3);
    assert(ui_choice_navigate(GrKey_Down, 4, &row) && row == 3);
    assert(ui_choice_navigate(GrKey_Home, 4, &row) && row == 0);
    assert(ui_choice_release(0, 1, 1) == UI_CHOICE_KEEP);
    assert(ui_choice_release(2, 1, 0) == 2);
    assert(ui_choice_release(-1, 1, 0) == -1);
    assert(ui_choice_release(0, 0, 0) == 0);
    value = ULONG_MAX - 1;
    assert(ui_slider_key(GrKey_Right, ULONG_MAX, 5, &value) && value == ULONG_MAX);
    assert(ui_slider_value_at(0, 20, 31, 1) == 0);
    assert(ui_slider_value_at(10, 21, 31, 0) == 15);
    assert(ui_slider_value_at(10, 21, 31, 1) == 16);
    assert(ui_slider_value_at(15, 21, ULONG_MAX, 0) == ULONG_MAX);
    memset(pixels, 1, sizeof(pixels));
    ui_draw_swatch(10, 10, 12, 12, 8, -1, 1, 1);
    assert(pixels[11][11] == 8 && pixels[8][8] == 0);
    assert(pixels[7][7] == 0 && pixels[7][8] == 1);

    memset(pixels, 1, sizeof(pixels));
    assert(ui_slider_offset(UI_SLIDER_THUMB + 10, 99, 1000) == 0);
    assert(ui_slider_offset(UI_SLIDER_THUMB + 10, 100, 1000) == 1);
    assert(ui_slider_offset(5, 1, 1) == 0);
    assert(ui_slider_offset(100, 1, 0) == 0);
    ui_draw_slider(10, 30, 100, 0, ULONG_MAX, ULONG_MAX);
    assert(pixels[32][99] == 0 && pixels[47][109] == 0 && pixels[40][10] == 0);
    ui_draw_slider(30, 60, 70, 1, 100, 31);
    assert(pixels[119][32] == 0 && pixels[129][47] == 0);
    ui_draw_slider(60, 60, 0, 0, 1, 0);
    assert(pixels[60][60] == 1);
    ui_draw_slider(60, 60, 5, 0, 1, 0);
    assert(pixels[62][60] == 0 && pixels[62][64] == 0 && pixels[62][65] == 1);

    ui_draw_glyph_button(10, 10, 24, 20, mark, 8, 8, 1, 1, 0);
    assert(!face_pressed && !glyph_pressed && !depth);
    /* The same absolute stipple is used for glyphs and disabled faces. */
    assert(pixels[16][18] == 0 && pixels[16][19] == 1);
    ui_draw_popup_disabled(10, 10, 24, 20, "Empty");
    assert(!face_pressed && pixels[16][18] == 0 && pixels[16][19] == 1);
    ui_draw_button_font_disabled(10, 10, 24, 20, "KB", (GrFont *)1);
    assert(!face_pressed && pixels[16][18] == 0 && pixels[16][19] == 1);
    ui_draw_button_font_disabled(10, 10, 24, 20, "KB", NULL);
    assert(!face_pressed && pixels[16][18] == 0 && pixels[16][19] == 1);
    ui_draw_glyph_button(10, 10, 24, 20, mark, 8, 8, 1, 0, 0);
    assert(face_pressed && glyph_pressed);

    memset(pixels, 1, sizeof(pixels));
    ui_draw_choice_list(10, 50, 30, 18, 9, 3, 2, 4, 3, label, pixels);
    assert(labels == 2 && checks == 1 && shadows == 1 && !depth);
    assert(pixels[53][40] == 1); /* Long label cannot escape the list. */
    ui_draw_inline_choice_list(10, 50, 30, 18, 9, 3, 2, 4, 3, label, pixels);
    assert(labels == 4 && checks == 2 && shadows == 1 && !depth);
    {
        UiBox box = {.x = 560, .y = 410, .w = 160};

        int hit, top = 0;

        assert(ui_choice_popup_layout(&box, 640, 480, 16, 500) == 27);
        assert(box.x + box.w + UI_SHADOW == 640 && box.y >= UI_MENUBAR_H);
        assert(box.y + box.h + UI_SHADOW == 480);
        hit = ui_choice_popup_hit(&box, 16, 500, top, 27, box.x + 5, box.y + 2);
        assert(hit == UI_CHOICE_SCROLL_UP);
        assert(ui_choice_popup_scroll(hit, 500, 27, &top) && top == 0);
        hit = ui_choice_popup_hit(&box, 16, 500, top, 27, box.x + 5, box.y + box.h - 2);
        assert(hit == UI_CHOICE_SCROLL_DOWN);
        assert(ui_choice_release(hit, 0, 0) == UI_CHOICE_KEEP);
        assert(ui_choice_popup_scroll(hit, 500, 27, &top) && top == 1);
        assert(ui_choice_popup_hit(&box, 16, 500, top, 27, box.x + 5,
                                   box.y + UI_POPUP_SCROLL_H + 1)
               == 1);
        top = 473;
        assert(ui_choice_popup_scroll(hit, 500, 27, &top) && top == 473);
        box = (UiBox){.x = 40, .y = 100, .w = 120};
        assert(ui_choice_popup_layout(&box, 640, 480, 16, 4) == 4);
        assert(box.x == 40 && box.y == 100 && box.w == 120 && box.h == 66);
    }

    for (y = 50; y < 88; y++) {
        for (x = 10; x < 40; x++) {
            if (x == 10 || x == 39 || y == 50 || y == 87) {
                assert(ui_choice_row_at(10, 50, 30, 18, 9, 3, 2, x, y) == -1);
            } else {
                assert(ui_choice_row_at(10, 50, 30, 18, 9, 3, 2, x, y)
                       == 3 + (y - 51) / 18);
            }
        }
    }
    assert(ui_choice_row_at(10, 50, 30, 18, 4, 3, 2, 15, 70) == -1);
    assert(ui_choice_row_at(10, 50, 30, 0, 9, 3, 2, 15, 70) == -1);
    puts(
        "Shared controls: pixels, disabled states, range limits, clipping, and popup borders passed");
    return 0;
}
