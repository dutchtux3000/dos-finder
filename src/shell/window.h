#ifndef FINDER_APP_WINDOW_H
#define FINDER_APP_WINDOW_H

#include "fs/fs.h"
#include "ui/finderui.h"
#include "shell/types.h"

enum {
    UI_WK_DESKTOP = 0,
    UI_WK_FOLDER,
    UI_WK_DOCUMENT,
    UI_WK_DIALOG,
    UI_WK_PICTURE,
    /* Read-only scrolling text. Not an editor document. */
    UI_WK_TEXT
};
enum {
    UI_DROP_NONE = 0,
    UI_DROP_VOLUME,
    UI_DROP_DESK_FOLDER,
    UI_DROP_FOLDER_WIN,
    UI_DROP_FOLDER_ICON,
    UI_DROP_TRASH,
    UI_DROP_DESKTOP
};
#define APP_MAX_FOLDER_WINDOWS FS_MAX_MODELS

/* Finder window defaults and limits, shared by its installer and gallery. */
int app_window_create(UiWindowKind kind, const char *title, int x, int y, int w, int h);
/* F1 in a Trash root uses the Trash topic. Other folders stay unset. */
void app_folder_help_tag(UiWindow *w);
#endif
