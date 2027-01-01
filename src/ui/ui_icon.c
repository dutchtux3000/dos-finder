#include "ui/finderui.h"
#include "ui/damage.h"

void
ui_invalidate_icon_at(int ix, int iy, const char *label, int screen_w)
{
    int x, y, w, h;

    ui_icon_bounds(ix, iy, label, screen_w, &x, &y, &w, &h);
    ui_invalidate(x, y, w, h);
}

static void
draw_desk_icon(const UiDeskIcon *ic)
{
    int inv, lx, ly;
    UiBox box;
    UiState *ui;

    ui = ui_get();
    inv = ic->selected;
    if (ui->tracking == UI_TRACK_DRAG_ICON && ui->drop_desk >= 0
        && ui->drop_desk < ui->ndesk && &ui->desk[ui->drop_desk] == ic) {
        inv = 1;
    }
    ui_icon_draw(ic->x, ic->y, ic->icon, ICON_SIZE, inv, ic->dithered);
    if (ic->badge.draw && ic->badge.w <= UI_ICON && ic->badge.h <= UI_ICON) {
        ic->badge.draw(ic->x + UI_ICON - ic->badge.w, ic->y + UI_ICON - ic->badge.h,
                       inv);
    }
    lx = ic->x + UI_ICON / 2;
    ly = ic->y + UI_ICON + UI_ICON_LABEL_GAP;
    /* Keep the caption on the screen. Folder windows do not do this. */
    lx += ui_screen_label_box(lx, ly, ic->label, UI_SCREEN_W, &box);
    ui_draw_label(lx, ly, ic->label, inv);
}

void
ui_draw_desktop_in(int x, int y, int w, int h)
{
    UiState *ui;
    int i, y1, y2, bx, by, bw, bh;

    ui = ui_get();
    y2 = y + h - 1;
    y1 = y;
    if (y1 < UI_MENUBAR_H) {
        y1 = UI_MENUBAR_H;
    }
    if (y1 <= y2) {
        ui_fill_desktop(x, y1, x + w - 1, y2);
    }
    for (i = 0; i < ui->ndesk; i++) {
        ui_icon_bounds(ui->desk[i].x, ui->desk[i].y, ui->desk[i].label, UI_SCREEN_W,
                       &bx, &by, &bw, &bh);
        if (!ui_damage_overlap(bx, by, bw, bh, x, y, w, h)) {
            continue;
        }
        draw_desk_icon(&ui->desk[i]);
    }
}

void
ui_draw_desktop_layer(void)
{
    ui_draw_desktop_in(0, 0, UI_SCREEN_W, UI_SCREEN_H);
}
