#include "apps/cd/provider.h"
#include "host/app_module.h"

int
cdplay_open_track(int letter, int number)
{
    const CdProviderV1 *provider;
    int entered, slot;

    entered = app_module_enter_linked("CDPLAYER.APP", "CD-Player");
    if (entered < 0) return -1;
    provider = app_module_cd();
    slot = provider ? provider->open_track(letter, number) : -1;
    app_module_leave_linked(entered);
    return slot;
}

int
cdplay_drive(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->drive() : 0;
}

void
cdplay_shutdown(void)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->shutdown();
    }
    app_module_collect();
}

int
cdplay_front_is(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->front_is() : 0;
}

int
cdplay_is_playing(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->is_playing() : 0;
}

int
cdplay_can_play(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->can_play() : 0;
}

int
cdplay_can_prev(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->can_prev() : 0;
}

int
cdplay_can_next(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->can_next() : 0;
}

void
cdplay_press_play(void)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->press_play();
    }
}

void
cdplay_press_stop(void)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->press_stop();
    }
}

void
cdplay_press_prev(void)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->press_prev();
    }
}

void
cdplay_press_next(void)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->press_next();
    }
}

int
cdplay_drive_count(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->drive_count() : 0;
}

void
cdplay_refresh_drives(void)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->refresh_drives();
    }
}

const char *
cdplay_drive_label(int index)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->drive_label(index) : "";
}

int
cdplay_drive_selected(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->drive_selected() : -1;
}

int
cdplay_track_count(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->track_count() : 0;
}

const char *
cdplay_track_label(int index)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->track_label(index) : "";
}

int
cdplay_track_selected(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->track_selected() : -1;
}

void
cdplay_choose_drive(int index)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->choose_drive(index);
    }
}

void
cdplay_choose_track(int index)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->choose_track(index);
    }
}

void
cdplay_show_info(void)
{
    const CdProviderV1 *provider = app_module_cd();

    if (provider) {
        provider->show_info();
    }
}
