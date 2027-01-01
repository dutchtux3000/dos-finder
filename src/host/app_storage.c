#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "host/app_storage.h"
#include "fs/fs.h"
#include "fs/ini.h"
#include "platform/plat.h"

#define SETTINGS_MAX_SIZE 16384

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

int
app_storage_directory(const char *id, char *out, uint32_t size)
{
    if (!id || !fs_valid_83(id) || !out || size < FS_PATH_N) return EINVAL;
    return settings_dir(id, out, 1);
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
    char dir[FS_PATH_N], path[PLAT_PATH_N], backup[PLAT_PATH_N];
    char line[192], *key, *value;
    FILE *fp;
    unsigned long started;
    int error, section, result;

    if (store->loaded) return 0;
    started = plat_msec();
    error = flat ? appdata_path(dir, 0) : settings_dir(label, dir, 0);
    if (!error) {
        error = host_child(dir, flat ? "AUDIO.INI" : "SETTINGS.INI", path);
    }
    if (!error) {
        error = host_child(dir, flat ? "AUDIO.BAK" : "SETTINGS.BAK", backup);
    }
    if (!error) {
        error = ini_open(path, backup, SETTINGS_MAX_SIZE, &fp);
    }
    if (error == ENOENT) {
        error = 0;
    } else if (!error) {
        section = 0;
        while (!error && (result = ini_read_line(fp, line, sizeof(line))) > 0) {
            key = line;
            if (key[0] == '[') {
                value = ini_section(key);
                section = value != NULL && strcasecmp(value, "Settings") == 0;
                continue;
            }
            if (!section || key[0] == ';' || key[0] == '#') continue;
            value = ini_value(key);
            if (value == NULL) continue;
            if (!setting_key(key) || !setting_value(value)) {
                error = EINVAL;
            } else {
                error = setting_set(store, key, value);
            }
        }
        if (!error && result < 0) {
            error = result == -ENAMETOOLONG ? EINVAL : -result;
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

static int
write_settings(IniWriter *writer, void *context)
{
    const AppStorage *store;
    const AppSetting *item;

    store = context;
    ini_write_section(writer, "Settings");
    for (item = store->settings; item; item = item->next) {
        ini_write_key_value(writer, item->key, item->value);
    }
    return 0;
}

static int
store_commit(AppStorage *store, const char *label, int flat)
{
    char dir[FS_PATH_N], path[PLAT_PATH_N], backup[PLAT_PATH_N];
    AppSetting *item;
    unsigned long started;
    size_t bytes;
    int error;

    if (store_load(store, label, flat)) return -1;
    bytes = sizeof("[Settings]\r\n");
    for (item = store->settings; item; item = item->next) {
        bytes += strlen(item->key) + strlen(item->value) + 3;
    }
    if (bytes > SETTINGS_MAX_SIZE) return -1;
    started = plat_msec();
    error = flat ? appdata_path(dir, 1) : settings_dir(label, dir, 1);
    if (!error) {
        error = host_child(dir, flat ? "AUDIO.INI" : "SETTINGS.INI", path);
    }
    if (!error) {
        error = host_child(dir, flat ? "AUDIO.BAK" : "SETTINGS.BAK", backup);
    }
    if (!error) {
        error = ini_save(path, backup, 1, write_settings, store);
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
