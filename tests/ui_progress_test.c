#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"

#undef UI_SCREEN_W
#undef UI_SCREEN_H
#define UI_SCREEN_W 640
#define UI_SCREEN_H 480
#undef GrBlack
#undef GrWhite
#define GrBlack() 0
#define GrWhite() 1
#include "../src/ui/ui_progress.c"

static UiState state;
static unsigned char pixels[480][640];
static int headlines, details, invalidations;
UiState *ui_get(void) { return &state; }
void GrPlot(int x, int y, GrColor color)
{
    assert(x >= 0 && x < 640 && y >= 0 && y < 480);
    pixels[y][x] = (unsigned char)color;
}
static void fill(int x, int y, int xx, int yy, GrColor color)
{
    int px, py;
    for (py = y; py <= yy; py++) {
        for (px = x; px <= xx; px++) GrPlot(px, py, color);
    }
}
void GrBox(int x, int y, int xx, int yy, GrColor color)
{
    fill(x, y, xx, y, color); fill(x, yy, xx, yy, color);
    fill(x, y, x, yy, color); fill(xx, y, xx, yy, color);
}
void ui_fill_white(int x, int y, int xx, int yy) { fill(x, y, xx, yy, 1); }
void ui_fill_black(int x, int y, int xx, int yy) { fill(x, y, xx, yy, 0); }
GrColor GrAllocColor(int r, int g, int b)
{ assert(r == 170 && g == 170 && b == 170); return 7; }
void GrFilledBox(int x, int y, int xx, int yy, GrColor color)
{ fill(x, y, xx, yy, color); }
void ui_drop_shadow(int x, int y, int w, int h)
{ (void)x; (void)y; (void)w; (void)h; }
int ui_text_width(const char *s) { return (int)strlen(s) * 8; }
void ui_text(int x, int y, const char *s, GrColor fg, GrColor bg)
{ (void)x; (void)y; (void)s; (void)fg; (void)bg; headlines++; }
void ui_text_font(GrFont *font, int x, int y, const char *s, GrColor fg, GrColor bg)
{
    assert(font == &GrFont_PC8x8);
    (void)x; (void)y; (void)s; (void)fg; (void)bg; details++;
}
GrFont GrFont_PC8x8;
void ui_draw_button(int x, int y, int w, int h, const char *s, int pressed, int def)
{ (void)x; (void)y; (void)w; (void)h; (void)s; (void)pressed; (void)def; }
void ui_draw_button_disabled(int x, int y, int w, int h, const char *s)
{ (void)x; (void)y; (void)w; (void)h; (void)s; }
void ui_invalidate(int x, int y, int w, int h)
{ (void)x; (void)y; assert(w > 0 && h == UI_PROGRESS_BAR_H); invalidations++; }

int main(void)
{
    UiProgress *p;
    int x, y, w, bx, by, px, py, expected;

    p = &state.progress;
    p->nlines = 2;
    strcpy(p->lines[0], "Discovering 5 of the 5 files");
    strcpy(p->lines[1], "File : C:/SOURCE.TXT");
    p->indeterminate = state.progress_open = 1;
    p->animation_ms = 1000;
    progress_place(p);
    progress_bar_row(p, &x, &y, &w, &bx, &by);
    ui_draw_progress();
    assert(headlines == 1 && details == 1);
    for (py = 0; py < UI_PROGRESS_BAR_H; py++) {
        for (px = 0; px < w; px++) {
            expected = 0;
            if (px > 0 && px < w - 1 && py > 0 && py < UI_PROGRESS_BAR_H - 1)
                expected = (px + py) % 8 == 0 ? 0 : 7;
            assert(pixels[y + py][x + px] == expected);
        }
    }
    assert(!progress_animate(1099) && invalidations == 0);
    assert(progress_animate(1100) && p->animation_phase == 1);
    ui_draw_progress();
    for (px = 2; px < w - 1; px++) {
        assert(pixels[y + 1][x + px] == (px % 8 == 0 ? 0 : 7));
    }
    assert(progress_animate(1900) && p->animation_phase == 1);
    p->indeterminate = 0;
    p->done = 1; p->total = 2;
    assert(!progress_animate(2000));
    headlines = details = 0;
    ui_draw_progress();
    assert(headlines == 1 && details == 1);
    p->nlines = 3;
    strcpy(p->lines[1], "From: C:/SOURCE.TXT");
    strcpy(p->lines[2], "To  : D:/DEST.TXT");
    headlines = details = 0;
    ui_draw_progress();
    assert(headlines == 1 && details == 2);
    assert(pixels[y + 1][x + 1] == 0);
    assert(pixels[y + 1][x + w - 2] == 1);
    state.progress_open = 0;
    p->indeterminate = 1;
    assert(!progress_animate(2100));
    puts("Progress: striped pixels, timing, rightward motion, fonts, and determinate transition passed");
    return 0;
}
