#ifndef PICFMT_H
#define PICFMT_H

/* Extension to PIC_FMT_*. C89. No decoder and no stb_image.h. */
#include <string.h>
#include "apps/picture/picext.h"

static int
pic_fmt_casecmp(const char *a, const char *b)
{
    unsigned char ca, cb;

    while (*a != '\0' || *b != '\0') {
        ca = (unsigned char)*a;
        cb = (unsigned char)*b;
        if (ca >= 'a' && ca <= 'z') {
            ca = (unsigned char)(ca - 'a' + 'A');
        }
        if (cb >= 'a' && cb <= 'z') {
            cb = (unsigned char)(cb - 'a' + 'A');
        }
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        if (*a != '\0') {
            a++;
        }
        if (*b != '\0') {
            b++;
        }
    }
    return 0;
}

/* 0 when name has no picture extension. name may be a path. */
static int
pic_fmt_from_name(const char *name)
{
    const char *dot;

    if (name == NULL) {
        return 0;
    }
    dot = strrchr(name, '.');
    if (dot == NULL) {
        return 0;
    }
#define PIC_EXT_MATCH(ext, fmt) \
    if (pic_fmt_casecmp(dot, ext) == 0) return (fmt);
    PIC_IMAGE_EXTS(PIC_EXT_MATCH)
#undef PIC_EXT_MATCH
    return 0;
}

#endif
