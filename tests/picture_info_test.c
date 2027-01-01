#include "shell/window.h"
#include <assert.h>
#include <stdarg.h>
#include <strings.h>

/* Exercise Info's viewer boundary without initializing graphics. */
#include "../src/apps/picture/picture.c"
#include "../src/apps/picture/info.c"

static UiState test_ui;
static char test_root[] = "/tmp/finder-picinfo-XXXXXX";
static char last_log[1024];
static char log_cap[8192];
static char shown_path[FS_PATH_N];
static int host_queries, extracts, zip_error, beeps, cap_on;
static int block_frees, jpeg_oom, jpeg_cancel, preview_alert;
static int allocate_blocks, cancel_mapping, live_blocks;
static unsigned long allocation_sizes[2];
static void *allocations[2];
static void *freed_block;
static unsigned long clock_now;
static long slideshow_now;
static unsigned char header[33] = {137, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I',
                                   'H', 'D', 'R', 0,   0,  0,  7,  0,  0, 0, 9, 8,  6};

UiState *
ui_get(void)
{
    return &test_ui;
}
int
ui_window_front(void)
{
    return test_ui.active_win;
}
void
ui_window_toggle_fullscreen(UiWindow *w)
{
    test_ui.fullscreen = test_ui.fullscreen == w ? NULL : w;
}
void
ui_cursor_fullscreen_idle(unsigned long ms)
{
    test_ui.fullscreen_pointer_idle_ms = ms;
}
long
ui_now_ms(void)
{
    return slideshow_now;
}
void
plat_beep(void)
{
    beeps++;
}
unsigned long
plat_msec(void)
{
    return ++clock_now;
}
int
plat_pathcasecmp(const char *a, const char *b)
{
    return strcasecmp(a, b);
}
void
app_info_show(const char *path)
{
    strcpy(shown_path, path);
}
const char *
fs_err_text(int e)
{
    return e ? strerror(e) : "ok";
}
int
fs_zip_is_inside(const char *path)
{
    return strstr(path, ".ZIP/") != NULL;
}
int
plat_host_path(const char *path, char *out, int n)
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
void
plat_log(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, args);
    va_end(args);
    cap_line();
}
void
plat_log_step(unsigned long started, const char *fmt, ...)
{
    va_list args;

    assert(started > 0 && plat_msec() >= started);
    va_start(args, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, args);
    va_end(args);
    cap_line();
}
unsigned long
pic_log_used_kb(void)
{
    return 1234ul;
}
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
    static const int durations[] = {5, 10, 30, 60};
    long deadline;
    unsigned i;

    test_ui.menu_open = -1;
    slideshow_now = 100;
    for (i = 0; i < sizeof(durations) / sizeof(durations[0]); i++) {
        picture_slideshow_set(durations[i]);
        deadline = slideshow_now + durations[i] * 1000L;
        assert(test_ui.fullscreen == &test_ui.windows[0]);
        assert(picture_slideshow_running());
        assert(test_ui.fullscreen_pointer_idle_ms == 5000);
        assert(g_slideshow_deadline == (unsigned long)deadline);
        assert(slideshow_can_advance());
        slideshow_now += 20;
    }
    slideshow_now = -1000L;
    picture_slideshow_set(5);
    assert(g_slideshow_deadline == 4000UL);
    test_ui.menu_open = 0;
    assert(!slideshow_can_advance());
    test_ui.menu_open = -1;
    test_ui.dialog_open = 1;
    assert(!slideshow_can_advance());
    test_ui.dialog_open = 0;
    picture_slideshow_set(0);
    assert(test_ui.fullscreen == &test_ui.windows[0]);
    assert(!picture_slideshow_running());
    assert(test_ui.fullscreen_pointer_idle_ms == 0);
    picture_slideshow_set(5);
    test_ui.fullscreen = NULL;
    assert(!picture_slideshow_running());
    assert(!slideshow_can_advance());
}
int
fs_zip_extract_temp(const char *path, char *out, int n)
{
    (void)path;
    extracts++;
    if (zip_error) return zip_error;
    snprintf(out, (size_t)n, "C:/TEMP.PNG");
    write_header(out, sizeof(header));
    return 0;
}

void
pic_fail_clear(void)
{
}
void
pic_fail_set(const char *text)
{
    (void)text;
}
int
pic_codec_acquire(int fmt, const PicCodec **codec)
{
    (void)fmt;
    *codec = NULL;
    return jpeg_oom ? -2 : -1;
}
void
pic_codec_release(int fmt)
{
    (void)fmt;
}
const char *
pic_fail_text(void)
{
    return "";
}
void *
pic_block_alloc(unsigned long n)
{
    if (!allocate_blocks) {
        return NULL;
    }
    assert(live_blocks < 2);
    allocations[live_blocks] = malloc((size_t)n);
    assert(allocations[live_blocks] != NULL);
    allocation_sizes[live_blocks] = n;
    return allocations[live_blocks++];
}
void
pic_block_free(void *p)
{
    if (p == NULL) {
        return;
    }
    if (allocate_blocks) {
        int i;

        for (i = 0; i < live_blocks; i++) {
            if (allocations[i] == p) break;
        }
        assert(i < live_blocks);
        live_blocks--;
        allocations[i] = allocations[live_blocks];
        allocation_sizes[i] = allocation_sizes[live_blocks];
        free(p);
    }
    freed_block = p;
    block_frees++;
}
void
pic_rgba_free(unsigned char *rgba)
{
    (void)rgba;
}
void
pic_over_white(unsigned char *rgba, int w, int h)
{
    (void)rgba;
    (void)w;
    (void)h;
}
int
pic_pack_mono(const unsigned char *rgba, int w, int h, unsigned char **bits)
{
    (void)rgba;
    (void)w;
    (void)h;
    if (bits != NULL) {
        *bits = NULL;
    }
    return 0;
}
int
pic_decode_view(const unsigned char *data, long n, int fmt, int *w, int *h,
                unsigned char **rgba, unsigned char **mono)
{
    (void)data;
    (void)n;
    (void)fmt;
    if (w != NULL) {
        *w = 0;
    }
    if (h != NULL) {
        *h = 0;
    }
    if (rgba != NULL) {
        *rgba = NULL;
    }
    if (mono != NULL) {
        *mono = NULL;
    }
    return -1;
}
void
pic_load_set_hooks(PicLoadClock clock, PicLoadPaint paint, void *ctx)
{
    (void)clock;
    (void)paint;
    (void)ctx;
}
void
pic_load_begin(const char *name, unsigned long now_ms)
{
    (void)name;
    (void)now_ms;
}
void
pic_load_end(void)
{
}
void
pic_load_set_cancelable(int on)
{
    (void)on;
}
void
pic_load_cancel(void)
{
}
int
pic_load_cancelled(void)
{
    return jpeg_cancel;
}
int
pic_load_codec_note(int phase, const char *stage, unsigned long done,
                    unsigned long total)
{
    (void)stage;
    (void)done;
    (void)total;
    return cancel_mapping && phase == PIC_PHASE_MAP;
}
int
fs_basename(const char *path, char *out, int n)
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
void
ui_window_end_fullscreen(void)
{
    test_ui.fullscreen = NULL;
}
void
ui_window_content_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch)
{
    (void)w;
    if (cx != NULL) {
        *cx = 0;
    }
    if (cy != NULL) {
        *cy = 0;
    }
    if (cw != NULL) {
        *cw = 100;
    }
    if (ch != NULL) {
        *ch = 100;
    }
}
void
ui_invalidate(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
void
ui_invalidate_window(const UiWindow *w)
{
    (void)w;
}
void
ui_window_zoom_toggle(UiWindow *w)
{
    if (w == NULL) {
        return;
    }
    w->zoomed = !w->zoomed;
}
void
ui_window_clamp_frame(UiWindow *w)
{
    (void)w;
}
int
ui_progress_message(const void *owner, const char *headline, const char *detail,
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
int
ui_progress_input(const void *owner, int cancelable)
{
    (void)owner;
    (void)cancelable;
    return 1;
}
void
ui_progress_end(void)
{
}
int
ui_progress_cancelled(void)
{
    return 0;
}
int
ui_color_acquire(int r, int g, int b, GrColor *color)
{
    (void)r;
    (void)g;
    (void)b;
    *color = 1;
    return 1;
}
void
ui_palette_set(UiColor cell, int r, int g, int b)
{
    (void)cell;
    (void)r;
    (void)g;
    (void)b;
    assert(0);
}

int
ui_palette_reserve(GrColor *cells, int capacity)
{
    (void)cells;
    (void)capacity;
    return 0;
}
void
ui_color_map_rgba(GrColor *dst, const unsigned char *rgba, unsigned count)
{
    (void)dst;
    (void)rgba;
    (void)count;
    assert(!"Expected indexed color mapping");
}
void
ui_color_pack_rgba(GrColor *dst, const unsigned char *rgba, unsigned count)
{
    unsigned i;

    for (i = 0; i < count; i++) {
        assert(rgba[4 * i + 3] == 255);
        dst[i] = rgba[4 * i];
    }
}
void
ui_color_pack_rgba16(unsigned short *dst, const unsigned char *rgba, unsigned count)
{
    assert(count == 2 && rgba[3] == 255);
    dst[0] = rgba[0];
    dst[1] = rgba[4];
}
GrColor
icons_ega(int index)
{
    return (GrColor)index;
}
static UiColorMode g_colors = {.indexed = 1};

int
ui_get_color_mode(UiColorMode *mode)
{
    *mode = g_colors;
    return 1;
}

static struct _GR_videoMode g_mode;
static struct _GR_driverInfo g_driver;
const struct _GR_driverInfo *const GrDriverInfo = &g_driver;

void
ui_error(const char *msg)
{
    assert(jpeg_oom && strstr(msg, "enlarged preview"));
    preview_alert++;
}

void
ui_cursor_begin_wait(void)
{
}

void
ui_cursor_end_wait(void)
{
}

int
ui_screen_width(void)
{
    return g_mode.width;
}

int
ui_screen_height(void)
{
    return g_mode.height;
}

static void
test_indexed_pixels(void)
{
    static unsigned char rgba[4 * 12000];
    Picture *p;
    JpegPack pack;
    int i, pass;

    g_colors.colors = 256;
    assert(!reserve_cells() && g_ncells == 0);
    g_ncells = PIC_PAL_MAX;
    for (i = 0; i < g_ncells; i++) {
        g_cells[i] = (GrColor)(i + 16);
    }
    /* More distinct colors than the cache has slots, including repeats
     * during initial palette selection. */
    for (i = 0; i < 12000; i++) {
        rgba[4 * i] = (unsigned char)(i >> 8);
        rgba[4 * i + 1] = (unsigned char)i;
        rgba[4 * i + 2] = 100;
        rgba[4 * i + 3] = 255;
    }
    memcpy(rgba + 4, rgba, 4);
    allocate_blocks = 1;
    for (pass = 0; pass < 3; pass++) {
        p = (Picture *)calloc(1, sizeof(*p));
        assert(p != NULL);
        p->w = 400;
        p->h = 30;
        if (pass == 1) {
            memset(&pack, 0, sizeof(pack));
            pack.p = p;
            pack.mode = JPEG_PALETTE;
            for (i = 0; i < p->h; i++) {
                assert(jpeg_pack_row(&pack, i, p->w, p->h, rgba + 4 * i * p->w));
            }
            assert(live_blocks == 2 && allocation_sizes[1] == 32768);
            pic_block_free(pack.cache);
        } else {
            cancel_mapping = pass == 2;
            assert(map_pixels(p, rgba) == (cancel_mapping ? 6 : 0));
            assert(allocation_sizes[1] == 32768);
            cancel_mapping = 0;
        }
        assert(live_blocks == 1 && allocation_sizes[0] == 12000);
        assert(picture_has_pixels(p) && pixel_bytes(p) == 12000);
        assert(strcmp(pixel_storage(p), "indexed8") == 0);
        if (pass != 2) {
            assert(p->ncolors == PIC_PAL_MAX);
            assert(picture_pixel(p, 0, 0) == 16);
            assert(picture_pixel(p, 1, 0) == 16);
            assert(picture_pixel(p, 2, 0) == 17);
            assert(picture_pixel(p, 240, 0) == 255);
            for (i = 241; i < 12000; i++) {
                assert(picture_pixel(p, i % p->w, i / p->w)
                       == nearest_loaded(p, rgba[4 * i], rgba[4 * i + 1], 100));
            }
        }
        picture_free(p, 1);
        assert(live_blocks == 0);
    }
    allocate_blocks = 0;
    g_ncells = 0;
    g_colors.colors = 0;
}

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

static void
expect_frame(const Picture *p, int ow, int oh)
{
    int w, h;

    picture_frame_max(p, UI_WINDOW_MIN_W, UI_WINDOW_MIN_H, &w, &h);
    assert(w == ow && h == oh);
}

/* Half, full, double, and fit stop at the displayed picture. Fill does not. */
static void
test_jpeg_buffers(void)
{
    static const unsigned char row[] = {13, 0, 0, 255, 18, 0, 0, 255};
    int mode;

    allocate_blocks = 1;
    for (mode = JPEG_RGB16; mode <= JPEG_RGB32; mode++) {
        Picture *p = calloc(1, sizeof(*p));
        JpegPack pack = {.p = p, .mode = mode};

        assert(p);
        p->w = 2;
        p->h = 1;
        p->jpeg_scale = 1;
        p->info.width = 16;
        p->info.height = 8;
        assert(jpeg_pack_row(&pack, 0, 2, 1, row));
        assert(pixel_bytes(p) == (mode == JPEG_RGB16 ? 4 : 2 * sizeof(UiColor)));
        assert(picture_pixel(p, 0, 0) == 13 && picture_pixel(p, 1, 0) == 18);
        picture_free(p, 1);
        assert(!live_blocks);
    }
    allocate_blocks = 0;
}

static int
fail_cached_emit(void *session, int scale, int cache_baseline, PicJpegRow row,
                 void *user)
{
    (void)cache_baseline;
    (void)row;
    (void)user;
    assert(session && scale == 8);
    return jpeg_cancel ? -2 : -1;
}

static void
close_cached_session(void *session)
{
    int *closed = session;

    (*closed)++;
}

static int retry_closes;

static int
retry_header(FILE *fp, const unsigned char *data, long n, int *w, int *h,
             void **session)
{
    assert(!data && !n && !live_blocks && ftell(fp) == 0 && fgetc(fp) == 42);
    *w = 16;
    *h = 8;
    *session = &retry_closes;
    return 0;
}

static int
retry_emit(void *session, int scale, int cache_baseline, PicJpegRow row, void *user)
{
    unsigned char rgba[] = {13, 0, 0, 255, 18, 0, 0, 255};

    assert(session == &retry_closes && scale == 1 && cache_baseline == !retry_closes);
    if (cache_baseline) {
        rgba[0] = 99;
    }
    assert(row(user, 0, 2, 1, rgba));
    return cache_baseline ? PIC_JPEG_RETRY_STREAM : 0;
}

static void
test_baseline_retry(void)
{
    static const PicCodec codec = {.jpeg_decode = retry_header,
                                   .jpeg_emit = retry_emit,
                                   .jpeg_close = close_cached_session};
    FILE *fp = tmpfile();
    Picture *p = NULL;
    PicInfo info = {0};

    assert(fp && fputc(42, fp) == 42);
    rewind(fp);
    allocate_blocks = 1;
    assert(!load_jpeg_screen("C:/BASE.JPG", fp, &info, JPEG_RGB16, &codec, 1, &p));
    assert(retry_closes == 2 && !g_jpeg_cache.owner && !p->jpeg_cached);
    assert(picture_pixel(p, 0, 0) == 13 && picture_pixel(p, 1, 0) == 18);
    picture_free(p, 1);
    assert(!live_blocks);
    allocate_blocks = 0;
    fclose(fp);
}

static int decoded_pixels, fail_region;

static int
mock_region(void *session, int scale, int x, int y, int w, int h, PicJpegRow row,
            void *user)
{
    unsigned char rgba[4 * 32] = {0};
    int i, j;

    assert(session && scale == 8 && w <= 32);
    if (fail_region) return -2;
    decoded_pixels += w * h;
    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            rgba[i * 4] = (unsigned char)(x + i + 17 * (y + j));
            rgba[i * 4 + 3] = 255;
        }
        assert(row(user, j, w, h, rgba));
    }
    return 0;
}

static void
test_visible_jpeg(void)
{
    static const PicCodec codec = {.jpeg_region = mock_region,
                                   .jpeg_close = close_cached_session};
    Picture p = {.jpeg_scale = 1, .w = 4, .h = 3};
    int width, height, dw, dh, rot, closed = 0;
    int i, j, x, y;
    JpegView *v;

    p.info.width = 31;
    p.info.height = 23;
    g_jpeg_cache = (JpegCache){&p, &codec, &closed};
    assert(!visible_jpeg(&p, 31, 23, 0, 0, 8, 6, &width, &height));
    assert(!g_view.pixels && !closed);
    allocate_blocks = 1;
    for (rot = 0; rot < 4; rot++) {
        p.rot = rot;
        shown_size(&p, &dw, &dh);
        v = visible_jpeg(&p, dw, dh, 0, 0, 8, 6, &width, &height);
        assert(v && width == 31 && height == 23);
        decoded_pixels = 0;
        assert(visible_jpeg(&p, dw, dh, 0, 0, 8, 6, &width, &height));
        assert(!decoded_pixels);
        v = visible_jpeg(&p, dw, dh, 2, 1, 10, 7, &width, &height);
        assert(v && decoded_pixels == 8 * 6 - 6 * 5);
        for (j = 1; j < 7; j++) {
            for (i = 2; i < 10; i++) {
                src_of(rot, width, height, i, j, &x, &y);
                assert(*(UiColor *)view_at(v, x, y) == (unsigned char)(x + 17 * y));
            }
        }
        decoded_pixels = 0;
        assert(visible_jpeg(&p, dw, dh, 1, 0, 11, 8, &width, &height));
        assert(decoded_pixels == 10 * 8 - 8 * 6);
        assert(visible_jpeg(&p, dw, dh, dw - 8, dh - 6, dw, dh, &width, &height));
        assert(!visible_jpeg(&p, 3, 3, 0, 0, 3, 3, &width, &height));
    }
    fail_region = 1;
    assert(!visible_jpeg(&p, dw, dh, 0, 0, 8, 6, &width, &height));
    assert(!live_blocks && closed == 1 && !g_jpeg_cache.owner);
    fail_region = allocate_blocks = 0;
}

static void
test_picture_frame_limit(void)
{
    Picture p;
    UiWindow *win;
    static int pixel;

    g_mode.width = 640;
    g_mode.height = 480;
    g_driver.curmode = &g_mode;
    memset(&p, 0, sizeof(p));
    p.w = 200;
    p.h = 160;
    p.zoom = PIC_ZOOM_FULL;
    expect_frame(&p, 218, 197);
    p.zoom = PIC_ZOOM_HALF;
    expect_frame(&p, 128, 117);
    p.zoom = PIC_ZOOM_DOUBLE;
    expect_frame(&p, 418, 357);
    p.zoom = PIC_ZOOM_FIT;
    expect_frame(&p, 542, 456);
    p.zoom = PIC_ZOOM_FILL;
    expect_frame(&p, 0, 0);
    expect_frame(NULL, 0, 0);

    p.zoom = PIC_ZOOM_FULL;
    p.rot = 1;
    expect_frame(&p, 178, 237);

    memset(&p, 0, sizeof(p));
    p.w = 40;
    p.h = 30;
    p.zoom = PIC_ZOOM_FULL;
    expect_frame(&p, 128, 80);
    p.w = 400;
    p.h = 300;
    p.zoom = PIC_ZOOM_DOUBLE;
    expect_frame(&p, 636, 456);

    memset(&p, 0, sizeof(p));
    p.w = 200;
    p.h = 160;
    p.px = (GrColor *)&pixel;
    win = &test_ui.windows[0];
    memset(win, 0, sizeof(*win));
    win->in_use = 1;
    win->kind = UI_WK_PICTURE;
    win->has_zoom = 1;
    win->model = &p;
    win->min_w = UI_WINDOW_MIN_W;
    win->min_h = UI_WINDOW_MIN_H;
    win->x = 40;
    win->y = 50;
    win->w = 300;
    win->h = 200;
    test_ui.active_win = 0;

    picture_set_zoom(PIC_ZOOM_FULL);
    assert(p.zoom == PIC_ZOOM_FULL && !win->zoomed);
    assert(win->w == 218 && win->h == 197);
    assert(win->max_w == 218 && win->max_h == 197);
    picture_set_zoom(PIC_ZOOM_HALF);
    assert(win->w == 128 && win->h == 117);
    assert(win->max_w == 128 && win->max_h == 117);
    picture_set_zoom(PIC_ZOOM_FIT);
    assert(!win->zoomed && win->w == 542 && win->h == 456);
    assert(win->max_w == 542 && win->max_h == 456);
    assert(win->aspect_w == 200 && win->aspect_h == 160);
    picture_set_zoom(PIC_ZOOM_FILL);
    assert(win->zoomed && win->max_w == 0 && win->max_h == 0);
    assert(win->aspect_w == 0 && win->aspect_h == 0);
    picture_set_zoom(PIC_ZOOM_FILL);
    assert(win->zoomed && win->max_w == 0 && win->max_h == 0);
    picture_set_zoom(PIC_ZOOM_FULL);
    assert(!win->zoomed && win->w == 218 && win->h == 197);
    assert(win->aspect_w == 0 && win->aspect_h == 0);
    picture_rotate(1);
    assert(p.rot == 1 && win->w == 178 && win->h == 237);
    assert(win->max_w == 178 && win->max_h == 237);
    win->zoomed = 1;
    win->w = 400;
    win->h = 300;
    picture_rotate(1);
    assert(p.rot == 2 && win->max_w == 218 && win->max_h == 197);
    assert(win->w == 400 && win->h == 300);

    win->zoomed = 0;
    p.rot = 0;
    picture_set_zoom(PIC_ZOOM_FIT);
    assert(win->aspect_w == 200 && win->aspect_h == 160);
    picture_rotate(1);
    assert(p.rot == 1 && win->aspect_w == 160 && win->aspect_h == 200);

    {
        static const PicCodec codec = {.jpeg_emit = fail_cached_emit,
                                       .jpeg_close = close_cached_session};
        int closed = 0, queries;
        char host[PLAT_PATH_N];

        assert(jpeg_scale_for(5464, 8192, -1, 0) == 1);
        assert(jpeg_scale_for(640, 480, -1, 0) == 8);
        assert(jpeg_scale_for(1236, 838, -1, 0) == 8);
        assert(jpeg_scale_for(1237, 838, -1, 0) == 4);
        strcpy(p.path, "C:/PREVIEW.ZIP/TEST.JPG");
        strcpy(p.temp, "C:/SPILL.JPG");
        write_header(p.temp, sizeof(header));
        p.info.width = 1600;
        p.info.height = 1280;
        p.jpeg_scale = 1;
        queries = host_queries;
        g_jpeg_cache = (JpegCache){&p, &codec, &closed};
        jpeg_cancel = 1;
        picture_set_zoom(PIC_ZOOM_DOUBLE);
        assert(closed == 1 && !g_jpeg_cache.owner && host_queries == queries);
        assert(win->model == &p && p.zoom == PIC_ZOOM_FIT && p.rot == 1);
        jpeg_cancel = 0;
        /* A cache read failure reopens the spill. Even if that fails
         * for lack of memory, the preview can still be magnified. */
        g_jpeg_cache = (JpegCache){&p, &codec, &closed};
        jpeg_oom = 1;
        picture_set_zoom(PIC_ZOOM_FULL);
        assert(closed == 2 && !g_jpeg_cache.owner && host_queries == queries + 1);
        assert(preview_alert == 1 && win->model == &p && p.px == (GrColor *)&pixel);
        assert(win->content_w == 1280 && win->content_h == 1600 && p.jpeg_scale == 1);
        jpeg_oom = 0;
        assert(!plat_host_path(p.temp, host, sizeof(host)) && !unlink(host));
    }

    win->model = NULL;
    win->in_use = 0;
    test_ui.active_win = -1;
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
    mono[0] = 0x55;
    mono[1] = 0x54;
    p.w = 3;
    p.h = 5;
    p.mono = mono;
    p.mono_colors[0] = 23;
    p.mono_colors[1] = 42;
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
                src_of(p.rot, p.w, p.h, x, y, &sx, &sy);
                assert(picture_pixel(&p, sx, sy) == (((sy * 3 + sx) & 1) ? 42u : 23u));
            }
        }
    }
    p.mono = NULL;
    p.px = color;
    color[14] = 123;
    assert(picture_pixel(&p, 2, 4) == 123);
    log_pixel_map(&p, 0, plat_msec());
    assert(strstr(last_log, "storage=color bytes=60"));
    log_picture_stage("C:/MONO.TIF", "read", plat_msec(), 3, EIO, 123);
    assert(strstr(last_log, "picture read C:/MONO.TIF: result=3 bytes=123 error=5")
           && strstr(last_log, strerror(EIO)) && strstr(last_log, "used=1234kb"));

    test_indexed_pixels();
    test_jpeg_buffers();
    test_visible_jpeg();
    test_baseline_retry();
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
    p.info.width = 7;
    p.info.height = 9;
    p.info.depth = 24;
    p.w = 9;
    p.h = 7;
    p.rot = 1;
    p.zoom = PIC_ZOOM_FILL;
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
    test_picture_frame_limit();

    plat_host_path("C:/PHOTO.PNG", host, sizeof(host));
    assert(unlink(host) == 0);
    assert(rmdir(test_root) == 0);
    puts("picture_info_test ok");
    return 0;
}

static char opened_doc[FS_PATH_N];
static uint32_t next_doc = 1;

uint32_t
finder_document_open(const char *logical)
{
    opened_doc[0] = '\0';
    if (logical != NULL) {
        strncpy(opened_doc, logical, sizeof(opened_doc) - 1);
    }
    if (next_doc == 0) {
        next_doc = 1;
    }
    return next_doc++;
}

int
finder_document_prepare(uint32_t doc, FsHooks *hooks)
{
    (void)doc;
    (void)hooks;
    if (zip_error != 0 && strstr(opened_doc, ".ZIP/") != NULL) return zip_error;
    return 0;
}

int
finder_document_is_snapshot(uint32_t doc)
{
    (void)doc;
    return strstr(opened_doc, ".ZIP/") != NULL;
}

int
finder_document_read_path(uint32_t doc, char *out, int n)
{
    (void)doc;
    if (out == NULL || n < 2) {
        return -1;
    }
    snprintf(out, (size_t)n, "C:/TEMP.PNG");
    write_header(out, sizeof(header));
    return 0;
}

int
finder_document_release(uint32_t doc)
{
    (void)doc;
    return 0;
}

int
finder_document_retain(uint32_t doc)
{
    return doc ? 0 : -1;
}

int
app_module_schedule_id(const char *id, uint32_t token, uint32_t delay,
                       uint32_t contexts)
{
    (void)id;
    (void)token;
    (void)delay;
    (void)contexts;
    return 0;
}

void
app_module_cancel_id(const char *id, uint32_t token)
{
    (void)id;
    (void)token;
}

int
app_module_enter_linked(const char *id, const char *name)
{
    (void)id;
    (void)name;
    return -1;
}

void
app_module_leave_linked(int entered)
{
    (void)entered;
}

int
app_module_bind_window(int slot)
{
    (void)slot;
    return -1;
}

void
app_module_collect(void)
{
}
