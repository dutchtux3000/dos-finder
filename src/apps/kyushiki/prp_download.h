#ifndef PRP_DOWNLOAD_H
#define PRP_DOWNLOAD_H

#include <stdio.h>
#include <stdint.h>
#include "fs/fs.h"
#include "platform/curl_dxe.h"

typedef struct {
    char url[1200], name[FS_NAME_N], temp[FS_PATH_N];
    uint64_t expected, received;
    uint32_t last_progress;
    FILE *file;
    CURL *easy;
    CURLM *multi;
    const CurlApi *curl;
    const CurlWsApi *ws;
    struct curl_slist *headers;
    int attached, upload;
} PrpTransfer;

typedef PrpTransfer PrpDownload;

/* NULL path cancels an unused grant with DELETE. Invalid files also
 * start DELETE, with a caller-visible reason in problem. */
int prp_upload_start(PrpTransfer *d, const char *path, const CurlApi *curl,
                     const CurlWsApi *ws, int (*ca)(void *), const char **problem);
int prp_upload_offer(PrpTransfer *d, const char *host, int tls, const char *url);
/* 1 pending, 0 success, negative failure or unexpected HTTP status. */
int prp_transfer_step(PrpTransfer *d);
int prp_transfer_cancel(PrpTransfer *d);

int prp_download_offer(PrpDownload *d, const char *host, int tls, const char *url,
                       const char *name, uint64_t size);
int prp_download_start(PrpDownload *d, const char *folder, const CurlApi *curl,
                       const CurlWsApi *ws, int (*ca)(void *));
/* 1 pending, 0 published, -1 transfer failure, -2 cleanup failure, -3 timeout. */
int prp_download_step(PrpDownload *d);
int prp_download_cancel(PrpDownload *d);

#endif
