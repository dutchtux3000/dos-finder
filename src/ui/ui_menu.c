#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/perf.h"
#include "platform/plat.h"
#include "platform/plat_input.h"

/* Time is the default, using the selected 12/24-hour format.
 * A click switches to the selected date format; the next click switches
 * back. The slot is only as wide as the text on screen. g_clock_left is
 * the previous slot's left edge so a shorter string still erases the
 * digits it replaced, without a full frame. -1 means nothing painted yet. */
static int g_menu_blinks = 3;
static int g_clock_seconds;
static int g_clock_date;
static int g_clock_left = -1;
static char g_clock_shown[24];
static struct {
    int year, month, day, hour, minute, second;
    unsigned long sampled, valid_ms;
    int pending;
} g_clock;
/* Pixel offset of a pulldown taller than the screen. Short menus stay 0.
 * The default matches 640x480 until the mode is known. */
static int g_menu_scroll;
static int g_menu_arrow_pressed;
static int g_sub_scroll;
static int g_menu_screen_w = 640;
static int g_menu_screen_h = 480;

/* Square check is 2 px inside the panel, then 2 px, then the label.
 * Every item uses this, so showing a check does not shift the text. */
static int
item_label_x(int x)
{
    return x + 2 + ui_check_glyph_w() + 2;
}

/* Clear space between the shortcut key and the right edge of the panel. */
#define MENU_SHORTCUT_R 12

static void
format_shortcut(const UiMenuItem *it, char *s, int n)
{
    if (s == NULL || n < 1) {
        return;
    }
    s[0] = '\0';
    if (n < 8) {
        return;
    }
    if (it->shortcut_letter) {
        sprintf(s, "Ctrl+%c", it->shortcut_letter);
        return;
    }
    if (it->shortcut > ' ' && it->shortcut <= '~') {
        s[0] = (char)it->shortcut;
        s[1] = '\0';
        return;
    }
    if (it->shortcut == GrKey_Space) {
        strcpy(s, "Space");
        return;
    }
    if (it->shortcut == GrKey_Delete) {
        strcpy(s, "Del");
        return;
    }
    /* F1 through F10 are one run of codes. F11 and F12 are not. */
    if (it->shortcut >= GrKey_F1 && it->shortcut <= GrKey_F10) {
        sprintf(s, "F%d", (it->shortcut - GrKey_F1) + 1);
        return;
    }
    if (it->shortcut == GrKey_F11 || it->shortcut == GrKey_F12) {
        sprintf(s, "F%d", it->shortcut == GrKey_F11 ? 11 : 12);
        return;
    }
    /* Alt+F1 through Alt+F10 are one run. Alt+F10 fits in 8 bytes. */
    if (it->shortcut >= GrKey_Alt_F1 && it->shortcut <= GrKey_Alt_F10) {
        sprintf(s, "Alt+F%d", (int)(it->shortcut - GrKey_Alt_F1) + 1);
        return;
    }
    if (n < 12) {
        return;
    }
    if (it->shortcut == GrKey_Control_Left) {
        strcpy(s, "Ctrl+Left");
        return;
    }
    if (it->shortcut == GrKey_Control_Right) {
        strcpy(s, "Ctrl+Right");
    }
}

static void
draw_item_shortcut(const UiMenuItem *it, int x, int w, int iy, int invert)
{
    int hx;
    char s[16];
    GrColor fg, bg;

    fg = invert ? GrWhite() : GrBlack();
    bg = invert ? GrBlack() : GrWhite();
    format_shortcut(it, s, (int)sizeof(s));
    if (s[0] == '\0') {
        return;
    }
    hx = x + w - MENU_SHORTCUT_R - ui_text_width(s);
    ui_text(hx, iy + 1, s, fg, bg);
}

/* Right-pointing mark in the shortcut column. Art is submenu.png. */
static void
draw_sub_mark(int x, int w, int iy, int invert)
{
    int gw, gh;

    gw = ui_submenu_glyph_w();
    gh = ui_submenu_glyph_h();
    ui_draw_submenu_glyph(x + w - MENU_SHORTCUT_R - gw, iy + (UI_MENU_ITEM_H - gh) / 2,
                          invert);
}

static int
context_label_width(const char *label)
{
    return GrFontStringWidth(&GrFont_PC8x8, label, (int)strlen(label), GR_BYTE_TEXT);
}

/* Keep space for the widest clock form so titles do not move on a tick. */
static int
context_label(UiState *ui, char *out)
{
    int available, i, w;
    size_t n;

    if (!ui->menu_context[0] || ui->nmenus == 0) return 0;
    available = g_menu_screen_w - UI_MENU_PAD_X - ui_text_width("00:00:00 PM")
                - UI_MENU_TITLE_GAP;
    for (i = 0; i < ui->nmenus; i++) {
        w = ui->menus[i].glyph.draw ? ui->menus[i].glyph.w
                                    : ui_text_width(ui->menus[i].title);
        available -= w + UI_MENU_TITLE_GAP;
    }
    strcpy(out, ui->menu_context);
    n = strlen(out);
    w = context_label_width(out);
    if (w <= available) return w;
    while (n > 0) {
        n--;
        strcpy(out + n, "...");
        w = context_label_width(out);
        if (w <= available) return w;
    }
    return 0;
}

static int
title_x(int idx)
{
    UiState *ui;
    int i, x, label_w;
    char label[sizeof(ui->menu_context) + 3];
    ui = ui_get();
    x = UI_MENU_PAD_X;
    label_w = idx > 0 ? context_label(ui, label) : 0;
    if (label_w) {
        x += label_w + UI_MENU_TITLE_GAP;
    }
    for (i = 0; i < idx && i < ui->nmenus; i++) {
        if (ui->menus[i].glyph.draw) {
            x += ui->menus[i].glyph.w + UI_MENU_TITLE_GAP;
        } else {
            x += ui_text_width(ui->menus[i].title) + UI_MENU_TITLE_GAP;
        }
    }
    return x;
}

static int
title_w(const UiMenu *m)
{
    if (m->glyph.draw) {
        return m->glyph.w;
    }
    return ui_text_width(m->title);
}

int
ui_menu_hit_title(int mx, int my)
{
    UiState *ui;
    int i, x, w;
    ui = ui_get();
    if (my < 0 || my >= UI_MENUBAR_H) {
        return -1;
    }
    for (i = 0; i < ui->nmenus; i++) {
        x = title_x(i);
        w = title_w(&ui->menus[i]);
        if (mx >= x - UI_MENU_HILITE_PAD && mx < x + w + UI_MENU_HILITE_PAD) {
            return i;
        }
    }
    return -1;
}

static int
pulldown_width(UiMenu *m)
{
    int i, w, need, left, sw;
    char s[16];
    UiMenuItem *it;

    left = item_label_x(0);
    w = UI_MENU_MIN_W;
    for (i = 0; i < m->nitems; i++) {
        it = ui_menu_row(m, i);
        if (it->separator) {
            continue;
        }
        format_shortcut(it, s, (int)sizeof(s));
        sw = 16;
        if (s[0] != '\0') {
            sw = 16 + ui_text_width(s) + MENU_SHORTCUT_R;
        } else if (it->submenu) {
            sw = 16 + ui_submenu_glyph_w() + MENU_SHORTCUT_R;
        }
        need = left + ui_text_width(it->label) + sw;
        if (need > w) {
            w = need;
        }
    }
    return w;
}

static int
row_span(const UiMenuItem *it)
{
    return it->separator ? UI_MENU_SEP_H : UI_MENU_ITEM_H;
}

static int
pulldown_height(UiMenu *m)
{
    int i, h;
    h = 4;
    for (i = 0; i < m->nitems; i++) {
        h += row_span(ui_menu_row(m, i));
    }
    return h + 2;
}

void
ui_menu_set_screen(int w, int h)
{
    if (w > 32) {
        g_menu_screen_w = w;
    }
    if (h > UI_MENUBAR_H + UI_MENU_ITEM_H + 8) {
        g_menu_screen_h = h;
    }
}

static int
menu_max_h(void)
{
    int maxh;

    maxh = g_menu_screen_h - UI_MENUBAR_H - 2;
    if (maxh < UI_MENU_ITEM_H + 8) {
        maxh = UI_MENU_ITEM_H + 8;
    }
    return maxh;
}

/* Natural height when the panel fits. Otherwise the space under the bar. */
static int
menu_view_h(UiMenu *m)
{
    int h, maxh;

    h = pulldown_height(m);
    maxh = menu_max_h();
    if (h > maxh) {
        return maxh;
    }
    return h;
}

static int
menu_scroll_margin(UiMenu *m)
{
    return pulldown_height(m) > menu_view_h(m) ? UI_POPUP_SCROLL_H : 0;
}

static int
menu_content_h(UiMenu *m)
{
    return menu_view_h(m) - 2 * menu_scroll_margin(m);
}

static void
clamp_menu_scroll(int *scroll, UiMenu *m)
{
    int maxs;

    maxs = pulldown_height(m) - menu_content_h(m);
    if (maxs < 0) {
        maxs = 0;
    }
    if (*scroll < 0) {
        *scroll = 0;
    } else if (*scroll > maxs) {
        *scroll = maxs;
    }
}

/* Y of a row inside the panel, before the scroll offset. Top pad is 2. */
static int
row_content_y(UiMenu *m, int index)
{
    int i, y;

    y = 2;
    for (i = 0; i < index && i < m->nitems; i++) {
        y += row_span(ui_menu_row(m, i));
    }
    return y;
}

void
ui_menu_pulldown_rect(int idx, int *x, int *y, int *w, int *h)
{
    UiState *ui;
    ui = ui_get();
    /* Menu.png: the panel's left border is the title highlight's left edge. */
    *x = title_x(idx) - UI_MENU_HILITE_PAD;
    *y = UI_MENUBAR_H;
    *w = pulldown_width(&ui->menus[idx]);
    *h = menu_view_h(&ui->menus[idx]);
}

void
ui_draw_menubar(void)
{
    UiState *ui;
    int i, x, y, w, invert;
    char label[sizeof(ui->menu_context) + 3];
    ui = ui_get();
    ui_fill_white(0, 0, UI_SCREEN_W - 1, UI_MENUBAR_H - 1);
    GrLine(0, UI_MENUBAR_H - 1, UI_SCREEN_W - 1, UI_MENUBAR_H - 1, GrBlack());
    for (i = 0; i < ui->nmenus; i++) {
        x = title_x(i);
        w = title_w(&ui->menus[i]);
        invert = (ui->menu_open == i);
        if (invert) {
            GrFilledBox(x - UI_MENU_HILITE_PAD, 1, x + w + UI_MENU_HILITE_PAD - 1,
                        UI_MENUBAR_H - 2, GrBlack());
        }
        if (ui->menus[i].glyph.draw) {
            ui->menus[i].glyph.draw(x, (UI_MENUBAR_H - ui->menus[i].glyph.h) / 2,
                                    invert);
        } else {
            ui_text(x, 3, ui->menus[i].title, invert ? GrWhite() : GrBlack(),
                    invert ? GrBlack() : GrWhite());
        }
    }
    if (context_label(ui, label)) {
        x = title_x(0) + title_w(&ui->menus[0]) + UI_MENU_TITLE_GAP;
        y = (UI_MENUBAR_H - 8) / 2;
        ui_text_font(&GrFont_PC8x8, x, y, label, GrBlack(), GrNOCOLOR);
    }
    ui_clock_paint();
}

/* Share the wall-clock read between wake calculation and painting. DOS
 * needs two interrupts for this. Expire at the next second even in minute
 * mode, and resample if the event clock moves backwards. */
static int
clock_sample(unsigned long now)
{
    int hund;

    if (now - g_clock.sampled < g_clock.valid_ms) return 1;
    g_clock.valid_ms = 0;
    if (plat_local_now(&g_clock.year, &g_clock.month, &g_clock.day, &g_clock.hour,
                       &g_clock.minute, &g_clock.second, &hund)
        != 0) {
        return 0;
    }
    if (hund < 0) {
        hund = 0;
    } else if (hund > 99) {
        hund = 99;
    }
    if (g_clock.second < 0) {
        g_clock.second = 0;
    } else if (g_clock.second > 59) {
        g_clock.second = 59;
    }
    g_clock.sampled = now;
    g_clock.valid_ms = (100 - hund) * 10;
    g_clock.pending = 1;
    return 1;
}

static void
clock_format(char *buf, int n)
{
    if (g_clock_date) {
        ui_format_date(buf, n, g_clock.year, g_clock.month, g_clock.day);
    } else {
        ui_format_time(buf, n, g_clock.hour, g_clock.minute, g_clock.second,
                       g_clock_seconds);
    }
    g_clock.pending = 0;
}

static void
clock_slot(const char *text, int *x1, int *y1, int *x2, int *y2)
{
    int tw;

    tw = (text != NULL && text[0] != '\0') ? ui_text_width(text) : 0;
    *x2 = UI_SCREEN_W - 1;
    *x1 = UI_SCREEN_W - UI_MENU_PAD_X - tw - 4;
    if (*x1 < 0) {
        *x1 = 0;
    }
    /* Text band only. The 1 px rule under the bar does not change. */
    *y1 = 1;
    *y2 = UI_MENUBAR_H - 2;
}

static int
clock_hit(int mx, int my)
{
    int x1, y1, x2, y2;

    if (g_clock_shown[0] == '\0') {
        return 0;
    }
    if (my < 0 || my >= UI_MENUBAR_H) {
        return 0;
    }
    clock_slot(g_clock_shown, &x1, &y1, &x2, &y2);
    return mx >= x1 && mx <= x2;
}

static void
paint_clock(const char *text)
{
    int x1, y1, x2, y2, clear_x, tw, tx;

    clock_slot(text, &x1, &y1, &x2, &y2);
    clear_x = x1;
    if (g_clock_left >= 0 && g_clock_left < clear_x) {
        clear_x = g_clock_left;
    }
    ui_fill_white(clear_x, y1, x2, y2);
    if (text != NULL && text[0] != '\0') {
        tw = ui_text_width(text);
        tx = UI_SCREEN_W - UI_MENU_PAD_X - tw;
        if (tx < x1) {
            tx = x1;
        }
        ui_text(tx, 3, text, GrBlack(), GrWhite());
    }
    g_clock_left = x1;
    if (text != g_clock_shown) {
        if (text == NULL) {
            g_clock_shown[0] = '\0';
        } else {
            strncpy(g_clock_shown, text, sizeof(g_clock_shown) - 1);
            g_clock_shown[sizeof(g_clock_shown) - 1] = '\0';
        }
    }
}

void
ui_clock_paint(void)
{
    char buf[24];

    if (!clock_sample(GrMsecTime())) {
        if (g_clock_shown[0] != '\0') {
            paint_clock(g_clock_shown);
        }
        return;
    }
    clock_format(buf, sizeof(buf));
    paint_clock(buf);
}

int
ui_clock_seconds(void)
{
    return g_clock_seconds;
}

long
ui_clock_wake_ms(void)
{
    unsigned long now = GrMsecTime();
    unsigned long remain;

    if (!clock_sample(now)) {
        return ui_redraw_debug_wake(ui_keyboard_wake_ms((long)(now + 1000)));
    }
    remain = g_clock.valid_ms - (now - g_clock.sampled);
    if (!g_clock_seconds || g_clock_date) {
        remain += (59 - g_clock.second) * 1000ul;
    }
    if (remain < 20) {
        remain = 20;
    }
    return ui_redraw_debug_wake(ui_keyboard_wake_ms((long)(now + remain)));
}

/* Toolkit tests link this file without ui_core.c. The real refresh
 * lives there and replaces this empty one. */
__attribute__((weak)) void
ui_mem_refresh(void)
{
}

void
ui_clock_refresh(void)
{
    UiState *ui;
    GrContext saved;
    char buf[24];
    int old_left, x1, y1, x2, y2, mb, cover;

    ui_redraw_debug_tick();
    ui_keyboard_tick();
    ui = ui_get();
    if (ui == NULL || ui->back == NULL) {
        return;
    }
    ui_mem_refresh();
    if (!ui_menubar_visible(ui)) {
        return;
    }
    if (!clock_sample(GrMsecTime()) || !g_clock.pending) return;
    clock_format(buf, sizeof(buf));
    if (strcmp(buf, g_clock_shown) == 0) {
        return;
    }
    perf_loop_pause();
    ui_redraw_debug_hide();
    old_left = g_clock_left;
    GrSaveContext(&saved);
    GrSetContext(ui->back);
    paint_clock(buf);
    GrSetContext(&saved);
    clock_slot(buf, &x1, &y1, &x2, &y2);
    if (old_left >= 0 && old_left < x1) {
        x1 = old_left;
    }
    /* A clock blit replaces screen pixels the outline may be sitting on. */
    cover = ui_outline_covers(x1, y1, x2 - x1 + 1, y2 - y1 + 1);
    if (cover) {
        ui_outline_suspend();
    }
    mb = GrMouseBlock(NULL, x1, y1, x2, y2);
    GrBitBlt(GrScreenContext(), x1, y1, ui->back, x1, y1, x2, y2, GrWRITE);
    GrMouseUnBlock(mb);
    if (cover) {
        ui_outline_resume();
    }
    ui_redraw_debug_show();
    perf_loop_resume();
}

void
ui_clock_set_seconds(int on)
{
    on = on ? 1 : 0;
    if (g_clock_seconds == on) {
        return;
    }
    g_clock_seconds = on;
    g_clock.pending = 1;
    /* Drop or add :SS in the menu bar without waiting for a full frame.
     * While the date is showing the text does not change; the next time
     * view picks up the new width. */
    ui_clock_refresh();
}

static void
clock_toggle(void)
{
    g_clock_date = g_clock_date ? 0 : 1;
    g_clock.pending = 1;
    ui_clock_refresh();
}

void
ui_wait_event(GrEvent *ev, long until_ms)
{
    if (ev == NULL) {
        return;
    }
    until_ms = ui_cursor_idle_wake(until_ms);
    /* Overdue work must still service input, but an empty poll need
     * not yield. Keep the driver's idle throttle for future deadlines. */
    perf_loop_pause();
    if ((long)((unsigned long)GrMsecTime() - (unsigned long)until_ms) >= 0) {
        plat_event_poll(ev);
    } else {
        do {
            GrEventRead(ev);
        } while (ev->type == GREV_NULL
                 && (long)((unsigned long)GrMsecTime() - (unsigned long)until_ms) < 0);
    }
    if (ev->type == GREV_NULL && ui_get()->fullscreen_pointer_idle_ms != 0) {
        ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
    }
    ui_keyboard_tick();
    perf_loop_resume();
}

static int
row_opens_sub(UiMenu *m, int item)
{
    UiMenuItem *it;

    if (m == NULL || item < 0 || item >= m->nitems) {
        return 0;
    }
    it = ui_menu_row(m, item);
    return it->submenu && !it->separator && !it->disabled;
}

static UiMenu *
active_submenu(UiState *ui)
{
    if (ui->menu_sub && ui->menu_open >= 0 && ui->menu_open < ui->nmenus
        && ui->menu_sub_item >= 0 && ui->menu_sub_item < ui->menus[ui->menu_open].nitems
        && ui_menu_row(&ui->menus[ui->menu_open], ui->menu_sub_item)->submenu
               == UI_SUBMENU_ALTERNATE) {
        return &ui->alternate_submenu;
    }
    return &ui->submenu;
}

void
ui_menu_submenu_rect(int *x, int *y, int *w, int *h)
{
    UiState *ui;
    UiMenu *parent;
    int px, py, pw, ph, row_y;

    ui = ui_get();
    parent = &ui->menus[ui->menu_open];
    ui_menu_pulldown_rect(ui->menu_open, &px, &py, &pw, &ph);
    *w = pulldown_width(active_submenu(ui));
    *h = menu_view_h(active_submenu(ui));
    row_y = py + row_content_y(parent, ui->menu_sub_item) + menu_scroll_margin(parent)
            - g_menu_scroll;
    *x = px + pw;
    if (*x + *w > g_menu_screen_w) {
        *x = px - *w;
        if (*x < 0) {
            *x = 0;
        }
    }
    *y = row_y;
    if (*y + *h > g_menu_screen_h - 2) {
        *y = g_menu_screen_h - 2 - *h;
    }
    if (*y < UI_MENUBAR_H) {
        *y = UI_MENUBAR_H;
    }
}

static void
inval_submenu(void)
{
    int x, y, w, h;

    if (!ui_get()->menu_sub) {
        return;
    }
    ui_menu_submenu_rect(&x, &y, &w, &h);
    ui_invalidate(x, y, w + UI_SHADOW, h + UI_SHADOW);
}

static void
submenu_close(void)
{
    UiState *ui;

    ui = ui_get();
    if (!ui->menu_sub) {
        return;
    }
    inval_submenu();
    ui->menu_sub = 0;
    ui->menu_sub_hilite = -1;
    g_sub_scroll = 0;
}

static void
submenu_open_at(int item)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    if (ui->menu_open < 0 || ui->menu_open >= ui->nmenus) {
        return;
    }
    m = &ui->menus[ui->menu_open];
    if (!row_opens_sub(m, item)) {
        return;
    }
    if (ui->menu_sub && ui->menu_sub_item == item) {
        return;
    }
    if (ui->menu_sub) {
        submenu_close();
    }
    ui->menu_sub = 1;
    ui->menu_sub_item = item;
    ui->menu_sub_hilite = -1;
    g_sub_scroll = 0;
    inval_submenu();
}

static int
in_panel_gap(int mx, int my)
{
    int x1, y1, w1, h1, x2, y2, w2, h2;
    int left, right, top, bot;

    if (!ui_get()->menu_sub || ui_get()->menu_open < 0) {
        return 0;
    }
    ui_menu_pulldown_rect(ui_get()->menu_open, &x1, &y1, &w1, &h1);
    ui_menu_submenu_rect(&x2, &y2, &w2, &h2);
    if (x2 >= x1 + w1) {
        left = x1 + w1;
        right = x2;
    } else if (x1 >= x2 + w2) {
        left = x2 + w2;
        right = x1;
    } else {
        return 0;
    }
    top = y1 < y2 ? y1 : y2;
    bot = (y1 + h1) > (y2 + h2) ? (y1 + h1) : (y2 + h2);
    return mx >= left && mx < right && my >= top && my < bot;
}

static void
reveal_row(UiMenu *m, int index, int *scroll)
{
    int top, bot, view, vis_top, vis_bot;

    if (m == NULL || scroll == NULL || index < 0 || index >= m->nitems) {
        return;
    }
    clamp_menu_scroll(scroll, m);
    top = row_content_y(m, index);
    bot = top + row_span(ui_menu_row(m, index));
    view = menu_content_h(m);
    vis_top = 2 + *scroll;
    vis_bot = *scroll + view - 4;
    if (vis_bot < vis_top) {
        vis_bot = vis_top;
    }
    if (top < vis_top) {
        *scroll = top - 2;
    } else if (bot > vis_bot) {
        *scroll = bot - (view - 4);
    }
    clamp_menu_scroll(scroll, m);
}

static void
draw_panel(UiMenu *m, int x, int y, int w, int h, int scroll, int hilite)
{
    UiState *ui;
    UiMenuItem *it;
    int i, iy, itemh, gh, invert, margin;
    UiBox box;

    ui = ui_get();
    ui_drop_shadow(x, y, w, h);
    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    margin = menu_scroll_margin(m);
    if (margin != 0) {
        box = (UiBox){.x = x, .y = y, .w = w, .h = h};
        ui_draw_popup_scroll(&box, scroll > 0,
                             scroll < pulldown_height(m) - menu_content_h(m));
    }
    ui_clip_push(x + 1, y + 1 + margin, x + w - 2, y + h - 2 - margin);
    iy = y + 2 + margin - scroll;
    for (i = 0; i < m->nitems; i++) {
        it = ui_menu_row(m, i);
        itemh = row_span(it);
        if (iy + itemh <= y + 1 + margin || iy >= y + h - 1 - margin) {
            iy += itemh;
            continue;
        }
        if (it->separator) {
            GrLine(x + 4, iy + UI_MENU_SEP_H / 2, x + w - 5, iy + UI_MENU_SEP_H / 2,
                   GrBlack());
            iy += itemh;
            continue;
        }
        invert = (hilite == i && !it->disabled);
        if (invert) {
            GrFilledBox(x + 1, iy, x + w - 2, iy + itemh - 1, GrBlack());
            ui_text(item_label_x(x), iy + 1, it->label, GrWhite(), GrBlack());
            draw_item_shortcut(it, x, w, iy, 1);
        } else if (it->disabled) {
            ui_draw_disabled_text(item_label_x(x), iy + 1, it->label);
        } else {
            ui_text(item_label_x(x), iy + 1, it->label, GrBlack(), GrWhite());
            draw_item_shortcut(it, x, w, iy, 0);
        }
        if (it->submenu) {
            draw_sub_mark(x, w, iy, invert);
        }
        if (ui->handlers.command_checked && ui->handlers.command_checked(it->command)) {
            gh = ui_check_glyph_h();
            ui_draw_check_glyph(x + 2, iy + (UI_MENU_ITEM_H - gh) / 2, invert);
        }
        iy += itemh;
    }
    ui_clip_pop();
}

static int
hit_rows(UiMenu *m, int x, int y, int w, int h, int scroll, int mx, int my)
{
    int i, iy, rh, margin;

    margin = menu_scroll_margin(m);
    if (!ui_in_rect(mx, my, x, y + margin, w, h - 2 * margin)) {
        return -1;
    }
    iy = y + 2 + margin - scroll;
    for (i = 0; i < m->nitems; i++) {
        rh = row_span(ui_menu_row(m, i));
        if (my >= iy && my < iy + rh) {
            return i;
        }
        iy += rh;
    }
    return -1;
}

void
ui_draw_pulldown(void)
{
    UiState *ui;
    int x, y, w, h;

    ui = ui_get();
    if (ui->menu_open < 0 || ui->menu_open >= ui->nmenus) {
        return;
    }
    clamp_menu_scroll(&g_menu_scroll, &ui->menus[ui->menu_open]);
    ui_menu_pulldown_rect(ui->menu_open, &x, &y, &w, &h);
    draw_panel(&ui->menus[ui->menu_open], x, y, w, h, g_menu_scroll, ui->menu_hilite);
    if (!ui->menu_sub) {
        return;
    }
    clamp_menu_scroll(&g_sub_scroll, active_submenu(ui));
    ui_menu_submenu_rect(&x, &y, &w, &h);
    draw_panel(active_submenu(ui), x, y, w, h, g_sub_scroll, ui->menu_sub_hilite);
}

static int
item_at(int mx, int my)
{
    UiState *ui;
    int x, y, w, h;

    ui = ui_get();
    if (ui->menu_open < 0) {
        return -1;
    }
    clamp_menu_scroll(&g_menu_scroll, &ui->menus[ui->menu_open]);
    ui_menu_pulldown_rect(ui->menu_open, &x, &y, &w, &h);
    return hit_rows(&ui->menus[ui->menu_open], x, y, w, h, g_menu_scroll, mx, my);
}

static int
sub_item_at(int mx, int my)
{
    UiState *ui;
    int x, y, w, h;

    ui = ui_get();
    if (!ui->menu_sub || ui->menu_open < 0) {
        return -1;
    }
    clamp_menu_scroll(&g_sub_scroll, active_submenu(ui));
    ui_menu_submenu_rect(&x, &y, &w, &h);
    return hit_rows(active_submenu(ui), x, y, w, h, g_sub_scroll, mx, my);
}

static void
menu_untrack(void)
{
    UiState *ui;
    ui = ui_get();
    g_menu_arrow_pressed = 0;
    if (ui->tracking == UI_TRACK_MENU) {
        ui->tracking = UI_TRACK_NONE;
    }
}

static void
inval_title(int idx)
{
    UiState *ui;
    int x, w;

    ui = ui_get();
    if (idx < 0 || idx >= ui->nmenus) {
        return;
    }
    x = title_x(idx);
    w = title_w(&ui->menus[idx]);
    ui_invalidate(x - UI_MENU_HILITE_PAD, 0, w + 2 * UI_MENU_HILITE_PAD, UI_MENUBAR_H);
}

static void
inval_pulldown(int idx)
{
    int x, y, w, h;

    if (idx < 0) {
        return;
    }
    ui_menu_pulldown_rect(idx, &x, &y, &w, &h);
    ui_invalidate(x, y, w + UI_SHADOW, h + UI_SHADOW);
}

/* Row inside the open pulldown. Same walk as item_at. */
static void
inval_visible_row(UiMenu *m, int item, int scroll, int x, int y, int w, int h)
{
    int iy, rh, top, bot, margin;

    if (m == NULL || item < 0 || item >= m->nitems) {
        return;
    }
    margin = menu_scroll_margin(m);
    iy = y + margin + row_content_y(m, item) - scroll;
    rh = row_span(ui_menu_row(m, item));
    top = iy;
    bot = iy + rh;
    if (top < y + margin) {
        top = y + margin;
    }
    if (bot > y + h - margin) {
        bot = y + h - margin;
    }
    if (bot > top) {
        ui_invalidate(x, top, w, bot - top);
    }
}

static void
inval_item(int item)
{
    UiState *ui;
    int x, y, w, h;

    ui = ui_get();
    if (item < 0 || ui->menu_open < 0 || ui->menu_open >= ui->nmenus) {
        return;
    }
    ui_menu_pulldown_rect(ui->menu_open, &x, &y, &w, &h);
    inval_visible_row(&ui->menus[ui->menu_open], item, g_menu_scroll, x, y, w, h);
}

static void
inval_sub_item(int item)
{
    UiState *ui;
    int x, y, w, h;

    ui = ui_get();
    if (!ui->menu_sub || item < 0) {
        return;
    }
    ui_menu_submenu_rect(&x, &y, &w, &h);
    inval_visible_row(active_submenu(ui), item, g_sub_scroll, x, y, w, h);
}

void
ui_menu_invalidate_open(void)
{
    UiState *ui;

    ui = ui_get();
    if (ui->menu_open < 0) {
        return;
    }
    inval_title(ui->menu_open);
    inval_pulldown(ui->menu_open);
    if (ui->menu_sub) {
        inval_submenu();
    }
}

void
ui_menu_open(int idx)
{
    UiState *ui;
    int prev;

    ui = ui_get();
    if (idx < 0 || idx >= ui->nmenus) {
        return;
    }
    /* A menu-bar menu replaces a settings pulldown. */
    ui_dismiss_popups();
    prev = ui->menu_open;
    if (prev >= 0 && prev != idx) {
        submenu_close();
        inval_title(prev);
        inval_pulldown(prev);
        g_menu_scroll = 0;
    } else if (prev < 0) {
        g_menu_scroll = 0;
        if (!ui_menubar_visible(ui)) {
            ui_invalidate(0, 0, g_menu_screen_w, UI_MENUBAR_H);
        }
    }
    if (prev != idx && ui->handlers.menu_prepare) {
        ui->handlers.menu_prepare(idx);
    }
    ui->menu_open = idx;
    ui->menu_hilite = -1;
    inval_title(idx);
    inval_pulldown(idx);
}

void
ui_menu_close(void)
{
    UiState *ui;
    int prev;

    ui = ui_get();
    prev = ui->menu_open;
    if (ui->menu_sub) {
        submenu_close();
    }
    if (prev >= 0) {
        inval_title(prev);
        inval_pulldown(prev);
    }
    ui->menu_open = -1;
    if (prev >= 0 && !ui_menubar_visible(ui)) {
        ui_invalidate(0, 0, g_menu_screen_w, UI_MENUBAR_H);
    }
    ui->menu_hilite = -1;
    g_menu_scroll = 0;
    menu_untrack();
}

static int
menu_scroll_press(UiState *ui, int mx, int my)
{
    UiMenu *m;
    UiBox box;
    int hit, *scroll, on_sub, old;

    on_sub = 0;
    if (ui->menu_sub) {
        ui_menu_submenu_rect(&box.x, &box.y, &box.w, &box.h);
        on_sub = ui_in_rect(mx, my, box.x, box.y, box.w, box.h);
    }
    if (on_sub) {
        m = active_submenu(ui);
        scroll = &g_sub_scroll;
    } else {
        m = &ui->menus[ui->menu_open];
        scroll = &g_menu_scroll;
        ui_menu_pulldown_rect(ui->menu_open, &box.x, &box.y, &box.w, &box.h);
    }
    if (menu_scroll_margin(m) == 0) return 0;
    hit = ui_popup_scroll_hit(&box, mx, my);
    if (hit == -1) return 0;

    g_menu_arrow_pressed = 1;
    ui->tracking = UI_TRACK_MENU;
    old = *scroll;
    *scroll += hit == UI_CHOICE_SCROLL_UP ? -UI_MENU_ITEM_H : UI_MENU_ITEM_H;
    clamp_menu_scroll(scroll, m);
    if (*scroll == old) return 1;
    if (on_sub) {
        ui->menu_sub_hilite = -1;
        inval_submenu();
    } else {
        submenu_close();
        ui->menu_hilite = -1;
        inval_pulldown(ui->menu_open);
    }
    return 1;
}

void
ui_menu_press(int mx, int my)
{
    UiState *ui;
    int idx;

    ui = ui_get();
    /* Clock clicks and title clicks both leave the settings lists. */
    ui_dismiss_popups();
    idx = ui_menu_hit_title(mx, my);
    if (idx >= 0) {
        if (ui->menu_open == idx) {
            ui_menu_close();
            return;
        }
        ui_menu_open(idx);
        ui->tracking = UI_TRACK_MENU;
        return;
    }
    if (ui->menu_open >= 0) {
        int prev, hit;

        if (menu_scroll_press(ui, mx, my)) return;
        if (ui->menu_sub && sub_item_at(mx, my) >= 0) {
            prev = ui->menu_sub_hilite;
            ui->menu_sub_hilite = sub_item_at(mx, my);
            ui->tracking = UI_TRACK_MENU;
            if (prev != ui->menu_sub_hilite) {
                inval_sub_item(prev);
                inval_sub_item(ui->menu_sub_hilite);
            }
            return;
        }
        prev = ui->menu_hilite;
        hit = item_at(mx, my);
        ui->menu_hilite = hit;
        ui->tracking = UI_TRACK_MENU;
        if (row_opens_sub(&ui->menus[ui->menu_open], hit)) {
            submenu_open_at(hit);
        } else {
            submenu_close();
        }
        if (prev != ui->menu_hilite) {
            inval_item(prev);
            inval_item(ui->menu_hilite);
        }
        return;
    }
    if (clock_hit(mx, my)) {
        clock_toggle();
    }
}

void
ui_menu_move(int mx, int my)
{
    UiState *ui;
    int idx, hit, x, y, w, h;
    ui = ui_get();
    if (g_menu_arrow_pressed) return;
    if (ui->menu_open < 0) {
        return;
    }
    idx = ui_menu_hit_title(mx, my);
    if (idx >= 0 && idx != ui->menu_open) {
        ui_menu_open(idx);
        return;
    }
    if (ui->menu_sub) {
        ui_menu_submenu_rect(&x, &y, &w, &h);
        if (ui_in_rect(mx, my, x, y, w, h)) {
            int prev, sub;

            prev = ui->menu_sub_hilite;
            sub = sub_item_at(mx, my);
            ui->menu_sub_hilite = sub;
            if (prev != sub) {
                inval_sub_item(prev);
                inval_sub_item(sub);
            }
            return;
        }
        if (in_panel_gap(mx, my)) return;
    }
    hit = item_at(mx, my);
    if (row_opens_sub(&ui->menus[ui->menu_open], hit)) {
        submenu_open_at(hit);
    } else if (hit >= 0) {
        submenu_close();
    } else if (!in_panel_gap(mx, my)) {
        submenu_close();
    }
    if (hit != ui->menu_hilite) {
        int prev;
        prev = ui->menu_hilite;
        ui->menu_hilite = hit;
        inval_item(prev);
        inval_item(hit);
    }
}

/* A row the keyboard can invert. Separators and disabled items are not. */
static int
item_can_run(const UiMenuItem *it)
{
    return it != NULL && !it->separator && !it->disabled;
}

/* First runnable row, or the last when last is set. -1 when none can run. */
static int
menu_end_item(UiMenu *m, int last)
{
    int i;

    if (m == NULL) {
        return -1;
    }
    if (last) {
        for (i = m->nitems - 1; i >= 0; i--) {
            if (item_can_run(ui_menu_row(m, i))) {
                return i;
            }
        }
        return -1;
    }
    for (i = 0; i < m->nitems; i++) {
        if (item_can_run(ui_menu_row(m, i))) {
            return i;
        }
    }
    return -1;
}

/* Next runnable row. dir is +1 (down) or -1 (up). A from outside the
 * menu starts at the first (down) or the last (up). -1 means that
 * direction has no further row, so the highlight stays put. */
static int
menu_step_item(UiMenu *m, int from, int dir)
{
    int i;

    if (m == NULL || (dir != 1 && dir != -1)) {
        return -1;
    }
    if (from < 0 || from >= m->nitems) {
        i = (dir > 0) ? 0 : m->nitems - 1;
    } else {
        i = from + dir;
    }
    while (i >= 0 && i < m->nitems) {
        if (item_can_run(ui_menu_row(m, i))) {
            return i;
        }
        i += dir;
    }
    return -1;
}

static void
menu_set_hilite(int item)
{
    UiState *ui;
    UiMenu *m;
    int prev, old_scroll;

    ui = ui_get();
    if (ui->menu_open < 0 || ui->menu_open >= ui->nmenus) {
        return;
    }
    m = &ui->menus[ui->menu_open];
    old_scroll = g_menu_scroll;
    if (item >= 0) {
        reveal_row(m, item, &g_menu_scroll);
    }
    if (ui->menu_sub && item != ui->menu_sub_item) {
        submenu_close();
    } else if (g_menu_scroll != old_scroll && ui->menu_sub) {
        inval_submenu();
    }
    if (g_menu_scroll != old_scroll) {
        inval_pulldown(ui->menu_open);
    }
    if (item == ui->menu_hilite) {
        return;
    }
    prev = ui->menu_hilite;
    ui->menu_hilite = item;
    inval_item(prev);
    inval_item(item);
}

static void
menu_set_sub_hilite(int item)
{
    UiState *ui;
    int prev, old;

    ui = ui_get();
    if (!ui->menu_sub) {
        return;
    }
    old = g_sub_scroll;
    if (item >= 0) {
        reveal_row(active_submenu(ui), item, &g_sub_scroll);
    }
    if (g_sub_scroll != old) {
        inval_submenu();
    }
    if (item == ui->menu_sub_hilite) {
        return;
    }
    prev = ui->menu_sub_hilite;
    ui->menu_sub_hilite = item;
    inval_sub_item(prev);
    inval_sub_item(item);
}

/* Open the child and highlight its first runnable row. */
static void
menu_focus_sub(int item)
{
    int first;

    submenu_open_at(item);
    if (!ui_get()->menu_sub) {
        return;
    }
    first = menu_end_item(active_submenu(ui_get()), 0);
    if (first >= 0) {
        menu_set_sub_hilite(first);
    }
}

static void
menu_move_hilite(long k)
{
    UiState *ui;
    UiMenu *m;
    int next;

    ui = ui_get();
    if (ui->menu_open < 0 || ui->menu_open >= ui->nmenus) {
        return;
    }
    m = &ui->menus[ui->menu_open];
    if (k == GrKey_Home) {
        next = menu_end_item(m, 0);
    } else if (k == GrKey_End) {
        next = menu_end_item(m, 1);
    } else if (k == GrKey_Up) {
        next = menu_step_item(m, ui->menu_hilite, -1);
    } else {
        next = menu_step_item(m, ui->menu_hilite, 1);
    }
    /* -1 keeps the current row, including "nothing highlighted". */
    if (next < 0) {
        return;
    }
    menu_set_hilite(next);
}

static void
menu_move_sub(long k)
{
    UiState *ui;
    UiMenu *m;
    int next;

    ui = ui_get();
    if (!ui->menu_sub) {
        return;
    }
    m = active_submenu(ui);
    if (k == GrKey_Home) {
        next = menu_end_item(m, 0);
    } else if (k == GrKey_End) {
        next = menu_end_item(m, 1);
    } else if (k == GrKey_Up) {
        next = menu_step_item(m, ui->menu_sub_hilite, -1);
    } else {
        next = menu_step_item(m, ui->menu_sub_hilite, 1);
    }
    if (next < 0) {
        return;
    }
    menu_set_sub_hilite(next);
}

void
ui_menu_set_blink(int count)
{
    g_menu_blinks = count < 0 ? 0 : (count > 3 ? 3 : count);
}

/* One blink phase stays 50 ms. A single sleep that long empties the
 * sound buffer, so refill between short slices. */
#define BLINK_PHASE_MS 50
#define BLINK_SLICE_MS 10

static void
blink_wait(void)
{
    unsigned long start, elapsed;
    int left, slice;

    start = plat_msec();
    left = BLINK_PHASE_MS;
    while (left > 0) {
        /* One DOS yield can consume a whole phase. Keep the slice budget
         * as a fallback if the clock stops advancing. */
        elapsed = plat_msec() - start;
        if (elapsed >= BLINK_PHASE_MS) break;
        if (left > BLINK_PHASE_MS - (int)elapsed) {
            left = BLINK_PHASE_MS - (int)elapsed;
        }
        ui_idle_tick();
        slice = left > BLINK_SLICE_MS ? BLINK_SLICE_MS : left;
        perf_loop_pause();
        plat_pause_ms(slice);
        perf_loop_resume();
        left -= slice;
    }
    ui_idle_tick();
}

static int g_blink_item;
static int g_blink_sub;

static void
menu_blink_paint(int inverted, void *ctx)
{
    UiState *ui;

    (void)ctx;
    ui = ui_get();
    if (g_blink_sub) {
        ui->menu_sub_hilite = inverted ? g_blink_item : -1;
        inval_sub_item(g_blink_item);
    } else {
        ui->menu_hilite = inverted ? g_blink_item : -1;
        inval_item(g_blink_item);
    }
}

void
ui_choice_blink(void (*paint)(int inverted, void *ctx), void *ctx)
{
    int i;

    if (paint == NULL || g_menu_blinks < 1) {
        return;
    }
    for (i = 0; i < g_menu_blinks; i++) {
        paint(0, ctx);
        ui_frame();
        blink_wait();
        paint(1, ctx);
        ui_frame();
        blink_wait();
    }
}

/* Blink, close, then run the command. A disabled row beeps and closes.
 * A parent row that opens a submenu shows that panel instead. */
static void
menu_invoke_row(UiMenu *m, int hit, int sub)
{
    UiState *ui;
    UiMenuItem *it;
    int cmd;

    ui = ui_get();
    if (m == NULL || hit < 0 || hit >= m->nitems) {
        return;
    }
    it = ui_menu_row(m, hit);
    if (it->separator) {
        ui_menu_close();
        return;
    }
    if (it->disabled) {
        plat_beep();
        ui_menu_close();
        return;
    }
    if (!sub && it->submenu) {
        menu_focus_sub(hit);
        return;
    }
    cmd = it->command;
    g_blink_item = hit;
    g_blink_sub = sub;
    ui_choice_blink(menu_blink_paint, NULL);
    ui_menu_close();
    if (ui->handlers.command) {
        ui->handlers.command(cmd);
    }
}

/* Linux reports Shift+arrow and Alt+arrow as GrKey_Shift_* and
 * GrKey_Alt_*. DOS keeps the plain key and sets the modifier bit.
 * While a pulldown is open, both stay in that menu. */
static long
menu_plain_key(long k)
{
    switch (k) {
    case GrKey_Shift_Left:
    case GrKey_Alt_Left:
        return GrKey_Left;
    case GrKey_Shift_Right:
    case GrKey_Alt_Right:
        return GrKey_Right;
    case GrKey_Shift_Up:
    case GrKey_Alt_Up:
        return GrKey_Up;
    case GrKey_Shift_Down:
    case GrKey_Alt_Down:
        return GrKey_Down;
    case GrKey_Shift_Home:
    case GrKey_Alt_Home:
        return GrKey_Home;
    case GrKey_Shift_End:
    case GrKey_Alt_End:
        return GrKey_End;
    case GrKey_Alt_Return:
    case GrKey_Alt_Enter:
        return GrKey_Return;
    default:
        return k;
    }
}

void
ui_menu_release(int mx, int my)
{
    UiState *ui;
    int hit, x, y, w, h;

    ui = ui_get();
    if (ui->menu_open < 0) {
        return;
    }
    if (g_menu_arrow_pressed) {
        menu_untrack();
        return;
    }
    if (ui->menu_sub) {
        hit = sub_item_at(mx, my);
        if (hit >= 0) {
            menu_invoke_row(active_submenu(ui), hit, 1);
            return;
        }
    }
    hit = item_at(mx, my);
    if (hit >= 0) {
        /* Open shows the child and stays up. It does not run. */
        if (row_opens_sub(&ui->menus[ui->menu_open], hit)) {
            submenu_open_at(hit);
            menu_untrack();
            return;
        }
        menu_invoke_row(&ui->menus[ui->menu_open], hit, 0);
        return;
    }
    /* Click (or release) on the title, inside either panel, or in the
     * gap between them keeps the menu open. */
    if (ui_menu_hit_title(mx, my) >= 0) {
        menu_untrack();
        return;
    }
    ui_menu_pulldown_rect(ui->menu_open, &x, &y, &w, &h);
    if (ui_in_rect(mx, my, x, y, w, h)) {
        menu_untrack();
        return;
    }
    if (ui->menu_sub) {
        ui_menu_submenu_rect(&x, &y, &w, &h);
        if (ui_in_rect(mx, my, x, y, w, h) || in_panel_gap(mx, my)) {
            menu_untrack();
            return;
        }
    }
    ui_menu_close();
}

int
ui_menu_handle_key(GrEvent *ev)
{
    UiState *ui;
    long k, nav;
    int cmd;
    ui = ui_get();
    k = ev->p1;
    if (k == GrKey_Escape || k == 27) {
        /* Ctrl+[ is this same code. A shortcut may claim it. Plain
         * Escape still dismisses an open menu. */
        if ((ev->kbstat & GRKBS_CTRL) != 0) {
            cmd = (ui->handlers.shortcut_command ? ui->handlers.shortcut_command((int)k)
                                                 : 0);
            if (cmd != 0) {
                ui_dismiss_popups();
                ui_menu_close();
                if (ui->handlers.command) {
                    ui->handlers.command(cmd);
                }
                return 1;
            }
        }
        if (ui->menu_open >= 0) {
            ui_menu_close();
            return 1;
        }
        return 0;
    }
    /* Up, Down, Home, End, and Return stay here. ui_menu_open clears
     * the row, so Left, Right, and Alt still start with none. */
    if (ui->menu_open >= 0) {
        nav = menu_plain_key(k);
        if (nav == GrKey_Left) {
            if (ui->menu_sub) {
                submenu_close();
                return 1;
            }
            ui_menu_open((ui->menu_open + ui->nmenus - 1) % ui->nmenus);
            return 1;
        }
        if (nav == GrKey_Right) {
            if (ui->menu_sub && ui->menu_sub_hilite >= 0) {
                return 1;
            }
            if (row_opens_sub(&ui->menus[ui->menu_open], ui->menu_hilite)) {
                menu_focus_sub(ui->menu_hilite);
                return 1;
            }
            ui_menu_open((ui->menu_open + 1) % ui->nmenus);
            return 1;
        }
        if (nav == GrKey_Up || nav == GrKey_Down || nav == GrKey_Home
            || nav == GrKey_End) {
            if (ui->menu_sub && ui->menu_sub_hilite >= 0) {
                menu_move_sub(nav);
            } else {
                menu_move_hilite(nav);
            }
            return 1;
        }
        if (nav == GrKey_Return || nav == '\n' || nav == '\r') {
            if (ui->menu_sub && ui->menu_sub_hilite >= 0) {
                menu_invoke_row(active_submenu(ui), ui->menu_sub_hilite, 1);
            } else if (row_opens_sub(&ui->menus[ui->menu_open], ui->menu_hilite)) {
                menu_focus_sub(ui->menu_hilite);
            } else if (ui->menu_hilite >= 0) {
                menu_invoke_row(&ui->menus[ui->menu_open], ui->menu_hilite, 0);
            }
            return 1;
        }
    }
    /* Tab and Ctrl+I are both key code 0x09. Get Info is only Ctrl+I. */
    if (k == GrKey_Tab && (ev->kbstat & GRKBS_CTRL) == 0) {
        cmd = 0;
    } else {
        cmd =
            (ui->handlers.shortcut_command ? ui->handlers.shortcut_command((int)k) : 0);
    }
    if (cmd != 0) {
        ui_dismiss_popups();
        ui_menu_close();
        if (ui->handlers.command) {
            ui->handlers.command(cmd);
        }
        return 1;
    }
    if ((ev->kbstat & GRKBS_ALT) && !(ev->kbstat & GRKBS_CTRL)) {
        if (ui->menu_open < 0) {
            ui_menu_open(0);
            return 1;
        }
    }
    /* The DOS hook stores Ctrl+[ as 0x01D0 so it is not Escape.
     * When no content handler claims it, it still dismisses like Escape. */
    if (k == 0x01d0) {
        if (ui->menu_open >= 0) {
            ui_menu_close();
            return 1;
        }
        ev->p1 = GrKey_Escape;
    }
    return 0;
}

void
ui_menu_wheel(int mx, int my, int dy)
{
    UiState *ui;
    UiMenu *m;
    int *scroll;
    int old, x, y, w, h, on_sub;

    ui = ui_get();
    if (ui->menu_open < 0 || dy == 0) {
        return;
    }
    on_sub = 0;
    if (ui->menu_sub) {
        ui_menu_submenu_rect(&x, &y, &w, &h);
        if (ui_in_rect(mx, my, x, y, w, h)) {
            on_sub = 1;
        }
    }
    if (on_sub) {
        m = active_submenu(ui);
        scroll = &g_sub_scroll;
    } else {
        m = &ui->menus[ui->menu_open];
        scroll = &g_menu_scroll;
    }
    old = *scroll;
    *scroll += dy * 3 * UI_MENU_ITEM_H;
    clamp_menu_scroll(scroll, m);
    if (*scroll == old) {
        return;
    }
    if (on_sub) {
        inval_submenu();
    } else {
        inval_pulldown(ui->menu_open);
        if (ui->menu_sub) {
            inval_submenu();
        }
    }
}
