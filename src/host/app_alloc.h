#ifndef FINDER_APP_ALLOC_H
#define FINDER_APP_ALLOC_H

#include <stdlib.h>
#include "platform/plat_memory.h"

#ifdef FINDER_APP_ALLOC_OWNER
PlatMemOwner FINDER_APP_ALLOC_OWNER(void);

static inline void *
app_block_realloc(void *p, unsigned long n)
{
    return plat_mem_block_realloc(FINDER_APP_ALLOC_OWNER(), p, n);
}

#define malloc(n) plat_mem_malloc(FINDER_APP_ALLOC_OWNER(), (n))
#define calloc(count, n) plat_mem_calloc(FINDER_APP_ALLOC_OWNER(), (count), (n))
#define realloc(p, n) plat_mem_realloc(FINDER_APP_ALLOC_OWNER(), (p), (n))
#define free plat_mem_free
#define plat_block_alloc(n) plat_mem_block_alloc(FINDER_APP_ALLOC_OWNER(), (n))
#define plat_block_realloc app_block_realloc
#endif

#ifdef FINDER_APP_ALLOC_BINDING
/* Legacy callbacks bypass SDK dispatch. The provider keeps the handle
 * supplied by its SDK init callback, or assigned to its resident window. */
PlatMemOwner app_module_new_owner(void);
void app_module_bind_resident(int slot, PlatMemOwner owner, const char *name);
#define APP_ALLOC_DEFINE_OWNER() \
    static PlatMemOwner g_alloc_owner; \
    PlatMemOwner FINDER_APP_ALLOC_OWNER(void) { return g_alloc_owner; }
#define APP_ALLOC_BIND(owner) (g_alloc_owner = (owner))
#define APP_ALLOC_PREPARE_RESIDENT() \
    do { if (!g_alloc_owner) g_alloc_owner = app_module_new_owner(); } while (0)
#define APP_ALLOC_BIND_RESIDENT(slot, name) \
    app_module_bind_resident((slot), g_alloc_owner, (name))
#define APP_ALLOC_ADOPT_BLOCK(p) plat_mem_block_set_owner((p), g_alloc_owner)
#define APP_ALLOC_SELECT_OWNER() plat_mem_select_owner(g_alloc_owner)
#define APP_ALLOC_RESTORE_OWNER(previous) ((void)plat_mem_select_owner(previous))
#else
#define APP_ALLOC_DEFINE_OWNER()
#define APP_ALLOC_BIND(owner) ((void)(owner))
#define APP_ALLOC_PREPARE_RESIDENT() ((void)0)
#define APP_ALLOC_BIND_RESIDENT(slot, name) ((void)0)
#define APP_ALLOC_ADOPT_BLOCK(p) ((void)0)
#define APP_ALLOC_SELECT_OWNER() PLAT_MEM_SHARED
#define APP_ALLOC_RESTORE_OWNER(previous) ((void)(previous))
#endif

#endif
