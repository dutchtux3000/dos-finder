#include <stddef.h>
#include "apps/picture/piccodec.h"

enum {
    PIC_MODULE_JPEG,
    PIC_MODULE_STB,
    PIC_MODULE_TIFF,
    PIC_MODULE_PCX,
    PIC_MODULE_PCD
};

static int
module_for(int fmt)
{
    switch (fmt) {
    case PIC_FMT_JPG:
        return PIC_MODULE_JPEG;
    case PIC_FMT_BMP:
    case PIC_FMT_PNG:
    case PIC_FMT_GIF:
    case PIC_FMT_TGA:
    case PIC_FMT_PIC:
    case PIC_FMT_PSD:
        return PIC_MODULE_STB;
    case PIC_FMT_TIF:
        return PIC_MODULE_TIFF;
    case PIC_FMT_PCX:
        return PIC_MODULE_PCX;
    case PIC_FMT_PCD:
        return PIC_MODULE_PCD;
    default:
        return -1;
    }
}

#ifdef __DJGPP__
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/dxe.h>
#include "apps/picture/picprog.h"
#include "platform/dxe.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"

/* libc and libgcc stay in the host, including DJGPP's shared errno
 * and stderr objects. */
extern void __udivdi3(void);
extern void __udivmoddi4(void);

DXE_EXPORT_TABLE(g_pic_exports)
DXE_EXPORT(__dj_assert)
DXE_EXPORT(__dj_stderr)
DXE_EXPORT(__fpclassifyd)
DXE_EXPORT(__fpclassifyf)
DXE_EXPORT(__udivdi3)
DXE_EXPORT(__udivmoddi4)
DXE_EXPORT(atoi)
DXE_EXPORT(bsearch)
DXE_EXPORT(calloc)
DXE_EXPORT(close)
DXE_EXPORT(errno)
DXE_EXPORT(fclose)
DXE_EXPORT(fread)
DXE_EXPORT(fseek)
DXE_EXPORT(fwrite)
DXE_EXPORT(longjmp)
DXE_EXPORT(memcpy)
DXE_EXPORT(setjmp)
DXE_EXPORT(sscanf)
DXE_EXPORT(strncpy)
DXE_EXPORT(tmpfile)
DXE_EXPORT(floor)
DXE_EXPORT(fprintf)
DXE_EXPORT(fputs)
DXE_EXPORT(free)
DXE_EXPORT(fstat)
DXE_EXPORT(getenv)
DXE_EXPORT(lseek)
DXE_EXPORT(malloc)
DXE_EXPORT(memcmp)
DXE_EXPORT(memmove)
DXE_EXPORT(open)
DXE_EXPORT(pow)
DXE_EXPORT(qsort)
DXE_EXPORT(read)
DXE_EXPORT(realloc)
DXE_EXPORT(snprintf)
DXE_EXPORT(strcmp)
DXE_EXPORT(strcpy)
DXE_EXPORT(strerror)
DXE_EXPORT(strlen)
DXE_EXPORT(strstr)
DXE_EXPORT(vfprintf)
DXE_EXPORT(vsnprintf)
DXE_EXPORT(write)
DXE_EXPORT(pic_block_alloc)
DXE_EXPORT(pic_block_realloc)
DXE_EXPORT(pic_block_free)
DXE_EXPORT(pic_fail_clear)
DXE_EXPORT(pic_fail_set)
DXE_EXPORT(pic_fail_text)
DXE_EXPORT(pic_load_cancelled)
DXE_EXPORT(pic_load_codec_note)
DXE_EXPORT(pic_load_set_cancelable)
DXE_EXPORT(pic_log_used_kb)
DXE_EXPORT(plat_log)
DXE_EXPORT(plat_log_active)
DXE_EXPORT(plat_log_step)
DXE_EXPORT(plat_msec)
DXE_EXPORT(plat_mem_info)
DXE_EXPORT(plat_mem_current_owner)
DXE_EXPORT(plat_mem_malloc)
DXE_EXPORT(plat_mem_calloc)
DXE_EXPORT(plat_mem_realloc)
DXE_EXPORT(plat_mem_free)
DXE_EXPORT(plat_mem_block_alloc)
DXE_EXPORT(plat_mem_block_realloc)
DXE_EXPORT_END

typedef struct {
    const char *path;
    const char *symbol;
    const PicCodec *codec;
    void *image;
    int refs;
} PicModule;

static PicModule g_modules[] = {
    [PIC_MODULE_JPEG] = {"MODULES/PIC/JPEG.DXE", "_pic_codec_jpeg", NULL, NULL, 0},
    [PIC_MODULE_STB] = {"MODULES/PIC/STB.DXE", "_pic_codec_stb", NULL, NULL, 0},
    [PIC_MODULE_TIFF] = {"MODULES/PIC/TIFF.DXE", "_pic_codec_tiff", NULL, NULL, 0},
    [PIC_MODULE_PCX] = {"MODULES/PIC/PCX.DXE", "_pic_codec_pcx", NULL, NULL, 0},
    [PIC_MODULE_PCD] = {"MODULES/PIC/PCD.DXE", "_pic_codec_pcd", NULL, NULL, 0}};

static int g_exports;

static int
load_module(int id)
{
    PicModule *mod;
    const PicCodec *codec;
    void *image;
    char path[PLAT_PATH_N], why[96];
    const char *reason;
    unsigned long started;
    int rc;

    mod = &g_modules[id];
    started = plat_msec();
    rc = DXE_BAD;
    if (plat_sibling_path(mod->path, path, (int)sizeof(path)) == 0) {
        if (!g_exports) {
            dlregsym(g_pic_exports);
            g_exports = 1;
        }
        rc = dxe_open(path, &image);
        if (rc == DXE_OK) {
            codec = dxe_sym(image, mod->symbol);
            if (codec != NULL && codec->decode != NULL
                && (id != PIC_MODULE_JPEG
                    || (codec->jpeg_decode != NULL && codec->jpeg_emit != NULL
                        && codec->jpeg_close != NULL && codec->jpeg_region != NULL))) {
                mod->codec = codec;
                mod->image = image;
                return 0;
            }
            dxe_close(image);
            rc = DXE_BAD;
        }
    }
    if (rc == DXE_NOMEM) {
        return -2;
    }
    reason = rc == DXE_MISSING ? "is missing"
             : rc == DXE_READ  ? "could not be read"
                               : "could not be loaded";
    snprintf(why, sizeof(why), "%s %s.", mod->path, reason);
    pic_fail_set(why);
    plat_log_step(started, "Picture decoder %s: error %d (%s)", mod->path, rc, reason);
    return -1;
}

#else

static const PicCodec *const g_codecs[] = {[PIC_MODULE_JPEG] = &pic_codec_jpeg,
                                           [PIC_MODULE_STB] = &pic_codec_stb,
                                           [PIC_MODULE_TIFF] = &pic_codec_tiff,
                                           [PIC_MODULE_PCX] = &pic_codec_pcx,
                                           [PIC_MODULE_PCD] = &pic_codec_pcd};

#endif

int
pic_codec_acquire(int fmt, const PicCodec **codec)
{
    int id;
#ifdef __DJGPP__
    PicModule *mod;
    int rc;
#endif

    *codec = NULL;
    id = module_for(fmt);
    if (id < 0) {
        pic_fail_set("The name is not a picture.");
        return -1;
    }
#ifdef __DJGPP__
    mod = &g_modules[id];
    if (mod->refs == 0) {
        rc = load_module(id);
        if (rc != 0) {
            return rc;
        }
    }
    mod->refs++;
    *codec = mod->codec;
#else
    *codec = g_codecs[id];
#endif
    return 0;
}

void
pic_codec_release(int fmt)
{
#ifdef __DJGPP__
    PicModule *mod;
    int id;

    id = module_for(fmt);
    if (id < 0) {
        return;
    }
    mod = &g_modules[id];
    if (mod->refs > 0 && --mod->refs == 0) {
        dxe_close(mod->image);
        mod->image = NULL;
        mod->codec = NULL;
    }
#else
    (void)fmt;
#endif
}
