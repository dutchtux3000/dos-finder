#ifndef FINDER_DESCRIPTION_H
#define FINDER_DESCRIPTION_H

#include <stdio.h>
#include "fs/fs.h"

#define DESC_NAME "DESCRIPT.ION"
#define DESC_LIMIT 4096

typedef struct {
    char text[DESC_LIMIT + 1];
    char row[DESC_LIMIT + 1];
    int present, editable, offset;
    unsigned long device, inode, modified, size, serial;
} FsDescription;

int desc_load(const char *path, FsDescription *d);
int desc_read_stream(FILE *file, const char *name, FsDescription *d);
/* Visit each well-formed row in dir's DESCRIPT.ION. sidecar is that
 * file's basename, or NULL to resolve it. visit receives the recorded
 * name and the comment Get Info shows. It returns 0 to continue. A
 * non-zero return stops the walk and is returned as-is. pump, when set,
 * is called with ctx between records; non-zero stops with FS_ERR_CANCEL.
 * A missing sidecar returns 0. A malformed row returns EINVAL after
 * any earlier visits. */
int desc_each_comment(const char *dir, const char *sidecar,
                      int (*visit)(void *ctx, const char *name, const char *text),
                      int (*pump)(void *ctx), void *ctx);
/* Same walk. *present is 1 when the sidecar was opened, including an
 * empty file, and 0 when it is missing. present may be NULL. */
int desc_each_comment_present(const char *dir, const char *sidecar,
                              int (*visit)(void *ctx, const char *name,
                                           const char *text),
                              int (*pump)(void *ctx), void *ctx, int *present);
/* Walk an already open sidecar. The caller closes file. */
int desc_walk_file(FILE *file,
                   int (*visit)(void *ctx, const char *name, const char *text),
                   int (*pump)(void *ctx), void *ctx);
int desc_save(const char *path, FsDescription *d, const char *text);
/* Check permissions, encoded size and conflicts before mutating files.
 * A NULL destination denotes a delete. */
int desc_prepare(const char *src, const char *dest, int remove_source, FsHooks *hooks);
int desc_copy(const char *src, const char *dest);
int desc_remove(const char *path);
int desc_move(const char *src, const char *dest);

#endif
