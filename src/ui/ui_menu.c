#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "app/menus.h"
#include "app/app.h"
#include "platform/plat.h"

static void
draw_item_shortcut(const UiMenuItem *it, int x, int w, int iy, GrColor fg, GrColor bg)
{
    int hx;
    char s[2];

    if (it->shortcut_letter) {
        hx = x + w - 18;
        ui_draw_cmd_glyph(hx, iy + 4);
        s[0] = it->shortcut_letter;
        s[1] = '\0';
        ui_text(hx + 8, iy + 1, s, fg, bg);
        return;
    }
    if (it->shortcut == GrKey_Delete) {
        hx = x + w - 8 - ui_text_width("Del");
        ui_text(hx, iy + 1, "Del", fg, bg);
    }
}

static int
title_x(int idx)
{
    UiState *ui;
    int i, x;
    ui = ui_get();
    x = UI_MENU_PAD_X;
    for (i = 0; i < idx && i < ui->nmenus; i++) {
        if (ui->menus[i].apple) {
            x += ui_df_glyph_w() + UI_MENU_TITLE_GAP;
        } else {
            x += ui_text_width(ui->menus[i].title) + UI_MENU_TITLE_GAP;
        }
    }
    return x;
}

static int
title_w(const UiMenu *m)
{
    if (m->apple) {
        return ui_df_glyph_w();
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
    int i, w, tw, sw;
    w = UI_MENU_MIN_W;
    for (i = 0; i < m->nitems; i++) {
        if (m->items[i].separator) {
            continue;
        }
        tw = ui_text_width(m->items[i].label) + 16;
        sw = 0;
        if (m->items[i].shortcut_letter) {
            sw = UI_CMDGLYPH_W + 10;
        } else if (m->items[i].shortcut == GrKey_Delete) {
            sw = ui_text_width("Del") + 8;
        }
        if (tw + sw + 16 > w) {
            w = tw + sw + 16;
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
        if (ui->menus[i].apple) {
            ui_draw_df_glyph(x, 4, invert);
        } else {
            ui_text(x, 3, ui->menus[i].title,
                    invert ? GrWhite() : GrBlack(),
                    invert ? GrBlack() : GrWhite());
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
            ui_text(x + 8, iy + 1, m->items[i].label, GrWhite(), GrBlack());
            draw_item_shortcut(&m->items[i], x, w, iy, GrWhite(), GrBlack());
        } else if (m->items[i].disabled) {
            ui_draw_disabled_text(x + 8, iy + 1, m->items[i].label);
        } else {
            ui_text(x + 8, iy + 1, m->items[i].label, GrBlack(), GrWhite());
            draw_item_shortcut(&m->items[i], x, w, iy, GrBlack(), GrWhite());
        }
        if (app_view_checked(m->items[i].command)) {
            GrColor ck;
            ck = (ui->menu_hilite == i && !m->items[i].disabled) ? GrWhite() : GrBlack();
            GrLine(x + 3, iy + 8, x + 5, iy + 11, ck);
            GrLine(x + 5, iy + 11, x + 9, iy + 4, ck);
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

void
ui_menu_open(int idx)
{
    UiState *ui;
    ui = ui_get();
    if (idx < 0 || idx >= ui->nmenus) {
        return;
    }
    ui->menu_open = idx;
    ui->menu_hilite = -1;
    ui_mark_dirty();
}

void
ui_menu_close(void)
{
    UiState *ui;
    ui = ui_get();
    ui->menu_open = -1;
    ui->menu_hilite = -1;
    menu_untrack();
    ui_mark_dirty();
}

void
ui_menu_press(int mx, int my)
{
    UiState *ui;
    int idx;

    ui = ui_get();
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
        ui->menu_hilite = item_at(mx, my);
        ui->tracking = UI_TRACK_MENU;
        ui_mark_dirty();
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
        ui->menu_hilite = hit;
        ui_mark_dirty();
    }
}

void
ui_menu_release(int mx, int my)
{
    UiState *ui;
    UiMenu *m;
    int hit, x, y, w, h;

    ui = ui_get();
    if (ui->menu_open < 0) {
        return;
    }
    hit = item_at(mx, my);
    if (hit >= 0) {
        m = &ui->menus[ui->menu_open];
        if (m->items[hit].disabled || m->items[hit].separator) {
            plat_beep();
            ui_menu_close();
        } else {
            int cmd = m->items[hit].command;
            ui_menu_close();
            menus_handle_command(cmd);
        }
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
    long k;
    int cmd;
    ui = ui_get();
    k = ev->p1;
    if (k == GrKey_Escape || k == 27) {
        if (ui->menu_open >= 0) {
            ui_menu_close();
            return 1;
        }
        return 0;
    }
    if (k == GrKey_Left && ui->menu_open >= 0) {
        ui_menu_open((ui->menu_open + ui->nmenus - 1) % ui->nmenus);
        return 1;
    }
    if (k == GrKey_Right && ui->menu_open >= 0) {
        ui_menu_open((ui->menu_open + 1) % ui->nmenus);
        return 1;
    }
    cmd = menus_shortcut_command((int)k);
    if (cmd != CMD_NONE) {
        ui_menu_close();
        menus_handle_command(cmd);
        return 1;
    }
    if ((ev->kbstat & GRKBS_ALT) && !(ev->kbstat & GRKBS_CTRL)) {
        if (ui->menu_open < 0) {
            ui_menu_open(0);
            return 1;
        }
    }
    return 0;
}
