#include <string.h>
#include "apps/sound/snddxe.h"
#ifdef __DJGPP__
#include <stdlib.h>
#include <sys/dxe.h>
#include "apps/sound/mp3tags.h"
#include "platform/dxe.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#endif

static char g_kept_why[96];

const char *
snd_keep_why(const char *text)
{
    size_t n;

    if (text == NULL) {
        g_kept_why[0] = '\0';
        return g_kept_why;
    }
    n = strlen(text);
    if (n >= sizeof(g_kept_why)) {
        n = sizeof(g_kept_why) - 1;
    }
    memcpy(g_kept_why, text, n);
    g_kept_why[n] = '\0';
    return g_kept_why;
}

#ifdef __DJGPP__

/* Host symbols the decoders call. dxe3gen leaves them unresolved,
 * and dlsym finds them in this table. libgcc helpers stay here too
 * so each DXE does not carry its own copy. */

extern void __udivdi3(void);
extern void __udivmoddi4(void);

DXE_EXPORT_TABLE(g_snd_exports)
DXE_EXPORT(fread)
DXE_EXPORT(fseek)
DXE_EXPORT(ftell)
DXE_EXPORT(memcmp)
DXE_EXPORT(free)
DXE_EXPORT(malloc)
DXE_EXPORT(memmove)
DXE_EXPORT(clearerr)
DXE_EXPORT(calloc)
DXE_EXPORT(strlen)
DXE_EXPORT(strcpy)
DXE_EXPORT(plat_block_alloc)
DXE_EXPORT(plat_block_free)
DXE_EXPORT(mp3_read_tags)
DXE_EXPORT(mp3_xing_samples)
DXE_EXPORT(__udivdi3)
DXE_EXPORT(__udivmoddi4)
DXE_EXPORT(plat_mem_current_owner)
DXE_EXPORT(plat_mem_malloc)
DXE_EXPORT(plat_mem_calloc)
DXE_EXPORT(plat_mem_realloc)
DXE_EXPORT(plat_mem_free)
DXE_EXPORT(plat_mem_block_alloc)
DXE_EXPORT_END

/* One row per decoder. A new format adds a row and a Makefile DXE
 * rule that exports that one table. */
typedef struct SndModule {
    const char *path;
    const char *symbol;
    const char *missing;
    const char *unreadable;
    const char *bad;
    const SndCodec *codec;
    void *image;
    int refs;
} SndModule;

static SndModule g_modules[] = {
    [SND_MODULE_WAV] = {"MODULES/SND/WAV.DXE", "_wav_api", "The WAV module is missing.",
                        "The WAV module could not be read.",
                        "The WAV module could not be loaded.", NULL, NULL, 0},
    [SND_MODULE_MP3] = {"MODULES/SND/MP3.DXE", "_mp3_api", "The MP3 module is missing.",
                        "The MP3 module could not be read.",
                        "The MP3 module could not be loaded.", NULL, NULL, 0},
    [SND_MODULE_MOD] = {"MODULES/SND/MOD.DXE", "_mod_api",
                        "The tracker module is missing.",
                        "The tracker module could not be read.",
                        "The tracker module could not be loaded.", NULL, NULL, 0},
    [SND_MODULE_MIDI] = {"MODULES/SND/MIDI.DXE", "_midi_api",
                         "The MIDI module is missing.",
                         "The MIDI module could not be read.",
                         "The MIDI module could not be loaded.", NULL, NULL, 0}};

static int g_exports;

static int
codec_ready(const SndCodec *codec)
{
    int pcm, midi;

    if (codec == NULL || codec->open == NULL || codec->fail_text == NULL
        || codec->close == NULL || codec->rewind == NULL || codec->ms == NULL
        || codec->ms_total == NULL || codec->seek_ms == NULL || codec->rate == NULL
        || codec->channels == NULL || codec->bits == NULL) {
        return 0;
    }
    pcm = codec->read != NULL && codec->render == NULL && codec->notes_off == NULL;
    midi = codec->read == NULL && codec->render != NULL && codec->notes_off != NULL;
    return pcm || midi;
}

static int
fail_module(const SndModule *mod, int rc, unsigned long started, const char **why)
{
    const char *reason;

    if (rc == DXE_NOMEM) {
        return 2;
    }
    if (rc == DXE_MISSING) {
        reason = mod->missing;
    } else if (rc == DXE_READ) {
        reason = mod->unreadable;
    } else {
        reason = mod->bad;
        rc = DXE_BAD;
    }
    if (why != NULL) {
        *why = reason;
    }
    plat_log_step(started, "Sound decoder %s: error %d (%s)", mod->path, rc, reason);
    return 3;
}

static int
load_module(int id, const char **why)
{
    SndModule *mod;
    const SndCodec *codec;
    void *image;
    char path[PLAT_PATH_N];
    unsigned long started;
    int rc;

    mod = &g_modules[id];
    started = plat_msec();
    if (plat_sibling_path(mod->path, path, (int)sizeof(path)) != 0) {
        return fail_module(mod, DXE_BAD, started, why);
    }
    if (!g_exports) {
        dlregsym(g_snd_exports);
        g_exports = 1;
    }
    rc = dxe_open(path, &image);
    if (rc == DXE_OK) {
        codec = dxe_sym(image, mod->symbol);
        if (codec_ready(codec)) {
            mod->codec = codec;
            mod->image = image;
            return 0;
        }
        dxe_close(image);
        rc = DXE_BAD;
    }
    mod->image = NULL;
    mod->codec = NULL;
    return fail_module(mod, rc, started, why);
}

int
snd_module_acquire(int id, const SndCodec **codec, const char **why)
{
    SndModule *mod;
    int rc;

    if (why != NULL) {
        *why = NULL;
    }
    if (codec == NULL || id < 0 || id >= SND_MODULE_COUNT) {
        if (why != NULL) {
            *why = "The sound module could not be loaded.";
        }
        return 3;
    }
    *codec = NULL;
    mod = &g_modules[id];
    if (mod->refs == 0) {
        rc = load_module(id, why);
        if (rc != 0) {
            return rc;
        }
    }
    mod->refs++;
    *codec = mod->codec;
    return 0;
}

void
snd_module_release(int id)
{
    SndModule *mod;

    if (id < 0 || id >= SND_MODULE_COUNT) {
        return;
    }
    mod = &g_modules[id];
    if (mod->refs > 0 && --mod->refs == 0) {
        dxe_close(mod->image);
        mod->image = NULL;
        mod->codec = NULL;
    }
}

#else

static const SndCodec *const g_apis[SND_MODULE_COUNT] = {[SND_MODULE_WAV] = &wav_api,
                                                         [SND_MODULE_MP3] = &mp3_api,
                                                         [SND_MODULE_MOD] = &mod_api,
                                                         [SND_MODULE_MIDI] = &midi_api};

int
snd_module_acquire(int id, const SndCodec **codec, const char **why)
{
    if (why != NULL) {
        *why = NULL;
    }
    if (codec == NULL || id < 0 || id >= SND_MODULE_COUNT) {
        if (why != NULL) {
            *why = "The sound module could not be loaded.";
        }
        return 3;
    }
    *codec = g_apis[id];
    return 0;
}

void
snd_module_release(int id)
{
    (void)id;
}

#endif
