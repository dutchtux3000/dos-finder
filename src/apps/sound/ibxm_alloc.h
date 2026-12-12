#ifndef FINDER_IBXM_ALLOC_H
#define FINDER_IBXM_ALLOC_H

#include <stdlib.h>
#include <string.h>
#include "platform/plat_memory.h"

/* Forced include for ibxm.c only, after declaring the libc functions. */
static inline void *
ibxm_calloc(size_t count, size_t size)
{
    size_t bytes;
    void *p;

    if (size != 0 && count > (size_t)-1 / size) {
        return NULL;
    }
    bytes = count * size;
    /* IBXM checks calloc results even for empty allocation tables. */
    p = plat_mem_block_alloc(plat_mem_current_owner(), bytes == 0 ? 1 : bytes);
    if (p != NULL) {
        memset(p, 0, bytes);
    }
    return p;
}

#define calloc ibxm_calloc
#define free plat_block_free

#endif
