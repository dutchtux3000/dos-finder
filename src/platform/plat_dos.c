#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __DJGPP__
#include <dos.h>
#include <mntent.h>
#include <go32.h>
#include <dpmi.h>
#endif
#include "platform/plat.h"

int
plat_init_ex(const char *dosroot)
{
    (void)dosroot;
    return 0;
}

int
plat_init(void)
{
    return 0;
}

void
plat_shutdown(void)
{
}

void
plat_beep(void)
{
    (void)write(1, "\a", 1);
}

int
plat_is_dos(void)
{
    return 1;
}

unsigned long
plat_mem_remaining(void)
{
#ifdef __DJGPP__
    return (unsigned long)_go32_dpmi_remaining_physical_memory();
#else
    return 4ul * 1024ul * 1024ul;
#endif
}

void
plat_mem_info(unsigned long *total_k, unsigned long *unused_k)
{
    unsigned long rem;
    rem = plat_mem_remaining();
    if (unused_k) {
        *unused_k = rem / 1024ul;
    }
    if (total_k) {
        *total_k = rem / 1024ul + 256ul;
    }
}

int
plat_mkdir(const char *host)
{
    if (mkdir(host, 0) == 0) {
        return 0;
    }
    return errno ? errno : -1;
}

const char *
plat_sandbox(void)
{
    return "";
}

int
plat_host_path(const char *logical, char *host, int n)
{
    char letter;
    const char *p;
    char parts[16][14];
    int np, ci, i, len;
    char comp[14];

    if (logical == NULL || host == NULL || n < 4) {
        return PLAT_ERR_SANDBOX;
    }
    if (!((logical[0] >= 'A' && logical[0] <= 'Z')
          || (logical[0] >= 'a' && logical[0] <= 'z'))
        || logical[1] != ':') {
        return PLAT_ERR_SANDBOX;
    }
    letter = (char)toupper((unsigned char)logical[0]);
    p = logical + 2;
    if (*p == '/' || *p == '\\') {
        p++;
    }
    np = 0;
    while (*p) {
        ci = 0;
        while (*p && *p != '/' && *p != '\\') {
            if (ci < 12) {
                comp[ci++] = *p;
            }
            p++;
        }
        if (*p == '/' || *p == '\\') {
            p++;
        }
        comp[ci] = '\0';
        if (comp[0] == '\0' || (comp[0] == '.' && comp[1] == '\0')) {
            continue;
        }
        if (comp[0] == '.' && comp[1] == '.' && comp[2] == '\0') {
            if (np > 0) {
                np--;
            }
            continue;
        }
        if (np < 16) {
            strncpy(parts[np], comp, 13);
            parts[np][13] = '\0';
            np++;
        }
    }
    host[0] = letter;
    host[1] = ':';
    host[2] = '/';
    host[3] = '\0';
    len = 3;
    for (i = 0; i < np; i++) {
        ci = (int)strlen(parts[i]);
        if (len + ci + 1 >= n) {
            return ENAMETOOLONG;
        }
        if (len > 3) {
            host[len++] = '/';
        }
        memcpy(host + len, parts[i], (size_t)ci);
        len += ci;
        host[len] = '\0';
    }
    return 0;
}

int
plat_list_drives(char *letters, int max)
{
    int n = 0;
#ifdef __DJGPP__
    FILE *fp;
    struct mntent *mnt;
    char L;
    fp = setmntent("", "r");
    if (fp) {
        while ((mnt = getmntent(fp)) != NULL && n < max) {
            if (mnt->mnt_dir && mnt->mnt_dir[0] && mnt->mnt_dir[1] == ':') {
                L = (char)toupper((unsigned char)mnt->mnt_dir[0]);
                if (L >= 'C' && L <= 'Z') {
                    letters[n++] = L;
                }
            }
        }
        endmntent(fp);
    }
    if (n == 0 && n < max) {
        letters[n++] = 'C';
    }
#else
    if (max > 0) {
        letters[n++] = 'C';
    }
#endif
    return n;
}

int
plat_disk_space(int letter, unsigned long *total_k, unsigned long *free_k)
{
#ifdef __DJGPP__
    struct diskfree_t df;
    unsigned long spc, bps, tot, fr;
    if (_dos_getdiskfree((unsigned)(letter - 'A' + 1), &df) != 0) {
        if (total_k) {
            *total_k = 0;
        }
        if (free_k) {
            *free_k = 0;
        }
        return -1;
    }
    spc = df.sectors_per_cluster;
    bps = df.bytes_per_sector;
    tot = df.total_clusters;
    fr = df.avail_clusters;
    if (total_k) {
        *total_k = (spc * bps / 1024ul) * tot;
    }
    if (free_k) {
        *free_k = (spc * bps / 1024ul) * fr;
    }
    return 0;
#else
    (void)letter;
    if (total_k) {
        *total_k = 0;
    }
    if (free_k) {
        *free_k = 0;
    }
    return -1;
#endif
}
