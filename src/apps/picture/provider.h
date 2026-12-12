#ifndef FINDER_PICTURE_PROVIDER_H
#define FINDER_PICTURE_PROVIDER_H

#include "finder_app.h"
#include "apps/picture/picture.h"

/* Private interface for the Picture Viewer built with this Finder. */
typedef struct {
    DfAppApiV1 app;
    int (*open_path)(const char *);
    int (*replace_path)(struct UiWindow *, const char *);
    void (*shutdown_windows)(void);
    void (*sync_palette)(void);
    void (*retarget)(const char *, const char *);
    int (*window_state)(const struct UiWindow *, char *, int, int *);
    int (*cached_info)(const char *, PicInfo *);
    int (*zoom_matches)(int);
    void (*set_zoom)(int);
    void (*open_another)(void);
    void (*step)(int);
    void (*slideshow_set)(int);
    int (*slideshow_running)(void);
    void (*rotate)(int);
    void (*show_info)(void);
} PictureProviderV1;

extern const PictureProviderV1 finder_picture_v1;
const PictureProviderV1 *app_module_picture(void);

#endif
