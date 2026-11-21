#ifndef ZIPIO_H
#define ZIPIO_H

/* C89 boundary for the vendored zip library. Callers must not include zip.h.
 * host paths are already translated (plat_host_path). Entry names use '/'. */

#define ZIPIO_OK        0
#define ZIPIO_NOTZIP    1
#define ZIPIO_AES       2
#define ZIPIO_PASSWORD  3
#define ZIPIO_SEEK      4
#define ZIPIO_IO        5
#define ZIPIO_NOMEM     6
#define ZIPIO_BADNAME   7
#define ZIPIO_NOSPACE   8
#define ZIPIO_NOTFOUND  9
#define ZIPIO_METHOD    10
#define ZIPIO_CANCEL    11
#define ZIPIO_TOOBIG    12

/* After n bytes land. Non-zero stops an extract and the partial file
 * is removed. A zip entry write finishes that entry, then the call
 * returns ZIPIO_CANCEL. */
typedef int (*ZipioTickFn)(void *ctx, unsigned long n);

/* Read the archive. *encrypted is 1 when a traditional PKWARE flag is set.
 * AES, strong encryption, and an offset past signed 32-bit are refused.
 * The file is not modified. */
int zipio_probe(const char *host, int *encrypted);

/* 1 when password opens the archive. Traditional PKWARE only. */
int zipio_password_ok(const char *host, const char *password);

typedef struct ZipioEnt {
    char name[256];
    unsigned long size;
    int is_dir;
    /* DOS stamp of this entry. 0 when the row is only an implied folder. */
    unsigned dos_time;
    unsigned dos_date;
} ZipioEnt;

/* One directory level. prefix is "" or "dir/sub" with no trailing slash.
 * password is NULL when the archive is not encrypted. *truncated is 1 when
 * more than max names exist at this level. */
int zipio_list(const char *host, const char *password, const char *prefix,
               ZipioEnt *ents, int max, int *n, int *truncated);

typedef int (*ZipioEachFn)(void *ctx, const char *name, int is_dir,
                           int is_link, unsigned long size,
                           unsigned dos_date, unsigned dos_time);

/* Every safe entry. Absolute names, drive letters, and ".." are skipped. */
int zipio_each(const char *host, const char *password,
               ZipioEachFn fn, void *ctx);

/* Extract one file onto a host path the caller already checked.
 * A symlink entry is written as a regular file.
 * tick may be NULL. It is called as destination bytes are written. */
int zipio_extract(const char *host, const char *password,
                  const char *entry, const char *dest_host);
int zipio_extract_tick(const char *host, const char *password,
                       const char *entry, const char *dest_host,
                       ZipioTickFn tick, void *ctx);

/* Stored, deflate, PKZIP shrink (method 1), and PKZIP implode (method 6).
 * Other methods are ZIPIO_METHOD. *out is one malloc block. */
int zipio_read(const char *host, const char *password, const char *entry,
               void **out, unsigned long *len);

/* Read into caller-owned storage. Capacity excludes any caller's terminator.
 * Too-small storage returns ZIPIO_TOOBIG without writing; *len is zero on
 * failure. Decoder workspace (including encrypted-entry buffers) is separate. */
int zipio_read_into(const char *host, const char *password, const char *entry,
                    void *buffer, unsigned long capacity, unsigned long *len);

/* Replace or add one entry. A directory name ends in '/'. */
int zipio_write(const char *host, const char *password, const char *entry,
                const void *data, unsigned long len);

int zipio_write_file(const char *host, const char *password, const char *entry,
                     const char *src_host);

/* tick may be NULL. It is called as source bytes are accepted. The
 * entry is finished either way. A non-zero tick then returns
 * ZIPIO_CANCEL after the entry is closed. */
int zipio_write_file_tick(const char *host, const char *password,
                          const char *entry, const char *src_host,
                          ZipioTickFn tick, void *ctx);

int zipio_delete(const char *host, const char *password,
                 char *const *names, int count);

/* Rename old_prefix and every entry under it to new_prefix inside one
 * archive. Payloads stay at the same offsets. A shorter name is absorbed
 * by a private extra field so the local header does not grow or shrink.
 * A Zip64 end record that only repeats the classic sizes is updated with
 * the central directory. ZIPIO_METHOD means the archive was not modified
 * and the caller can copy the entry instead. *changed may be NULL. */
int zipio_rename_prefix(const char *host, const char *old_prefix,
                        const char *new_prefix, int *changed);

/* Create an empty archive. password NULL leaves it unencrypted. */
int zipio_create(const char *host, const char *password);

#endif
