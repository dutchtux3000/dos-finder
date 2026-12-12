#ifndef FINDER_EDITOR_PROVIDER_H
#define FINDER_EDITOR_PROVIDER_H

#include "finder_app.h"
#include "apps/editor/editor.h"

/* Private interface for the Text Editor built with this Finder. */
typedef struct {
    DfAppApiV1 app;
    int (*open_file)(const char *);
    int (*open_copy)(const char *, const char *);
    int (*new_untitled)(void);
    int (*confirm_close)(UiWindow *);
    void (*dispose)(UiWindow *);
    void (*shutdown_windows)(void);
    int (*command)(int);
    int (*can_undo)(void);
    int (*can_redo)(void);
    void (*toggle_wrap)(void);
    int (*window_state)(const UiWindow *, char *, int, unsigned *);
    void (*restore_caret)(UiWindow *, unsigned);
    void (*retarget_window)(UiWindow *, const char *, const char *);
    void (*sync_lock)(const char *, int);
} EditorProviderV1;

extern const EditorProviderV1 finder_editor_v1;
const EditorProviderV1 *app_module_editor(void);

#endif
