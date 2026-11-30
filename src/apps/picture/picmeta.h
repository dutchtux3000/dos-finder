#ifndef PICMETA_H
#define PICMETA_H

#include <stdio.h>
#include "apps/picture/picext.h"

typedef struct {
    unsigned long width, height;
    int depth;
    int palette;
} PicInfo;

/* Read source metadata only, never pixel data. Unknown fields are zero.
 * Reads seekable binary streams; the stream position is not preserved.
 * A valid header can describe an image the decoder cannot open. */
void pic_read_info(FILE *fp, int fmt, PicInfo *info);

#endif
