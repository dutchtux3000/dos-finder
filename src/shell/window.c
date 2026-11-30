#include "shell/window.h"

int
app_window_create(UiWindowKind kind, const char *title,
                    int x, int y, int width, int height)
{
    UiState *ui;
    UiWindow *w;
    int idx, i, slot;

    ui = ui_get();
    slot = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) {
            slot = 1;
            break;
        }
    }
    if (!slot
        || (kind == UI_WK_FOLDER
            && ui_count_kind(kind) >= APP_MAX_FOLDER_WINDOWS)) {
        ui_zoom_cancel();
        ui_error("Too many windows to open.");
        return -1;
    }
    ui_zoom_open(x, y, width, height);
    idx = ui_window_create(kind, title, x, y, width, height);
    if (idx < 0) {
        ui_zoom_store(NULL);
        ui_error("Too many windows to open.");
        return -1;
    }
    w = &ui_get()->windows[idx];
    ui_zoom_store(w);
    w->has_scroll = kind != UI_WK_DIALOG;
    w->has_grow = kind != UI_WK_DIALOG;
    w->has_zoom = kind != UI_WK_DIALOG;
    w->has_info = kind == UI_WK_FOLDER;
    w->wheel_step_x = kind == UI_WK_FOLDER ? UI_ICON_GRID_W : 48;
    w->wheel_step_y = kind == UI_WK_FOLDER ? UI_ICON_GRID_H : 48;
    w->content_cursor = (kind == UI_WK_DOCUMENT || kind == UI_WK_TEXT)
        ? UI_CUR_IBEAM : UI_CUR_NORMAL;
    return idx;
}
