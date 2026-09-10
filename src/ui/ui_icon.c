#include "ui/finderui.h"

void
ui_draw_desktop_layer(void)
{
    UiState *ui;
    int i, lx;
    ui = ui_get();
    ui_fill_desktop(0, UI_MENUBAR_H, UI_SCREEN_W - 1, UI_SCREEN_H - 1);
    for (i = 0; i < ui->ndesk; i++) {
        ui_icon_blit(ui->desk[i].x, ui->desk[i].y, ui->desk[i].icon,
                     ui->desk[i].selected);
        lx = ui->desk[i].x + UI_ICON / 2;
        ui_draw_label(lx, ui->desk[i].y + UI_ICON + 2, ui->desk[i].label,
                      ui->desk[i].selected);
    }
}
