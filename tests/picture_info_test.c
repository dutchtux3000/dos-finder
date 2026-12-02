#include "shell/window.h"
#include <assert.h>
#include <stdarg.h>
#include <strings.h>

/* Exercise Info's viewer boundary without initializing graphics. */
#include "../src/apps/picture/picture.c"

static UiState test_ui;
static char test_root[] = "/tmp/finder-picinfo-XXXXXX";
static char last_log[1024];
static char log_cap[8192];
static char shown_path[FS_PATH_N];
static int host_queries, extracts, zip_error, beeps, cap_on;
static int block_frees;
static void *freed_block;
static unsigned long clock_now;
static long slideshow_now;
static unsigned char header[33] = {
    137, 'P', 'N', 'G', 13, 10, 26, 10,
    0, 0, 0, 13, 'I', 'H', 'D', 'R',
    0, 0, 0, 7, 0, 0, 0, 9, 8, 6
};

UiState *ui_get(void) { return &test_ui; }
int ui_window_front(void) { return test_ui.active_win; }
void ui_window_toggle_fullscreen(UiWindow *w)
{
    test_ui.fullscreen = test_ui.fullscreen == w ? NULL : w;
}
long GrMsecTime(void) { return slideshow_now; }
void plat_beep(void) { beeps++; }
unsigned long plat_msec(void) { return ++clock_now; }
int plat_pathcasecmp(const char *a, const char *b) { return strcasecmp(a, b); }
void app_info_show(const char *path) { strcpy(shown_path, path); }
const char *fs_err_text(int e) { return e ? strerror(e) : "ok"; }
int fs_zip_is_inside(const char *path) { return strstr(path, ".ZIP/") != NULL; }
int plat_host_path(const char *path, char *out, int n)
{
    const char *base;

    host_queries++;
    base = strrchr(path, '/');
    snprintf(out, (size_t)n, "%s/%s", test_root, base ? base + 1 : path);
    return 0;
}
static void
cap_line(void)
{
    int used, add;

    if (!cap_on) {
        return;
    }
    used = (int)strlen(log_cap);
    add = (int)strlen(last_log);
    if (used + add + 2 >= (int)sizeof(log_cap)) {
        return;
    }
    memcpy(log_cap + used, last_log, (size_t)add);
    log_cap[used + add] = '\n';
    log_cap[used + add + 1] = '\0';
}
void plat_log(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, args);
    va_end(args);
    cap_line();
}
void plat_log_step(unsigned long started, const char *fmt, ...)
{
    va_list args;

    assert(started > 0 && plat_msec() >= started);
    va_start(args, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, args);
    va_end(args);
    cap_line();
}
unsigned long pic_log_used_kb(void) { return 1234ul; }
static void
write_header(const char *logical, size_t n)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    assert(plat_host_path(logical, host, sizeof(host)) == 0);
    fp = fopen(host, "wb");
    assert(fp != NULL);
    assert(fwrite(header, 1, n, fp) == n);
    assert(fclose(fp) == 0);
}

static void
test_slideshow_deadlines(void)
{
    static const int durations[] = { 5, 10, 30, 60 };
    long deadline;
    unsigned i;

    test_ui.menu_open = -1;
    slideshow_now = 100;
    for (i = 0; i < sizeof(durations) / sizeof(durations[0]); i++) {
        picture_slideshow_set(durations[i]);
        deadline = slideshow_now + durations[i] * 1000L;
        assert(test_ui.fullscreen == &test_ui.windows[0]);
        assert(picture_slideshow_running());
        assert(picture_slideshow_wake(deadline - 1) == deadline - 1);
        assert(picture_slideshow_wake(deadline + 100) == deadline);
        slideshow_now += 20;
    }
    test_ui.menu_open = 0;
    assert(picture_slideshow_wake(deadline + 100) == deadline + 100);
    test_ui.menu_open = -1;
    test_ui.dialog_open = 1;
    assert(picture_slideshow_wake(deadline + 100) == deadline + 100);
    test_ui.dialog_open = 0;
    picture_slideshow_set(0);
    assert(test_ui.fullscreen == &test_ui.windows[0]);
    assert(!picture_slideshow_running());
    picture_slideshow_set(5);
    test_ui.fullscreen = NULL;
    assert(!picture_slideshow_running());
    assert(picture_slideshow_wake(deadline + 100) == deadline + 100);
}
int fs_zip_extract_temp(const char *path, char *out, int n)
{
    (void)path;
    extracts++;
    if (zip_error) return zip_error;
    snprintf(out, (size_t)n, "C:/TEMP.PNG");
    write_header(out, sizeof(header));
    return 0;
}

void pic_fail_clear(void) {}
void pic_fail_set(const char *text) { (void)text; }
const char *pic_fail_text(void) { return ""; }
void *pic_block_alloc(unsigned long n)
{
    (void)n;
    return NULL;
}
void pic_block_free(void *p)
{
    if (p == NULL) {
        return;
    }
    freed_block = p;
    block_frees++;
}
void pic_rgba_free(unsigned char *rgba) { (void)rgba; }
void pic_over_white(unsigned char *rgba, int w, int h)
{
    (void)rgba;
    (void)w;
    (void)h;
}
int pic_pack_mono(const unsigned char *rgba, int w, int h, unsigned char **bits)
{
    (void)rgba;
    (void)w;
    (void)h;
    if (bits != NULL) {
        *bits = NULL;
    }
    return 0;
}
int pic_decode_view(const unsigned char *data, long n, int fmt,
                    int *w, int *h, unsigned char **rgba, unsigned char **mono)
{
    (void)data;
    (void)n;
    (void)fmt;
    if (w != NULL) *w = 0;
    if (h != NULL) *h = 0;
    if (rgba != NULL) *rgba = NULL;
    if (mono != NULL) *mono = NULL;
    return -1;
}
int pic_jpeg_decode(const unsigned char *data, long n,
                    int *w, int *h, unsigned long *planes, void **session)
{
    (void)data;
    (void)n;
    if (w != NULL) *w = 0;
    if (h != NULL) *h = 0;
    if (planes != NULL) *planes = 0;
    if (session != NULL) *session = NULL;
    return -1;
}
int pic_jpeg_emit(void *session, PicJpegRow row, void *user)
{
    (void)session;
    (void)row;
    (void)user;
    return -1;
}
void pic_jpeg_close(void *session) { (void)session; }
void pic_load_set_hooks(PicLoadClock clock, PicLoadPaint paint, void *ctx)
{
    (void)clock;
    (void)paint;
    (void)ctx;
}
void pic_load_begin(const char *name, unsigned long now_ms)
{
    (void)name;
    (void)now_ms;
}
void pic_load_end(void) {}
void pic_load_set_cancelable(int on) { (void)on; }
void pic_load_cancel(void) {}
int pic_load_cancelled(void) { return 0; }
int pic_load_codec_note(int phase, const char *stage, unsigned long done,
                        unsigned long total)
{
    (void)phase;
    (void)stage;
    (void)done;
    (void)total;
    return 0;
}
int fs_basename(const char *path, char *out, int n)
{
    const char *base;

    if (out == NULL || n < 2) {
        return -1;
    }
    base = path != NULL ? strrchr(path, '/') : NULL;
    base = base != NULL ? base + 1 : path;
    if (base == NULL) {
        base = "";
    }
    snprintf(out, (size_t)n, "%s", base);
    return 0;
}
void ui_window_end_fullscreen(void) { test_ui.fullscreen = NULL; }
void ui_window_content_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch)
{
    (void)w;
    if (cx != NULL) *cx = 0;
    if (cy != NULL) *cy = 0;
    if (cw != NULL) *cw = 100;
    if (ch != NULL) *ch = 100;
}
void ui_invalidate(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
void ui_invalidate_window(const UiWindow *w) { (void)w; }
int ui_progress_message(const void *owner, const char *headline, const char *detail,
                        unsigned long done, unsigned long total, int cancelable)
{
    (void)owner;
    (void)headline;
    (void)detail;
    (void)done;
    (void)total;
    (void)cancelable;
    return 1;
}
int ui_progress_input(const void *owner, int cancelable)
{
    (void)owner;
    (void)cancelable;
    return 1;
}
void ui_progress_end(void) {}
int ui_progress_cancelled(void) { return 0; }
GrColor GrAllocColor(int r, int g, int b)
{
    (void)r;
    (void)g;
    (void)b;
    return 1;
}
GrColor GrAllocCell(void) { return GrNOCOLOR; }
GrColor icons_ega(int index)
{
    (void)index;
    return 0;
}
static struct _GR_colorInfo g_colors;
const struct _GR_colorInfo * const GrColorInfo = &g_colors;
static struct _GR_videoMode g_mode;
static struct _GR_driverInfo g_driver;
const struct _GR_driverInfo * const GrDriverInfo = &g_driver;

static void
write_empty(const char *logical)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    assert(plat_host_path(logical, host, (int)sizeof(host)) == 0);
    fp = fopen(host, "wb");
    assert(fp != NULL);
    assert(fclose(fp) == 0);
}

static void
test_swap_releases_before_load(void)
{
    Picture *old;
    UiWindow *w;
    char host[PLAT_PATH_N];
    char bytes[64];
    char *rel, *load_new, *rest, *load_old;
    int err, saved_frees;
    static int pixel_mark;

    g_mode.width = 640;
    g_mode.height = 480;
    g_driver.curmode = &g_mode;
    old = (Picture *)calloc(1, sizeof(*old));
    assert(old != NULL);
    strcpy(old->path, "C:/OLD.PNG");
    strcpy(old->temp, "C:/SPILL.PNG");
    old->opened = 7;
    old->rot = 2;
    old->zoom = PIC_ZOOM_FULL;
    old->w = 2;
    old->h = 2;
    old->px = (GrColor *)&pixel_mark;
    write_empty("C:/SPILL.PNG");
    w = &test_ui.windows[2];
    memset(w, 0, sizeof(*w));
    w->in_use = 1;
    w->kind = UI_WK_PICTURE;
    w->model = old;
    test_ui.fullscreen = w;
    block_frees = 0;
    freed_block = NULL;
    log_cap[0] = '\0';
    cap_on = 1;
    err = swap_picture(w, "C:/NEW.PNG", PIC_ZOOM_FULL, "C:/OLD.PNG");
    cap_on = 0;
    assert(err == 1);
    assert(g_restoring == 0);
    assert(w->model == NULL);
    assert(test_ui.fullscreen == NULL);
    assert(block_frees == 1 && freed_block == (void *)&pixel_mark);
    snprintf(bytes, sizeof(bytes), "bytes=%lu", 4ul * (unsigned long)sizeof(GrColor));
    rel = strstr(log_cap, "picture release previous path=C:/OLD.PNG");
    load_new = strstr(log_cap, "picture load begin path=C:/NEW.PNG");
    rest = strstr(log_cap, "picture restore previous path=C:/SPILL.PNG");
    load_old = strstr(log_cap, "picture load begin path=C:/SPILL.PNG");
    assert(rel != NULL && strstr(rel, bytes) != NULL);
    assert(load_new != NULL && rest != NULL && load_old != NULL);
    assert(rel < load_new && load_new < rest && rest < load_old);
    assert(plat_host_path("C:/SPILL.PNG", host, (int)sizeof(host)) == 0);
    assert(access(host, F_OK) != 0);

    old = (Picture *)calloc(1, sizeof(*old));
    assert(old != NULL);
    strcpy(old->path, "C:/KEEP.PNG");
    strcpy(old->temp, "C:/KEEP.PNG");
    old->px = (GrColor *)&pixel_mark;
    write_empty("C:/KEEP.PNG");
    w->model = old;
    saved_frees = block_frees;
    log_cap[0] = '\0';
    cap_on = 1;
    zip_error = EIO;
    err = swap_picture(w, "C:/PICS.ZIP/NEXT.PNG", PIC_ZOOM_FULL, "C:/KEEP.PNG");
    cap_on = 0;
    zip_error = 0;
    assert(err == -EIO);
    assert(w->model == old);
    assert(block_frees == saved_frees);
    assert(strstr(log_cap, "picture release previous") == NULL);
    assert(plat_host_path("C:/KEEP.PNG", host, (int)sizeof(host)) == 0);
    assert(access(host, F_OK) == 0);
    old->temp[0] = '\0';
    picture_free(old, 1);
    w->model = NULL;
    assert(unlink(host) == 0);
}

int
main(void)
{
    PicInfo info;
    Picture p;
    char host[PLAT_PATH_N];
    unsigned char mono[2];
    GrColor color[15];
    int x, y, rot, sx, sy, vw, vh;
    int saved_scale;

    memset(&p, 0, sizeof(p));
    mono[0] = 0x55; mono[1] = 0x54;
    p.w = 3; p.h = 5; p.mono = mono;
    p.mono_colors[0] = 23; p.mono_colors[1] = 42;
    strcpy(p.path, "C:/MONO.TIF");
    log_pixel_map(&p, 0, plat_msec());
    assert(strstr(last_log, "C:/MONO.TIF") && strstr(last_log, "result=0 (ok)")
           && strstr(last_log, "storage=mono bytes=2")
           && strstr(last_log, "used=1234kb"));
    log_pixel_map(&p, 2, plat_msec());
    assert(strstr(last_log, "result=2 (not enough memory)")
           && strstr(last_log, "storage=none bytes=0"));
    for (rot = 0; rot < 4; rot++) {
        p.rot = rot;
        shown_size(&p, &vw, &vh);
        for (y = 0; y < vh; y++) {
            for (x = 0; x < vw; x++) {
                src_of(&p, x, y, &sx, &sy);
                assert(picture_pixel(&p, sx, sy)
                       == (((sy * 3 + sx) & 1) ? 42u : 23u));
            }
        }
    }
    p.mono = NULL; p.px = color;
    color[14] = 123;
    assert(picture_pixel(&p, 2, 4) == 123);
    log_pixel_map(&p, 0, plat_msec());
    assert(strstr(last_log, "storage=color bytes=60"));
    log_picture_stage("C:/MONO.TIF", "read", plat_msec(), 3, EIO, 123);
    assert(strstr(last_log, "picture read C:/MONO.TIF: result=3 bytes=123 error=5")
           && strstr(last_log, strerror(EIO))
           && strstr(last_log, "used=1234kb"));

    assert(mkdtemp(test_root) != NULL);
    test_ui.active_win = -1;
    write_header("C:/Long image filename.PNG", sizeof(header));
    picture_get_info("C:/Long image filename.PNG", &info);
    assert(info.width == 7 && info.height == 9 && info.depth == 32);
    assert(strstr(last_log, "Long image filename.PNG") != NULL);
    plat_host_path("C:/Long image filename.PNG", host, sizeof(host));
    assert(strstr(host, "/Long image filename.PNG") != NULL);
    assert(unlink(host) == 0);
    write_header("C:/PHOTO.PNG", sizeof(header));
    picture_get_info("C:/PHOTO.PNG", &info);
    assert(info.width == 7 && info.height == 9 && info.depth == 32);
    assert(strstr(last_log, "result=ok") && strstr(last_log, "depth=32"));
    write_header("C:/PHOTO.PNG", 10);
    picture_get_info("C:/PHOTO.PNG", &info);
    assert(info.width == 0 && info.depth == 0);
    assert(strstr(last_log, "result=unknown"));
    picture_get_info("C:/MISSING.PNG", &info);
    assert(info.width == 0 && info.depth == 0);
    assert(strstr(last_log, "result=failed") && strstr(last_log, "error=2"));

    picture_get_info("C:/PICS.ZIP/PHOTO.PNG", &info);
    assert(info.width == 7 && info.depth == 32 && extracts == 1);
    plat_host_path("C:/TEMP.PNG", host, sizeof(host));
    assert(access(host, F_OK) != 0); /* Header extraction is cleaned up. */
    zip_error = EACCES;
    picture_get_info("C:/PICS.ZIP/PHOTO.PNG", &info);
    assert(info.width == 0 && info.depth == 0 && extracts == 2);
    assert(strstr(last_log, "result=failed"));

    memset(&p, 0, sizeof(p));
    strcpy(p.path, "C:/PICS.ZIP/PHOTO.PNG");
    p.info.width = 7; p.info.height = 9; p.info.depth = 24;
    p.w = 9; p.h = 7; p.rot = 1; p.zoom = PIC_ZOOM_FILL;
    test_ui.windows[0].in_use = 1;
    test_ui.windows[0].kind = UI_WK_PICTURE;
    test_ui.windows[0].model = &p;
    strcpy(p.temp, "C:/TEMP.PNG");
    assert(picture_window_state(&test_ui.windows[0], host, sizeof(host), &saved_scale));
    assert(strcmp(host, "C:/PICS.ZIP/PHOTO.PNG") == 0 && saved_scale == PIC_ZOOM_FILL);
    assert(!picture_window_state(&test_ui.windows[0], host, 4, &saved_scale));
    test_ui.active_win = 0;
    host_queries = 0;
    picture_get_info("c:/pics.zip/photo.png", &info);
    assert(info.width == 7 && info.height == 9 && info.depth == 24);
    assert(host_queries == 0 && extracts == 2);
    picture_show_info();
    assert(strcmp(shown_path, p.path) == 0);
    assert(test_ui.windows[0].model == &p && test_ui.windows[0].in_use);
    test_slideshow_deadlines();
    test_ui.active_win = -1;
    picture_show_info();
    assert(beeps == 1);
    test_swap_releases_before_load();

    plat_host_path("C:/PHOTO.PNG", host, sizeof(host));
    assert(unlink(host) == 0);
    assert(rmdir(test_root) == 0);
    puts("picture_info_test ok");
    return 0;
}
