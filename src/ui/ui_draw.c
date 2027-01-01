#include "res/resources.h"
#include <string.h>
#include <mgrxcolr.h>
#include "ui/finderui.h"
#include "ui/font_backend.h"

_Static_assert(__builtin_types_compatible_p(UiColor, GrColor), "Native color ABI");
_Static_assert(sizeof(UiColor) == 4, "Native color size");
_Static_assert(UI_COLOR_TRANSPARENT == GrNOCOLOR, "Native transparent pixel");

int
ui_screen_width(void)
{
    return GrScreenX();
}

int
ui_screen_height(void)
{
    return GrScreenY();
}

int
ui_in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

/* Keep the dots anchored to the group when its window moves.
 * The title sits half a cell above the top edge. PC8x14 stays at 7 px. */
void
ui_draw_group_font(int x, int y, int w, int h, const char *title, GrFont *font)
{
    int i, tw, seat;
    GrColor black, white;

    if (w <= 0 || h <= 0) {
        return;
    }
    if (font == NULL) {
        font = &GrFont_PC8x14;
    }
    black = GrBlack();
    white = GrWhite();
    for (i = 0; i < w; i++) {
        GrPlot(x + i, y, (i & 1) ? white : black);
        GrPlot(x + i, y + h - 1, ((i + h - 1) & 1) ? white : black);
    }
    for (i = 1; i < h - 1; i++) {
        GrPlot(x, y + i, (i & 1) ? white : black);
        GrPlot(x + w - 1, y + i, ((i + w - 1) & 1) ? white : black);
    }
    if (title == NULL || title[0] == '\0') {
        return;
    }
    tw = GrFontStringWidth(font, title, (int)strlen(title), GR_BYTE_TEXT);
    seat = (int)font->h.height / 2;
    ui_fill_white(x + 6, y, x + 13 + tw, y);
    ui_text_font(font, x + 10, y - seat, title, black, white);
}

void
ui_draw_group(int x, int y, int w, int h, const char *title)
{
    ui_draw_group_font(x, y, w, h, title, &GrFont_PC8x14);
}

/* Damage clips nest. GrResetClipBox would open the whole backbuffer and
 * paint outside the rectangle we are about to blit, so every push
 * intersects the clip already in force. */
#define UI_CLIP_MAX 8

static int g_clip_n;
static int g_clip_x1[UI_CLIP_MAX];
static int g_clip_y1[UI_CLIP_MAX];
static int g_clip_x2[UI_CLIP_MAX];
static int g_clip_y2[UI_CLIP_MAX];

static void
clip_apply(int x1, int y1, int x2, int y2)
{
    GrContext *c;

    if (x1 > x2 || y1 > y2) {
        /* GrSetClipBox sorts its corners, so an inverted box is a pixel.
         * An empty intersection has to reject every plot. */
        c = GrCurrentContext();
        c->gc_xcliplo = 1;
        c->gc_ycliplo = 1;
        c->gc_xcliphi = 0;
        c->gc_ycliphi = 0;
        return;
    }
    GrSetClipBox(x1, y1, x2, y2);
}

void
ui_clip_reset(void)
{
    g_clip_n = 0;
    GrResetClipBox();
}

void
ui_clip_push(int x1, int y1, int x2, int y2)
{
    int p;

    if (g_clip_n > 0) {
        p = g_clip_n - 1;
        if (x1 < g_clip_x1[p]) {
            x1 = g_clip_x1[p];
        }
        if (y1 < g_clip_y1[p]) {
            y1 = g_clip_y1[p];
        }
        if (x2 > g_clip_x2[p]) {
            x2 = g_clip_x2[p];
        }
        if (y2 > g_clip_y2[p]) {
            y2 = g_clip_y2[p];
        }
    }
    if (g_clip_n >= UI_CLIP_MAX) {
        g_clip_n = UI_CLIP_MAX - 1;
    }
    g_clip_x1[g_clip_n] = x1;
    g_clip_y1[g_clip_n] = y1;
    g_clip_x2[g_clip_n] = x2;
    g_clip_y2[g_clip_n] = y2;
    g_clip_n++;
    clip_apply(x1, y1, x2, y2);
}

void
ui_clip_pop(void)
{
    if (g_clip_n > 0) {
        g_clip_n--;
    }
    if (g_clip_n == 0) {
        GrResetClipBox();
        return;
    }
    clip_apply(g_clip_x1[g_clip_n - 1], g_clip_y1[g_clip_n - 1],
               g_clip_x2[g_clip_n - 1], g_clip_y2[g_clip_n - 1]);
}

void
ui_clip_get(int *x1, int *y1, int *x2, int *y2)
{
    GrGetClipBox(x1, y1, x2, y2);
}

int
ui_clip_hits(int x1, int y1, int x2, int y2)
{
    int p, cx1, cy1, cx2, cy2;

    if (g_clip_n <= 0) {
        return 1;
    }
    p = g_clip_n - 1;
    cx1 = g_clip_x1[p];
    cy1 = g_clip_y1[p];
    cx2 = g_clip_x2[p];
    cy2 = g_clip_y2[p];
    if (cx1 > cx2 || cy1 > cy2 || x1 > x2 || y1 > y2) {
        return 0;
    }
    if (x2 < cx1 || x1 > cx2 || y2 < cy1 || y1 > cy2) {
        return 0;
    }
    return 1;
}

void
ui_fill_rect(int x1, int y1, int x2, int y2, GrColor c)
{
    GrFilledBox(x1, y1, x2, y2, c);
}

void
ui_draw_scanline(int x, int y, const GrColor *pixels, int width)
{
    if (width > 0) {
        GrPutScanline(x, x + width - 1, y, pixels, GrWRITE);
    }
}

void
ui_fill_white(int x1, int y1, int x2, int y2)
{
    ui_fill_rect(x1, y1, x2, y2, GrWhite());
}

void
ui_fill_black(int x1, int y1, int x2, int y2)
{
    ui_fill_rect(x1, y1, x2, y2, GrBlack());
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
    ui_fill_rect(x1, y1, x2, y2, ui_shadow_color());
}

void
ui_drop_shadow(int x, int y, int w, int h)
{
    ui_fill_shadow(x + UI_SHADOW, y + UI_SHADOW, x + w - 1 + UI_SHADOW,
                   y + h - 1 + UI_SHADOW);
}

void
ui_draw_modal_frame(int x, int y, int w, int h)
{
    int right, bottom;

    right = x + w - 1;
    bottom = y + h - 1;
    ui_drop_shadow(x, y, w, h);
    ui_fill_black(x, y, right, bottom);
    ui_fill_white(x + 1, y + 1, right - 1, bottom - 1);
    /* A 1 px outer line, 2 px white gap, and 2 px inner line. */
    ui_fill_black(x + 3, y + 3, right - 3, bottom - 3);
    ui_fill_white(x + UI_DIALOG_FRAME, y + UI_DIALOG_FRAME, right - UI_DIALOG_FRAME,
                  bottom - UI_DIALOG_FRAME);
}

void
ui_rect(int x1, int y1, int x2, int y2, GrColor c)
{
    GrBox(x1, y1, x2, y2, c);
}

void
ui_line(int x1, int y1, int x2, int y2, GrColor c)
{
    GrLine(x1, y1, x2, y2, c);
}

void
ui_hline(int x1, int x2, int y, GrColor c)
{
    GrHLine(x1, x2, y, c);
}

void
ui_vline(int x, int y1, int y2, GrColor c)
{
    GrVLine(x, y1, y2, c);
}

static void
text_opt(GrTextOption *t, GrColor fg, GrColor bg)
{
    t->txo_font = &GrFont_PC8x14;
    t->txo_fgcolor = fg;
    t->txo_bgcolor = bg;
    t->txo_chrtype = GR_BYTE_TEXT;
    t->txo_direct = GR_TEXT_RIGHT;
    t->txo_xalign = GR_ALIGN_LEFT;
    t->txo_yalign = GR_ALIGN_TOP;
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

static GrFont *
text_face(UiFontFace face)
{
    switch (face) {
    case UI_FONT_PC6X8:
        return &GrFont_PC6x8;
    case UI_FONT_PC8X8:
        return &GrFont_PC8x8;
    case UI_FONT_PC8X14:
        return &GrFont_PC8x14;
    case UI_FONT_PC8X14T:
        return &GrFont_PC8x14t;
    }
    return &GrFont_PC8x14;
}

void
ui_text_face(UiFontFace face, int x, int y, const char *s, UiColor fg, UiColor bg)
{
    ui_text_font(text_face(face), x, y, s, fg, bg);
}

void
ui_field_set_face(UiTextField *field, UiFontFace face)
{
    field->face = text_face(face);
}

void
ui_draw_group_face(int x, int y, int w, int h, const char *title, UiFontFace face)
{
    ui_draw_group_font(x, y, w, h, title, text_face(face));
}

void
ui_draw_button_face(int x, int y, int w, int h, const char *label, int pressed,
                    int is_default, UiFontFace face)
{
    ui_draw_button_font(x, y, w, h, label, pressed, is_default, text_face(face));
}

void
ui_draw_button_face_disabled(int x, int y, int w, int h, const char *label,
                             UiFontFace face)
{
    ui_draw_button_font_disabled(x, y, w, h, label, text_face(face));
}

int
ui_text_measure(UiFontFace face, const char *s, int len)
{
    if (s == NULL || len <= 0) {
        return 0;
    }
    return GrFontStringWidth(text_face(face), s, len, GR_BYTE_TEXT);
}

void
ui_draw_list_heading(int x, int y, int right, const char *label, int sorted,
                     int descending)
{
    enum { PAD = 4, ARROW_WIDTH = 5, ARROW_GAP = 3 };
    int arrow_x, show_arrow, text_x, text_right, width, row, half;
    GrColor ink;

    ink = GrBlack();
    arrow_x = right - PAD - ARROW_WIDTH;
    show_arrow = sorted && arrow_x >= x + PAD;
    text_x = x + PAD;
    text_right = show_arrow ? arrow_x - ARROW_GAP : right - PAD;
    if (text_x < text_right) {
        ui_clip_push(text_x, y + 3, text_right - 1, y + 12);
        ui_text_face(UI_FONT_PC8X8, text_x, y + 3, label, ink, GrWhite());
        if (sorted) {
            width = ui_text_measure(UI_FONT_PC8X8, label, (int)strlen(label));
            if (width > 0) {
                GrLine(text_x, y + 12, text_x + width - 1, y + 12, ink);
            }
        }
        ui_clip_pop();
    }
    if (show_arrow) {
        for (row = 0; row < 3; row++) {
            half = descending ? 2 - row : row;
            GrLine(arrow_x + 2 - half, y + 6 + row, arrow_x + 2 + half, y + 6 + row,
                   ink);
        }
    }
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
    return ui_text_measure(UI_FONT_PC8X14, s, (int)strlen(s));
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

/* PC6x8 captions. A name wider than the icon cell wraps to two rows. */
static void
label_split(const char *s, char *l1, char *l2, int *lines, int *w1, int *w2)
{
    const char *sp;
    int n, cut, cw;

    cw = 6;
    n = (int)strlen(s);
    l1[0] = '\0';
    l2[0] = '\0';
    *lines = 1;
    if (n * cw > UI_ICON_GRID_W) {
        /* First space so a volume caption can break after the letter. */
        sp = strchr(s, ' ');
        if (sp && (sp - s) < 15 && (n - (int)(sp - s) - 1) < 15) {
            cut = (int)(sp - s);
            memcpy(l1, s, (size_t)cut);
            l1[cut] = '\0';
            strncpy(l2, sp + 1, 15);
            l2[15] = '\0';
            *lines = 2;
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
                if (n - cut > 15) {
                    memcpy(l2 + 12, "...", 3);
                }
                *lines = 2;
            }
        }
    } else {
        strncpy(l1, s, 15);
        l1[15] = '\0';
    }
    *w1 = (int)strlen(l1) * cw;
    *w2 = (int)strlen(l2) * cw;
}

int
ui_label_box(int cx, int y, const char *s, UiBox *box)
{
    char l1[16], l2[16];
    int lines, w1, w2, w, x1, y1, x2, y2;

    if (s == NULL || box == NULL) {
        return 0;
    }
    label_split(s, l1, l2, &lines, &w1, &w2);
    w = w1 > w2 ? w1 : w2;
    x1 = cx - w / 2 - UI_ICON_LABEL_PAD_X;
    y1 = y - UI_ICON_LABEL_PAD_Y;
    x2 = cx + w / 2 + UI_ICON_LABEL_PAD_X - 1;
    y2 = y + lines * 8 + UI_ICON_LABEL_PAD_Y - 1;
    box->x = x1;
    box->y = y1;
    box->w = x2 - x1 + 1;
    box->h = y2 - y1 + 1;
    box->mask = NULL;
    return 1;
}

int
ui_icon_ghost_boxes(UiBox *out, int max, int x, int y, const UiIcon *icon, int small,
                    const char *label)
{
    const unsigned char *px;

    if (out == NULL || max < 1) {
        return 0;
    }
    px = NULL;
    if (icon != NULL) {
        px = small ? icon->px16 : icon->px;
    }
    out[0].x = x;
    out[0].y = y;
    out[0].mask = px;
    if (px != NULL) {
        out[0].w = small ? ICON_SMALL : ICON_SIZE;
        out[0].h = out[0].w;
    } else if (small) {
        out[0].w = UI_LIST_ICON + 1;
        out[0].h = UI_LIST_ROW_H;
    } else {
        out[0].w = UI_ICON + 1;
        out[0].h = UI_ICON + 1;
    }
    if (small || max < 2 || label == NULL) {
        return 1;
    }
    if (!ui_label_box(x + UI_ICON / 2, y + UI_ICON + UI_ICON_LABEL_GAP, label,
                      &out[1])) {
        return 1;
    }
    return 2;
}

void
ui_icon_bounds(int ix, int iy, const char *label, int screen_w, int *x, int *y, int *w,
               int *h)
{
    UiBox plate;
    int cx, ly, x1, y1, x2, y2, have;

    x1 = ix;
    y1 = iy;
    x2 = ix + UI_ICON;
    y2 = iy + UI_ICON;
    have = 0;
    cx = ix + UI_ICON / 2;
    ly = iy + UI_ICON + UI_ICON_LABEL_GAP;
    if (label != NULL && ui_label_box(cx, ly, label, &plate)) {
        have = 1;
        if (screen_w > 0) {
            ui_screen_label_box(cx, ly, label, screen_w, &plate);
        }
    }
    if (have) {
        if (plate.x < x1) {
            x1 = plate.x;
        }
        if (plate.y < y1) {
            y1 = plate.y;
        }
        if (plate.x + plate.w > x2) {
            x2 = plate.x + plate.w;
        }
        if (plate.y + plate.h > y2) {
            y2 = plate.y + plate.h;
        }
    }
    *x = x1;
    *y = y1;
    *w = x2 - x1;
    *h = y2 - y1;
}

int
ui_screen_label_box(int cx, int y, const char *s, int screen_w, UiBox *box)
{
    int old_x;

    if (!ui_label_box(cx, y, s, box)) {
        return 0;
    }
    old_x = box->x;
    if (box->x + box->w > screen_w) {
        box->x = screen_w - box->w;
    }
    if (box->x < 0) {
        box->x = 0;
    }
    return box->x - old_x;
}

void
ui_draw_label(int cx, int y, const char *s, int selected)
{
    char l1[16], l2[16];
    int w1, w2, lines;
    GrColor fg, bg;
    UiBox box;

    if (s == NULL) {
        return;
    }
    /* Same 6x8 face as the folder info strip. Height stays 8.
     * The plate stays centered on cx. Desktop icons shift cx first
     * so only those captions stay on the screen. */
    label_split(s, l1, l2, &lines, &w1, &w2);
    if (!ui_label_box(cx, y, s, &box)) {
        return;
    }
    fg = selected ? GrWhite() : GrBlack();
    bg = selected ? GrBlack() : GrWhite();
    /* Same margin when the caption is not selected, so the desktop
     * dither does not sit against the letters. */
    GrFilledBox(box.x, box.y, box.x + box.w - 1, box.y + box.h - 1, bg);
    ui_text_font(&GrFont_PC6x8, cx - w1 / 2, y, l1, fg, bg);
    if (lines == 2) {
        ui_text_font(&GrFont_PC6x8, cx - w2 / 2, y + 8, l2, fg, bg);
    }
}

/* Fill the whole silhouette so the outline and the pressed face share
 * the same pixel-rounded corners. */
static void
fill_button_round(int x, int y, int w, int h, int r, GrColor color)
{
    if (r > (w - 1) / 2) {
        r = (w - 1) / 2;
    }
    if (r > (h - 1) / 2) {
        r = (h - 1) / 2;
    }
    if (r <= 0) {
        GrFilledBox(x, y, x + w - 1, y + h - 1, color);
        return;
    }
    GrFilledBox(x + r, y, x + w - 1 - r, y + h - 1, color);
    GrFilledBox(x, y + r, x + w - 1, y + h - 1 - r, color);
    GrFilledCircle(x + r, y + r, r, color);
    GrFilledCircle(x + w - 1 - r, y + r, r, color);
    GrFilledCircle(x + r, y + h - 1 - r, r, color);
    GrFilledCircle(x + w - 1 - r, y + h - 1 - r, r, color);
}

/* text_w is the label's span from x. A shorter span keeps the right
 * side free for the pulldown arrow and clips a label that would cover it. */
static void
draw_button_label(int x, int y, int h, int text_w, const char *label, GrFont *font,
                  GrColor fg, GrColor bg)
{
    int cx, tw, th, tx, ty;

    cx = x + text_w / 2;
    if (font == NULL) {
        ui_text_center(cx, y + (h - ui_text_height()) / 2, label, fg, bg);
        return;
    }
    th = (int)font->h.height;
    tw = 0;
    if (label != NULL && label[0] != '\0') {
        tw = GrFontStringWidth(font, label, (int)strlen(label), GR_BYTE_TEXT);
    }
    tx = x + (text_w - tw) / 2;
    ty = y + (h - th) / 2;
    ui_text_font(font, tx, ty, label, fg, bg);
}

static void
draw_button_face(int x, int y, int w, int h, const char *label, int pressed,
                 int is_default, int text_w, int r, GrFont *font)
{
    GrColor fg, bg;

    if (text_w > w || text_w < 1) {
        text_w = w;
    }
    if (is_default) {
        /* A 3 px ring and 1 px white gap around a default push button. */
        fill_button_round(x - UI_DEFAULT_RING, y - UI_DEFAULT_RING,
                          w + 2 * UI_DEFAULT_RING, h + 2 * UI_DEFAULT_RING,
                          r > 0 ? r + UI_DEFAULT_RING - 1 : 0, GrBlack());
        fill_button_round(x - 1, y - 1, w + 2, h + 2, r, GrWhite());
    }
    if (pressed) {
        fg = GrWhite();
        bg = GrBlack();
    } else {
        fg = GrBlack();
        bg = GrWhite();
    }
    fill_button_round(x, y, w, h, r, GrBlack());
    if (!pressed) {
        fill_button_round(x + 1, y + 1, w - 2, h - 2, r - 1, bg);
    }
    if (text_w < w) {
        ui_clip_push(x + 2, y + 1, x + text_w - 1, y + h - 2);
    }
    draw_button_label(x, y, h, text_w, label, font, fg, bg);
    if (text_w < w) {
        ui_clip_pop();
    }
}

void
ui_draw_button(int x, int y, int w, int h, const char *label, int pressed,
               int is_default)
{
    draw_button_face(x, y, w, h, label, pressed, is_default, w, UI_ROUND_R, NULL);
}

void
ui_draw_button_font(int x, int y, int w, int h, const char *label, int pressed,
                    int is_default, GrFont *font)
{
    draw_button_face(x, y, w, h, label, pressed, is_default, w, UI_ROUND_R, font);
}

enum {
    TAB_PAD = 4,
    TAB_GAP = 2,
    TAB_ADD_W = 20,
    TAB_ADD_BTN = 16,
    TAB_CLOSE_W = 18,
    TAB_CLOSE_INSET = 14
};

static int
tab_width(const UiTabs *t)
{
    int available = t->width - 2 * TAB_PAD - (t->show_add ? TAB_ADD_W : 0)
                    - (t->count - 1) * TAB_GAP;
    int width = t->count > 0 ? available / t->count : 0;

    if (t->max_width > 0 && width > t->max_width) width = t->max_width;
    return width >= 24 ? width : 0;
}

static int
tab_inset(int row)
{
    return (UI_TAB_H - 1 - row) / 3;
}

static int
tab_add_x(const UiTabs *t)
{
    return t->x + t->width - TAB_PAD - TAB_ADD_BTN;
}

UiTabHit
ui_tabs_hit(const UiTabs *t, int x, int y)
{
    int width = tab_width(t);
    int dx = x - t->x - TAB_PAD, dy = y - t->y;
    int stride = width + TAB_GAP;
    UiTabHit none = {0};

    if (dx < 0 || dx >= t->width - 2 * TAB_PAD || dy < 0 || dy >= UI_TAB_H) return none;
    if (width && dx / stride < t->count) {
        int col = dx % stride;
        int inset = tab_inset(dy);
        int close = t->show_close && col >= width - TAB_CLOSE_W && dy >= 3;

        if (dy < (t->items[dx / stride].id == t->selected ? 1 : 3) || col < inset
            || col >= width - inset) {
            return none;
        }
        return (UiTabHit){close ? UI_TAB_CLOSE : UI_TAB_SELECT,
                          t->items[dx / stride].id};
    }
    if (t->show_add && t->allow_add
        && ui_in_rect(x, y, tab_add_x(t), t->y + 2, TAB_ADD_BTN, TAB_ADD_BTN)) {
        return (UiTabHit){UI_TAB_ADD, 0};
    }
    return none;
}

UiTabHit
ui_tabs_release(const UiTabs *t, UiTabHit *pressed, int x, int y)
{
    UiTabHit hit = ui_tabs_hit(t, x, y);

    if (hit.part != pressed->part || hit.id != pressed->id) {
        hit = (UiTabHit){0};
    }
    *pressed = (UiTabHit){0};
    return hit;
}

void
ui_draw_tabs(const UiTabs *t, UiTabHit pressed)
{
    UiColor black = ui_color_black(), white = ui_color_white(), gray = icons_ega(7);
    int width = tab_width(t), base = t->y + UI_TAB_H - 1;
    int i, row, x = t->x;

    if (t->width <= 0) return;

    ui_clip_push(x, t->y, x + t->width - 1, base);
    ui_fill_rect(x, t->y, x + t->width - 1, base, white);
    ui_hline(x, x + t->width - 1, base, black);
    x += TAB_PAD;
    for (i = 0; width && i < t->count; i++, x += width + TAB_GAP) {
        const UiTab *item = &t->items[i];
        int active = item->id == t->selected;
        int down = pressed.part && pressed.id == item->id;
        int right = x + width - 1, top = active ? 1 : 3;
        int label_w = width - (t->show_close ? TAB_CLOSE_W : 0);
        int pad = label_w >= 26 ? 10 : 6;
        int cells = (label_w - pad - (t->show_close ? 3 : pad)) / 6;
        UiColor bg = active ? white : gray, ink = black;

        if (down && pressed.part == UI_TAB_SELECT) {
            bg = black;
            ink = white;
        }
        for (row = top; row < UI_TAB_H - 1; row++) {
            int inset = tab_inset(row);
            int y = t->y + row;

            ui_hline(x + inset, right - inset, y, black);
            if (row > top) ui_hline(x + inset + 1, right - inset - 1, y, bg);
        }
        if (active) ui_hline(x + 1, right - 1, base, bg);
        if (cells > 0 && item->label) {
            int n = (int)strlen(item->label);
            int len = n < cells ? n : cells;
            int tx = x + pad + (cells - len) * 3;

            ui_clip_push(tx, t->y, tx + len * 6 - 1, base);
            ui_text_face(UI_FONT_PC6X8, tx, t->y + 7, item->label, ink, bg);
            ui_clip_pop();
        }
        if (t->show_close) {
            int cx = right - TAB_CLOSE_INSET, cy = t->y + 10;

            if (down && pressed.part == UI_TAB_CLOSE) {
                ui_fill_rect(cx - 5, cy - 5, cx + 5, cy + 5, ink);
            }
            ui_clip_push(cx - 5, cy - 5, cx + 5, cy + 5);
            ui_draw_tab_close_glyph(cx - ui_tab_close_glyph_w() / 2,
                                    cy - ui_tab_close_glyph_h() / 2, down);
            ui_clip_pop();
        }
    }
    if (t->show_add) {
        ui_draw_glyph_button(tab_add_x(t), t->y + 2, TAB_ADD_BTN, TAB_ADD_BTN,
                             ui_draw_tab_add_glyph, ui_tab_add_glyph_w(),
                             ui_tab_add_glyph_h(), pressed.part == UI_TAB_ADD,
                             !t->allow_add, 0);
    }
    ui_clip_pop();
}

void
ui_draw_popup(int x, int y, int w, int h, const char *label, int pressed, int focused)
{
    int gw, gh, ax, ay, text_w;

    gw = ui_down_glyph_w();
    gh = ui_down_glyph_h();
    /* 4 px between the glyph and the right border, and before the label. */
    ax = x + w - gw - 5;
    ay = y + (h - gh) / 2;
    text_w = ax - x - 4;
    draw_button_face(x, y, w, h, label, pressed, 0, text_w, 0, NULL);
    ui_draw_down_glyph(ax, ay, pressed);
    if (focused) {
        ui_draw_focus_outline(x, y, w, h, 2);
    }
}

void
ui_icon_draw(int x, int y, const UiIcon *ic, int size, int invert, int dithered)
{
    const unsigned char *px;
    int sx, sy, step = dithered ? 2 : 1;
    unsigned char v;

    if (!ic || (size != ICON_SMALL && size != ICON_SIZE)) return;
    px = size == ICON_SMALL ? ic->px16 : ic->px;
    if (!px) return;
    for (sy = 0; sy < size; sy++) {
        for (sx = dithered ? (sy & 1) : 0; sx < size; sx += step) {
            v = px[sy * size + sx];
            if (v != 0) {
                GrPlot(x + sx, y + sy, icon_color(v, invert));
            }
        }
    }
}

void
ui_icon_blit16(int x, int y, const UiIcon *ic, int invert)
{
    ui_icon_draw(x, y, ic, ICON_SMALL, invert, 0);
}

void
ui_icon_blit(int x, int y, const UiIcon *ic, int invert)
{
    ui_icon_draw(x, y, ic, ICON_SIZE, invert, 0);
}
