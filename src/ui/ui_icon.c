#include "ui/finderui.h"
#include "ui/damage.h"

void
ui_invalidate_icon_at(int ix, int iy)
{
    int x, y, w, h;

    /* The caption is centered and can be wider than the bitmap. */
    x = ix + UI_ICON / 2 - UI_ICON_GRID_W / 2 - UI_ICON_LABEL_PAD_X;
    y = iy;
    w = UI_ICON_GRID_W + 2 * UI_ICON_LABEL_PAD_X;
    h = UI_ICON + UI_ICON_LABEL_GAP + UI_ICON_LABEL_H;
    ui_invalidate(x, y, w, h);
}

static void
draw_desk_icon(const UiDeskIcon *ic)
{
    int inv, lx;
    UiState *ui;

    ui = ui_get();
    inv = ic->selected;
    if (ui->tracking == UI_TRACK_DRAG_ICON && ui->drop_index >= 0
        && ui->drop_index < ui->ndesk && &ui->desk[ui->drop_index] == ic
        && (ui->drop_kind == UI_DROP_TRASH
            || ui->drop_kind == UI_DROP_VOLUME
            || ui->drop_kind == UI_DROP_DESK_FOLDER)) {
        inv = 1;
    }
    ui_icon_blit(ic->x, ic->y, ic->icon, inv);
    if (ic->readonly) {
        ui_draw_icon_lock_badge(ic->x, ic->y, UI_ICON, inv);
    }
    lx = ic->x + UI_ICON / 2;
    ui_draw_label(lx, ic->y + UI_ICON + UI_ICON_LABEL_GAP, ic->label, inv);
}

void
ui_draw_desktop_in(int x, int y, int w, int h)
{
    UiState *ui;
    int i, y1, y2, ix, iy, iw, ih;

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
        ix = ui->desk[i].x + UI_ICON / 2 - UI_ICON_GRID_W / 2 - UI_ICON_LABEL_PAD_X;
        iy = ui->desk[i].y;
        iw = UI_ICON_GRID_W + 2 * UI_ICON_LABEL_PAD_X;
        ih = UI_ICON + UI_ICON_LABEL_GAP + UI_ICON_LABEL_H;
        if (!ui_damage_overlap(ix, iy, iw, ih, x, y, w, h)) {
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
