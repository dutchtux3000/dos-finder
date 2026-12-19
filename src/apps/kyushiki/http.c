#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/kyushiki/kyu_http.h"
#include "platform/curl_dxe.h"
#include "platform/plat_memory.h"

typedef struct HttpGather {
    char *data;
    long n;
    unsigned long capacity;
    int capped;
    int oom;
    int stopped;
    char location[480];
    char disposition[256];
    char content_type[80];
    KyuHttpPump pump;
    void *pump_ctx;
} HttpGather;

static int
lower(int c)
{
    if (c >= 'A' && c <= 'Z') {
        return c + ('a' - 'A');
    }
    return c;
}

static int
starts_ci(const char *p, size_t n, const char *lit)
{
    size_t i;

    for (i = 0; lit[i] != '\0'; i++) {
        if (i >= n || lower((unsigned char)p[i]) != lit[i]) {
            return 0;
        }
    }
    return 1;
}

static int
is_https(const char *url)
{
    int i;
    const char *p;

    p = "https://";
    if (url == NULL) {
        return 0;
    }
    for (i = 0; p[i] != '\0'; i++) {
        if (lower((unsigned char)url[i]) != p[i]) {
            return 0;
        }
    }
    return 1;
}

static void
copy_span(char *dst, int n, const char *src, size_t len)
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
take_header(char *dst, int n, const char *src, size_t len, int strip_param)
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
    copy_span(dst, n, src + start, end - start);
}

static size_t
write_body(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    HttpGather *g;
    long add;
    unsigned long need, capacity;
    char *next;

    g = (HttpGather *)userdata;
    if (size != 0 && nmemb > ((size_t)-1) / size) {
        g->oom = 1;
        return 0;
    }
    add = (long)(size * nmemb);
    if (add < 0 || g->n > KYU_BODY_MAX - add) {
        g->capped = 1;
        return 0;
    }
    need = (unsigned long)(g->n + add) + 1;
    if (need > g->capacity) {
        capacity = g->capacity * 2;
        if (capacity < need) {
            capacity = need;
        }
        if (capacity > KYU_BODY_MAX + 1) {
            capacity = KYU_BODY_MAX + 1;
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
write_header(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    HttpGather *g;
    size_t n;

    g = (HttpGather *)userdata;
    if (size != 0 && nmemb > ((size_t)-1) / size) {
        return 0;
    }
    n = size * nmemb;
    if (starts_ci(ptr, n, "location:")) {
        take_header(g->location, (int)sizeof(g->location), ptr + 9, n - 9, 0);
    } else if (starts_ci(ptr, n, "content-disposition:")) {
        take_header(g->disposition, (int)sizeof(g->disposition), ptr + 20, n - 20, 0);
    } else if (starts_ci(ptr, n, "content-type:") && g->content_type[0] == '\0') {
        take_header(g->content_type, (int)sizeof(g->content_type), ptr + 13, n - 13, 1);
    }
    return n;
}

static long
xfer_long(curl_off_t n)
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
xfer_info(void *userdata, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal,
          curl_off_t ulnow)
{
    HttpGather *g;

    (void)ultotal;
    (void)ulnow;
    g = (HttpGather *)userdata;
    if (g->pump != NULL
        && g->pump(g->pump_ctx, xfer_long(dlnow), xfer_long(dltotal)) != 0) {
        g->stopped = 1;
        return 1;
    }
    return 0;
}

void
kyu_http_result_clear(KyuHttpResult *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
}

void
kyu_http_result_free(KyuHttpResult *result)
{
    if (result == NULL) {
        return;
    }
    plat_block_free(result->body);
    kyu_http_result_clear(result);
}

static int
setopt(const CurlApi *api, CURL *easy, CURLoption opt, const void *value)
{
    return api->easy_setopt(easy, opt, value) == CURLE_OK;
}

static int
setopt_long(const CurlApi *api, CURL *easy, CURLoption opt, long value)
{
    return api->easy_setopt(easy, opt, value) == CURLE_OK;
}

int
kyu_http_exchange(const struct CurlApi *api, const char *url, const char *post,
                  const char *accept, KyuHttpPump pump, void *pump_ctx,
                  KyuHttpCa set_ca, KyuHttpResult *result)
{
    CURL *easy;
    struct curl_slist *headers;
    HttpGather gather;
    char accept_line[160];
    CURLcode rc;
    long code;
    char *redir;
    char *ctype;
    int failed;

    if (result == NULL) {
        return -1;
    }
    kyu_http_result_free(result);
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
    if (!setopt(api, easy, CURLOPT_URL, url)
        || !setopt_long(api, easy, CURLOPT_FOLLOWLOCATION, 0L)
        || !setopt_long(api, easy, CURLOPT_TIMEOUT, 60L)
        || !setopt_long(api, easy, CURLOPT_CONNECTTIMEOUT, 15L)
        || !setopt(api, easy, CURLOPT_USERAGENT, "Kyushiki")
        || !setopt_long(api, easy, CURLOPT_NOSIGNAL, 1L)
        || !setopt(api, easy, CURLOPT_PROTOCOLS_STR, "http,https")
        || !setopt(api, easy, CURLOPT_REDIR_PROTOCOLS_STR, "http,https")
        || !setopt(api, easy, CURLOPT_WRITEFUNCTION, (const void *)write_body)
        || !setopt(api, easy, CURLOPT_WRITEDATA, &gather)
        || !setopt(api, easy, CURLOPT_HEADERFUNCTION, (const void *)write_header)
        || !setopt(api, easy, CURLOPT_HEADERDATA, &gather)) {
        failed = 1;
    }
    if (!failed && pump != NULL) {
        if (!setopt_long(api, easy, CURLOPT_NOPROGRESS, 0L)
            || !setopt(api, easy, CURLOPT_XFERINFOFUNCTION, (const void *)xfer_info)
            || !setopt(api, easy, CURLOPT_XFERINFODATA, &gather)) {
            failed = 1;
        }
    }
    if (!failed && post != NULL) {
        if (!setopt_long(api, easy, CURLOPT_POST, 1L)
            || !setopt(api, easy, CURLOPT_POSTFIELDS, post)
            || !setopt_long(api, easy, CURLOPT_POSTFIELDSIZE, (long)strlen(post))) {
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
    if (!failed && headers != NULL && !setopt(api, easy, CURLOPT_HTTPHEADER, headers)) {
        failed = 1;
    }
    if (!failed && is_https(url) && set_ca != NULL && set_ca(easy) != 0) {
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
        copy_span(result->location, (int)sizeof(result->location), redir,
                  strlen(redir));
    } else {
        copy_span(result->location, (int)sizeof(result->location), gather.location,
                  strlen(gather.location));
    }
    ctype = NULL;
    if (gather.content_type[0] != '\0') {
        copy_span(result->content_type, (int)sizeof(result->content_type),
                  gather.content_type, strlen(gather.content_type));
    } else if (!failed
               && api->easy_getinfo(easy, CURLINFO_CONTENT_TYPE, &ctype) == CURLE_OK
               && ctype != NULL) {
        take_header(result->content_type, (int)sizeof(result->content_type), ctype,
                    strlen(ctype), 1);
    }
    copy_span(result->disposition, (int)sizeof(result->disposition), gather.disposition,
              strlen(gather.disposition));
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
