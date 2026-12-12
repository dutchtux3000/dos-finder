#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "shell/folder_prefs.h"
#include "shell/prefs.h"
#include "net/profile.h"
#include "platform/plat.h"

#define VIEW_KEY_N (3 * FS_PATH_N)
#define VIEW_LINE_N (VIEW_KEY_N + 10)
#define VIEW_SECTION "[Views]\n"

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
read_views(FILE *in, FILE *out, const char *key, int remote_removable_only, char *value)
{
    char line[VIEW_LINE_N], *eq;
    size_t len, key_len;
    int c, in_section, match;

    key_len = key != NULL ? strlen(key) : 0;
    in_section = 0;
    while (fgets(line, sizeof(line), in) != NULL) {
        len = strlen(line);
        if (len == sizeof(line) - 1 && line[len - 1] != '\n') {
            while ((c = fgetc(in)) != '\n' && c != EOF) {
            }
            continue;
        }
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (line[0] == '[') {
            in_section = strcmp(line, "[Views]") == 0;
        }
        if (!in_section || line[0] == ';' || line[0] == '#') continue;
        eq = strchr(line, '=');
        if (eq == NULL || !view_value_valid(eq + 1)) continue;
        if (key != NULL) {
            match = (size_t)(eq - line) == key_len && memcmp(line, key, key_len) == 0;
        } else {
            match = !remote_removable_only || line[0] == '@' || eq[6] == ','
                    || (eq - line >= 3 && line[1] == ':' && removable_letter(line[0]));
        }
        if (match) {
            if (value != NULL) {
                memcpy(value, eq + 1, 5);
                value[5] = '\0';
            }
        } else if (out != NULL && fprintf(out, "%s\n", line) < 0) {
            return errno ? errno : EIO;
        }
    }
    return ferror(in) ? (errno ? errno : EIO) : 0;
}

static int
read_view(const char *path, char *value)
{
    char key[VIEW_KEY_N], host[PLAT_PATH_N];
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
        in = fopen(host, "r");
        if (in == NULL && errno == ENOENT) {
            error = view_host("VIEWS.BAK", host);
            if (!error) {
                in = fopen(host, "r");
            }
        }
        if (in != NULL) {
            error = read_views(in, NULL, key, 0, value);
            if (fclose(in) != 0 && !error) {
                error = errno ? errno : EIO;
            }
        } else if (!error && errno != ENOENT) {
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

static int
write_views(const char *host, const char *temp, const char *backup, const char *key,
            const FolderView *view, int remote_removable_only, int *changed)
{
    FILE *in, *out;
    char value[6] = {0};
    int error, has_primary;

    in = fopen(host, "r");
    has_primary = in != NULL;
    if (in == NULL && errno == ENOENT) {
        in = fopen(backup, "r");
    }
    if (in == NULL && errno != ENOENT) return errno ? errno : EIO;
    if (view == NULL) {
        if (in == NULL) return 0;
        error = read_views(in, NULL, key, remote_removable_only, value);
        if (!error && value[0] && fseek(in, 0, SEEK_SET) != 0) {
            error = errno ? errno : EIO;
        }
        if (error || !value[0]) {
            if (fclose(in) != 0 && !error) {
                error = errno ? errno : EIO;
            }
            return error;
        }
    }
    out = fopen(temp, "w");
    if (out == NULL) {
        error = errno ? errno : EIO;
        if (in != NULL) {
            fclose(in);
        }
        return error;
    }
    error = fputs(VIEW_SECTION, out) == EOF ? (errno ? errno : EIO) : 0;
    if (in != NULL) {
        if (!error) {
            error = read_views(in, out, key, remote_removable_only, NULL);
        }
        if (fclose(in) != 0 && !error) {
            error = errno ? errno : EIO;
        }
    }
    if (!error && view != NULL
        && fprintf(out, "%s=%d,%d,%d%s\n", key, view->view, view->view ? view->sort : 0,
                   view->view ? view->sort_dir : 0,
                   key[0] != '@' && removable_letter(fs_volume_of(view->path)) ? ",R"
                                                                               : "")
               < 0) {
        error = errno ? errno : EIO;
    }
    if (fclose(out) != 0 && !error) {
        error = errno ? errno : EIO;
    }

    /* DOS rename requires a free destination. Preserve the previous INI
     * in the backup, which can also be read after an interrupted save. */
    if (!error && has_primary) {
        if (remove(backup) != 0 && errno != ENOENT) {
            error = errno;
        }
        if (!error && rename(host, backup) != 0) {
            error = errno;
        }
    }
    if (!error && rename(temp, host) != 0) {
        error = errno;
        if (has_primary && rename(backup, host) != 0) {
            plat_log("folder view rollback %s: error=%d (%s) backup=%s", host, errno,
                     strerror(errno), backup);
        }
    }
    if (error) {
        remove(temp);
    } else {
        remove(backup);
        *changed = 1;
    }
    return error;
}

static int
update_views(const char *path, const FolderView *replacement, int remote_removable_only)
{
    char key[VIEW_KEY_N], host[PLAT_PATH_N], temp[PLAT_PATH_N], backup[PLAT_PATH_N];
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
        error = view_host("VIEWS.TMP", temp);
    }
    if (!error) {
        error = view_host("VIEWS.BAK", backup);
    }
    if (!error) {
        error = write_views(host, temp, backup, path != NULL ? key : NULL, replacement,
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
    int is_default;

    if (view->transient) return 0;
    if (view->view == view->initial_view
        && (view->view == 0
            || (view->sort == view->initial_sort
                && view->sort_dir == view->initial_sort_dir))) {
        return 0;
    }
    is_default = view->view == 0 ? default_view == PREFS_FOLDER_VIEW_ICON
                                 : default_view == view->sort + PREFS_FOLDER_VIEW_NAME
                                       && view->sort_dir == 0;
    return update_views(view->path, is_default ? NULL : view, 0);
}

int
folder_prefs_clear(int remote_removable_only)
{
    return update_views(NULL, NULL, remote_removable_only);
}
