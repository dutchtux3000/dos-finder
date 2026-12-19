#include "apps/cd/provider.h"
#include "host/app_module.h"

const CdProviderV1 *
app_module_cd(void)
{
    return app_module_native_interface("CDPLAYER.APP", "CdProviderV1",
                                       sizeof(CdProviderV1));
}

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
cdplay_track_count(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->track_count() : 0;
}

int
cdplay_track_selected(void)
{
    const CdProviderV1 *provider = app_module_cd();

    return provider ? provider->track_selected() : -1;
}
