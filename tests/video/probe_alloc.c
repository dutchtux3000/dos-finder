/* Track allocations in the statically linked decoder, including aligned data.
 * libc's private allocations are outside this counter. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "probe_alloc.h"

#ifdef __DJGPP__
/* Only FFmpeg references are renamed on DOS. The CRT's own file and path
 * caches live for the process and must stay outside the decoder counters. */
#define __real_malloc malloc
#define __real_calloc calloc
#define __real_realloc realloc
#define __real_free free
#else
void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *ptr, size_t size);
void __real_free(void *ptr);
int __real_posix_memalign(void **ptr, size_t alignment, size_t size);
#endif
void *__wrap_malloc(size_t size);
void *__wrap_calloc(size_t count, size_t size);
void *__wrap_realloc(void *ptr, size_t size);
void __wrap_free(void *ptr);
#ifndef __DJGPP__
int __wrap_posix_memalign(void **ptr, size_t alignment, size_t size);
#endif

static struct {
    void *ptr;
    size_t size;
} blocks[8192];
static size_t live_bytes, peak_bytes;

static void
forget(void *ptr)
{
    size_t i;

    if (ptr == NULL) return;
    for (i = 0; i < sizeof(blocks) / sizeof(blocks[0]); ++i) {
        if (blocks[i].ptr == ptr) {
            live_bytes -= blocks[i].size;
            blocks[i].ptr = NULL;
            return;
        }
    }
}

static void
remember(void *ptr, size_t size)
{
    size_t i;

    if (ptr == NULL) return;
    for (i = 0; i < sizeof(blocks) / sizeof(blocks[0]); ++i) {
        if (blocks[i].ptr == NULL) {
            blocks[i].ptr = ptr;
            blocks[i].size = size;
            live_bytes += size;
            if (live_bytes > peak_bytes) {
                peak_bytes = live_bytes;
            }
            return;
        }
    }
    fputs("video probe allocation table exhausted\n", stderr);
    abort();
}

void *
__wrap_malloc(size_t size)
{
    void *ptr;

    ptr = __real_malloc(size);
    remember(ptr, size);
    return ptr;
}

void *
__wrap_calloc(size_t count, size_t size)
{
    void *ptr;

    ptr = __real_calloc(count, size);
    if (ptr != NULL) {
        remember(ptr, count * size);
    }
    return ptr;
}

void *
__wrap_realloc(void *ptr, size_t size)
{
    void *next;
    size_t previous, i;

    previous = 0;
    for (i = 0; i < sizeof(blocks) / sizeof(blocks[0]); ++i) {
        if (ptr != NULL && blocks[i].ptr == ptr) {
            previous = blocks[i].size;
            break;
        }
    }
    forget(ptr);
    next = __real_realloc(ptr, size);
    if (next != NULL) {
        remember(next, size);
    } else if (size != 0) {
        remember(ptr, previous);
    }
    return next;
}

void
__wrap_free(void *ptr)
{
    forget(ptr);
    __real_free(ptr);
}

#ifndef __DJGPP__
int
__wrap_posix_memalign(void **ptr, size_t alignment, size_t size)
{
    int rc;

    rc = __real_posix_memalign(ptr, alignment, size);
    if (rc == 0) {
        remember(*ptr, size);
    }
    return rc;
}
#endif

size_t
probe_live_bytes(void)
{
    return live_bytes;
}

size_t
probe_peak_bytes(void)
{
    return peak_bytes;
}

void
probe_reset_peak(void)
{
    peak_bytes = live_bytes;
}
