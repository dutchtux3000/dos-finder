/* Exercise the same curl tables with Linux libcurl and the actual DOS DXE. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/kyushiki/prp_transport.h"
#include "net/curl_use.h"
#include "platform/plat.h"
#include "websocket_test.h"

static const CurlApi *curl;
static const CurlWsApi *ws;

typedef struct {
    char body[2];
    size_t count;
} Stream;

static size_t
receive_body(char *ptr, size_t size, size_t n, void *ctx)
{
    Stream *stream = ctx;
    size_t bytes = size * n;

    assert(bytes <= sizeof(stream->body) - stream->count);
    memcpy(stream->body + stream->count, ptr, bytes);
    stream->count += bytes;
    return bytes;
}

static CURL *
start(CURLM *multi, const char *url, const char *ca, Stream *stream)
{
    CURL *easy = curl->easy_init();

    assert(easy);
    assert(curl->easy_setopt(easy, CURLOPT_URL, url) == CURLE_OK);
    assert(curl->easy_setopt(easy, CURLOPT_TIMEOUT, 12L) == CURLE_OK);
    if (ca) {
        assert(curl->easy_setopt(easy, CURLOPT_CAINFO, ca) == CURLE_OK);
    }
    if (stream) {
        assert(curl->easy_setopt(easy, CURLOPT_WRITEFUNCTION, receive_body)
               == CURLE_OK);
        assert(curl->easy_setopt(easy, CURLOPT_WRITEDATA, stream) == CURLE_OK);
    } else {
        assert(curl->easy_setopt(easy, CURLOPT_CONNECT_ONLY, 2L) == CURLE_OK);
    }
    assert(ws->multi_add_handle(multi, easy) == CURLM_OK);
    return easy;
}

static int
poll_transfer(CURLM *multi, CURL *easy, CURLcode expected)
{
    int active, queued;
    CURLMsg *message;

    assert(ws->multi_perform(multi, &active) == CURLM_OK);
    message = ws->multi_info_read(multi, &queued);
    if (!message) return 0;
    assert(message->msg == CURLMSG_DONE && message->easy_handle == easy);
    if (message->data.result != expected) {
        printf("Unexpected curl result %d: %s\n", message->data.result,
               curl->easy_strerror(message->data.result));
        fflush(stdout);
    }
    assert(message->data.result == expected);
    return 1;
}

static void
send_line(CURL *easy, const char *line)
{
    size_t sent, offset = 0, len = strlen(line);
    unsigned long started = plat_msec();
    CURLcode code;

    /* Split a single masked frame over two or more calls. */
    while (offset < len) {
        assert(plat_msec() - started < 5000);
        code = ws->ws_send(easy, line + offset, offset ? len - offset : 2, &sent,
                           offset ? 0 : (curl_off_t)len, CURLWS_TEXT | CURLWS_OFFSET);
        if (code == CURLE_AGAIN) continue;
        assert(code == CURLE_OK && sent && sent <= len - offset);
        offset += sent;
    }
}

static void
finish(CURLM *multi, CURL *easy)
{
    assert(ws->multi_remove_handle(multi, easy) == CURLM_OK);
    curl->easy_cleanup(easy);
}

static void
probe(const char *host, int port, const char *ca, int reject)
{
    CURLM *multi = ws->multi_init();
    CURL *socket_handle, *http;
    CURLcode code, expected;
    unsigned long started = plat_msec();
    char url[128], data[2];
    const struct curl_ws_frame *frame;
    size_t n, offset = 0;
    int replied = 0, done = 0, fragmented = 0;
    Stream stream = {{0}, 0};

    assert(multi);
    snprintf(url, sizeof(url), "%s://%s:%d/prp", ca ? "wss" : "ws", host, port);
    socket_handle = start(multi, url, ca, NULL);
    expected = reject ? CURLE_PEER_FAILED_VERIFICATION : CURLE_OK;
    while (!poll_transfer(multi, socket_handle, expected)) {
        assert(plat_msec() - started < 15000);
    }
    printf("%s result %d after %lu ms\n", url, expected, plat_msec() - started);
    fflush(stdout);
    if (!reject) {
        code = ws->ws_recv(socket_handle, data, sizeof(data), &n, &frame);
        assert(code == CURLE_AGAIN);
        send_line(socket_handle, "READY\n");
        snprintf(url, sizeof(url), "%s://%s:%d/stream", ca ? "https" : "http", host,
                 port);
        http = start(multi, url, ca, &stream);
        for (;;) {
            assert(plat_msec() - started < 20000);
            if (!done) {
                done = poll_transfer(multi, http, CURLE_OK);
                if (done) {
                    assert(replied && stream.count == 2
                           && !memcmp(stream.body, "AB", 2));
                    send_line(socket_handle, "QUIT\n");
                }
            }
            if (!replied && offset == 9 && stream.count == 1) {
                send_line(socket_handle, "PONG\n");
                replied = 1;
            }
            code = ws->ws_recv(socket_handle, data, sizeof(data), &n, &frame);
            if (code == CURLE_AGAIN) continue;
            assert(code == CURLE_OK && frame);
            if (frame->flags & CURLWS_CLOSE) {
                assert(done && fragmented && offset == 9);
                break;
            }
            assert(frame->flags & (offset < 5 ? CURLWS_TEXT : CURLWS_BINARY));
            if (frame->flags & CURLWS_CONT) {
                fragmented = 1;
            }
            assert(offset + n <= 9
                   && !memcmp("PING\n\0\xff"
                              "AB" + offset,
                              data, n));
            offset += n;
        }
        finish(multi, http);
    }
    finish(multi, socket_handle);
    assert(ws->multi_cleanup(multi) == CURLM_OK);
}

static const char *test_ca;

static int
install_ca(void *easy)
{
    return curl->easy_setopt(easy, CURLOPT_CAINFO, test_ca);
}

static int
consume_image(void *ctx, const PrpMessage *m, const unsigned char *body)
{
    int *frames = ctx;

    if (m->kind == PRP_FRAME) {
        assert(body && m->page == 7 && m->image.format == PRP_PNG);
        assert(m->image.length > 50 && !memcmp(body + 1, "PNG", 3));
        (*frames)++;
    }
    return 0;
}

static void
test_prp_transport(const char *host, int port, const char *ca)
{
    static const PrpOffer offer = {{1, 1, 100}, PRP_PNG,      PRP_PNG, 0,        75,
                                   0,           PRP_F_SCROLL, 0,       PRP_ALLOW};
    PrpTransport *t = calloc(1, sizeof(*t));
    char server[128];
    int frames = 0, rc;
    uint32_t start_ms = plat_msec();

    assert(t);
    snprintf(server, sizeof(server), "%s:%d", host, port);
    test_ca = ca;
    assert(prp_begin(&t->session, &offer, "/fixture", consume_image, &frames, start_ms)
           == 0);
    assert(prp_connect(t, curl, ws, server, ca != NULL, ca ? install_ca : NULL) == 0);
    while ((rc = prp_pump(t, plat_msec())) > 0) {
        assert((uint32_t)plat_msec() - start_ms < 15000);
        if (prp_ready(&t->session)) {
            assert(frames == 2 && !strcmp(t->session.page.url, "/fixture"));
            prp_quit(&t->session, plat_msec());
        }
    }
    if (rc < 0) {
        printf("PRP failed: %s\n", t->session.error);
        fflush(stdout);
    }
    assert(rc == 0 && frames == 2 && !t->easy && !t->multi);
    prp_transport_dispose(t);
    free(t);
    printf("PRP %s OK\n", ca ? "WSS" : "WS");
}

void
test_websocket(const char *host, const char *wrong_host, int plain, int secure,
               const char *ca)
{
    assert(finder_curl_acquire(&curl) == 0);
    ws = finder_curl_websocket();
    assert(ws && ws->size >= sizeof(*ws));
    probe(host, plain, NULL, 0);
    probe(wrong_host, secure, ca, 1);
    probe(host, secure, ca, 0);
    test_prp_transport(host, plain, NULL);
    test_prp_transport(host, secure, ca);
    finder_curl_release();
}

#ifndef __DJGPP__
int
main(int argc, char **argv)
{
    assert(argc == 4);
    test_websocket("127.0.0.1", "localhost", atoi(argv[1]), atoi(argv[2]), argv[3]);
    puts("WebSocket transport OK");
    return 0;
}
#endif
