#ifndef PRP_TRANSPORT_H
#define PRP_TRANSPORT_H

#include "apps/kyushiki/prp_session.h"
#include "platform/curl_dxe.h"

typedef struct {
    PrpSession session;
    const CurlApi *curl;
    const CurlWsApi *ws;
    CURLM *multi;
    CURL *easy;
    int attached, pumping, yield_when_ready;
} PrpTransport;

/* Zero initialize and call prp_begin on session first. Borrow the Finder curl
 * reference until prp_transport_dispose. The CA callback is required for WSS. */
int prp_connect(PrpTransport *t, const CurlApi *curl, const CurlWsApi *ws,
                const char *server, int tls, int (*set_ca)(void *));
/* One bounded nonblocking turn. Returns 1 while live, 0 on close, -1 on loss. */
int prp_pump(PrpTransport *t, uint32_t now);
void prp_transport_dispose(PrpTransport *t);

#endif
