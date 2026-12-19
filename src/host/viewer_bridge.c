#include "apps/viewer/viewer.h"
#include "host/assoc.h"
#include "host/app_module.h"
#include "shell/app.h"

int
viewer_open(const char *path)
{
    return finder_open_app(path, VIEWER_APP_ID, 0);
}

UiWindow *
viewer_front(void)
{
    int slot = ui_window_front();

    return slot >= 0 && app_module_front_is(VIEWER_APP_ID) ? &ui_get()->windows[slot]
                                                           : NULL;
}

void
viewer_launch(void)
{
    char path[FS_PATH_N];
    unsigned long size;

    if (assoc_viewer_available() && app_selected_file(path, sizeof(path), &size)) {
        finder_open_app_sized(path, VIEWER_APP_ID, size, 0);
    }
}
