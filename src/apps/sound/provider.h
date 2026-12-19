#ifndef FINDER_SOUND_PROVIDER_H
#define FINDER_SOUND_PROVIDER_H

#include "finder_app.h"
#include "apps/sound/sound.h"

/* Private interface for the Sound Player built with this Finder. */
typedef struct {
    int (*is_playing)(void);
    int (*front_is)(void);
} SoundProviderV1;

const SoundProviderV1 *app_module_sound(void);

#endif
