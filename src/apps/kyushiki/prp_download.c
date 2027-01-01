#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "apps/kyushiki/prp_download.h"
#include "apps/kyushiki/kyu_common.h"
#include "platform/plat.h"
#include "shell/types.h"

/* Reconstruct from the configured authority. Never pass an untrusted
 * authority, scheme, userinfo or redirect to the HTTP client. */
int
prp_download_offer(PrpDownload *d, const char *host, int tls, const char *url,
                   const char *name, uint64_t size)
{
    const char *scheme = tls ? "https" : "http", *path = url, *port = strchr(host, ':'),
               *p;
    char authority[128], *colon, *end;
    long number = tls ? 443 : 80;
    int n;

    if (!port || !*url || d->url[0] || strchr(url, '#') || strchr(url, '\\')) {
        return -1;
    }
    for (p = url; *p; p++) {
        if ((unsigned char)*p <= 32 || (unsigned char)*p >= 127) {
            return -1;
        }
    }
    if (*url != '/') {
        p = strchr(url, ':');
        if (p) {
            if (p - url != (int)strlen(scheme) || memcmp(url, scheme, p - url)
                || p[1] != '/' || p[2] != '/') {
                return -1;
            }
            p += 3;
            path = strchr(p, '/');
            if (!path || path == p || path - p >= (int)sizeof(authority)) {
                return -1;
            }
            memcpy(authority, p, path - p);
            authority[path - p] = 0;
            colon = strchr(authority, ':');
            if (colon) {
                *colon++ = 0;
                if (!kyu_is_digit(*colon)) {
                    return -1;
                }
                number = strtol(colon, &end, 10);
                if (*end || number < 1 || number > 65535) {
                    return -1;
                }
            }
            if (number != strtol(port + 1, NULL, 10)
                || strlen(authority) != (size_t)(port - host)) {
                return -1;
            }
            for (p = host; p < port; p++) {
                if (kyu_lower(*p) != kyu_lower(authority[p - host])) {
                    return -1;
                }
            }
        }
    }
    if (path[0] == '/' && path[1] == '/') {
        return -1;
    }
    n = snprintf(d->url, sizeof(d->url), "%s://%s%s%s", scheme, host,
                 *path == '/' ? "" : "/", path);
    if (n < 0 || (size_t)n >= sizeof(d->url)) {
        memset(d, 0, sizeof(*d));
        return -1;
    }
    kyu_leaf_name(name, d->name, sizeof(d->name));
    d->expected = size;
    return 0;
}

static size_t
prp_receive_file(char *data, size_t size, size_t count, void *ctx)
{
    PrpDownload *d = ctx;
    size_t n = size * count;

    if (d->expected && n > d->expected - d->received) {
        return 0;
    }
    if (fwrite(data, 1, n, d->file) != n) {
        return 0;
    }
    d->received += n;
    return n;
}

static int
prp_finish(PrpDownload *d, int publish)
{
    char host[PLAT_PATH_N];
    int result = 0;

    if (d->attached) {
        d->ws->multi_remove_handle(d->multi, d->easy);
    }
    if (d->easy) {
        d->curl->easy_cleanup(d->easy);
    }
    if (d->multi) {
        d->ws->multi_cleanup(d->multi);
    }
    if (d->headers) {
        d->curl->slist_free_all(d->headers);
    }
    if (d->file && fclose(d->file)) {
        result = -1;
    }
    if (*d->temp) {
        if (publish && !result && fs_rename(d->temp, d->name)) {
            result = -1;
        }
        if ((!publish || result)
            && (plat_host_path(d->temp, host, sizeof(host)) || unlink(host))) {
            result = -2;
        }
    }
    memset(d, 0, sizeof(*d));
    return result;
}

int
prp_download_cancel(PrpDownload *d)
{
    return prp_finish(d, FINDER_FALSE);
}

static int
prp_failed(PrpDownload *d)
{
    return prp_download_cancel(d) == -2 ? -2 : -1;
}

static int start_transfer(PrpTransfer *d, const CurlApi *curl, const CurlWsApi *ws,
                          int (*ca)(void *));

int
prp_download_start(PrpDownload *d, const char *folder, const CurlApi *curl,
                   const CurlWsApi *ws, int (*ca)(void *))
{
    char dir[FS_PATH_N], path[FS_PATH_N], name[FS_NAME_N], host[PLAT_PATH_N], temp[16];
    int i, fd, flags = O_WRONLY | O_CREAT | O_EXCL;

#ifdef O_BINARY
    flags |= O_BINARY;
#endif
    if (!*d->url || d->easy || kyu_download_dir(folder, dir, sizeof(dir))
        || kyu_clean_download_name(d->name, dir, name, sizeof(name))
        || fs_join(path, sizeof(path), dir, name)) {
        return prp_failed(d);
    }
    if (fs_exists(path)) {
        if (fs_duplicate_name(dir, name, d->name, sizeof(d->name))) {
            return prp_failed(d);
        }
    } else {
        strcpy(d->name, name);
    }
    for (i = 0; i < 100; i++) {
        snprintf(temp, sizeof(temp), "PRP%05d.TMP", i);
        if (!strcasecmp(temp, d->name)) {
            continue;
        }
        if (fs_join(path, sizeof(path), dir, temp)
            || plat_host_path(path, host, sizeof(host))) {
            return prp_failed(d);
        }
        if (fs_exists(path)) {
            continue;
        }
        fd = open(host, flags, 0600);
        if (fd < 0) {
            return prp_failed(d);
        }
        strcpy(d->temp, path);
        d->file = fdopen(fd, "wb");
        if (!d->file) {
            close(fd);
            return prp_failed(d);
        }
        break;
    }
    if (!d->file) {
        return prp_failed(d);
    }
    return start_transfer(d, curl, ws, ca);
}

int
prp_upload_offer(PrpTransfer *d, const char *host, int tls, const char *url)
{
    if (prp_download_offer(d, host, tls, url, NULL, 0)) return -1;
    d->upload = FINDER_TRUE;
    return 0;
}

static size_t
send_file(char *data, size_t size, size_t count, void *ctx)
{
    PrpTransfer *d = ctx;
    size_t n = size * count;
    uint64_t remaining = d->expected - d->received;

    if (n > remaining) {
        n = (size_t)remaining;
    }
    if (fread(data, 1, n, d->file) != n) return CURL_READFUNC_ABORT;
    d->received += n;
    return n;
}

static size_t
discard_response(char *data, size_t size, size_t count, void *ctx)
{
    (void)data;
    (void)ctx;
    return size * count;
}

static int
configure_upload(PrpTransfer *d)
{
    const CurlApi *curl = d->curl;
    struct curl_slist *headers;
    char disposition[FS_NAME_N + 64];

    if (!d->file) return curl->easy_setopt(d->easy, CURLOPT_CUSTOMREQUEST, "DELETE");
    snprintf(disposition, sizeof(disposition),
             "Content-Disposition: attachment; filename=\"%s\"", d->name);
    d->headers = curl->slist_append(NULL, "Content-Type: application/octet-stream");
    if (!d->headers) return -1;
    headers = curl->slist_append(d->headers, disposition);
    if (!headers) return -1;
    d->headers = headers;
    return curl->easy_setopt(d->easy, CURLOPT_HTTPHEADER, headers)
           || curl->easy_setopt(d->easy, CURLOPT_POST, 1L)
           || curl->easy_setopt(d->easy, CURLOPT_POSTFIELDSIZE, (long)d->expected)
           || curl->easy_setopt(d->easy, CURLOPT_READFUNCTION, send_file)
           || curl->easy_setopt(d->easy, CURLOPT_READDATA, d);
}

int
prp_upload_start(PrpTransfer *d, const char *path, const CurlApi *curl,
                 const CurlWsApi *ws, int (*ca)(void *), const char **problem)
{
    char host[PLAT_PATH_N];
    long length;
    int i, j;

    *problem = NULL;
    if (!d->upload || !d->url[0] || d->easy) return -1;
    if (path) {
        if (plat_host_path(path, host, sizeof(host)) || !(d->file = fopen(host, "rb"))
            || fseek(d->file, 0, SEEK_END) || (length = ftell(d->file)) < 0
            || fseek(d->file, 0, SEEK_SET)) {
            *problem = "Cannot read the selected file.";
        } else if (length > 32L * 1024 * 1024) {
            *problem = "Uploads cannot exceed 32 MiB.";
        } else {
            d->expected = length;
            kyu_leaf_name(path, d->name, sizeof(d->name));
            for (i = 0, j = 0; d->name[i]; i++) {
                char c = d->name[i];

                if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || kyu_is_digit(c)
                    || strchr("._-", c)) {
                    d->name[j++] = c;
                }
            }
            d->name[j] = 0;
            if (!j) {
                strcpy(d->name, "upload");
            }
        }
        if (*problem && d->file) {
            fclose(d->file);
            d->file = NULL;
        }
    }
    return start_transfer(d, curl, ws, ca);
}

static int
start_transfer(PrpTransfer *d, const CurlApi *curl, const CurlWsApi *ws,
               int (*ca)(void *))
{
    d->curl = curl;
    d->ws = ws;
    d->easy = curl->easy_init();
    d->multi = ws->multi_init();
    if (!d->easy || !d->multi || curl->easy_setopt(d->easy, CURLOPT_URL, d->url)
        || curl->easy_setopt(d->easy, CURLOPT_FOLLOWLOCATION, 0L)
        || curl->easy_setopt(d->easy, CURLOPT_CONNECTTIMEOUT, 10L)
        || curl->easy_setopt(d->easy, CURLOPT_WRITEFUNCTION,
                             d->upload ? discard_response : prp_receive_file)
        || curl->easy_setopt(d->easy, CURLOPT_WRITEDATA, d)
        || (d->upload && configure_upload(d))
        || (d->url[4] == 's' && (!ca || ca(d->easy)))
        || ws->multi_add_handle(d->multi, d->easy) != CURLM_OK) {
        return prp_failed(d);
    }
    d->last_progress = plat_msec();
    d->attached = FINDER_TRUE;
    return 0;
}

int
prp_transfer_step(PrpTransfer *d)
{
    int running, pending;
    CURLMsg *m;
    long code = 0;
    uint64_t before = d->received;

    if (!d->attached || d->ws->multi_perform(d->multi, &running) != CURLM_OK) {
        return prp_failed(d);
    }
    if (running) {
        uint32_t now = plat_msec();

        /* The browser may finish fetching the source before serving any
         * bytes on the grant. Once streaming, time only gaps in progress. */
        if (d->received != before) {
            d->last_progress = now;
        } else if (now - d->last_progress >= (d->received ? 30000u : 60000u)) {
            return prp_download_cancel(d) == -2 ? -2 : -3;
        }
        return 1;
    }
    m = d->ws->multi_info_read(d->multi, &pending);
    if (!m || m->msg != CURLMSG_DONE || m->easy_handle != d->easy
        || m->data.result != CURLE_OK
        || d->curl->easy_getinfo(d->easy, CURLINFO_RESPONSE_CODE, &code)) {
        return prp_failed(d);
    }
    if (d->upload) {
        if (code != 204) {
            prp_transfer_cancel(d);
            return code >= 100 && code <= 599 ? -(int)code : -1;
        }
        if (d->received != d->expected) return prp_failed(d);
    } else if (code != 200 || (d->expected && d->received != d->expected)) {
        return prp_failed(d);
    }
    return prp_finish(d, FINDER_TRUE);
}

int
prp_transfer_cancel(PrpTransfer *d)
{
    return prp_finish(d, FINDER_FALSE);
}

int
prp_download_step(PrpDownload *d)
{
    return prp_transfer_step(d);
}
