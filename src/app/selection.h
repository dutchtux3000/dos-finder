#ifndef FINDER_APP_SELECTION_H
#define FINDER_APP_SELECTION_H

#include "app/folder_state.h"

/* Internal application queries. Desktop focus is active_win == -1 even
 * when a document remains highest in the window z-order. */
FolderView *app_selection_front_folder(void);
int app_selection_desktop_front(void);
int app_selection_has_volumes(void);
/* Single selected desktop CD-ROM letter, or 0. Uses cached drive kind. */
int app_selection_cdrom(void);
/* Paths refer to internal storage valid until the next collect call.
 * Preserve drag source precedence; exclude desktop disks and Trash.
 * At most 64 paths are returned, further limited by max. */
int app_selection_collect(char **paths, int max);
/* Front selection count for file Cut/Copy/Compress menu availability. */
int app_selection_copyable(int *volumes);
int app_selection_has_zip(void);
/* 1 when the front folder selection, or the folder being dragged,
 * includes an audio-CD track. A mixed selection still counts. */
int app_selection_has_track(void);
void app_selection_select_desktop_path(const char *path);

#endif
