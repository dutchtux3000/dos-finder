#ifndef FINDER_APP_OPERATION_UI_H
#define FINDER_APP_OPERATION_UI_H

#include "fs/fs.h"

/* Filesystem-to-UI adapter shared by commands, clipboard, and drops.
 * Each operation receives its own hook table; no operation state is global. */
FsHooks app_operation_hooks(void);
int app_operation_rename_names(void *ctx);

#endif
