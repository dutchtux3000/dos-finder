#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "host/document.h"
#include "net/ftp.h"
#include "platform/plat.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

#define DOC_MAX 32
#define READER_MAX 16
#define APP_READER_MAX 8

typedef struct Doc {
    int used;
    int refs;
    int prepared;
    int readonly_file;
    int app_refs;
    int last_error;
    uint32_t kind;
    uint32_t flags;
    uint32_t app;
    uint32_t cookie;
    uint32_t parent;
    int64_t size_bytes;
    int64_t mtime;
    char name[FS_NAME_N];
    char extension[16];
    char location[FS_PATH_N];
    char logical[FS_PATH_N];
    char snapshot[FS_PATH_N];
    char folder[CONNECTION_PATH_N];
    char remote[FTP_FILE_PATH_N];
    unsigned long remote_size;
    uint32_t app_readers[APP_READER_MAX];
} Doc;

typedef struct Reader {
    int used;
    uint32_t doc;
    FILE *fp;
} Reader;

static Doc *g_docs[DOC_MAX];
static Reader g_readers[READER_MAX];
static FinderDocFetch g_fetch;

static void
copy_cap(char *dst, int n, const char *src)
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

static void
extension_of(const char *name, char *ext, int n)
{
    const char *dot;
    int i, len;

    if (ext == NULL || n < 2) {
        return;
    }
    ext[0] = '\0';
    if (name == NULL) {
        return;
    }
    dot = strrchr(name, '.');
    if (dot == NULL || dot == name || dot[1] == '\0') {
        return;
    }
    len = (int)strlen(dot + 1);
    if (len > 12 || len >= n) {
        return;
    }
    for (i = 0; i < len; i++) {
        ext[i] = (char)toupper((unsigned char)dot[i + 1]);
    }
    ext[len] = '\0';
}

static Doc *
doc_at(uint32_t handle)
{
    if (handle == 0 || handle > DOC_MAX) {
        return NULL;
    }
    return g_docs[handle - 1];
}

static int
prefix_path(const char *path, const char *prefix)
{
    size_t n;

    if (path == NULL || prefix == NULL || prefix[0] == '\0') {
        return 0;
    }
    n = strlen(prefix);
    if (strncasecmp(path, prefix, n) != 0) {
        return 0;
    }
    return path[n] == '/';
}

static Doc *
alloc_doc(uint32_t *handle)
{
    Doc *doc;
    int i;

    *handle = 0;
    for (i = 0; i < DOC_MAX; i++) {
        if (g_docs[i] == NULL) {
            break;
        }
    }
    if (i == DOC_MAX) {
        return NULL;
    }
    doc = (Doc *)calloc(1, sizeof(*doc));
    if (doc == NULL) {
        return NULL;
    }
    doc->used = 1;
    doc->refs = 1;
    doc->size_bytes = -1;
    doc->mtime = -1;
    g_docs[i] = doc;
    *handle = (uint32_t)(i + 1);
    return doc;
}

static void
fill_name(Doc *doc, const char *logical, const char *fallback)
{
    if (fs_basename(logical, doc->name, (int)sizeof(doc->name)) != 0
        || doc->name[0] == '\0') {
        copy_cap(doc->name, (int)sizeof(doc->name), fallback);
    }
    extension_of(doc->name, doc->extension, (int)sizeof(doc->extension));
}

static void
local_flags(Doc *doc)
{
    char host[PLAT_PATH_N];
    struct stat st;

    doc->flags = DF_APP_DOC_SAVE_AS;
    if (plat_host_path(doc->logical, host, (int)sizeof(host)) != 0) {
        return;
    }
    if (stat(host, &st) != 0 || !S_ISREG(st.st_mode)) {
        return;
    }
    doc->size_bytes = (int64_t)st.st_size;
    doc->mtime = (int64_t)st.st_mtime;
    if (access(host, W_OK) == 0) {
        doc->flags |= DF_APP_DOC_SAVE;
    }
}

static void
zip_flags(Doc *doc)
{
    int is_dir, err;
    unsigned long size, mtime;

    doc->flags = DF_APP_DOC_SAVE_AS;
    is_dir = 0;
    size = 0;
    mtime = 0;
    err = fs_zip_stat(doc->logical, &is_dir, &size, &mtime);
    if (err != 0) {
        doc->last_error = err;
        return;
    }
    if (is_dir) {
        doc->last_error = EISDIR;
        return;
    }
    doc->size_bytes = (int64_t)size;
    if (mtime != 0) {
        doc->mtime = (int64_t)mtime;
    }
    if (fs_zip_writable(doc->logical)) {
        doc->flags |= DF_APP_DOC_SAVE;
    }
}

static uint32_t
parent_snapshot(const char *logical)
{
    uint32_t found;
    size_t best, n;
    int i;

    found = 0;
    best = 0;
    for (i = 0; i < DOC_MAX; i++) {
        if (g_docs[i] == NULL || g_docs[i]->snapshot[0] == '\0') {
            continue;
        }
        if (!prefix_path(logical, g_docs[i]->snapshot)) {
            continue;
        }
        n = strlen(g_docs[i]->snapshot);
        if (n > best) {
            best = n;
            found = (uint32_t)(i + 1);
        }
    }
    return found;
}

static void
init_document(Doc *doc, const char *logical)
{
    Doc *parent;
    uint32_t parent_handle;
    char inner[FS_PATH_N];
    size_t n;

    copy_cap(doc->logical, (int)sizeof(doc->logical), logical);
    copy_cap(doc->location, (int)sizeof(doc->location), logical);
    fill_name(doc, logical, logical);
    parent_handle = 0;
    if (fs_zip_is_inside(logical)) {
        parent_handle = parent_snapshot(logical);
    }
    if (parent_handle != 0) {
        parent = doc_at(parent_handle);
        doc->kind = DF_APP_SOURCE_REMOTE_ZIP;
        doc->flags = DF_APP_DOC_SAVE_AS;
        doc->parent = parent_handle;
        parent->refs++;
        n = strlen(parent->snapshot);
        copy_cap(inner, (int)sizeof(inner), logical + n + 1);
        if (parent->location[0] != '\0'
            && (int)strlen(parent->location) + 1 + (int)strlen(inner) < FS_PATH_N) {
            copy_cap(doc->location, (int)sizeof(doc->location), parent->location);
            if (inner[0] != '\0') {
                strcat(doc->location, "/");
                strcat(doc->location, inner);
            }
        }
        zip_flags(doc);
        doc->flags = DF_APP_DOC_SAVE_AS;
        doc->kind = DF_APP_SOURCE_REMOTE_ZIP;
    } else if (fs_zip_is_inside(logical)) {
        doc->kind = DF_APP_SOURCE_ZIP;
        zip_flags(doc);
    } else {
        doc->kind = DF_APP_SOURCE_LOCAL;
        local_flags(doc);
    }
}

uint32_t
finder_document_open(const char *logical)
{
    Doc *doc;
    uint32_t handle;

    if (logical == NULL || logical[0] == '\0') {
        return 0;
    }
    doc = alloc_doc(&handle);
    if (doc == NULL) {
        return 0;
    }
    init_document(doc, logical);
    return handle;
}

uint32_t
finder_document_open_remote(const char *location, const char *folder,
                            const char *remote, const char *name, unsigned long size,
                            unsigned long mtime)
{
    Doc *doc;
    uint32_t handle;

    if (location == NULL || location[0] == '\0' || folder == NULL || remote == NULL
        || name == NULL || name[0] == '\0') {
        return 0;
    }
    if ((int)strlen(folder) >= CONNECTION_PATH_N
        || (int)strlen(remote) >= FTP_FILE_PATH_N) {
        return 0;
    }
    doc = alloc_doc(&handle);
    if (doc == NULL) {
        return 0;
    }
    doc->kind = DF_APP_SOURCE_REMOTE;
    doc->flags = DF_APP_DOC_SAVE_AS;
    doc->size_bytes = (int64_t)size;
    doc->remote_size = size;
    if (mtime != 0) {
        doc->mtime = (int64_t)mtime;
    }
    copy_cap(doc->location, (int)sizeof(doc->location), location);
    copy_cap(doc->logical, (int)sizeof(doc->logical), location);
    copy_cap(doc->name, (int)sizeof(doc->name), name);
    copy_cap(doc->folder, (int)sizeof(doc->folder), folder);
    copy_cap(doc->remote, (int)sizeof(doc->remote), remote);
    extension_of(name, doc->extension, (int)sizeof(doc->extension));
    return handle;
}

static int
create_exclusive(const char *ext, char *logical, char *host)
{
    static unsigned long serial;
    char dir[FS_PATH_N], name[16];
    int tries, fd, err;

    fs_temp_directory(dir, (int)sizeof(dir));
    if (ext == NULL || ext[0] != '.') {
        ext = ".TMP";
    }
    for (tries = 0; tries < 256; tries++) {
        snprintf(name, sizeof(name), "~F%05lX%s", (++serial) & 0xfffffUL, ext);
        err = fs_join(logical, FS_PATH_N, dir, name);
        if (err == 0) {
            err = plat_host_path(logical, host, PLAT_PATH_N);
        }
        if (err != 0) {
            errno = err > 0 ? err : EINVAL;
            return -1;
        }
        fd = open(host, O_CREAT | O_EXCL | O_WRONLY | O_BINARY, 0600);
        if (fd >= 0 || errno != EEXIST) {
            return fd;
        }
    }
    errno = EEXIST;
    return -1;
}

static void
remove_snapshot(Doc *doc)
{
    char host[PLAT_PATH_N];
    int err;

    if (doc->snapshot[0] == '\0') {
        return;
    }
    err = plat_host_path(doc->snapshot, host, (int)sizeof(host));
    if (err == 0 && doc->readonly_file) {
        plat_set_readonly(host, 0);
    }
    if (err == 0 && unlink(host) != 0) {
        err = errno ? errno : EIO;
    }
    plat_log("document cleanup %s: error %d (%s)", doc->snapshot, err,
             err ? fs_err_text(err) : "ok");
    doc->snapshot[0] = '\0';
    doc->readonly_file = 0;
    doc->prepared = 0;
}

static void destroy_doc(uint32_t handle);

static int
release_handle(uint32_t handle)
{
    Doc *doc;

    doc = doc_at(handle);
    if (doc == NULL) {
        return -1;
    }
    if (doc->refs > 0) {
        doc->refs--;
    }
    if (doc->refs > 0) {
        return 0;
    }
    destroy_doc(handle);
    return 0;
}

static void
destroy_doc(uint32_t handle)
{
    Doc *doc;
    uint32_t parent;
    int i;

    doc = doc_at(handle);
    if (doc == NULL) {
        return;
    }
    g_docs[handle - 1] = NULL;
    for (i = 0; i < READER_MAX; i++) {
        if (g_readers[i].used && g_readers[i].doc == handle
            && g_readers[i].fp != NULL) {
            fclose(g_readers[i].fp);
            g_readers[i].fp = NULL;
            g_readers[i].used = 0;
            g_readers[i].doc = 0;
        }
    }
    remove_snapshot(doc);
    parent = doc->parent;
    free(doc);
    if (parent != 0) {
        release_handle(parent);
    }
}

static int
prepare_local(Doc *doc)
{
    char host[PLAT_PATH_N];
    struct stat st;
    int err;

    err = plat_host_path(doc->logical, host, (int)sizeof(host));
    if (err != 0) {
        return err == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : err;
    }
    if (stat(host, &st) != 0) {
        return errno ? errno : ENOENT;
    }
    if (S_ISDIR(st.st_mode)) {
        return EISDIR;
    }
    doc->size_bytes = (int64_t)st.st_size;
    doc->mtime = (int64_t)st.st_mtime;
    return 0;
}

static int
prepare_zip(Doc *doc)
{
    int err;

    err = fs_zip_extract_temp(doc->logical, doc->snapshot, (int)sizeof(doc->snapshot));
    if (err != 0) {
        doc->snapshot[0] = '\0';
        return err;
    }
    return 0;
}

static int
prepare_remote(Doc *doc, FsHooks *hooks)
{
    char logical[FS_PATH_N], host[PLAT_PATH_N], ext[8];
    FILE *file;
    int fd, err;

    ext[0] = '\0';
    fs_temp_extension(doc->name, ext, (int)sizeof(ext));
    if (ext[0] == '\0') {
        copy_cap(ext, (int)sizeof(ext), ".TMP");
    }
    fd = create_exclusive(ext, logical, host);
    if (fd < 0) {
        return errno ? errno : EIO;
    }
    file = fdopen(fd, "wb");
    if (file == NULL) {
        err = errno ? errno : EIO;
        close(fd);
        unlink(host);
        return err;
    }
    err = 0;
    if (g_fetch == NULL) {
        err = FS_ERR_ORIGIN;
    } else {
        err = g_fetch(doc->folder, doc->remote, doc->remote_size, logical, file, hooks);
    }
    if (fclose(file) != 0 && err == 0) {
        err = errno ? errno : EIO;
    }
    if (err != 0) {
        unlink(host);
        return err;
    }
    copy_cap(doc->snapshot, (int)sizeof(doc->snapshot), logical);
    return 0;
}

int
finder_document_prepare(uint32_t handle, FsHooks *hooks)
{
    Doc *doc;
    unsigned long started;
    int err;

    doc = doc_at(handle);
    if (doc == NULL) {
        return EINVAL;
    }
    if (doc->prepared) {
        return 0;
    }
    started = plat_msec();
    plat_log("document prepare %s kind %lu", doc->location, (unsigned long)doc->kind);
    doc->last_error = 0;
    if (doc->kind == DF_APP_SOURCE_LOCAL) {
        err = prepare_local(doc);
    } else if (doc->kind == DF_APP_SOURCE_REMOTE) {
        err = prepare_remote(doc, hooks);
    } else {
        err = prepare_zip(doc);
    }
    if (err != 0) {
        doc->snapshot[0] = '\0';
        doc->prepared = 0;
    } else {
        doc->prepared = 1;
    }
    doc->last_error = err;
    plat_log_step(started, "document prepare %s: error %d (%s)", doc->location, err,
                  err ? fs_err_text(err) : "ok");
    return err;
}

int
finder_document_read_path(uint32_t handle, char *out, int n)
{
    Doc *doc;
    const char *path;

    if (out == NULL || n < 2) {
        return -1;
    }
    out[0] = '\0';
    doc = doc_at(handle);
    if (doc == NULL || !doc->prepared) {
        return -1;
    }
    path = doc->snapshot[0] != '\0' ? doc->snapshot : doc->logical;
    if ((int)strlen(path) >= n) {
        return -1;
    }
    memcpy(out, path, strlen(path) + 1);
    return 0;
}

int
finder_document_logical_path(uint32_t handle, char *out, int n)
{
    Doc *doc = doc_at(handle);

    if (!doc || !out || n < 1 || strlen(doc->logical) >= (size_t)n) return -1;
    strcpy(out, doc->logical);
    return 0;
}

int
finder_document_is_snapshot(uint32_t handle)
{
    Doc *doc;

    doc = doc_at(handle);
    return doc != NULL && doc->prepared && doc->snapshot[0] != '\0';
}

int
finder_document_file_size(uint32_t handle, unsigned long *out)
{
    char path[FS_PATH_N], host[PLAT_PATH_N];
    struct stat st;

    if (out == NULL
        || finder_document_read_path(handle, path, (int)sizeof(path)) != 0) {
        return -1;
    }
    if (plat_host_path(path, host, (int)sizeof(host)) != 0 || stat(host, &st) != 0) {
        return -1;
    }
    if (st.st_size < 0) {
        return -1;
    }
    *out = (unsigned long)st.st_size;
    return 0;
}

int
finder_document_error(uint32_t handle)
{
    Doc *doc;

    doc = doc_at(handle);
    return doc == NULL ? EINVAL : doc->last_error;
}

void
finder_document_mark_readonly(uint32_t handle)
{
    Doc *doc;

    doc = doc_at(handle);
    if (doc != NULL && doc->snapshot[0] != '\0') {
        doc->readonly_file = 1;
    }
}

int
finder_document_info(uint32_t handle, DfAppDocumentInfo *info)
{
    Doc *doc;
    uint32_t have;

    if (info == NULL || info->size < sizeof(*info)) {
        return EINVAL;
    }
    doc = doc_at(handle);
    if (doc == NULL) {
        return EINVAL;
    }
    have = info->size;
    memset(info, 0, sizeof(*info));
    info->size = have;
    info->source = doc->kind;
    info->flags = doc->flags;
    info->size_bytes = doc->size_bytes;
    info->mtime = doc->mtime;
    copy_cap(info->name, (int)sizeof(info->name), doc->name);
    copy_cap(info->extension, (int)sizeof(info->extension), doc->extension);
    copy_cap(info->location, (int)sizeof(info->location), doc->location);
    if (doc->size_bytes < 0 && doc->kind != DF_APP_SOURCE_REMOTE) {
        if (doc->last_error != 0) {
            return doc->last_error;
        }
        if (doc->kind == DF_APP_SOURCE_LOCAL) {
            return prepare_local(doc);
        }
        return ENOENT;
    }
    return 0;
}

int
finder_document_retain(uint32_t handle)
{
    Doc *doc;

    doc = doc_at(handle);
    if (doc == NULL) {
        return -1;
    }
    doc->refs++;
    return 0;
}

int
finder_document_retain_app(uint32_t handle, uint32_t app, uint32_t cookie)
{
    Doc *doc;
    int err;

    err = finder_document_retain(handle);
    if (err != 0) {
        return err;
    }
    doc = doc_at(handle);
    doc->app = app;
    if (cookie != 0) {
        doc->cookie = cookie;
        doc->app_refs++;
    }
    return 0;
}

int
finder_document_release(uint32_t handle)
{
    if (doc_at(handle) == NULL) {
        return -1;
    }
    return release_handle(handle);
}

int
finder_document_release_during(uint32_t handle, uint32_t cookie)
{
    Doc *doc;

    doc = doc_at(handle);
    if (doc == NULL) {
        return -1;
    }
    if (cookie != 0 && doc->cookie == cookie && doc->app_refs > 0) {
        doc->app_refs--;
    }
    return release_handle(handle);
}

uint32_t
finder_document_open_read(uint32_t handle)
{
    Doc *doc;
    char path[FS_PATH_N], host[PLAT_PATH_N];
    FILE *fp;
    int i, err;

    doc = doc_at(handle);
    if (doc == NULL) {
        return 0;
    }
    err = finder_document_prepare(handle, NULL);
    if (err != 0) {
        return 0;
    }
    if (finder_document_read_path(handle, path, (int)sizeof(path)) != 0
        || plat_host_path(path, host, (int)sizeof(host)) != 0) {
        doc->last_error = EIO;
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        doc->last_error = errno ? errno : ENOENT;
        return 0;
    }
    for (i = 0; i < READER_MAX; i++) {
        if (!g_readers[i].used) {
            break;
        }
    }
    if (i == READER_MAX) {
        fclose(fp);
        doc->last_error = EMFILE;
        return 0;
    }
    g_readers[i].used = 1;
    g_readers[i].doc = handle;
    g_readers[i].fp = fp;
    doc->refs++;
    return (uint32_t)(i + 1);
}

FILE *
finder_document_reader_file(uint32_t reader)
{
    Reader *slot;

    if (reader == 0 || reader > READER_MAX) {
        return NULL;
    }
    slot = &g_readers[reader - 1];
    if (!slot->used) {
        return NULL;
    }
    return slot->fp;
}

int
finder_document_read(uint32_t reader, void *buf, uint32_t n)
{
    Reader *slot;
    size_t got;

    if (reader == 0 || reader > READER_MAX || buf == NULL) {
        return -1;
    }
    slot = &g_readers[reader - 1];
    if (!slot->used || slot->fp == NULL) {
        return -1;
    }
    if (n == 0) {
        return 0;
    }
    if (n > (uint32_t)INT_MAX) {
        return -1;
    }
    got = fread(buf, 1, (size_t)n, slot->fp);
    if (ferror(slot->fp)) {
        return -1;
    }
    return (int)got;
}

int
finder_document_seek(uint32_t reader, int32_t offset, int whence)
{
    Reader *slot;

    if (reader == 0 || reader > READER_MAX) {
        return -1;
    }
    if (whence != SEEK_SET && whence != SEEK_CUR && whence != SEEK_END) {
        return -1;
    }
    slot = &g_readers[reader - 1];
    if (!slot->used || slot->fp == NULL) {
        return -1;
    }
    if (fseek(slot->fp, (long)offset, whence) != 0) {
        return -1;
    }
    return 0;
}

void
finder_document_close(uint32_t reader)
{
    Reader *slot;
    Doc *doc;
    uint32_t handle;
    int i;

    if (reader == 0 || reader > READER_MAX) {
        return;
    }
    slot = &g_readers[reader - 1];
    if (!slot->used) {
        return;
    }
    handle = slot->doc;
    if (slot->fp != NULL) {
        fclose(slot->fp);
    }
    slot->fp = NULL;
    slot->used = 0;
    slot->doc = 0;
    doc = doc_at(handle);
    if (doc != NULL) {
        for (i = 0; i < APP_READER_MAX; i++) {
            if (doc->app_readers[i] == reader) {
                doc->app_readers[i] = 0;
            }
        }
    }
    release_handle(handle);
}

void
finder_document_tag_reader(uint32_t reader, uint32_t app, uint32_t cookie)
{
    Reader *slot;
    Doc *doc;
    int i;

    if (reader == 0 || reader > READER_MAX) {
        return;
    }
    slot = &g_readers[reader - 1];
    doc = doc_at(slot->doc);
    if (doc == NULL) {
        return;
    }
    doc->app = app;
    if (cookie == 0) {
        return;
    }
    doc->cookie = cookie;
    for (i = 0; i < APP_READER_MAX; i++) {
        if (doc->app_readers[i] == 0) {
            doc->app_readers[i] = reader;
            return;
        }
    }
}

void
finder_document_set_fetch(FinderDocFetch fetch)
{
    g_fetch = fetch;
}

void
finder_document_fail_open(uint32_t cookie)
{
    Doc *doc;
    uint32_t reader;
    int i, r;

    if (cookie == 0) {
        return;
    }
    for (i = 0; i < DOC_MAX; i++) {
        doc = g_docs[i];
        if (doc == NULL || doc->cookie != cookie) {
            continue;
        }
        for (r = 0; r < APP_READER_MAX; r++) {
            reader = doc->app_readers[r];
            doc->app_readers[r] = 0;
            if (reader != 0) {
                finder_document_close(reader);
            }
        }
        doc = g_docs[i];
        while (doc != NULL && doc->app_refs > 0) {
            doc->app_refs--;
            release_handle((uint32_t)(i + 1));
            doc = g_docs[i];
        }
    }
}

void
finder_document_release_app(uint32_t app)
{
    int i;

    if (app == 0) {
        return;
    }
    for (i = 0; i < DOC_MAX; i++) {
        while (g_docs[i] != NULL && g_docs[i]->app == app) {
            release_handle((uint32_t)(i + 1));
        }
    }
}

void ui_error(const char *message);
int ui_confirm(const char *msg, const char *cancel, const char *ok);
int fileui_pick_save(char *out, int n, const char *defname);

#define SAVE_MAX 4

typedef struct Save {
    int used;
    int failed;
    int reported;
    int existed;
    int zip;
    int64_t seen_mtime;
    int64_t seen_size;
    char dest[FS_PATH_N];
    char stage_logical[FS_PATH_N];
    char stage_host[PLAT_PATH_N];
    char archive[FS_PATH_N];
    FILE *fp;
    uint32_t wrote;
} Save;

static Save g_saves[SAVE_MAX];
static int g_save_fault;
static char g_save_message[FS_PATH_N + 40];

static void
save_report(Save *save, const char *text)
{
    copy_cap(g_save_message, (int)sizeof(g_save_message), text);
    if (save != NULL) {
        save->reported = 1;
    }
    if (text != NULL && text[0] != '\0') {
        ui_error(text);
    }
}

static void
save_clear(Save *save)
{
    if (save->fp != NULL) {
        fclose(save->fp);
        save->fp = NULL;
    }
    if (save->stage_host[0] != '\0') {
        unlink(save->stage_host);
        save->stage_host[0] = '\0';
    }
    save->used = 0;
}

static Save *
save_at(uint32_t handle)
{
    if (handle == 0 || handle > SAVE_MAX) {
        return NULL;
    }
    if (!g_saves[handle - 1].used) {
        return NULL;
    }
    return &g_saves[handle - 1];
}

static int
create_stage(const char *dir, char *logical, char *host)
{
    static unsigned long serial;
    char name[16];
    int tries, fd, err;

    for (tries = 0; tries < 256; tries++) {
        snprintf(name, sizeof(name), "~S%05lX.TMP", (++serial) & 0xfffffUL);
        err = fs_join(logical, FS_PATH_N, dir, name);
        if (err == 0) {
            err = plat_host_path(logical, host, PLAT_PATH_N);
        }
        if (err != 0) {
            errno = err > 0 ? err : EINVAL;
            return -1;
        }
        fd = open(host, O_CREAT | O_EXCL | O_WRONLY | O_BINARY, 0600);
        if (fd >= 0) {
            return fd;
        }
        if (errno != EEXIST) {
            return -1;
        }
    }
    errno = EEXIST;
    return -1;
}

static int
unused_recovery(const char *dir, char *logical, char *host)
{
    static unsigned long serial;
    char name[16];
    int tries, err;

    for (tries = 0; tries < 256; tries++) {
        snprintf(name, sizeof(name), "~R%05lX.REC", (++serial) & 0xfffffUL);
        err = fs_join(logical, FS_PATH_N, dir, name);
        if (err == 0) {
            err = plat_host_path(logical, host, PLAT_PATH_N);
        }
        if (err != 0) {
            return err > 0 ? err : EINVAL;
        }
        if (access(host, F_OK) != 0) {
            return 0;
        }
    }
    return EEXIST;
}

static int
publish_file(const char *stage_host, const char *dest_host, const char *recovery_host,
             int *kept)
{
    struct stat st;
    int saved, err;

    *kept = 0;
    saved = 0;
    err = 0;
    if (stat(dest_host, &st) == 0) {
        if (!S_ISREG(st.st_mode)) {
            return EINVAL;
        }
        if (rename(dest_host, recovery_host) != 0) {
            return errno ? errno : EIO;
        }
        saved = 1;
    } else if (errno != ENOENT) {
        return errno ? errno : EIO;
    }
    if (g_save_fault == FINDER_SAVE_FAULT_PUBLISH
        || g_save_fault == FINDER_SAVE_FAULT_ROLLBACK) {
        err = EIO;
    } else if (rename(stage_host, dest_host) != 0) {
        err = errno ? errno : EIO;
    }
    if (err == 0) {
        if (saved) {
            unlink(recovery_host);
        }
        return 0;
    }
    unlink(stage_host);
    if (!saved) {
        return err;
    }
    if (g_save_fault == FINDER_SAVE_FAULT_ROLLBACK
        || rename(recovery_host, dest_host) != 0) {
        *kept = 1;
        return err;
    }
    return err;
}

static int
snapshot_target(Save *save)
{
    char host[PLAT_PATH_N];
    struct stat st;
    int err;

    save->existed = 0;
    save->seen_mtime = -1;
    save->seen_size = -1;
    err =
        plat_host_path(save->zip ? save->archive : save->dest, host, (int)sizeof(host));
    if (err != 0) {
        return err == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : err;
    }
    if (stat(host, &st) != 0) {
        if (errno == ENOENT && !save->zip) {
            return 0;
        }
        return errno ? errno : ENOENT;
    }
    if (!S_ISREG(st.st_mode)) {
        return EISDIR;
    }
    save->existed = 1;
    save->seen_mtime = (int64_t)st.st_mtime;
    save->seen_size = (int64_t)st.st_size;
    return 0;
}

static int
target_changed(const Save *save)
{
    char host[PLAT_PATH_N];
    struct stat st;

    if (plat_host_path(save->zip ? save->archive : save->dest, host, (int)sizeof(host))
        != 0) {
        return 1;
    }
    if (stat(host, &st) != 0) {
        return save->existed || errno != ENOENT;
    }
    if (!save->existed || !S_ISREG(st.st_mode)) {
        return 1;
    }
    if ((int64_t)st.st_mtime != save->seen_mtime
        || (int64_t)st.st_size != save->seen_size) {
        return 1;
    }
    return 0;
}

void
finder_save_set_fault(int fault)
{
    g_save_fault = fault;
}

const char *
finder_save_message(void)
{
    return g_save_message;
}

uint32_t
finder_save_begin_to(uint32_t doc, const char *logical)
{
    Save *save;
    char dir[FS_PATH_N], base[FS_NAME_N];
    int i, fd, err;
    unsigned long started;

    (void)doc;
    g_save_message[0] = '\0';
    if (logical == NULL || logical[0] == '\0') {
        save_report(NULL, "The file could not be saved.");
        return 0;
    }
    started = plat_msec();
    for (i = 0; i < SAVE_MAX; i++) {
        if (!g_saves[i].used) {
            break;
        }
    }
    if (i == SAVE_MAX) {
        save_report(NULL, "There is not enough memory.");
        plat_log_step(started, "document save %s: error %d (%s)", logical, EMFILE,
                      fs_err_text(EMFILE));
        return 0;
    }
    save = &g_saves[i];
    memset(save, 0, sizeof(*save));
    copy_cap(save->dest, (int)sizeof(save->dest), logical);
    save->zip = fs_zip_is_inside(logical);
    if (save->zip) {
        if (!fs_zip_writable(logical)) {
            save_report(NULL, "That item is locked or not writable.");
            plat_log_step(started, "document save %s: error %d (%s)", logical, EACCES,
                          fs_err_text(EACCES));
            return 0;
        }
        if (!fs_zip_archive(logical, save->archive, (int)sizeof(save->archive))) {
            save_report(NULL, "The file could not be saved.");
            plat_log_step(started, "document save %s: error %d (%s)", logical, EINVAL,
                          fs_err_text(EINVAL));
            return 0;
        }
        err = snapshot_target(save);
        if (err != 0) {
            save_report(NULL, fs_err_text(err));
            plat_log_step(started, "document save %s: error %d (%s)", logical, err,
                          fs_err_text(err));
            return 0;
        }
        err = fs_parent(save->archive, dir, (int)sizeof(dir));
    } else {
        err = fs_parent(logical, dir, (int)sizeof(dir));
        if (err == 0 && fs_basename(logical, base, (int)sizeof(base)) == 0) {
            if (!fs_valid_name(dir, base)) {
                err = FS_ERR_BADNAME;
            }
        } else if (err == 0) {
            err = FS_ERR_BADNAME;
        }
        if (err == 0) {
            err = snapshot_target(save);
        }
        if (err == 0 && save->existed) {
            char host[PLAT_PATH_N];
            if (plat_host_path(logical, host, (int)sizeof(host)) != 0
                || access(host, W_OK) != 0) {
                err = EACCES;
            }
        }
    }
    if (err < 0) {
        err = EINVAL;
    }
    if (err != 0) {
        save_report(NULL, err == EACCES || err == FS_ERR_BADNAME
                              ? (err == EACCES ? "That item is locked or not writable."
                                               : "That name cannot be used.")
                              : fs_err_text(err));
        plat_log_step(started, "document save %s: error %d (%s)", logical, err,
                      fs_err_text(err));
        return 0;
    }
    fd = create_stage(dir, save->stage_logical, save->stage_host);
    if (fd < 0) {
        err = errno ? errno : EIO;
        save_report(NULL, "The file could not be saved.");
        plat_log_step(started, "document save %s: error %d (%s)", logical, err,
                      fs_err_text(err));
        return 0;
    }
    save->fp = fdopen(fd, "wb");
    if (save->fp == NULL) {
        err = errno ? errno : EIO;
        close(fd);
        unlink(save->stage_host);
        save_report(NULL, "The file could not be saved.");
        plat_log_step(started, "document save %s: error %d (%s)", logical, err,
                      fs_err_text(err));
        return 0;
    }
    save->used = 1;
    plat_log_step(started, "document save %s: error 0 (staging)", logical);
    return (uint32_t)(i + 1);
}

static int
confirm_replace(void)
{
    return ui_confirm("An item with that name already exists. Replace it?", "Cancel",
                      "OK")
           == 2;
}

static int
seed_name(uint32_t doc, char *name, int n)
{
    DfAppDocumentInfo info;

    if (n < 2) {
        return -1;
    }
    if (doc == 0) {
        copy_cap(name, n, "UNTITLED.TXT");
        return 0;
    }
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (finder_document_info(doc, &info) != 0 || info.name[0] == '\0') {
        copy_cap(name, n, "UNTITLED.TXT");
        return 0;
    }
    copy_cap(name, n, info.name);
    if (strchr(name, '.') == NULL && (int)strlen(name) < 9
        && n > (int)strlen(name) + 4) {
        strcat(name, ".TXT");
    }
    return 0;
}

uint32_t
finder_save_begin(uint32_t doc, uint32_t mode)
{
    DfAppDocumentInfo info;
    char picked[FS_PATH_N], name[FS_NAME_N];
    int remote;

    g_save_message[0] = '\0';
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    remote = 0;
    if (doc != 0 && finder_document_info(doc, &info) == 0) {
        remote = info.source == DF_APP_SOURCE_REMOTE
                 || info.source == DF_APP_SOURCE_REMOTE_ZIP;
    }
    if (mode == DF_APP_DOC_SAVE && doc != 0 && !remote) {
        if (info.location[0] == '\0' || (info.flags & DF_APP_DOC_SAVE) == 0) {
            save_report(NULL, "That item is locked or not writable.");
            return 0;
        }
        return finder_save_begin_to(doc, info.location);
    }
    seed_name(doc, name, (int)sizeof(name));
    if (!fileui_pick_save(picked, (int)sizeof(picked), name)) {
        return 0;
    }
    if (fs_exists(picked) && !confirm_replace()) {
        return 0;
    }
    return finder_save_begin_to(doc, picked);
}

int
finder_save_write(uint32_t handle, const void *buf, uint32_t n)
{
    Save *save;
    size_t put, want;

    save = save_at(handle);
    if (save == NULL || save->fp == NULL || (buf == NULL && n != 0)) {
        return -1;
    }
    if (save->failed) {
        return -1;
    }
    if (n == 0) {
        return 0;
    }
    want = (size_t)n;
    if (g_save_fault == FINDER_SAVE_FAULT_WRITE) {
        if (save->wrote > 0) {
            save->failed = 1;
            save_report(save, "The disk is full.");
            return -1;
        }
        if (want > 1) {
            want = 1;
        }
    }
    put = fwrite(buf, 1, want, save->fp);
    save->wrote += (uint32_t)put;
    if (put != want || g_save_fault == FINDER_SAVE_FAULT_WRITE) {
        save->failed = 1;
        save_report(save, "The disk is full.");
        return -1;
    }
    return (int)put;
}

static void
finish_log(const char *dest, unsigned long started, int err)
{
    plat_log_step(started, "document save %s: error %d (%s)",
                  dest != NULL ? dest : "(null)", err,
                  err == 0 ? "ok" : fs_err_text(err));
}

uint32_t
finder_save_commit(uint32_t handle)
{
    Save *save;
    Doc *saved_doc;
    char dest[FS_PATH_N], stage_host[PLAT_PATH_N], dest_host[PLAT_PATH_N];
    char recovery_logical[FS_PATH_N], recovery_host[PLAT_PATH_N];
    char zip_stage[FS_PATH_N], zip_stage_host[PLAT_PATH_N], dir[FS_PATH_N];
    char message[FS_PATH_N + 40];
    unsigned long started;
    uint32_t doc;
    int err, kept, rc;

    save = save_at(handle);
    if (save == NULL) {
        return 0;
    }
    started = plat_msec();
    copy_cap(dest, (int)sizeof(dest), save->dest);
    copy_cap(stage_host, (int)sizeof(stage_host), save->stage_host);
    err = 0;
    kept = 0;
    doc = 0;
    saved_doc = NULL;
    recovery_logical[0] = '\0';
    zip_stage[0] = '\0';
    zip_stage_host[0] = '\0';
    if (save->fp != NULL) {
        rc = fclose(save->fp);
        save->fp = NULL;
        if ((rc != 0 || g_save_fault == FINDER_SAVE_FAULT_CLOSE) && err == 0) {
            err = EIO;
            if (!save->reported) {
                save_report(save, "The disk is full.");
            }
        }
    }
    if (save->failed && err == 0) {
        err = EIO;
    }
    if (err == 0 && target_changed(save)) {
        if (ui_confirm("This file has changed since you started saving. Replace it?",
                       "Cancel", "OK")
            != 2) {
            save_clear(save);
            finish_log(dest, started, 0);
            plat_log("document save %s: cancelled after the destination changed", dest);
            return 0;
        }
    }
    /* Reserve the result before staging or replacing the destination.
     * Populate its metadata from the published file, including for Save As. */
    if (err == 0) {
        saved_doc = alloc_doc(&doc);
        if (saved_doc == NULL) {
            err = ENOMEM;
            save_report(save, "There is not enough memory.");
        }
    }
    if (err == 0 && save->zip) {
        if (g_save_fault == FINDER_SAVE_FAULT_MEMBER) {
            err = EIO;
        } else {
            err = fs_zip_stage_member(dest, stage_host, zip_stage,
                                      (int)sizeof(zip_stage));
        }
        if (err == 0) {
            err =
                plat_host_path(zip_stage, zip_stage_host, (int)sizeof(zip_stage_host));
            if (err == PLAT_ERR_SANDBOX) {
                err = FS_ERR_SANDBOX;
            }
        }
        if (err != 0 && !save->reported) {
            save_report(save, fs_err_text(err));
        }
    }
    /* Member bytes now live in the staged archive. A local save still
     * needs this content file for the publish rename. */
    if (save->zip && stage_host[0] != '\0') {
        unlink(stage_host);
        stage_host[0] = '\0';
        save->stage_host[0] = '\0';
    }
    if (err == 0) {
        if (save->zip) {
            err = plat_host_path(save->archive, dest_host, (int)sizeof(dest_host));
            if (err == 0) {
                err = fs_parent(save->archive, dir, (int)sizeof(dir));
            }
        } else {
            err = plat_host_path(dest, dest_host, (int)sizeof(dest_host));
            if (err == 0) {
                err = fs_parent(dest, dir, (int)sizeof(dir));
            }
        }
        if (err == PLAT_ERR_SANDBOX) {
            err = FS_ERR_SANDBOX;
        }
        if (err == 0) {
            err = unused_recovery(dir, recovery_logical, recovery_host);
        }
        if (err == 0) {
            err = publish_file(save->zip ? zip_stage_host : stage_host, dest_host,
                               recovery_host, &kept);
            if (err != 0 && kept) {
                snprintf(message, sizeof(message), "The previous copy is saved as %s.",
                         recovery_logical);
                save_report(save, message);
                plat_log("document save recovery %s", recovery_logical);
            } else if (err != 0 && !save->reported) {
                save_report(save, "The file could not be saved.");
            }
        } else if (!save->reported) {
            save_report(save, "The file could not be saved.");
        }
    }
    if (err != 0 && stage_host[0] != '\0') {
        unlink(stage_host);
        save->stage_host[0] = '\0';
    }
    if (err != 0 && zip_stage[0] != '\0') {
        if (zip_stage_host[0] == '\0'
            && plat_host_path(zip_stage, zip_stage_host, (int)sizeof(zip_stage_host))
                   != 0) {
            zip_stage_host[0] = '\0';
        }
        if (zip_stage_host[0] != '\0') {
            unlink(zip_stage_host);
        }
    }
    save->used = 0;
    save->fp = NULL;
    if (err != 0) {
        if (saved_doc != NULL) {
            release_handle(doc);
        }
        finish_log(dest, started, err);
        return 0;
    }
    init_document(saved_doc, dest);
    finish_log(dest, started, 0);
    return doc;
}

void
finder_save_abort(uint32_t handle)
{
    Save *save;
    char dest[FS_PATH_N];
    unsigned long started;

    save = save_at(handle);
    if (save == NULL) {
        return;
    }
    started = plat_msec();
    copy_cap(dest, (int)sizeof(dest), save->dest);
    save_clear(save);
    plat_log_step(started, "document save %s: aborted", dest);
}
