#ifndef FINDER_DXE_H
#define FINDER_DXE_H

/* DOS DXE image. Linux does not load modules. */

#define DXE_OK 0
#define DXE_MISSING 1
#define DXE_READ 2
#define DXE_NOMEM 3
#define DXE_BAD 4

/* 0 and *out set. The image is one block from plat_block_alloc_pages.
 * 1 missing, 2 unreadable, 3 out of memory, 4 bad or unresolved. */
int dxe_open(const char *path, void **out);
/* Open an image with one named dependency. The caller owns its handle. */
int dxe_open_with_dependency(const char *path, const char *dependency_name,
                             void *dependency, void **out);
/* App images use their own resolver and have no loader hooks or dependencies. */
int dxe_open_app(const char *path, void *(*resolve)(const char *), void **out);
void *dxe_sym(void *handle, const char *name);
void *dxe_sym_sized(void *handle, const char *name, unsigned long bytes);
int dxe_contains(void *handle, const void *address, unsigned long bytes);
unsigned long dxe_allocated_bytes(const void *handle);
void dxe_close(void *handle);

#endif
