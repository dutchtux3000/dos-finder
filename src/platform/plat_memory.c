#include <errno.h>
#include <stdint.h>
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

typedef struct PlatBlock {
    struct PlatBlock *next, *prev;
    PlatMemOwner owner;
    _Alignas(max_align_t) unsigned long magic;
    unsigned long handle;
    unsigned long size;
    unsigned long direct_bytes;
} PlatBlock;

static PlatMemOwner g_current_owner;

PlatMemOwner
plat_mem_select_owner(PlatMemOwner owner)
{
    PlatMemOwner previous;

    previous = g_current_owner;
    g_current_owner = owner;
    return previous;
}

PlatMemOwner
plat_mem_current_owner(void)
{
    return g_current_owner;
}

static unsigned long long g_direct_bytes;

/* Keep real libc pointers so host services and modules can exchange them.
 * Only app-owned heap allocations need a record. */
typedef struct HeapRecord {
    struct HeapRecord *next;
    void *p;
    size_t size;
    PlatMemOwner owner;
} HeapRecord;

#define HEAP_BUCKETS 127u
static HeapRecord *g_heap[HEAP_BUCKETS];
static PlatBlock *g_blocks;

static HeapRecord **
heap_lookup(const void *p)
{
    HeapRecord **link;

    link = &g_heap[((uintptr_t)p >> 3) % HEAP_BUCKETS];
    while (*link && (*link)->p != p) {
        link = &(*link)->next;
    }
    return link;
}

static void
heap_insert(HeapRecord *record, PlatMemOwner owner, void *p, size_t n)
{
    HeapRecord **link;

    link = heap_lookup(p);
    record->next = *link;
    record->owner = owner;
    record->p = p;
    record->size = n;
    *link = record;
}

void *
plat_mem_realloc(PlatMemOwner owner, void *p, size_t n)
{
    HeapRecord **link, *record;
    void *q;
    int error;

    if (p && !n) {
        plat_mem_free(p);
        return NULL;
    }
    if (n > PTRDIFF_MAX) {
        errno = ENOMEM;
        return NULL;
    }
    link = heap_lookup(p);
    record = *link;
    if (record == NULL && owner == PLAT_MEM_SHARED) return realloc(p, n);
    if (record == NULL) {
        record = malloc(sizeof(*record));
        if (record == NULL) return NULL;
    }
    q = realloc(p, n);
    if (q == NULL) {
        error = errno;
        if (record != *link) {
            free(record);
        }
        errno = error;
        return NULL;
    }
    if (record == *link) {
        *link = record->next;
        owner = record->owner;
    }
    heap_insert(record, owner, q, n);
    return q;
}

void *
plat_mem_malloc(PlatMemOwner owner, size_t n)
{
    return plat_mem_realloc(owner, NULL, n);
}

void *
plat_mem_calloc(PlatMemOwner owner, size_t count, size_t n)
{
    void *p;

    if (n != 0 && count > (size_t)-1 / n) {
        errno = ENOMEM;
        return NULL;
    }
    n *= count;
    p = plat_mem_malloc(owner, n);
    if (p) {
        memset(p, 0, n);
    }
    return p;
}

void
plat_mem_free(void *p)
{
    HeapRecord **link, *record;

    link = heap_lookup(p);
    record = *link;
    if (record) {
        *link = record->next;
        free(record);
    }
    free(p);
}

void
plat_mem_release_heap(PlatMemOwner owner)
{
    HeapRecord **link, *record;
    unsigned i;

    for (i = 0; i < HEAP_BUCKETS; i++) {
        link = &g_heap[i];
        while ((record = *link) != NULL) {
            if (record->owner != owner) {
                link = &record->next;
                continue;
            }
            *link = record->next;
            free(record->p);
            free(record);
        }
    }
}

static unsigned long
block_bytes(const PlatBlock *b)
{
    return b->direct_bytes ? b->direct_bytes : b->size + (unsigned long)sizeof(*b);
}

unsigned long
plat_mem_owner_bytes(PlatMemOwner owner)
{
    const HeapRecord *record;
    const PlatBlock *block;
    unsigned long bytes;
    unsigned i;

    if (owner == PLAT_MEM_SHARED) return 0;
    bytes = 0;
    for (i = 0; i < HEAP_BUCKETS; i++) {
        for (record = g_heap[i]; record; record = record->next) {
            if (record->owner == owner) {
                bytes += record->size;
            }
        }
    }
    for (block = g_blocks; block; block = block->next) {
        if (block->owner == owner) {
            bytes += block_bytes(block);
        }
    }
    return bytes;
}

void
plat_mem_block_set_owner(void *p, PlatMemOwner owner)
{
    PlatBlock *b;

    if (!p) return;
    b = ((PlatBlock *)p) - 1;
    if (b->owner == owner) return;
    if (b->owner != PLAT_MEM_SHARED) {
        if (b->prev) {
            b->prev->next = b->next;
        } else {
            g_blocks = b->next;
        }
        if (b->next) {
            b->next->prev = b->prev;
        }
    }
    b->owner = owner;
    if (owner != PLAT_MEM_SHARED) {
        b->prev = NULL;
        b->next = g_blocks;
        if (g_blocks) {
            g_blocks->prev = b;
        }
        g_blocks = b;
    }
}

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
    if (__dpmi_get_segment_base_address(_my_ds(), &base) != 0 || info.address < base) {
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

static void *
block_alloc(unsigned long n, int direct)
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
    if (direct || n >= PLAT_BLOCK_DIRECT_MIN) {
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
    b->owner = PLAT_MEM_SHARED;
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

void *
plat_block_alloc(unsigned long n)
{
    return block_alloc(n, 0);
}

void *
plat_block_alloc_pages(unsigned long n)
{
    return block_alloc(n, 1);
}

unsigned long
plat_block_allocated_bytes(const void *p)
{
    const PlatBlock *b;

    if (p == NULL) return 0;
    b = ((const PlatBlock *)p) - 1;
    return block_bytes(b);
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
    plat_mem_block_set_owner(p, PLAT_MEM_SHARED);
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
plat_mem_block_realloc(PlatMemOwner owner, void *p, unsigned long n)
{
    PlatBlock *b;
    void *q;
    unsigned long copy;

    if (p == NULL) {
        return plat_mem_block_alloc(owner, n);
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
    q = plat_mem_block_alloc(b->owner, n);
    if (q == NULL) {
        return NULL;
    }
    copy = b->size;
    memcpy(q, p, (size_t)copy);
    plat_block_free(p);
    return q;
}

void *
plat_block_realloc(void *p, unsigned long n)
{
    return plat_mem_block_realloc(PLAT_MEM_SHARED, p, n);
}

void *
plat_mem_block_alloc(PlatMemOwner owner, unsigned long n)
{
    void *p;

    p = plat_block_alloc(n);
    plat_mem_block_set_owner(p, owner);
    return p;
}
