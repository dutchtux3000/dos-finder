#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <unistd.h>
#ifdef __DJGPP__
#include <dpmi.h>
#include <fcntl.h>
#include <go32.h>
#include <sys/movedata.h>
#endif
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

int
plat_natcasecmp(const char *a, const char *b)
{
    const char *az, *bz;
    unsigned char ca, cb;
    int za, zb, bias;

    if (a == NULL) {
        a = "";
    }
    if (b == NULL) {
        b = "";
    }
    while (*a != '\0' || *b != '\0') {
        if (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {
            az = a;
            bz = b;
            while (*a == '0') {
                a++;
            }
            while (*b == '0') {
                b++;
            }
            za = (int)(a - az);
            zb = (int)(b - bz);
            bias = 0;
            while (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {
                if (bias == 0 && *a != *b) {
                    bias = ((unsigned char)*a < (unsigned char)*b) ? -1 : 1;
                }
                a++;
                b++;
            }
            /* More significant digits is a larger number. Do not
             * parse the run; a long name would overflow an integer. */
            if (*a >= '0' && *a <= '9') {
                return 1;
            }
            if (*b >= '0' && *b <= '9') {
                return -1;
            }
            if (bias != 0) {
                return bias;
            }
            if (za != zb) {
                return (za < zb) ? -1 : 1;
            }
            continue;
        }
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
        if (*a != '\0') {
            a++;
        }
        if (*b != '\0') {
            b++;
        }
    }
    return 0;
}

/* Nothing opens implicitly: all callers are harmless without --log. */
static FILE *g_log;
static unsigned long g_log_start;

int
plat_log_active(void)
{
    return g_log != NULL;
}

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

static int
copy_out(char *out, int n, const char *src)
{
    int len;

    len = (int)strlen(src);
    if (out == NULL || len + 1 > n) {
        return ENAMETOOLONG;
    }
    memcpy(out, src, (size_t)len + 1);
    return 0;
}

static int
is_drive_path(const char *s)
{
    char c;

    if (s == NULL || s[1] != ':') {
        return 0;
    }
    c = s[0];
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static char
drive_letter(char c)
{
    if (c >= 'a' && c <= 'z') {
        return (char)(c - 'a' + 'A');
    }
    return c;
}

static int
join_rel(const char *dir, const char *rel, char *out, int n)
{
    char combined[PLAT_PATH_N];
    int ld, lr, slash;

    if (dir == NULL || rel == NULL) {
        return PLAT_ERR_SANDBOX;
    }
    ld = (int)strlen(dir);
    lr = (int)strlen(rel);
    slash = 1;
    if (ld > 0 && (dir[ld - 1] == '/' || dir[ld - 1] == '\\')) {
        slash = 0;
    }
    if (ld + slash + lr + 1 > (int)sizeof(combined)) {
        return ENAMETOOLONG;
    }
    memcpy(combined, dir, (size_t)ld);
    if (slash) {
        combined[ld] = '/';
        ld++;
    }
    memcpy(combined + ld, rel, (size_t)lr + 1);
    return plat_dos_path(combined, out, n);
}

#ifndef __DJGPP__
static int
host_clean(const char *in, char *out, int n)
{
    char buf[PLAT_PATH_N];
    int i, start, comp, len;

    if (in == NULL || in[0] != '/' || out == NULL || n < 2) {
        return -1;
    }
    buf[0] = '/';
    len = 1;
    i = 0;
    while (in[i] == '/') {
        i++;
    }
    while (in[i] != '\0') {
        start = i;
        while (in[i] != '\0' && in[i] != '/') {
            i++;
        }
        comp = i - start;
        if (comp == 2 && in[start] == '.' && in[start + 1] == '.') {
            while (len > 1 && buf[len - 1] != '/') {
                len--;
            }
            if (len > 1 && buf[len - 1] == '/') {
                len--;
            }
            if (len < 1) {
                buf[0] = '/';
                len = 1;
            }
        } else if (comp > 1 || (comp == 1 && in[start] != '.')) {
            if (len > 1) {
                if (len + 1 >= (int)sizeof(buf)) {
                    return -1;
                }
                buf[len++] = '/';
            }
            if (len + comp >= (int)sizeof(buf)) {
                return -1;
            }
            memcpy(buf + len, in + start, (size_t)comp);
            len += comp;
        }
        while (in[i] == '/') {
            i++;
        }
    }
    buf[len] = '\0';
    if (len + 1 > n) {
        return -1;
    }
    memcpy(out, buf, (size_t)len + 1);
    return 0;
}

static int
slash_copy(const char *arg, char *out, int n)
{
    int i;

    for (i = 0; arg[i] != '\0'; i++) {
        if (i >= n - 1) {
            return -1;
        }
        out[i] = (arg[i] == '\\') ? '/' : arg[i];
    }
    out[i] = '\0';
    return 0;
}

/* Map a cleaned host path under the sandbox to C:/... A path outside
 * the sandbox, or one that is not inside a volume directory, fails. */
static int
host_to_logical(const char *host, char *logical, int n)
{
    const char *sand, *rest;
    char dos[PLAT_PATH_N];
    char letter;
    int slen, rlen;

    sand = plat_sandbox();
    if (sand == NULL || sand[0] == '\0' || host == NULL || host[0] != '/') {
        return PLAT_ERR_SANDBOX;
    }
    slen = (int)strlen(sand);
    if (strncmp(host, sand, (size_t)slen) != 0
        || (host[slen] != '\0' && host[slen] != '/')) {
        return PLAT_ERR_SANDBOX;
    }
    rest = host + slen;
    if (rest[0] == '/') {
        rest++;
    }
    if (rest[0] == '\0'
        || !((rest[0] >= 'A' && rest[0] <= 'Z')
             || (rest[0] >= 'a' && rest[0] <= 'z'))
        || (rest[1] != '\0' && rest[1] != '/')) {
        return PLAT_ERR_SANDBOX;
    }
    letter = drive_letter(rest[0]);
    dos[0] = letter;
    dos[1] = ':';
    dos[2] = '/';
    if (rest[1] == '/') {
        rest += 2;
        rlen = (int)strlen(rest);
        if (3 + rlen >= (int)sizeof(dos)) {
            return ENAMETOOLONG;
        }
        memcpy(dos + 3, rest, (size_t)rlen + 1);
    } else {
        dos[3] = '\0';
    }
    return plat_dos_path(dos, logical, n);
}

static int
host_abs(const char *arg, char *out, int n)
{
    char cwd[PLAT_PATH_N];
    char joined[PLAT_PATH_N];
    int lc, la;

    if (arg == NULL || arg[0] == '\0') {
        return -1;
    }
    if (arg[0] == '/') {
        return host_clean(arg, out, n);
    }
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        return -1;
    }
    lc = (int)strlen(cwd);
    la = (int)strlen(arg);
    if (lc + 1 + la + 1 > (int)sizeof(joined)) {
        return -1;
    }
    memcpy(joined, cwd, (size_t)lc);
    joined[lc] = '/';
    memcpy(joined + lc + 1, arg, (size_t)la + 1);
    return host_clean(joined, out, n);
}
#endif

static int
logical_cwd(char *out, int n)
{
#ifdef __DJGPP__
    char raw[PLAT_PATH_N];

    if (getcwd(raw, sizeof(raw)) != NULL && plat_dos_path(raw, out, n) == 0) {
        return 0;
    }
#else
    char raw[PLAT_PATH_N];
    char clean[PLAT_PATH_N];

    if (getcwd(raw, sizeof(raw)) != NULL
        && host_clean(raw, clean, (int)sizeof(clean)) == 0
        && host_to_logical(clean, out, n) == 0) {
        return 0;
    }
#endif
    return plat_install_dir(out, n);
}

static int
drive_dir(char letter, char *out, int n)
{
    char cur[260];
    int e;

    letter = drive_letter(letter);
    e = logical_cwd(cur, (int)sizeof(cur));
    if (e == 0 && drive_letter(cur[0]) == letter && cur[1] == ':') {
        return copy_out(out, n, cur);
    }
#ifdef __DJGPP__
    {
        __dpmi_regs r;
        char raw[260], dos[PLAT_PATH_N], zeros[260];
        unsigned long started;
        int error, lfn;

        /* Another drive's current directory. The current drive already
         * came from getcwd and does not touch the disk again. */
        plat_log("path drive %c: query", letter);
        started = plat_msec();
        memset(zeros, 0, sizeof(zeros));
        dosmemput(zeros, sizeof(zeros), __tb);
        memset(&r, 0, sizeof(r));
        lfn = _use_lfn(0) != 0;
        if (lfn) {
            r.x.ax = 0x7147;
        } else {
            r.h.ah = 0x47;
        }
        r.h.dl = (unsigned char)(letter - 'A' + 1);
        r.x.ds = (unsigned short)(__tb >> 4);
        r.x.si = (unsigned short)(__tb & 15);
        error = 0;
        if (__dpmi_int(0x21, &r) != 0 || (r.x.flags & 1) != 0) {
            error = r.x.ax != 0 ? (int)r.x.ax : EIO;
        }
        if (error == 0) {
            dosmemget(__tb, sizeof(raw), raw);
            raw[(int)sizeof(raw) - 1] = '\0';
            if (snprintf(dos, sizeof(dos), "%c:/%s", letter, raw)
                < (int)sizeof(dos)
                && plat_dos_path(dos, out, n) == 0) {
                plat_log_step(started, "path drive %c: %s", letter, out);
                return 0;
            }
            error = ENAMETOOLONG;
        }
        plat_log_step(started, "path drive %c: error %d", letter, error);
    }
#endif
    if (n < 4) {
        return ENAMETOOLONG;
    }
    out[0] = letter;
    out[1] = ':';
    out[2] = '/';
    out[3] = '\0';
    return 0;
}

int
plat_user_path(const char *arg, char *logical, int n)
{
    char base[260];
    char combined[PLAT_PATH_N];
    int e;

    if (arg == NULL || arg[0] == '\0' || logical == NULL || n < 4) {
        return PLAT_ERR_SANDBOX;
    }
    if (is_drive_path(arg)) {
        if (arg[2] == '\0') {
            return drive_dir(arg[0], logical, n);
        }
        if (arg[2] == '/' || arg[2] == '\\') {
            return plat_dos_path(arg, logical, n);
        }
        e = drive_dir(arg[0], base, (int)sizeof(base));
        if (e != 0) {
            return e;
        }
        return join_rel(base, arg + 2, logical, n);
    }
#ifndef __DJGPP__
    {
        char slashed[PLAT_PATH_N];
        char host[PLAT_PATH_N];

        if (slash_copy(arg, slashed, (int)sizeof(slashed)) == 0
            && host_abs(slashed, host, (int)sizeof(host)) == 0
            && host_to_logical(host, logical, n) == 0) {
            return 0;
        }
    }
#endif
    e = logical_cwd(base, (int)sizeof(base));
    if (e != 0) {
        return e;
    }
    if (arg[0] == '/' || arg[0] == '\\') {
        if (snprintf(combined, sizeof(combined), "%c:%s",
                     drive_letter(base[0]), arg) >= (int)sizeof(combined)) {
            return ENAMETOOLONG;
        }
        return plat_dos_path(combined, logical, n);
    }
    return join_rel(base, arg, logical, n);
}
