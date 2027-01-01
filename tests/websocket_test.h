#ifndef WEBSOCKET_TEST_H
#define WEBSOCKET_TEST_H

void test_websocket(const char *host, const char *wrong_host, int plain, int secure,
                    const char *ca);

#endif
