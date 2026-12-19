#ifndef FINDER_CD_PROVIDER_H
#define FINDER_CD_PROVIDER_H

#include "finder_app.h"
#include "apps/cd/cdplay.h"

/* Private interface for the CD Player built with this Finder. */
typedef struct {
    int (*open_track)(int letter, int number);
    int (*drive)(void);
    int (*front_is)(void);
    int (*is_playing)(void);
    int (*track_count)(void);
    int (*track_selected)(void);
} CdProviderV1;

const CdProviderV1 *app_module_cd(void);

#endif
