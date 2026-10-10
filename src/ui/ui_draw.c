#include <string.h>
#include <mgrxcolr.h>
#include "ui/finderui.h"

int
ui_in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

void
ui_fill_white(int x1, int y1, int x2, int y2)
{
    GrFilledBox(x1, y1, x2, y2, GrWhite());
}

void
ui_fill_black(int x1, int y1, int x2, int y2)
{
    GrFilledBox(x1, y1, x2, y2, GrBlack());
}

GrColor
ui_shadow_color(void)
{
    /* MGRX EGA Dark Gray (EGAR_DARKGRAY / egacolors[8]). */
    return GrAllocColor2(EGAR_DARKGRAY);
}

void
ui_fill_shadow(int x1, int y1, int x2, int y2)
{
    GrFilledBox(x1, y1, x2, y2, ui_shadow_color());
}

void
ui_drop_shadow(int x, int y, int w, int h)
{
    ui_fill_shadow(x + UI_SHADOW, y + UI_SHADOW,
                   x + w - 1 + UI_SHADOW, y + h - 1 + UI_SHADOW);
}

void
ui_rect(int x1, int y1, int x2, int y2, GrColor c)
{
    GrBox(x1, y1, x2, y2, c);
}

static void
text_opt(GrTextOption *t, GrColor fg, GrColor bg)
{
    t->txo_font    = &GrFont_PC8x14;
    t->txo_fgcolor = fg;
    t->txo_bgcolor = bg;
    t->txo_chrtype = GR_BYTE_TEXT;
    t->txo_direct  = GR_TEXT_RIGHT;
    t->txo_xalign  = GR_ALIGN_LEFT;
    t->txo_yalign  = GR_ALIGN_TOP;
}

void
ui_text_font(GrFont *font, int x, int y, const char *s, GrColor fg, GrColor bg)
{
    GrTextOption t;
    if (s == NULL || s[0] == '\0') {
        return;
    }
    text_opt(&t, fg, bg);
    t.txo_font = font;
    GrDrawString((void *)s, (int)strlen(s), x, y, &t);
}

void
ui_text(int x, int y, const char *s, GrColor fg, GrColor bg)
{
    ui_text_font(&GrFont_PC8x14, x, y, s, fg, bg);
}

void
ui_text_center(int cx, int y, const char *s, GrColor fg, GrColor bg)
{
    GrTextOption t;
    if (s == NULL || s[0] == '\0') {
        return;
    }
    text_opt(&t, fg, bg);
    t.txo_xalign = GR_ALIGN_CENTER;
    GrDrawString((void *)s, (int)strlen(s), cx, y, &t);
}

int
ui_text_width(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC8x14, s, (int)strlen(s), GR_BYTE_TEXT);
}

int
ui_text_height(void)
{
    return 14;
}

void
ui_draw_disabled_text(int x, int y, const char *s)
{
    int w, h, i, j;
    ui_text(x, y, s, GrBlack(), GrWhite());
    w = ui_text_width(s);
    h = ui_text_height();
    /* AND a 50% dither in white so glyphs look dotted. */
    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            if (((i + j) & 1) == 0) {
                GrPlot(x + i, y + j, GrWhite());
            }
        }
    }
}

void
ui_draw_label(int cx, int y, const char *s, int selected)
{
    char l1[16], l2[16];
    const char *sp;
    int n, cut, w1, w2, w, x1, y1, x2, y2, lines, cw;
    GrColor fg, bg;

    if (s == NULL) {
        return;
    }
    /* Same 6x8 face as the folder info strip. Height stays 8. */
    cw = 6;
    n = (int)strlen(s);
    l1[0] = '\0';
    l2[0] = '\0';
    lines = 1;
    if (n * cw > UI_ICON_GRID_W) {
        /* First space so "C: (MS-DOS)" wraps as "C:" / "(MS-DOS)". */
        sp = strchr(s, ' ');
        if (sp && (sp - s) < 15 && (n - (int)(sp - s) - 1) < 15) {
            cut = (int)(sp - s);
            memcpy(l1, s, (size_t)cut);
            l1[cut] = '\0';
            strncpy(l2, sp + 1, 15);
            l2[15] = '\0';
            lines = 2;
        } else {
            cut = UI_ICON_GRID_W / cw;
            if (cut > 15) {
                cut = 15;
            }
            if (cut > n) {
                cut = n;
            }
            memcpy(l1, s, (size_t)cut);
            l1[cut] = '\0';
            if (n > cut) {
                strncpy(l2, s + cut, 15);
                l2[15] = '\0';
                lines = 2;
            }
        }
    } else {
        strncpy(l1, s, 15);
        l1[15] = '\0';
    }
    w1 = (int)strlen(l1) * cw;
    w2 = (int)strlen(l2) * cw;
    w = w1 > w2 ? w1 : w2;
    x1 = cx - w / 2 - UI_ICON_LABEL_PAD_X;
    y1 = y - UI_ICON_LABEL_PAD_Y;
    x2 = cx + w / 2 + UI_ICON_LABEL_PAD_X - 1;
    y2 = y + lines * 8 + UI_ICON_LABEL_PAD_Y - 1;
    if (x2 > UI_SCREEN_W - 1) {
        cut = x2 - (UI_SCREEN_W - 1);
        x1 -= cut;
        x2 -= cut;
        cx -= cut;
    }
    if (x1 < 0) {
        cx -= x1;
        x2 -= x1;
        x1 = 0;
    }
    fg = selected ? GrWhite() : GrBlack();
    bg = selected ? GrBlack() : GrWhite();
    /* Same margin when the caption is not selected, so the desktop
     * dither does not sit against the letters. */
    GrFilledBox(x1, y1, x2, y2, bg);
    ui_text_font(&GrFont_PC6x8, cx - w1 / 2, y, l1, fg, bg);
    if (lines == 2) {
        ui_text_font(&GrFont_PC6x8, cx - w2 / 2, y + 8, l2, fg, bg);
    }
}

void
ui_draw_button(int x, int y, int w, int h, const char *label, int pressed, int is_default)
{
    int r;
    r = UI_ROUND_R;
    if (is_default) {
        GrBox(x - UI_DEFAULT_RING, y - UI_DEFAULT_RING,
              x + w - 1 + UI_DEFAULT_RING, y + h - 1 + UI_DEFAULT_RING, GrBlack());
        GrBox(x - UI_DEFAULT_RING + 1, y - UI_DEFAULT_RING + 1,
              x + w - 1 + UI_DEFAULT_RING - 1, y + h - 1 + UI_DEFAULT_RING - 1, GrBlack());
    }
    GrFilledBox(x + r, y, x + w - 1 - r, y + h - 1, GrWhite());
    GrFilledBox(x, y + r, x + w - 1, y + h - 1 - r, GrWhite());
    GrFilledCircle(x + r, y + r, r, GrWhite());
    GrFilledCircle(x + w - 1 - r, y + r, r, GrWhite());
    GrFilledCircle(x + r, y + h - 1 - r, r, GrWhite());
    GrFilledCircle(x + w - 1 - r, y + h - 1 - r, r, GrWhite());
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    if (pressed) {
        GrFilledBox(x + 1, y + 1, x + w - 2, y + h - 2, GrBlack());
        ui_text_center(x + w / 2, y + (h - ui_text_height()) / 2, label,
                       GrWhite(), GrBlack());
    } else {
        ui_text_center(x + w / 2, y + (h - ui_text_height()) / 2, label,
                       GrBlack(), GrWhite());
    }
}

static void
icon_blit_px(int x, int y, const unsigned char *px, int n, int invert)
{
    int sx, sy;
    unsigned char v;

    if (px == NULL) {
        return;
    }
    for (sy = 0; sy < n; sy++) {
        for (sx = 0; sx < n; sx++) {
            v = px[(sy * n) + sx];
            if (v != 0) {
                GrPlot(x + sx, y + sy, icon_color(v, invert));
            }
        }
    }
}

void
ui_icon_blit16(int x, int y, const UiIcon *ic, int invert)
{
    if (ic == NULL) {
        return;
    }
    icon_blit_px(x, y, ic->px16, ICON_SMALL, invert);
}

void
ui_icon_blit(int x, int y, const UiIcon *ic, int invert)
{
    if (ic == NULL) {
        return;
    }
    icon_blit_px(x, y, ic->px, ICON_SIZE, invert);
}
