#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net/profile.h"
#include "platform/plat.h"

#define PROFILE_VERSION "version=1"
#define PROFILE_ID_MAX 4294967295UL

static ConnectionProfile *g_profiles;
static int g_count;
static unsigned long g_next = 1;
static int g_load_error;

int
connection_remote_path_valid(const char *path)
{
    const char *start, *p;
    size_t n;

    if (path[0] != '/' || strlen(path) >= CONNECTION_PATH_N) return 0;
    if (path[1] == '\0') return 1;
    start = path + 1;
    for (p = start;; p++) {
        if (*p == '/' || *p == '\0') {
            n = (size_t)(p - start);
            if (n == 0 || (n == 1 && start[0] == '.')
                || (n == 2 && start[0] == '.' && start[1] == '.')) {
                return 0;
            }
            if (*p == '\0') return 1;
            start = p + 1;
        } else if ((unsigned char)*p < 32 || *p == 127 || *p == '\\') {
            return 0;
        }
    }
}

static unsigned long
read_id(const char *text, char **end)
{
    unsigned long value;

    *end = (char *)text;
    if (*text < '1' || *text > '9') return 0;
    errno = 0;
    value = strtoul(text, end, 10);
    return errno == ERANGE || value > PROFILE_ID_MAX ? 0 : value;
}

unsigned long
connection_path_id(const char *logical)
{
    unsigned long id;
    char *end;

    if (logical == NULL || *logical != '@') return 0;
    id = read_id(logical + 1, &end);
    return id != 0 && *end == ':' && connection_remote_path_valid(end + 1) ? id : 0;
}

const char *
connection_path_remote(const char *logical)
{
    return connection_path_id(logical) ? strchr(logical, ':') + 1 : NULL;
}

int
connection_path_make(char *out, int capacity, unsigned long id, const char *remote)
{
    if (id == 0 || id > PROFILE_ID_MAX || !connection_remote_path_valid(remote)) {
        return EINVAL;
    }
    return snprintf(out, capacity, "@%lu:%s", id, remote) >= capacity ? ENAMETOOLONG
                                                                      : 0;
}

static int
store_path(const char *name, char *out)
{
    char dir[PLAT_PATH_N], logical[FS_PATH_N];

    if (plat_install_dir(dir, sizeof(dir)) != 0
        || fs_join(logical, sizeof(logical), dir, name) != 0) {
        return EINVAL;
    }
    return plat_host_path(logical, out, PLAT_PATH_N);
}

static int
text_valid(const char *s)
{
    for (; *s; s++) {
        if ((unsigned char)*s < 32 || *s == 127) return 0;
    }
    return 1;
}

static int
profile_valid(const ConnectionProfile *p)
{
    if ((p->skip_certificate != 0 && p->skip_certificate != 1) || !p->name[0]
        || !text_valid(p->name) || !text_valid(p->user) || !text_valid(p->certificate)
        || !p->type[0]
        || p->type[strspn(p->type, "abcdefghijklmnopqrstuvwxyz0123456789-")] || !p->port
        || p->port > 65535 || !p->host[0]
        || p->host[strspn(
            p->host,
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-")]
        || !connection_remote_path_valid(p->folder)) {
        return 0;
    }
    return 1;
}

int
connection_profile_count(void)
{
    return g_count;
}

const ConnectionProfile *
connection_profile_at(int index)
{
    return index >= 0 && index < g_count ? &g_profiles[index] : NULL;
}

const ConnectionProfile *
connection_profile_find(unsigned long id)
{
    int i;

    for (i = 0; i < g_count; i++) {
        if (g_profiles[i].id == id) return &g_profiles[i];
    }
    return NULL;
}

static int
read_field(ConnectionProfile *profile, const char *key, const char *value)
{
    char *out, *end;
    unsigned long port;
    size_t capacity;

    if (!strcmp(key, "name")) {
        out = profile->name;
        capacity = sizeof(profile->name);
    } else if (!strcmp(key, "type")) {
        out = profile->type;
        capacity = sizeof(profile->type);
    } else if (!strcmp(key, "host")) {
        out = profile->host;
        capacity = sizeof(profile->host);
    } else if (!strcmp(key, "folder")) {
        out = profile->folder;
        capacity = sizeof(profile->folder);
    } else if (!strcmp(key, "user")) {
        out = profile->user;
        capacity = sizeof(profile->user);
    } else if (!strcmp(key, "certificate")) {
        out = profile->certificate;
        capacity = sizeof(profile->certificate);
    } else if (!strcmp(key, "port")) {
        port = read_id(value, &end);
        if (port == 0 || port > 65535 || *end) return EINVAL;
        profile->port = (unsigned)port;
        return 0;
    } else if (!strcmp(key, "skip_certificate")) {
        if (strcmp(value, "0") && strcmp(value, "1")) return EINVAL;
        profile->skip_certificate = value[0] == '1';
        return 0;
    } else {
        return EINVAL;
    }
    if (strlen(value) >= capacity) return ENAMETOOLONG;
    strcpy(out, value);
    return 0;
}

static int
read_profile(ConnectionProfile *p)
{
    ConnectionProfile *profiles;

    if (!p->id) return 0;
    if (!profile_valid(p) || connection_profile_find(p->id)
        || g_count == CONNECTION_PROFILE_MAX || p->id >= g_next) {
        return EINVAL;
    }
    profiles = realloc(g_profiles, (size_t)(g_count + 1) * sizeof(*profiles));
    if (profiles == NULL) return ENOMEM;
    g_profiles = profiles;
    g_profiles[g_count++] = *p;
    return 0;
}

static int
load_profiles(FILE *file)
{
    ConnectionProfile p;
    char line[300], *eq, *end;
    int version, err;
    size_t n;

    memset(&p, 0, sizeof(p));
    version = 0;
    while (fgets(line, sizeof(line), file)) {
        n = strcspn(line, "\r\n");
        if (n == sizeof(line) - 1) return ENAMETOOLONG;
        line[n] = '\0';
        if (!line[0] || line[0] == ';' || line[0] == '#') continue;
        if (!version) {
            if (strcmp(line, PROFILE_VERSION) != 0) return EINVAL;
            version = 1;
        } else if (version == 1) {
            if (strncmp(line, "next=", 5) != 0) return EINVAL;
            g_next = read_id(line + 5, &end);
            if (g_next == 0 || *end) return EINVAL;
            version = 2;
        } else if (strncmp(line, "[connection ", 12) == 0) {
            err = read_profile(&p);
            if (err) return err;
            memset(&p, 0, sizeof(p));
            p.id = read_id(line + 12, &end);
            if (!p.id || strcmp(end, "]") != 0) return EINVAL;
        } else {
            eq = strchr(line, '=');
            if (!p.id || eq == NULL) return EINVAL;
            *eq++ = '\0';
            err = read_field(&p, line, eq);
            if (err) return err;
        }
    }
    if (ferror(file)) return errno ? errno : EIO;
    return version == 2 ? read_profile(&p) : EINVAL;
}

int
connection_profiles_load(void)
{
    char path[PLAT_PATH_N], bak[PLAT_PATH_N];
    FILE *file;
    unsigned long started;
    int err;

    free(g_profiles);
    g_profiles = NULL;
    g_count = 0;
    g_next = 1;
    started = plat_msec();
    err = store_path("CONNECT.INI", path);
    if (!err) {
        err = store_path("CONNECT.BAK", bak);
    }
    if (!err) {
        file = fopen(path, "r");
        if (file == NULL && errno == ENOENT) {
            file = fopen(bak, "r");
        }
        if (file != NULL) {
            err = load_profiles(file);
            fclose(file);
        } else if (errno != ENOENT) {
            err = errno ? errno : EIO;
        }
    }
    if (err) {
        free(g_profiles);
        g_profiles = NULL;
        g_count = 0;
        g_next = 1;
    }
    g_load_error = err;
    plat_log_step(started, "connections load CONNECT.INI: %d profiles, error %d (%s)",
                  g_count, err, err ? strerror(err) : "ok");
    return err;
}

static int
write_profiles(const ConnectionProfile *update, unsigned long remove_id,
               unsigned long next)
{
    char path[PLAT_PATH_N], tmp[PLAT_PATH_N], bak[PLAT_PATH_N];
    const ConnectionProfile *p;
    FILE *file;
    int i, err, moved, found;

    err = store_path("CONNECT.INI", path);
    if (!err) {
        err = store_path("CONNECT.TMP", tmp);
    }
    if (!err) {
        err = store_path("CONNECT.BAK", bak);
    }
    if (err) return err;
    file = fopen(tmp, "w");
    if (!file) return errno ? errno : EIO;

    err = 0;
    found = 0;
    if (fprintf(file, PROFILE_VERSION "\nnext=%lu\n", next) < 0) {
        err = errno ? errno : EIO;
    }
    for (i = 0; i <= g_count && !err; i++) {
        p = connection_profile_at(i);
        if (p && p->id == remove_id) continue;
        if (update && ((p && p->id == update->id) || (!p && !found))) {
            p = update;
            found = 1;
        }
        if (p
            && fprintf(file,
                       "\n[connection %lu]\nname=%s\ntype=%s\nhost=%s\n"
                       "port=%u\nfolder=%s\nuser=%s\n",
                       p->id, p->name, p->type, p->host, p->port, p->folder, p->user)
                   < 0) {
            err = errno ? errno : EIO;
        }
        if (!err && p && p->skip_certificate
            && fprintf(file, "skip_certificate=1\n") < 0) {
            err = errno ? errno : EIO;
        }
        if (!err && p && p->certificate[0]
            && fprintf(file, "certificate=%s\n", p->certificate) < 0) {
            err = errno ? errno : EIO;
        }
    }
    if (fclose(file) != 0 && !err) {
        err = errno ? errno : EIO;
    }
    moved = 0;
    if (!err) {
        if (rename(path, bak) == 0) {
            moved = 1;
        } else if (errno == EACCES || errno == EEXIST) {
            if (remove(bak) == 0 && rename(path, bak) == 0) {
                moved = 1;
            } else {
                err = errno ? errno : EIO;
            }
        } else if (errno != ENOENT) {
            err = errno ? errno : EIO;
        }
    }
    if (!err && rename(tmp, path) != 0) {
        err = errno ? errno : EIO;
    }
    if (err) {
        if (moved) {
            rename(bak, path);
        }
        remove(tmp);
    } else {
        remove(bak);
    }
    return err;
}

int
connection_profile_save(const ConnectionProfile *profile)
{
    ConnectionProfile copy;
    ConnectionProfile *expanded;
    const ConnectionProfile *old;
    unsigned long next, started;
    int err;

    if (g_load_error) return g_load_error;
    if (!profile_valid(profile)) return EINVAL;
    copy = *profile;
    old = connection_profile_find(copy.id);
    next = g_next;
    if (copy.id == 0) {
        if (g_count == CONNECTION_PROFILE_MAX || next == PROFILE_ID_MAX) return ENOSPC;
        copy.id = next++;
    } else if (!old) {
        return ENOENT;
    }
    started = plat_msec();
    expanded = NULL;
    err = 0;
    if (old == NULL) {
        expanded = malloc((size_t)(g_count + 1) * sizeof(*expanded));
        if (expanded == NULL) {
            err = ENOMEM;
        }
    }
    if (!err) {
        err = write_profiles(&copy, 0, next);
    }
    if (!err) {
        if (old) {
            g_profiles[old - g_profiles] = copy;
        } else {
            if (g_count > 0) {
                memcpy(expanded, g_profiles, (size_t)g_count * sizeof(*expanded));
            }
            free(g_profiles);
            g_profiles = expanded;
            g_profiles[g_count++] = copy;
        }
        g_next = next;
    } else {
        free(expanded);
    }
    plat_log_step(started, "connections save CONNECT.INI: profile %lu, error %d (%s)",
                  copy.id, err, err ? strerror(err) : "ok");
    return err;
}

int
connection_profile_delete(unsigned long id)
{
    const ConnectionProfile *old;
    unsigned long started;
    int i, err;

    if (g_load_error) return g_load_error;
    old = connection_profile_find(id);
    if (old == NULL) return ENOENT;
    started = plat_msec();
    err = write_profiles(NULL, id, g_next);
    if (!err) {
        i = (int)(old - g_profiles);
        g_count--;
        memmove(&g_profiles[i], &g_profiles[i + 1],
                (size_t)(g_count - i) * sizeof(g_profiles[0]));
        if (g_count == 0) {
            free(g_profiles);
            g_profiles = NULL;
        }
    }
    plat_log_step(started, "connections delete CONNECT.INI: profile %lu, error %d (%s)",
                  id, err, err ? strerror(err) : "ok");
    return err;
}
