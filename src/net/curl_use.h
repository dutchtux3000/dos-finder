#ifndef FINDER_CURL_USE_H
#define FINDER_CURL_USE_H

/* Shared libcurl session for FTP and Kyushiki. One DOS refcount. */

#include "platform/curl_dxe.h"

int finder_curl_acquire(const CurlApi **out);
void finder_curl_release(void);
/* Borrow while holding a curl reference. NULL for a pre-WebSocket module. */
const CurlWsApi *finder_curl_websocket(void);
/* Install CACERT.PEM. 0 when TLS can continue. */
int finder_curl_set_ca(void *easy);

#endif
