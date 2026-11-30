#include <string.h>
#include "shell/desktop_model.h"

static AppDesktopItem g_items[UI_MAX_DESK_ICONS];

AppDesktopItem *
app_desktop_item(int index)
{
    return &g_items[index];
}

AppDesktopItem *
app_desktop_data(const UiDeskIcon *icon)
{
    return app_desktop_item((int)(icon - ui_get()->desk));
}

void
app_desktop_clear(void)
{
    memset(g_items, 0, sizeof(g_items));
}
