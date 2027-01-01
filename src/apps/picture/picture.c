#include "host/app_alloc.h"
#include "apps/picture/menu.h"
#include "res/resources.h"
#include "fileui/fileui.h"
#include "shell/window.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "apps/picture/provider.h"
#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"
#include "apps/picture/picfmt.h"
#include "ui/finderui.h"
#include "ui/damage.h"
#include "fs/fs.h"
#include "host/document.h"
#include "host/app_module.h"
#include "shell/app.h"
#include "shell/connections.h"
#include "platform/plat.h"
#include "platform/perf.h"

/* In 256-color mode the 16 EGA colors stay put. The focused picture
 * owns the other palette slots. Switching pictures replaces those slots. */

#define PIC_PALETTE_CACHE_BITS 13
#define PIC_PALETTE_CACHE_SIZE (1u << PIC_PALETTE_CACHE_BITS)
/* Palette entries left after the 16 UI colors. */
#define PIC_PAL_MAX 240
/* Open pictures at once. More than this pages to the swap file. */
#define PIC_MAX_OPEN 5

APP_ALLOC_DEFINE_OWNER()

static const unsigned char ega_rgb[16][3] = {
    {0, 0, 0},     {0, 0, 170},    {0, 170, 0},    {0, 170, 170},
    {170, 0, 0},   {170, 0, 170},  {170, 85, 0},   {170, 170, 170},
    {85, 85, 85},  {85, 85, 255},  {85, 255, 85},  {85, 255, 255},
    {255, 85, 85}, {255, 85, 255}, {255, 255, 85}, {255, 255, 255}};

typedef struct {
    unsigned char r, g, b;
} PicRgb;

typedef struct {
    char path[UI_PATH_N];
    /* Zip entry spilled to a temp file. Empty when path is the file
     * itself. When doc is set, that handle owns the spill and close
     * releases it. The viewer does not write the entry back. */
    char temp[UI_PATH_N];
    uint32_t doc;
    int w, h;       /* Stored pixels. JPEG source dimensions live in info. */
    int jpeg_scale; /* Eighths, or zero for other formats. */
    int jpeg_cached;
    PicInfo info;
    int codec_fmt;
    int palette;
    /* PIC_ZOOM_HALF, FULL, DOUBLE, FILL, or FIT. Large JPEGs start fitted. */
    int zoom;
    /* 0 as stored, 1 is 90 degrees clockwise, 2 is 180, 3 is 270
     * clockwise. A new picture, including Previous and Next, starts at 0.
     * The file is not rewritten. */
    int rot;
    /* Non-EGA colors for this picture alone. Slot i is g_cells[i]. */
    int ncolors;
    unsigned serial;
    /* Set when the window is created. Previous, Next, and a mode
     * change keep it, so the oldest window stays the oldest. */
    unsigned opened;
    PicRgb pal[PIC_PAL_MAX];
    UiColor *px;
    unsigned char *pix8;
    /* 15- and 16-bit screens. One packed UiColor in the low 16 bits.
     * Zoom and rotation expand it through picture_pixel. */
    unsigned short *pix16;
    unsigned char *mono;
    UiColor mono_colors[2];
} Picture;

/* Writable cells past the 16 EGA colors. One bank for every picture.
 * The focused picture's pal[] is written here. */
static UiColor g_cells[PIC_PAL_MAX];
#define PIC_SLIDE_TOKEN 1u

static UiWindow *g_slideshow_window;
static unsigned long g_slideshow_interval;
static unsigned long g_slideshow_deadline;
static int g_ncells;
static unsigned g_pic_serial;
static unsigned g_shown_serial;
static unsigned g_open_seq;

int
picture_window_state(const UiWindow *w, char *path, int n, int *scale)
{
    const Picture *p;

    if (w == NULL || !w->in_use || w->kind != UI_WK_PICTURE || w->model == NULL
        || path == NULL || n < 1 || scale == NULL) {
        return 0;
    }
    p = (const Picture *)w->model;
    if ((int)strlen(p->path) >= n) return 0;
    strcpy(path, p->path);
    *scale = p->zoom;
    return 1;
}

static unsigned
take_opened(void)
{
    g_open_seq++;
    if (g_open_seq == 0) {
        g_open_seq = 1;
    }
    return g_open_seq;
}

static int
ega_index(int r, int g, int b)
{
    int i;
    for (i = 0; i < 16; i++) {
        if (r == (int)ega_rgb[i][0] && g == (int)ega_rgb[i][1]
            && b == (int)ega_rgb[i][2]) {
            return i;
        }
    }
    return -1;
}

static void
discard_spill(const char *logical)
{
    char host[PLAT_PATH_N];

    if (logical == NULL || logical[0] == '\0') {
        return;
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return;
    }
    unlink(host);
}

/* The owner holds the decoder reference. Never retain a session beyond
 * that reference, or more than one image's coefficient files. */
typedef struct {
    Picture *owner;
    const PicCodec *codec;
    void *session;
} JpegCache;

static JpegCache g_jpeg_cache;

/* A rectangle in unrotated output pixels. Keep the preview independent
 * so that a failed read or allocation always leaves something to paint. */
typedef struct {
    int x, y, w, h, scale, bytes;
    unsigned char *pixels;
    uint32_t *colors;
} JpegView;

static JpegView g_view;

static void
drop_jpeg_cache(void)
{
    if (g_jpeg_cache.owner) {
        pic_block_free(g_view.colors);
        pic_block_free(g_view.pixels);
        memset(&g_view, 0, sizeof(g_view));
        g_jpeg_cache.codec->jpeg_close(g_jpeg_cache.session);
        memset(&g_jpeg_cache, 0, sizeof(g_jpeg_cache));
    }
}

static void
picture_free(Picture *p, int release_colors)
{
    if (p == NULL) {
        return;
    }
    (void)release_colors;
    if (g_jpeg_cache.owner == p) {
        drop_jpeg_cache();
    }
    if (p->doc != 0) {
        finder_document_release(p->doc);
        p->doc = 0;
        p->temp[0] = '\0';
    } else if (p->temp[0] != '\0') {
        discard_spill(p->temp);
        p->temp[0] = '\0';
    }
    pic_block_free(p->px);
    pic_block_free(p->pix8);
    pic_block_free(p->pix16);
    pic_block_free(p->mono);
    p->px = NULL;
    p->pix8 = NULL;
    p->pix16 = NULL;
    p->mono = NULL;
    pic_codec_release(p->codec_fmt);
    free(p);
}

static void
copy_path(char *dst, int n, const char *src)
{
    int len;

    if (dst == NULL || n < 2) {
        return;
    }
    dst[0] = '\0';
    if (src == NULL || src[0] == '\0') {
        return;
    }
    len = (int)strlen(src);
    if (len >= n) {
        len = n - 1;
    }
    memcpy(dst, src, (size_t)len);
    dst[len] = '\0';
}

/* logical is the path the user opened. temp is the spill, or empty. */
static void
bind_source(Picture *p, const char *logical, const char *temp)
{
    if (p == NULL) {
        return;
    }
    if (logical != NULL && logical[0] != '\0') {
        copy_path(p->path, (int)sizeof(p->path), logical);
    }
    p->temp[0] = '\0';
    if (temp != NULL && temp[0] != '\0') {
        copy_path(p->temp, (int)sizeof(p->temp), temp);
    }
}

/* Headline, then one sentence on the next line. */
static void
alert_line(const char *head, const char *why)
{
    char msg[UI_MSG_N];
    int i, n;

    n = 0;
    if (head != NULL) {
        for (i = 0; head[i] != '\0' && n < UI_MSG_N - 2; i++) {
            msg[n++] = head[i];
        }
    }
    if (why != NULL && why[0] != '\0' && n < UI_MSG_N - 1) {
        msg[n++] = '\n';
        for (i = 0; why[i] != '\0' && n < UI_MSG_N - 1; i++) {
            msg[n++] = why[i];
        }
    }
    msg[n] = '\0';
    ui_error(msg);
}

static void
alert_err(int err)
{
    const char *why;

    if (err == 6) {
        return;
    }
    why = pic_fail_text();
    if (why == NULL) {
        why = "";
    }
    if (err == 1) {
        ui_error("The item could not be found.");
    } else if (err == 2) {
        if (why[0] != '\0') {
            alert_line("There is not enough memory.", why);
        } else {
            ui_error("There is not enough memory.");
        }
    } else if (err == 5) {
        ui_error("This picture has too many colors for a 256-color screen.");
    } else if (err == 4) {
        ui_error(fs_err_text(FS_ERR_SANDBOX));
    } else {
        if (why[0] == '\0') {
            why = "The picture data could not be read.";
        }
        alert_line("This file is not a picture of that type.", why);
    }
}

/* Take the free 256-color slots after icons_init has the 16 EGA colors.
 * Those EGA cells are read-only, so this never changes them. */
static int
reserve_cells(void)
{
    UiColorMode mode;

    if (!ui_get_color_mode(&mode) || !mode.indexed || mode.colors != 256) {
        return 0;
    }
    if (g_ncells > 0) {
        return 1;
    }
    g_ncells = ui_palette_reserve(g_cells, PIC_PAL_MAX);
    return g_ncells > 0;
}

static UiColor
nearest_loaded(Picture *p, int r, int g, int b)
{
    int i, best_e, err, dr, dg, db;
    UiColor best;

    best = icons_ega(0);
    best_e = 255 * 255 * 3 + 1;
    for (i = 0; i < 16; i++) {
        dr = r - (int)ega_rgb[i][0];
        dg = g - (int)ega_rgb[i][1];
        db = b - (int)ega_rgb[i][2];
        err = dr * dr + dg * dg + db * db;
        if (err < best_e) {
            best_e = err;
            best = icons_ega(i);
        }
    }
    for (i = 0; i < p->ncolors; i++) {
        dr = r - (int)p->pal[i].r;
        dg = g - (int)p->pal[i].g;
        db = b - (int)p->pal[i].b;
        err = dr * dr + dg * dg + db * db;
        if (err < best_e) {
            best_e = err;
            best = g_cells[i];
        }
    }
    return best;
}

/* Scratch for nearest-color matches after the picture palette is full. */
static uint32_t *
palette_cache_alloc(void)
{
    uint32_t *cache;
    unsigned long bytes;

    bytes = PIC_PALETTE_CACHE_SIZE * sizeof(*cache);
    cache = (uint32_t *)pic_block_alloc(bytes);
    if (cache != NULL) {
        memset(cache, 0, (size_t)bytes);
    }
    return cache;
}

static UiColor
map_one(Picture *p, uint32_t *cache, int r, int g, int b)
{
    int ei, i;
    uint32_t key, slot;
    UiColor c;

    ei = ega_index(r, g, b);
    if (ei >= 0) {
        return icons_ega(ei);
    }
    if (p->ncolors < g_ncells) {
        /* Keep the first distinct non-EGA colors in their original order. */
        for (i = 0; i < p->ncolors; i++) {
            if (r == p->pal[i].r && g == p->pal[i].g && b == p->pal[i].b) {
                return g_cells[i];
            }
        }
        p->pal[i].r = (unsigned char)r;
        p->pal[i].g = (unsigned char)g;
        p->pal[i].b = (unsigned char)b;
        p->ncolors++;
        return g_cells[i];
    }
    /* The low byte holds the cell. Black uses an EGA cell above, so
     * an all-zero entry is always empty. */
    key = ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8);
    slot =
        (uint32_t)((key >> 8) * UINT32_C(2654435761)) >> (32 - PIC_PALETTE_CACHE_BITS);
    if (cache != NULL && (cache[slot] & UINT32_C(0xffffff00)) == key) {
        return (UiColor)(cache[slot] & 0xffu);
    }
    c = nearest_loaded(p, r, g, b);
    if (cache != NULL) {
        cache[slot] = key | (uint32_t)c;
    }
    return c;
}

static int
map_pixels(Picture *p, unsigned char *rgba)
{
    UiColorMode mode;
    long i, j, n, end;
    int mono, cancelled;
    uint32_t *cache;

    n = (long)p->w * (long)p->h;
    if (!ui_get_color_mode(&mode)) {
        return 2;
    }
    p->palette = mode.indexed;
    if (n <= 0 || (unsigned long)n > (unsigned long)-1 / sizeof(UiColor)) {
        return 2;
    }
    mono = p->mono != NULL ? 1 : pic_pack_mono(rgba, p->w, p->h, &p->mono);
    if (pic_load_cancelled()) {
        return 6;
    }
    if (mono < 0) {
        return 2;
    }
    if (mono) {
        if (p->palette) {
            p->mono_colors[0] = icons_ega(0);
            p->mono_colors[1] = icons_ega(15);
        } else {
            ui_color_acquire(0, 0, 0, &p->mono_colors[0]);
            ui_color_acquire(255, 255, 255, &p->mono_colors[1]);
        }
        pic_load_set_cancelable(1);
        if (pic_load_codec_note(PIC_PHASE_MAP, "Mapping colors", (unsigned long)n,
                                (unsigned long)n)) {
            pic_load_set_cancelable(0);
            return 6;
        }
        pic_load_set_cancelable(0);
        return 0;
    }
    cache = NULL;
    if (p->palette) {
        if (!reserve_cells()) {
            return 5;
        }
        p->pix8 = (unsigned char *)pic_block_alloc((unsigned long)n);
        if (p->pix8 == NULL) {
            return 2;
        }
        cache = palette_cache_alloc();
    } else {
        p->px = (UiColor *)pic_block_alloc((unsigned long)n * sizeof(UiColor));
        if (p->px == NULL) {
            return 2;
        }
    }
    pic_load_set_cancelable(1);
    cancelled = 0;
    for (i = 0; i < n; i = end) {
        if (pic_load_codec_note(PIC_PHASE_MAP, "Mapping colors", (unsigned long)i,
                                (unsigned long)n)) {
            cancelled = 1;
            break;
        }
        end = i + (n - i < 4096L ? n - i : 4096L);
        if (p->palette) {
            for (j = i; j < end; j++) {
                const unsigned char *pixel;

                pixel = rgba + j * 4;
                p->pix8[j] =
                    (unsigned char)map_one(p, cache, pixel[0], pixel[1], pixel[2]);
            }
        } else {
            ui_color_map_rgba(p->px + i, rgba + i * 4, (unsigned)(end - i));
        }
    }
    if (!cancelled) {
        cancelled = pic_load_codec_note(PIC_PHASE_MAP, "Mapping colors",
                                        (unsigned long)n, (unsigned long)n);
    }
    pic_load_set_cancelable(0);
    pic_block_free(cache);
    return cancelled ? 6 : 0;
}

static int
picture_has_pixels(const Picture *p)
{
    return p->px != NULL || p->pix8 != NULL || p->pix16 != NULL || p->mono != NULL;
}

static const char *
pixel_storage(const Picture *p)
{
    if (p->mono != NULL) {
        return "mono";
    }
    if (p->pix8 != NULL) {
        return "indexed8";
    }
    if (p->pix16 != NULL) {
        return "rgb16";
    }
    if (p->px != NULL) {
        return "color";
    }
    return "none";
}

static unsigned long
pixel_bytes(const Picture *p)
{
    unsigned long n;

    n = (unsigned long)p->w * (unsigned long)p->h;
    if (p->mono != NULL) {
        return (n + 7ul) / 8ul;
    }
    if (p->pix8 != NULL) {
        return n;
    }
    if (p->pix16 != NULL) {
        return n * 2ul;
    }
    if (p->px != NULL) {
        return n * (unsigned long)sizeof(UiColor);
    }
    return 0;
}

static void
note_decode(unsigned long started)
{
    if (!perf_on()) {
        return;
    }
    perf_task(PERF_TASK_DECODE, plat_msec() - started, 0, NULL);
}

static void
log_pixel_map(const Picture *p, int result, unsigned long started)
{
    if (perf_on()) {
        perf_task(PERF_TASK_MAP, plat_msec() - started, 0, NULL);
    }
    plat_log_step(started,
                  "picture map %s: result=%d (%s) storage=%s bytes=%lu used=%lukb",
                  p->path, result,
                  result == 0 ? "ok"
                              : (result == 6 ? "cancelled"
                                             : (result == 2 ? "not enough memory"
                                                            : "palette unavailable")),
                  result != 0 ? "none" : pixel_storage(p),
                  result != 0 ? 0ul : pixel_bytes(p), pic_log_used_kb());
}

static void
log_picture_stage(const char *path, const char *stage, unsigned long started,
                  int result, int error, unsigned long bytes)
{
    if (perf_on() && stage != NULL && strcmp(stage, "read") == 0) {
        perf_task(PERF_TASK_READ, plat_msec() - started, 0, NULL);
    }
    plat_log_step(started,
                  "picture %s %s: result=%d bytes=%lu error=%d (%s) used=%lukb", stage,
                  path, result, bytes, error, error != 0 ? strerror(error) : "none",
                  pic_log_used_kb());
}

#define JPEG_PALETTE 0
#define JPEG_RGB16   1
#define JPEG_RGB32   2

/* Palette, packed 16-bit, or full UiColor. -1 when graphics are down. */
static int
jpeg_screen_mode(void)
{
    UiColorMode mode;

    if (!ui_get_color_mode(&mode)) {
        return -1;
    }
    if (mode.indexed) {
        return JPEG_PALETTE;
    }
    if (mode.colors > 0 && mode.colors <= 65536u) {
        return JPEG_RGB16;
    }
    return JPEG_RGB32;
}

typedef struct {
    Picture *p;
    uint32_t *cache;
    int mode;
    int err;
} JpegPack;

/* Allocate the final screen buffer only once the first row is ready. */
static int
jpeg_pack_row(void *user, int y, int width, int height, const unsigned char *rgba)
{
    JpegPack *jp;
    Picture *p;
    unsigned long n, at;
    int x;

    jp = (JpegPack *)user;
    if (jp == NULL || jp->p == NULL || rgba == NULL || width < 1 || height < 1 || y < 0
        || y >= height) {
        if (jp != NULL) {
            jp->err = 3;
        }
        return 0;
    }
    p = jp->p;
    if (y == 0) {
        if (width != p->w || height != p->h) {
            jp->err = 3;
            return 0;
        }
        n = (unsigned long)width * (unsigned long)height;
        if (jp->mode == JPEG_PALETTE) {
            if (!reserve_cells()) {
                jp->err = 5;
                return 0;
            }
            p->pix8 = (unsigned char *)pic_block_alloc(n);
            if (p->pix8 == NULL) {
                jp->err = 2;
                return 0;
            }
            jp->cache = palette_cache_alloc();
        } else if (jp->mode == JPEG_RGB16) {
            if (n > (unsigned long)-1 / 2ul) {
                jp->err = 2;
                return 0;
            }
            p->pix16 = (unsigned short *)pic_block_alloc(n * 2ul);
            if (p->pix16 == NULL) {
                jp->err = 2;
                return 0;
            }
        } else {
            if (n > (unsigned long)-1 / (unsigned long)sizeof(UiColor)) {
                jp->err = 2;
                return 0;
            }
            p->px = (UiColor *)pic_block_alloc(n * (unsigned long)sizeof(UiColor));
            if (p->px == NULL) {
                jp->err = 2;
                return 0;
            }
        }
        plat_log("picture jpeg screen: bytes=%lu used=%lukb", pixel_bytes(p),
                 pic_log_used_kb());
    }
    at = (unsigned long)y * (unsigned long)width;
    if (jp->mode == JPEG_RGB16) {
        ui_color_pack_rgba16(p->pix16 + at, rgba, (unsigned)width);
    } else if (jp->mode == JPEG_PALETTE) {
        for (x = 0; x < width; x++) {
            const unsigned char *pixel;

            pixel = rgba + (unsigned long)x * 4ul;
            p->pix8[at + (unsigned long)x] =
                (unsigned char)map_one(p, jp->cache, pixel[0], pixel[1], pixel[2]);
        }
    } else {
        ui_color_pack_rgba(p->px + at, rgba, (unsigned)width);
    }
    if (pic_load_codec_note(PIC_PHASE_MAP, "Mapping colors", (unsigned long)(y + 1),
                            (unsigned long)height)) {
        jp->err = 6;
        return 0;
    }
    return 1;
}

static void max_picture_content(int *cw, int *ch);
static void fit_size(int sw, int sh, int vw, int vh, int *dw, int *dh);
static void cover_size(int sw, int sh, int vw, int vh, int *dw, int *dh);

/* The IJG decoder rounds each output edge up to a whole pixel. */
static int
jpeg_scale_for(int sw, int sh, int mode, int fullscreen)
{
    int cw, ch, dw, dh, scale;

    if (mode == PIC_ZOOM_HALF) return 4;
    if (mode == PIC_ZOOM_FULL || mode == PIC_ZOOM_DOUBLE) return 8;
    if (fullscreen) {
        cw = UI_SCREEN_W;
        ch = UI_SCREEN_H;
    } else {
        max_picture_content(&cw, &ch);
    }
    if (mode < 0 && sw <= 2 * cw && sh <= 2 * ch) return 8;
    if (mode == PIC_ZOOM_FILL) {
        cover_size(sw, sh, cw, ch, &dw, &dh);
    } else {
        fit_size(sw, sh, cw, ch, &dw, &dh);
    }
    for (scale = 1; scale < 8; scale++) {
        if ((sw * scale + 7) / 8 >= dw && (sh * scale + 7) / 8 >= dh) {
            break;
        }
    }
    return scale;
}

/* Consume the session. A successful buffered preview transfers
 * it to the new picture. Every other outcome closes it here. */
static int
render_jpeg(const char *logical, const PicInfo *info, int mode, const PicCodec *codec,
            void *session, int scale, int cache_baseline, Picture **out)
{
    Picture *p;
    JpegPack pack;
    unsigned long started;
    int dec;

    started = plat_msec();
    p = (Picture *)calloc(1, sizeof(*p));
    if (p == NULL) {
        codec->jpeg_close(session);
        return 2;
    }
    strncpy(p->path, logical, sizeof(p->path) - 1);
    p->path[sizeof(p->path) - 1] = '\0';
    p->info = *info;
    p->jpeg_scale = scale;
    p->w = (info->width * scale + 7) / 8;
    p->h = (info->height * scale + 7) / 8;
    p->zoom = scale < 8 ? PIC_ZOOM_FIT : PIC_ZOOM_FULL;
    p->palette = (mode == JPEG_PALETTE) ? 1 : 0;
    pack.p = p;
    pack.cache = NULL;
    pack.mode = mode;
    pack.err = 0;
    pic_load_set_cancelable(1);
    dec = codec->jpeg_emit(session, scale, cache_baseline, jpeg_pack_row, &pack);
    note_decode(started);
    pic_load_set_cancelable(0);
    pic_block_free(pack.cache);
    if (dec == PIC_JPEG_REUSABLE) {
        p->jpeg_cached = FINDER_TRUE;
        g_jpeg_cache = (JpegCache){p, codec, session};
        dec = 0;
    } else {
        codec->jpeg_close(session);
    }
    if (dec != 0 && pack.err == 0) {
        pack.err = dec == -2 ? 2 : 3;
    }
    log_pixel_map(p, dec == 0 ? 0 : pack.err, started);
    if (dec != 0) {
        picture_free(p, 1);
        if (pic_load_cancelled()) {
            return 6;
        }
        if (dec == PIC_JPEG_RETRY_STREAM) return dec;
        return pack.err;
    }
    g_pic_serial++;
    if (g_pic_serial == 0) {
        g_pic_serial = 1;
    }
    p->serial = g_pic_serial;
    *out = p;
    return 0;
}

static int
load_jpeg_screen(const char *logical, FILE *fp, PicInfo *info, int mode,
                 const PicCodec *codec, int scale, Picture **out)
{
    void *session;
    int dw, dh, dec;

    dec = codec->jpeg_decode(fp, NULL, 0, &dw, &dh, &session);
    if (dec != 0) return dec == -2 ? 2 : 3;
    info->width = dw;
    info->height = dh;
    if (!scale) {
        scale = jpeg_scale_for(dw, dh, -1, 0);
    }
    if (scale < 8) {
        drop_jpeg_cache();
    }
    dec = render_jpeg(logical, info, mode, codec, session, scale, FINDER_TRUE, out);
    if (dec != PIC_JPEG_RETRY_STREAM) return dec;

    plat_log("picture jpeg cache unavailable, streaming preview");
    if (fseek(fp, 0, SEEK_SET) != 0) {
        pic_fail_set("The file could not be read.");
        return 3;
    }
    dec = codec->jpeg_decode(fp, NULL, 0, &dw, &dh, &session);
    if (dec != 0) return dec == -2 ? 2 : 3;
    info->width = dw;
    info->height = dh;
    return render_jpeg(logical, info, mode, codec, session, scale, FINDER_FALSE, out);
}

static int g_load_on;
static int g_progress_ui;
/* The previous file is being opened again. That load cannot cancel. */
static int g_restoring;

static unsigned long
picture_load_clock(void)
{
    return (unsigned long)ui_now_ms();
}

static void
picture_load_paint(const PicLoadSnap *snap, int redraw, void *ctx)
{
    int on, cancelable;

    (void)ctx;
    if (snap == NULL) {
        return;
    }
    /* A cancelled replacement still has to put the previous file back. */
    cancelable = g_restoring ? 0 : snap->cancelable;
    if (!g_progress_ui || redraw) {
        on = ui_progress_message(&g_load_on, snap->title, snap->stage, snap->done,
                                 snap->total, cancelable);
        if (!on) {
            return;
        }
        if (!g_progress_ui) {
            plat_log("picture progress open title=%s", snap->title);
        }
        g_progress_ui = 1;
    } else if (!ui_progress_input(&g_load_on, cancelable)) {
        return;
    }
    if (g_restoring) {
        return;
    }
    if (ui_get()->progress.cancelled && !pic_load_cancelled()) {
        plat_log("picture progress cancel");
        pic_load_cancel();
    }
}

static void
picture_load_close(void)
{
    if (!g_load_on) {
        return;
    }
    pic_load_end();
    pic_load_set_hooks(NULL, NULL, NULL);
    g_load_on = 0;
    if (g_progress_ui) {
        /* Drain clicks so they do not land on the desktop after the
         * window closes. */
        (void)ui_progress_cancelled();
        plat_log("picture progress close");
        g_progress_ui = 0;
        ui_progress_end();
    }
}

static void
picture_load_open(const char *logical)
{
    char base[UI_TITLE_N];
    const char *name;

    if (g_load_on) {
        picture_load_close();
    }
    name = NULL;
    if (logical != NULL && fs_basename(logical, base, (int)sizeof(base)) == 0
        && base[0] != '\0') {
        name = base;
    }
    g_progress_ui = 0;
    pic_load_set_hooks(picture_load_clock, picture_load_paint, NULL);
    pic_load_begin(name, picture_load_clock());
    g_load_on = 1;
}

/* Read and map. 0 ok. 1 missing, 2 memory, 3 not a picture, 4 sandbox,
 * 5 too many colors for the 256-color palette, 6 cancelled.
 * On failure *out is NULL. On success the caller owns *out. */
static int
load_picture_impl(const char *logical, Picture **out, int scale)
{
    char host[PLAT_PATH_N];
    struct stat st;
    FILE *fp;
    unsigned char *raw, *rgba, *mono;
    Picture *p;
    int e, fmt, dw, dh, dec, map, read_error, close_result, close_error, jmode;
    int result, codec_fmt;
    const PicCodec *codec;
    size_t got, chunk, nread;
    PicInfo info;
    unsigned long started;

    *out = NULL;
    pic_fail_clear();
    started = plat_msec();
    plat_log("picture load begin path=%s used=%lukb", logical, pic_log_used_kb());
    e = plat_host_path(logical, host, (int)sizeof(host));
    if (e != 0) {
        return (e == PLAT_ERR_SANDBOX) ? 4 : 1;
    }
    if (stat(host, &st) != 0) {
        return 1;
    }
    if ((st.st_mode & S_IFMT) != S_IFREG) {
        pic_fail_set("It is not a file.");
        return 3;
    }
    if (st.st_size <= 0) {
        pic_fail_set("The file is empty.");
        return 3;
    }
    /* Do not refuse from physical memory left. A closed picture has
     * already returned its pages, and malloc keeps a block that free
     * does not give back. Allocation failure is the out-of-memory case. */
    if (st.st_size > 32L * 1024L * 1024L) {
        pic_fail_set("The file is larger than 32 MB.");
        return 2;
    }
    fmt = pic_fmt_from_name(logical);
    if (fmt == 0) {
        pic_fail_set("The name is not a picture.");
        return 3;
    }
    codec_fmt = 0;
    picture_load_open(logical);
    log_picture_stage(logical, "prepare", started, 0, 0, (unsigned long)st.st_size);
    started = plat_msec();
    plat_log("picture read begin path=%s bytes=%lu used=%lukb", logical,
             (unsigned long)st.st_size, pic_log_used_kb());
    fp = fopen(host, "rb");
    if (fp == NULL) {
        read_error = errno;
        log_picture_stage(logical, "read", started, 3, read_error, 0);
        if (read_error == ENOENT) {
            result = 1;
        } else {
            pic_fail_set("The file could not be opened.");
            result = 3;
        }
        goto load_out;
    }
    if (fmt == PIC_FMT_JPG && (jmode = jpeg_screen_mode()) >= 0) {
        pic_read_info(fp, fmt, &info);
        dec = pic_codec_acquire(fmt, &codec);
        if (dec != 0) {
            result = dec == -2 ? 2 : 3;
        } else {
            codec_fmt = fmt;
            if (fseek(fp, 0, SEEK_SET) != 0) {
                fclose(fp);
                pic_fail_set("The file could not be read.");
                result = 3;
                goto load_out;
            }
            result = load_jpeg_screen(logical, fp, &info, jmode, codec, scale, out);
        }
        fclose(fp);
        goto load_out;
    }
    raw = (unsigned char *)pic_block_alloc((unsigned long)st.st_size);
    if (raw == NULL) {
        fclose(fp);
        log_picture_stage(logical, "read", started, 2, 0, 0);
        result = 2;
        goto load_out;
    }
    errno = 0;
    got = 0;
    pic_load_set_cancelable(1);
    if (pic_load_codec_note(PIC_PHASE_READ, "Reading the file", 0,
                            (unsigned long)st.st_size)) {
        pic_load_set_cancelable(0);
        log_picture_stage(logical, "read", started, 6, 0, 0);
        fclose(fp);
        pic_block_free(raw);
        pic_fail_clear();
        result = 6;
        goto load_out;
    }
    while (got < (size_t)st.st_size) {
        chunk = (size_t)st.st_size - got;
        if (chunk > 32768u) {
            chunk = 32768u;
        }
        nread = fread(raw + got, 1, chunk, fp);
        if (nread == 0) {
            break;
        }
        got += nread;
        if (pic_load_codec_note(PIC_PHASE_READ, "Reading the file", (unsigned long)got,
                                (unsigned long)st.st_size)) {
            break;
        }
    }
    pic_load_set_cancelable(0);
    read_error = ferror(fp) ? errno : 0;
    log_picture_stage(logical, "read", started,
                      pic_load_cancelled() ? 6 : (got == (size_t)st.st_size ? 0 : 3),
                      read_error, (unsigned long)got);
    if (pic_load_cancelled()) {
        fclose(fp);
        pic_block_free(raw);
        pic_fail_clear();
        result = 6;
        goto load_out;
    }
    started = plat_msec();
    pic_read_info(fp, fmt, &info);
    log_picture_stage(logical, "metadata", started, 0, 0, 0);
    started = plat_msec();
    close_result = fclose(fp);
    close_error = close_result != 0 ? errno : 0;
    log_picture_stage(logical, "read close", started, close_result, close_error, 0);
    if (got != (size_t)st.st_size) {
        pic_block_free(raw);
        pic_fail_set("The file could not be read.");
        result = 3;
        goto load_out;
    }
    dec = pic_codec_acquire(fmt, &codec);
    if (dec != 0) {
        pic_block_free(raw);
        result = dec == -2 ? 2 : 3;
        goto load_out;
    }
    codec_fmt = fmt;
    rgba = NULL;
    mono = NULL;
    started = plat_msec();
    plat_log("picture decode begin path=%s format=%d used=%lukb", logical, fmt,
             pic_log_used_kb());
    dec = pic_decode_view(raw, (long)got, fmt, &dw, &dh, &rgba, &mono);
    note_decode(started);
    plat_log_step(
        started,
        "picture decode %s: result=%d width=%d height=%d storage=%s error=%s used=%lukb",
        logical, pic_load_cancelled() ? 6 : dec, dw, dh, mono != NULL ? "mono" : "rgba",
        pic_load_cancelled()
            ? "cancelled"
            : (pic_fail_text()[0] != '\0' ? pic_fail_text()
                                          : (dec == -2 ? "not enough memory" : "none")),
        pic_log_used_kb());
    started = plat_msec();
    pic_block_free(raw);
    log_picture_stage(logical, "source release", started, 0, 0, (unsigned long)got);
    if (pic_load_cancelled() || dec != 0 || (rgba == NULL && mono == NULL)) {
        pic_rgba_free(rgba);
        pic_block_free(mono);
        if (pic_load_cancelled()) {
            pic_fail_clear();
            result = 6;
        } else {
            result = (dec == -2) ? 2 : 3;
        }
        goto load_out;
    }
    if (rgba != NULL) {
        started = plat_msec();
        pic_over_white(rgba, dw, dh);
        log_picture_stage(logical, "composite", started, 0, 0,
                          (unsigned long)dw * (unsigned long)dh * 4ul);
        if (pic_load_cancelled()) {
            pic_rgba_free(rgba);
            pic_block_free(mono);
            pic_fail_clear();
            result = 6;
            goto load_out;
        }
    }
    p = (Picture *)calloc(1, sizeof(*p));
    if (p == NULL) {
        pic_rgba_free(rgba);
        pic_block_free(mono);
        result = 2;
        goto load_out;
    }
    p->mono = mono;
    strncpy(p->path, logical, sizeof(p->path) - 1);
    p->path[sizeof(p->path) - 1] = '\0';
    p->info = info;
    if (p->info.width == 0) {
        p->info.width = (unsigned long)dw;
        p->info.height = (unsigned long)dh;
    }
    p->w = dw;
    p->h = dh;
    p->zoom = PIC_ZOOM_FULL;
    started = plat_msec();
    map = map_pixels(p, rgba);
    log_pixel_map(p, map, started);
    if (rgba != NULL) {
        started = plat_msec();
        pic_rgba_free(rgba);
        log_picture_stage(logical, "rgba release", started, 0, 0,
                          (unsigned long)dw * (unsigned long)dh * 4ul);
    }
    if (map != 0 || pic_load_cancelled()) {
        picture_free(p, 1);
        if (pic_load_cancelled()) {
            pic_fail_clear();
            result = 6;
        } else {
            result = map;
        }
        goto load_out;
    }
    g_pic_serial++;
    if (g_pic_serial == 0) {
        g_pic_serial = 1;
    }
    p->serial = g_pic_serial;
    *out = p;
    result = 0;
load_out:
    if (pic_load_cancelled()) {
        pic_fail_clear();
        if (*out != NULL) {
            picture_free(*out, 1);
            *out = NULL;
        }
        result = 6;
    }
    if (*out != NULL) {
        (*out)->codec_fmt = codec_fmt;
    } else {
        pic_codec_release(codec_fmt);
    }
    picture_load_close();
    return result;
}

static int
load_picture_at(const char *logical, Picture **out, int scale)
{
    PlatMemOwner previous;
    int result;

    previous = APP_ALLOC_SELECT_OWNER();
    result = load_picture_impl(logical, out, scale);
    APP_ALLOC_RESTORE_OWNER(previous);
    return result;
}

static int
load_picture(const char *logical, Picture **out)
{
    return load_picture_at(logical, out, 0);
}

static void
clamp_pic_scroll(UiWindow *w)
{
    int cx, cy, cw, ch, maxs;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cy;
    maxs = w->content_h - ch;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_y > maxs) {
        w->scroll_y = maxs;
    }
    if (w->scroll_y < 0) {
        w->scroll_y = 0;
    }
    maxs = w->content_w - cw;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_x > maxs) {
        w->scroll_x = maxs;
    }
    if (w->scroll_x < 0) {
        w->scroll_x = 0;
    }
}

/* Cover the view. The larger axis can scroll. Aspect stays put. */
static void
cover_size(int sw, int sh, int vw, int vh, int *dw, int *dh)
{
    if (sw < 1) {
        sw = 1;
    }
    if (sh < 1) {
        sh = 1;
    }
    if (vw < 1) {
        vw = 1;
    }
    if (vh < 1) {
        vh = 1;
    }
    if ((long)vw * sh >= (long)vh * sw) {
        *dw = vw;
        *dh = (int)(((long)sh * vw + sw / 2) / sw);
        if (*dh < vh) {
            *dh = vh;
        }
    } else {
        *dh = vh;
        *dw = (int)(((long)sw * vh + sh / 2) / sh);
        if (*dw < vw) {
            *dw = vw;
        }
    }
}

/* Whole picture inside the view. Aspect stays put. */
static void
fit_size(int sw, int sh, int vw, int vh, int *dw, int *dh)
{
    if (sw < 1) {
        sw = 1;
    }
    if (sh < 1) {
        sh = 1;
    }
    if (vw < 1) {
        vw = 1;
    }
    if (vh < 1) {
        vh = 1;
    }
    if ((long)vw * sh <= (long)vh * sw) {
        *dw = vw;
        *dh = (int)(((long)sh * vw + sw / 2) / sw);
        if (*dh > vh) {
            *dh = vh;
        }
    } else {
        *dh = vh;
        *dw = (int)(((long)sw * vh + sh / 2) / sh);
        if (*dw > vw) {
            *dw = vw;
        }
    }
    if (*dw < 1) {
        *dw = 1;
    }
    if (*dh < 1) {
        *dh = 1;
    }
}

/* Width and height after rot. Odd quarters swap the stored sides. */
static void
shown_size(const Picture *p, int *vw, int *vh)
{
    int width = p->jpeg_scale ? (int)p->info.width : p->w;
    int height = p->jpeg_scale ? (int)p->info.height : p->h;

    *vw = (p->rot & 1) ? height : width;
    *vh = (p->rot & 1) ? width : height;
}

/* View pixel (vx, vy) back to the stored pixel. rot 1 is 90 clockwise. */
static void
src_of(int rot, int w, int h, int vx, int vy, int *sx, int *sy)
{
    if (rot == 1) {
        *sx = vy;
        *sy = h - 1 - vx;
    } else if (rot == 2) {
        *sx = w - 1 - vx;
        *sy = h - 1 - vy;
    } else if (rot == 3) {
        *sx = w - 1 - vy;
        *sy = vx;
    } else {
        *sx = vx;
        *sy = vy;
    }
}

/* Largest picture area inside a zoomed window. Pictures have no info strip. */
static void
max_picture_content(int *cw, int *ch)
{
    int max_w, max_h;

    max_w = UI_SCREEN_W - 2 * UI_ZOOM_MARGIN;
    max_h = UI_SCREEN_H - UI_MENUBAR_H - 2 * UI_ZOOM_MARGIN;
    *cw = max_w - 2 * UI_FRAME - UI_SCROLL_W;
    *ch = max_h - 2 * UI_FRAME - UI_TITLEBAR_H - UI_SCROLL_W;
    if (*cw < 1) {
        *cw = 1;
    }
    if (*ch < 1) {
        *ch = 1;
    }
}

/* Largest frame for the chosen size. Half, full, double, and fit stop
 * at the picture. Fill returns 0 so the window can still cover the screen.
 * A side that does not fit uses the screen. The result is at least min. */
static void
picture_frame_max(const Picture *p, int min_w, int min_h, int *ow, int *oh)
{
    int max_w, max_h, max_cw, max_ch, dw, dh, sw, sh;

    *ow = 0;
    *oh = 0;
    if (p == NULL || p->zoom == PIC_ZOOM_FILL) {
        return;
    }
    shown_size(p, &sw, &sh);
    max_w = UI_SCREEN_W - 2 * UI_ZOOM_MARGIN;
    max_h = UI_SCREEN_H - UI_MENUBAR_H - 2 * UI_ZOOM_MARGIN;
    max_picture_content(&max_cw, &max_ch);
    if (p->zoom == PIC_ZOOM_FIT) {
        fit_size(sw, sh, max_cw, max_ch, &dw, &dh);
    } else if (p->zoom == PIC_ZOOM_HALF) {
        dw = sw / 2;
        dh = sh / 2;
    } else if (p->zoom == PIC_ZOOM_DOUBLE) {
        dw = sw;
        dh = sh;
        if (dw <= max_cw / 2) {
            dw *= 2;
        } else {
            dw = max_cw;
        }
        if (dh <= max_ch / 2) {
            dh *= 2;
        } else {
            dh = max_ch;
        }
    } else {
        dw = sw;
        dh = sh;
    }
    if (dw < 1) {
        dw = 1;
    }
    if (dh < 1) {
        dh = 1;
    }
    if (dw > max_cw) {
        dw = max_cw;
    }
    if (dh > max_ch) {
        dh = max_ch;
    }
    *ow = dw + 2 * UI_FRAME + UI_SCROLL_W;
    *oh = dh + 2 * UI_FRAME + UI_TITLEBAR_H + UI_SCROLL_W;
    if (*ow < min_w) {
        *ow = min_w;
    }
    if (*oh < min_h) {
        *oh = min_h;
    }
    if (*ow > max_w) {
        *ow = max_w;
    }
    if (*oh > max_h) {
        *oh = max_h;
    }
}

static void note_picture_limit(UiWindow *w);

/* Fit keeps the content matched to the picture. Other sizes do not. */
static void
note_picture_aspect(UiWindow *w)
{
    Picture *p;
    int sw, sh;

    if (w == NULL) {
        return;
    }
    p = (Picture *)w->model;
    if (p == NULL || p->zoom != PIC_ZOOM_FIT) {
        w->aspect_w = 0;
        w->aspect_h = 0;
        return;
    }
    shown_size(p, &sw, &sh);
    if (sw < 1) {
        sw = 1;
    }
    if (sh < 1) {
        sh = 1;
    }
    w->aspect_w = sw;
    w->aspect_h = sh;
}

/* Size the frame to the scaled picture. A side that does not fit uses the
 * screen. Fill keeps the screen as the only limit and covers the frame. */
static void
layout_picture_window(UiWindow *w)
{
    Picture *p;
    int max_w, max_h, ow, oh;
    int ox, oy, prev_w, prev_h;

    p = (Picture *)w->model;
    if (p == NULL) {
        return;
    }
    note_picture_aspect(w);
    if (p->zoom == PIC_ZOOM_FILL) {
        note_picture_limit(w);
        return;
    }
    picture_frame_max(p, w->min_w, w->min_h, &ow, &oh);
    w->max_w = ow;
    w->max_h = oh;
    max_w = UI_SCREEN_W - 2 * UI_ZOOM_MARGIN;
    max_h = UI_SCREEN_H - UI_MENUBAR_H - 2 * UI_ZOOM_MARGIN;
    ox = w->x;
    oy = w->y;
    prev_w = w->w;
    prev_h = w->h;
    if (w->zoomed) {
        w->x = w->rest_x;
        w->y = w->rest_y;
    }
    w->zoomed = 0;
    w->w = ow;
    w->h = oh;
    if (w->w >= max_w) {
        w->x = UI_ZOOM_MARGIN;
    } else {
        if (w->x + w->w > UI_SCREEN_W) {
            w->x = UI_SCREEN_W - w->w;
        }
        if (w->x < 0) {
            w->x = 0;
        }
    }
    if (w->h >= max_h) {
        w->y = UI_MENUBAR_H + UI_ZOOM_MARGIN;
    } else {
        if (w->y + w->h > UI_SCREEN_H) {
            w->y = UI_SCREEN_H - w->h;
        }
        if (w->y < UI_MENUBAR_H) {
            w->y = UI_MENUBAR_H;
        }
    }
    w->rest_x = w->x;
    w->rest_y = w->y;
    w->rest_w = w->w;
    w->rest_h = w->h;
    if (ox != w->x || oy != w->y || prev_w != w->w || prev_h != w->h) {
        ui_invalidate(ox, oy, prev_w + UI_SHADOW, prev_h + UI_SHADOW);
        ui_invalidate_window(w);
    }
}

/* Remember the largest frame. A zoomed window is placed again when the
 * picture or its chosen size no longer fills that frame. */
static void
note_picture_limit(UiWindow *w)
{
    Picture *p;
    int ow, oh, ox, oy, prev_w, prev_h;

    if (w == NULL) {
        return;
    }
    p = (Picture *)w->model;
    note_picture_aspect(w);
    picture_frame_max(p, w->min_w, w->min_h, &ow, &oh);
    w->max_w = ow;
    w->max_h = oh;
    ox = w->x;
    oy = w->y;
    prev_w = w->w;
    prev_h = w->h;
    if (w->zoomed) {
        ui_window_clamp_frame(w);
    }
    if (ox != w->x || oy != w->y || prev_w != w->w || prev_h != w->h) {
        ui_invalidate(ox, oy, prev_w + UI_SHADOW, prev_h + UI_SHADOW);
        ui_invalidate_window(w);
    }
}

static void
apply_zoom(UiWindow *w)
{
    Picture *p;
    int cx, cy, cw, ch, dw, dh, sw, sh;

    p = (Picture *)w->model;
    if (p == NULL) {
        return;
    }
    shown_size(p, &sw, &sh);
    dw = sw;
    dh = sh;
    if (p->zoom == PIC_ZOOM_HALF) {
        dw = sw / 2;
        dh = sh / 2;
    } else if (p->zoom == PIC_ZOOM_DOUBLE) {
        dw = sw * 2;
        dh = sh * 2;
    } else if (p->zoom == PIC_ZOOM_FILL || p->zoom == PIC_ZOOM_FIT) {
        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        (void)cx;
        (void)cy;
        if (p->zoom == PIC_ZOOM_FIT) {
            fit_size(sw, sh, cw, ch, &dw, &dh);
        } else {
            cover_size(sw, sh, cw, ch, &dw, &dh);
        }
    }
    if (dw < 1) {
        dw = 1;
    }
    if (dh < 1) {
        dh = 1;
    }
    w->content_w = dw;
    w->content_h = dh;
}

static void
sync_picture_size(UiWindow *w)
{
    apply_zoom(w);
    clamp_pic_scroll(w);
}

static UiColor *g_row;
static int g_row_n;

static UiColor *
row_buf(int n)
{
    UiColor *grown;

    if (n < 1) {
        n = 1;
    }
    if (g_row != NULL && n <= g_row_n) {
        return g_row;
    }
    grown = (UiColor *)realloc(g_row, (size_t)n * sizeof(UiColor));
    if (grown == NULL) {
        return NULL;
    }
    g_row = grown;
    g_row_n = n;
    return g_row;
}

static void
picture_note_closed(UiWindow *w)
{
    if (w != NULL && w == g_slideshow_window) {
        g_slideshow_window = NULL;
        g_slideshow_interval = 0;
        app_module_cancel_id("PICTURE.APP", PIC_SLIDE_TOKEN);
    }
}

static void
picture_close(UiWindow *w)
{
    if (!w) return;
    picture_note_closed(w);
    picture_free((Picture *)w->model, 1);
    w->model = NULL;
}

/* Read through the storage format so zoom and rotation share one path. */
static UiColor
picture_pixel(const Picture *p, int x, int y)
{
    unsigned long i;

    i = (unsigned long)y * (unsigned long)p->w + (unsigned long)x;
    if (p->mono != NULL) {
        return p->mono_colors[(p->mono[i >> 3] >> (7ul - (i & 7ul))) & 1u];
    }
    if (p->pix16 != NULL) {
        return (UiColor)p->pix16[i];
    }
    if (p->pix8 != NULL) {
        return p->pix8[i];
    }
    return p->px[i];
}

static unsigned char *
view_at(const JpegView *v, int x, int y)
{
    return v->pixels + ((unsigned long)(y - v->y) * v->w + x - v->x) * v->bytes;
}

typedef struct {
    JpegView *view;
    int x, y;
} JpegBand;

static int
pack_band(void *user, int y, int width, int height, const unsigned char *rgba)
{
    JpegBand *band = user;
    JpegView *v = band->view;
    unsigned char *dst = view_at(v, band->x, band->y + y);
    Picture *p = g_jpeg_cache.owner;
    int x, n = p->ncolors;

    (void)height;
    if (p->pix8) {
        for (x = 0; x < width; x++, rgba += 4) {
            dst[x] = (unsigned char)map_one(p, v->colors, rgba[0], rgba[1], rgba[2]);
        }
        if (p->serial == g_shown_serial && p->serial) {
            for (; n < p->ncolors; n++) {
                ui_palette_set(g_cells[n], p->pal[n].r, p->pal[n].g, p->pal[n].b);
            }
        }
    } else if (p->pix16) {
        ui_color_pack_rgba16((unsigned short *)dst, rgba, width);
    } else {
        ui_color_pack_rgba((UiColor *)dst, rgba, width);
    }
    return 1;
}

static int
read_band(JpegView *v, int left, int top, int right, int bottom)
{
    JpegBand band = {v, left, top};
    JpegCache *cache = &g_jpeg_cache;

    if (left >= right || top >= bottom) return 1;
    return cache->codec->jpeg_region(cache->session, v->scale, left, top, right - left,
                                     bottom - top, pack_band, &band)
           == 0;
}

/* Reuse the same allocation on scroll. Move rows bottom up if their new
 * addresses are higher. A resize copies into a different allocation. */
static int
fill_view(JpegView *v, const JpegView *old)
{
    int right = v->x + v->w, bottom = v->y + v->h;
    int x0 = v->x > old->x ? v->x : old->x;
    int y0 = v->y > old->y ? v->y : old->y;
    int x1 = right < old->x + old->w ? right : old->x + old->w;
    int y1 = bottom < old->y + old->h ? bottom : old->y + old->h;
    int i, y;

    if (old->scale != v->scale || x0 >= x1 || y0 >= y1) {
        return read_band(v, v->x, v->y, right, bottom);
    }
    for (i = 0; i < y1 - y0; i++) {
        y = v->y < old->y ? y1 - 1 - i : y0 + i;
        memmove(view_at(v, x0, y), view_at(old, x0, y), (x1 - x0) * v->bytes);
    }
    return read_band(v, v->x, v->y, right, y0) && read_band(v, v->x, y0, x0, y1)
           && read_band(v, x1, y0, right, y1) && read_band(v, v->x, y1, right, bottom);
}

static int
update_view(Picture *p, JpegView next)
{
    JpegView *old = &g_view;

    next.bytes = p->pix8 ? 1 : (p->pix16 ? 2 : sizeof(UiColor));
    if (next.w == old->w && next.h == old->h) {
        if (next.x == old->x && next.y == old->y && next.scale == old->scale) return 1;
        next.pixels = old->pixels;
    } else {
        next.pixels = pic_block_alloc((unsigned long)next.w * next.h * next.bytes);
        if (!next.pixels) return 0;
    }
    if (p->pix8 && !old->colors) {
        old->colors = palette_cache_alloc();
    }
    next.colors = old->colors;
    if (!fill_view(&next, old)) {
        if (next.pixels != old->pixels) {
            pic_block_free(next.pixels);
        }
        drop_jpeg_cache();
        return 0;
    }
    if (next.pixels != old->pixels) {
        pic_block_free(old->pixels);
    }
    if (old->scale != next.scale) {
        plat_log("picture jpeg region: scale=%d/8 width=%d height=%d bytes=%lu",
                 next.scale, next.w, next.h,
                 (unsigned long)next.w * next.h * next.bytes);
    }
    *old = next;
    return 1;
}

/* A very narrow image in Fill can have a logical edge much longer
 * than PIC_MAX_EDGE. Keep ordinary DOS draws on 32-bit arithmetic. */
static int
sample_coord(int pos, int samples, int extent)
{
    if (pos > 65535) return (int)((long long)pos * samples / extent);
    return (int)((long)pos * samples / extent);
}

/* Use the same nearest-neighbor sampling for the viewport corners and
 * the paint loop. Opposite corners bound all four quarter turns. */
static JpegView *
visible_jpeg(Picture *p, int dw, int dh, int x0, int y0, int x1, int y1, int *width,
             int *height)
{
    JpegView next = {0};
    int sw, sh, vw, vh, ax, ay, bx, by, scale, ok;
    PlatMemOwner previous;

    if (g_jpeg_cache.owner != p || !g_jpeg_cache.codec->jpeg_region) return NULL;
    shown_size(p, &sw, &sh);
    for (scale = p->jpeg_scale; scale < 8; scale++) {
        if ((sw * scale + 7) / 8 >= dw && (sh * scale + 7) / 8 >= dh) break;
    }
    if (scale == p->jpeg_scale) return NULL;
    next.scale = scale;
    vw = (sw * next.scale + 7) / 8;
    vh = (sh * next.scale + 7) / 8;
    *width = p->rot & 1 ? vh : vw;
    *height = p->rot & 1 ? vw : vh;
    src_of(p->rot, *width, *height, sample_coord(x0, vw, dw), sample_coord(y0, vh, dh),
           &ax, &ay);
    src_of(p->rot, *width, *height, sample_coord(x1 - 1, vw, dw),
           sample_coord(y1 - 1, vh, dh), &bx, &by);
    next.x = ax < bx ? ax : bx;
    next.y = ay < by ? ay : by;
    next.w = abs(ax - bx) + 1;
    next.h = abs(ay - by) + 1;
    previous = APP_ALLOC_SELECT_OWNER();
    ok = update_view(p, next);
    APP_ALLOC_RESTORE_OWNER(previous);
    return ok ? &g_view : NULL;
}

static void
picture_draw_body(UiWindow *w)
{
    Picture *p;
    UiColor *row;
    const unsigned short *src16;
    const unsigned char *src8;
    int cx, cy, cw, ch;
    int dw, dh, vw, vh, vx, vy;
    int x0, y0, x1, y1, y, x, sx, sy, dx, dy, ox, oy;
    int sx0, sy0, clip_x1, clip_y1, clip_x2, clip_y2;
    int fullscreen, scroll_x, scroll_y;
    JpegView *view;
    int width, height, right, bottom;

    fullscreen = ui_get()->fullscreen == w;
    if (fullscreen) {
        /* Hardware black. Dark mode must not turn the field white. */
        ui_fill_rect(0, 0, UI_SCREEN_W - 1, UI_SCREEN_H - 1, ui_hw_black());
    }
    p = (Picture *)w->model;
    if (p == NULL || !picture_has_pixels(p) || p->w <= 0 || p->h <= 0) {
        return;
    }
    shown_size(p, &vw, &vh);
    if (fullscreen) {
        cx = cy = 0;
        cw = UI_SCREEN_W;
        ch = UI_SCREEN_H;
        fit_size(vw, vh, cw, ch, &dw, &dh);
        scroll_x = scroll_y = 0;
    } else {
        sync_picture_size(w);
        dw = w->content_w;
        dh = w->content_h;
        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        scroll_x = w->scroll_x;
        scroll_y = w->scroll_y;
    }
    if (dw < 1 || dh < 1) {
        return;
    }
    x0 = scroll_x;
    y0 = scroll_y;
    if (x0 < 0) {
        x0 = 0;
    }
    if (y0 < 0) {
        y0 = 0;
    }
    x1 = x0 + cw;
    y1 = y0 + ch;
    if (x1 > dw) {
        x1 = dw;
    }
    if (y1 > dh) {
        y1 = dh;
    }
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    /* Center a fitted picture within its viewport. */
    ox = 0;
    oy = 0;
    if (fullscreen || p->zoom == PIC_ZOOM_FIT) {
        if (dw < cw) {
            ox = (cw - dw) / 2;
        }
        if (dh < ch) {
            oy = (ch - dh) / 2;
        }
    }
    /* The damaged rectangle is the clip. Sample only that strip, including
     * a scaled Fit or Fill view. */
    sx0 = cx + ox + (x0 - scroll_x);
    sy0 = cy + oy + (y0 - scroll_y);
    right = x1;
    bottom = y1;
    ui_clip_get(&clip_x1, &clip_y1, &clip_x2, &clip_y2);
    if (!ui_clip_span(sx0, x0, x1, clip_x1, clip_x2, &x0, &x1)
        || !ui_clip_span(sy0, y0, y1, clip_y1, clip_y2, &y0, &y1)) {
        return;
    }
    perf_picture_clip(x1 - x0, y1 - y0, dw, dh);
    view = visible_jpeg(p, dw, dh, scroll_x < 0 ? 0 : scroll_x,
                        scroll_y < 0 ? 0 : scroll_y, right, bottom, &width, &height);
    if (!view) {
        width = p->w;
        height = p->h;
    }
    if (p->px != NULL && p->rot == 0 && dw == width && dh == height) {
        for (y = y0; y < y1; y++) {
            dx = cx + ox + (x0 - scroll_x);
            dy = cy + oy + (y - scroll_y);
            ui_draw_scanline(dx, dy,
                             view ? (UiColor *)view_at(view, x0, y)
                                  : p->px + (long)y * p->w + x0,
                             x1 - x0);
        }
        return;
    }
    if ((p->pix8 != NULL || p->pix16 != NULL) && p->rot == 0 && dw == width
        && dh == height) {
        row = row_buf(x1 - x0);
        if (row == NULL) {
            return;
        }
        for (y = y0; y < y1; y++) {
            if (p->pix8 != NULL) {
                src8 = view ? view_at(view, x0, y) : p->pix8 + (long)y * p->w + x0;
                for (x = 0; x < x1 - x0; x++) {
                    row[x] = src8[x];
                }
            } else {
                src16 = view ? (unsigned short *)view_at(view, x0, y)
                             : p->pix16 + (long)y * p->w + x0;
                for (x = 0; x < x1 - x0; x++) {
                    row[x] = src16[x];
                }
            }
            dx = cx + ox + (x0 - scroll_x);
            dy = cy + oy + (y - scroll_y);
            ui_draw_scanline(dx, dy, row, x1 - x0);
        }
        return;
    }
    row = row_buf(x1 - x0);
    if (row == NULL) {
        return;
    }
    /* Map the logical view directly onto the available raster. */
    vw = (p->rot & 1) ? height : width;
    vh = (p->rot & 1) ? width : height;
    for (y = y0; y < y1; y++) {
        vy = sample_coord(y, vh, dh);
        for (x = x0; x < x1; x++) {
            vx = sample_coord(x, vw, dw);
            src_of(p->rot, width, height, vx, vy, &sx, &sy);
            if (view) {
                unsigned char *pixel = view_at(view, sx, sy);

                row[x - x0] =
                    p->pix8 ? *pixel
                            : (p->pix16 ? *(unsigned short *)pixel : *(UiColor *)pixel);
            } else {
                row[x - x0] = picture_pixel(p, sx, sy);
            }
        }
        dx = cx + ox + (x0 - scroll_x);
        dy = cy + oy + (y - scroll_y);
        ui_draw_scanline(dx, dy, row, x1 - x0);
    }
}

static void
picture_draw(UiWindow *w)
{
    perf_begin(PERF_PICTURE);
    picture_draw_body(w);
    perf_end(PERF_PICTURE);
}

static int
picture_event(UiWindow *w, const UiInputEvent *ev)
{
    Picture *p;
    int k, step, cx, cy, cw, ch;

    if (w == NULL || ev == NULL || ev->type != UI_INPUT_KEY
        || ui_get()->fullscreen == w) {
        return 0;
    }
    p = (Picture *)w->model;
    if (p == NULL) {
        return 0;
    }
    k = (int)ev->key;
    if (k == UI_KEY_SHIFT_LEFT) {
        k = UI_KEY_LEFT;
    } else if (k == UI_KEY_SHIFT_RIGHT) {
        k = UI_KEY_RIGHT;
    } else if (k == UI_KEY_SHIFT_UP) {
        k = UI_KEY_UP;
    } else if (k == UI_KEY_SHIFT_DOWN) {
        k = UI_KEY_DOWN;
    } else if (k == UI_KEY_SHIFT_PAGE_UP) {
        k = UI_KEY_PAGE_UP;
    } else if (k == UI_KEY_SHIFT_PAGE_DOWN) {
        k = UI_KEY_PAGE_DOWN;
    } else if (k == UI_KEY_SHIFT_HOME) {
        k = UI_KEY_HOME;
    } else if (k == UI_KEY_SHIFT_END) {
        k = UI_KEY_END;
    }
    sync_picture_size(w);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cy;
    if (k == UI_KEY_HOME) {
        w->scroll_x = 0;
        w->scroll_y = 0;
    } else if (k == UI_KEY_END) {
        w->scroll_x = w->content_w;
        w->scroll_y = w->content_h;
    } else if (k == UI_KEY_LEFT) {
        w->scroll_x -= 16;
    } else if (k == UI_KEY_RIGHT) {
        w->scroll_x += 16;
    } else if (k == UI_KEY_UP) {
        w->scroll_y -= 16;
    } else if (k == UI_KEY_DOWN) {
        w->scroll_y += 16;
    } else if (k == UI_KEY_PAGE_UP || k == UI_KEY_PAGE_DOWN) {
        step = ch - 16;
        if (step < 16) {
            step = 16;
        }
        if (k == UI_KEY_PAGE_UP) {
            w->scroll_y -= step;
        } else {
            w->scroll_y += step;
        }
    } else {
        return 0;
    }
    clamp_pic_scroll(w);
    ui_invalidate_window(w);
    return 1;
}

static int
find_picture(const char *logical)
{
    UiState *ui;
    Picture *p;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_PICTURE) {
            continue;
        }
        p = (Picture *)ui->windows[i].model;
        if (p != NULL && plat_pathcasecmp(p->path, logical) == 0) {
            return i;
        }
    }
    return -1;
}

static void
set_title(UiWindow *w, const char *logical)
{
    char base[UI_TITLE_N];
    int n;

    fs_basename(logical, base, (int)sizeof(base));
    n = (int)strlen(base);
    if (n >= UI_TITLE_N) {
        n = UI_TITLE_N - 1;
    }
    memcpy(w->title, base, (size_t)n);
    w->title[n] = '\0';
}

static const char *
picture_location(UiWindow *w)
{
    Picture *p;

    p = (Picture *)w->model;
    if (p == NULL || p->path[0] == '\0') {
        return NULL;
    }
    return p->path;
}

static int
attach_picture(Picture *p)
{
    UiState *ui;
    UiWindow *w;
    int n, idx, x, y;
    unsigned long started;

    started = plat_msec();
    plat_log("picture attach begin path=%s used=%lukb", p->path, pic_log_used_kb());
    n = ui_count_kind(UI_WK_PICTURE);
    x = 80 + (n % 8) * 16;
    y = 60 + (n % 8) * 16;
    idx = app_window_create(UI_WK_PICTURE, "", x, y, 440, 280);
    if (idx < 0) {
        log_picture_stage(p->path, "attach", started, -1, 0, 0);
        return -1;
    }
    ui = ui_get();
    w = &ui->windows[idx];
    p->opened = take_opened();
    w->model = p;
    w->draw_content = picture_draw;
    w->draw_fullscreen = picture_draw;
    ui_window_set_input(w, picture_event);
    w->location = picture_location;
    set_title(w, p->path);
    layout_picture_window(w);
    sync_picture_size(w);
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    plat_log_step(started, "picture attach %s: result=ok window=%d used=%lukb", p->path,
                  idx, pic_log_used_kb());
    return idx;
}

/* 0 and *doc set. A negative value is an errno. *spill is the snapshot
 * when this source is not the original file, and empty otherwise. */
static int
open_source(const char *logical, uint32_t supplied, uint32_t *doc, char *spill, int n)
{
    uint32_t handle;
    int err;

    *doc = 0;
    if (spill != NULL && n > 0) {
        spill[0] = '\0';
    }
    handle = supplied;
    if (handle) {
        if (finder_document_retain(handle) != 0) return -EINVAL;
    } else {
        handle = finder_document_open(logical);
    }
    if (handle == 0) {
        return -ENOMEM;
    }
    err = finder_document_prepare(handle, NULL);
    if (err != 0) {
        finder_document_release(handle);
        return -err;
    }
    if (finder_document_is_snapshot(handle)) {
        if (spill == NULL || finder_document_read_path(handle, spill, n) != 0) {
            finder_document_release(handle);
            return -EIO;
        }
    }
    *doc = handle;
    return 0;
}

/* Smallest opened stamp. A window with no picture is used only when
 * every picture window is empty. */
static int
oldest_picture(void)
{
    UiState *ui;
    Picture *p;
    int i, best, bare;
    unsigned born;

    ui = ui_get();
    best = -1;
    bare = -1;
    born = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_PICTURE) {
            continue;
        }
        p = (Picture *)ui->windows[i].model;
        if (p == NULL) {
            if (bare < 0) {
                bare = i;
            }
            continue;
        }
        if (best < 0 || p->opened < born) {
            best = i;
            born = p->opened;
        }
    }
    if (best >= 0) {
        return best;
    }
    return bare;
}

/* Close through the host so the bundle can release its picture. */
static int
close_open_picture(int idx)
{
    UiState *ui;
    UiWindow *w;

    ui = ui_get();
    if (idx < 0 || idx >= UI_MAX_WINDOWS) {
        return 0;
    }
    w = &ui->windows[idx];
    if (!w->in_use || w->kind != UI_WK_PICTURE) {
        return 0;
    }
    return ui_close_window(idx);
}

/* 1 when a picture slot is free. Cancel leaves every window open.
 * Fit long names separately so the confirmation stays inside UI_MSG_N. */
static int
offer_replace_oldest(const char *logical)
{
    UiState *ui;
    Picture *p;
    char msg[UI_MSG_N];
    char oldname[UI_TITLE_N];
    char newname[UI_TITLE_N];
    int idx;

    idx = oldest_picture();
    if (idx < 0) {
        return 0;
    }
    ui = ui_get();
    p = (Picture *)ui->windows[idx].model;
    oldname[0] = '\0';
    if (p != NULL) {
        fs_basename(p->path, oldname, (int)sizeof(oldname));
    }
    if (oldname[0] == '\0') {
        strncpy(oldname, ui->windows[idx].title, sizeof(oldname) - 1);
        oldname[sizeof(oldname) - 1] = '\0';
    }
    if (oldname[0] == '\0') {
        strcpy(oldname, "this picture");
    }
    newname[0] = '\0';
    fs_basename(logical, newname, (int)sizeof(newname));
    if (newname[0] == '\0') {
        strcpy(newname, "this picture");
    }
    fs_fit_path(oldname, sizeof(oldname), oldname, 100);
    fs_fit_path(newname, sizeof(newname), newname, 100);
    snprintf(msg, sizeof(msg), "Close %.100s, opened first, and open %.100s?", oldname,
             newname);
    if (ui_confirm(msg, "Cancel", "OK") != 2) {
        return 0;
    }
    if (!close_open_picture(idx)) {
        return 0;
    }
    ui_frame();
    return ui_count_kind(UI_WK_PICTURE) < PIC_MAX_OPEN;
}

static int
picture_open_path_impl(const char *logical, uint32_t supplied)
{
    UiColorMode mode;
    Picture *p;
    char spill[FS_PATH_N];
    const char *from;
    uint32_t doc;
    int idx, err, prep, zip;

    p = NULL;
    doc = 0;
    spill[0] = '\0';
    if (logical == NULL || logical[0] == '\0') {
        ui_zoom_cancel();
        return -1;
    }
    if (!ui_get_color_mode(&mode) || mode.colors < 256) {
        ui_zoom_cancel();
        ui_error("Pictures need 256 colors or more.");
        return -1;
    }
    idx = find_picture(logical);
    if (idx >= 0) {
        ui_zoom_cancel();
        ui_window_raise(idx);
        return idx;
    }
    if (ui_count_kind(UI_WK_PICTURE) >= PIC_MAX_OPEN) {
        if (!offer_replace_oldest(logical)) {
            ui_zoom_cancel();
            return -1;
        }
    }
    zip = fs_zip_is_inside(logical);
    ui_cursor_begin_wait();
    prep = open_source(logical, supplied, &doc, spill, (int)sizeof(spill));
    if (prep != 0) {
        ui_cursor_end_wait();
        if (zip) {
            ui_error(fs_err_text(-prep));
        } else {
            ui_zoom_cancel();
            if (prep == -ENOENT) {
                alert_err(1);
            } else if (prep == -ENOMEM) {
                alert_err(2);
            } else if (prep == -FS_ERR_SANDBOX) {
                alert_err(4);
            } else {
                ui_error(fs_err_text(-prep));
            }
        }
        return -1;
    }
    from = spill[0] != '\0' ? spill : logical;
    err = load_picture(from, &p);
    ui_cursor_end_wait();
    if (err != 0 || p == NULL) {
        finder_document_release(doc);
        if (!zip) {
            ui_zoom_cancel();
        }
        alert_err(err != 0 ? err : 2);
        return -1;
    }
    if (spill[0] != '\0') {
        bind_source(p, logical, spill);
    }
    p->doc = doc;
    idx = attach_picture(p);
    if (idx < 0) {
        picture_free(p, 1);
        if (!zip) {
            ui_zoom_cancel();
        }
        return -1;
    }
    return idx;
}

static int
picture_open_document(const char *logical, uint32_t doc)
{
    unsigned long started;
    UiWindow *failed;
    int result, entered;

    started = plat_msec();
    entered = app_module_enter_linked("PICTURE.APP", "Picture Viewer");
    result = -1;
    if (entered >= 0) {
        result = picture_open_path_impl(logical, doc);
        if (result >= 0 && app_module_bind_window(result) != 0) {
            failed = &ui_get()->windows[result];
            picture_close(failed);
            ui_window_destroy(result);
            result = -1;
        }
        app_module_leave_linked(entered);
    }
    plat_log_step(started, "picture open %s: result=%s window=%d used=%lukb",
                  logical != NULL ? logical : "(null)",
                  result >= 0 ? "ok" : "failed/cancelled", result, pic_log_used_kb());
    return result;
}

int
picture_open_path(const char *logical)
{
    return picture_open_document(logical, 0);
}

static void
close_at(int idx, int release_colors)
{
    UiState *ui;
    UiWindow *w;

    ui = ui_get();
    if (idx < 0 || idx >= UI_MAX_WINDOWS || !ui->windows[idx].in_use) {
        return;
    }
    w = &ui->windows[idx];
    picture_note_closed(w);
    picture_free((Picture *)w->model, release_colors);
    w->model = NULL;
    ui_window_destroy(idx);
}

static void
invalidate_pictures(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_PICTURE) {
            ui_invalidate_window(&ui->windows[i]);
        }
    }
}

static void
picture_display_will(void)
{
    UiState *ui;
    Picture *p;
    int i;

    drop_jpeg_cache();
    g_ncells = 0;
    g_shown_serial = 0;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_PICTURE) {
            continue;
        }
        p = (Picture *)ui->windows[i].model;
        if (p == NULL) {
            continue;
        }
        pic_block_free(p->px);
        pic_block_free(p->pix8);
        pic_block_free(p->pix16);
        pic_block_free(p->mono);
        p->px = NULL;
        p->pix8 = NULL;
        p->pix16 = NULL;
        p->mono = NULL;
    }
}

void
picture_rebind(void)
{
    UiColorMode mode;
    UiState *ui;
    UiWindow *w;
    Picture *p, *fresh;
    uint32_t held;
    int i, any, err, told, zoom, rot, codec_fmt, scale;
    unsigned born;
    char path[UI_PATH_N];
    char spill[UI_PATH_N];
    char told_why[96];
    const char *load_from;

    /* The mode reset already dropped the writable picture cells. */
    drop_jpeg_cache();
    g_ncells = 0;
    g_shown_serial = 0;
    ui = ui_get();
    any = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_PICTURE
            && ui->windows[i].model != NULL) {
            any = 1;
            break;
        }
    }
    if (!any) {
        return;
    }
    if (!ui_get_color_mode(&mode) || mode.colors < 256) {
        for (i = UI_MAX_WINDOWS - 1; i >= 0; i--) {
            if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_PICTURE) {
                close_at(i, 0);
            }
        }
        if (ui->back != NULL) {
            ui_error("Pictures need 256 colors or more.");
        }
        ui_mark_dirty();
        return;
    }
    told = 0;
    err = 0;
    told_why[0] = '\0';
    ui_cursor_begin_wait();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->kind != UI_WK_PICTURE || w->model == NULL) {
            continue;
        }
        p = (Picture *)w->model;
        zoom = p->zoom;
        scale = p->jpeg_scale;
        rot = p->rot;
        born = p->opened;
        strncpy(path, p->path, sizeof(path) - 1);
        path[sizeof(path) - 1] = '\0';
        strncpy(spill, p->temp, sizeof(spill) - 1);
        spill[sizeof(spill) - 1] = '\0';
        /* Keep the spill. picture_free releases p->doc and deletes p->temp. */
        held = p->doc;
        p->doc = 0;
        p->temp[0] = '\0';
        /* Keep the decoder across the redraw even after freeing the pixels. */
        codec_fmt = p->codec_fmt;
        p->codec_fmt = 0;
        picture_free(p, 0);
        w->model = NULL;
        fresh = NULL;
        load_from = spill[0] != '\0' ? spill : path;
        err = load_picture_at(load_from, &fresh, scale);
        if (err == 2 && scale > 1) {
            err = load_picture(load_from, &fresh);
        }
        pic_codec_release(codec_fmt);
        if (err != 0 || fresh == NULL) {
            if (held != 0) {
                finder_document_release(held);
            } else if (spill[0] != '\0') {
                discard_spill(spill);
            }
            ui_window_destroy(i);
            if (!told) {
                told = err != 0 ? err : 2;
                strncpy(told_why, pic_fail_text(), sizeof(told_why) - 1);
                told_why[sizeof(told_why) - 1] = '\0';
            }
            continue;
        }
        if (spill[0] != '\0') {
            bind_source(fresh, path, spill);
        }
        fresh->doc = held;
        fresh->zoom = zoom;
        fresh->rot = rot;
        fresh->opened = born;
        w->model = fresh;
        set_title(w, fresh->path);
        layout_picture_window(w);
        sync_picture_size(w);
    }
    ui_cursor_end_wait();
    if (told && ui->back != NULL) {
        pic_fail_set(told_why);
        alert_err(told);
    }
    ui_mark_dirty();
}

static int
rewrite_path(char *path, int n, const char *oldp, const char *newp)
{
    char tmp[FS_PATH_N], rest[FS_PATH_N];
    int lo, lp;

    if (path == NULL || path[0] == '\0' || oldp == NULL || newp == NULL || n < 2) {
        return 0;
    }
    lo = (int)strlen(oldp);
    lp = (int)strlen(path);
    if (plat_pathcasecmp(path, oldp) == 0) {
        strncpy(path, newp, (size_t)n - 1);
        path[n - 1] = '\0';
        return 1;
    }
    if (lp <= lo || lo >= FS_PATH_N) {
        return 0;
    }
    memcpy(tmp, path, (size_t)lo);
    tmp[lo] = '\0';
    if (plat_pathcasecmp(tmp, oldp) != 0) {
        return 0;
    }
    if (path[lo] != '/' && path[lo] != '\\') {
        return 0;
    }
    strncpy(rest, path + lo, FS_PATH_N - 1);
    rest[FS_PATH_N - 1] = '\0';
    if ((int)strlen(newp) + (int)strlen(rest) >= n) {
        return 0;
    }
    strcpy(path, newp);
    strcat(path, rest);
    return 1;
}

static void
picture_retarget_window(UiWindow *w, const char *oldp, const char *newp)
{
    Picture *p = w->model;

    if (p && rewrite_path(p->path, sizeof(p->path), oldp, newp)) {
        set_title(w, p->path);
        ui_invalidate_window(w);
    }
}

static Picture *
front_picture(UiWindow **w_out)
{
    UiState *ui;
    int front;

    front = ui_window_front();
    if (front < 0) {
        return NULL;
    }
    ui = ui_get();
    if (!ui->windows[front].in_use || ui->windows[front].kind != UI_WK_PICTURE) {
        return NULL;
    }
    if (w_out != NULL) {
        *w_out = &ui->windows[front];
    }
    return (Picture *)ui->windows[front].model;
}

int
picture_front_is(void)
{
    return front_picture(NULL) != NULL;
}

static void
picture_sync_palette(void)
{
    UiColorMode mode;
    Picture *p;
    int i;

    if (!ui_get_color_mode(&mode) || !mode.indexed || mode.colors != 256) {
        return;
    }
    p = front_picture(NULL);
    if (p == NULL || !p->palette || p->serial == 0 || g_ncells <= 0) {
        return;
    }
    if (p->serial == g_shown_serial) {
        return;
    }
    for (i = 0; i < g_ncells; i++) {
        if (i < p->ncolors) {
            ui_palette_set(g_cells[i], p->pal[i].r, p->pal[i].g, p->pal[i].b);
        } else {
            ui_palette_set(g_cells[i], 0, 0, 0);
        }
    }
    g_shown_serial = p->serial;
    invalidate_pictures();
}

int
picture_zoom_matches(int mode)
{
    Picture *p;

    p = front_picture(NULL);
    return p != NULL && p->zoom == mode;
}

static void
center_scroll(UiWindow *w)
{
    int cx, cy, cw, ch, maxx, maxy;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cy;
    maxx = w->content_w - cw;
    maxy = w->content_h - ch;
    if (maxx < 0) {
        maxx = 0;
    }
    if (maxy < 0) {
        maxy = 0;
    }
    w->scroll_x = maxx / 2;
    w->scroll_y = maxy / 2;
}

static int
upgrade_raster(Picture *old, int scale, Picture **out)
{
    const char *path = old->temp[0] ? old->temp : old->path;
    int mode = jpeg_screen_mode();

    if (g_jpeg_cache.owner == old && mode >= 0) {
        JpegCache cache = g_jpeg_cache;
        PlatMemOwner previous;
        int err;

        memset(&g_jpeg_cache, 0, sizeof(g_jpeg_cache));
        previous = APP_ALLOC_SELECT_OWNER();
        pic_fail_clear();
        picture_load_open(old->path);
        err = render_jpeg(old->path, &old->info, mode, cache.codec, cache.session,
                          scale, FINDER_FALSE, out);
        picture_load_close();
        APP_ALLOC_RESTORE_OWNER(previous);
        if (!err) {
            /* No new module was acquired for this output pass. */
            (*out)->codec_fmt = old->codec_fmt;
            old->codec_fmt = 0;
            return 0;
        }
        if (err != 3) return err;
        /* An unreadable backing file need not prevent a fresh decode. */
        plat_log("picture jpeg cache read failed, reopening source");
    }
    /* Restore an evicted JPEG session at preview size. */
    return load_picture_at(path, out, old->jpeg_cached ? old->jpeg_scale : scale);
}

/* Keep the document, spill and current pixels alive until the new raster
 * is complete. A failed allocation can still magnify the old raster. */
static int
jpeg_upgrade(UiWindow *w, int mode, int fullscreen)
{
    Picture *old = w->model, *fresh;
    int sw, sh, scale, err;

    if (!old || !old->jpeg_scale || old->jpeg_scale == 8) return 1;
    shown_size(old, &sw, &sh);
    scale = jpeg_scale_for(sw, sh, mode, fullscreen);
    if (scale <= old->jpeg_scale) return 1;
    /* The viewport is known only after layout and scroll clamping. */
    if (g_jpeg_cache.owner == old && g_jpeg_cache.codec->jpeg_region) return 1;
    ui_cursor_begin_wait();
    err = upgrade_raster(old, scale, &fresh);
    ui_cursor_end_wait();
    if (err == 2) {
        alert_line("There is not enough memory.", "Showing the enlarged preview.");
        return 1;
    }
    if (err) {
        alert_err(err);
        return 0;
    }
    if (fresh->info.width != old->info.width
        || fresh->info.height != old->info.height) {
        picture_free(fresh, 1);
        ui_error("The picture size has changed. Open the file again.");
        return 0;
    }
    bind_source(fresh, old->path, old->temp);
    fresh->doc = old->doc;
    old->doc = 0;
    old->temp[0] = 0;
    fresh->rot = old->rot;
    fresh->zoom = old->zoom;
    fresh->opened = old->opened;
    w->model = fresh;
    picture_free(old, 1);
    return 1;
}

int
picture_prepare_fullscreen(UiWindow *w)
{
    return jpeg_upgrade(w, PIC_ZOOM_FIT, 1);
}

void
picture_set_zoom(int mode)
{
    UiWindow *w;
    Picture *p;

    w = NULL;
    p = front_picture(&w);
    if (p == NULL || w == NULL) {
        plat_beep();
        return;
    }
    if (mode < PIC_ZOOM_HALF || mode > PIC_ZOOM_FIT) {
        return;
    }
    if (!jpeg_upgrade(w, mode, 0)) return;
    p = w->model;
    ui_window_end_fullscreen();
    p->zoom = mode;
    note_picture_aspect(w);
    if (mode == PIC_ZOOM_FILL) {
        /* The picture scales to cover the frame, so the screen is the limit. */
        w->max_w = 0;
        w->max_h = 0;
        if (!w->zoomed) {
            ui_window_zoom_toggle(w);
        } else {
            note_picture_limit(w);
        }
    } else {
        layout_picture_window(w);
    }
    apply_zoom(w);
    if (mode == PIC_ZOOM_FILL) {
        center_scroll(w);
    } else {
        w->scroll_x = 0;
        w->scroll_y = 0;
    }
    clamp_pic_scroll(w);
    ui_invalidate_window(w);
}

void
picture_rotate(int clockwise)
{
    UiWindow *w;
    Picture *p;
    int zoom;

    w = NULL;
    p = front_picture(&w);
    if (p == NULL || w == NULL || !picture_has_pixels(p) || p->w < 1 || p->h < 1) {
        plat_beep();
        return;
    }
    if (clockwise) {
        p->rot = (p->rot + 1) & 3;
    } else {
        p->rot = (p->rot + 3) & 3;
    }
    zoom = p->zoom;
    if (zoom != PIC_ZOOM_FILL && !w->zoomed) {
        layout_picture_window(w);
    } else {
        note_picture_limit(w);
    }
    apply_zoom(w);
    if (zoom == PIC_ZOOM_FILL) {
        center_scroll(w);
    } else {
        w->scroll_x = 0;
        w->scroll_y = 0;
    }
    clamp_pic_scroll(w);
    ui_invalidate_window(w);
}

static int
is_picture_file(const FolderRecord *e)
{
    if (e == NULL || (e->attr & FS_ATTR_DIR)) {
        return 0;
    }
    return fs_is_image_name(e->label);
}

/* Keep the scale. A maximized window stays maximized. Otherwise Fill
 * stays on the current frame and the other scales size the frame to
 * the new picture. */
static void
place_loaded(UiWindow *w, Picture *fresh, int zoom, unsigned opened)
{
    fresh->zoom = zoom;
    if (opened != 0) {
        fresh->opened = opened;
    }
    w->model = fresh;
    set_title(w, fresh->path);
    if (ui_get()->fullscreen != w && !jpeg_upgrade(w, zoom, 0)) {
        fresh->zoom = zoom = PIC_ZOOM_FIT;
    }
    if (zoom != PIC_ZOOM_FILL && !w->zoomed) {
        layout_picture_window(w);
    } else {
        note_picture_limit(w);
    }
    apply_zoom(w);
    if (zoom == PIC_ZOOM_FILL) {
        center_scroll(w);
    } else {
        w->scroll_x = 0;
        w->scroll_y = 0;
    }
    clamp_pic_scroll(w);
    ui_invalidate_window(w);
}

/* Drop the pixels before the next decode. The caller keeps the document
 * handle and the spill path; picture_free would release both. */
static void
release_previous(UiWindow *w, Picture *old)
{
    char path[UI_PATH_N];
    unsigned long bytes;

    if (w == NULL || old == NULL) {
        return;
    }
    bytes = pixel_bytes(old);
    copy_path(path, (int)sizeof(path), old->path);
    old->temp[0] = '\0';
    picture_free(old, 1);
    w->model = NULL;
    plat_log("picture release previous path=%s bytes=%lu used=%lukb", path, bytes,
             pic_log_used_kb());
}

/* 1 when the previous picture is showing again. */
/* Consumes olddoc: the restored picture keeps it, and a failed restore
 * releases it. */
static int
restore_previous(UiWindow *w, const char *oldpath, const char *oldtemp, uint32_t olddoc,
                 int zoom, unsigned born, int kept_rot)
{
    Picture *fresh;
    const char *from;
    int back;

    fresh = NULL;
    from = (oldtemp != NULL && oldtemp[0] != '\0') ? oldtemp : oldpath;
    if (from == NULL) {
        from = "";
    }
    plat_log("picture restore previous path=%s used=%lukb", from, pic_log_used_kb());
    back = 1;
    if (from[0] != '\0') {
        g_restoring = 1;
        back = load_picture(from, &fresh);
        g_restoring = 0;
    }
    if (back == 0 && fresh != NULL) {
        fresh->doc = olddoc;
        if (oldtemp != NULL && oldtemp[0] != '\0') {
            bind_source(fresh, oldpath, oldtemp);
        }
        fresh->rot = kept_rot;
        place_loaded(w, fresh, zoom, born);
        return 1;
    }
    if (ui_get()->fullscreen == w) {
        ui_window_end_fullscreen();
    }
    if (olddoc != 0) {
        finder_document_release(olddoc);
    } else if (oldtemp != NULL && oldtemp[0] != '\0') {
        discard_spill(oldtemp);
    }
    return 0;
}

/* 0 when the new picture is showing. 1-5 are picture errors.
 * 6 means the load was cancelled. A negative value is a zip errno.
 * The previous pixels are released before the next file is decoded.
 * A failed or cancelled load opens the previous file again. */
static int
swap_picture(UiWindow *w, const char *logical, int zoom, const char *oldpath)
{
    Picture *fresh;
    Picture *old;
    char spill[FS_PATH_N];
    char oldtemp[FS_PATH_N];
    char why[96];
    const char *load_from;
    const char *fail;
    uint32_t doc, olddoc;
    int err, prep, released, kept_rot, codec_fmt;
    unsigned born;

    fresh = NULL;
    spill[0] = '\0';
    oldtemp[0] = '\0';
    why[0] = '\0';
    doc = 0;
    olddoc = 0;
    released = 0;
    born = 0;
    kept_rot = 0;
    codec_fmt = 0;
    load_from = logical;
    old = (Picture *)w->model;
    if (old != NULL) {
        born = old->opened;
        kept_rot = old->rot;
        if (old->temp[0] != '\0') {
            strncpy(oldtemp, old->temp, sizeof(oldtemp) - 1);
            oldtemp[sizeof(oldtemp) - 1] = '\0';
        }
    }
    /* A failed snapshot leaves the picture that is already on screen. */
    prep = open_source(logical, 0, &doc, spill, (int)sizeof(spill));
    if (prep != 0) {
        return prep;
    }
    if (spill[0] != '\0') {
        load_from = spill;
    }
    if (old != NULL) {
        codec_fmt = old->codec_fmt;
        old->codec_fmt = 0;
        olddoc = old->doc;
        old->doc = 0;
        old->temp[0] = '\0';
        release_previous(w, old);
        released = 1;
        old = NULL;
    }
    err = load_picture(load_from, &fresh);
    if (err != 0 || fresh == NULL) {
        /* Restore loads another file and would replace this sentence. */
        fail = pic_fail_text();
        copy_path(why, (int)sizeof(why), fail);
        finder_document_release(doc);
        if (released) {
            (void)restore_previous(w, oldpath, oldtemp, olddoc, zoom, born, kept_rot);
        }
        pic_codec_release(codec_fmt);
        if (why[0] != '\0') {
            pic_fail_set(why);
        }
        return err != 0 ? err : 2;
    }
    if (spill[0] != '\0') {
        bind_source(fresh, logical, spill);
    }
    fresh->doc = doc;
    if (olddoc != 0) {
        finder_document_release(olddoc);
    }
    if (fresh->jpeg_scale && fresh->jpeg_scale < 8 && zoom == PIC_ZOOM_FULL) {
        zoom = PIC_ZOOM_FIT;
    }
    place_loaded(w, fresh, zoom, born);
    pic_codec_release(codec_fmt);
    return 0;
}

int
picture_replace_path(UiWindow *w, const char *logical)
{
    Picture *p;
    char oldpath[UI_PATH_N];
    int err;

    p = w->model;
    if (p == NULL) {
        return 0;
    }
    strcpy(oldpath, p->path);
    ui_cursor_begin_wait();
    err = swap_picture(w, logical, p->zoom, oldpath);
    ui_cursor_end_wait();
    if (err == 0 && w == g_slideshow_window && picture_slideshow_running()) {
        g_slideshow_deadline = (unsigned long)ui_now_ms() + g_slideshow_interval;
    }
    if (err < 0) {
        ui_error(fs_err_text(-err));
    } else if (err != 0) {
        alert_err(err);
    }
    return err == 0;
}

void
picture_step(int dir)
{
    UiWindow *w;
    Picture *p;
    FolderModel *m;
    char parent[FS_PATH_N];
    char base[UI_TITLE_N];
    char name[FS_NAME_N];
    char next[FS_PATH_N];
    int i, seen, cur, count, dest;

    if (dir < 0) {
        dir = -1;
    } else if (dir > 0) {
        dir = 1;
    } else {
        return;
    }
    w = NULL;
    p = front_picture(&w);
    if (p == NULL || w == NULL) {
        plat_beep();
        return;
    }
    if (app_connection_picture_step(w, p->path, dir)) return;
    if (fs_parent(p->path, parent, (int)sizeof(parent)) != 0) {
        plat_beep();
        return;
    }
    fs_basename(p->path, base, (int)sizeof(base));
    ui_cursor_begin_wait();
    m = fs_model_acquire(parent);
    if (m == NULL) {
        ui_cursor_end_wait();
        ui_error("Too many windows to open.");
        return;
    }
    seen = 0;
    cur = -1;
    for (i = 0; i < m->listing.n; i++) {
        if (!is_picture_file(&m->listing.ents[i])) {
            continue;
        }
        if (cur < 0 && plat_pathcasecmp(m->listing.ents[i].label, base) == 0) {
            cur = seen;
        }
        seen++;
    }
    count = seen;
    if (count < 2 || cur < 0) {
        fs_model_release(m);
        ui_cursor_end_wait();
        plat_beep();
        return;
    }
    dest = cur + dir;
    if (dest < 0) {
        dest = count - 1;
    } else if (dest >= count) {
        dest = 0;
    }
    seen = 0;
    name[0] = '\0';
    for (i = 0; i < m->listing.n; i++) {
        if (!is_picture_file(&m->listing.ents[i])) {
            continue;
        }
        if (seen == dest) {
            strncpy(name, m->listing.ents[i].label, sizeof(name) - 1);
            name[sizeof(name) - 1] = '\0';
            break;
        }
        seen++;
    }
    fs_model_release(m);
    ui_cursor_end_wait();
    if (name[0] == '\0' || fs_join(next, (int)sizeof(next), parent, name) != 0
        || plat_pathcasecmp(next, p->path) == 0) {
        plat_beep();
        return;
    }
    picture_replace_path(w, next);
}

void
picture_slideshow_set(int seconds)
{
    UiWindow *w;

    if (seconds == 0) {
        if (picture_slideshow_running()) {
            ui_cursor_fullscreen_idle(0);
        }
        g_slideshow_window = NULL;
        g_slideshow_interval = 0;
        app_module_cancel_id("PICTURE.APP", PIC_SLIDE_TOKEN);
        return;
    }
    w = NULL;
    if (front_picture(&w) == NULL) {
        return;
    }
    if (ui_get()->fullscreen != w) {
        ui_window_toggle_fullscreen(w);
    }
    if (ui_get()->fullscreen == w) {
        g_slideshow_window = w;
        g_slideshow_interval = (unsigned long)seconds * 1000UL;
        g_slideshow_deadline = (unsigned long)ui_now_ms() + g_slideshow_interval;
        ui_cursor_fullscreen_idle(5000);
        (void)app_module_schedule_id("PICTURE.APP", PIC_SLIDE_TOKEN,
                                     (uint32_t)g_slideshow_interval,
                                     DF_APP_WORK_NORMAL);
    }
}

int
picture_slideshow_running(void)
{
    return g_slideshow_window != NULL && ui_get()->fullscreen == g_slideshow_window
           && g_slideshow_window->model != NULL;
}

static int
slideshow_can_advance(void)
{
    UiState *ui;

    ui = ui_get();
    return picture_slideshow_running() && ui->menu_open < 0 && !ui->dialog_open
           && !ui->modal.open && !ui->progress_open && ui->tracking == UI_TRACK_NONE;
}

static void
picture_slideshow_tick(void)
{
    unsigned long due, started;
    int advanced;

    if (!picture_slideshow_running()) {
        g_slideshow_window = NULL;
        return;
    }
    due = g_slideshow_deadline;
    if (!slideshow_can_advance() || (long)((unsigned long)ui_now_ms() - due) < 0) {
        return;
    }
    started = plat_msec();
    plat_log("picture slideshow advance path=%s used=%lukb",
             ((Picture *)g_slideshow_window->model)->path, pic_log_used_kb());
    picture_step(1);
    /* A successful replacement gives the new image its full interval. */
    advanced = g_slideshow_deadline != due;
    if (!advanced) {
        picture_slideshow_set(0);
    }
    plat_log_step(started, "picture slideshow advance: result=%s used=%lukb",
                  advanced ? "ok" : "stopped", pic_log_used_kb());
}

void
picture_open_another(void)
{
    char dest[FS_PATH_N];

    if (!fileui_pick_file(dest, (int)sizeof(dest))) {
        return;
    }
    if (!fs_is_image_name(dest)) {
        ui_error("This file is not a picture of that type.");
        return;
    }
    picture_open_path(dest);
}

int
picture_cached_info(const char *logical, PicInfo *info)
{
    UiState *ui;
    Picture *p;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_PICTURE) {
            continue;
        }
        p = (Picture *)ui->windows[i].model;
        if (p != NULL && plat_pathcasecmp(p->path, logical) == 0) {
            *info = p->info;
            return 1;
        }
    }
    return 0;
}

void
picture_show_info(void)
{
    Picture *p;

    p = front_picture(NULL);
    if (p == NULL) {
        plat_beep();
        return;
    }
    app_info_show(p->path);
}

static int
picture_capture_session(const UiWindow *w, char *path, int capacity, char *state,
                        int state_n)
{
    int scale;

    if (!picture_window_state(w, path, capacity, &scale)) return 0;
    return snprintf(state, state_n, "1 %d", scale) < state_n;
}

static int
picture_can_restore_session(const char *path, const char *state)
{
    unsigned scale;

    (void)path;
    return finder_screen_bpp() >= 8 && app_module_parse_session_state(state, &scale, 1)
           && scale <= PIC_ZOOM_FIT;
}

static void
picture_restore_session(UiWindow *w, const char *state)
{
    unsigned scale;

    Picture *p = w->model;

    if (!p || !app_module_parse_session_state(state, &scale, 1)) return;
    if (!jpeg_upgrade(w, (int)scale, 0)) return;
    p = w->model;
    p->zoom = (int)scale;
    note_picture_limit(w);
    ui_window_clamp_frame(w);
    apply_zoom(w);
    clamp_pic_scroll(w);
    ui_invalidate_window(w);
}

#ifdef FINDER_APP_DXE
static const PictureProviderV1 picture_native = {
    picture_open_path, picture_replace_path, picture_window_state, picture_cached_info,
    picture_set_zoom};
#endif

static int32_t
picture_app_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    static const AppBoundHooks hooks = {picture_sync_palette, NULL,
                                        picture_slideshow_running};
    static const AppBoundDocuments documents = {
        picture_retarget_window, picture_capture_session, picture_can_restore_session,
        picture_restore_session};

    if (host == NULL || state == NULL || host->size < sizeof(*host)
        || host->subscribe_events == NULL) {
        return DF_APP_ERROR;
    }
    if (host->subscribe_events(app, DF_APP_EVENT_GROUP_DISPLAY) != DF_APP_OK) {
        return DF_APP_ERROR;
    }
    if (picture_register_menus() != 0
        || app_module_set_bound_close(NULL, picture_close) != 0
        || app_module_set_bound_hooks(&hooks) != 0
        || app_module_set_bound_documents(&documents) != 0)
        return DF_APP_ERROR;
#ifdef FINDER_APP_DXE
    if (app_module_set_native_interface("PictureProviderV1", &picture_native,
                                        sizeof(picture_native))
        != 0) {
        return DF_APP_ERROR;
    }
#endif
    APP_ALLOC_BIND(app);
    *state = NULL;
    return DF_APP_OK;
}

static int32_t
picture_app_open(void *state, const DfAppOpenRequest *request)
{
    char logical[FS_PATH_N];
    int opened;

    (void)state;
    if (request == NULL || request->size < sizeof(*request)) {
        return DF_APP_ERROR;
    }
    if (request->document == 0) {
        picture_open_another();
        return DF_APP_OK;
    }
    if (finder_document_logical_path(request->document, logical, sizeof(logical))
        != 0) {
        return DF_APP_ERROR;
    }
    opened = picture_open_document(logical, request->document);
    return opened >= 0 ? DF_APP_OK : DF_APP_ERROR;
}

static int32_t
picture_app_event(void *state, const DfAppEvent *ev)
{
    const DfAppDisplayEvent *display;

    (void)state;
    if (ev == NULL || ev->size < sizeof(*ev)) {
        return DF_APP_UNHANDLED;
    }
    if (ev->kind != DF_APP_EVENT_DISPLAY_WILL_CHANGE
        && ev->kind != DF_APP_EVENT_DISPLAY_DID_CHANGE) {
        return DF_APP_UNHANDLED;
    }
    if (ev->payload == NULL || ev->payload_size < sizeof(*display)) {
        return DF_APP_UNHANDLED;
    }
    display = (const DfAppDisplayEvent *)ev->payload;
    if (display->size < sizeof(*display)) {
        return DF_APP_UNHANDLED;
    }
    if (ev->kind == DF_APP_EVENT_DISPLAY_WILL_CHANGE) {
        picture_display_will();
    } else {
        picture_rebind();
    }
    return DF_APP_HANDLED;
}

static void
picture_app_loop(void *state, const DfAppWorkEvent *work)
{
    unsigned long now, due, delay;

    (void)state;
    if (work == NULL || work->size < sizeof(*work) || work->token != PIC_SLIDE_TOKEN) {
        return;
    }
    if (!picture_slideshow_running()) {
        g_slideshow_window = NULL;
        return;
    }
    now = (unsigned long)ui_now_ms();
    due = g_slideshow_deadline;
    if (!slideshow_can_advance() || (long)(now - due) < 0) {
        if ((long)(now - due) < 0) {
            delay = due - now;
        } else {
            delay = 200;
        }
        (void)app_module_schedule_id("PICTURE.APP", PIC_SLIDE_TOKEN, (uint32_t)delay,
                                     DF_APP_WORK_NORMAL);
        return;
    }
    picture_slideshow_tick();
    if (!picture_slideshow_running() || g_slideshow_deadline == due) {
        return;
    }
    now = (unsigned long)ui_now_ms();
    if ((long)(now - g_slideshow_deadline) < 0) {
        delay = g_slideshow_deadline - now;
    } else {
        delay = 0;
    }
    (void)app_module_schedule_id("PICTURE.APP", PIC_SLIDE_TOKEN, (uint32_t)delay,
                                 DF_APP_WORK_NORMAL);
}

static void
picture_app_closed(void *state, DfAppWindow window, uint32_t reason)
{
    (void)state;
    (void)window;
    (void)reason;
}

/* Window teardown has released the pictures before the image is unloaded. */
static void
picture_app_shutdown(void *state)
{
    (void)state;
    picture_load_close();
    ui_palette_release(g_cells, g_ncells);
    g_ncells = 0;
    g_shown_serial = 0;
    g_slideshow_window = NULL;
    g_slideshow_interval = 0;
    g_slideshow_deadline = 0;
    free(g_row);
    g_row = NULL;
    g_row_n = 0;
    APP_ALLOC_BIND(0);
}

#ifdef FINDER_APP_DXE
const DfAppApiV1 finder_app_v1 =
#else
const DfAppApiV1 picture_app_v1 =
#endif
    {sizeof(DfAppApiV1),
     DF_APP_ABI_MAJOR,
     DF_APP_ABI_MINOR,
     picture_app_init,
     picture_app_open,
     picture_app_event,
     NULL,
     picture_app_loop,
     NULL,
     picture_app_closed,
     picture_app_shutdown};
