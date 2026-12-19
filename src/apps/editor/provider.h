#ifndef FINDER_EDITOR_PROVIDER_H
#define FINDER_EDITOR_PROVIDER_H

#include "finder_app.h"
#include "apps/editor/editor.h"

/* Private interface for the Text Editor built with this Finder. */
typedef struct {
    int (*open_file)(const char *);
    int (*open_copy)(const char *, const char *);
    int (*new_untitled)(void);
    int (*window_state)(const UiWindow *, char *, int, unsigned *);
    void (*sync_lock)(const char *, int);
} EditorProviderV1;

const EditorProviderV1 *app_module_editor(void);

#endif
