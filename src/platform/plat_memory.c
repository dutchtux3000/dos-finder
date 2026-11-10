#include <stdlib.h>
#include <string.h>
#include "platform/plat_memory.h"
#ifdef __DJGPP__
#include <dpmi.h>
#include <sys/nearptr.h>
#include <sys/segments.h>
#endif

/* Prefer directly releasable blocks at this size; malloc is the fallback. */
#define PLAT_BLOCK_DIRECT_MIN (32ul * 1024ul)
#define PLAT_BLOCK_MAGIC 0x70696342ul

typedef struct {
    unsigned long magic;
    unsigned long handle;
    unsigned long size;
    unsigned long direct_bytes;
} PlatBlock;

static unsigned long long g_direct_bytes;

unsigned long long
plat_block_direct_bytes(void)
{
    return g_direct_bytes;
}

#ifdef __DJGPP__
/* The DOS data segment stops at the malloc heap. A DPMI block past
 * that limit is not a near pointer, so open the limit once. sbrk leaves
 * it open. Without this, the block is freed and the caller uses malloc,
 * which does not return pages. */
static int
dpmi_ready(void)
{
    static int ready = -1;

    if (ready < 0) {
        ready = __djgpp_nearptr_enable() ? 1 : 0;
    }
    return ready;
}
#endif

static void *
dpmi_block(unsigned long bytes, unsigned long *handle)
{
#ifdef __DJGPP__
    __dpmi_meminfo info;
    unsigned long base, limit, off;

    if (!dpmi_ready()) {
        return NULL;
    }
    info.handle = 0;
    info.size = bytes;
    info.address = 0;
    if (__dpmi_allocate_memory(&info) != 0) {
        return NULL;
    }
    if (__dpmi_get_segment_base_address(_my_ds(), &base) != 0
        || info.address < base) {
        __dpmi_free_memory(info.handle);
        return NULL;
    }
    off = info.address - base;
    limit = __dpmi_get_segment_limit(_my_ds());
    /* A block past the DS limit cannot be used as a near pointer. */
    if (off > limit || bytes > limit - off) {
        __dpmi_free_memory(info.handle);
        return NULL;
    }
    *handle = info.handle;
    return (void *)off;
#else
    (void)bytes;
    (void)handle;
    return NULL;
#endif
}

void *
plat_block_alloc(unsigned long n)
{
    PlatBlock *b;
    unsigned long bytes, handle, page_size;
    int dpmi;

    if (n == 0 || n > (unsigned long)-1 - sizeof(PlatBlock)) {
        return NULL;
    }
    bytes = n + (unsigned long)sizeof(PlatBlock);
    handle = 0;
    dpmi = 0;
    b = NULL;
    if (n >= PLAT_BLOCK_DIRECT_MIN) {
        b = (PlatBlock *)dpmi_block(bytes, &handle);
        if (b != NULL) {
            dpmi = 1;
        }
    }
    if (b == NULL) {
        b = (PlatBlock *)malloc((size_t)bytes);
        if (b == NULL) {
            return NULL;
        }
        handle = 0;
    }
    b->magic = PLAT_BLOCK_MAGIC;
    b->handle = handle;
    b->size = n;
    /* Page-rounded allocation size, even for a DPMI handle of 0. */
    b->direct_bytes = 0;
    if (dpmi) {
        page_size = 4096ul;
#ifdef __DJGPP__
        if (__dpmi_get_page_size(&page_size) != 0 || page_size == 0) {
            page_size = 4096ul;
        }
#endif
        /* Reject sizes whose page rounding cannot fit in the header. */
        if (bytes > (unsigned long)-1 - (page_size - 1)) {
#ifdef __DJGPP__
            __dpmi_free_memory(handle);
#endif
            return NULL;
        }
        b->direct_bytes = ((bytes + page_size - 1) / page_size) * page_size;
        g_direct_bytes += b->direct_bytes;
    }
    return b + 1;
}

void
plat_block_free(void *p)
{
    PlatBlock *b;
    unsigned long handle, bytes;

    if (p == NULL) {
        return;
    }
    b = ((PlatBlock *)p) - 1;
    if (b->magic != PLAT_BLOCK_MAGIC) {
        return;
    }
    handle = b->handle;
    bytes = b->direct_bytes;
    b->magic = 0;
    if (b->direct_bytes != 0) {
#ifdef __DJGPP__
        if (__dpmi_free_memory(handle) == 0) {
            g_direct_bytes -= bytes;
        }
#else
        (void)bytes;
        (void)handle;
#endif
        return;
    }
    free(b);
}

void *
plat_block_realloc(void *p, unsigned long n)
{
    PlatBlock *b;
    void *q;
    unsigned long copy;

    if (p == NULL) {
        return plat_block_alloc(n);
    }
    if (n == 0) {
        plat_block_free(p);
        return NULL;
    }
    b = ((PlatBlock *)p) - 1;
    if (b->magic != PLAT_BLOCK_MAGIC) {
        return NULL;
    }
    if (n <= b->size) {
        return p;
    }
    q = plat_block_alloc(n);
    if (q == NULL) {
        return NULL;
    }
    copy = b->size;
    memcpy(q, p, (size_t)copy);
    plat_block_free(p);
    return q;
}
