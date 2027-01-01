#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "apps/kyushiki/kyu_common.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "shell/types.h"

int
kyu_lower(int c)
{
    if (c >= 'A' && c <= 'Z') {
        return c + ('a' - 'A');
    }
    return c;
}

int
kyu_is_digit(int c)
{
    return c >= '0' && c <= '9';
}

void
kyu_copy_text(char *dst, int n, const char *src)
{
    int i;

    if (dst == NULL || n < 1) {
        return;
    }
    if (src == NULL) {
        src = "";
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

int
kyu_pointer(int loading, int on_address)
{
    if (loading) {
        return KYU_PTR_PROGRESS;
    }
    if (on_address) {
        return KYU_PTR_IBEAM;
    }
    return KYU_PTR_ARROW;
}

static void
byte_text(char *out, int n, long count)
{
    const char *unit;

    if (count < 0) {
        count = 0;
    }
    if (count < 1024L) {
        unit = count == 1 ? "byte" : "bytes";
        snprintf(out, (size_t)n, "%ld %s", count, unit);
        return;
    }
    if (count < 1024L * 1024L) {
        snprintf(out, (size_t)n, "%ld KB", (count + 512L) / 1024L);
        return;
    }
    snprintf(out, (size_t)n, "%ld MB", (count + 512L * 1024L) / (1024L * 1024L));
}

void
kyu_download_meter(long now, long total, char *detail, int n, unsigned long *done,
                   unsigned long *bar_total)
{
    char got[24], all[24];

    if (now < 0) {
        now = 0;
    }
    if (total < 0) {
        total = 0;
    }
    if (total > 0 && now > total) {
        now = total;
    }
    if (done != NULL) {
        *done = total > 0 ? (unsigned long)now : 0ul;
    }
    if (bar_total != NULL) {
        *bar_total = total > 0 ? (unsigned long)total : 1ul;
    }
    if (detail == NULL || n < 2) {
        return;
    }
    if (total > 0) {
        byte_text(got, (int)sizeof(got), now);
        byte_text(all, (int)sizeof(all), total);
        snprintf(detail, (size_t)n, "%s of %s", got, all);
    } else if (now > 0) {
        byte_text(detail, n, now);
    } else {
        snprintf(detail, (size_t)n, "Starting");
    }
}

void
kyu_status_text(int phase, const char *detail, char *out, int n)
{
    if (out == NULL || n < 1) {
        return;
    }
    out[0] = '\0';
    if (n < 2) {
        return;
    }
    if (phase == KYU_BAR_DOWNLOADING) {
        if (detail != NULL && detail[0] != '\0' && strcmp(detail, "Starting") != 0) {
            snprintf(out, (size_t)n, "Downloading %s", detail);
        } else {
            snprintf(out, (size_t)n, "Downloading");
        }
        return;
    }
    if (phase == KYU_BAR_DONE) {
        if (detail != NULL && detail[0] != '\0') {
            snprintf(out, (size_t)n, "Done in %s", detail);
        } else {
            snprintf(out, (size_t)n, "Done");
        }
    } else if (phase == KYU_BAR_STOPPED) {
        snprintf(out, (size_t)n, "Stopped");
    } else if (phase == KYU_BAR_CANCELLED) {
        snprintf(out, (size_t)n, "Cancelled");
    } else if (phase == KYU_BAR_FAILED) {
        snprintf(out, (size_t)n, "Failed");
    }
}

void
kyu_leaf_name(const char *raw, char *out, int n)
{
    const char *start, *p;
    int len;

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    if (raw == NULL) {
        return;
    }
    start = raw;
    for (p = raw; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            start = p + 1;
        }
    }
    if (start[0] == '\0' || strcmp(start, ".") == 0 || strcmp(start, "..") == 0) {
        return;
    }
    len = (int)strlen(start);
    if (len >= n) {
        start += len - (n - 1);
        len = n - 1;
    }
    memmove(out, start, (size_t)len);
    out[len] = '\0';
}

int
kyu_clean_download_name(const char *raw, const char *dir, char *out, int n)
{
    char leaf[FS_NAME_N], fitted[FS_NAME_N];
    int limit, lfn;

    if (dir == NULL || out == NULL || n < 2) {
        return -1;
    }
    if (raw == NULL || raw[0] == '\0') {
        raw = "DOWNLOAD.BIN";
    }
    kyu_leaf_name(raw, leaf, (int)sizeof(leaf));
    if (leaf[0] == '\0') {
        kyu_copy_text(leaf, (int)sizeof(leaf), "DOWNLOAD.BIN");
    }
    if (fs_valid_name(dir, leaf)) {
        if ((int)strlen(leaf) >= n) {
            return -1;
        }
        kyu_copy_text(out, n, leaf);
        return 0;
    }
    limit = fs_name_max(dir);
    if (limit < 1) {
        return -1;
    }
    lfn = limit > 12;
    if (fs_fit_copy_name(leaf, 0, lfn, limit, 0, fitted) != 0) {
        return -1;
    }
    if (!fs_valid_name(dir, fitted) || (int)strlen(fitted) >= n) {
        return -1;
    }
    kyu_copy_text(out, n, fitted);
    return 0;
}

int
kyu_download_dir(const char *download, char *dir, int n)
{
    char parent[FS_PATH_N], base[FS_NAME_N], joined[FS_PATH_N];
    int e;

    if (download == NULL || download[0] == '\0') {
        if (fs_desktop_path(parent, (int)sizeof(parent)) != 0) {
            return -1;
        }
        if (fs_join(joined, (int)sizeof(joined), parent, "DOWNLOAD") != 0) {
            return -1;
        }
        if (!fs_is_dir(joined)) {
            e = fs_mkdir(parent, "DOWNLOAD");
            if (e != 0 && e != EEXIST) {
                return -1;
            }
            if (!fs_is_dir(joined)) {
                return -1;
            }
        }
        if ((int)strlen(joined) >= n) {
            return -1;
        }
        kyu_copy_text(dir, n, joined);
        return 0;
    }
    if (fs_is_dir(download)) {
        if ((int)strlen(download) >= n) {
            return -1;
        }
        kyu_copy_text(dir, n, download);
        return 0;
    }
    if (fs_parent(download, parent, (int)sizeof(parent)) != 0) {
        return -1;
    }
    if (fs_basename(download, base, (int)sizeof(base)) != 0) {
        return -1;
    }
    if (!fs_is_dir(parent)) {
        return -1;
    }
    e = fs_mkdir(parent, base);
    if (e != 0 && e != EEXIST) {
        return -1;
    }
    if (!fs_is_dir(download) || (int)strlen(download) >= n) {
        return -1;
    }
    kyu_copy_text(dir, n, download);
    return 0;
}

int
kyu_save_download(const unsigned char *data, long nbytes, const char *download,
                  const char *raw_name, char *written, int written_n)
{
    char dir[FS_PATH_N], name[FS_NAME_N], path[FS_PATH_N], host[4096];
    FILE *fp;
    size_t wrote;

    if (data == NULL || nbytes < 0) {
        return -1;
    }
    if (kyu_download_dir(download, dir, (int)sizeof(dir)) != 0) {
        return -1;
    }
    if (kyu_clean_download_name(raw_name, dir, name, (int)sizeof(name)) != 0) {
        return -1;
    }
    if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
        return -1;
    }
    if (fs_exists(path)) {
        if (fs_duplicate_name(dir, name, name, (int)sizeof(name)) != 0) {
            return -1;
        }
        if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
            return -1;
        }
    }
    if (plat_host_path(path, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "wb");
    if (fp == NULL) {
        return -1;
    }
    wrote = nbytes > 0 ? fwrite(data, 1, (size_t)nbytes, fp) : 0;
    if (fclose(fp) != 0 || (long)wrote != nbytes) {
        unlink(host);
        return -1;
    }
    if (written != NULL && written_n > 0) {
        if ((int)strlen(path) >= written_n) {
            unlink(host);
            return -1;
        }
        kyu_copy_text(written, written_n, path);
    }
    return 0;
}
