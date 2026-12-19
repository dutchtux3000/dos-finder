#ifndef KYU_HTTP_H
#define KYU_HTTP_H

/* One HTTP exchange. Redirects are recorded and not followed. */

#include <stddef.h>

#define KYU_BODY_MAX (4L * 1024L * 1024L)

struct CurlApi;

typedef struct KyuHttpResult {
    long code;
    char *body;
    long body_n;
    char location[480];
    char disposition[256];
    char content_type[80];
    int stopped;
    int capped;
} KyuHttpResult;

/* Return non-zero to abort. dl_now and dl_total are bytes; total is 0 when unknown. */
typedef int (*KyuHttpPump)(void *ctx, long dl_now, long dl_total);
typedef int (*KyuHttpCa)(void *easy);

void kyu_http_result_clear(KyuHttpResult *result);
void kyu_http_result_free(KyuHttpResult *result);
/* 0 completed, 1 aborted, -1 failed before a status. */
int kyu_http_exchange(const struct CurlApi *api, const char *url, const char *post,
                      const char *accept, KyuHttpPump pump, void *pump_ctx,
                      KyuHttpCa set_ca, KyuHttpResult *result);

#endif
