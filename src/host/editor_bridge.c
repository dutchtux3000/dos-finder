#include "apps/editor/provider.h"
#include "host/app_module.h"
#include "shell/window.h"

const EditorProviderV1 *
app_module_editor(void)
{
    return app_module_native_interface("EDITOR.APP", "EditorProviderV1",
                                       sizeof(EditorProviderV1));
}

static int
open_editor(const char *path, const char *name)
{
    const EditorProviderV1 *provider;
    int entered, slot;

    entered = app_module_enter_linked("EDITOR.APP", "Text Editor");
    if (entered < 0) return -1;
    provider = app_module_editor();
    if (provider == NULL) {
        slot = -1;
    } else if (name != NULL) {
        slot = provider->open_copy(path, name);
    } else if (path != NULL) {
        slot = provider->open_file(path);
    } else {
        slot = provider->new_untitled();
    }
    app_module_leave_linked(entered);
    return slot;
}

int
editor_open_file(const char *path)
{
    return path && path[0] ? open_editor(path, NULL) : -1;
}

int
editor_open_copy(const char *path, const char *name)
{
    return path && path[0] ? open_editor(path, name) : -1;
}

int
editor_new_untitled(void)
{
    return open_editor(NULL, NULL);
}

int
editor_front_is_doc(void)
{
    int slot = ui_window_front();

    return slot >= 0 && ui_get()->windows[slot].kind == UI_WK_DOCUMENT
           && ui_get()->windows[slot].model != NULL;
}

int
editor_window_state(const UiWindow *w, char *path, int n, unsigned *caret)
{
    const EditorProviderV1 *provider = app_module_editor();

    return provider && provider->window_state(w, path, n, caret);
}

void
editor_sync_lock(const char *path, int locked)
{
    const EditorProviderV1 *provider = app_module_editor();

    if (provider) {
        provider->sync_lock(path, locked);
    }
}
