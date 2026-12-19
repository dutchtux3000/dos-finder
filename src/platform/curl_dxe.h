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

#endif
