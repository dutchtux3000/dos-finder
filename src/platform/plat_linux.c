#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <fcntl.h>
#ifdef __linux__
#include <sys/sysinfo.h>
#include <linux/stat.h>
#endif
#include "platform/plat.h"

static char g_sandbox[PLAT_PATH_N];
static int g_sandbox_len;

/* Heap break at the first plat_init. Used only when /proc has no size. */
static int g_mem_snap;
static int g_have_brk;
static char *g_brk0;

static void
plat_mem_snap(void)
{
    if (g_mem_snap) {
        return;
    }
    g_brk0 = (char *)sbrk(0);
    if (g_brk0 == (char *)-1) {
        g_brk0 = 0;
        g_have_brk = 0;
    } else {
        g_have_brk = 1;
    }
    g_mem_snap = 1;
}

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

    plat_mem_snap();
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
    if (join2(tmp, (int)sizeof(tmp), g_sandbox, "C.VOL") == 0) {
        ensure_file(tmp, "MS-DOS\r\n");
    }
    return 0;
}

int
plat_init(void)
{
    return plat_init_ex("dosroot");
}

void
plat_set_exe(const char *argv0)
{
    (void)argv0;
}

int
plat_sibling_path(const char *name, char *out, int n)
{
    char exe[PLAT_PATH_N], *slash;
    ssize_t len;
    size_t dir_len, name_len;

    len = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (len < 0) return -1;
    exe[len] = '\0';
    slash = strrchr(exe, '/');
    if (len == (ssize_t)sizeof(exe) - 1 || slash == NULL) {
        errno = ENAMETOOLONG;
        return -1;
    }
    dir_len = (size_t)(slash + 1 - exe);
    name_len = strlen(name) + 1;
    if (n <= 0 || dir_len + name_len > (size_t)n) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(out, exe, dir_len);
    memcpy(out + dir_len, name, name_len);
    return 0;
}

int
plat_install_dir(char *logical, int n)
{
    if (logical == NULL || n < 4) {
        return -1;
    }
    logical[0] = 'C';
    logical[1] = ':';
    logical[2] = '/';
    logical[3] = '\0';
    return 0;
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

int
plat_dosbox_rescan(int letter)
{
    (void)letter;
    return 0;
}

int
plat_dos_version(char *out, int n)
{
    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    return 0;
}

unsigned long
plat_mem_remaining(void)
{
#ifdef __linux__
    long pages, psz;
    pages = sysconf(_SC_AVPHYS_PAGES);
    psz = sysconf(_SC_PAGESIZE);
    if (pages > 0 && psz > 0) {
        return (unsigned long)pages * (unsigned long)psz;
    }
#endif
    return 8ul * 1024ul * 1024ul;
}

static unsigned long
host_phys_bytes(void)
{
#ifdef __linux__
    struct sysinfo si;
    long pages, psz;
    unsigned long unit;

    if (sysinfo(&si) == 0) {
        unit = si.mem_unit ? (unsigned long)si.mem_unit : 1ul;
        return (unsigned long)si.totalram * unit;
    }
    pages = sysconf(_SC_PHYS_PAGES);
    psz = sysconf(_SC_PAGESIZE);
    if (pages > 0 && psz > 0) {
        return (unsigned long)pages * (unsigned long)psz;
    }
#endif
    return 0;
}

/* Total virtual size of this process. 0 when /proc cannot be read. */
static unsigned long
proc_size_bytes(void)
{
    FILE *fp;
    char line[96];
    const char *p;
    unsigned long kb;

    fp = fopen("/proc/self/status", "r");
    if (fp == NULL) {
        return 0;
    }
    kb = 0;
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (strncmp(line, "VmSize:", 7) != 0) {
            continue;
        }
        p = line + 7;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        kb = 0;
        while (*p >= '0' && *p <= '9') {
            kb = kb * 10ul + (unsigned long)(*p - '0');
            p++;
        }
        break;
    }
    fclose(fp);
    return kb * 1024ul;
}

static unsigned long
heap_growth_bytes(void)
{
    char *now;

    if (!g_have_brk || g_brk0 == 0) {
        return 0;
    }
    now = (char *)sbrk(0);
    if (now == (char *)-1 || now < g_brk0) {
        return 0;
    }
    return (unsigned long)(now - g_brk0);
}

void
plat_mem_info(unsigned long *phys_k, unsigned long *used_k)
{
    unsigned long used;

    if (phys_k) {
        *phys_k = host_phys_bytes() / 1024ul;
    }
    used = proc_size_bytes();
    if (used == 0) {
        used = heap_growth_bytes();
    }
    if (used_k) {
        *used_k = used / 1024ul;
    }
}

void
plat_mem_stats(PlatMemStats *stats)
{
    FILE *fp;
    char line[128];
    unsigned long committed, limit;
    int have_committed, have_limit;

    if (stats == NULL) {
        return;
    }
    memset(stats, 0, sizeof(*stats));
    plat_mem_info(&stats->physical_k, &stats->used_k);
    fp = fopen("/proc/meminfo", "r");
    if (fp == NULL) {
        return;
    }
    committed = limit = 0;
    have_committed = have_limit = 0;
    while (fgets(line, sizeof(line), fp) != NULL) {
        if (sscanf(line, "Committed_AS: %lu kB", &committed) == 1) {
            have_committed = 1;
        } else if (sscanf(line, "CommitLimit: %lu kB", &limit) == 1) {
            have_limit = 1;
        }
    }
    fclose(fp);
    if (have_committed) {
        stats->virtual_allocated_k = committed;
        stats->have_virtual_allocated = 1;
    }
    if (have_committed && have_limit) {
        stats->virtual_available_k = limit > committed ? limit - committed : 0;
        stats->have_virtual_available = 1;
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
    char comp[256];
    int ci, alen;
    struct stat st;

    if (logical == NULL || host == NULL || n < 4) {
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
        /* Logging resolves the install directory before plat_init.
         * Use the default root then, without creating any directories. */
        if (join2(accum, (int)sizeof(accum), g_sandbox_len > 0 ? g_sandbox : "dosroot",
                  let)
            != 0) {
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
            if (ci >= (int)sizeof(comp) - 1) {
                return ENAMETOOLONG;
            }
            comp[ci++] = *p;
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

static int
cd_marker(int letter)
{
    char path[PLAT_PATH_N];
    char name[8];
    struct stat st;

    name[0] = (char)letter;
    name[1] = '.';
    name[2] = 'C';
    name[3] = 'D';
    name[4] = '\0';
    if (join2(path, (int)sizeof(path), g_sandbox, name) != 0) {
        return 0;
    }
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

int
plat_drive_kind(int letter)
{
    plat_log("plat_drive_kind %c: called", letter);
    letter = toupper((unsigned char)letter);
    if (letter == 'A' || letter == 'B') {
        return PLAT_DRIVE_FLOPPY;
    }
    /* No MSCDEX on the host. dosroot/D.CD (next to D.VOL) marks a CD-ROM. */
    if (letter >= 'C' && letter <= 'Z' && cd_marker(letter)) {
        return PLAT_DRIVE_CDROM;
    }
    return PLAT_DRIVE_HARD;
}

int
plat_eject(int letter)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("plat_eject %c: called", letter);
    err = plat_drive_kind(letter) == PLAT_DRIVE_CDROM ? 0 : ENODEV;
    /* The sandbox simulates opening the tray without hiding the drive. */
    plat_log_step(started, "plat_eject %c: error %d (%s)", letter, err,
                  err == 0 ? "ok" : strerror(err));
    if (err != 0) {
        errno = err;
    }
    return err == 0 ? 0 : -1;
}

int
plat_list_drives(char *letters, int max)
{
    char path[PLAT_PATH_N], let[2];
    struct stat st;
    int n, L;
    plat_log("plat_list_drives called");
    n = 0;
    let[1] = '\0';
    for (L = 'A'; L <= 'Z' && n < max; L++) {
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
    plat_log("plat_disk_space %c: called", letter);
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

int
plat_volume_label(int letter, char *out, int n)
{
    char path[PLAT_PATH_N], name[8], buf[32];
    FILE *fp;
    int i, len;

    plat_log("plat_volume_label %c: called", letter);
    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (out == NULL || n < 2) {
        return -1;
    }
    letter = toupper((unsigned char)letter);
    name[0] = (char)letter;
    name[1] = '.';
    name[2] = 'V';
    name[3] = 'O';
    name[4] = 'L';
    name[5] = '\0';
    if (join2(path, (int)sizeof(path), g_sandbox, name) != 0) {
        return -1;
    }
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return -1;
    }
    if (fgets(buf, (int)sizeof(buf), fp) == NULL) {
        fclose(fp);
        return -1;
    }
    fclose(fp);
    len = (int)strlen(buf);
    while (len > 0
           && (buf[len - 1] == '\n' || buf[len - 1] == '\r' || buf[len - 1] == ' ')) {
        buf[--len] = '\0';
    }
    i = 0;
    while (buf[i] == ' ') {
        i++;
    }
    if (buf[i] == '\0' || strchr(buf + i, '/') != NULL
        || strchr(buf + i, '\\') != NULL) {
        return -1;
    }
    strncpy(out, buf + i, (size_t)n - 1);
    out[n - 1] = '\0';
    if ((int)strlen(out) > 11) {
        out[11] = '\0';
    }
    return 0;
}

int
plat_set_volume_label(int letter, const char *label)
{
    char path[PLAT_PATH_N], temp[PLAT_PATH_N], name[16], root[4];
    struct stat st;
    FILE *fp;
    int err, fd;

    if (label == NULL || label[0] == '\0' || strlen(label) > 11) return EINVAL;
    letter = toupper((unsigned char)letter);
    if (letter < 'A' || letter > 'Z') return ENODEV;
    if (plat_drive_kind(letter) == PLAT_DRIVE_CDROM) return EROFS;
    snprintf(root, sizeof(root), "%c:/", letter);
    if (plat_host_path(root, path, sizeof(path)) != 0) return ENODEV;
    if (stat(path, &st) != 0) return errno;
    if (!S_ISDIR(st.st_mode)) return ENODEV;
    snprintf(name, sizeof(name), "%c.VOL", letter);
    if (join2(path, sizeof(path), g_sandbox, name) != 0) return ENAMETOOLONG;
    snprintf(name, sizeof(name), "%c.VOL.XXXXXX", letter);
    if (join2(temp, sizeof(temp), g_sandbox, name) != 0) return ENAMETOOLONG;
    fd = mkstemp(temp);
    if (fd < 0) return errno;
    fp = fdopen(fd, "wb");
    if (fp == NULL) {
        err = errno;
        close(fd);
        unlink(temp);
        return err;
    }
    err = fprintf(fp, "%s\n", label) < 0 ? errno : 0;
    if (fclose(fp) != 0 && err == 0) {
        err = errno;
    }
    if (err == 0 && rename(temp, path) != 0) {
        err = errno;
    }
    if (err != 0) {
        unlink(temp);
    }
    return err;
}

int
plat_media_space(int letter, unsigned long *total_k, unsigned long *free_k)
{
    plat_log("plat_media_space %c: called", letter);
    return plat_disk_space(letter, total_k, free_k);
}

int
plat_media_label(int letter, char *out, int n)
{
    plat_log("plat_media_label %c: called", letter);
    return plat_volume_label(letter, out, n);
}

/* Samba's DOS attribute record. Text form "0xNN" is the attribute byte. */
#define DOS_XATTR "user.DOSATTRIB"

static int
parse_dos_attr(const char *s, int n, int *out)
{
    int i, v, d;

    i = 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t')) {
        i++;
    }
    if (i + 2 >= n || s[i] != '0' || (s[i + 1] != 'x' && s[i + 1] != 'X')) {
        return -1;
    }
    i += 2;
    if (i >= n || s[i] == '\0' || s[i] == '\n' || s[i] == '\r') {
        return -1;
    }
    v = 0;
    for (; i < n; i++) {
        if (s[i] == '\0' || s[i] == '\n' || s[i] == '\r' || s[i] == ' ') {
            break;
        }
        if (s[i] >= '0' && s[i] <= '9') {
            d = s[i] - '0';
        } else if (s[i] >= 'a' && s[i] <= 'f') {
            d = s[i] - 'a' + 10;
        } else if (s[i] >= 'A' && s[i] <= 'F') {
            d = s[i] - 'A' + 10;
        } else {
            return -1;
        }
        v = (v << 4) | d;
        if (v > 0xff) {
            return -1;
        }
    }
    *out = v;
    return 0;
}

/* 0 and *bits set when the record is missing or the filesystem has none. */
static int
read_xattr_bits(const char *host, int *bits)
{
    char buf[32];
    int n, v;

    *bits = 0;
    n = (int)getxattr(host, DOS_XATTR, buf, sizeof(buf) - 1);
    if (n < 0) {
        if (errno == ENODATA || errno == ENOTSUP
#ifdef EOPNOTSUPP
            || errno == EOPNOTSUPP
#endif
        ) {
            return 0;
        }
        return -1;
    }
    if (n > (int)sizeof(buf) - 1) {
        n = (int)sizeof(buf) - 1;
    }
    buf[n] = '\0';
    if (parse_dos_attr(buf, n, &v) != 0) {
        return 0;
    }
    *bits = v & PLAT_ATTR_MASK;
    return 0;
}

static int
xattr_unsupported(int err)
{
    if (err == ENOTSUP) {
        return 1;
    }
#ifdef EOPNOTSUPP
    if (err == EOPNOTSUPP) {
        return 1;
    }
#endif
    return 0;
}

int
plat_get_attrs(const char *host, int *attrs)
{
    struct stat st;
    int bits, extra;

    if (host == NULL || attrs == NULL) {
        return -1;
    }
    if (stat(host, &st) != 0) {
        return errno ? errno : -1;
    }
    bits = 0;
    if (access(host, W_OK) != 0) {
        bits |= PLAT_ATTR_RDONLY;
    }
    if (read_xattr_bits(host, &extra) != 0) {
        return errno ? errno : -1;
    }
    bits |= extra & (PLAT_ATTR_HIDDEN | PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH);
    *attrs = bits;
    return 0;
}

int
plat_set_attrs(const char *host, int attrs)
{
    struct stat st;
    mode_t orig, final;
    char buf[8];
    int want, stored, err, n;

    if (host == NULL || stat(host, &st) != 0) {
        return errno ? errno : -1;
    }
    want = attrs & PLAT_ATTR_MASK;
    if (read_xattr_bits(host, &stored) != 0) {
        return errno ? errno : -1;
    }
    orig = st.st_mode;
    if (want & PLAT_ATTR_RDONLY) {
        final = orig & ~(mode_t)(S_IWUSR | S_IWGRP | S_IWOTH);
    } else {
        final = orig | (mode_t)S_IWUSR;
    }
    /* user xattrs need write permission. Put it back in the final mode. */
    if ((orig & (mode_t)S_IWUSR) == 0) {
        if (chmod(host, orig | (mode_t)S_IWUSR) != 0) {
            return errno ? errno : -1;
        }
    }
    n = sprintf(buf, "0x%02x", want);
    if (setxattr(host, DOS_XATTR, buf, (size_t)n + 1, 0) != 0) {
        err = errno ? errno : -1;
        if (xattr_unsupported(err) && (want & ~PLAT_ATTR_RDONLY) == 0
            && (stored & ~PLAT_ATTR_RDONLY) == 0) {
            if (chmod(host, final) != 0) {
                return errno ? errno : -1;
            }
            return 0;
        }
        chmod(host, orig);
        return err;
    }
    if (chmod(host, final) != 0) {
        err = errno ? errno : -1;
        chmod(host, orig);
        return err;
    }
    return 0;
}

int
plat_creation_time(const char *host, unsigned long *out)
{
#ifdef __linux__
    struct statx sx;

    if (host == NULL || out == NULL) {
        return 0;
    }
    memset(&sx, 0, sizeof(sx));
#ifndef SYS_statx
    return 0;
#else
    if (syscall(SYS_statx, AT_FDCWD, host, 0, STATX_BTIME, &sx) != 0) {
        return 0;
    }
    if ((sx.stx_mask & STATX_BTIME) == 0 || sx.stx_btime.tv_sec <= 0) {
        return 0;
    }
    *out = (unsigned long)sx.stx_btime.tv_sec;
    return 1;
#endif
#else
    (void)host;
    (void)out;
    return 0;
#endif
}

int
plat_local_now(int *year, int *mon, int *day, int *hour, int *min, int *sec, int *hund)
{
    struct timeval tv;
    struct tm tm;

    if (gettimeofday(&tv, NULL) != 0) {
        return -1;
    }
    if (localtime_r(&tv.tv_sec, &tm) == NULL) {
        return -1;
    }
    if (year) {
        *year = tm.tm_year + 1900;
    }
    if (mon) {
        *mon = tm.tm_mon + 1;
    }
    if (day) {
        *day = tm.tm_mday;
    }
    if (hour) {
        *hour = tm.tm_hour;
    }
    if (min) {
        *min = tm.tm_min;
    }
    if (sec) {
        *sec = tm.tm_sec;
    }
    if (hund) {
        *hund = (int)(tv.tv_usec / 10000);
        if (*hund > 99) {
            *hund = 99;
        }
    }
    return 0;
}

int
plat_name_limits(const char *logical, int *component, int *path)
{
    (void)logical;
    *component = 255;
    *path = 260;
    return 1;
}

/* In-memory disc. There is no sound device and no MSCDEX on Linux. */
static int g_cd_letter;
static int g_cd_play;
static int g_cd_pause;
static unsigned long g_cd_frame;
static unsigned long g_cd_end;
static unsigned long g_cd_ms;

static int
cd_norm(int letter)
{
    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    if (letter < 'A' || letter > 'Z') {
        return 0;
    }
    return letter;
}

static int
cd_time_ok(int minute, int sec, int frame, unsigned long *out)
{
    if (minute < 0 || minute > 99 || sec < 0 || sec > 59 || frame < 0 || frame > 74) {
        return 0;
    }
    *out = (unsigned long)minute * 60ul * 75ul + (unsigned long)sec * 75ul
           + (unsigned long)frame;
    return 1;
}

static int
cd_have(const PlatCdToc *toc, int number)
{
    int i;

    for (i = 0; i < toc->n; i++) {
        if (toc->track[i].number == number) {
            return 1;
        }
    }
    return 0;
}

static void
cd_store(PlatCdToc *toc, int number, int data, unsigned long start)
{
    if (number < 1 || number > PLAT_CD_MAX || toc->n >= PLAT_CD_MAX) {
        return;
    }
    if (cd_have(toc, number)) {
        return;
    }
    toc->track[toc->n].number = number;
    toc->track[toc->n].data = data ? 1 : 0;
    toc->track[toc->n].start_frame = start;
    toc->n++;
    if (data) {
        toc->has_data = 1;
    } else {
        toc->audio_n++;
    }
}

static void
cd_parse_line(PlatCdToc *toc, char *line)
{
    char *s;
    int number, minute, sec, frame;
    unsigned long start;

    s = line;
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    if (*s == '\0' || *s == '#') {
        return;
    }
    if (strncmp(s, "lead", 4) == 0 && (s[4] == ' ' || s[4] == '\t')
        && sscanf(s + 4, " %d:%d:%d", &minute, &sec, &frame) == 3
        && cd_time_ok(minute, sec, frame, &start)) {
        toc->lead_frame = start;
        return;
    }
    if (sscanf(s, "%d data %d:%d:%d", &number, &minute, &sec, &frame) == 4
        && cd_time_ok(minute, sec, frame, &start)) {
        toc->has_data = 1;
        cd_store(toc, number, 1, start);
        return;
    }
    if (sscanf(s, "%d %d:%d:%d", &number, &minute, &sec, &frame) == 4
        && cd_time_ok(minute, sec, frame, &start)) {
        cd_store(toc, number, 0, start);
    }
}

static void
cd_read_file(int letter, PlatCdToc *toc)
{
    char path[PLAT_PATH_N];
    char name[8];
    char line[80];
    FILE *fp;

    name[0] = (char)letter;
    name[1] = '.';
    name[2] = 'C';
    name[3] = 'D';
    name[4] = 'A';
    name[5] = '\0';
    if (join2(path, (int)sizeof(path), g_sandbox, name) != 0) {
        return;
    }
    fp = fopen(path, "r");
    if (fp == NULL) {
        return;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        cd_parse_line(toc, line);
    }
    fclose(fp);
}

int
plat_cd_toc(int letter, PlatCdToc *out)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("cd toc %c: called", letter);
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
    }
    letter = cd_norm(letter);
    err = 0;
    if (letter == 0 || !cd_marker(letter)) {
        err = ENODEV;
    } else if (out == NULL) {
        err = EINVAL;
    } else {
        cd_read_file(letter, out);
        out->err = 0;
    }
    if (out != NULL) {
        out->err = err;
    }
    plat_log_step(started, "cd toc %c: %d tracks, error %d (%s)",
                  letter != 0 ? letter : '?',
                  (out != NULL && err == 0) ? out->audio_n : 0, err,
                  err != 0 ? strerror(err) : "ok");
    return err;
}

int
plat_cd_play(int letter, unsigned long start_frame, unsigned long nframes)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("cd play %c: frame %lu count %lu", letter, start_frame, nframes);
    letter = cd_norm(letter);
    err = 0;
    if (letter == 0 || !cd_marker(letter)) {
        err = ENODEV;
    } else if (nframes == 0) {
        err = EINVAL;
    } else {
        g_cd_letter = letter;
        g_cd_frame = start_frame;
        g_cd_end = start_frame + nframes;
        g_cd_play = 1;
        g_cd_pause = 0;
        g_cd_ms = plat_msec();
    }
    plat_log_step(started, "cd play %c: error %d (%s)", letter != 0 ? letter : '?', err,
                  err != 0 ? strerror(err) : "ok");
    return err;
}

int
plat_cd_stop(int letter)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("cd stop %c:", letter);
    letter = cd_norm(letter);
    err = 0;
    if (letter == 0 || !cd_marker(letter)) {
        err = ENODEV;
    } else if (g_cd_letter == letter && g_cd_play && !g_cd_pause) {
        g_cd_play = 0;
        g_cd_pause = 1;
    } else {
        if (g_cd_letter == letter) {
            g_cd_play = 0;
            g_cd_pause = 0;
            g_cd_frame = 0;
        }
    }
    plat_log_step(started, "cd stop %c: error %d (%s)", letter != 0 ? letter : '?', err,
                  err != 0 ? strerror(err) : "ok");
    return err;
}

int
plat_cd_resume(int letter)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("cd resume %c:", letter);
    letter = cd_norm(letter);
    err = 0;
    if (letter == 0 || !cd_marker(letter)) {
        err = ENODEV;
    } else if (!g_cd_pause || g_cd_letter != letter) {
        err = EINVAL;
    } else {
        g_cd_pause = 0;
        g_cd_play = 1;
        g_cd_ms = plat_msec();
    }
    plat_log_step(started, "cd resume %c: error %d (%s)", letter != 0 ? letter : '?',
                  err, err != 0 ? strerror(err) : "ok");
    return err;
}

int
plat_cd_position(int letter, unsigned long *frame, int *playing, int *paused)
{
    unsigned long now, dt;

    letter = cd_norm(letter);
    if (frame != NULL) {
        *frame = 0;
    }
    if (playing != NULL) {
        *playing = 0;
    }
    if (paused != NULL) {
        *paused = 0;
    }
    if (letter == 0 || letter != g_cd_letter) {
        return 0;
    }
    if (g_cd_play && !g_cd_pause) {
        now = plat_msec();
        dt = now - g_cd_ms;
        g_cd_ms = now;
        g_cd_frame += dt * 75ul / 1000ul;
        if (g_cd_frame >= g_cd_end) {
            g_cd_frame = g_cd_end;
            g_cd_play = 0;
            g_cd_pause = 0;
        }
    }
    if (frame != NULL) {
        *frame = g_cd_frame;
    }
    if (playing != NULL) {
        *playing = g_cd_play;
    }
    if (paused != NULL) {
        *paused = g_cd_pause;
    }
    return 0;
}

int
plat_cd_busy(int letter)
{
    letter = cd_norm(letter);
    if (letter == 0 || letter != g_cd_letter) {
        return 0;
    }
    return g_cd_play || g_cd_pause;
}

void
plat_cd_keep_playing(int letter)
{
    letter = cd_norm(letter);
    if (letter == 0 || letter != g_cd_letter) {
        return;
    }
    g_cd_pause = 0;
    g_cd_play = 1;
    g_cd_ms = plat_msec();
}

int
plat_local_drive(int letter)
{
    return plat_drive_kind(letter) != PLAT_DRIVE_CDROM;
}

/* The host sandbox can contain a DOS companion file with mixed case. */
int
plat_find_sidecar(const char *dir, char *spelling)
{
    char host[PLAT_PATH_N];
    struct dirent **entries;
    int count, i, found = 0;

    if (plat_host_path(dir, host, sizeof(host))) return PLAT_ERR_SANDBOX;
    count = scandir(host, &entries, NULL, NULL);
    if (count < 0) return errno;
    for (i = 0; i < count; i++) {
        if (!plat_pathcasecmp(entries[i]->d_name, spelling)) {
            strcpy(spelling, entries[i]->d_name);
            found++;
        }
        free(entries[i]);
    }
    free(entries);
    return found > 1 ? EEXIST : 0;
}

unsigned long
plat_floppy_serial(int letter)
{
    char root[] = "A:/", host[PLAT_PATH_N];
    struct stat st;

    if (letter != 'A' && letter != 'B') return 0;
    root[0] = (char)letter;
    if (plat_host_path(root, host, sizeof(host)) || stat(host, &st)) return 0;
    return st.st_ino;
}
