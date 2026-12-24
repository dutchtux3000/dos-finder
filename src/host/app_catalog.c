#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "fs/ini.h"
#include "apps/viewer/viewer.h"
#include "host/app_module.h"
#include "host/assoc.h"
#include "shell/prefs.h"
#include "fs/fs.h"
#include "platform/plat.h"

int
app_catalog_root(char *root, int capacity)
{
    char install[FS_PATH_N];

    if (plat_install_dir(install, sizeof(install)) != 0) return EINVAL;
    return fs_join(root, capacity, install, "APPS");
}

int
app_catalog_id_valid(const char *id)
{
    const char *dot;
    const char *p;

    if (id == NULL) return 0;
    dot = strchr(id, '.');
    if (!dot || dot == id || dot - id > 8 || strcasecmp(dot, ".APP") != 0) return 0;
    for (p = id; p < dot; p++) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')
              || (*p >= '0' && *p <= '9') || strchr("_-$~!#%&'()@^`{}", *p))) {
            return 0;
        }
    }
    return 1;
}

static int
linked_entry(const char *id, FinderAppEntry *out)
{
    if (!plat_is_dos()) {
        const char *name = NULL;

        if (!strcasecmp(id, "EDITOR.APP")) name = "Text Editor";
        if (!strcasecmp(id, "PICTURE.APP")) name = "Picture Viewer";
        if (!strcasecmp(id, "SOUND.APP")) name = "Sound Player";
        if (!strcasecmp(id, "VIDEO.APP")) name = "Video Player";
        if (name) {
            strcpy(out->name, name);
            out->show_label = 1;
            return 1;
        }
    }
    if (!plat_is_dos() && strcasecmp(id, VIEWER_APP_ID) == 0) {
        strcpy(out->name, "Viewer");
        out->show_label = 1;
        return 1;
    }
    if (!plat_is_dos() && strcasecmp(id, "CDPLAYER.APP") == 0) {
        strcpy(out->name, "CD-Player");
        out->show_label = 1;
        return 1;
    }
    if (!plat_is_dos() && strcasecmp(id, "MIXER.APP") == 0) {
        strcpy(out->name, "Sound mixer");
        out->show_label = 0;
        return 1;
    }
    return 0;
}

static char *
trim(char *s)
{
    char *end;

    while (*s == ' ' || *s == '\t') {
        s++;
    }
    end = s + strlen(s);
    while (end > s && strchr(" \t\r\n", end[-1])) {
        *--end = '\0';
    }
    return s;
}

int
app_catalog_entry(const char *id, FinderAppEntry *out)
{
    char root[FS_PATH_N], bundle[FS_PATH_N], path[FS_PATH_N], host[PLAT_PATH_N];
    char line[256], *key, *value;
    struct stat status;
    FILE *fp;
    int section, error, result;

    memset(out, 0, sizeof(*out));
    if (!app_catalog_id_valid(id) || app_catalog_root(root, sizeof(root)) != 0
        || fs_join(bundle, sizeof(bundle), root, id) != 0) {
        return EINVAL;
    }
    strcpy(out->id, id);
    assoc_parse_begin(id);
    if (!plat_is_dos() && strcasecmp(id, "CALC.APP") == 0) {
        strcpy(out->id, "CALC.APP");
        strcpy(out->name, "Calculator");
        out->show_label = 1;
        return 0;
    }

    if (fs_join(path, sizeof(path), bundle, "MAIN.APP") != 0
        || plat_host_path(path, host, sizeof(host)) != 0) {
        if (linked_entry(id, out)) return 0;
        return ENAMETOOLONG;
    }
    if (stat(host, &status) != 0 || !S_ISREG(status.st_mode)) {
        if (linked_entry(id, out)) return 0;
        return stat(host, &status) != 0 ? errno : EINVAL;
    }
    if (fs_join(path, sizeof(path), bundle, "MANIFEST.INI") != 0
        || plat_host_path(path, host, sizeof(host)) != 0) {
        return ENAMETOOLONG;
    }
    error = ini_open(host, NULL, 16384, &fp);
    if (error) return error;
    section = 0;
    while ((result = ini_read_line(fp, line, sizeof(line))) != 0) {
        if (result == -ENAMETOOLONG || result == -EINVAL) continue;
        if (result < 0) break;
        key = trim(line);
        if (key[0] == '[') {
            value = ini_section(key);
            if (value != NULL && strcasecmp(value, "App") == 0) {
                section = 1;
            } else if (value != NULL && strcasecmp(value, "Icons") == 0) {
                section = 2;
            } else {
                section = 0;
            }
            continue;
        }
        if (!section || key[0] == '#' || key[0] == ';') continue;
        value = ini_value(key);
        if (!value) continue;
        key = trim(key);
        value = trim(value);
        if (section == 2) {
            assoc_parse_icon(key, value);
            continue;
        }
        if (strcasecmp(key, "Extensions") == 0) {
            assoc_parse_extensions(value);
            if (assoc_parse_dropped()) {
                plat_log("App %s ignored extra or invalid extensions", id);
            }
            continue;
        }
        if (strcasecmp(key, "Name") == 0) {
            size_t len;

            for (len = 0;
                 (unsigned char)value[len] >= 32 && (unsigned char)value[len] <= 126;
                 len++) {
            }
            if (value[len] == '\0' && len > 0) {
                if (len >= sizeof(out->name)) {
                    len = sizeof(out->name) - 1;
                }
                memcpy(out->name, value, len);
                out->name[len] = '\0';
            }
        } else if (strcasecmp(key, "MenuBarLabel") == 0) {
            out->show_label = strcasecmp(value, "App") == 0;
        } else if (strcasecmp(key, "NativeABI") == 0) {
            out->native_abi = strcmp(value, "1") == 0 ? 1 : -1;
        }
    }
    error = result < 0 ? -result : 0;
    if (fclose(fp) != 0) {
        error = EIO;
    }
    return error ? error : out->name[0] ? 0 : EINVAL;
}

static int
entry_order(const void *left, const void *right)
{
    const FinderAppEntry *a = left, *b = right;
    int order = strcasecmp(a->name, b->name);

    return order != 0 ? order : strcasecmp(a->id, b->id);
}

int
app_catalog_read(FinderAppEntry *entries, int capacity)
{
    char root[FS_PATH_N], host[PLAT_PATH_N];
    DIR *dir;
    struct dirent *item;
    unsigned long started;
    int n, i, valid, error;

    if (capacity <= 0) return 0;
    if (app_catalog_root(root, sizeof(root)) != 0
        || plat_host_path(root, host, sizeof(host)) != 0) {
        return 0;
    }
    started = plat_msec();
    plat_log("Read installed apps %s", root);
    assoc_cache_reset();
    dir = opendir(host);
    error = dir ? 0 : errno;
    n = 0;
    if (dir) {
        /* Finish FindNext before doing any manifest or file lookups. */
        while (n < capacity && (item = readdir(dir)) != NULL) {
            if (app_catalog_id_valid(item->d_name)) {
                strcpy(entries[n++].id, item->d_name);
            }
        }
        closedir(dir);
    }
    valid = 0;
    for (i = 0; i < n; i++) {
        FinderAppEntry entry;
        int result;

        result = app_catalog_entry(entries[i].id, &entry);
        if (!result) {
            entries[valid++] = entry;
            assoc_parse_commit();
        } else {
            assoc_parse_abort();
            plat_log("App bundle %s/%s: error %d (%s)", root, entries[i].id, result,
                     fs_err_text(result));
        }
    }
    if (!plat_is_dos() && valid < capacity) {
        for (i = 0; i < valid; i++) {
            if (strcasecmp(entries[i].id, "CALC.APP") == 0) break;
        }
        if (i == valid && app_catalog_entry("CALC.APP", &entries[valid]) == 0) {
            valid++;
            assoc_parse_commit();
        } else {
            assoc_parse_abort();
        }
    }
    if (!plat_is_dos() && valid < capacity) {
        for (i = 0; i < valid; i++) {
            if (strcasecmp(entries[i].id, "CDPLAYER.APP") == 0) break;
        }
        if (i == valid && app_catalog_entry("CDPLAYER.APP", &entries[valid]) == 0) {
            valid++;
            assoc_parse_commit();
        } else {
            assoc_parse_abort();
        }
    }
    if (!plat_is_dos() && valid < capacity) {
        for (i = 0; i < valid; i++) {
            if (strcasecmp(entries[i].id, "MIXER.APP") == 0) break;
        }
        if (i == valid && app_catalog_entry("MIXER.APP", &entries[valid]) == 0) {
            valid++;
            assoc_parse_commit();
        } else {
            assoc_parse_abort();
        }
    }
    if (!plat_is_dos() && valid < capacity) {
        for (i = 0; i < valid; i++) {
            if (strcasecmp(entries[i].id, VIEWER_APP_ID) == 0) break;
        }
        if (i == valid && app_catalog_entry(VIEWER_APP_ID, &entries[valid]) == 0) {
            valid++;
            assoc_parse_commit();
        } else {
            assoc_parse_abort();
        }
    }
    if (!plat_is_dos() && valid < capacity) {
        for (i = 0; i < valid; i++) {
            if (strcasecmp(entries[i].id, "VIDEO.APP") == 0) break;
        }
        if (i == valid && app_catalog_entry("VIDEO.APP", &entries[valid]) == 0) {
            valid++;
            assoc_parse_commit();
        } else {
            assoc_parse_abort();
        }
    }
    qsort(entries, (size_t)valid, sizeof(*entries), entry_order);
    plat_log_step(started, "Installed apps %s: %d found, error %d (%s)", root, valid,
                  error, fs_err_text(error));
    return valid;
}

int
app_bundle_path(const char *path)
{
    char root[FS_PATH_N], parent[FS_PATH_N], id[FS_NAME_N];

    return path != NULL && app_catalog_root(root, sizeof(root)) == 0
           && fs_parent(path, parent, sizeof(parent)) == 0
           && plat_pathcasecmp(root, parent) == 0
           && fs_basename(path, id, sizeof(id)) == 0 && app_catalog_id_valid(id)
           && fs_is_dir(path);
}
