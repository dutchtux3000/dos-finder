#include "platform/curl_dxe.h"

const CurlApi finder_curl_api = {
    curl_global_init,  curl_global_cleanup, curl_easy_init,   curl_easy_cleanup,
    curl_easy_getinfo, curl_easy_perform,   curl_easy_setopt, curl_easy_strerror,
    curl_slist_append, curl_slist_free_all};

const CurlWsApi finder_curl_ws_api = FINDER_CURL_WS_INIT;
