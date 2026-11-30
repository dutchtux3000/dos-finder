#ifndef FINDER_FOLDER_PREFS_H
#define FINDER_FOLDER_PREFS_H

#include "shell/folder_state.h"

/* Save changed choices beside FINDER.INI, omitting the configured default. */
int folder_prefs_load(FolderView *view, int default_view);
int folder_prefs_save(const FolderView *view, int default_view);
int folder_prefs_clear(int remote_removable_only);
int folder_prefs_remote_removable(const char *path);

#endif
