#include "res/resources.h"
#include "app/window.h"
#include "help/topics.h"
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/plat.h"
#include "app/types.h"
#include "app/app.h"
#include "editor/pc8x14t.h"
#include "license_text.h"

/* Light PC8x14, the same face as the editor text area. */
#define LIC_CHW  8
#define LIC_CHH  14
#define LIC_PAD  4
#define LIC_TITLE "License and Attribution"
#define ABOUT_BTN "License and Attribution"

/* Pressed face while the pointer stays down on the About button. */
static int g_about_down;
static int g_about_over;

/* Filled once. The CPU line is omitted when the name cannot be read. */
static char g_dos_line[40];
static char g_cpu_line[192];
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
    g_dos_line[0] = '\0';
    g_cpu_line[0] = '\0';
    g_has_cpu = 0;
    if (plat_dos_version(ver, (int)sizeof(ver))) {
        sprintf(g_dos_line, "DOS version: %s", ver);
    } else {
        strcpy(g_dos_line, "There is no DOS");
    }
    if (plat_cpu_name(cpu, (int)sizeof(cpu)) && cpu[0] != '\0') {
        n = (int)strlen(cpu);
        if (n + 6 <= (int)sizeof(g_cpu_line)) {
            sprintf(g_cpu_line, "CPU: %s", cpu);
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

static void
draw_thin(int x, int y, const char *s)
{
    ui_text_font(&GrFont_PC8x8, x, y, s, GrBlack(), GrWhite());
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
        width = GrFontStringWidth(&GrFont_PC8x8, labels[i],
                                  (int)strlen(labels[i]), GR_BYTE_TEXT);
        if (width > label_w) label_w = width;
        width = GrFontStringWidth(&GrFont_PC8x8, values[i],
                                  (int)strlen(values[i]), GR_BYTE_TEXT);
        if (width > value_w) value_w = width;
    }
    right = x + label_w + 16 + value_w;
    for (i = 0; i < 3; i++) {
        draw_thin(x, y + i * 12, labels[i]);
        width = GrFontStringWidth(&GrFont_PC8x8, values[i],
                                  (int)strlen(values[i]), GR_BYTE_TEXT);
        draw_thin(right - width, y + i * 12, values[i]);
    }
}

/* PC8x8. A line wider than the column keeps its start and ends with "...". */
static void
draw_thin_fit(int x, int y, const char *s, int max_w)
{
    char buf[192];
    int n;

    if (s == NULL || s[0] == '\0' || max_w < 8) {
        return;
    }
    n = 0;
    while (s[n] != '\0' && n < (int)sizeof(buf) - 1) {
        buf[n] = s[n];
        n++;
    }
    buf[n] = '\0';
    while (n > 1
           && GrFontStringWidth(&GrFont_PC8x8, buf, n, GR_BYTE_TEXT) > max_w) {
        n--;
        buf[n] = '\0';
        if (n > 3) {
            buf[n - 3] = '.';
            buf[n - 2] = '.';
            buf[n - 1] = '.';
        }
    }
    draw_thin(x, y, buf);
}

static int
about_win_index(const UiWindow *w)
{
    return (int)(w - ui_get()->windows);
}

/* DOS version, the CPU on the next row, a blank line, then physical
 * memory. The license button is 20 px under the last memory line. */
static void
about_place(const UiWindow *w, int *col_x, int *col_w,
            int *cpu_y, int *dos_y, int *mem_y, int *btn_y)
{
    int cx, cy, cw, ch, y;

    about_prepare();
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    *col_x = cx + 16 + UI_ICON + 12;
    *col_w = cw - (*col_x - cx) - 16;
    if (*col_w < 8) {
        *col_w = 8;
    }
    /* contributors, graphics, video, then a blank line. */
    y = cy + 8 + UI_ICON + 8;
    y += 24;
    y += 12;
    y += 24;
    *dos_y = y;
    if (g_has_cpu) {
        y += 12;
        *cpu_y = y;
    } else {
        *cpu_y = -1;
    }
    y += 24;
    *mem_y = y;
    y += 24;
    *btn_y = y + 20;
}

static void
about_btn_geom(const UiWindow *w, int *x, int *y, int *bw)
{
    int col_w, cpu_y, dos_y, mem_y;

    about_place(w, x, &col_w, &cpu_y, &dos_y, &mem_y, y);
    (void)col_w;
    (void)cpu_y;
    (void)dos_y;
    (void)mem_y;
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
    char line[96], ver[48];
    PlatMemStats stats;
    int cx, cy, cw, ch, tx, iy, y, col_w, cpu_y, dos_y, btn_y, bw;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cw;
    (void)ch;
    plat_mem_stats(&stats);

    iy = cy + 8;
    ui_icon_blit(cx + 16, iy, icon_finder(), 0);
    tx = cx + 16 + UI_ICON + 12;
    sprintf(ver, "DOS Finder version %s", FINDER_VERSION);
    ui_text(tx, iy + (UI_ICON - ui_text_height()) / 2, ver, GrBlack(), GrWhite());

    y = iy + UI_ICON + 8;
    draw_thin(tx, y, "DOS Finder contributors");

    y += 24;
    draw_thin(tx, y, "Graphics: MGRX (mgrx.fgrim.com)");
    y += 12;
    fmt_video(line, (int)sizeof(line));
    draw_thin(tx, y, line);

    about_place(w, &tx, &col_w, &cpu_y, &dos_y, &y, &btn_y);
    if (cpu_y >= 0) {
        draw_thin_fit(tx, cpu_y, g_cpu_line, col_w);
    }
    draw_thin_fit(tx, dos_y, g_dos_line, col_w);

    draw_memory(tx, y, &stats);

    bw = ui_text_width(ABOUT_BTN) + 16;
    if (bw < UI_BTN_W) {
        bw = UI_BTN_W;
    }
    ui_draw_button(tx, btn_y, bw, UI_BTN_H, ABOUT_BTN,
                   g_about_down && g_about_over, 0);
}

static int
about_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int over;

    /* Keys stay here so Return and the arrows do not walk the desktop. */
    if (ev->type == GREV_KEY) {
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
        h -= 12;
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
