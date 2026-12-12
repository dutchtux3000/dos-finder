#ifndef FINDER_FTP_NET_H
#define FINDER_FTP_NET_H

#define NETWORK_DNS_MAX 10
#define NETWORK_IPV4_TEXT 16

typedef struct {
    char mac[18];
    char address[NETWORK_IPV4_TEXT];
    char mask[NETWORK_IPV4_TEXT];
    char gateway[NETWORK_IPV4_TEXT];
    char dns[NETWORK_DNS_MAX][NETWORK_IPV4_TEXT];
    int dns_count;
} NetworkInfo;

int ftp_network_acquire(void);
void ftp_network_release(void);
#ifdef __DJGPP__
typedef struct {
    int (*start)(void);
    void (*stop)(void);
    void (*read)(NetworkInfo *info);
} NetworkApi;

extern const NetworkApi finder_network_api;
void *ftp_network_image(void);
#endif

const char *ftp_network_error(void);
/* Initialize *held to zero. A successful read holds one network reference
 * until the caller calls ftp_network_release and resets *held to zero. */
const char *network_info_read(NetworkInfo *info, int *held);

#endif
