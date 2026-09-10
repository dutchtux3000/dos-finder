#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <fcntl.h>
#include "platform/plat.h"

static char g_sandbox[PLAT_PATH_N];
static int g_sandbox_len;

static int
join2(char *out, int n, const char *a, const char *b)
{
    int la, lb;
    la = (int)strlen(a);
    lb = (int)strlen(b);
    if (la + 1 + lb + 1 > n) {
        return -1;
    }
    memcpy(out, a, (size_t)la);
    out[la] = '/';
    memcpy(out + la + 1, b, (size_t)lb);
    out[la + 1 + lb] = '\0';
    return 0;
}

static void
ensure_file(const char *host, const char *text)
{
    FILE *fp;
    struct stat st;
    if (stat(host, &st) == 0) {
        return;
    }
    fp = fopen(host, "wb");
    if (fp == NULL) {
        return;
    }
    if (text) {
        fputs(text, fp);
    }
    fclose(fp);
}

int
plat_init_ex(const char *dosroot)
{
    char cwd[PLAT_PATH_N], tmp[PLAT_PATH_N], *rp;
    const char *src;
    int n;

    memset(g_sandbox, 0, sizeof(g_sandbox));
    if (dosroot == NULL || dosroot[0] == '\0') {
        dosroot = "dosroot";
    }
    if (dosroot[0] == '/') {
        src = dosroot;
    } else {
        if (getcwd(cwd, sizeof(cwd)) == NULL) {
            return -1;
        }
        if (join2(tmp, (int)sizeof(tmp), cwd, dosroot) != 0) {
            return -1;
        }
        src = tmp;
    }
    mkdir(src, 0755);
    rp = realpath(src, NULL);
    if (rp == NULL) {
        strncpy(g_sandbox, src, sizeof(g_sandbox) - 1);
    } else {
        strncpy(g_sandbox, rp, sizeof(g_sandbox) - 1);
        free(rp);
    }
    g_sandbox[sizeof(g_sandbox) - 1] = '\0';
    n = (int)strlen(g_sandbox);
    while (n > 1 && g_sandbox[n - 1] == '/') {
        g_sandbox[--n] = '\0';
    }
    g_sandbox_len = n;

    if (join2(tmp, (int)sizeof(tmp), g_sandbox, "C") == 0) {
        mkdir(tmp, 0755);
    }
    if (join2(tmp, (int)sizeof(tmp), g_sandbox, "C/SYSTOOLS") == 0) {
        mkdir(tmp, 0755);
    }
    if (join2(tmp, (int)sizeof(tmp), g_sandbox, "C/WELCOME.TXT") == 0) {
        ensure_file(tmp,
            "Welcome to DOS Finder.\r\n"
            "\r\n"
            "A System 6/7-style file manager for 32-bit DOS.\r\n"
            "Open disks and folders, copy, move, and delete.\r\n");
    }
    return 0;
}

int
plat_init(void)
{
    return plat_init_ex("dosroot");
}

void
plat_shutdown(void)
{
}

void
plat_beep(void)
{
    (void)write(2, "\a", 1);
}

int
plat_is_dos(void)
{
    return 0;
}

void
plat_mem_info(unsigned long *total_k, unsigned long *unused_k)
{
    if (total_k) {
        *total_k = 4096ul;
    }
    if (unused_k) {
        *unused_k = 2048ul;
    }
}

int
plat_mkdir(const char *host)
{
    if (mkdir(host, 0755) == 0) {
        return 0;
    }
    return errno ? errno : -1;
}

const char *
plat_sandbox(void)
{
    return g_sandbox;
}

int
plat_host_path(const char *logical, char *host, int n)
{
    char letter;
    const char *p;
    char accum[PLAT_PATH_N];
    char comp[64];
    int ci, alen;
    struct stat st;

    if (logical == NULL || host == NULL || n < 4 || g_sandbox_len < 1) {
        return PLAT_ERR_SANDBOX;
    }
    if (!((logical[0] >= 'A' && logical[0] <= 'Z')
          || (logical[0] >= 'a' && logical[0] <= 'z'))
        || logical[1] != ':') {
        return PLAT_ERR_SANDBOX;
    }
    letter = (char)toupper((unsigned char)logical[0]);
    {
        char let[2];
        let[0] = letter;
        let[1] = '\0';
        if (join2(accum, (int)sizeof(accum), g_sandbox, let) != 0) {
            return -1;
        }
    }
    p = logical + 2;
    if (*p == '/' || *p == '\\') {
        p++;
    }
    while (*p) {
        ci = 0;
        while (*p && *p != '/' && *p != '\\') {
            if (ci < (int)sizeof(comp) - 1) {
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
            return PLAT_ERR_SANDBOX;
        }
        alen = (int)strlen(accum);
        if (alen + 1 + ci + 1 >= (int)sizeof(accum)) {
            return ENAMETOOLONG;
        }
        accum[alen] = '/';
        memcpy(accum + alen + 1, comp, (size_t)ci + 1);
    }
    if (lstat(accum, &st) == 0 && S_ISLNK(st.st_mode)) {
        char real[PLAT_PATH_N];
        if (realpath(accum, real) == NULL) {
            return PLAT_ERR_SANDBOX;
        }
        if (strncmp(real, g_sandbox, (size_t)g_sandbox_len) != 0
            || (real[g_sandbox_len] != '\0' && real[g_sandbox_len] != '/')) {
            return PLAT_ERR_SANDBOX;
        }
        strncpy(accum, real, sizeof(accum) - 1);
        accum[sizeof(accum) - 1] = '\0';
    }
    if ((int)strlen(accum) >= n) {
        return ENAMETOOLONG;
    }
    strcpy(host, accum);
    return 0;
}

int
plat_list_drives(char *letters, int max)
{
    char path[PLAT_PATH_N], let[2];
    struct stat st;
    int n, L;
    n = 0;
    let[1] = '\0';
    for (L = 'C'; L <= 'Z' && n < max; L++) {
        let[0] = (char)L;
        if (join2(path, (int)sizeof(path), g_sandbox, let) != 0) {
            continue;
        }
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
            letters[n++] = (char)L;
        }
    }
    return n;
}

int
plat_disk_space(int letter, unsigned long *total_k, unsigned long *free_k)
{
    char path[PLAT_PATH_N], let[2];
    struct statvfs vf;
    unsigned long b, tot, fr;
    let[0] = (char)letter;
    let[1] = '\0';
    if (join2(path, (int)sizeof(path), g_sandbox, let) != 0) {
        return -1;
    }
    if (statvfs(path, &vf) != 0) {
        if (total_k) {
            *total_k = 0;
        }
        if (free_k) {
            *free_k = 0;
        }
        return -1;
    }
    b = (unsigned long)vf.f_frsize ? (unsigned long)vf.f_frsize
                                    : (unsigned long)vf.f_bsize;
    tot = (unsigned long)vf.f_blocks;
    fr = (unsigned long)vf.f_bavail;
    if (total_k) {
        *total_k = (b / 1024ul) * tot + ((b % 1024ul) * tot) / 1024ul;
    }
    if (free_k) {
        *free_k = (b / 1024ul) * fr + ((b % 1024ul) * fr) / 1024ul;
    }
    return 0;
}
