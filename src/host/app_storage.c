#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "host/app_storage.h"
#include "fs/fs.h"
#include "platform/plat.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

struct AppSetting {
    AppSetting *next;
    char key[32], value[128];
};

static int
join_into(char *dir, const char *name)
{
    char path[FS_PATH_N];
    int e;

    e = fs_join(path, sizeof(path), dir, name);
    if (!e) {
        strcpy(dir, path);
    }
    return e;
}

static int
appdata_path(char *out, int create)
{
    int e;

    if (plat_install_dir(out, FS_PATH_N) != 0) return EINVAL;
    if (create) {
        e = fs_mkdir(out, "APPDATA");
        if (e && e != EEXIST) return e;
    }
    return join_into(out, "APPDATA");
}

static int
settings_dir(const char *id, char *out, int create)
{
    int e;

    e = appdata_path(out, create);
    if (e) return e;
    if (create) {
        e = fs_mkdir(out, id);
        if (e && e != EEXIST) return e;
    }
    return join_into(out, id);
}

static int
host_child(const char *dir, const char *name, char *host)
{
    char path[FS_PATH_N];

    if (fs_join(path, sizeof(path), dir, name) != 0) return ENAMETOOLONG;
    return plat_host_path(path, host, PLAT_PATH_N);
}

static int
setting_key(const char *key)
{
    size_t n;

    if (!key) return 0;
    n = strspn(key, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-");
    return n > 0 && n < 32 && !key[n];
}

static int
setting_value(const char *value)
{
    const unsigned char *p;

    if (strlen(value) >= 128) return 0;
    for (p = (const unsigned char *)value; *p; p++) {
        if (*p < 32 || *p > 126) return 0;
    }
    return 1;
}

static AppSetting **
setting_find(AppStorage *store, const char *key)
{
    AppSetting **link;

    for (link = &store->settings; *link; link = &(*link)->next) {
        if (strcasecmp((*link)->key, key) == 0) break;
    }
    return link;
}

static int
setting_set(AppStorage *store, const char *key, const char *value)
{
    AppSetting **link, *item;

    link = setting_find(store, key);
    item = *link;
    if (!value) {
        if (item) {
            *link = item->next;
            free(item);
        }
        return 0;
    }
    if (!item) {
        item = malloc(sizeof(*item));
        if (!item) return ENOMEM;
        item->next = NULL;
        strcpy(item->key, key);
        *link = item;
    }
    strcpy(item->value, value);
    return 0;
}

static void
free_settings(AppStorage *store)
{
    AppSetting *item;

    while ((item = store->settings) != NULL) {
        store->settings = item->next;
        free(item);
    }
}

static int
store_load(AppStorage *store, const char *label, int flat)
{
    char dir[FS_PATH_N], path[PLAT_PATH_N], line[192], *key, *value;
    const char *file, *backup;
    struct stat status;
    FILE *fp;
    unsigned long started;
    int error, section;

    if (store->loaded) return 0;
    file = flat ? "AUDIO.INI" : "SETTINGS.INI";
    backup = flat ? "AUDIO.BAK" : "SETTINGS.BAK";
    started = plat_msec();
    error = flat ? appdata_path(dir, 0) : settings_dir(label, dir, 0);
    if (!error) {
        error = host_child(dir, file, path);
    }
    if (!error && stat(path, &status) != 0) {
        error = errno;
        if (error == ENOENT) {
            error = host_child(dir, backup, path);
        }
    }
    if (!error) {
        if (stat(path, &status) != 0) {
            error = errno;
        } else if (!S_ISREG(status.st_mode) || status.st_size > 16384) {
            error = EINVAL;
        }
    }
    fp = error ? NULL : fopen(path, "r");
    if (!fp && !error) {
        error = errno ? errno : EIO;
    }
    if (error == ENOENT) {
        error = 0;
    }
    if (fp) {
        section = 0;
        while (!error && fgets(line, sizeof(line), fp) != NULL) {
            if (strchr(line, '\n') == NULL && !feof(fp)) {
                error = EINVAL;
                break;
            }
            line[strcspn(line, "\r\n")] = '\0';
            key = line;
            if (key[0] == '[') {
                section = strcasecmp(key, "[Settings]") == 0;
                continue;
            }
            value = section ? strchr(key, '=') : NULL;
            if (!value || key[0] == ';' || key[0] == '#') continue;
            *value++ = '\0';
            if (!setting_key(key) || !setting_value(value)) {
                error = EINVAL;
                break;
            }
            error = setting_set(store, key, value);
        }
        if (ferror(fp) && !error) {
            error = EIO;
        }
        if (fclose(fp) != 0 && !error) {
            error = EIO;
        }
    }
    if (error) {
        free_settings(store);
    } else {
        store->loaded = 1;
    }
    plat_log_step(started, "App %s settings read: error %d (%s)", label, error,
                  fs_err_text(error));
    return error;
}

static int
settings_load(AppStorage *store, const char *id)
{
    return store_load(store, id, 0);
}

int
app_storage_get(AppStorage *store, const char *id, const char *key, char *out,
                uint32_t n)
{
    AppSetting *item;
    size_t len;

    if (!setting_key(key) || !n || !out || settings_load(store, id)) return -1;
    item = *setting_find(store, key);
    if (!item) return 0;
    len = strlen(item->value) + 1;
    if (len > n) return -1;
    memcpy(out, item->value, len);
    return 1;
}

int
app_storage_set(AppStorage *store, const char *id, const char *key, const char *value)
{
    if (!setting_key(key) || (value && !setting_value(value))
        || settings_load(store, id)) {
        return -1;
    }
    return setting_set(store, key, value) ? -1 : 0;
}

static FILE *
settings_stage(const char *dir, char *temp)
{
    static unsigned serial;
    char name[13];
    FILE *fp;
    int i, fd, e;

    for (i = 0; i < 128; i++) {
        snprintf(name, sizeof(name), "~A%05X.TMP", ++serial & 0xFFFFu);
        e = host_child(dir, name, temp);
        if (e) {
            errno = e;
            return NULL;
        }
        fd = open(temp, O_WRONLY | O_CREAT | O_EXCL | O_BINARY, 0600);
        if (fd >= 0) {
            fp = fdopen(fd, "wb");
            if (!fp) {
                e = errno;
                close(fd);
                remove(temp);
                errno = e;
            }
            return fp;
        }
        if (errno != EEXIST) return NULL;
    }
    return NULL;
}

static int
store_commit(AppStorage *store, const char *label, int flat)
{
    char dir[FS_PATH_N], path[PLAT_PATH_N], temp[PLAT_PATH_N], backup[PLAT_PATH_N];
    const char *file, *backup_name;
    AppSetting *item;
    struct stat status;
    unsigned long started;
    FILE *fp;
    size_t bytes;
    int error, saved;

    if (store_load(store, label, flat)) return -1;
    file = flat ? "AUDIO.INI" : "SETTINGS.INI";
    backup_name = flat ? "AUDIO.BAK" : "SETTINGS.BAK";
    bytes = sizeof("[Settings]\r\n");
    for (item = store->settings; item; item = item->next) {
        bytes += strlen(item->key) + strlen(item->value) + 3;
    }
    if (bytes > 16384) return -1;
    started = plat_msec();
    error = flat ? appdata_path(dir, 1) : settings_dir(label, dir, 1);
    if (!error) {
        error = host_child(dir, file, path);
    }
    if (!error) {
        error = host_child(dir, backup_name, backup);
    }
    fp = error ? NULL : settings_stage(dir, temp);
    if (!fp && !error) {
        error = errno ? errno : EIO;
    }
    if (fp) {
        if (fputs("[Settings]\r\n", fp) == EOF) {
            error = EIO;
        }
        for (item = store->settings; item && !error; item = item->next) {
            if (fprintf(fp, "%s=%s\r\n", item->key, item->value) < 0) {
                error = EIO;
            }
        }
        if (fclose(fp) != 0 && !error) {
            error = errno ? errno : EIO;
        }
        saved = 0;
        if (!error && stat(path, &status) == 0) {
            if (!S_ISREG(status.st_mode)) {
                error = EINVAL;
            } else if (remove(backup) != 0 && errno != ENOENT) {
                error = errno;
            } else if (rename(path, backup) != 0) {
                error = errno;
            } else {
                saved = 1;
            }
        } else if (!error && errno != ENOENT) {
            error = errno;
        }
        if (!error && rename(temp, path) != 0) {
            error = errno;
            if (saved && rename(backup, path) != 0) {
                plat_log("App %s settings recovery %s: error %d (%s)", label, backup,
                         errno, fs_err_text(errno));
            }
        }
        if (error) {
            remove(temp);
        } else {
            remove(backup);
        }
    }
    plat_log_step(started, "App %s settings save: error %d (%s)", label, error,
                  fs_err_text(error));
    return error ? -1 : 0;
}

int
app_storage_commit(AppStorage *store, const char *id)
{
    return store_commit(store, id, 0);
}

static int
flat_name(const char *file)
{
    return file != NULL && strcasecmp(file, "AUDIO.INI") == 0;
}

int
app_flat_get(AppStorage *store, const char *file, const char *key, char *out,
             uint32_t n)
{
    AppSetting *item;
    size_t len;

    if (!flat_name(file) || !setting_key(key) || !n || !out
        || store_load(store, "AUDIO.INI", 1)) {
        return -1;
    }
    item = *setting_find(store, key);
    if (!item) return 0;
    len = strlen(item->value) + 1;
    if (len > n) return -1;
    memcpy(out, item->value, len);
    return 1;
}

int
app_flat_set(AppStorage *store, const char *file, const char *key, const char *value)
{
    if (!flat_name(file) || !setting_key(key) || (value && !setting_value(value))
        || store_load(store, "AUDIO.INI", 1)) {
        return -1;
    }
    return setting_set(store, key, value) ? -1 : 0;
}

int
app_flat_commit(AppStorage *store, const char *file)
{
    if (!flat_name(file)) return -1;
    return store_commit(store, "AUDIO.INI", 1);
}

FILE *
app_resource_open(const char *id, const char *name)
{
    char path[FS_PATH_N], host[PLAT_PATH_N], part[13];
    const char *end;
    size_t n;
    struct stat status;

    if (!name || app_catalog_root(path, sizeof(path)) != 0
        || join_into(path, id) != 0) {
        return NULL;
    }
    do {
        end = strpbrk(name, "/\\");
        n = end ? (size_t)(end - name) : strlen(name);
        if (n == 0 || n >= sizeof(part)) return NULL;
        memcpy(part, name, n);
        part[n] = '\0';
        if (!fs_valid_83(part) || join_into(path, part) != 0) return NULL;
        name = end ? end + 1 : NULL;
    } while (name);
    if (plat_host_path(path, host, sizeof(host)) != 0 || stat(host, &status) != 0
        || !S_ISREG(status.st_mode)) {
        return NULL;
    }
    return fopen(host, "rb");
}

void
app_storage_dispose(AppStorage *store)
{
    int i;

    for (i = 0; i < 8; i++) {
        if (store->resources[i]) {
            fclose(store->resources[i]);
        }
    }
    free_settings(store);
}
