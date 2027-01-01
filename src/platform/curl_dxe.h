#ifndef FINDER_CURL_DXE_H
#define FINDER_CURL_DXE_H

#include <curl/curl.h>

/* Keep libcurl's native signatures, including the variadic calls. */
typedef struct CurlApi {
    __typeof__(curl_global_init) *global_init;
    __typeof__(curl_global_cleanup) *global_cleanup;
    __typeof__(curl_easy_init) *easy_init;
    __typeof__(curl_easy_cleanup) *easy_cleanup;
    __typeof__(curl_easy_getinfo) *easy_getinfo;
    __typeof__(curl_easy_perform) *easy_perform;
    __typeof__(curl_easy_setopt) *easy_setopt;
    __typeof__(curl_easy_strerror) *easy_strerror;
    __typeof__(curl_slist_append) *slist_append;
    __typeof__(curl_slist_free_all) *slist_free_all;
} CurlApi;

extern const CurlApi finder_curl_api;

/* Optional, separately exported so older CURL.DXE tables remain valid. */
typedef struct CurlWsApi {
    size_t size;
    __typeof__(curl_multi_init) *multi_init;
    __typeof__(curl_multi_cleanup) *multi_cleanup;
    __typeof__(curl_multi_add_handle) *multi_add_handle;
    __typeof__(curl_multi_remove_handle) *multi_remove_handle;
    __typeof__(curl_multi_perform) *multi_perform;
    __typeof__(curl_multi_info_read) *multi_info_read;
    __typeof__(curl_ws_send) *ws_send;
    __typeof__(curl_ws_recv) *ws_recv;
} CurlWsApi;

#define FINDER_CURL_WS_INIT {sizeof(CurlWsApi), curl_multi_init, curl_multi_cleanup, \
    curl_multi_add_handle, curl_multi_remove_handle, curl_multi_perform, \
    curl_multi_info_read, curl_ws_send, curl_ws_recv}

extern const CurlWsApi finder_curl_ws_api;

#endif
