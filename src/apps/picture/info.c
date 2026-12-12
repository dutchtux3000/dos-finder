#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "apps/picture/picture.h"
#include "apps/picture/picfmt.h"
#include "fs/fs.h"
#include "platform/plat.h"

void
picture_get_info(const char *logical, PicInfo *info)
{
    FILE *fp;
    char host[PLAT_PATH_N], temp[FS_PATH_N];
    const char *file;
    unsigned long started;
    int e;

    memset(info, 0, sizeof(*info));
    if (picture_cached_info(logical, info)) return;
    started = plat_msec();
    plat_log("image info begin path=%s", logical);
    temp[0] = '\0';
    file = logical;
    e = 0;
    if (fs_zip_is_inside(logical)) {
        e = fs_zip_extract_temp(logical, temp, (int)sizeof(temp));
        file = temp;
    }
    if (e == 0) {
        e = plat_host_path(file, host, (int)sizeof(host));
    }
    if (e == 0) {
        fp = fopen(host, "rb");
        if (fp == NULL) {
            e = errno ? errno : EIO;
        } else {
            pic_read_info(fp, pic_fmt_from_name(logical), info);
            if (ferror(fp)) {
                e = errno ? errno : EIO;
            }
            fclose(fp);
        }
    }
    if (temp[0] != '\0' && plat_host_path(temp, host, sizeof(host)) == 0) {
        unlink(host);
    }
    plat_log_step(
        started,
        "image info end path=%s result=%s width=%lu height=%lu depth=%d error=%d (%s)",
        logical,
        e             ? "failed"
        : info->width ? "ok"
                      : "unknown",
        info->width, info->height, info->depth, e, e ? fs_err_text(e) : "ok");
}
