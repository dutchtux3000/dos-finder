#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __DJGPP__
#include <unistd.h>
#endif
#include "apps/editor/editor.h"
#include "apps/help/topics.h"
#include "apps/help/window.h"
#include "apps/picture/piccodec.h"
#include "apps/picture/picture.h"
#include "apps/search/search.h"
#include "apps/settings/settings.h"
#include "host/app_module.h"
#include "platform/memmeter.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/types.h"

#ifndef __DJGPP__
/* MGRX's memory screen has no separate core frame mode or X11 connection. */
GrContext *__real_GrCreateFrameContext(GrFrameMode, int, int, char *[4], GrContext *);
GrContext *__wrap_GrCreateFrameContext(GrFrameMode, int, int, char *[4], GrContext *);
void __wrap_GrSleep(int);

GrContext *
__wrap_GrCreateFrameContext(GrFrameMode mode, int w, int h, char *memory[4],
                            GrContext *where)
{
    if (mode == GrCoreFrameMode()) {
        mode = GrScreenFrameMode();
    }
    return __real_GrCreateFrameContext(mode, w, h, memory, where);
}

void
__wrap_GrSleep(int msec)
{
    (void)msec;
}
#endif

static FILE *report;
static int checks, failures;

static void
check(int ok, const char *label)
{
    checks++;
    if (!ok) {
        failures++;
    }
    fprintf(report, "%s %s\n", ok ? "OK" : "FAIL", label);
    fflush(report);
#ifdef __DJGPP__
    fsync(fileno(report));
#endif
}

static void
dismiss_alert(void)
{
    ui_get()->dialog_open = 0;
}

static long
wake_now(long until)
{
    (void)until;
    return GrMsecTime();
}

static unsigned long
app_bytes(const char *name)
{
    MemAppUsage usage[MEM_APP_MAX];
    int i, n;

    n = mem_read_apps(usage, MEM_APP_MAX);
    for (i = 0; i < n; i++) {
        if (strcmp(usage[i].name, name) == 0) return usage[i].bytes;
    }
    return 0;
}

static PlatMemOwner
open_app_owner(const char *id, const char *name)
{
    PlatMemOwner owner;
    int entered;

    entered = app_module_enter_linked(id, name);
    if (entered < 0) return PLAT_MEM_SHARED;
    owner = app_module_alloc_owner();
    app_module_leave_linked(entered);
    return owner;
}

static void
close_app_window(int slot)
{
    if (slot >= 0) {
        ui_close_window(slot);
    }
    app_module_collect();
}

static FILE *
fixture(const char *logical)
{
    char path[PLAT_PATH_N];

    return plat_host_path(logical, path, sizeof(path)) == 0 ? fopen(path, "wb") : NULL;
}

static int
text_file(const char *logical, int bytes)
{
    FILE *f;
    int i, bad;

    f = fixture(logical);
    if (!f) return 0;
    for (i = 0; i < bytes; i++) {
        fputc('a', f);
    }
    bad = ferror(f);
    return fclose(f) == 0 && !bad;
}

static void
put_u32(FILE *f, unsigned long value)
{
    int i;

    for (i = 0; i < 4; i++) {
        fputc((int)(value & 255), f);
        value >>= 8;
    }
}

static int
picture_file(const char *logical, int edge)
{
    FILE *f;
    int i, bad;

    f = fixture(logical);
    if (!f) return 0;
    fputs("BM", f);
    put_u32(f, 54 + 3ul * edge * edge);
    put_u32(f, 0);
    put_u32(f, 54);
    put_u32(f, 40);
    put_u32(f, (unsigned long)edge);
    put_u32(f, (unsigned long)edge);
    put_u32(f, 1 + (24ul << 16));
    for (i = 0; i < 6; i++) {
        put_u32(f, 0);
    }
    for (i = 0; i < 3 * edge * edge; i++) {
        fputc(i & 255, f);
    }
    bad = ferror(f);
    return fclose(f) == 0 && !bad;
}

static void
check_allocators(void)
{
    void *heap, *block, *grown;
    unsigned long before;
    PlatMemOwner first, second, previous;

    first = app_module_new_owner();
    second = app_module_new_owner();

    heap = plat_mem_calloc(first, 64, 2);
    check(heap && ((unsigned char *)heap)[127] == 0
              && plat_mem_owner_bytes(first) == 128,
          "heap calloc tracks the zeroed allocation");
    grown = plat_mem_realloc(PLAT_MEM_SHARED, heap, 256);
    check(grown && plat_mem_owner_bytes(first) == 256,
          "heap growth retains the original owner across a service call");
    if (grown) {
        heap = grown;
    }
    before = plat_mem_owner_bytes(first);
    check(plat_mem_realloc(second, heap, (size_t)-1) == NULL
              && plat_mem_owner_bytes(first) == before,
          "failed heap growth retains the allocation and owner");
    plat_mem_free(heap);
    block = plat_mem_block_alloc(second, 20 * 1024);
    before = plat_mem_owner_bytes(second);
    check(block && before == plat_block_allocated_bytes(block),
          "block tracks its actual allocation size");
    check(plat_block_realloc(block, (unsigned long)-1) == NULL
              && plat_mem_owner_bytes(second) == before,
          "failed block growth keeps the old accounting");
    plat_mem_block_set_owner(block, PLAT_MEM_SHARED);
    check(plat_mem_owner_bytes(second) == 0,
          "a shared block is excluded from an app's total");
    plat_mem_block_set_owner(block, first);
    check(plat_mem_owner_bytes(first) == before,
          "a handoff charges only the receiving owner");
    plat_block_free(block);
    check(plat_mem_owner_bytes(first) == 0, "the release removes the charge");
    heap = plat_mem_malloc(first, 64);
    check(heap && plat_mem_owner_bytes(first) == 64,
          "SDK instance owns its private heap");
    plat_mem_release_heap(first);
    check(plat_mem_owner_bytes(first) == 0,
          "instance unload reclaims remaining SDK heap");
}

static void
check_editor(void)
{
    int small, big;
    unsigned long before, after;
    PlatMemOwner owner;

    check(text_file("C:/SMALL.TXT", 8) && text_file("C:/BIG.TXT", 20 * 1024),
          "create text fixtures");
    small = editor_open_path("C:/SMALL.TXT");
    before = app_bytes("Text Editor");
    big = editor_open_path("C:/BIG.TXT");
    after = app_bytes("Text Editor");
    owner = small >= 0 ? open_app_owner("EDITOR.APP", "Text Editor") : PLAT_MEM_SHARED;
    check(plat_mem_owner_bytes(owner) >= 20 * 1024,
          "the editor's SDK handle owns its text buffer");
    check(small >= 0 && big >= 0 && small != big && before
              && after >= before + 20 * 1024,
          "opening a 20 KiB text file increases the editor row");
    fprintf(report, "Editor with one file: %lu bytes, with two files: %lu bytes\n",
            before, after);
    close_app_window(big);
    check(app_bytes("Text Editor") == before,
          "closing the second document drops its charge");
    close_app_window(small);
    check(app_bytes("Text Editor") == 0 && plat_mem_owner_bytes(owner) == 0,
          "closing the last document clears the editor row and its allocations");
}

static void
check_picture(void)
{
    const PicCodec *codec;
    unsigned long long baseline, shared;
    unsigned long before, after, with_two, remaining;
    PlatMemOwner owner;
    int first, second;

    check(picture_file("C:/SMALL.BMP", 8) && picture_file("C:/BIG.BMP", 128)
              && picture_file("C:/OTHER.BMP", 128),
          "create picture fixtures");
    baseline = plat_block_direct_bytes();
    if (pic_codec_acquire(PIC_FMT_BMP, &codec) != 0) {
        check(0, "acquire the shared decoder");
        return;
    }
    shared = plat_block_direct_bytes();
    check(app_bytes("Picture Viewer") == 0,
          "acquiring a shared decoder does not charge it to the viewer");
#ifdef __DJGPP__
    check(shared > baseline, "the DOS decoder occupies a shared DPMI block");
#endif
    first = picture_open_path("C:/SMALL.BMP");
    before = app_bytes("Picture Viewer");
    check(first >= 0 && before
              && picture_replace_path(&ui_get()->windows[first], "C:/BIG.BMP"),
          "replace the displayed picture in the same window");
    after = app_bytes("Picture Viewer");
    owner =
        first >= 0 ? open_app_owner("PICTURE.APP", "Picture Viewer") : PLAT_MEM_SHARED;
    check(plat_mem_owner_bytes(owner) >= 16000,
          "the viewer's SDK handle owns the decoded pixels after a direct callback");
    check(plat_mem_current_owner() == PLAT_MEM_SHARED,
          "picture decoding restores the caller's scope");
    check(after >= before + 16000,
          "larger decoded pixels increase the existing viewer row");
    fprintf(report,
            "Viewer with small picture: %lu bytes, with large picture: %lu bytes\n",
            before, after);
    second = picture_open_path("C:/OTHER.BMP");
    with_two = app_bytes("Picture Viewer");
    check(second >= 0 && second != first && with_two >= after + 16000,
          "another window adds a pixel buffer to the same viewer row");
    close_app_window(second);
    remaining = app_bytes("Picture Viewer");
    check(remaining >= after && with_two >= remaining + 16000,
          "closing the second window drops its pixels and preserves the first window");
    check(text_file("C:/BROKEN.BMP", 40 * 1024)
              && picture_open_path("C:/BROKEN.BMP") < 0
              && app_bytes("Picture Viewer") == remaining,
          "a failed picture load releases its buffers and preserves the open picture");
    close_app_window(first);
    check(app_bytes("Picture Viewer") == 0 && plat_mem_owner_bytes(owner) == 0,
          "closing the last window clears the viewer row and its allocations");
    check(plat_block_direct_bytes() == shared,
          "an outstanding reference keeps just the shared decoder loaded");
    pic_codec_release(PIC_FMT_BMP);
    check(plat_block_direct_bytes() == baseline,
          "the final reference releases the shared decoder");
}

static void
check_resident_apps(void)
{
    int slot;

    app_search();
    check(app_bytes("Search") > 0, "Search appears while its window is open");
    close_app_window(ui_window_front());
    check(app_bytes("Search") == 0, "closing Search removes its row");
    app_settings();
    check(app_bytes("Settings") > 0, "Settings appears while its window is open");
    close_app_window(ui_window_front());
    check(app_bytes("Settings") == 0, "closing Settings removes its row");
    slot = help_show(HELP_MEM, -1);
    check(slot >= 0 && app_bytes("Help") > sizeof(UiWindow),
          "Help includes its loaded topic");
    close_app_window(slot);
    check(app_bytes("Help") == 0,
          "closing Help releases the topic and removes its row");
}

int
main(int argc, char **argv)
{
#ifdef __DJGPP__
    (void)argc;
    report = fopen("APPMEM.OUT", "w");
    if (!report) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("APPMEM.LOG");
    if (plat_init() != 0 || !finder_try_mode_bpp(640, 480, 8)) return 1;
#else
    report = stdout;
    if (argc != 2 || plat_init_ex(argv[1]) != 0) {
        fputs("Cannot initialize the Linux test sandbox.\n", stderr);
        return 1;
    }
    GrSetDriver("memory gw 640 gh 480 nc 64K");
    if (!GrSetMode(GR_width_height_bpp_graphics, 640, 480, 16)) {
        fputs("Cannot set the memory graphics mode.\n", stderr);
        return 1;
    }
#endif
    prefs_load();
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) {
        fputs("Cannot initialize Finder UI.\n", report);
        return 1;
    }
    app_init();
    menus_init();
    ui_get()->handlers.idle_tick = dismiss_alert;
    ui_get()->handlers.idle_wake = wake_now;
    check_allocators();
    check_editor();
    check_picture();
    check_resident_apps();
    app_module_shutdown();
    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    plat_log_close();
    fprintf(report, "%d checks, %d failures\nRESULT %s\n", checks, failures,
            failures ? "FAIL" : "OK");
    if (report != stdout) {
        fclose(report);
    }
    return failures != 0;
}
