#ifndef FINDER_PICTURE_PROVIDER_H
#define FINDER_PICTURE_PROVIDER_H

#include "finder_app.h"
#include "apps/picture/picture.h"

/* Private interface for the Picture Viewer built with this Finder. */
typedef struct {
    int (*open_path)(const char *);
    int (*replace_path)(struct UiWindow *, const char *);
    int (*window_state)(const struct UiWindow *, char *, int, int *);
    int (*cached_info)(const char *, PicInfo *);
    void (*set_zoom)(int);
} PictureProviderV1;

const PictureProviderV1 *app_module_picture(void);

#endif
