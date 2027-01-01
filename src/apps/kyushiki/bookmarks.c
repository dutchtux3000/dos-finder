#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "apps/kyushiki/bookmarks.h"
#include "fs/fs.h"
#include "fs/ini.h"
#include "host/app_storage.h"
#include "platform/plat.h"
#include "shell/types.h"

int
kyu_bookmark_url(const char *url)
{
    const char *host, *end, *p;
    char scheme[6];
    size_t n;

    p = strstr(url, "://");
    if (!p || p - url > 5 || strlen(url) >= KYU_URL_N) return FINDER_FALSE;
    n = p - url;
    memcpy(scheme, url, n);
    scheme[n] = 0;
    if (strcasecmp(scheme, "http") && strcasecmp(scheme, "https")) return FINDER_FALSE;
    host = p + 3;
    for (end = host; *end && !strchr("/?#", *end); end++) {
        if (*end == '@') return FINDER_FALSE;
    }
    if (host == end || *host == ':') return FINDER_FALSE;
    if (*host == '[') {
        p = strchr(host, ']');
        if (!p || p <= host + 1 || p >= end) return FINDER_FALSE;
        p++;
    } else {
        for (p = host; p < end && *p != ':'; p++) {
            if (strchr("[]<>\"", *p)) return FINDER_FALSE;
        }
    }
    if (p < end) {
        int port = 0;

        if (*p++ != ':' || p == end) return FINDER_FALSE;
        for (; p < end; p++) {
            if (*p < '0' || *p > '9') return FINDER_FALSE;
            port = port * 10 + (*p - '0');
            if (port > 65535) return FINDER_FALSE;
        }
    }
    for (p = host; *p; p++) {
        if ((unsigned char)*p <= 32 || *p == 127 || *p == '\\') return FINDER_FALSE;
    }
    return FINDER_TRUE;
}

int
kyu_bookmark_name(const char *name)
{
    size_t n = strlen(name);

    if (!n || n >= sizeof(((KyuBookmark *)0)->name) || name[0] == ' '
        || name[n - 1] == ' ') {
        return FINDER_FALSE;
    }
    while (*name) {
        if ((unsigned char)*name < 32 || *name == 127) return FINDER_FALSE;
        name++;
    }
    return FINDER_TRUE;
}

static int
paths(char *file, char *backup)
{
    char dir[FS_PATH_N], path[FS_PATH_N];
    int e;

    e = app_storage_directory("KYUSHIKI.APP", dir, sizeof(dir));
    if (!e) {
        e = fs_join(path, sizeof(path), dir, "BOOKMARK.INI");
    }
    if (!e) {
        e = plat_host_path(path, file, PLAT_PATH_N);
    }
    if (!e) {
        e = fs_join(path, sizeof(path), dir, "BOOKMARK.BAK");
    }
    if (!e) {
        e = plat_host_path(path, backup, PLAT_PATH_N);
    }
    return e;
}

static int
read_rows(FILE *fp, KyuBookmarks *list)
{
    char line[KYU_URL_N + 8], expected[32], *value;
    KyuBookmark *rows;
    int rc, fields = 3, cap = 0;

    while ((rc = ini_read_line(fp, line, sizeof(line))) > 0) {
        if (!*line || *line == ';' || *line == '#') continue;
        value = ini_section(line);
        if (value) {
            snprintf(expected, sizeof(expected), "Bookmark%d", list->count + 1);
            if (fields != 3 || strcmp(expected, value)) return EINVAL;
            if (list->count == cap) {
                if (cap > INT_MAX / (2 * (int)sizeof(*rows))) return ENOMEM;
                cap = cap ? cap * 2 : 8;
                rows = realloc(list->rows, cap * sizeof(*rows));
                if (!rows) return ENOMEM;
                list->rows = rows;
            }
            list->count++;
            fields = 0;
            continue;
        }
        value = ini_value(line);
        if (!value || !list->count) return EINVAL;
        rows = list->rows + list->count - 1;
        if (!strcmp(line, "Name") && !(fields & 1) && kyu_bookmark_name(value)) {
            strcpy(rows->name, value);
            fields |= 1;
        } else if (!strcmp(line, "URL") && !(fields & 2) && kyu_bookmark_url(value)) {
            strcpy(rows->url, value);
            fields |= 2;
        } else {
            return EINVAL;
        }
    }
    if (rc < 0) return -rc;
    return fields == 3 ? 0 : EINVAL;
}

static int
write_rows(IniWriter *out, void *ctx)
{
    KyuBookmarks *list = ctx;
    char section[32];
    int i;

    for (i = 0; i < list->count; i++) {
        snprintf(section, sizeof(section), "Bookmark%d", i + 1);
        ini_write_section(out, section);
        ini_write_key_value(out, "Name", list->rows[i].name);
        ini_write_key_value(out, "URL", list->rows[i].url);
    }
    return 0;
}

int
kyu_bookmarks_load(KyuBookmarks *list)
{
    KyuBookmarks next = {0};
    char file[PLAT_PATH_N] = "", backup[PLAT_PATH_N];
    unsigned long start = plat_msec();
    FILE *fp;
    int e = paths(file, backup);

    if (!e) {
        e = ini_open(file, backup, 0, &fp);
        if (!e) {
            e = read_rows(fp, &next);
            if (fclose(fp) && !e) {
                e = EIO;
            }
        } else if (e == ENOENT) {
            static const KyuBookmark defaults[] = {
                {"GitHub - dutchtux3000/dos-finder",
                 "https://github.com/dutchtux3000/dos-finder"},
                {"Github - Page Render Protocol",
                 "https://github.com/dutchtux3000/prp"},
                {"Github - Web Rendering Proxy", "https://github.com/tenox7/wrp"}};

            /* An existing zero-length file records an intentionally empty list. */
            next.count = sizeof(defaults) / sizeof(defaults[0]);
            next.rows = malloc(sizeof(defaults));
            if (next.rows) {
                memcpy(next.rows, defaults, sizeof(defaults));
                e = ini_save(file, backup, FINDER_TRUE, write_rows, &next);
            } else {
                e = ENOMEM;
            }
        }
    }
    if (!e) {
        free(list->rows);
        *list = next;
    } else {
        free(next.rows);
    }
    plat_log_step(start, "bookmarks load %s result=%d %s", file, e,
                  e ? strerror(e) : "");
    return e;
}

/* A value replaces or appends. Without a value, move one place or remove. */
int
kyu_bookmarks_change(KyuBookmarks *list, int row, const KyuBookmark *value, int move)
{
    KyuBookmarks next = {0};
    char file[PLAT_PATH_N] = "", backup[PLAT_PATH_N];
    unsigned long start = plat_msec();
    int i, e, n = list->count;

    if (row < 0 || row > n || (!value && row == n)) return EINVAL;
    if (value
        && (move || !kyu_bookmark_name(value->name) || !kyu_bookmark_url(value->url))) {
        return EINVAL;
    }
    if (move && (move < -1 || move > 1 || row + move < 0 || row + move >= n)) {
        return EINVAL;
    }
    if (n >= INT_MAX / (int)sizeof(*next.rows)) return ENOMEM;
    next.count = n + (row == n) - (!value && !move);
    if (next.count) {
        next.rows = malloc(next.count * sizeof(*next.rows));
        if (!next.rows) return ENOMEM;
    }
    for (i = 0; i < next.count; i++) {
        if (value && i == row) {
            next.rows[i] = *value;
        } else if (move && (i == row || i == row + move)) {
            next.rows[i] = list->rows[i == row ? row + move : row];
        } else {
            next.rows[i] = list->rows[i + (!value && !move && i >= row)];
        }
    }
    e = paths(file, backup);
    if (!e) {
        e = ini_save(file, backup, FINDER_TRUE, write_rows, &next);
    }
    if (!e) {
        free(list->rows);
        *list = next;
    } else {
        free(next.rows);
    }
    plat_log_step(start, "bookmarks save %s result=%d %s", file, e,
                  e ? strerror(e) : "");
    return e;
}
