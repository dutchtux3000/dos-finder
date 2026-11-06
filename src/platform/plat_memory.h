#ifndef FINDER_PLAT_MEMORY_H
#define FINDER_PLAT_MEMORY_H

/* Owned byte blocks. On DOS, blocks >= 32 KiB prefer independent DPMI
 * allocations whose pages return on free; failure falls back to malloc.
 * Other hosts use malloc. Free only blocks returned by these functions.
 * Zero/overflow allocation returns NULL. Realloc(NULL,n) allocates;
 * realloc(p,0) frees; a failed growth leaves p valid; shrink keeps p. */
void *plat_block_alloc(unsigned long n);
void *plat_block_realloc(void *p, unsigned long n);
void plat_block_free(void *p);

#endif
