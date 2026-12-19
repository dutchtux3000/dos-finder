#include <stdlib.h>
#include <string.h>
#include <mgrx.h>
#include "platform/plat_clip.h"

void
plat_clip_init(void)
{
    GrSetClipBoardMaxChars(PLAT_CLIP_MAX_CHARS);
}

int
plat_clip_put(const char *buf, int len)
{
    if (buf == NULL || len <= 0) {
        return 0;
    }
    return GrPutClipBoard((void *)buf, len, GR_BYTE_TEXT);
}

int
plat_clip_get(char *out, int maxlen)
{
    int r, n;
    void *p;
    if (out == NULL || maxlen < 1) {
        return 0;
    }
    r = GrIsClipBoardReadyToGet();
    if (r == -1) {
        GrEvent ev;
        int guard;
        guard = 0;
        while (guard < 50) {
            GrEventWait(&ev);
            if (ev.type == GREV_CBREPLY) {
                if (ev.p1 == 1) {
                    break;
                }
                return 0;
            }
            guard++;
        }
        if (guard >= 50) {
            return 0;
        }
    } else if (r == 0) {
        return 0;
    }
    n = GrGetClipBoardLen(NULL);
    if (n <= 0) {
        return 0;
    }
    if (n > maxlen) {
        n = maxlen;
    }
    p = GrGetClipBoard(n, GR_BYTE_TEXT);
    if (p == NULL) {
        return 0;
    }
    memcpy(out, p, (size_t)n);
    free(p);
    return n;
}
