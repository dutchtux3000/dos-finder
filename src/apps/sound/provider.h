#ifndef FINDER_SOUND_PROVIDER_H
#define FINDER_SOUND_PROVIDER_H

#include "finder_app.h"
#include "apps/sound/sound.h"

/* Private interface for the Sound Player built with this Finder. */
typedef struct {
    DfAppApiV1 app;
    int (*open_path)(const char *);
    void (*tick_focus)(void);
    int (*is_playing)(void);
    int (*front_is)(void);
    void (*press_play)(void);
    void (*press_stop)(void);
    void (*open_another)(void);
    void (*show_info)(void);
    void (*shutdown_windows)(void);
} SoundProviderV1;

extern const SoundProviderV1 finder_sound_v1;
const SoundProviderV1 *app_module_sound(void);

#endif
