#include "app/window.h"

int
app_window_create(UiWindowKind kind, const char *title,
                    int x, int y, int width, int height)
{
    UiWindow *w;
    int idx;

    if (kind == UI_WK_FOLDER && ui_count_kind(kind) >= APP_MAX_FOLDER_WINDOWS) {
        ui_error("Too many windows to open.");
        return -1;
    }
    idx = ui_window_create(kind, title, x, y, width, height);
    if (idx < 0) {
        ui_error("Too many windows to open.");
        return -1;
    }
    w = &ui_get()->windows[idx];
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
