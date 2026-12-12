#ifndef FINDER_CONNECTION_PROFILE_H
#define FINDER_CONNECTION_PROFILE_H

#include "fs/fs.h"

#define CONNECTION_TYPE_FTPS "ftp" /* Existing profiles use this for explicit TLS. */
#define CONNECTION_TYPE_FTP "ftp-plain"
#define CONNECTION_PROFILE_MAX 24
/* A logical remote location adds an '@', a 10-digit profile ID and ':'. */
#define CONNECTION_PATH_N (FS_PATH_N - 12)

typedef struct {
    unsigned long id;
    char name[64];
    char type[16];
    char host[254];
    unsigned port;
    char folder[CONNECTION_PATH_N];
    char user[64];
    int skip_certificate;
    char certificate[FS_PATH_N];
} ConnectionProfile;

int connection_profiles_load(void);
int connection_profile_count(void);
/* Borrowed until the next successful save/delete or any reload. */
const ConnectionProfile *connection_profile_at(int index);
const ConnectionProfile *connection_profile_find(unsigned long id);
int connection_profile_save(const ConnectionProfile *profile);
int connection_profile_delete(unsigned long id);
int connection_remote_path_valid(const char *path);
unsigned long connection_path_id(const char *logical);
const char *connection_path_remote(const char *logical);
int connection_path_make(char *out, int capacity, unsigned long id, const char *remote);

#endif
