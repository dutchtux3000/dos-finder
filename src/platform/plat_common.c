#include <stddef.h>
#include "platform/plat.h"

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
