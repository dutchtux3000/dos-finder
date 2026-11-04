#include <stdio.h>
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
