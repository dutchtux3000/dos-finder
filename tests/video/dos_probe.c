/* Native host for the test DXE. No FFmpeg headers or libraries in this EXE. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <sys/dxe.h>
#include "platform/dxe.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "probe_api.h"

extern void __divdi3(void);
extern void __moddi3(void);
extern void __divmoddi4(void);
extern void __udivdi3(void);
extern void __udivmoddi4(void);

/* Scope counters to DXE imports. Exclude host and libc bookkeeping. */
static unsigned long peak, direct_peak;
#define PROBE_OWNER 1ul

static void *
decoder_resize(void *ptr, size_t size)
{
    void *next;
    unsigned long bytes, direct;

    next = plat_mem_block_realloc(PROBE_OWNER, ptr, size);
    bytes = plat_mem_owner_bytes(PROBE_OWNER);
    direct = (unsigned long)plat_block_direct_bytes();
    if (bytes > peak) {
        peak = bytes;
    }
    if (direct > direct_peak) {
        direct_peak = direct;
    }
    return next;
}

static void *
decoder_alloc(size_t size)
{
    return decoder_resize(NULL, size);
}

#define malloc decoder_alloc
#define realloc decoder_resize
#define free plat_block_free
DXE_EXPORT_TABLE(exports)
#include "host/video_exports.h"
DXE_EXPORT_END
#undef malloc
#undef realloc
#undef free

/* Record the tested stack budget; Finder integration remains a later gate. */
int _stklen = 256 * 1024;
static FILE *out;
static int failures;

static void
expect(int condition, const char *label)
{
    if (!condition) {
        fprintf(out, "FAIL %s\n", label);
        ++failures;
    }
    fflush(out);
}

static int
fd_count(void)
{
    int fd, count;

    count = 0;
    for (fd = 0; fd < 255; ++fd) {
        if (fcntl(fd, F_GETFD) != -1) {
            ++count;
        }
    }
    return count;
}

static void
decode_cases(const VideoProbeApi *api, int long_case)
{
    FILE *cases;
    VideoProbeResult result;
    char path[16], label[80];
    int frames, width, height, audio, rc, before_fds, fields, count;
    unsigned long first, last, hash;
    unsigned long before, short_peak, loaded;

    loaded = (unsigned long)plat_block_direct_bytes();
    count = 0;
    short_peak = 0;
    before_fds = fd_count();
    cases = fopen("CASES.TXT", "r");
    expect(cases != NULL, "open expected results");
    if (cases == NULL) return;
    expect(fd_count() == before_fds + 1, "descriptor counter sees open file");
    while ((fields = fscanf(cases, "%15s %d %d %d %d %lu %lu %lu", path, &frames,
                            &width, &height, &audio, &first, &last, &hash))
           == 8) {
        if (!long_case && strcmp(path, "LONG.FLI") == 0) continue;
        ++count;
        fprintf(out, "DECODE %s\n", path);
        fflush(out);
        before = plat_mem_owner_bytes(PROBE_OWNER);
        before_fds = fd_count();
        peak = direct_peak = 0;
        rc = api->decode(path, &result);
        expect(peak > 0 && direct_peak > loaded, "decoder uses tracked blocks");
        expect(plat_block_direct_bytes() == loaded, "decoder pages return");
        fprintf(out, "DPMI peak=%lu\n", direct_peak);
        snprintf(label, sizeof(label), "%s decode and frame facts", path);
        expect(rc == 0 && result.frames == frames && result.width == width
                   && result.height == height && result.audio == audio,
               label);
        snprintf(label, sizeof(label), "%s decoded hashes", path);
        expect(result.first_hash == first && result.last_hash == last
                   && (hash == 0 || result.hash == hash),
               label);
        expect(result.monotonic && result.first_pts >= 0, "monotonic timestamps");
        expect(fabs(result.last_pts - result.first_pts
                    - (frames - 1) * (strstr(path, ".FLI") ? 2.0 / 70 : 1.0 / 25))
                   < 0.000002,
               "timestamp duration");
        expect(plat_mem_owner_bytes(PROBE_OWNER) == before,
               "decode returns all heap allocations");
        expect(fd_count() == before_fds, "decode closes its file handles");
        fprintf(out, "FACT %s frames=%d hash=%lu peak=%lu live=%lu\n", path,
                result.frames, (unsigned long)result.hash, (unsigned long)peak,
                (unsigned long)(plat_mem_owner_bytes(PROBE_OWNER) - before));
        if (strcmp(path, "SHORT.FLI") == 0) {
            short_peak = peak;
        }
        if (strcmp(path, "LONG.FLI") == 0) {
            expect(short_peak != 0 && peak <= short_peak + 256 * 1024,
                   "33 MB file does not grow decoder memory with file size");
        }
        expect(peak < 8 * 1024 * 1024, "decoder heap stays below 8 MiB");
    }
    expect(count == (long_case ? 7 : 6), "all video cases ran");
    expect(fields == EOF && !ferror(cases), "read complete expected results");
    fclose(cases);
}

static void
failure_cases(const VideoProbeApi *api)
{
    static const char *paths[] = {"BAD.AVI",  "HEADER.FLI", "EMPTY.MPG",  "UNKNOWN.AVI",
                                  "WIDE.FLI", "TALL.FLI",   "MISSING.MPG"};
    VideoProbeResult result;
    size_t before, i;
    int before_fds, rc;

    for (i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        fprintf(out, "REJECT %s\n", paths[i]);
        fflush(out);
        before = plat_mem_owner_bytes(PROBE_OWNER);
        before_fds = fd_count();
        rc = api->decode(paths[i], &result);
        expect(rc < 0, "invalid input fails");
        expect(plat_mem_owner_bytes(PROBE_OWNER) == before,
               "failed decode returns heap");
        expect(fd_count() == before_fds, "failed decode closes file handles");
        rc = api->decode("MPEG1.MPG", &result);
        expect(rc == 0 && result.frames == 12, "valid decode recovers after failure");
        expect(plat_mem_owner_bytes(PROBE_OWNER) == before, "recovery returns heap");
        expect(fd_count() == before_fds, "recovery closes file handles");
    }
}

int
main(int argc, char **argv)
{
    void *image;
    const VideoProbeApi *api;
    FILE *bad;
    unsigned long long pages;
    size_t base;
    int cycle, rc;

    (void)argc;
    out = fopen("VIDEO.OUT", "w");
    if (out == NULL) return 1;
    fputs("START\n", out);
    fflush(out);
    plat_set_exe(argv[0]);
    plat_log_open("VIDEO.LOG");
    dlregsym(exports);
    base = plat_mem_owner_bytes(PROBE_OWNER);
    pages = plat_block_direct_bytes();
    image = (void *)1;
    rc = dxe_open("MISSING.DXE", &image);
    expect(rc == DXE_MISSING && image == NULL, "missing decoder module");
    expect(plat_mem_owner_bytes(PROBE_OWNER) == base
               && plat_block_direct_bytes() == pages,
           "missing module allocates nothing");
    bad = fopen("BAD.DXE", "wb");
    expect(bad != NULL, "create truncated decoder");
    if (bad != NULL) {
        fputs("invalid DXE", bad);
        fclose(bad);
    }
    rc = dxe_open("BAD.DXE", &image);
    expect(rc == DXE_READ && image == NULL, "bad decoder module rejected");
    expect(plat_mem_owner_bytes(PROBE_OWNER) == base
               && plat_block_direct_bytes() == pages,
           "bad module returns allocations");
    for (cycle = 0; cycle < 3; ++cycle) {
        fprintf(out, "LOAD cycle=%d\n", cycle);
        fflush(out);
        rc = dxe_open("MODULES/VID/FFMPEG.DXE", &image);
        expect(rc == DXE_OK && image != NULL, "load FFmpeg DXE");
        if (rc != DXE_OK || image == NULL) break;
        fprintf(out, "IMAGE bytes=%lu dpmi=%llu\n", dxe_allocated_bytes(image),
                plat_block_direct_bytes() - pages);
        expect(plat_block_direct_bytes() > pages, "module has independent DPMI pages");
        api = dxe_sym_sized(image, "_video_probe_api", sizeof(*api));
        expect(api != NULL && api->version == 1 && api->size == sizeof(*api),
               "test decoder API binds");
        if (api != NULL && api->version == 1 && api->size == sizeof(*api)) {
            expect(dxe_contains(image, (const void *)api->decode, 1),
                   "decoder executes from loaded DXE");
            decode_cases(api, cycle == 0);
            failure_cases(api);
        }
        dxe_close(image);
        expect(plat_block_direct_bytes() == pages, "unload returns module DPMI pages");
        expect(plat_mem_owner_bytes(PROBE_OWNER) == base,
               "unload returns decoder allocations");
    }
    plat_log_close();
    fputs(failures ? "RESULT FAIL\n" : "RESULT OK\n", out);
    fclose(out);
    return failures ? 1 : 0;
}
