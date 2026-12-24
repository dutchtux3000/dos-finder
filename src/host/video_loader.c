#include <string.h>
#include "apps/video/decoder.h"
#include "platform/plat.h"
#include "host/app_module.h"

static unsigned long decoder_bytes;

#ifdef __DJGPP__
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <sys/dxe.h>
#include "platform/dxe.h"
#include "platform/plat_memory.h"

extern void __divdi3(void);
extern void __moddi3(void);
extern void __divmoddi4(void);
extern void __udivdi3(void);
extern void __udivmoddi4(void);

static void *image;
static unsigned refs;
static const VideoApi *api;

static void *
decoder_alloc(size_t n)
{
    void *p = plat_mem_block_alloc(plat_mem_current_owner(), n);

    decoder_bytes += plat_block_allocated_bytes(p);
    return p;
}

static void *
decoder_resize(void *ptr, size_t n)
{
    unsigned long old = plat_block_allocated_bytes(ptr);
    void *p = plat_mem_block_realloc(plat_mem_current_owner(), ptr, n);

    if (p || !n) {
        decoder_bytes -= old;
        decoder_bytes += plat_block_allocated_bytes(p);
    }
    return p;
}

static void
decoder_free(void *p)
{
    decoder_bytes -= plat_block_allocated_bytes(p);
    plat_block_free(p);
}

/* Resolve only this decoder's audited imports. Global DXE exports would
 * collide with the picture and sound modules' allocation functions. */
static void *
resolve(const char *name)
{
#define malloc decoder_alloc
#define realloc decoder_resize
#define free decoder_free
#undef DXE_EXPORT
#define DXE_EXPORT(symbol) if (strcmp(name, "_" #symbol) == 0) return (void *)&(symbol);
#include "host/video_exports.h"
#undef DXE_EXPORT
#undef malloc
#undef realloc
#undef free
    return NULL;
}
#endif

#ifndef __DJGPP__
#include <malloc.h>
#include <stdlib.h>

/* The Linux partial link redirects only the decoder's allocator calls.
 * Keep FFmpeg's alignment and libc realloc semantics. */
void *video_malloc(size_t n);
void *video_realloc(void *ptr, size_t n);
int video_memalign(void **ptr, size_t alignment, size_t n);
void video_free(void *p);

void *
video_malloc(size_t n)
{
    void *p = malloc(n);

    if (p) {
        decoder_bytes += malloc_usable_size(p);
    }
    return p;
}

void *
video_realloc(void *ptr, size_t n)
{
    size_t old = ptr ? malloc_usable_size(ptr) : 0;
    void *p = realloc(ptr, n);

    if (p || !n) {
        decoder_bytes -= old;
        if (p) {
            decoder_bytes += malloc_usable_size(p);
        }
    }
    return p;
}

int
video_memalign(void **ptr, size_t alignment, size_t n)
{
    int rc = posix_memalign(ptr, alignment, n);

    if (!rc) {
        decoder_bytes += malloc_usable_size(*ptr);
    }
    return rc;
}

void
video_free(void *p)
{
    if (p) {
        decoder_bytes -= malloc_usable_size(p);
    }
    free(p);
}
#endif

void
video_memory(unsigned long *player, unsigned long *decoder, unsigned long *shared)
{
    *player = app_module_owned_bytes("VIDEO.APP");
    *decoder = decoder_bytes;
#ifdef __DJGPP__
    /* DOS charges the decoder blocks to the active player owner. */
    if (*player >= decoder_bytes) {
        *player -= decoder_bytes;
    }
    *shared = image ? dxe_allocated_bytes(image) : 0;
#else
    *shared = 0;
#endif
}

const VideoApi *
video_acquire_api(int version)
{
#ifdef __DJGPP__
    char path[PLAT_PATH_N];
#endif

    if (version != VIDEO_ABI) return NULL;
#ifdef __DJGPP__

    if (!refs) {
        if (plat_sibling_path("MODULES/VID/FFMPEG.DXE", path, sizeof(path))
            || dxe_open_app(path, resolve, &image)) {
            return NULL;
        }
        api = dxe_sym_sized(image, "_video_api", sizeof(*api));
        if (!api || api->version != VIDEO_ABI || !dxe_contains(image, api->open, 1)
            || !dxe_contains(image, api->close, 1)
            || !dxe_contains(image, api->get_info, 1)
            || !dxe_contains(image, api->decode_frame, 1)
            || !dxe_contains(image, api->render, 1)
            || !dxe_contains(image, api->seek, 1)
            || !dxe_contains(image, api->audio_read, 1)) {
            dxe_close(image);
            image = NULL;
            return NULL;
        }
    }
    refs++;
    return api;
#else
    return &video_api;
#endif
}

void
video_release(void)
{
#ifdef __DJGPP__
    if (refs && !--refs) {
        dxe_close(image);
        image = NULL;
        api = NULL;
    }
#endif
}

/* Info can query the active file without loading either module. */
static char current[PLAT_PATH_N];
static VideoInfo details;
void
video_publish(const char *path, const VideoInfo *info)
{
    current[0] = 0;
    if (info && path && strlen(path) < sizeof(current)) {
        strcpy(current, path);
        details = *info;
    }
}

int
video_current_info(const char *path, VideoInfo *info)
{
    if (!current[0] || plat_pathcasecmp(current, path)) return 0;
    *info = details;
    return 1;
}
