#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/plat.h"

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

static int
title_x(int idx)
{
    UiState *ui;
    int i, x;
    ui = ui_get();
    x = UI_MENU_PAD_X;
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
pulldown_width(const UiMenu *m)
{
    int i, w, need, left, sw;
    char s[16];
    left = item_label_x(0);
    w = UI_MENU_MIN_W;
    for (i = 0; i < m->nitems; i++) {
        if (m->items[i].separator) {
            continue;
        }
        format_shortcut(&m->items[i], s, (int)sizeof(s));
        sw = 16;
        if (s[0] != '\0') {
            sw = 16 + ui_text_width(s) + MENU_SHORTCUT_R;
        }
        need = left + ui_text_width(m->items[i].label) + sw;
        if (need > w) {
            w = need;
        }
    }
    return w;
}

static int
pulldown_height(const UiMenu *m)
{
    int i, h;
    h = 4;
    for (i = 0; i < m->nitems; i++) {
        h += m->items[i].separator ? UI_MENU_SEP_H : UI_MENU_ITEM_H;
    }
    return h + 2;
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
    *h = pulldown_height(&ui->menus[idx]);
}

void
ui_draw_menubar(void)
{
    UiState *ui;
    int i, x, w, invert;
    ui = ui_get();
    ui_fill_white(0, 0, UI_SCREEN_W - 1, UI_MENUBAR_H - 1);
    GrLine(0, UI_MENUBAR_H - 1, UI_SCREEN_W - 1, UI_MENUBAR_H - 1, GrBlack());
    for (i = 0; i < ui->nmenus; i++) {
        x = title_x(i);
        w = title_w(&ui->menus[i]);
        invert = (ui->menu_open == i);
        if (invert) {
            GrFilledBox(x - UI_MENU_HILITE_PAD, 1,
                        x + w + UI_MENU_HILITE_PAD - 1, UI_MENUBAR_H - 2, GrBlack());
        }
        if (ui->menus[i].glyph.draw) {
            ui->menus[i].glyph.draw(x, (UI_MENUBAR_H - ui->menus[i].glyph.h) / 2, invert);
        } else {
            ui_text(x, 3, ui->menus[i].title,
                    invert ? GrWhite() : GrBlack(),
                    invert ? GrBlack() : GrWhite());
        }
    }
    ui_clock_paint();
}

static int
clock_format(char *buf, int n)
{
    int year, mon, day, hour, min, sec, hund;

    if (buf == NULL || n < 20) {
        return 0;
    }
    if (plat_local_now(&year, &mon, &day, &hour, &min, &sec, &hund) != 0) {
        return 0;
    }
    (void)hund;
    if (g_clock_date) {
        ui_format_date(buf, n, year, mon, day);
    } else {
        ui_format_time(buf, n, hour, min, sec, g_clock_seconds);
    }
    return 1;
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

    if (!clock_format(buf, (int)sizeof(buf))) {
        if (g_clock_shown[0] != '\0') {
            paint_clock(g_clock_shown);
        }
        return;
    }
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
    int year, mon, day, hour, min, sec, hund;
    long now, remain;

    now = GrMsecTime();
    if (plat_local_now(&year, &mon, &day, &hour, &min, &sec, &hund) != 0) {
        return ui_redraw_debug_wake(ui_keyboard_wake_ms(now + 1000));
    }
    (void)year;
    (void)mon;
    (void)day;
    (void)hour;
    (void)min;
    if (sec < 0) {
        sec = 0;
    }
    if (sec > 59) {
        sec = 59;
    }
    if (hund < 0) {
        hund = 0;
    }
    if (hund > 99) {
        hund = 99;
    }
    /* Date mode changes at midnight, so a minute wake is enough even
     * when the seconds preference is on. */
    if (g_clock_seconds && !g_clock_date) {
        remain = (long)(100 - hund) * 10;
    } else {
        remain = (long)(59 - sec) * 1000 + (long)(100 - hund) * 10;
    }
    if (remain < 20) {
        remain = 20;
    }
    if (remain > 60000) {
        remain = 60000;
    }
    return ui_redraw_debug_wake(ui_keyboard_wake_ms(now + remain));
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
    if (!clock_format(buf, (int)sizeof(buf))) {
        return;
    }
    if (strcmp(buf, g_clock_shown) == 0) {
        return;
    }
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
    GrBitBlt(GrScreenContext(), x1, y1,
             ui->back, x1, y1, x2, y2, GrWRITE);
    GrMouseUnBlock(mb);
    if (cover) {
        ui_outline_resume();
    }
    ui_redraw_debug_show();
}

void
ui_clock_set_seconds(int on)
{
    on = on ? 1 : 0;
    if (g_clock_seconds == on) {
        return;
    }
    g_clock_seconds = on;
    /* Drop or add :SS in the menu bar without waiting for a full frame.
     * While the date is showing the text does not change; the next time
     * view picks up the new width. */
    ui_clock_refresh();
}

static void
clock_toggle(void)
{
    g_clock_date = g_clock_date ? 0 : 1;
    ui_clock_refresh();
}

void
ui_wait_event(GrEvent *ev, long until_ms)
{
    if (ev == NULL) {
        return;
    }
    for (;;) {
        GrEventRead(ev);
        if (ev->type != GREV_NULL) {
            ui_keyboard_tick();
            return;
        }
        if ((long)(GrMsecTime() - until_ms) >= 0) {
            ui_keyboard_tick();
            return;
        }
    }
}

void
ui_draw_pulldown(void)
{
    UiState *ui;
    UiMenu *m;
    int x, y, w, h, i, iy, itemh;

    ui = ui_get();
    if (ui->menu_open < 0 || ui->menu_open >= ui->nmenus) {
        return;
    }
    m = &ui->menus[ui->menu_open];
    ui_menu_pulldown_rect(ui->menu_open, &x, &y, &w, &h);
    ui_drop_shadow(x, y, w, h);
    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());

    iy = y + 2;
    for (i = 0; i < m->nitems; i++) {
        if (m->items[i].separator) {
            GrLine(x + 4, iy + UI_MENU_SEP_H / 2, x + w - 5, iy + UI_MENU_SEP_H / 2, GrBlack());
            iy += UI_MENU_SEP_H;
            continue;
        }
        itemh = UI_MENU_ITEM_H;
        if (ui->menu_hilite == i && !m->items[i].disabled) {
            GrFilledBox(x + 1, iy, x + w - 2, iy + itemh - 1, GrBlack());
            ui_text(item_label_x(x), iy + 1, m->items[i].label, GrWhite(), GrBlack());
            draw_item_shortcut(&m->items[i], x, w, iy, 1);
        } else if (m->items[i].disabled) {
            ui_draw_disabled_text(item_label_x(x), iy + 1, m->items[i].label);
        } else {
            ui_text(item_label_x(x), iy + 1, m->items[i].label, GrBlack(), GrWhite());
            draw_item_shortcut(&m->items[i], x, w, iy, 0);
        }
        if (ui->handlers.command_checked
            && ui->handlers.command_checked(m->items[i].command)) {
            int gh, invert;
            gh = ui_check_glyph_h();
            invert = (ui->menu_hilite == i && !m->items[i].disabled);
            ui_draw_check_glyph(x + 2, iy + (UI_MENU_ITEM_H - gh) / 2, invert);
        }
        iy += itemh;
    }
}

static int
item_at(int mx, int my)
{
    UiState *ui;
    UiMenu *m;
    int x, y, w, h, i, iy;

    ui = ui_get();
    if (ui->menu_open < 0) {
        return -1;
    }
    m = &ui->menus[ui->menu_open];
    ui_menu_pulldown_rect(ui->menu_open, &x, &y, &w, &h);
    if (!ui_in_rect(mx, my, x, y, w, h)) {
        return -1;
    }
    iy = y + 2;
    for (i = 0; i < m->nitems; i++) {
        if (m->items[i].separator) {
            if (my >= iy && my < iy + UI_MENU_SEP_H) {
                return i;
            }
            iy += UI_MENU_SEP_H;
            continue;
        }
        if (my >= iy && my < iy + UI_MENU_ITEM_H) {
            return i;
        }
        iy += UI_MENU_ITEM_H;
    }
    return -1;
}

static void
menu_untrack(void)
{
    UiState *ui;
    ui = ui_get();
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
    ui_invalidate(x - UI_MENU_HILITE_PAD, 0,
                  w + 2 * UI_MENU_HILITE_PAD, UI_MENUBAR_H);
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
inval_item(int item)
{
    UiState *ui;
    UiMenu *m;
    int x, y, w, h, i, iy;

    ui = ui_get();
    if (item < 0 || ui->menu_open < 0 || ui->menu_open >= ui->nmenus) {
        return;
    }
    m = &ui->menus[ui->menu_open];
    if (item >= m->nitems) {
        return;
    }
    ui_menu_pulldown_rect(ui->menu_open, &x, &y, &w, &h);
    iy = y + 2;
    for (i = 0; i < m->nitems; i++) {
        if (m->items[i].separator) {
            iy += UI_MENU_SEP_H;
            continue;
        }
        if (i == item) {
            ui_invalidate(x, iy, w, UI_MENU_ITEM_H);
            return;
        }
        iy += UI_MENU_ITEM_H;
    }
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
        inval_title(prev);
        inval_pulldown(prev);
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
    if (prev >= 0) {
        inval_title(prev);
        inval_pulldown(prev);
    }
    ui->menu_open = -1;
    ui->menu_hilite = -1;
    menu_untrack();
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
        int prev;
        prev = ui->menu_hilite;
        ui->menu_hilite = item_at(mx, my);
        ui->tracking = UI_TRACK_MENU;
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
    int idx, hit;
    ui = ui_get();
    if (ui->menu_open < 0) {
        return;
    }
    idx = ui_menu_hit_title(mx, my);
    if (idx >= 0 && idx != ui->menu_open) {
        ui_menu_open(idx);
        return;
    }
    hit = item_at(mx, my);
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
menu_end_item(const UiMenu *m, int last)
{
    int i;

    if (m == NULL) {
        return -1;
    }
    if (last) {
        for (i = m->nitems - 1; i >= 0; i--) {
            if (item_can_run(&m->items[i])) {
                return i;
            }
        }
        return -1;
    }
    for (i = 0; i < m->nitems; i++) {
        if (item_can_run(&m->items[i])) {
            return i;
        }
    }
    return -1;
}

/* Next runnable row. dir is +1 (down) or -1 (up). A from outside the
 * menu starts at the first (down) or the last (up). -1 means that
 * direction has no further row, so the highlight stays put. */
static int
menu_step_item(const UiMenu *m, int from, int dir)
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
        if (item_can_run(&m->items[i])) {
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
    int prev;

    ui = ui_get();
    if (item == ui->menu_hilite) {
        return;
    }
    prev = ui->menu_hilite;
    ui->menu_hilite = item;
    inval_item(prev);
    inval_item(item);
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
    int left, slice;

    left = BLINK_PHASE_MS;
    while (left > 0) {
        ui_idle_tick();
        slice = left > BLINK_SLICE_MS ? BLINK_SLICE_MS : left;
        GrSleep(slice);
        left -= slice;
    }
    ui_idle_tick();
}

static int g_blink_item;

static void
menu_blink_paint(int inverted, void *ctx)
{
    UiState *ui;

    (void)ctx;
    ui = ui_get();
    ui->menu_hilite = inverted ? g_blink_item : -1;
    inval_item(g_blink_item);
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

/* Blink, close, then run the command. A disabled row beeps and closes,
 * the same as releasing the mouse on that row. */
static void
menu_invoke(int hit)
{
    UiState *ui;
    UiMenu *m;
    int cmd;

    ui = ui_get();
    if (ui->menu_open < 0 || ui->menu_open >= ui->nmenus || hit < 0) {
        return;
    }
    m = &ui->menus[ui->menu_open];
    if (hit >= m->nitems) {
        return;
    }
    if (m->items[hit].separator) {
        ui_menu_close();
        return;
    }
    if (m->items[hit].disabled) {
        plat_beep();
        ui_menu_close();
        return;
    }
    cmd = m->items[hit].command;
    g_blink_item = hit;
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
    hit = item_at(mx, my);
    if (hit >= 0) {
        menu_invoke(hit);
        return;
    }
    /* Click (or release) on the title or inside the pulldown keeps the
     * menu open. Drag-release on an item still selects, above. */
    if (ui_menu_hit_title(mx, my) >= 0) {
        menu_untrack();
        return;
    }
    ui_menu_pulldown_rect(ui->menu_open, &x, &y, &w, &h);
    if (ui_in_rect(mx, my, x, y, w, h)) {
        menu_untrack();
        return;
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
            cmd = (ui->handlers.shortcut_command
                ? ui->handlers.shortcut_command((int)k) : 0);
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
            ui_menu_open((ui->menu_open + ui->nmenus - 1) % ui->nmenus);
            return 1;
        }
        if (nav == GrKey_Right) {
            ui_menu_open((ui->menu_open + 1) % ui->nmenus);
            return 1;
        }
        if (nav == GrKey_Up || nav == GrKey_Down
            || nav == GrKey_Home || nav == GrKey_End) {
            menu_move_hilite(nav);
            return 1;
        }
        if (nav == GrKey_Return || nav == '\n' || nav == '\r') {
            if (ui->menu_hilite >= 0) {
                menu_invoke(ui->menu_hilite);
            }
            return 1;
        }
    }
    /* Tab and Ctrl+I are both key code 0x09. Get Info is only Ctrl+I. */
    if (k == GrKey_Tab && (ev->kbstat & GRKBS_CTRL) == 0) {
        cmd = 0;
    } else {
        cmd = (ui->handlers.shortcut_command
                ? ui->handlers.shortcut_command((int)k) : 0);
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
