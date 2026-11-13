#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#ifdef __DJGPP__
#include <time.h>
#else
#include <sys/time.h>
#endif
#include <stddef.h>
#include <string.h>
#include "platform/plat.h"

void
plat_format_dos_version(unsigned v, char *out, int n)
{
    unsigned major, minor;

    if (out == NULL || n < 8) {
        return;
    }
    major = (v >> 8) & 0xffu;
    minor = v & 0xffu;
    sprintf(out, "%u.%02u", major, minor);
}

int
plat_cpu_label(unsigned cpu, char *out, int n)
{
    const char *name;

    if (out == NULL || n < 2) {
        return 0;
    }
    name = NULL;
    if (cpu == 2) {
        name = "80286";
    } else if (cpu == 3) {
        name = "80386";
    } else if (cpu == 4) {
        name = "80486";
    } else if (cpu >= 5) {
        name = "Pentium or higher";
    }
    if (name != NULL) {
        if ((int)strlen(name) + 1 > n) {
            return 0;
        }
        strcpy(out, name);
        return 1;
    }
    if (n < 4) {
        return 0;
    }
    sprintf(out, "%u", cpu);
    return 1;
}

int
plat_readonly(const char *host)
{
    int attrs;

    if (plat_get_attrs(host, &attrs) != 0) {
        return -1;
    }
    return (attrs & PLAT_ATTR_RDONLY) ? 1 : 0;
}

int
plat_set_readonly(const char *host, int on)
{
    int attrs, e;

    e = plat_get_attrs(host, &attrs);
    if (e != 0) {
        return e;
    }
    if (on) {
        attrs |= PLAT_ATTR_RDONLY;
    } else {
        attrs &= ~PLAT_ATTR_RDONLY;
    }
    return plat_set_attrs(host, attrs);
}

unsigned long
plat_e801_ram_kb(unsigned ax, unsigned bx, unsigned cx, unsigned dx)
{
    unsigned long below, blocks, total;

    below = (unsigned long)(ax & 0xffffu);
    blocks = (unsigned long)(bx & 0xffffu);
    /* Some BIOSes leave AX and BX at 0 and return the size in CX/DX. */
    if (below == 0 && blocks == 0) {
        below = (unsigned long)(cx & 0xffffu);
        blocks = (unsigned long)(dx & 0xffffu);
    }
    /* AX above 15MB is not this call. A reading of only the first
     * megabyte is not installed extended memory. */
    if (below > 0x3C00ul) {
        return 0;
    }
    total = 1024ul + below + blocks * 64ul;
    if (total <= 1024ul) {
        return 0;
    }
    return total;
}

unsigned long
plat_ah88_ram_kb(unsigned ax)
{
    unsigned long ext;

    ext = (unsigned long)(ax & 0xffffu);
    if (ext == 0) {
        return 0;
    }
    return 1024ul + ext;
}

unsigned long
plat_k_from_clusters(unsigned long bytes_per_cluster, unsigned long clusters)
{
    unsigned long whole, extra;

    if (bytes_per_cluster == 0 || clusters == 0) {
        return 0;
    }
    /* Divide the cluster first. Multiplying sectors by bytes and then
     * dividing by 1024 turns a 512-byte floppy cluster into 0. */
    whole = bytes_per_cluster / 1024ul;
    extra = bytes_per_cluster % 1024ul;
    return whole * clusters
        + (clusters / 1024ul) * extra
        + ((clusters % 1024ul) * extra) / 1024ul;
}

int
plat_clamp_int(int v, int lo, int hi)
{
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

int
plat_pathcasecmp(const char *a, const char *b)
{
    unsigned char ca, cb;
    if (a == NULL) {
        a = "";
    }
    if (b == NULL) {
        b = "";
    }
    while (*a || *b) {
        ca = (unsigned char)*a;
        cb = (unsigned char)*b;
        if (ca >= 'a' && ca <= 'z') {
            ca = (unsigned char)(ca - 'a' + 'A');
        }
        if (cb >= 'a' && cb <= 'z') {
            cb = (unsigned char)(cb - 'a' + 'A');
        }
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        if (*a) {
            a++;
        }
        if (*b) {
            b++;
        }
    }
    return 0;
}

/* Nothing opens implicitly: all callers are harmless without --log. */
static FILE *g_log;
static unsigned long g_log_start;

unsigned long
plat_msec(void)
{
#ifdef __DJGPP__
    uclock_t ticks;

    ticks = uclock();
    return (unsigned long)(ticks / UCLOCKS_PER_SEC) * 1000ul
        + (unsigned long)((ticks % UCLOCKS_PER_SEC) * 1000
                          / UCLOCKS_PER_SEC);
#else
    struct timeval tv;

    if (gettimeofday(&tv, NULL) != 0) {
        return 0;
    }
    return (unsigned long)tv.tv_sec * 1000ul
        + (unsigned long)tv.tv_usec / 1000ul;
#endif
}

int
plat_log_switch(const char *arg)
{
    if (arg == NULL) {
        return 0;
    }
    if (plat_pathcasecmp(arg, "--log") == 0) {
        return 1;
    }
#ifdef __DJGPP__
    if (plat_pathcasecmp(arg, "/log") == 0) {
        return 1;
    }
#endif
    return 0;
}

int
plat_log_requested(int argc, char **argv)
{
    int i;

    for (i = 1; argv != NULL && i < argc; i++) {
        if (plat_log_switch(argv[i])) {
            return 1;
        }
    }
    return 0;
}

void
plat_log_close(void)
{
    if (g_log != NULL) {
        fclose(g_log);
        g_log = NULL;
    }
}

static void
log_open(const char *name, const char *mode)
{
    char dir[PLAT_PATH_N], logical[PLAT_PATH_N], host[PLAT_PATH_N];
    int saved_errno, len;

    saved_errno = errno;
    plat_log_close();
    if (name != NULL && plat_install_dir(dir, (int)sizeof(dir)) == 0) {
        len = (int)strlen(dir);
        if (len + (int)strlen(name) + 2 <= (int)sizeof(logical)) {
            memcpy(logical, dir, (size_t)len);
            if (len > 0 && dir[len - 1] != '/') {
                logical[len++] = '/';
            }
            strcpy(logical + len, name);
            if (plat_host_path(logical, host, (int)sizeof(host)) == 0) {
                g_log = fopen(host, mode);
            }
        }
    }
    g_log_start = plat_msec();
#ifndef __DJGPP__
    if (g_log == NULL) {
        fprintf(stderr, "DOS Finder: cannot open %s log\n",
                name != NULL ? name : "(unnamed)");
    }
#endif
    errno = saved_errno;
}

void
plat_log_open(const char *name)
{
    log_open(name, "w");
}

void
plat_log_append(const char *name)
{
    log_open(name, "a");
}

static void
log_line(unsigned long started, int timed, const char *fmt, va_list ap)
{
    char line[2048];
    unsigned long now;

    now = plat_msec();
    vsnprintf(line, sizeof(line), fmt, ap);
    fprintf(g_log, "%lu ms: %s", now - g_log_start, line);
    if (timed) {
        fprintf(g_log, " (%lu ms)", now - started);
    }
    fputc('\n', g_log);
    fflush(g_log);
#ifndef __DJGPP__
    fprintf(stderr, "%lu ms: %s", now - g_log_start, line);
    if (timed) {
        fprintf(stderr, " (%lu ms)", now - started);
    }
    fputc('\n', stderr);
#endif
}

void
plat_log(const char *fmt, ...)
{
    va_list ap;
    int saved_errno;

    if (g_log == NULL) {
        return;
    }
    saved_errno = errno;
    va_start(ap, fmt);
    log_line(0, 0, fmt, ap);
    va_end(ap);
    errno = saved_errno;
}

void
plat_log_step(unsigned long started, const char *fmt, ...)
{
    va_list ap;
    int saved_errno;

    if (g_log == NULL) {
        return;
    }
    saved_errno = errno;
    va_start(ap, fmt);
    log_line(started, 1, fmt, ap);
    va_end(ap);
    errno = saved_errno;
}

/* Normalize without imposing 8.3 policy: libc selects the volume's LFN API.
 * Creation policy is checked separately by fs_valid_name. Keep this pure
 * so host-side tests exercise the exact translation used before DOS I/O. */
int
plat_dos_path(const char *logical, char *host, int n)
{
    char path[260];
    const char *p, *start;
    int len, component, slash;

    if (logical == NULL || host == NULL || n < 4
        || !((logical[0] >= 'A' && logical[0] <= 'Z')
             || (logical[0] >= 'a' && logical[0] <= 'z'))
        || logical[1] != ':') {
        return PLAT_ERR_SANDBOX;
    }
    path[0] = logical[0] >= 'a' && logical[0] <= 'z'
        ? (char)(logical[0] - 'a' + 'A') : logical[0];
    path[1] = ':';
    path[2] = '/';
    len = 3;
    p = logical + 2;
    while (*p != '\0') {
        if (*p == '/' || *p == '\\') {
            p++;
            continue;
        }
        start = p;
        while (*p != '\0' && *p != '/' && *p != '\\') {
            p++;
        }
        component = (int)(p - start);
        if (component == 1 && start[0] == '.') {
            continue;
        }
        if (component == 2 && start[0] == '.' && start[1] == '.') {
            while (len > 3 && path[len - 1] != '/') {
                len--;
            }
            if (len > 3) {
                len--;
            }
            continue;
        }
        slash = len > 3;
        if (component > 255 || len + slash + component >= (int)sizeof(path)
            || len + slash + component >= n) {
            return ENAMETOOLONG;
        }
        if (slash) {
            path[len++] = '/';
        }
        memcpy(path + len, start, (size_t)component);
        len += component;
    }
    path[len] = '\0';
    memcpy(host, path, (size_t)len + 1);
    return 0;
}
