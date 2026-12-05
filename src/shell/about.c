#include "res/resources.h"
#include "shell/window.h"
#include "apps/help/topics.h"
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/plat.h"
#include "shell/types.h"
#include "shell/app.h"
#include "apps/editor/pc8x14t.h"
#include "license_text.h"
#include "build_info.h"

/* Light PC8x14, the same face as the editor text area. */
#define LIC_CHW  8
#define LIC_CHH  14
#define LIC_PAD  4
#define LIC_TITLE "License and Attribution"
#define ABOUT_BTN "License and Attribution"
/* Copyright year in LICENSE. The version line stays PC8x14. */
#define ABOUT_YEAR     "2026"
#define ABOUT_ROW      12
#define ABOUT_PAD_X    16
#define ABOUT_ICON_Y   8
#define ABOUT_ICON_GAP 12
#define ABOUT_TITLE_DY 2
#define ABOUT_BODY_GAP 4
#define ABOUT_VALUE_GAP 8
#define ABOUT_MEM_GAP  16
#define ABOUT_GLYPH    8
#define ABOUT_SECTION  8
#define ABOUT_RULE_GAP 8
#define ABOUT_INK      1
/* The year is 4 px under the build date and 8 px tall, so the body
 * starts 8 px lower than the icon gap alone. Another 8 px, the same
 * section gap used before DOS and Physical RAM, sits above Graphics. */
#define ABOUT_BUILD_PUSH 8

/* Pressed face while the pointer stays down on the About button. */
static int g_about_down;
static int g_about_over;

/* Filled once. Values only; the labels are drawn beside them.
 * The CPU line is omitted when the name cannot be read. */
static char g_dos_value[16];
static char g_cpu_value[160];
static int g_has_dos;
static int g_has_cpu;
static int g_lines_ready;

static void
about_prepare(void)
{
    char ver[16];
    char cpu[160];
    int n;

    if (g_lines_ready) {
        return;
    }
    g_dos_value[0] = '\0';
    g_cpu_value[0] = '\0';
    g_has_dos = 0;
    g_has_cpu = 0;
    if (plat_dos_version(ver, (int)sizeof(ver))) {
        n = (int)strlen(ver);
        if (n > 0 && n < (int)sizeof(g_dos_value)) {
            strcpy(g_dos_value, ver);
            g_has_dos = 1;
        }
    }
    if (plat_cpu_name(cpu, (int)sizeof(cpu)) && cpu[0] != '\0') {
        n = (int)strlen(cpu);
        if (n < (int)sizeof(g_cpu_value)) {
            strcpy(g_cpu_value, cpu);
            g_has_cpu = 1;
        }
    }
    g_lines_ready = 1;
}

static int
find_about(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use
            && strcmp(ui->windows[i].title, "About DOS Finder") == 0) {
            return i;
        }
    }
    return -1;
}

/* Same units as file sizes (K, MB, GB, TB), with a space: "1.12 MB", "46.97 GB". */
static void
fmt_mem(unsigned long kb, char *buf, int n)
{
    char raw[32];
    int i, j;

    if (buf == NULL || n < 2) {
        return;
    }
    fs_format_k(kb, raw, (int)sizeof(raw));
    j = 0;
    for (i = 0; raw[i] != '\0' && j < n - 1; i++) {
        if (raw[i] >= 'A' && raw[i] <= 'Z' && j > 0
            && buf[j - 1] >= '0' && buf[j - 1] <= '9') {
            buf[j++] = ' ';
            if (j >= n - 1) {
                break;
            }
        }
        buf[j++] = raw[i];
    }
    buf[j] = '\0';
}

static void
fmt_video(char *out, int n)
{
    const GrVideoMode *vm;
    int w, h, bpp;
    unsigned long nc;

    if (out == NULL || n < 8) {
        return;
    }
    w = GrScreenX();
    h = GrScreenY();
    nc = (unsigned long)GrNumColors();
    vm = GrCurrentVideoMode();
    bpp = (vm != NULL) ? (int)(unsigned char)vm->bpp : 0;
    if (bpp > 0 && bpp <= 8 && nc > 0 && nc <= 256ul) {
        sprintf(out, "%d x %d %d-bit (%lu colors)", w, h, bpp, nc);
    } else if (bpp > 0) {
        sprintf(out, "%d x %d %d-bit", w, h, bpp);
    } else {
        sprintf(out, "%d x %d %lu colors", w, h, nc);
    }
    out[n - 1] = '\0';
}

static int
font_px(GrFont *font, const char *s)
{
    if (s == NULL || font == NULL) {
        return 0;
    }
    return GrFontStringWidth(font, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
draw_face(GrFont *font, int x, int y, const char *s)
{
    ui_text_font(font, x, y, s, GrBlack(), GrWhite());
}

/* Keeps the start of a line and ends with "..." when it is too wide. */
static void
draw_fit(GrFont *font, int x, int y, const char *s, int max_w)
{
    char buf[192];
    int n;

    if (s == NULL || font == NULL || s[0] == '\0' || max_w < 8) {
        return;
    }
    n = 0;
    while (s[n] != '\0' && n < (int)sizeof(buf) - 1) {
        buf[n] = s[n];
        n++;
    }
    buf[n] = '\0';
    while (n > 4 && font_px(font, buf) > max_w) {
        n--;
        buf[n] = '\0';
        buf[n - 1] = '.';
        buf[n - 2] = '.';
        buf[n - 3] = '.';
    }
    draw_face(font, x, y, buf);
}

/* Label in PC8x8, value in PC6x8, 8 px between the cells. */
static void
draw_pair(int x, int y, int max_w, const char *label, const char *value)
{
    int lw, room;

    draw_face(&GrFont_PC8x8, x, y, label);
    lw = font_px(&GrFont_PC8x8, label);
    room = max_w - lw - ABOUT_VALUE_GAP;
    draw_fit(&GrFont_PC6x8, x + lw + ABOUT_VALUE_GAP, y, value, room);
}

static void
draw_memory(int x, int y, const PlatMemStats *stats)
{
    static const char *labels[] = {
        "Physical RAM:", "Finder memory:", "Virtual available:"
    };
    char values[3][32];
    int i, width, label_w, value_w, right;

    fmt_mem(stats->physical_k, values[0], (int)sizeof(values[0]));
    fmt_mem(stats->used_k, values[1], (int)sizeof(values[1]));
    if (stats->have_virtual_available) {
        fmt_mem(stats->virtual_available_k, values[2], (int)sizeof(values[2]));
    } else {
        strcpy(values[2], "Unavailable");
    }
    label_w = value_w = 0;
    for (i = 0; i < 3; i++) {
        width = font_px(&GrFont_PC8x8, labels[i]);
        if (width > label_w) label_w = width;
        width = font_px(&GrFont_PC6x8, values[i]);
        if (width > value_w) value_w = width;
    }
    right = x + label_w + ABOUT_MEM_GAP + value_w;
    for (i = 0; i < 3; i++) {
        draw_face(&GrFont_PC8x8, x, y + i * ABOUT_ROW, labels[i]);
        width = font_px(&GrFont_PC6x8, values[i]);
        draw_face(&GrFont_PC6x8, right - width, y + i * ABOUT_ROW, values[i]);
    }
}

static int
about_win_index(const UiWindow *w)
{
    return (int)(w - ui_get()->windows);
}

static void
about_column(const UiWindow *w, int *col_x, int *col_w)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    (void)ch;
    *col_x = cx + ABOUT_PAD_X + UI_ICON + ABOUT_ICON_GAP;
    *col_w = cw - (*col_x - cx) - ABOUT_PAD_X;
    if (*col_w < 8) {
        *col_w = 8;
    }
}

/* Row 0 is Graphics. Video is 1, DOS is 2, CPU is 3, then the three
 * memory lines. An extra gap sits above Graphics, before DOS, and
 * before Physical RAM. A missing CPU row pulls everything under it
 * up by one row. */
static int
about_row_y(const UiWindow *w, int row)
{
    int cx, cy, cw, ch, n, y;

    about_prepare();
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cw;
    (void)ch;
    n = row;
    if (!g_has_cpu && row > 3) {
        n = row - 1;
    }
    y = cy + ABOUT_ICON_Y + UI_ICON + ABOUT_BODY_GAP + ABOUT_BUILD_PUSH
        + ABOUT_SECTION + n * ABOUT_ROW;
    if (row >= 2) {
        y += ABOUT_SECTION;
    }
    if (row >= 4) {
        y += ABOUT_SECTION;
    }
    return y;
}

/* 1 px rule, 8 px under the last memory glyphs and 8 px above the button. */
static int
about_rule_y(const UiWindow *w)
{
    return about_row_y(w, 6) + ABOUT_GLYPH + ABOUT_RULE_GAP;
}

static void
about_btn_geom(const UiWindow *w, int *x, int *y, int *bw)
{
    int col_w;

    about_column(w, x, &col_w);
    (void)col_w;
    *y = about_rule_y(w) + 1 + ABOUT_RULE_GAP;
    *bw = ui_text_width(ABOUT_BTN) + 16;
    if (*bw < UI_BTN_W) {
        *bw = UI_BTN_W;
    }
}

static int
about_hit_btn(const UiWindow *w, int mx, int my)
{
    int x, y, bw;

    about_btn_geom(w, &x, &y, &bw);
    return ui_in_rect(mx, my, x, y, bw, UI_BTN_H);
}

static void
draw_about(UiWindow *w)
{
    char line[96], ver[48], built[40];
    PlatMemStats stats;
    int cx, cy, cw, ch, tx, col_w, iy, ty, title_h, bw, rule_y;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    plat_mem_stats(&stats);

    iy = cy + ABOUT_ICON_Y;
    ui_icon_blit(cx + ABOUT_PAD_X, iy, icon_finder(), 0);
    about_column(w, &tx, &col_w);
    sprintf(ver, "DOS Finder version %s", FINDER_VERSION);
    title_h = ui_text_height();
    /* Version and build date are one block, centered on the icon. */
    ty = iy + (UI_ICON - (title_h + ABOUT_TITLE_DY + ABOUT_GLYPH)) / 2;
    ui_text(tx, ty, ver, GrBlack(), GrWhite());
    ty = ty + title_h + ABOUT_TITLE_DY;
    sprintf(built, "%s, %s", FINDER_BUILD_STAMP, FINDER_BUILD_HASH);
    draw_pair(tx, ty, col_w, "Build date:", built);
    draw_face(&GrFont_PC8x8, tx, ty + ABOUT_GLYPH + ABOUT_BODY_GAP,
              ABOUT_YEAR);

    draw_pair(tx, about_row_y(w, 0), col_w,
              "Graphics:", "MGRX (mgrx.fgrim.com)");
    fmt_video(line, (int)sizeof(line));
    /* PC6x8 ink starts on the cell edge. PC8x8 leaves the first
     * column blank, so this line moves in by 1 px. */
    draw_fit(&GrFont_PC6x8, tx + ABOUT_INK, about_row_y(w, 1),
             line, col_w - ABOUT_INK);
    draw_pair(tx, about_row_y(w, 2), col_w, "DOS version:",
              g_has_dos ? g_dos_value : "Unavailable");
    if (g_has_cpu) {
        draw_pair(tx, about_row_y(w, 3), col_w, "CPU:", g_cpu_value);
    }
    draw_memory(tx, about_row_y(w, 4), &stats);

    rule_y = about_rule_y(w);
    GrLine(cx, rule_y, cx + cw - 1, rule_y, GrBlack());
    about_btn_geom(w, &tx, &ty, &bw);
    ui_draw_button(tx, ty, bw, UI_BTN_H, ABOUT_BTN,
                   g_about_down && g_about_over,
                   ui_window_front() == about_win_index(w));
}

static int
about_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int over;

    if (ev->type == GREV_KEY) {
        if (ev->p1 == GrKey_Return || ev->p1 == '\r' || ev->p1 == ' ') {
            app_licenses();
        }
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        if (about_hit_btn(w, (int)ev->p2, (int)ev->p3)) {
            g_about_down = 1;
            g_about_over = 1;
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = about_win_index(w);
            ui_invalidate_window(w);
        }
        return 1;
    }
    if (ev->type == GREV_MMOVE) {
        if (g_about_down) {
            over = about_hit_btn(w, (int)ev->p2, (int)ev->p3);
            if (over != g_about_over) {
                g_about_over = over;
                ui_invalidate_window(w);
            }
        }
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        over = g_about_down && about_hit_btn(w, (int)ev->p2, (int)ev->p3);
        g_about_down = 0;
        g_about_over = 0;
        ui_invalidate_window(w);
        if (over) {
            app_licenses();
        }
        return 1;
    }
    return 0;
}

static int
find_license(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use
            && ui->windows[i].kind == UI_WK_TEXT
            && strcmp(ui->windows[i].title, LIC_TITLE) == 0) {
            return i;
        }
    }
    return -1;
}

/* Line count and the widest line. The string is the compiled LICENSE file. */
static void
lic_layout(UiWindow *w)
{
    const char *s;
    int cols, rows, c;
    int cx, cy, cw, ch, maxs;

    cols = 1;
    rows = 0;
    c = 0;
    for (s = g_license_text; *s != '\0'; s++) {
        if (*s == '\n') {
            if (c > cols) {
                cols = c;
            }
            rows++;
            c = 0;
        } else if (*s != '\r') {
            c++;
        }
    }
    if (c > 0 || rows == 0) {
        if (c > cols) {
            cols = c;
        }
        rows++;
    }
    if (rows < 1) {
        rows = 1;
    }
    w->content_w = cols * LIC_CHW + LIC_PAD * 2;
    w->content_h = rows * LIC_CHH + LIC_PAD * 2;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cy;
    maxs = w->content_h - ch;
    if (maxs < 0) {
        maxs = 0;
    }
    w->scroll_y = plat_clamp_int(w->scroll_y, 0, maxs);
    maxs = w->content_w - cw;
    if (maxs < 0) {
        maxs = 0;
    }
    w->scroll_x = plat_clamp_int(w->scroll_x, 0, maxs);
}

static void
draw_license(UiWindow *w)
{
    char line[256];
    const char *s;
    int cx, cy, cw, ch, x, y, n;

    lic_layout(w);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    y = cy + LIC_PAD - w->scroll_y;
    s = g_license_text;
    while (*s != '\0' && y < cy + ch) {
        x = cx + LIC_PAD - w->scroll_x;
        while (*s != '\0' && *s != '\n') {
            n = 0;
            while (*s != '\0' && *s != '\n' && n < (int)sizeof(line) - 1) {
                if (*s != '\r') {
                    line[n++] = *s;
                }
                s++;
            }
            line[n] = '\0';
            if (n > 0 && y + LIC_CHH > cy && y < cy + ch) {
                ui_text_font(&GrFont_PC8x14t, x, y, line,
                             GrBlack(), GrWhite());
            }
            x += n * LIC_CHW;
        }
        if (*s == '\n') {
            s++;
        }
        y += LIC_CHH;
    }
}

static int
lic_plain(int k)
{
    switch (k) {
    case GrKey_Shift_Left: return GrKey_Left;
    case GrKey_Shift_Right: return GrKey_Right;
    case GrKey_Shift_Up: return GrKey_Up;
    case GrKey_Shift_Down: return GrKey_Down;
    case GrKey_Shift_Home: return GrKey_Home;
    case GrKey_Shift_End: return GrKey_End;
    case GrKey_Shift_PageUp: return GrKey_PageUp;
    case GrKey_Shift_PageDown: return GrKey_PageDown;
    default: return k;
    }
}

static int
license_event(UiWindow *w, GrEvent *ev)
{
    int k, cx, cy, cw, ch, page, step;

    if (ev->type != GREV_KEY) {
        return 0;
    }
    lic_layout(w);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cy;
    k = lic_plain((int)ev->p1);
    page = ch - LIC_CHH;
    if (page < LIC_CHH) {
        page = LIC_CHH;
    }
    step = 0;
    if (k == GrKey_Up) {
        w->scroll_y -= LIC_CHH;
        step = 1;
    } else if (k == GrKey_Down) {
        w->scroll_y += LIC_CHH;
        step = 1;
    } else if (k == GrKey_Left) {
        w->scroll_x -= LIC_CHW;
        step = 1;
    } else if (k == GrKey_Right) {
        w->scroll_x += LIC_CHW;
        step = 1;
    } else if (k == GrKey_PageUp) {
        w->scroll_y -= page;
        step = 1;
    } else if (k == GrKey_PageDown) {
        w->scroll_y += page;
        step = 1;
    } else if (k == GrKey_Home) {
        w->scroll_y = 0;
        w->scroll_x = 0;
        step = 1;
    } else if (k == GrKey_End) {
        w->scroll_y = w->content_h;
        step = 1;
    }
    if (step) {
        lic_layout(w);
        ui_invalidate_window(w);
    }
    return 1;
}

void
app_licenses(void)
{
    UiState *ui;
    UiWindow *w;
    int idx, x, y;

    idx = find_license();
    if (idx >= 0) {
        ui_window_raise(idx);
        return;
    }

    x = (UI_SCREEN_W - UI_LICENSE_W) / 2;
    y = (UI_SCREEN_H - UI_LICENSE_H) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = app_window_create(UI_WK_TEXT, LIC_TITLE,
                           x, y, UI_LICENSE_W, UI_LICENSE_H);
    if (idx < 0) {
        return;
    }
    ui = ui_get();
    w = &ui->windows[idx];
    w->context_tag = HELP_LICENSE;
    w->draw_content = draw_license;
    w->event_content = license_event;
    lic_layout(w);
    ui_invalidate_window(w);
}

void
app_about(void)
{
    UiState *ui;
    UiWindow *w;
    int idx, x, y, h;

    g_about_down = 0;
    g_about_over = 0;
    about_prepare();
    idx = find_about();
    if (idx >= 0) {
        ui_window_raise(idx);
        return;
    }

    /* UI_ABOUT_H fits the CPU line. Leave that line out and the
     * window shrinks by one row. */
    h = UI_ABOUT_H;
    if (!g_has_cpu) {
        h -= ABOUT_ROW;
    }
    x = (UI_SCREEN_W - UI_ABOUT_W) / 2;
    y = (UI_SCREEN_H - h) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = app_window_create(UI_WK_DIALOG, "About DOS Finder",
                           x, y, UI_ABOUT_W, h);
    if (idx < 0) {
        return;
    }
    ui = ui_get();
    w = &ui->windows[idx];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = UI_ABOUT_W;
    w->min_h = h;
    w->context_tag = HELP_ABOUT;
    w->draw_content = draw_about;
    w->event_content = about_event;
    ui_invalidate_window(w);
}
