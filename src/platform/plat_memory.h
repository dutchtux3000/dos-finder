#ifndef FINDER_PLAT_MEMORY_H
#define FINDER_PLAT_MEMORY_H

#include <stddef.h>

typedef unsigned long PlatMemOwner;

#define PLAT_MEM_SHARED ((PlatMemOwner)0)

/* Save and restore around a call into a shared allocator client. */
PlatMemOwner plat_mem_select_owner(PlatMemOwner owner);
PlatMemOwner plat_mem_current_owner(void);

/* Owner zero leaves the allocation in Finder and shared. Live heap records
 * follow the original owner through realloc and are removed by this free. */
void *plat_mem_malloc(PlatMemOwner owner, size_t n);
void *plat_mem_calloc(PlatMemOwner owner, size_t count, size_t n);
void *plat_mem_realloc(PlatMemOwner owner, void *p, size_t n);
void plat_mem_free(void *p);
/* Reclaim private SDK heap blocks when the owning instance unloads. */
void plat_mem_release_heap(PlatMemOwner owner);
unsigned long plat_mem_owner_bytes(PlatMemOwner owner);

void *plat_mem_block_alloc(PlatMemOwner owner, unsigned long n);
void *plat_mem_block_realloc(PlatMemOwner owner, void *p, unsigned long n);
/* Transfer a live block across a service boundary, or return it to shared. */
void plat_mem_block_set_owner(void *p, PlatMemOwner owner);

/* Owned byte blocks. On DOS, blocks >= 32 KiB prefer independent DPMI
 * allocations whose pages return on free; failure falls back to malloc.
 * Other hosts use malloc. Free only blocks returned by these functions.
 * Zero/overflow allocation returns NULL. Realloc(NULL,n) allocates;
 * realloc(p,0) frees; a failed growth leaves p valid; shrink keeps p. */
void *plat_block_alloc(unsigned long n);
/* Like plat_block_alloc, but every DOS size prefers its own DPMI block.
 * Module images use this so unload returns the pages. */
void *plat_block_alloc_pages(unsigned long n);
void *plat_block_realloc(void *p, unsigned long n);
void plat_block_free(void *p);

/* Allocation size for a live block, including its header and page rounding. */
unsigned long plat_block_allocated_bytes(const void *p);
/* Bytes in independent DPMI blocks; excludes malloc-backed blocks. */
unsigned long long plat_block_direct_bytes(void);

#endif
