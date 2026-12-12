#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dlfcn.h>
#include <sys/dxe.h>
#include "platform/dxe.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"

/* One DXE in its own DPMI block. Stock dlopen uses malloc, and DJGPP
 * free keeps those pages, so About would stay high after unload.
 * The caller holds any dependency open for the life of this image. */

typedef struct ExpEnt {
    unsigned long offset;
    char name[1];
} __attribute__((packed)) ExpEnt;

typedef struct UnresEnt {
    unsigned short n_rel;
    unsigned short n_abs;
    char name[1];
} __attribute__((packed)) UnresEnt;

typedef struct DxeImage {
    char *block;
    char *section;
    char *exp;
    long fini;
    int nexp;
    unsigned long exp_bytes, section_bytes;
} DxeImage;

static int
read_full(int fd, void *buf, unsigned long n)
{
    unsigned char *p;
    unsigned long got;
    int r;

    p = (unsigned char *)buf;
    got = 0;
    while (got < n) {
        r = (int)read(fd, p + got, n - got > 65536ul ? 65536ul : (size_t)(n - got));
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (r == 0) {
            return -1;
        }
        got += (unsigned long)r;
    }
    return 0;
}

static const char *
dxe_reason(int err)
{
    if (err == DXE_MISSING) {
        return "missing";
    }
    if (err == DXE_READ) {
        return "unreadable";
    }
    if (err == DXE_NOMEM) {
        return "not enough memory";
    }
    if (err == DXE_BAD) {
        return "bad module";
    }
    return "ok";
}

static int
fail_open(const char *path, unsigned long started, int err, int fd, void *discardable,
          void *block)
{
    if (fd >= 0) {
        close(fd);
    }
    free(discardable);
    plat_block_free(block);
    plat_log_step(started, "Load module %s: error %d (%s)", path != NULL ? path : "",
                  err, dxe_reason(err));
    return err;
}

static int
reloc_in(unsigned long sec_size, long off)
{
    if (off < 0 || sec_size < sizeof(long)) {
        return 0;
    }
    if ((unsigned long)off > sec_size - sizeof(long)) {
        return 0;
    }
    return 1;
}

static int
exports_fit(char *exp, int nexp, unsigned long bytes)
{
    unsigned long at, name;
    int i;

    at = 0;
    for (i = 0; i < nexp; i++) {
        if (at > bytes || bytes - at < sizeof(unsigned long)) {
            return 0;
        }
        name = at + sizeof(unsigned long);
        while (name < bytes && exp[name] != '\0') {
            name++;
        }
        if (name >= bytes) {
            return 0;
        }
        at = name + 1;
    }
    return 1;
}

static int
open_image(const char *path, const char *dependency_name, void *dependency,
           void *(*resolve)(const char *), void **out)
{
    dxe3_header hdr;
    DxeImage *image;
    unsigned long started, hdrsize, discard_n, sec_size, sec_file;
    unsigned long dep_size, unres_size;
    char *block, *section, *discardable, *scan;
    int fd, i, j, nrel, nunres, err;
    long sym;

    if (out != NULL) {
        *out = NULL;
    }
    started = plat_msec();
    plat_log("Load module %s", path != NULL ? path : "");
    if (path == NULL || path[0] == '\0' || out == NULL || sizeof(dxe3_header) != 80) {
        return fail_open(path, started, DXE_BAD, -1, NULL, NULL);
    }
    fd = open(path, O_RDONLY | O_BINARY);
    if (fd < 0) {
        err = errno == ENOENT ? DXE_MISSING : DXE_READ;
        return fail_open(path, started, err, -1, NULL, NULL);
    }
    if (read_full(fd, &hdr, sizeof(hdr)) != 0) {
        return fail_open(path, started, DXE_READ, fd, NULL, NULL);
    }
    if (hdr.magic != DXE_MAGIC || hdr.element_size != -1 || hdr.major > 1
        || hdr.symbol_offset < (LONG32)sizeof(hdr)
        || hdr.n_deps != (dependency != NULL ? 1 : 0) || hdr.nrelocs < 0
        || hdr.n_exp_syms <= 0 || hdr.n_unres_syms < 0 || hdr.dep_size < 0
        || hdr.unres_size < 0 || hdr.sec_size < 0 || hdr.sec_f_size < 0
        || hdr.sec_f_size > hdr.sec_size) {
        return fail_open(path, started, DXE_BAD, fd, NULL, NULL);
    }
    if (resolve != NULL
        && (hdr._init != -1 || hdr._fini != -1 || hdr.n_exp_syms != 1)) {
        return fail_open(path, started, DXE_BAD, fd, NULL, NULL);
    }
    hdrsize = (unsigned long)hdr.symbol_offset - sizeof(hdr);
    sec_size = (unsigned long)hdr.sec_size;
    sec_file = (unsigned long)hdr.sec_f_size;
    dep_size = (unsigned long)hdr.dep_size;
    unres_size = (unsigned long)hdr.unres_size;
    nrel = (int)hdr.nrelocs;
    if (hdrsize > 1024ul * 1024ul || sec_size > 16ul * 1024ul * 1024ul
        || hdrsize > (unsigned long)-1 - sec_size
        || dep_size > (unsigned long)-1 - unres_size || nrel > 1000000
        || (unsigned long)nrel
               > ((unsigned long)-1 - (dep_size + unres_size)) / sizeof(long)) {
        return fail_open(path, started, DXE_BAD, fd, NULL, NULL);
    }
    discard_n = dep_size + unres_size + (unsigned long)nrel * sizeof(long);
    block = (char *)plat_block_alloc_pages(hdrsize + sec_size);
    if (block == NULL) {
        return fail_open(path, started, DXE_NOMEM, fd, NULL, NULL);
    }
    discardable = (char *)malloc(discard_n != 0 ? discard_n : 1);
    if (discardable == NULL) {
        return fail_open(path, started, DXE_NOMEM, fd, NULL, block);
    }
    section = block + hdrsize;
    if (read_full(fd, block, hdrsize + sec_file) != 0
        || read_full(fd, discardable, discard_n) != 0) {
        return fail_open(path, started, DXE_READ, fd, discardable, block);
    }
    close(fd);
    fd = -1;
    if (sec_size > sec_file) {
        memset(section + sec_file, 0, sec_size - sec_file);
    }
    if (!exports_fit(block, (int)hdr.n_exp_syms, hdrsize)) {
        return fail_open(path, started, DXE_BAD, -1, discardable, block);
    }
    if (dependency != NULL
            ? (dependency_name == NULL || dep_size != strlen(dependency_name) + 1
               || memcmp(discardable, dependency_name, dep_size) != 0)
            : dep_size != 0) {
        return fail_open(path, started, DXE_BAD, -1, discardable, block);
    }
    scan = discardable + dep_size;
    nunres = (int)hdr.n_unres_syms;
    for (i = 0; i < nunres; i++) {
        UnresEnt *ent;
        long *rel;
        unsigned long used;

        if ((unsigned long)(scan - discardable) > discard_n
            || discard_n - (unsigned long)(scan - discardable)
                   < sizeof(unsigned short) * 2) {
            return fail_open(path, started, DXE_BAD, -1, discardable, block);
        }
        ent = (UnresEnt *)scan;
        used = 0;
        while (used < discard_n - (unsigned long)(scan + 4 - discardable)
               && ent->name[used] != '\0') {
            used++;
        }
        if (used >= discard_n - (unsigned long)(scan + 4 - discardable)) {
            return fail_open(path, started, DXE_BAD, -1, discardable, block);
        }
        rel = (long *)(ent->name + used + 1);
        if ((unsigned long)(ent->n_rel + ent->n_abs) > discard_n / sizeof(long)
            || (unsigned long)((char *)rel - discardable)
                   > discard_n
                         - (unsigned long)(ent->n_rel + ent->n_abs) * sizeof(long)) {
            return fail_open(path, started, DXE_BAD, -1, discardable, block);
        }
        if (resolve != NULL) {
            sym = (long)(size_t)resolve(ent->name);
        } else {
            sym = (long)(size_t)dxe_sym(dependency, ent->name);
            if (sym == 0) {
                sym = (long)(size_t)dlsym(RTLD_DEFAULT, ent->name);
            }
        }
        if (sym == 0) {
            return fail_open(path, started, DXE_BAD, -1, discardable, block);
        }
        for (j = 0; j < ent->n_rel; j++) {
            char *fix;

            if (!reloc_in(sec_size, rel[j])) {
                return fail_open(path, started, DXE_BAD, -1, discardable, block);
            }
            fix = section + rel[j];
            *(long *)fix = sym - (long)fix - (long)sizeof(long);
        }
        for (j = 0; j < ent->n_abs; j++) {
            if (!reloc_in(sec_size, rel[ent->n_rel + j])) {
                return fail_open(path, started, DXE_BAD, -1, discardable, block);
            }
            *(long *)(section + rel[ent->n_rel + j]) += sym;
        }
        scan = (char *)(rel + ent->n_rel + ent->n_abs);
    }
    if ((unsigned long)(scan - discardable) > discard_n
        || discard_n - (unsigned long)(scan - discardable)
               < (unsigned long)nrel * sizeof(long)) {
        return fail_open(path, started, DXE_BAD, -1, discardable, block);
    }
    for (i = 0; i < nrel; i++) {
        if (!reloc_in(sec_size, ((long *)scan)[i])) {
            return fail_open(path, started, DXE_BAD, -1, discardable, block);
        }
        *(long *)(section + ((long *)scan)[i]) += (long)section;
    }
    free(discardable);
    discardable = NULL;
    if (hdr._init >= 0 && (unsigned long)hdr._init < sec_size) {
        ((void (*)(void))(hdr._init + (long)section))();
    }
    image = (DxeImage *)malloc(sizeof(*image));
    if (image == NULL) {
        if (hdr._fini >= 0 && (unsigned long)hdr._fini < sec_size) {
            ((void (*)(void))(hdr._fini + (long)section))();
        }
        return fail_open(path, started, DXE_NOMEM, -1, NULL, block);
    }
    image->block = block;
    image->section = section;
    image->exp = block;
    image->fini = -1;
    if (hdr._fini >= 0 && (unsigned long)hdr._fini < sec_size) {
        image->fini = hdr._fini;
    }
    image->nexp = (int)hdr.n_exp_syms;
    image->exp_bytes = hdrsize;
    image->section_bytes = sec_size;
    *out = image;
    plat_log_step(started, "Load module %s: %lu image bytes, error 0 (ok)", path,
                  sec_size);
    return DXE_OK;
}

int
dxe_open(const char *path, void **out)
{
    return dxe_open_with_dependency(path, NULL, NULL, out);
}

int
dxe_open_with_dependency(const char *path, const char *dependency_name,
                         void *dependency, void **out)
{
    return open_image(path, dependency_name, dependency, NULL, out);
}

int
dxe_open_app(const char *path, void *(*resolve)(const char *), void **out)
{
    if (resolve == NULL) {
        if (out != NULL) {
            *out = NULL;
        }
        return DXE_BAD;
    }
    return open_image(path, NULL, NULL, resolve, out);
}

int
dxe_contains(void *handle, const void *address, unsigned long bytes)
{
    DxeImage *image;
    size_t off, base, ptr;

    image = handle;
    if (image == NULL || address == NULL) return 0;
    base = (size_t)image->section;
    ptr = (size_t)address;
    if (ptr < base) return 0;
    off = ptr - base;
    return off <= image->section_bytes && bytes <= image->section_bytes - off;
}

void *
dxe_sym_sized(void *handle, const char *name, unsigned long bytes)
{
    DxeImage *image;
    unsigned long at, end;
    int i;

    if (handle == NULL || name == NULL) {
        return NULL;
    }
    image = (DxeImage *)handle;
    at = 0;
    end = image->exp_bytes;
    for (i = 0; i < image->nexp; i++) {
        ExpEnt *ent;
        unsigned long n;

        if (at > end || end - at < sizeof(unsigned long)) {
            return NULL;
        }
        ent = (ExpEnt *)(image->exp + at);
        n = 0;
        while (at + sizeof(unsigned long) + n < end && ent->name[n] != '\0') {
            n++;
        }
        if (at + sizeof(unsigned long) + n >= end) {
            return NULL;
        }
        if (strcmp(ent->name, name) == 0) {
            if (ent->offset >= image->section_bytes
                || bytes > image->section_bytes - ent->offset) {
                return NULL;
            }
            return image->section + ent->offset;
        }
        at += sizeof(unsigned long) + n + 1;
    }
    return NULL;
}

void *
dxe_sym(void *handle, const char *name)
{
    return dxe_sym_sized(handle, name, 1);
}

unsigned long
dxe_allocated_bytes(const void *handle)
{
    const DxeImage *image = handle;

    return image ? plat_block_allocated_bytes(image->block) + sizeof(*image) : 0;
}

void
dxe_close(void *handle)
{
    DxeImage *image;
    unsigned long started;

    if (handle == NULL) {
        return;
    }
    image = (DxeImage *)handle;
    started = plat_msec();
    plat_log("Unload module image");
    if (image->fini >= 0 && image->section != NULL) {
        ((void (*)(void))(image->fini + (long)image->section))();
    }
    plat_block_free(image->block);
    free(image);
    plat_log_step(started, "Unload module image: error 0 (ok)");
}
