#include "apps/sound/provider.h"
#include "host/app_module.h"

const SoundProviderV1 *
app_module_sound(void)
{
    return app_module_native_interface("SOUND.APP", "SoundProviderV1",
                                       sizeof(SoundProviderV1));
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
