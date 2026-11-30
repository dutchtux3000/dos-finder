#ifndef FINDER_APP_SELECTION_H
#define FINDER_APP_SELECTION_H

#include "shell/folder_state.h"
#include <mgrx.h>

/* Internal application queries. Desktop focus is active_win == -1 even
 * when a document remains highest in the window z-order. */
FolderView *app_selection_front_folder(void);
int app_selection_desktop_front(void);
int app_selection_has_volumes(void);
/* Single selected desktop CD-ROM letter, or 0. Uses cached drive kind. */
int app_selection_cdrom(void);
/* Paths refer to internal storage and are valid until the next collect.
 * Preserve drag source precedence; exclude desktop disks and Trash.
 * At most APP_SEL_MAX paths are returned, further limited by max.
 * Returns a negative errno on failure. */
#define APP_SEL_MAX FS_MAX_ENTRIES
int app_selection_collect(char **paths, int max);
/* Same as collect, with an alert on failure. */
int app_selection_take(char **paths, int max);
/* Front selection count for file Cut/Copy/Compress menu availability. */
int app_selection_copyable(int *volumes);
int app_selection_has_zip(void);
/* 1 when the front folder selection, or the folder being dragged,
 * includes an audio-CD track. A mixed selection still counts. */
int app_selection_has_track(void);
void app_selection_select_desktop_path(const char *path);
/* End a typed prefix when an interaction interrupts selection. */
void app_selection_observe_event(const GrEvent *ev);

#endif
