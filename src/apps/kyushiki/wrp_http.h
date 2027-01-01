#ifndef WRP_HTTP_H
#define WRP_HTTP_H

/* One HTTP exchange. Redirects are recorded and not followed. */

#include <stddef.h>

#define WRP_BODY_MAX (4L * 1024L * 1024L)

struct CurlApi;

typedef struct WrpHttpResult {
    long code;
    char *body;
    long body_n;
    char location[480];
    char disposition[256];
    char content_type[80];
    int stopped;
    int capped;
} WrpHttpResult;

/* Return non-zero to abort. dl_now and dl_total are bytes; total is 0 when unknown. */
typedef int (*WrpHttpPump)(void *ctx, long dl_now, long dl_total);
typedef int (*WrpHttpCa)(void *easy);

void wrp_http_result_clear(WrpHttpResult *result);
void wrp_http_result_free(WrpHttpResult *result);
/* 0 completed, 1 aborted, -1 failed before a status. */
int wrp_http_exchange(const struct CurlApi *api, const char *url, const char *post,
                      const char *accept, WrpHttpPump pump, void *pump_ctx,
                      WrpHttpCa set_ca, WrpHttpResult *result);

#endif
