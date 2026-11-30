#ifndef FINDER_DESKTOP_MODEL_H
#define FINDER_DESKTOP_MODEL_H
#include "ui/finderui.h"

typedef struct {
    int volume;
    unsigned long connection;
    char path[UI_PATH_N];
    int is_folder, is_trash;
} AppDesktopItem;

/* Metadata is keyed by visual pool slot and owned by the application. */
AppDesktopItem *app_desktop_item(int index);
/* icon must belong to ui_get()->desk. */
AppDesktopItem *app_desktop_data(const UiDeskIcon *icon);
void app_desktop_clear(void);
#endif
