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

int ftp_network_start(void);
const char *ftp_network_error(void);
/* Return NULL on success or a short display message on failure. */
const char *network_info_read(NetworkInfo *info);

#endif
