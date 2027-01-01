#include "apps/kyushiki/prp_transport.h"
#include "shell/types.h"

static void
prp_release_handles(PrpTransport *t)
{
    if (t->attached) {
        t->ws->multi_remove_handle(t->multi, t->easy);
    }
    if (t->easy) {
        t->curl->easy_cleanup(t->easy);
    }
    if (t->multi) {
        t->ws->multi_cleanup(t->multi);
    }
    t->attached = FINDER_FALSE;
    t->easy = NULL;
    t->multi = NULL;
    t->curl = NULL;
    t->ws = NULL;
}

void
prp_transport_dispose(PrpTransport *t)
{
    prp_release_handles(t);
    prp_dispose(&t->session);
}

static int
prp_connect_error(PrpTransport *t, const char *why)
{
    prp_fail(&t->session, why);
    prp_release_handles(t);
    return -1;
}

int
prp_connect(PrpTransport *t, const CurlApi *curl, const CurlWsApi *ws,
            const char *server, int tls, int (*set_ca)(void *))
{
    char url[PRP_ENDPOINT_N];

    if (t->multi || t->session.state != PRP_CONNECTING) return -1;
    if (!curl || !ws || ws->size < sizeof(*ws)) {
        return prp_connect_error(t, "WebSockets unavailable. Check CURL.DXE.");
    }
    if (prp_endpoint(server, tls, url)) {
        return prp_connect_error(t, "Invalid PRP server");
    }
    t->curl = curl;
    t->ws = ws;
    t->multi = ws->multi_init();
    t->easy = curl->easy_init();
    if (!t->multi || !t->easy) {
        return prp_connect_error(t, "Cannot allocate connection");
    }
    if (curl->easy_setopt(t->easy, CURLOPT_URL, url)
        || curl->easy_setopt(t->easy, CURLOPT_CONNECT_ONLY, 2L)
        || curl->easy_setopt(t->easy, CURLOPT_TIMEOUT, 10L)
        || curl->easy_setopt(t->easy, CURLOPT_FOLLOWLOCATION, 0L)
        || curl->easy_setopt(t->easy, CURLOPT_SSL_VERIFYPEER, 1L)
        || curl->easy_setopt(t->easy, CURLOPT_SSL_VERIFYHOST, 2L)) {
        return prp_connect_error(t, "Cannot configure WebSocket");
    }
    if (tls && (!set_ca || set_ca(t->easy))) {
        return prp_connect_error(t, "Cannot load PRP certificates");
    }
    if (ws->multi_add_handle(t->multi, t->easy) != CURLM_OK) {
        return prp_connect_error(t, "Cannot start WebSocket");
    }
    t->attached = FINDER_TRUE;
    return 0;
}

static void
prp_upgrade(PrpTransport *t, uint32_t now)
{
    CURLMsg *message;
    int running, pending;
    long status = 0;

    if (t->ws->multi_perform(t->multi, &running) != CURLM_OK) {
        prp_fail(&t->session, "WebSocket connection failed");
        return;
    }
    message = t->ws->multi_info_read(t->multi, &pending);
    if (!message) return;
    if (message->msg != CURLMSG_DONE || message->easy_handle != t->easy) {
        prp_fail(&t->session, "Unexpected connection result");
    } else if (message->data.result != CURLE_OK) {
        t->curl->easy_getinfo(t->easy, CURLINFO_RESPONSE_CODE, &status);
        prp_fail(&t->session, status && status != 101
                                  ? "WebSocket upgrade refused"
                                  : t->curl->easy_strerror(message->data.result));
    } else if (prp_opened(&t->session, now)) {
        prp_fail(&t->session, "Cannot start PRP handshake");
    }
}

static void
prp_write(PrpTransport *t, uint32_t now)
{
    const char *line;
    size_t n, sent;
    CURLcode code;
    int i;

    for (i = 0; i < 12; i++) {
        line = prp_output(&t->session, &n);
        if (!line) break;
        code = t->ws->ws_send(t->easy, line, n, &sent, 0, CURLWS_TEXT);
        if (code == CURLE_AGAIN) break;
        if (code != CURLE_OK || !sent || sent > n) {
            prp_closed(&t->session);
            break;
        }
        prp_sent(&t->session, sent, now);
    }
}

static void
prp_read(PrpTransport *t, uint32_t now)
{
    unsigned char data[4096];
    PrpSession *s = &t->session;
    const struct curl_ws_frame *frame;
    CURLcode code;
    size_t n, limit;
    int i, binary, final;

    for (i = 0; i < 16; i++) {
        code = t->ws->ws_recv(t->easy, data, sizeof(data), &n, &frame);
        if (code == CURLE_AGAIN) break;
        if (code != CURLE_OK || !frame || (frame->flags & CURLWS_CLOSE)) {
            prp_closed(s);
            break;
        }
        /* libcurl automatically answers WebSocket ping control frames. */
        if (s->state == PRP_CLOSING || (frame->flags & (CURLWS_PING | CURLWS_PONG))) {
            continue;
        }
        binary = (frame->flags & CURLWS_BINARY) != 0;
        limit = binary ? prp_binary_length(s) : PRP_TEXT_MAX;
        if ((!binary && !(frame->flags & CURLWS_TEXT)) || s->used > limit
            || n > limit - s->used || frame->bytesleft < 0
            || frame->bytesleft > (curl_off_t)(limit - s->used - n)) {
            prp_fail(s, "Unexpected WebSocket frame or length");
            break;
        }
        final = !frame->bytesleft && !(frame->flags & CURLWS_CONT);
        if (prp_receive(s, binary, data, n, final, now)) break;
        /* Give queued user commands a turn before another pushed snapshot. */
        if (t->yield_when_ready && prp_ready(s)) break;
    }
}

int
prp_pump(PrpTransport *t, uint32_t now)
{
    PrpSession *s = &t->session;

    if (t->pumping) return 1;
    t->pumping = FINDER_TRUE;
    prp_tick(s, now);
    if (s->state == PRP_CONNECTING && t->attached) {
        prp_upgrade(t, now);
    }
    if (t->attached && s->state >= PRP_OFFERING && s->state <= PRP_CLOSING) {
        prp_write(t, now);
        if (s->state != PRP_LOST && s->state != PRP_DISCONNECTED) {
            prp_read(t, now);
        }
    }
    t->pumping = FINDER_FALSE;
    if (s->state != PRP_LOST && s->state != PRP_DISCONNECTED) return 1;
    prp_release_handles(t);
    return s->state == PRP_LOST ? -1 : 0;
}
