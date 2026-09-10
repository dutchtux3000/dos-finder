#include <string.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "fs/fs.h"

static void
add_icon(int x, int y, const UiIcon *ic, const char *label,
         int vol, int folder, int trash, const char *path)
{
    UiState *ui;
    UiDeskIcon *d;
    ui = ui_get();
    if (ui->ndesk >= UI_MAX_DESK_ICONS) {
        return;
    }
    d = &ui->desk[ui->ndesk++];
    memset(d, 0, sizeof(*d));
    d->x = x;
    d->y = y;
    d->icon = ic;
    strncpy(d->label, label, 31);
    d->volume = vol;
    d->is_folder = folder;
    d->is_trash = trash;
    if (path) {
        strncpy(d->path, path, UI_PATH_N - 1);
    }
}

void
desktop_init(void)
{
    int x, y, gap, cell;
    const Volume *vd;

    x = UI_SCREEN_W - UI_DESK_RIGHT - UI_ICON;
    y = UI_MENUBAR_H + 8;
    gap = UI_DESK_GAP;
    cell = UI_ICON + UI_ICON_LABEL_H + gap;

    add_icon(x, y, icon_folder_tools(), "System Tools", 0, 1, 0, "C:/SYSTOOLS");
    y += cell;
    add_icon(x, y, icon_document(), "Welcome!", 0, 0, 0, "C:/WELCOME.TXT");
    y += cell;
    add_icon(x, y, icon_disk(), "Infinite HD", 'C', 1, 0, "C:/");
    vd = fs_volume_letter('D');
    if (vd) {
        y += cell;
        add_icon(x, y, icon_disk(), "Saved HD", 'D', 1, 0, "D:/");
    }

    y = UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4;
    add_icon(x, y, icon_trash(), "Trash", 0, 0, 1, NULL);
}
