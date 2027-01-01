#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/kyushiki/wrp_http.h"
#include "apps/kyushiki/kyu_common.h"
#include "platform/curl_dxe.h"
#include "platform/plat_memory.h"

typedef struct WrpGather {
    char *data;
    long n;
    unsigned long capacity;
    int capped;
    int oom;
    int stopped;
    char location[480];
    char disposition[256];
    char content_type[80];
    WrpHttpPump pump;
    void *pump_ctx;
} WrpGather;

static int
wrp_starts_ci(const char *p, size_t n, const char *lit)
{
    size_t i;

    for (i = 0; lit[i] != '\0'; i++) {
        if (i >= n || kyu_lower((unsigned char)p[i]) != lit[i]) {
            return 0;
        }
    }
    return 1;
}

static int
wrp_is_https(const char *url)
{
    int i;
    const char *p;

    p = "https://";
    if (url == NULL) {
        return 0;
    }
    for (i = 0; p[i] != '\0'; i++) {
        if (kyu_lower((unsigned char)url[i]) != p[i]) {
            return 0;
        }
    }
    return 1;
}

static void
wrp_copy_span(char *dst, int n, const char *src, size_t len)
{
    size_t i;

    if (dst == NULL || n < 2) {
        return;
    }
    if ((int)len > n - 1) {
        len = (size_t)(n - 1);
    }
    for (i = 0; i < len; i++) {
        dst[i] = src[i];
    }
    dst[len] = '\0';
}

static void
wrp_take_header(char *dst, int n, const char *src, size_t len, int strip_param)
{
    size_t i, start, end;

    start = 0;
    while (start < len && (src[start] == ' ' || src[start] == '\t')) {
        start++;
    }
    end = len;
    while (end > start
           && (src[end - 1] == ' ' || src[end - 1] == '\t' || src[end - 1] == '\r'
               || src[end - 1] == '\n')) {
        end--;
    }
    if (strip_param) {
        for (i = start; i < end; i++) {
            if (src[i] == ';') {
                end = i;
                break;
            }
        }
        while (end > start && (src[end - 1] == ' ' || src[end - 1] == '\t')) {
            end--;
        }
    }
    wrp_copy_span(dst, n, src + start, end - start);
}

static size_t
wrp_write_body(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    WrpGather *g;
    long add;
    unsigned long need, capacity;
    char *next;

    g = (WrpGather *)userdata;
    if (size != 0 && nmemb > ((size_t)-1) / size) {
        g->oom = 1;
        return 0;
    }
    add = (long)(size * nmemb);
    if (add < 0 || g->n > WRP_BODY_MAX - add) {
        g->capped = 1;
        return 0;
    }
    need = (unsigned long)(g->n + add) + 1;
    if (need > g->capacity) {
        capacity = g->capacity * 2;
        if (capacity < need) {
            capacity = need;
        }
        if (capacity > WRP_BODY_MAX + 1) {
            capacity = WRP_BODY_MAX + 1;
        }
        next = (char *)plat_block_realloc(g->data, capacity);
        if (next == NULL) {
            g->oom = 1;
            return 0;
        }
        g->data = next;
        g->capacity = capacity;
    }
    memmove(g->data + g->n, ptr, (size_t)add);
    g->n += add;
    g->data[g->n] = '\0';
    return (size_t)add;
}

static size_t
wrp_write_header(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    WrpGather *g;
    size_t n;

    g = (WrpGather *)userdata;
    if (size != 0 && nmemb > ((size_t)-1) / size) {
        return 0;
    }
    n = size * nmemb;
    if (wrp_starts_ci(ptr, n, "location:")) {
        wrp_take_header(g->location, (int)sizeof(g->location), ptr + 9, n - 9, 0);
    } else if (wrp_starts_ci(ptr, n, "content-disposition:")) {
        wrp_take_header(g->disposition, (int)sizeof(g->disposition), ptr + 20, n - 20,
                        0);
    } else if (wrp_starts_ci(ptr, n, "content-type:") && g->content_type[0] == '\0') {
        wrp_take_header(g->content_type, (int)sizeof(g->content_type), ptr + 13, n - 13,
                        1);
    }
    return n;
}

static long
wrp_xfer_long(curl_off_t n)
{
    if (n <= 0) {
        return 0;
    }
    if (n > 2147483647L) {
        return 2147483647L;
    }
    return (long)n;
}

static int
wrp_xfer_info(void *userdata, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal,
              curl_off_t ulnow)
{
    WrpGather *g;

    (void)ultotal;
    (void)ulnow;
    g = (WrpGather *)userdata;
    if (g->pump != NULL
        && g->pump(g->pump_ctx, wrp_xfer_long(dlnow), wrp_xfer_long(dltotal)) != 0) {
        g->stopped = 1;
        return 1;
    }
    return 0;
}

void
wrp_http_result_clear(WrpHttpResult *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
}

void
wrp_http_result_free(WrpHttpResult *result)
{
    if (result == NULL) {
        return;
    }
    plat_block_free(result->body);
    wrp_http_result_clear(result);
}

static int
wrp_setopt(const CurlApi *api, CURL *easy, CURLoption opt, const void *value)
{
    return api->easy_setopt(easy, opt, value) == CURLE_OK;
}

static int
wrp_setopt_long(const CurlApi *api, CURL *easy, CURLoption opt, long value)
{
    return api->easy_setopt(easy, opt, value) == CURLE_OK;
}

int
wrp_http_exchange(const struct CurlApi *api, const char *url, const char *post,
                  const char *accept, WrpHttpPump pump, void *pump_ctx,
                  WrpHttpCa set_ca, WrpHttpResult *result)
{
    CURL *easy;
    struct curl_slist *headers;
    WrpGather gather;
    char accept_line[160];
    CURLcode rc;
    long code;
    char *redir;
    char *ctype;
    int failed;

    if (result == NULL) {
        return -1;
    }
    wrp_http_result_free(result);
    if (api == NULL || url == NULL || url[0] == '\0' || api->easy_init == NULL) {
        return -1;
    }
    memset(&gather, 0, sizeof(gather));
    gather.pump = pump;
    gather.pump_ctx = pump_ctx;
    easy = api->easy_init();
    if (easy == NULL) {
        return -1;
    }
    headers = NULL;
    failed = 0;
    if (!wrp_setopt(api, easy, CURLOPT_URL, url)
        || !wrp_setopt_long(api, easy, CURLOPT_FOLLOWLOCATION, 0L)
        || !wrp_setopt_long(api, easy, CURLOPT_TIMEOUT, 60L)
        || !wrp_setopt_long(api, easy, CURLOPT_CONNECTTIMEOUT, 15L)
        || !wrp_setopt(api, easy, CURLOPT_USERAGENT, "Kyushiki")
        || !wrp_setopt_long(api, easy, CURLOPT_NOSIGNAL, 1L)
        || !wrp_setopt(api, easy, CURLOPT_PROTOCOLS_STR, "http,https")
        || !wrp_setopt(api, easy, CURLOPT_REDIR_PROTOCOLS_STR, "http,https")
        || !wrp_setopt(api, easy, CURLOPT_WRITEFUNCTION, (const void *)wrp_write_body)
        || !wrp_setopt(api, easy, CURLOPT_WRITEDATA, &gather)
        || !wrp_setopt(api, easy, CURLOPT_HEADERFUNCTION,
                       (const void *)wrp_write_header)
        || !wrp_setopt(api, easy, CURLOPT_HEADERDATA, &gather)) {
        failed = 1;
    }
    if (!failed && pump != NULL) {
        if (!wrp_setopt_long(api, easy, CURLOPT_NOPROGRESS, 0L)
            || !wrp_setopt(api, easy, CURLOPT_XFERINFOFUNCTION,
                           (const void *)wrp_xfer_info)
            || !wrp_setopt(api, easy, CURLOPT_XFERINFODATA, &gather)) {
            failed = 1;
        }
    }
    if (!failed && post != NULL) {
        if (!wrp_setopt_long(api, easy, CURLOPT_POST, 1L)
            || !wrp_setopt(api, easy, CURLOPT_POSTFIELDS, post)
            || !wrp_setopt_long(api, easy, CURLOPT_POSTFIELDSIZE, (long)strlen(post))) {
            failed = 1;
        }
        headers = api->slist_append(headers,
                                    "Content-Type: application/x-www-form-urlencoded");
        if (headers == NULL) {
            failed = 1;
        }
    }
    if (!failed && accept != NULL && accept[0] != '\0') {
        snprintf(accept_line, sizeof(accept_line), "Accept: %s", accept);
        headers = api->slist_append(headers, accept_line);
        if (headers == NULL) {
            failed = 1;
        }
    }
    if (!failed && headers != NULL
        && !wrp_setopt(api, easy, CURLOPT_HTTPHEADER, headers)) {
        failed = 1;
    }
    if (!failed && wrp_is_https(url) && set_ca != NULL && set_ca(easy) != 0) {
        failed = 1;
    }
    rc = CURLE_OK;
    if (!failed) {
        rc = api->easy_perform(easy);
    }
    code = 0;
    if (!failed && api->easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &code) == CURLE_OK) {
        result->code = code;
    }
    redir = NULL;
    if (!failed && api->easy_getinfo(easy, CURLINFO_REDIRECT_URL, &redir) == CURLE_OK
        && redir != NULL && redir[0] != '\0') {
        wrp_copy_span(result->location, (int)sizeof(result->location), redir,
                      strlen(redir));
    } else {
        wrp_copy_span(result->location, (int)sizeof(result->location), gather.location,
                      strlen(gather.location));
    }
    ctype = NULL;
    if (gather.content_type[0] != '\0') {
        wrp_copy_span(result->content_type, (int)sizeof(result->content_type),
                      gather.content_type, strlen(gather.content_type));
    } else if (!failed
               && api->easy_getinfo(easy, CURLINFO_CONTENT_TYPE, &ctype) == CURLE_OK
               && ctype != NULL) {
        wrp_take_header(result->content_type, (int)sizeof(result->content_type), ctype,
                        strlen(ctype), 1);
    }
    wrp_copy_span(result->disposition, (int)sizeof(result->disposition),
                  gather.disposition, strlen(gather.disposition));
    result->body = gather.data;
    result->body_n = gather.n;
    result->capped = gather.capped;
    result->stopped = gather.stopped;
    gather.data = NULL;
    if (headers != NULL) {
        api->slist_free_all(headers);
    }
    api->easy_cleanup(easy);
    if (failed || gather.oom || gather.capped) {
        return -1;
    }
    if (gather.stopped || rc == CURLE_ABORTED_BY_CALLBACK) {
        result->stopped = 1;
        return 1;
    }
    if (rc != CURLE_OK) {
        return -1;
    }
    return 0;
}
