#include "apps/editor/provider.h"
#include "host/app_module.h"
#include "shell/window.h"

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
editor_confirm_close(UiWindow *w)
{
    const EditorProviderV1 *provider = app_module_editor();

    return !provider || provider->confirm_close(w);
}

void
editor_dispose(UiWindow *w)
{
    const EditorProviderV1 *provider = app_module_editor();

    if (provider) {
        provider->dispose(w);
    }
}

void
editor_shutdown(void)
{
    const EditorProviderV1 *provider = app_module_editor();

    if (provider) {
        provider->shutdown_windows();
    }
    app_module_collect();
}

int
editor_menu_command(int cmd)
{
    const EditorProviderV1 *provider = app_module_editor();

    return provider && provider->command(cmd);
}

int
editor_can_undo(void)
{
    const EditorProviderV1 *provider = app_module_editor();

    return provider && provider->can_undo();
}

int
editor_can_redo(void)
{
    const EditorProviderV1 *provider = app_module_editor();

    return provider && provider->can_redo();
}

void
editor_toggle_wrap(void)
{
    const EditorProviderV1 *provider = app_module_editor();

    if (provider) {
        provider->toggle_wrap();
    }
}

int
editor_window_state(const UiWindow *w, char *path, int n, unsigned *caret)
{
    const EditorProviderV1 *provider = app_module_editor();

    return provider && provider->window_state(w, path, n, caret);
}

void
editor_restore_caret(UiWindow *w, unsigned caret)
{
    const EditorProviderV1 *provider = app_module_editor();

    if (provider) {
        provider->restore_caret(w, caret);
    }
}

void
editor_retarget_window(UiWindow *w, const char *from, const char *to)
{
    const EditorProviderV1 *provider = app_module_editor();

    if (provider) {
        provider->retarget_window(w, from, to);
    }
}

void
editor_sync_lock(const char *path, int locked)
{
    const EditorProviderV1 *provider = app_module_editor();

    if (provider) {
        provider->sync_lock(path, locked);
    }
}
