#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <curl/curl.h>
#include "fs/listing.h"
#include "net/curl_use.h"
#include "net/ftp.h"
#include "platform/ftp_net.h"
#include "platform/plat.h"

#ifdef __DJGPP__
#include "platform/curl_dxe.h"
#include "platform/dxe.h"
#include "platform/net_dxe_host.h"

static const CurlApi *g_curl;
static void *g_curl_image;
static int g_curl_refs;
static char *g_curl_errors[CURL_LAST];

#define CURL_CALL(name) g_curl->name
#else
#define CURL_CALL(name) curl_##name
#endif

#define CURL_ERROR_BASE 1200
#define FTP_CA_FILE "CACERT.PEM"

struct FtpSession {
    CURL *easy;
    ConnectionProfile profile;
};

typedef struct {
    FsHooks *hooks;
    FtpCommandHook command;
    const char *src, *dest;
    unsigned long size;
    int upload;
} TransferProgress;

typedef struct {
    FolderListing listing;
    char line[1024];
    size_t len;
    time_t now;
    int year;
    int skip, err;
} ListReader;

static int
curl_error(CURLcode code)
{
    if (code == CURLE_LOGIN_DENIED) return FTP_ERR_LOGIN;
    if (code == CURLE_ABORTED_BY_CALLBACK) return FS_ERR_CANCEL;
#ifdef __DJGPP__
    /* Callers may display the error after a failed open has unloaded curl. */
    if (code > CURLE_OK && code < CURL_LAST && g_curl_errors[code] == NULL) {
        g_curl_errors[code] = strdup(CURL_CALL(easy_strerror)(code));
    }
#endif
    return code ? CURL_ERROR_BASE + (int)code : 0;
}

const char *
ftp_error(int err)
{
    if (err == FTP_ERR_LOGIN) return "FTP login failed. The server denied access.";
    if (err == FTP_ERR_NETWORK) return ftp_network_error();
    if (err == FTP_ERR_WATT) {
        return "Watt-32 could not start. Check WATTCP.CFG and restart Finder.";
    }
    if (err == FTP_ERR_NETWORK_MODULE) return "Cannot load MODULES\\NETWORK.DXE.";
    if (err == FTP_ERR_CURL_MODULE) return "Cannot load MODULES\\CURL.DXE.";
    if (err == FTP_ERR_CA) return "Cannot read CACERT.PEM beside Finder.";
    if (err == FTP_ERR_CUSTOM_CA) {
        return "Cannot read the PEM file selected for this connection.";
    }
    if (err == FTP_ERR_CLOSED) return "This connection is closed.";
    if (err == FTP_ERR_TYPE) return "This connection type is not supported.";
    if (err == FS_ERR_CANCEL) return "Cancelled";
    if (err >= CURL_ERROR_BASE) {
#ifdef __DJGPP__
        err -= CURL_ERROR_BASE;
        if (err < CURL_LAST && g_curl_errors[err] != NULL) return g_curl_errors[err];
        return "FTP transfer library error.";
#else
        return CURL_CALL(easy_strerror)((CURLcode)(err - CURL_ERROR_BASE));
#endif
    }
    return err ? fs_err_text(err) : "ok";
}

static int
set_ca(CURL *easy, const char *certificate)
{
    char dir[PLAT_PATH_N], logical[FS_PATH_N], host[PLAT_PATH_N];
    unsigned long started;
    struct stat st;
    FILE *file;
    int err;

    if (certificate[0]) {
        started = plat_msec();
        plat_log("ftp certificate check begin path=%s", certificate);
        err = plat_host_path(certificate, host, sizeof(host));
        if (!err && stat(host, &st) != 0) {
            err = errno;
        }
        if (!err && !S_ISREG(st.st_mode)) {
            err = EINVAL;
        }
        if (!err) {
            file = fopen(host, "rb");
            if (file == NULL) {
                err = errno;
            } else if (fclose(file) != 0) {
                err = errno;
            }
        }
        plat_log_step(started, "ftp certificate check path=%s error=%d (%s)",
                      certificate, err, ftp_error(err));
        if (err) return FTP_ERR_CUSTOM_CA;
        return curl_error(CURL_CALL(easy_setopt)(easy, CURLOPT_CAINFO, host));
    }

    if (!plat_install_dir(dir, sizeof(dir))
        && !fs_join(logical, sizeof(logical), dir, FTP_CA_FILE)
        && !plat_host_path(logical, host, sizeof(host))) {
        file = fopen(host, "rb");
        if (file != NULL) {
            fclose(file);
            return curl_error(CURL_CALL(easy_setopt)(easy, CURLOPT_CAINFO, host));
        }
        if (errno != ENOENT) return FTP_ERR_CA;
    }
#ifdef __DJGPP__
    return FTP_ERR_CA;
#else
    (void)easy;
    return 0;
#endif
}

static int
curl_acquire(void)
{
    int err;
#ifdef __DJGPP__
    if (g_curl_refs != 0) {
        g_curl_refs++;
        return 0;
    }
    err = ftp_network_acquire();
    if (err) return err;
    err = net_dxe_open("CURL.DXE", ftp_network_image(), &g_curl_image);
    if (!err) {
        g_curl = dxe_sym(g_curl_image, "_finder_curl_api");
        if (g_curl == NULL) {
            net_dxe_log_api_error("CURL.DXE");
            err = FTP_ERR_CURL_MODULE;
        } else {
            err = curl_error(CURL_CALL(global_init)(CURL_GLOBAL_DEFAULT));
        }
    }
    if (err) {
        dxe_close(g_curl_image);
        g_curl_image = NULL;
        g_curl = NULL;
        ftp_network_release();
    } else {
        g_curl_refs = 1;
    }
#else
    static int initialized;

    err = ftp_network_acquire();
    if (!err && !initialized) {
        err = curl_error(CURL_CALL(global_init)(CURL_GLOBAL_DEFAULT));
        if (!err) {
            initialized = 1;
            atexit(CURL_CALL(global_cleanup));
        }
    }
#endif
    return err;
}

static void
curl_release(void)
{
#ifdef __DJGPP__
    if (--g_curl_refs == 0) {
        CURL_CALL(global_cleanup)();
        dxe_close(g_curl_image);
        g_curl_image = NULL;
        g_curl = NULL;
        ftp_network_release();
    }
#endif
}

int
finder_curl_acquire(const CurlApi **out)
{
    int err;

    err = curl_acquire();
    if (err) {
        return err;
    }
#ifdef __DJGPP__
    if (out != NULL) {
        *out = g_curl;
    }
#else
    {
        static CurlApi api;
        static int filled;

        if (!filled) {
            api.global_init = curl_global_init;
            api.global_cleanup = curl_global_cleanup;
            api.easy_init = curl_easy_init;
            api.easy_cleanup = curl_easy_cleanup;
            api.easy_getinfo = curl_easy_getinfo;
            api.easy_perform = curl_easy_perform;
            api.easy_setopt = curl_easy_setopt;
            api.easy_strerror = curl_easy_strerror;
            api.slist_append = curl_slist_append;
            api.slist_free_all = curl_slist_free_all;
            filled = 1;
        }
        if (out != NULL) {
            *out = &api;
        }
    }
#endif
    return 0;
}

const CurlWsApi *
finder_curl_websocket(void)
{
#ifdef __DJGPP__
    const CurlWsApi *api;

    if (!g_curl_refs) return NULL;
    api = dxe_sym_sized(g_curl_image, "_finder_curl_ws_api", sizeof(*api));
    return api && api->size >= sizeof(*api) ? api : NULL;
#else
    static const CurlWsApi api = FINDER_CURL_WS_INIT;

    return &api;
#endif
}

void
finder_curl_release(void)
{
    curl_release();
}

int
finder_curl_set_ca(void *easy)
{
    if (easy == NULL) {
        return FTP_ERR_NETWORK;
    }
    return set_ca((CURL *)easy, "");
}

int
ftp_open(const ConnectionProfile *profile, const char *password, FtpSession **out)
{
    FtpSession *session;
    int err, use_tls, verify;

    *out = NULL;
    use_tls = strcmp(profile->type, CONNECTION_TYPE_FTPS) == 0;
    if (!use_tls && strcmp(profile->type, CONNECTION_TYPE_FTP) != 0) {
        return FTP_ERR_TYPE;
    }
    session = calloc(1, sizeof(*session));
    if (session == NULL) return ENOMEM;
    err = curl_acquire();
    if (err) {
        free(session);
        return err;
    }
    session->easy = CURL_CALL(easy_init)();
    if (session->easy == NULL) {
        curl_release();
        free(session);
        return ENOMEM;
    }
    session->profile = *profile;
    verify = use_tls && !profile->skip_certificate;
    err = verify ? set_ca(session->easy, profile->certificate) : 0;
    if (!err) {
#define FTP_SET(opt, value) do { \
    if (!err) err = curl_error(CURL_CALL(easy_setopt)(session->easy, opt, value)); \
} while (0)
        FTP_SET(CURLOPT_PROTOCOLS_STR, "ftp");
        FTP_SET(CURLOPT_REDIR_PROTOCOLS_STR, "ftp");
        FTP_SET(CURLOPT_USE_SSL, (long)(use_tls ? CURLUSESSL_ALL : CURLUSESSL_NONE));
        if (use_tls) {
            FTP_SET(CURLOPT_FTPSSLAUTH, (long)CURLFTPAUTH_TLS);
            FTP_SET(CURLOPT_SSL_VERIFYPEER, verify ? 1L : 0L);
            FTP_SET(CURLOPT_SSL_VERIFYHOST, verify ? 2L : 0L);
        }
        FTP_SET(CURLOPT_FTP_SKIP_PASV_IP, 1L);
        FTP_SET(CURLOPT_CONNECTTIMEOUT, FTP_CONNECT_TIMEOUT_SEC);
        FTP_SET(CURLOPT_SERVER_RESPONSE_TIMEOUT, 15L);
        FTP_SET(CURLOPT_LOW_SPEED_LIMIT, 1L);
        FTP_SET(CURLOPT_LOW_SPEED_TIME, 30L);
#ifdef __DJGPP__
        if (use_tls) {
            FTP_SET(CURLOPT_IGNORE_CONTENT_LENGTH, 1L);
        }
#endif
        if (profile->user[0]) {
            FTP_SET(CURLOPT_USERNAME, profile->user);
            FTP_SET(CURLOPT_PASSWORD, password);
        }
#undef FTP_SET
    }
    if (err) {
        ftp_close(session);
        return err;
    }
    *out = session;
    return 0;
}

void
ftp_close(FtpSession *session)
{
    unsigned long started, id;

    if (session != NULL) {
        id = session->profile.id;
        started = plat_msec();
        CURL_CALL(easy_cleanup)(session->easy);
        free(session);
        curl_release();
        plat_log_step(started, "ftp disconnect profile=%lu", id);
    }
}

static int ftp_name_valid(const char *name);

int
ftp_child_path(char *out, size_t capacity, const char *dir, const char *name)
{
    if (!ftp_name_valid(name) || !connection_remote_path_valid(dir)) return EINVAL;
    if (snprintf(out, capacity, "%s%s%s", dir, dir[1] ? "/" : "", name)
        >= (int)capacity) {
        return ENAMETOOLONG;
    }
    return 0;
}

static int
file_path_valid(const char *path)
{
    const char *slash;
    char dir[CONNECTION_PATH_N];
    size_t len;

    slash = strrchr(path, '/');
    if (!slash || !ftp_name_valid(slash + 1)) return 0;
    len = slash == path ? 1 : (size_t)(slash - path);
    if (len >= sizeof(dir)) return 0;
    memcpy(dir, path, len);
    dir[len] = '\0';
    return connection_remote_path_valid(dir);
}

static void
ftp_url(const FtpSession *session, const char *path, int directory, char *url)
{
    static const char hex[] = "0123456789ABCDEF";
    unsigned char c;

    url += sprintf(url, "ftp://%s:%u/", session->profile.host, session->profile.port);
    /* The first encoded slash selects the server's absolute root. */
    memcpy(url, "%2F", 3);
    url += 3;
    for (path++; *path; path++) {
        c = (unsigned char)*path;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
            || c == '-' || c == '.' || c == '_' || c == '~' || c == '/') {
            *url++ = c;
        } else {
            *url++ = '%';
            *url++ = hex[c >> 4];
            *url++ = hex[c & 15];
        }
    }
    if (directory) {
        *url++ = '/';
    }
    *url = '\0';
}

static int
progress(void *ctx, curl_off_t down_total, curl_off_t down, curl_off_t up_total,
         curl_off_t up)
{
    TransferProgress *p;
    curl_off_t total, done;

    p = ctx;
    if (p->hooks->pump && p->hooks->pump(p->hooks->ctx)) return 1;
    if (p->dest != NULL && p->hooks->update) {
        total = p->upload ? up_total : down_total;
        done = p->upload ? up : down;
        if (total <= 0) {
            total = (curl_off_t)p->size;
        }
        p->hooks->update(
            p->hooks->ctx, p->src, p->dest,
            (unsigned long long)done > ULONG_MAX ? ULONG_MAX : (unsigned long)done,
            (unsigned long long)total > ULONG_MAX ? ULONG_MAX : (unsigned long)total, 0,
            1);
    }
    return 0;
}

static int
trace_command(CURL *easy, curl_infotype type, char *data, size_t size, void *ctx)
{
    static const char *const verbs[] = {"AUTH", "USER", "PASS", "ACCT", "PBSZ", "PROT",
                                        "PWD",  "SYST", "FEAT", "OPTS", "CWD",  "CDUP",
                                        "TYPE", "EPSV", "PASV", "LIST"};
    TransferProgress *p;
    size_t i, len;

    (void)easy;
    if (type != CURLINFO_HEADER_OUT) return 0;
    p = ctx;
    /* Only pass allowlisted verbs to the UI. The buffer may contain a
     * password, username, path, or other private arguments. */
    for (i = 0; i < sizeof(verbs) / sizeof(verbs[0]); i++) {
        len = strlen(verbs[i]);
        if (size > len && memcmp(data, verbs[i], len) == 0
            && (data[len] == ' ' || data[len] == '\r' || data[len] == '\n')) {
            p->command(p->hooks->ctx, verbs[i]);
            break;
        }
    }
    return 0;
}

static int
perform(FtpSession *session, const char *action, const char *path, int directory,
        TransferProgress *p)
{
    char url[284 + 3 * FTP_FILE_PATH_N];
    char detail[CURL_ERROR_SIZE];
    CURLcode result;
    unsigned long started;
    int err, trace;
    long response;

    if (!(directory ? connection_remote_path_valid(path) : file_path_valid(path))) {
        return EINVAL;
    }
    ftp_url(session, path, directory, url);
    started = plat_msec();
    err = curl_error(CURL_CALL(easy_setopt)(session->easy, CURLOPT_URL, url));
    if (err) return err;
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_NOPROGRESS,
                           p == NULL || p->hooks == NULL ? 1L : 0L);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_XFERINFOFUNCTION, progress);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_XFERINFODATA, p);
    trace = p != NULL && p->hooks != NULL && p->command != NULL;
    if (trace) {
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_DEBUGFUNCTION, trace_command);
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_DEBUGDATA, p);
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_VERBOSE, 1L);
    }
    plat_log("ftp %s begin profile=%lu path=%s", action, session->profile.id, path);
    detail[0] = '\0';
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_ERRORBUFFER, detail);
    result = CURL_CALL(easy_perform)(session->easy);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_ERRORBUFFER, NULL);
    err = curl_error(result);
    if (trace) {
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_VERBOSE, 0L);
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_DEBUGFUNCTION, NULL);
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_DEBUGDATA, NULL);
    }
    response = 0;
    CURL_CALL(easy_getinfo)(session->easy, CURLINFO_RESPONSE_CODE, &response);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_NOPROGRESS, 1L);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_XFERINFODATA, NULL);
    plat_log_step(started, "ftp %s profile=%lu path=%s reply=%ld error=%d (%s)", action,
                  session->profile.id, path, response, err, ftp_error(err));
    if (result == CURLE_SSL_CONNECT_ERROR && detail[0]) {
        plat_log("ftp TLS detail profile=%lu: %s", session->profile.id, detail);
    }
    return err;
}

static int
ftp_name_valid(const char *name)
{
    const unsigned char *p;

    if (!name[0] || strlen(name) >= FS_NAME_N || !strcmp(name, ".")
        || !strcmp(name, "..")) {
        return 0;
    }
    for (p = (const unsigned char *)name; *p; p++) {
        if (*p < 32 || *p == 127 || *p == '/' || *p == '\\') return 0;
    }
    return 1;
}

static char *
next_column(char *text)
{
    while (*text && *text != ' ' && *text != '\t') {
        text++;
    }
    while (*text == ' ' || *text == '\t') {
        text++;
    }
    return text;
}

static int
month_number(const char *name)
{
    static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int i;

    for (i = 0; i < 12; i++) {
        if (plat_pathcasecmp(name, months[i]) == 0) return i + 1;
    }
    return 0;
}

static unsigned long
listed_time(int year, int month, int day, int hour, int minute)
{
    struct tm parts;
    time_t stamp;

    if (year < 1970 || year > 9999 || month < 1 || month > 12 || day < 1 || day > 31
        || hour < 0 || hour > 23 || minute < 0 || minute > 59) {
        return 0;
    }
    memset(&parts, 0, sizeof(parts));
    parts.tm_year = year - 1900;
    parts.tm_mon = month - 1;
    parts.tm_mday = day;
    parts.tm_hour = hour;
    parts.tm_min = minute;
    parts.tm_isdst = -1;
    stamp = mktime(&parts);
    return stamp == (time_t)-1 || parts.tm_mday != day ? 0 : (unsigned long)stamp;
}

static unsigned long
unix_listed_time(const ListReader *reader, const char *date, unsigned *attr)
{
    char month[4], last[16];
    int m, day, hour, minute, year, end;
    unsigned long stamp;

    if (sscanf(date, "%3s %2d %15s", month, &day, last) != 3) return 0;
    m = month_number(month);
    if (sscanf(last, "%2d:%2d%n", &hour, &minute, &end) == 2 && last[end] == '\0') {
        /* Recent Unix listings omit the year. A date well into the
         * future belongs to the preceding year. LIST has no timezone. */
        stamp = listed_time(reader->year, m, day, hour, minute);
        if (stamp && reader->now != (time_t)-1
            && difftime((time_t)stamp, reader->now) > 86400.0) {
            stamp = listed_time(reader->year - 1, m, day, hour, minute);
        }
        return stamp;
    }
    if (sscanf(last, "%4d%n", &year, &end) == 1 && last[end] == '\0') {
        *attr |= FS_ATTR_DATE_ONLY;
        return listed_time(year, m, day, 0, 0);
    }
    return 0;
}

static unsigned long
dos_listed_time(const char *date)
{
    char meridiem[3];
    int month, day, year, hour, minute;

    if (sscanf(date, "%2d-%2d-%4d %2d:%2d%2s", &month, &day, &year, &hour, &minute,
               meridiem)
            != 6
        || hour < 1 || hour > 12) {
        return 0;
    }
    hour %= 12;
    if (plat_pathcasecmp(meridiem, "PM") == 0) {
        hour += 12;
    } else if (plat_pathcasecmp(meridiem, "AM") != 0) {
        return 0;
    }
    if (year < 100) {
        year += year < 70 ? 2000 : 1900;
    }
    return listed_time(year, month, day, hour, minute);
}

static int
list_entry(ListReader *reader)
{
    FolderEntry entry;
    char *s, *end;
    unsigned long size;
    int i, error;

    s = reader->line;
    memset(&entry, 0, sizeof(entry));
    if ((*s == '-' || *s == 'd') && strlen(s) > 10) {
        if (*s == 'd') {
            entry.attr = FS_ATTR_DIR;
        }
        for (i = 0; i < 4; i++) {
            s = next_column(s);
        }
        errno = 0;
        size = strtoul(s, &end, 10);
        if (s == end || errno || (*end != ' ' && *end != '\t')) return 0;
        entry.size = size;
        entry.mtime = unix_listed_time(reader, next_column(s), &entry.attr);
        for (i = 0; i < 3; i++) {
            s = next_column(s);
        }
        end = s;
        while (*end && *end != ' ' && *end != '\t') {
            end++;
        }
        if (!*end) return 0;
        s = end + 1;
    } else if (isdigit((unsigned char)*s) && strlen(s) >= 8 && s[2] == '-') {
        entry.mtime = dos_listed_time(s);
        s = next_column(next_column(s));
        if (strncmp(s, "<DIR>", 5) == 0) {
            entry.attr = FS_ATTR_DIR;
        } else {
            errno = 0;
            entry.size = strtoul(s, &end, 10);
            if (s == end || errno || (*end != ' ' && *end != '\t')) return 0;
        }
        s = next_column(s);
    } else {
        return 0;
    }

    if (!ftp_name_valid(s)) return 0;
    strcpy(entry.label, s);
    error = fs_listing_append(&reader->listing, &entry);
    if (error == FS_ERR_TOOMANY) {
        reader->listing.truncated = 1;
        return 0;
    }
    return error;
}

static size_t
list_write(char *bytes, size_t size, size_t count, void *ctx)
{
    ListReader *reader;
    size_t i, n;

    reader = ctx;
    n = size * count;
    for (i = 0; i < n; i++) {
        if (bytes[i] == '\n') {
            if (!reader->skip) {
                if (reader->len && reader->line[reader->len - 1] == '\r') {
                    reader->len--;
                }
                reader->line[reader->len] = '\0';
                reader->err = list_entry(reader);
                if (reader->err) return 0;
            }
            reader->len = 0;
            reader->skip = 0;
        } else if (reader->len == sizeof(reader->line) - 1 || bytes[i] == '\0') {
            reader->skip = 1;
        } else if (!reader->skip) {
            reader->line[reader->len++] = bytes[i];
        }
    }
    return n;
}

int
ftp_list(FtpSession *session, const char *path, FolderListing *out, FsHooks *hooks,
         FtpCommandHook command)
{
    ListReader reader;
    TransferProgress p;
    const struct tm *current;
    int err;

    memset(&reader, 0, sizeof(reader));
    reader.now = time(NULL);
    current = reader.now == (time_t)-1 ? NULL : localtime(&reader.now);
    if (current) {
        reader.year = current->tm_year + 1900;
    }
    memset(&p, 0, sizeof(p));
    p.hooks = hooks;
    p.command = command;
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_UPLOAD, 0L);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_WRITEFUNCTION, list_write);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_WRITEDATA, &reader);
    err = perform(session, "LIST", path, 1, &p);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_WRITEFUNCTION, NULL);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_WRITEDATA, NULL);
    if (reader.err) {
        err = reader.err;
    }
    if (!err && reader.len && !reader.skip) {
        reader.line[reader.len] = '\0';
        err = list_entry(&reader);
    }
    if (err) {
        fs_listing_clear(&reader.listing);
    } else {
        fs_listing_clear(out);
        *out = reader.listing;
    }
    return err;
}

int
ftp_transfer(FtpSession *session, const char *path, FILE *file, int upload,
             unsigned long size, const char *local, FsHooks *hooks)
{
    TransferProgress p;
    int err;

    p.hooks = hooks;
    p.command = NULL;
    p.src = upload ? local : path;
    p.dest = upload ? path : local;
    p.size = size;
    p.upload = upload;
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_UPLOAD, 0L);
    if (upload) {
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_UPLOAD, 1L);
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_READDATA, file);
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_INFILESIZE_LARGE,
                               (curl_off_t)size);
    } else {
        CURL_CALL(easy_setopt)(session->easy, CURLOPT_WRITEDATA, file);
    }
    err = perform(session, upload ? "STOR" : "RETR", path, 0, &p);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_READDATA, NULL);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_WRITEDATA, NULL);
    return err;
}

static int
ftp_quote(FtpSession *session, const char *operation, const char *path,
          const char *next_op, const char *dest)
{
    struct curl_slist *list, *tail;
    char command[FTP_FILE_PATH_N + 5];
    int err;

    if (!file_path_valid(path) || (dest && !file_path_valid(dest))) return EINVAL;
    snprintf(command, sizeof(command), "%s %s", operation, path);
    list = CURL_CALL(slist_append)(NULL, command);
    if (list == NULL) return ENOMEM;
    if (dest) {
        snprintf(command, sizeof(command), "%s %s", next_op, dest);
        tail = CURL_CALL(slist_append)(list, command);
        if (tail == NULL) {
            CURL_CALL(slist_free_all)(list);
            return ENOMEM;
        }
        list = tail;
    }
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_UPLOAD, 0L);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_NOBODY, 1L);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_QUOTE, list);
    plat_log("ftp %s profile=%lu source=%s target=%s", operation, session->profile.id,
             path, dest ? dest : "-");
    err = perform(session, operation, "/", 1, NULL);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_QUOTE, NULL);
    CURL_CALL(easy_setopt)(session->easy, CURLOPT_NOBODY, 0L);
    CURL_CALL(slist_free_all)(list);
    return err;
}

int
ftp_mkdir(FtpSession *session, const char *path)
{
    return ftp_quote(session, "MKD", path, NULL, NULL);
}

int
ftp_delete(FtpSession *session, const char *path, int directory)
{
    return ftp_quote(session, directory ? "RMD" : "DELE", path, NULL, NULL);
}

int
ftp_rename(FtpSession *session, const char *path, const char *dest)
{
    return ftp_quote(session, "RNFR", path, "RNTO", dest);
}
