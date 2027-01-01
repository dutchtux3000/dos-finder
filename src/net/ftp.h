#ifndef FINDER_NET_FTP_H
#define FINDER_NET_FTP_H

#include <stdio.h>
#include "net/profile.h"

/* A file can have a full component after the last browsable directory. */
#define FTP_FILE_PATH_N (CONNECTION_PATH_N + FS_NAME_N)
#define FTP_CONNECT_TIMEOUT_SEC 12L

typedef struct FtpSession FtpSession;
/* Receives a known FTP command verb. Arguments and replies stay private. */
typedef void (*FtpCommandHook)(void *ctx, const char *verb);

enum {
    FTP_ERR_NETWORK = 1100,
    FTP_ERR_CA,
    FTP_ERR_TYPE,
    FTP_ERR_CLOSED,
    FTP_ERR_WATT,
    FTP_ERR_CUSTOM_CA,
    FTP_ERR_NETWORK_MODULE,
    FTP_ERR_CURL_MODULE,
    FTP_ERR_LOGIN
};

int ftp_network_probe(void);
const char *ftp_error(int err);
int ftp_open(const ConnectionProfile *profile, const char *password, FtpSession **out);
void ftp_close(FtpSession *session);
int ftp_list(FtpSession *session, const char *path, FolderListing *out, FsHooks *hooks,
             FtpCommandHook command);
int ftp_transfer(FtpSession *session, const char *path, FILE *file, int upload,
                 unsigned long size, const char *local, FsHooks *hooks);
int ftp_mkdir(FtpSession *session, const char *path);
int ftp_delete(FtpSession *session, const char *path, int directory);
int ftp_rename(FtpSession *session, const char *path, const char *dest);
int ftp_child_path(char *out, size_t capacity, const char *dir, const char *name);

#endif
