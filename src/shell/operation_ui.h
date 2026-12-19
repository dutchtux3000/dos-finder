#ifndef FINDER_APP_OPERATION_UI_H
#define FINDER_APP_OPERATION_UI_H

#include "fs/fs.h"

/* Filesystem-to-UI adapter shared by commands, clipboard, and drops.
 * Each operation receives its own hook table. Copy, Move, and Delete
 * share one host activity hold so a repeated discover does not pause
 * twice. A playing disc stays running through a copy that does not
 * read it. A paused disc stays paused. */
FsHooks app_operation_hooks(void);
void app_retarget_open_items(const char *from, const char *to);
int app_operation_rename_names(void *ctx);

#endif
