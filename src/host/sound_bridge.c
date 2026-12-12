#include "apps/sound/provider.h"
#include "apps/sound/soundset.h"
#include "host/app_module.h"
#include "shell/prefs.h"
#include "ui/finderui.h"

int
sound_open_path(const char *path)
{
    const SoundProviderV1 *provider;
    int entered, slot;

    if (!path || !path[0]) return -1;
    entered = app_module_enter_linked("SOUND.APP", "Sound Player");
    if (entered < 0) return -1;
    provider = app_module_sound();
    slot = provider ? provider->open_path(path) : -1;
    app_module_leave_linked(entered);
    return slot;
}

int
sound_is_playing(void)
{
    const SoundProviderV1 *provider = app_module_sound();

    return provider && provider->is_playing();
}

int
sound_front_is(void)
{
    const SoundProviderV1 *provider = app_module_sound();

    return provider && provider->front_is();
}

void
sound_tick(void)
{
    const SoundProviderV1 *provider = app_module_sound();

    if (provider) {
        provider->tick_focus();
    }
}

void
sound_press_play(void)
{
    const SoundProviderV1 *provider = app_module_sound();

    if (provider) {
        provider->press_play();
    }
}

void
sound_press_stop(void)
{
    const SoundProviderV1 *provider = app_module_sound();

    if (provider) {
        provider->press_stop();
    }
}

/* The player image cannot save settings. Commit here, then let the
 * loaded player apply the out-of-focus pause. */
void
sound_toggle_background(void)
{
    const SoundProviderV1 *provider;
    FinderPrefs pref;

    prefs_get(&pref);
    if (sound_soundbg_commit(pref.soundbg ? 0 : 1) != 0) {
        ui_error("Cannot save Continue playing out of focus.");
        return;
    }
    provider = app_module_sound();
    if (provider) {
        provider->tick_focus();
    }
}

void
sound_open_another(void)
{
    const SoundProviderV1 *provider = app_module_sound();

    if (provider) {
        provider->open_another();
    }
}

void
sound_show_info(void)
{
    const SoundProviderV1 *provider = app_module_sound();

    if (provider) {
        provider->show_info();
    }
}

void
sound_shutdown(void)
{
    const SoundProviderV1 *provider = app_module_sound();

    if (provider) {
        provider->shutdown_windows();
    }
    app_module_collect();
}
