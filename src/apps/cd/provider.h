#ifndef FINDER_CD_PROVIDER_H
#define FINDER_CD_PROVIDER_H

#include "finder_app.h"
#include "apps/cd/cdplay.h"

/* Private interface for the CD Player built with this Finder. */
typedef struct {
    DfAppApiV1 app;
    int (*open_track)(int letter, int number);
    int (*drive)(void);
    void (*shutdown)(void);
    int (*front_is)(void);
    int (*is_playing)(void);
    int (*can_play)(void);
    int (*can_prev)(void);
    int (*can_next)(void);
    void (*press_play)(void);
    void (*press_stop)(void);
    void (*press_prev)(void);
    void (*press_next)(void);
    int (*drive_count)(void);
    void (*refresh_drives)(void);
    const char *(*drive_label)(int index);
    int (*drive_selected)(void);
    int (*track_count)(void);
    const char *(*track_label)(int index);
    int (*track_selected)(void);
    void (*choose_drive)(int index);
    void (*choose_track)(int index);
    void (*show_info)(void);
} CdProviderV1;

extern const CdProviderV1 finder_cd_v1;
const CdProviderV1 *app_module_cd(void);

#endif
