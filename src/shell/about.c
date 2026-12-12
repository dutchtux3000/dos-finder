#include "res/resources.h"
#include "shell/window.h"
#include "apps/help/topics.h"
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "ui/progress_fill.h"
#include "platform/memmeter.h"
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
#define ABOUT_GLYPH    8
#define ABOUT_SECTION  8
#define ABOUT_BUTTON_GAP 14
#define ABOUT_BUTTON_H 14
#define ABOUT_BUTTON_BOTTOM 12
#define ABOUT_DETAILS_Y (ABOUT_ICON_Y + UI_ICON + ABOUT_BODY_GAP + 2 * ABOUT_SECTION)
#define ABOUT_BUTTON_Y  (ABOUT_DETAILS_Y + 2 * ABOUT_ROW + ABOUT_GLYPH + ABOUT_BUTTON_GAP)
#define ABOUT_LIST_Y   (ABOUT_BUTTON_Y + ABOUT_BUTTON_H + ABOUT_BUTTON_BOTTOM + 1)
#define ABOUT_BAR_W    112
#define ABOUT_SAMPLE_MS 500

/* Pressed face while the pointer stays down on the About button. */
static int g_about_down;
static int g_about_over;

/* Filled once. Values only; the labels are drawn beside them.
 * The CPU line is omitted when the name cannot be read. */
static char g_dos_value[16];
static char g_cpu_value[160];
static char g_cpu_speed[sizeof(g_cpu_value)];
static int g_has_dos;
static int g_has_cpu;
static int g_lines_ready;
static PlatMemStats g_about_stats;
static MemAppUsage g_about_apps[MEM_APP_MAX];
static int g_about_count;
static unsigned long g_about_next;

static void
about_cpu_value(const char *name)
{
    const char *speed, *after, *before, *close;

    speed = plat_cpu_name_speed(name, &after);
    if (speed == NULL) {
        snprintf(g_cpu_value, sizeof(g_cpu_value), "%s", name);
        g_cpu_speed[0] = '\0';
        return;
    }

    snprintf(g_cpu_speed, sizeof(g_cpu_speed), "%.*s", (int)(after - speed), speed);
    before = speed;
    while (before > name && (before[-1] == ' ' || before[-1] == '\t')) {
        before--;
    }
    close = after;
    while (*close == ' ' || *close == '\t') {
        close++;
    }
    if (before > name && before[-1] == '(' && *close == ')') {
        before--;
        after = close + 1;
        while (before > name && (before[-1] == ' ' || before[-1] == '\t')) {
            before--;
        }
    }
    if (before > name && before[-1] == '@') {
        before--;
    }
    while (before > name && (before[-1] == ' ' || before[-1] == '\t')) {
        before--;
    }
    while (*after == ' ' || *after == '\t') {
        after++;
    }
    snprintf(g_cpu_value, sizeof(g_cpu_value), "%.*s%s%s", (int)(before - name), name,
             before > name && *after ? " " : "", after);
}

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
            about_cpu_value(cpu);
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

static int
about_sample(UiWindow *w, unsigned long now)
{
    PlatMemStats stats;
    MemAppUsage apps[MEM_APP_MAX];
    int n, i, changed, x, y, width, height, max_scroll;

    plat_mem_stats(&stats);
    n = mem_read_apps(apps, MEM_APP_MAX);
    changed = n != g_about_count || stats.physical_k != g_about_stats.physical_k
              || stats.used_k != g_about_stats.used_k
              || stats.have_virtual_available != g_about_stats.have_virtual_available
              || (stats.have_virtual_available
                  && stats.virtual_available_k != g_about_stats.virtual_available_k);
    for (i = 0; i < n; i++) {
        if (i >= g_about_count || apps[i].bytes != g_about_apps[i].bytes
            || strcmp(apps[i].name, g_about_apps[i].name) != 0) {
            g_about_apps[i] = apps[i];
            changed = 1;
        }
    }
    g_about_stats = stats;
    g_about_count = n;
    g_about_next = now + ABOUT_SAMPLE_MS;
    w->content_h = (n + 1) * UI_LIST_ROW_H;
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    max_scroll = w->content_h > height ? w->content_h - height : 0;
    if (w->scroll_y > max_scroll) {
        w->scroll_y = max_scroll;
    }
    return changed;
}

void
app_about_tick(unsigned long now)
{
    int idx;
    UiWindow *w;

    if ((long)(now - g_about_next) < 0) return;
    idx = find_about();
    if (idx < 0) {
        return;
    }
    w = &ui_get()->windows[idx];
    if (about_sample(w, now)) {
        ui_invalidate_window(w);
    }
}

long
app_about_wake(long until)
{
    if (find_about() >= 0 && (long)(g_about_next - (unsigned long)until) < 0) {
        return (long)g_about_next;
    }
    return until;
}

/* Use Finder's size scale, with a space and an explicit unit. */
static void
fmt_mem(unsigned long amount, int in_kb, char *buf, size_t n)
{
    char raw[32];
    int number_len;

    if (in_kb) {
        fs_format_k(amount, raw, (int)sizeof(raw));
    } else {
        fs_format_size(amount, raw, (int)sizeof(raw));
    }
    number_len = (int)strspn(raw, "0123456789.");
    snprintf(buf, n, "%.*s %s", number_len, raw, raw + number_len);
}

static void
fmt_video(char *out, size_t n)
{
    int w, h, bpp;

    w = GrScreenX();
    h = GrScreenY();
    bpp = finder_screen_bpp();
    if (bpp > 0) {
        snprintf(out, n, "%d x %d %d-bit", w, h, bpp);
    } else {
        snprintf(out, n, "%d x %d %lu colors", w, h, (unsigned long)GrNumColors());
    }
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
fit_cpu_value(char *out, size_t n, int width)
{
    GrFont *font;
    char name[sizeof(g_cpu_value)];
    int room, len, dots;

    font = &GrFont_PC6x8;
    room = width;
    if (g_cpu_speed[0] != '\0') {
        room -= font_px(font, " @ ") + font_px(font, g_cpu_speed);
    }
    strcpy(name, g_cpu_value);
    if (font_px(font, name) > room) {
        len = (int)strlen(name);
        dots = font_px(font, "...");
        if (len < 3 || dots > room) {
            name[0] = '\0';
        } else {
            len -= 3;
            name[len] = '\0';
            while (font_px(font, name) + dots > room) {
                name[--len] = '\0';
            }
            strcpy(name + len, "...");
        }
    }
    snprintf(out, n, "%s%s%s", name, name[0] && g_cpu_speed[0] ? " @ " : "",
             g_cpu_speed);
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

static int
draw_memory(int x, int y, int right, const PlatMemStats *stats)
{
    static const char *labels[] = {"Physical RAM:", "Current usage:", "Virtual RAM:"};
    char values[3][32];
    int i, width, label_w, value_w, label_right, room;

    fmt_mem(stats->physical_k, 1, values[0], sizeof(values[0]));
    fmt_mem(stats->used_k, 1, values[1], sizeof(values[1]));
    if (stats->have_virtual_available) {
        fmt_mem(stats->virtual_available_k, 1, values[2], sizeof(values[2]));
    } else {
        strcpy(values[2], "Unavailable");
    }
    label_w = value_w = 0;
    for (i = 0; i < 3; i++) {
        width = font_px(&GrFont_PC8x8, labels[i]);
        if (width > label_w) {
            label_w = width;
        }
        width = font_px(&GrFont_PC6x8, values[i]);
        if (width > value_w) {
            value_w = width;
        }
    }
    room = right - x - label_w - ABOUT_VALUE_GAP;
    if (value_w > room) {
        value_w = room;
    }
    label_right = right - value_w - ABOUT_VALUE_GAP;
    for (i = 0; i < 3; i++) {
        width = font_px(&GrFont_PC8x8, labels[i]);
        draw_face(&GrFont_PC8x8, label_right - width, y + i * ABOUT_ROW, labels[i]);
        width = font_px(&GrFont_PC6x8, values[i]);
        if (width > value_w) {
            width = value_w;
        }
        draw_fit(&GrFont_PC6x8, right - width, y + i * ABOUT_ROW, values[i], width);
    }
    return label_right - font_px(&GrFont_PC8x8, labels[2]);
}

static int
about_win_index(const UiWindow *w)
{
    return (int)(w - ui_get()->windows);
}

static void
about_btn_geom(const UiWindow *w, int *x, int *y, int *bw)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    *bw = font_px(&GrFont_PC6x8, ABOUT_BTN) + 16;
    *x = cx + cw + UI_SCROLL_W - ABOUT_PAD_X - *bw;
    *y = cy + ABOUT_BUTTON_Y;
}

static int
about_hit_btn(const UiWindow *w, int mx, int my)
{
    int x, y, bw;

    about_btn_geom(w, &x, &y, &bw);
    return ui_in_rect(mx, my, x, y, bw, ABOUT_BUTTON_H);
}

static void
draw_about_header(UiWindow *w)
{
    char line[sizeof(g_cpu_value) + sizeof(g_cpu_speed) + 3], ver[48], built[40];
    int cx, cy, cw, ch, tx, col_w, iy, ty, title_h, bw, right, split, cpu_right;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    cw += UI_SCROLL_W;
    right = cx + cw - ABOUT_PAD_X;

    iy = cy + ABOUT_ICON_Y;
    ui_icon_blit(cx + ABOUT_PAD_X, iy, icon_finder(), 0);
    tx = cx + ABOUT_PAD_X + UI_ICON + ABOUT_ICON_GAP;
    sprintf(ver, "DOS Finder version %s", FINDER_VERSION);
    title_h = ui_text_height();
    /* Version and build date are one block, centered on the icon. */
    ty = iy + (UI_ICON - (title_h + ABOUT_TITLE_DY + ABOUT_GLYPH)) / 2;
    ui_text(tx, ty, ver, GrBlack(), GrWhite());
    ty = ty + title_h + ABOUT_TITLE_DY;
    sprintf(built, "%s, %s", FINDER_BUILD_STAMP, FINDER_BUILD_HASH);
    draw_pair(tx, ty, right - tx, "Build date:", built);
    draw_face(&GrFont_PC8x8, tx, ty + ABOUT_GLYPH + ABOUT_BODY_GAP, ABOUT_YEAR);

    fmt_video(line, sizeof(line));
    tx = cx + ABOUT_PAD_X;
    ty = cy + ABOUT_DETAILS_Y;
    split = cx + cw / 2 - ABOUT_VALUE_GAP;
    col_w = split - tx - ABOUT_VALUE_GAP;
    draw_pair(tx, ty, col_w, "Screen:", line);
    draw_pair(tx, ty + ABOUT_ROW, col_w,
              "DOS:", g_has_dos ? g_dos_value : "Unavailable");
    cpu_right = draw_memory(split, ty, right, &g_about_stats) - ABOUT_VALUE_GAP;
    if (g_has_cpu) {
        col_w = cpu_right - tx;
        fit_cpu_value(line, sizeof(line),
                      col_w - font_px(&GrFont_PC8x8, "CPU:") - ABOUT_VALUE_GAP);
        draw_pair(tx, ty + 2 * ABOUT_ROW, col_w, "CPU:", line);
    }

    about_btn_geom(w, &tx, &ty, &bw);
    ui_draw_button_font(tx, ty, bw, ABOUT_BUTTON_H, ABOUT_BTN,
                        g_about_down && g_about_over,
                        ui_window_front() == about_win_index(w), &GrFont_PC6x8);
}

static void
draw_app_row(int x, int y, int width, const char *name, const char *size,
             unsigned long long bytes)
{
    int bar_x, text_y, value_x, fill;

    bar_x = x + width - ABOUT_PAD_X - ABOUT_BAR_W;
    text_y = y + (UI_LIST_ROW_H - ABOUT_GLYPH) / 2;
    value_x = bar_x - ABOUT_VALUE_GAP - font_px(&GrFont_PC6x8, size);
    draw_fit(&GrFont_PC6x8, x + ABOUT_PAD_X, text_y, name,
             value_x - x - ABOUT_PAD_X - ABOUT_VALUE_GAP);
    draw_face(&GrFont_PC6x8, value_x, text_y, size);
    fill = progress_bar_fill(bytes, (unsigned long long)g_about_stats.used_k * 1024,
                             ABOUT_BAR_W);
    ui_draw_progress_bar(bar_x, y + (UI_LIST_ROW_H - UI_PROGRESS_BAR_H) / 2,
                         ABOUT_BAR_W, fill);
}

static void
draw_about_apps(UiWindow *w)
{
    char size[32];
    unsigned long shared;
    int x, y, width, height, i, row_y;

    ui_window_scroll_rect(w, &x, &y, &width, &height);
    shared = mem_shared_k(g_about_stats.used_k, g_about_apps, g_about_count);
    fmt_mem(shared, 1, size, sizeof(size));
    draw_app_row(x, y, width, "Finder and shared", size,
                 (unsigned long long)shared * 1024);
    ui_fill_scroll(x, y + UI_LIST_ROW_H - 1, x + width - 1, y + UI_LIST_ROW_H - 1);
    ui_clip_push(x, y + UI_LIST_ROW_H, x + width - 1, y + height - 1);
    i = w->scroll_y / UI_LIST_ROW_H;
    row_y = y + (i + 1) * UI_LIST_ROW_H - w->scroll_y;
    for (; i < g_about_count && row_y < y + height; i++, row_y += UI_LIST_ROW_H) {
        fmt_mem(g_about_apps[i].bytes, 0, size, sizeof(size));
        draw_app_row(x, row_y, width, g_about_apps[i].name, size,
                     g_about_apps[i].bytes);
    }
    ui_clip_pop();
}

static int
about_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    int x, y, width, height, max_scroll, next;

    (void)dx;
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    if (dy && ui_in_rect(mx, my, x, y, width + UI_SCROLL_W, height)) {
        max_scroll = w->content_h > height ? w->content_h - height : 0;
        next = plat_clamp_int(w->scroll_y + dy * 3 * UI_LIST_ROW_H, 0, max_scroll);
        if (next != w->scroll_y) {
            w->scroll_y = next;
            ui_invalidate_window(w);
        }
    }
    return 1;
}

static int
about_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int over;

    if (ev->type == GREV_KEY) {
        if (ev->p1 == GrKey_Return || ev->p1 == '\r' || ev->p1 == ' ') {
            app_licenses();
        } else {
            ui_scroll_key(w, ev);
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
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_TEXT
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
                ui_text_font(&GrFont_PC8x14t, x, y, line, GrBlack(), GrWhite());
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
    case GrKey_Shift_Left:
        return GrKey_Left;
    case GrKey_Shift_Right:
        return GrKey_Right;
    case GrKey_Shift_Up:
        return GrKey_Up;
    case GrKey_Shift_Down:
        return GrKey_Down;
    case GrKey_Shift_Home:
        return GrKey_Home;
    case GrKey_Shift_End:
        return GrKey_End;
    case GrKey_Shift_PageUp:
        return GrKey_PageUp;
    case GrKey_Shift_PageDown:
        return GrKey_PageDown;
    default:
        return k;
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
    idx = app_window_create(UI_WK_TEXT, LIC_TITLE, x, y, UI_LICENSE_W, UI_LICENSE_H);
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

    h = UI_ABOUT_H;
    x = (UI_SCREEN_W - UI_ABOUT_W) / 2;
    y = (UI_SCREEN_H - h) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = app_window_create(UI_WK_DIALOG, "About DOS Finder", x, y, UI_ABOUT_W, h);
    if (idx < 0) {
        return;
    }
    ui = ui_get();
    w = &ui->windows[idx];
    w->has_grow = 1;
    w->has_zoom = 0;
    w->has_scroll = 1;
    w->scroll_vertical_only = 1;
    w->min_w = UI_ABOUT_W;
    w->max_w = UI_ABOUT_W;
    w->min_h = UI_FRAME * 2 + UI_TITLEBAR_H + ABOUT_LIST_Y + 3 * UI_LIST_ROW_H;
    w->fixed_top = ABOUT_LIST_Y;
    w->fixed_top_single_rule = 1;
    w->context_tag = HELP_ABOUT;
    w->draw_header = draw_about_header;
    w->draw_content = draw_about_apps;
    w->event_content = about_event;
    w->on_wheel = about_wheel;
    about_sample(w, GrMsecTime());
    ui_invalidate_window(w);
}
