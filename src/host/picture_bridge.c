#include "apps/picture/provider.h"
#include "host/app_module.h"
#include "shell/window.h"
#include "ui/finderui.h"

int
picture_open_path(const char *logical)
{
    const PictureProviderV1 *provider;
    int entered, slot;

    entered = app_module_enter_linked("PICTURE.APP", "Picture Viewer");
    if (entered < 0) return -1;
    provider = app_module_picture();
    slot = provider ? provider->open_path(logical) : -1;
    app_module_leave_linked(entered);
    return slot;
}

int
picture_replace_path(UiWindow *w, const char *path)
{
    const PictureProviderV1 *provider = app_module_picture();

    return provider && provider->replace_path(w, path);
}

void
picture_shutdown(void)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->shutdown_windows();
    }
    app_module_collect();
}

int
picture_front_is(void)
{
    int front = ui_window_front();

    return front >= 0 && ui_get()->windows[front].kind == UI_WK_PICTURE
           && ui_get()->windows[front].model != NULL;
}

int
picture_window_state(const UiWindow *w, char *path, int n, int *scale)
{
    const PictureProviderV1 *provider = app_module_picture();

    return provider && provider->window_state(w, path, n, scale);
}

int
picture_cached_info(const char *path, PicInfo *info)
{
    const PictureProviderV1 *provider = app_module_picture();

    return provider && provider->cached_info(path, info);
}

void
picture_retarget(const char *from, const char *to)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->retarget(from, to);
    }
}

int
picture_zoom_matches(int mode)
{
    const PictureProviderV1 *provider = app_module_picture();

    return provider && provider->zoom_matches(mode);
}

int
picture_slideshow_running(void)
{
    const PictureProviderV1 *provider = app_module_picture();

    return provider && provider->slideshow_running();
}

void
picture_sync_palette(void)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->sync_palette();
    }
}

void
picture_set_zoom(int value)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->set_zoom(value);
    }
}

void
picture_open_another(void)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->open_another();
    }
}

void
picture_step(int value)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->step(value);
    }
}

void
picture_slideshow_set(int value)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->slideshow_set(value);
    }
}

void
picture_rotate(int value)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->rotate(value);
    }
}

void
picture_show_info(void)
{
    const PictureProviderV1 *provider = app_module_picture();

    if (provider) {
        provider->show_info();
    }
}
