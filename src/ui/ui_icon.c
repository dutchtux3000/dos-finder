#include "ui/finderui.h"

void
ui_draw_desktop_layer(void)
{
    UiState *ui;
    int i, lx;
    ui = ui_get();
    ui_fill_desktop(0, UI_MENUBAR_H, UI_SCREEN_W - 1, UI_SCREEN_H - 1);
    for (i = 0; i < ui->ndesk; i++) {
        {
            int inv;
            inv = ui->desk[i].selected;
            if (ui->tracking == UI_TRACK_DRAG_ICON && ui->drop_index == i
                && (ui->drop_kind == UI_DROP_TRASH
                    || ui->drop_kind == UI_DROP_VOLUME
                    || ui->drop_kind == UI_DROP_DESK_FOLDER)) {
                inv = 1;
            }
            ui_icon_blit(ui->desk[i].x, ui->desk[i].y, ui->desk[i].icon, inv);
            lx = ui->desk[i].x + UI_ICON / 2;
            ui_draw_label(lx, ui->desk[i].y + UI_ICON + UI_ICON_LABEL_GAP,
                          ui->desk[i].label, inv);
        }
    }
}
