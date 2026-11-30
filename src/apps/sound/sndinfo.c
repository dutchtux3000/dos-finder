#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "fs/fs.h"
#include "platform/plat.h"
#include "apps/sound/sndinfo.h"

static void
discard_spill(const char *logical)
{
    char host[PLAT_PATH_N];

    if (logical == NULL || logical[0] == '\0') {
        return;
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return;
    }
    remove(host);
}

void
sound_get_info(const char *logical, SndInfo *info)
{
    FILE *fp;
    char host[PLAT_PATH_N];
    char temp[FS_PATH_N];
    const char *file;
    unsigned long started;
    int fmt, e, tags;

    if (info == NULL) {
        return;
    }
    fmt = snd_fmt_from_name(logical);
    snd_info_reset(info, fmt);
    if (logical == NULL || logical[0] == '\0') {
        return;
    }
    started = plat_msec();
    plat_log("sound info begin path=%s", logical);
    temp[0] = '\0';
    file = logical;
    e = 0;
    if (fs_zip_is_inside(logical)) {
        e = fs_zip_extract_temp(logical, temp, (int)sizeof(temp));
        if (e == 0) {
            file = temp;
        }
    }
    if (e == 0) {
        e = plat_host_path(file, host, (int)sizeof(host));
        if (e == PLAT_ERR_SANDBOX) {
            e = FS_ERR_SANDBOX;
        }
    }
    if (e == 0) {
        fp = fopen(host, "rb");
        if (fp == NULL) {
            e = errno ? errno : EIO;
        } else {
            snd_read_info(fp, fmt, info);
            if (ferror(fp)) {
                e = errno ? errno : EIO;
            }
            fclose(fp);
        }
    }
    if (temp[0] != '\0') {
        discard_spill(temp);
    }
    tags = (info->mp3_tags.title[0] != '\0') + (info->mp3_tags.artist[0] != '\0')
        + (info->mp3_tags.album[0] != '\0');
    plat_log_step(started,
                  "sound info end path=%s result=%s kind=%d rate=%d channels=%d bits=%d bitrate=%d units=%d length_ms=%lu tags=%d error=%d (%s)",
                  logical,
                  e ? "failed" : (info->known ? "ok" : "unknown"),
                  info->fmt, info->rate, info->channels, info->bits,
                  info->bitrate_kbps, info->units,
                  info->has_length ? info->duration_ms : 0ul,
                  tags, e, e ? fs_err_text(e) : "ok");
}
