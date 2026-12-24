#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "shell/folder_prefs.h"
#include "shell/prefs.h"
#include "fs/ini.h"
#include "net/profile.h"
#include "platform/plat.h"

#define VIEW_KEY_N (3 * FS_PATH_N)
#define VIEW_LINE_N (VIEW_KEY_N + 10)

static int
removable_letter(int letter)
{
    return letter == 'A' || letter == 'B' || fs_volume_is_removable(letter);
}

int
folder_prefs_remote_removable(const char *path)
{
    return connection_path_id(path) != 0 || removable_letter(fs_volume_of(path));
}

static int
view_key(const char *path, char *key)
{
    static const char hex[] = "0123456789ABCDEF";
    char dos[FS_PATH_N];
    unsigned char ch;
    int remote;

    remote = connection_path_id(path) != 0;
    if (!remote) {
        if (plat_dos_path(path, dos, sizeof(dos)) != 0) return EINVAL;
        path = dos;
    }
    if (strlen(path) >= FS_PATH_N) return ENAMETOOLONG;
    while (*path) {
        ch = (unsigned char)*path++;
        if (!remote && ch >= 'a' && ch <= 'z') {
            ch -= 'a' - 'A';
        }
        if (ch <= ' ' || ch == '%' || ch == '=' || ch >= 127) {
            *key++ = '%';
            *key++ = hex[ch >> 4];
            *key++ = hex[ch & 15];
        } else {
            *key++ = (char)ch;
        }
    }
    *key = '\0';
    return 0;
}

static int
view_host(const char *name, char *host)
{
    char dir[FS_PATH_N], logical[FS_PATH_N];

    if (plat_install_dir(dir, sizeof(dir)) != 0
        || fs_join(logical, sizeof(logical), dir, name) != 0) {
        return EINVAL;
    }
    return plat_host_path(logical, host, PLAT_PATH_N);
}

static int
view_value_valid(const char *value)
{
    size_t len;

    len = strlen(value);
    return (len == 5 || (len == 7 && strcmp(value + 5, ",R") == 0))
           && (value[0] == '0' || value[0] == '1') && value[1] == ',' && value[2] >= '0'
           && value[2] <= '3' && value[3] == ','
           && (value[4] == '0' || value[4] == '1');
}

/* Stream the INI so memory use stays fixed as more folders are visited.
 * A save removes old entries for its key before writing any replacement. */
static int
read_views(FILE *in, IniWriter *out, const char *key, int remote_removable_only,
           char *value)
{
    char line[VIEW_LINE_N], *field;
    size_t key_len;
    int result, in_section, match;

    key_len = key != NULL ? strlen(key) : 0;
    in_section = 0;
    while ((result = ini_read_line(in, line, sizeof(line))) != 0) {
        if (result == -ENAMETOOLONG || result == -EINVAL) continue;
        if (result < 0) return -result;
        if (line[0] == '[') {
            field = ini_section(line);
            in_section = field != NULL && strcmp(field, "Views") == 0;
            continue;
        }
        if (!in_section || line[0] == ';' || line[0] == '#') continue;
        field = ini_value(line);
        if (field == NULL || !line[0] || strchr(line, '\r') != NULL
            || !view_value_valid(field)) {
            continue;
        }
        if (key != NULL) {
            match = (size_t)(field - line - 1) == key_len
                    && memcmp(line, key, key_len) == 0;
        } else {
            match =
                !remote_removable_only || line[0] == '@' || field[5] == ','
                || (field - line >= 4 && line[1] == ':' && removable_letter(line[0]));
        }
        if (match) {
            if (value != NULL) {
                memcpy(value, field, 5);
                value[5] = '\0';
            }
        } else if (out != NULL) {
            ini_write_key_value(out, line, field);
        }
    }
    return 0;
}

static int
read_view(const char *path, char *value)
{
    char key[VIEW_KEY_N], host[PLAT_PATH_N], backup[PLAT_PATH_N];
    unsigned long started;
    FILE *in;
    int error;

    started = plat_msec();
    plat_log("folder view load begin file=VIEWS.INI location=%s", path);
    value[0] = '\0';
    error = view_key(path, key);
    if (!error) {
        error = view_host("VIEWS.INI", host);
    }
    if (!error) {
        error = view_host("VIEWS.BAK", backup);
    }
    if (!error) {
        error = ini_open(host, backup, 0, &in);
    }
    if (error == ENOENT) {
        error = 0;
    } else if (!error) {
        error = read_views(in, NULL, key, 0, value);
        if (fclose(in) != 0 && !error) {
            error = errno ? errno : EIO;
        }
    }
    plat_log_step(started, "folder view load %s: result=%s error=%d (%s)", path,
                  error      ? "failed"
                  : value[0] ? "loaded"
                             : "default",
                  error, error ? strerror(error) : "none");
    return !error && value[0];
}

int
folder_prefs_load(FolderView *view, int default_view)
{
    char value[6];
    int found;

    found = !view->transient && read_view(view->path, value);
    if (found) {
        view->view = value[0] - '0';
        view->sort = value[2] - '0';
        view->sort_dir = value[4] - '0';
    } else {
        view->view = default_view != PREFS_FOLDER_VIEW_ICON;
        view->sort = view->view ? default_view - PREFS_FOLDER_VIEW_NAME : 0;
        view->sort_dir = 0;
    }
    if (view->view || found) {
        folder_state_sort(view);
    }
    folder_state_record_view(view);
    return found;
}

typedef struct ViewUpdate {
    FILE *in;
    const char *key;
    const FolderView *view;
    int remote_removable_only;
} ViewUpdate;

static int
encode_views(IniWriter *out, void *context)
{
    ViewUpdate *change;
    const FolderView *view;
    char value[48];
    int error;

    change = context;
    view = change->view;
    ini_write_section(out, "Views");
    error = 0;
    if (change->in != NULL) {
        error = read_views(change->in, out, change->key, change->remote_removable_only,
                           NULL);
        if (fclose(change->in) != 0 && !error) {
            error = errno ? errno : EIO;
        }
        change->in = NULL;
    }
    if (!error && view != NULL) {
        snprintf(
            value, sizeof(value), "%d,%d,%d%s", view->view, view->sort, view->sort_dir,
            change->key[0] != '@' && removable_letter(fs_volume_of(view->path)) ? ",R"
                                                                                : "");
        ini_write_key_value(out, change->key, value);
    }
    return error;
}

static int
write_views(const char *host, const char *backup, const char *key,
            const FolderView *view, int remote_removable_only, int *changed)
{
    ViewUpdate change;
    char value[6] = {0};
    int error;

    error = ini_open(host, backup, 0, &change.in);
    if (error && error != ENOENT) return error;
    if (view == NULL) {
        if (change.in == NULL) return 0;
        error = read_views(change.in, NULL, key, remote_removable_only, value);
        if (!error && value[0] && fseek(change.in, 0, SEEK_SET) != 0) {
            error = errno ? errno : EIO;
        }
        if (error || !value[0]) {
            if (fclose(change.in) != 0 && !error) {
                error = errno ? errno : EIO;
            }
            return error;
        }
    }

    change.key = key;
    change.view = view;
    change.remote_removable_only = remote_removable_only;
    error = ini_save(host, backup, 0, encode_views, &change);
    if (change.in != NULL) {
        fclose(change.in);
    }
    *changed = !error;
    return error;
}

static int
update_views(const char *path, const FolderView *replacement, int remote_removable_only)
{
    char key[VIEW_KEY_N], host[PLAT_PATH_N], backup[PLAT_PATH_N];
    const char *target;
    unsigned long started;
    int error, changed;

    started = plat_msec();
    target = path != NULL            ? path
             : remote_removable_only ? "remote and removable"
                                     : "all locations";
    plat_log("folder view update begin file=VIEWS.INI target=%s", target);
    changed = 0;
    error = path != NULL ? view_key(path, key) : 0;
    if (!error) {
        error = view_host("VIEWS.INI", host);
    }
    if (!error) {
        error = view_host("VIEWS.BAK", backup);
    }
    if (!error) {
        error = write_views(host, backup, path != NULL ? key : NULL, replacement,
                            remote_removable_only, &changed);
    }
    plat_log_step(started, "folder view update %s: result=%s error=%d (%s)", target,
                  error     ? "failed"
                  : changed ? "saved"
                            : "unchanged",
                  error, error ? strerror(error) : "none");
    return error;
}

int
folder_prefs_save(const FolderView *view, int default_view)
{
    int is_default, default_list, default_sort;

    if (view->transient) return 0;
    if (view->view == view->initial_view && view->sort == view->initial_sort
        && view->sort_dir == view->initial_sort_dir) {
        return 0;
    }
    default_list = default_view != PREFS_FOLDER_VIEW_ICON;
    default_sort = default_list ? default_view - PREFS_FOLDER_VIEW_NAME : 0;
    is_default =
        view->view == default_list && view->sort == default_sort && view->sort_dir == 0;
    return update_views(view->path, is_default ? NULL : view, 0);
}

int
folder_prefs_clear(int remote_removable_only)
{
    return update_views(NULL, NULL, remote_removable_only);
}
