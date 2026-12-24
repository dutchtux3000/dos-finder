#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "apps/help/topics.h"
#include "apps/kyushiki/internal.h"
#include "apps/kyushiki/kyu_http.h"
#include "apps/kyushiki/kyu_pic.h"
#include "apps/kyushiki/kyu_proto.h"
#include "apps/picture/piccodec.h"
#include "fileui/fileui.h"
#include "fs/fs.h"
#include "host/app_alloc.h"
#include "host/app_module.h"
#include "host/app_storage.h"
#include "host/menuutil.h"
#include "net/curl_use.h"
#include "net/ftp.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "res/resources.h"
#include "finder_app.h"
#include "shell/app.h"
#include "shell/types.h"
#include "shell/window.h"
#include "ui/damage.h"
#include "ui/finderui.h"
#include "ui/ui_metrics.h"

APP_ALLOC_DEFINE_OWNER()

enum {
    BTN_BODY = 0,
    BTN_BACK,
    BTN_STOP,
    BTN_RELOAD,
    BTN_REFRESH,
    BTN_ADDR,
    BTN_GO,
    BTN_KB,
    BTN_COUNT
};

enum { IMG_NONE = 0, IMG_INDEX, IMG_ABM, IMG_MAPPED, IMG_MONO };

_Static_assert(sizeof(UiColor) == 4, "Mapped pixels reuse the RGBA buffer");

enum { FORM_SETTINGS = 0, FORM_STATS = 1 };

enum { STATUS_DEFER = 0, STATUS_NOW = 1, STATUS_PACE = 2 };

enum {
    FORM_HOST = 0,
    FORM_DOWN,
    FORM_REFRESH,
    FORM_BROWSE,
    FORM_OK,
    FORM_CANCEL,
    FORM_COUNT
};

#define KYU_ID "KYUSHIKI.APP"
#define KYU_WORK (DF_APP_WORK_NORMAL | DF_APP_WORK_MODAL | DF_APP_WORK_SCREENSAVER)
#define TOK_SLICE 1u
#define TOK_TYPE 2u
#define TOK_SIZE 3u
#define CONTROL_H 12
#define TOOL_Y 3
/* Shared left edge. Labels are PC8x14, the Finder Settings face.
 * "After typing" is the longest, 8 px per character. */
#define FORM_PAD 8
#define FORM_LABEL_W (12 * 8)

typedef struct Btn {
    int x, y, w, h;
} Btn;

typedef struct Kyu Kyu;

typedef struct KyuForm {
    Kyu *owner;
    int which;
    int focus;
    int pressed;
    int inside;
    char host[KYU_HOST_N];
    char download[KYU_HOST_N];
    char refresh[8];
    UiTextField host_f, down_f, ref_f;
} KyuForm;

struct Kyu {
    UiWindow *win;
    UiWindow *settings;
    UiWindow *stats_win;
    KyuSettings set;
    KyuPage page;
    KyuStats stats;
    char address[UI_FIELD_N];
    char nav[KYU_URL_N];
    UiTextField field;
    int focus;
    int pressed;
    int inside;
    int busy;
    /* Stays set between the page and its picture so the cursor does not flash. */
    int loading;
    int stop_req;
    int loaded;
    int sent_w, sent_h;
    int pend_w, pend_h, pend_y;
    int slice_y;
    int want_slice;
    int want_resize;
    int stb_held;
    int img_kind;
    int img_w, img_h;
    KyuPic pic;
    UiColor *pixels;
    UiColor *palette;
    unsigned char held_colors[256];
    int dither;
    unsigned char *mono;
    char password[64];
    int password_n;
    /* Characters shown since the page last changed, and the part not sent yet. */
    char keys_echo[KYU_KEYS_N + 1];
    char keys_pending[KYU_KEYS_N + 1];
    int keys_defer;
    int keys_return;
    uint32_t typing_until;
    unsigned typing_seconds;
    /* Key posts must not replace the Downloading line. */
    int keys_quiet;
    char notice[80];
    char bar[80];
    unsigned long bar_ms;
    int bar_dirty;
    int sub_item;
};

static UiWindow *g_win;
static const CurlApi *g_curl;
static int g_curl_held;
static UiColor g_row[4096];

static const int g_bayer[4][4] = {
    {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

static const char *const g_type_menu[KYU_TYPE_COUNT] = {"AB8", "ABM", "ABM3",
                                                        "GIF", "PNG", "JPEG"};

static const char *const g_color_menu[KYU_COLOR_COUNT] = {"2p",  "2d",   "2n",  "16d",
                                                          "16n", "216n", "256d"};

static const char *const g_zoom_menu[KYU_ZOOM_COUNT] = {"0.7", "0.8", "0.9", "1.0",
                                                        "1.1", "1.2", "1.3"};

static const char *const g_keys[] = {"host", "download", "type",    "colors",
                                     "zoom", "quality",  "refresh", NULL};

static void page_action(UiWindow *w, int action, const char *url, const char *fn);
static void after_request(UiWindow *w);
static void send_pending(UiWindow *w);
static void send_return(UiWindow *w);
static void typing_due(UiWindow *w, uint32_t now);
static int queue_typing(Kyu *k, const UiInputEvent *ev);
static void form_dispose(UiWindow *w);
static void open_settings(Kyu *k);
static void open_stats(Kyu *k);
static void free_image(Kyu *k);
static void speed_test(Kyu *k, int setup);

static Kyu *
model_of(UiWindow *w)
{
    if (w == NULL || !w->in_use || w->model == NULL) {
        return NULL;
    }
    return (Kyu *)w->model;
}

static UiWindow *
front_page(void)
{
    UiState *ui;
    UiWindow *active;
    Kyu *k;

    ui = ui_get();
    if (ui->active_win < 0 || ui->active_win >= UI_MAX_WINDOWS) {
        return NULL;
    }
    active = &ui->windows[ui->active_win];
    if (!active->in_use || active->draw_content == NULL) {
        return NULL;
    }
    if (active == g_win) {
        return active;
    }
    /* Statistics keeps the page menu. Commands still apply to the page. */
    k = model_of(g_win);
    if (k != NULL && active == k->stats_win) {
        return g_win;
    }
    return NULL;
}

static int
slot_of(const UiWindow *w)
{
    return (int)(w - ui_get()->windows);
}

static void
copy_cap(char *dst, int n, const char *src)
{
    int i;

    if (dst == NULL || n < 1) {
        return;
    }
    if (src == NULL) {
        src = "";
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static int
body_size(UiWindow *w, int *bw, int *bh)
{
    int x, y;

    ui_window_scroll_rect(w, &x, &y, bw, bh);
    if (*bw < 1) {
        *bw = 1;
    }
    if (*bh < 1) {
        *bh = 1;
    }
    return 0;
}

static int
keys_enabled(const Kyu *k)
{
    return k != NULL && kyu_keys_allowed(k->page.kb);
}

static int
keys_send_enabled(const Kyu *k)
{
    return keys_enabled(k) && !k->busy && k->set.host[0] != '\0';
}

static int
refresh_enabled(const Kyu *k)
{
    return k->loaded && !k->busy && k->set.host[0] != '\0'
           && (k->page.landed[0] != '\0' || k->nav[0] != '\0');
}

static int
button_enabled(const Kyu *k, int part)
{
    if (part == BTN_KB) return keys_enabled(k);
    if (part == BTN_REFRESH) return refresh_enabled(k);
    return FINDER_TRUE;
}

static void
layout(UiWindow *w, Btn *b)
{
    int x, y, width, height, cursor, gap;

    ui_window_content_rect(w, &x, &y, &width, &height);
    gap = 4;
    cursor = x + gap;
    y += TOOL_Y;
    b[BTN_BACK] = (Btn){cursor, y, 36, CONTROL_H};
    cursor += 36 + gap;
    b[BTN_STOP] = (Btn){cursor, y, 36, CONTROL_H};
    cursor += 36 + gap;
    b[BTN_RELOAD] = (Btn){cursor, y, 48, CONTROL_H};
    cursor += 48 + gap;
    b[BTN_REFRESH] = (Btn){cursor, y, 52, CONTROL_H};
    cursor += 52 + gap;
    b[BTN_KB] = (Btn){x + width - gap - 28, y, 28, CONTROL_H};
    b[BTN_GO] = (Btn){b[BTN_KB].x - gap - 28, y, 28, CONTROL_H};
    b[BTN_ADDR] = (Btn){cursor, y, b[BTN_GO].x - gap - cursor, CONTROL_H};
    if (b[BTN_ADDR].w < 20) {
        b[BTN_ADDR].w = 20;
    }
    b[BTN_BODY] = (Btn){0, 0, 0, 0};
}

static int
hit_button(UiWindow *w, int mx, int my)
{
    Btn b[BTN_COUNT];
    int i;

    layout(w, b);
    for (i = BTN_BACK; i < BTN_COUNT; i++) {
        if (ui_in_rect(mx, my, b[i].x, b[i].y, b[i].w, b[i].h)) {
            return i;
        }
    }
    return BTN_BODY;
}

static void
set_focus(Kyu *k, int part)
{
    k->focus = part;
    k->field.focused = part == BTN_ADDR;
}

static void
measure(UiWindow *w)
{
    Kyu *k;
    int bw, bh, max_y;

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    body_size(w, &bw, &bh);
    w->content_w = bw;
    w->scroll_vertical_only = 1;
    if (k->loaded && k->page.total_h > bh) {
        w->content_h = k->page.total_h;
    } else {
        w->content_h = bh;
    }
    max_y = w->content_h - bh;
    if (max_y < 0) {
        max_y = 0;
    }
    if (w->scroll_y < 0) {
        w->scroll_y = 0;
    }
    if (w->scroll_y > max_y) {
        w->scroll_y = max_y;
    }
}

/* Thumb drags and resizes stay tracked until mouse-up. Arrow and key
 * repeats are shorter than the settle delay, so those wait as well. */
static int
view_held(const UiWindow *w)
{
    UiState *ui;

    ui = ui_get();
    if (ui->track_win == slot_of(w)
        && (ui->tracking == UI_TRACK_GROW || ui->tracking == UI_TRACK_SCROLL_V
            || ui->tracking == UI_TRACK_SCROLL_H)) {
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

static void
arm_view(Kyu *k, int token, int delay, int bw, int bh, int y)
{
    if (token == TOK_SIZE) {
        k->pend_w = bw;
        k->pend_h = bh;
        app_module_cancel_id(KYU_ID, TOK_SLICE);
    } else {
        k->pend_y = y;
        app_module_cancel_id(KYU_ID, TOK_SIZE);
    }
    app_module_schedule_id(KYU_ID, (uint32_t)token, (uint32_t)delay, KYU_WORK);
}

static void
consider_work(UiWindow *w)
{
    Kyu *k;
    int bw, bh, held, size_changed, scroll_changed, kind;

    k = model_of(w);
    if (k == NULL || !k->loaded) {
        return;
    }
    body_size(w, &bw, &bh);
    held = view_held(w);
    size_changed = bw != k->sent_w || bh != k->sent_h;
    scroll_changed = w->scroll_y != k->slice_y;
    kind = kyu_plan_view(held, k->busy, size_changed, scroll_changed);
    if (kind == KYU_VIEW_IDLE) {
        if (k->busy && size_changed) {
            k->want_resize = FINDER_TRUE;
        } else if (k->busy && scroll_changed) {
            k->want_slice = FINDER_TRUE;
        } else if (!k->busy && k->pend_y != k->slice_y) {
            k->pend_y = k->slice_y;
            app_module_cancel_id(KYU_ID, TOK_SLICE);
        }
        return;
    }
    if (kind == KYU_VIEW_PARK) {
        /* The release paints the final size or row. Drop a request armed mid-drag. */
        if (size_changed) {
            arm_view(k, TOK_SIZE, (int)kyu_view_delay(kind), -1, -1, 0);
        } else {
            arm_view(k, TOK_SLICE, (int)kyu_view_delay(kind), 0, 0, -1);
        }
        return;
    }
    if (kind == KYU_VIEW_RECAPTURE) {
        if (bw != k->pend_w || bh != k->pend_h) {
            arm_view(k, TOK_SIZE, (int)kyu_view_delay(kind), bw, bh, 0);
        }
        return;
    }
    if (w->scroll_y != k->pend_y) {
        arm_view(k, TOK_SLICE, (int)kyu_view_delay(kind), 0, 0, w->scroll_y);
    }
}

static void
free_image(Kyu *k)
{
    unsigned i;

    for (i = 0; i < sizeof(k->held_colors); i++) {
        if (k->held_colors[i]) {
            ui_color_release(i);
        }
    }
    memset(k->held_colors, 0, sizeof(k->held_colors));
    kyu_pic_free(&k->pic);
    pic_block_free(k->pixels);
    free(k->palette);
    pic_block_free(k->mono);
    k->pixels = NULL;
    k->palette = NULL;
    k->mono = NULL;
    k->img_kind = IMG_NONE;
    k->img_w = 0;
    k->img_h = 0;
}

static void
clear_password(Kyu *k)
{
    k->password[0] = '\0';
    k->password_n = 0;
}

static int
curl_hold(void)
{
    int err;

    if (g_curl_held) {
        return 0;
    }
    err = finder_curl_acquire(&g_curl);
    if (err != 0) {
        plat_log("kyu curl acquire error=%d (%s)", err, ftp_error(err));
        return err;
    }
    g_curl_held = FINDER_TRUE;
    return 0;
}

static void
curl_drop(void)
{
    if (!g_curl_held) {
        return;
    }
    finder_curl_release();
    g_curl = NULL;
    g_curl_held = FINDER_FALSE;
}

static void
pointer_refresh(void)
{
    UiState *ui;

    ui = ui_get();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
}

static void
pointer_at(int x, int y)
{
    UiState *ui;

    ui = ui_get();
    ui->mouse_x = x;
    ui->mouse_y = y;
    ui_cursor_update(x, y);
}

static void
footer_rect(UiWindow *w, int *x, int *y, int *bw, int *bh)
{
    int cx, cy, cw, ch, sx, sy, sw, sh;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
    (void)cw;
    *x = sx;
    *y = sy + sh;
    *bw = sw;
    *bh = (cy + ch) - *y;
    if (*bh < 0) {
        *bh = 0;
    }
}

static void
invalidate_footer(Kyu *k)
{
    int x, y, bw, bh;

    footer_rect(k->win, &x, &y, &bw, &bh);
    if (bw > 0 && bh > 0) {
        ui_invalidate(x, y, bw, bh);
    }
}

static void
cancel_typing(Kyu *k)
{
    app_module_cancel_id(KYU_ID, TOK_TYPE);
    if (k->typing_seconds != 0) {
        k->typing_seconds = 0;
        invalidate_footer(k);
    }
}

static void
status_set(Kyu *k, int phase, const char *detail, int mode)
{
    char next[80];
    unsigned long ms;
    int x, y, bw, bh;

    kyu_status_text(phase, detail, next, (int)sizeof(next));
    if (strcmp(k->bar, next) != 0) {
        copy_cap(k->bar, (int)sizeof(k->bar), next);
        k->bar_dirty = FINDER_TRUE;
    }
    if (!k->bar_dirty || k->win == NULL || !k->win->in_use) {
        return;
    }
    if (mode == STATUS_PACE) {
        ms = plat_msec();
        if (k->bar_ms != 0 && ms - k->bar_ms < 500ul) {
            return;
        }
    }
    footer_rect(k->win, &x, &y, &bw, &bh);
    if (bw < 1 || bh < 1) {
        return;
    }
    ui_invalidate(x, y, bw, bh);
    k->bar_dirty = FINDER_FALSE;
    if (mode == STATUS_DEFER) {
        return;
    }
    ms = plat_msec();
    k->bar_ms = ms == 0 ? 1 : ms;
    ui_frame();
}

static void
load_begin(Kyu *k)
{
    k->busy = FINDER_TRUE;
    if (k->loading) {
        return;
    }
    k->loading = FINDER_TRUE;
    status_set(k, KYU_BAR_DOWNLOADING, NULL, STATUS_NOW);
    pointer_refresh();
}

/* The picture request follows at once. Leave the progress cursor drawn. */
static void
load_gap(Kyu *k)
{
    k->busy = FINDER_FALSE;
}

static void
load_end(Kyu *k)
{
    int was;

    was = k->loading;
    k->busy = FINDER_FALSE;
    k->loading = FINDER_FALSE;
    if (was) {
        pointer_refresh();
    }
}

static int
pump(void *ctx, long dl_now, long dl_total)
{
    Kyu *k;
    UiInputEvent ev;
    Btn b[BTN_COUNT];
    char detail[80];

    k = (Kyu *)ctx;
    if (!k->keys_quiet) {
        kyu_download_meter(dl_now, dl_total, detail, (int)sizeof(detail), NULL, NULL);
        status_set(k, KYU_BAR_DOWNLOADING, detail, STATUS_PACE);
    }
    ui_idle_tick();
    if (k->stop_req) {
        return 1;
    }
    while (ui_poll_input(&ev)) {
        if (ev.type == UI_INPUT_BUTTON || ev.type == UI_INPUT_MOTION) {
            pointer_at((int)ev.x, (int)ev.y);
        }
        if (ev.type == UI_INPUT_KEY && (ev.key == UI_KEY_ESCAPE || ev.key == 27)) {
            k->stop_req = FINDER_TRUE;
            return 1;
        }
        if (ev.type == UI_INPUT_KEY && queue_typing(k, &ev)) {
            k->keys_defer = FINDER_TRUE;
            invalidate_footer(k);
            continue;
        }
        if (ev.type == UI_INPUT_BUTTON && ev.button == UI_BUTTON_LEFT_DOWN
            && k->win != NULL) {
            layout(k->win, b);
            if (ui_in_rect(ev.x, ev.y, b[BTN_STOP].x, b[BTN_STOP].y, b[BTN_STOP].w,
                           b[BTN_STOP].h)) {
                k->stop_req = FINDER_TRUE;
                return 1;
            }
        }
    }
    return k->stop_req ? 1 : 0;
}

static void
log_memory(const char *stage)
{
    unsigned long used;
    int saved_errno;

    if (!plat_log_active()) return;
    saved_errno = errno;
    plat_mem_info(NULL, &used);
    plat_log("kyu memory %s: used_kib=%lu direct_bytes=%llu app_bytes=%lu", stage, used,
             plat_block_direct_bytes(), plat_mem_owner_bytes(kyushiki_alloc_owner()));
    errno = saved_errno;
}

static void
release_response(KyuHttpResult *result)
{
    kyu_http_result_free(result);
    log_memory("response released");
}

static int
exchange_pump(Kyu *k, const char *url, const char *post, const char *accept,
              KyuHttpPump fn, KyuHttpResult *out)
{
    int err;

    log_memory("before request");
    err = curl_hold();
    if (err != 0) {
        return -1;
    }
    k->stop_req = FINDER_FALSE;
    err = kyu_http_exchange(g_curl, url, post, accept, fn, k, finder_curl_set_ca, out);
    log_memory("response received");
    return err;
}

static int
exchange(Kyu *k, const char *url, const char *post, const char *accept,
         KyuHttpResult *out)
{
    return exchange_pump(k, url, post, accept, pump, out);
}

static int
save_settings(Kyu *k)
{
    AppStorage store;
    char buf[KYU_HOST_N];
    unsigned long started;
    int i;

    memset(&store, 0, sizeof(store));
    started = plat_msec();
    for (i = 0; g_keys[i] != NULL; i++) {
        if (kyu_setting_format(&k->set, g_keys[i], buf, (int)sizeof(buf)) != 0
            || app_storage_set(&store, KYU_ID, g_keys[i], buf) != 0) {
            app_storage_dispose(&store);
            memset(&store, 0, sizeof(store));
            plat_log_step(started, "kyu settings error=1");
            ui_error("Cannot save Kyushiki settings.");
            return -1;
        }
    }
    if (app_storage_commit(&store, KYU_ID) != 0) {
        app_storage_dispose(&store);
        memset(&store, 0, sizeof(store));
        plat_log_step(started, "kyu settings error=1");
        ui_error("Cannot save Kyushiki settings.");
        return -1;
    }
    app_storage_dispose(&store);
    plat_log_step(started, "kyu settings error=0");
    return 0;
}

static void
load_settings(Kyu *k)
{
    AppStorage store;
    UiColorMode mode;
    char buf[KYU_HOST_N];
    int i, found;

    ui_get_color_mode(&mode);
    kyu_settings_defaults(&k->set, mode.colors);
    memset(&store, 0, sizeof(store));
    for (i = 0; g_keys[i] != NULL; i++) {
        found = app_storage_get(&store, KYU_ID, g_keys[i], buf, sizeof(buf));
        if (found == 1) {
            kyu_settings_apply_line(&k->set, g_keys[i], buf);
        }
    }
    app_storage_dispose(&store);
}

static void
note_stats_image(Kyu *k, const char *format, long bytes)
{
    copy_cap(k->stats.format, KYU_STAT_N, format);
    k->stats.image_bytes = bytes;
    copy_cap(k->stats.image, KYU_URL_N, k->page.img);
    if (k->stats_win != NULL && k->stats_win->in_use) {
        ui_invalidate_window(k->stats_win);
    }
}

static int
clamp8(int v)
{
    if (v < 0) {
        return 0;
    }
    if (v > 255) {
        return 255;
    }
    return v;
}

static UiColor
map_color(Kyu *k, const unsigned char *rgb, int x, int y, int indexed)
{
    UiColor color;
    int t;

    t = k->dither ? (g_bayer[y & 3][x & 3] - 8) * 8 : 0;
    if (!ui_color_acquire(clamp8(rgb[0] + t), clamp8(rgb[1] + t), clamp8(rgb[2] + t),
                          &color)) {
        return ui_hw_black();
    }
    if (indexed && color < sizeof(k->held_colors)) {
        /* Keep one palette reference per cell for this slice. */
        if (k->held_colors[color]) {
            ui_color_release(color);
        } else {
            k->held_colors[color] = 1;
        }
    }
    return color;
}

static void
map_view(Kyu *k, unsigned char *rgba, int w, int h, int indexed)
{
    uint32_t previous[16], rgb;
    UiColor mapped[16];
    int x, y, phase;

    /* Flat regions of a page repeat the same RGB value at each dither position. */
    memset(previous, 0xff, sizeof(previous));
    pic_over_white(rgba, w, h);
    k->pixels = (UiColor *)rgba;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            long at;
            const unsigned char *p;

            at = (long)y * w + x;
            p = rgba + 4 * at;
            phase = k->dither ? 4 * (y & 3) + (x & 3) : 0;
            rgb = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
            if (previous[phase] != rgb) {
                previous[phase] = rgb;
                mapped[phase] = map_color(k, p, x, y, indexed);
            }
            k->pixels[at] = mapped[phase];
        }
    }
}

static void
draw_image(UiWindow *w)
{
    Kyu *k;
    UiColor black, white;
    int sx, sy, sw, sh, y, x, bpl, offset, y0, y1, x0, x1, cx1, cy1, cx2, cy2;

    k = model_of(w);
    ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
    if (sw < 1 || sh < 1) {
        return;
    }
    ui_fill_rect(sx, sy, sx + sw - 1, sy + sh - 1, ui_hw_white());
    black = ui_color_black();
    white = ui_color_white();
    offset = 0;
    if (ui_live_scroll() && k->slice_y >= 0) {
        offset = w->scroll_y - k->slice_y;
    }
    /* The window compositor clips to both the dirty region and the viewport. */
    ui_clip_get(&cx1, &cy1, &cx2, &cy2);
    if (ui_clip_span(sx, 0, k->img_w, cx1, cx2, &x0, &x1)
        && ui_clip_span(sy - offset, 0, k->img_h, cy1, cy2, &y0, &y1)) {
        bpl = (k->img_w + 7) / 8;
        for (y = y0; y < y1; y++) {
            const UiColor *row;
            long start;

            start = (long)y * k->img_w;
            row = g_row;
            if (k->img_kind == IMG_MAPPED) {
                row = k->pixels + start + x0;
            } else {
                for (x = x0; x < x1; x++) {
                    if (k->img_kind == IMG_ABM) {
                        int bit;

                        bit = k->pic.pix[(long)y * bpl + (x >> 3)] & (0x80 >> (x & 7));
                        g_row[x - x0] = bit ? black : white;
                    } else if (k->img_kind == IMG_MONO) {
                        long at;

                        at = start + x;
                        g_row[x - x0] =
                            (k->mono[at >> 3] & (0x80 >> (at & 7))) ? white : black;
                    } else {
                        int index, phase;

                        index = k->pic.pix[start + x];
                        phase = k->dither ? 4 * (y & 3) + (x & 3) : 0;
                        g_row[x - x0] = index < k->pic.colors
                                            ? k->palette[phase * k->pic.colors + index]
                                            : black;
                    }
                }
            }
            ui_draw_scanline(sx + x0, sy + y - offset, row, x1 - x0);
        }
    }
    if (k->notice[0] != '\0') {
        ui_text_face(UI_FONT_PC6X8, sx + 4, sy + 4, k->notice, black, white);
    }
    if (k->password_n > 0) {
        ui_text_face(UI_FONT_PC6X8, sx + 4, sy + sh - 10, k->password, black, white);
    }
}

static void
draw_header(UiWindow *w)
{
    Kyu *k;
    Btn b[BTN_COUNT];
    static const char *labels[] = {"",        "Back", "Stop", "Reload",
                                   "Refresh", "",     "Go",   "KB"};
    int i;

    k = model_of(w);
    layout(w, b);
    for (i = BTN_BACK; i < BTN_COUNT; i++) {
        int enabled, pressed;

        enabled = button_enabled(k, i);
        if (i == BTN_ADDR) {
            ui_field_draw(b[i].x, b[i].y, b[i].w, b[i].h, k->address, &k->field);
        } else {
            pressed = k->pressed == i && k->inside;
            if (!enabled) {
                ui_draw_button_face_disabled(b[i].x, b[i].y, b[i].w, b[i].h, labels[i],
                                             UI_FONT_PC6X8);
            } else {
                ui_draw_button_face(b[i].x, b[i].y, b[i].w, b[i].h, labels[i], pressed,
                                    0, UI_FONT_PC6X8);
            }
        }
        if (k->focus == i && enabled) {
            ui_draw_focus_outline(b[i].x, b[i].y, b[i].w, b[i].h, 2);
        }
    }
}

static void
draw_status(UiWindow *w)
{
    Kyu *k;
    char right[KYU_KEYS_N + 24], countdown[16];
    int x, y, bw, bh, ty, left_w, right_w, max_w, suffix_n, text_n;

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    footer_rect(w, &x, &y, &bw, &bh);
    if (bw < 2 || bh < 2) {
        return;
    }
    ty = y + (bh - 8) / 2;
    left_w = 0;
    if (k->bar[0] != '\0') {
        ui_text_face(UI_FONT_PC6X8, x + 4, ty, k->bar, ui_color_black(),
                     ui_color_white());
        left_w = ui_text_measure(UI_FONT_PC6X8, k->bar, (int)strlen(k->bar));
    }
    if (!kyu_keys_allowed(k->page.kb)) {
        return;
    }
    max_w = bw - 8 - left_w - (left_w > 0 ? 8 : 0);
    countdown[0] = '\0';
    if (k->typing_seconds != 0 && k->keys_pending[0] != '\0') {
        snprintf(countdown, sizeof(countdown), " (%us)", k->typing_seconds);
    }
    suffix_n = (int)strlen(countdown);
    kyu_keys_status(k->keys_echo, max_w / 6 - suffix_n, right,
                    (int)sizeof(right) - suffix_n);
    if (right[0] == '\0' && suffix_n > 0) {
        strcpy(right, "Keyboard:");
    }
    if (right[0] == '\0') {
        return;
    }
    text_n = (int)strlen(right);
    right_w = (text_n + suffix_n) * 6;
    if (right_w > max_w) {
        return;
    }
    memcpy(right + text_n, countdown, (size_t)suffix_n + 1);
    ui_text_face(UI_FONT_PC6X8, x + bw - 4 - right_w, ty, right, ui_color_black(),
                 ui_color_white());
}

static void
draw_content(UiWindow *w)
{
    measure(w);
    draw_image(w);
    consider_work(w);
}

static void
download_end(int *open)
{
    if (open == NULL || !*open) {
        return;
    }
    *open = 0;
    ui_progress_end();
}

static int
download_show(Kyu *k, long now, long total, int cancelable)
{
    char detail[80];
    unsigned long done, bar;

    kyu_download_meter(now, total, detail, (int)sizeof(detail), &done, &bar);
    return ui_progress_message(k, "Downloading", detail, done, bar, cancelable);
}

static int
download_pump(void *ctx, long dl_now, long dl_total)
{
    Kyu *k;
    char detail[80];

    k = (Kyu *)ctx;
    kyu_download_meter(dl_now, dl_total, detail, (int)sizeof(detail), NULL, NULL);
    status_set(k, KYU_BAR_DOWNLOADING, detail, STATUS_DEFER);
    if (!download_show(k, dl_now, dl_total, 1)) {
        return k->stop_req ? 1 : 0;
    }
    if (ui_get()->progress.cancelled) {
        k->stop_req = FINDER_TRUE;
        return 1;
    }
    return k->stop_req ? 1 : 0;
}

static int
download_location(Kyu *k, const char *location)
{
    char url[KYU_URL_N], name[FS_NAME_N], written[FS_PATH_N];
    KyuHttpResult result;
    unsigned long started;
    int rc, choice, progress;

    if (location == NULL || strstr(location, "/dl/") == NULL) {
        return FINDER_FALSE;
    }
    choice = ui_confirm("Download this file?", "Cancel", "Download");
    if (choice != 2) {
        copy_cap(k->stats.status, KYU_STAT_N, "Cancelled");
        status_set(k, KYU_BAR_CANCELLED, NULL, STATUS_DEFER);
        return FINDER_TRUE;
    }
    if (kyu_resolve(k->set.host, location, url, (int)sizeof(url)) != 0) {
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        ui_error("Cannot save the download.");
        return FINDER_TRUE;
    }
    progress = download_show(k, 0, 0, 1);
    if (progress && ui_get()->progress.cancelled) {
        copy_cap(k->stats.status, KYU_STAT_N, "Cancelled");
        status_set(k, KYU_BAR_CANCELLED, NULL, STATUS_DEFER);
        download_end(&progress);
        return FINDER_TRUE;
    }
    memset(&result, 0, sizeof(result));
    started = plat_msec();
    plat_log("kyu download begin host=%s", k->stats.host);
    rc = exchange_pump(k, url, NULL, NULL, download_pump, &result);
    plat_log_step(started, "kyu download status=%ld bytes=%ld stopped=%d", result.code,
                  result.body_n, result.stopped);
    if (rc == 1 || result.stopped) {
        release_response(&result);
        copy_cap(k->stats.status, KYU_STAT_N, "Stopped");
        status_set(k, KYU_BAR_STOPPED, NULL, STATUS_DEFER);
        download_end(&progress);
        return FINDER_TRUE;
    }
    if (rc != 0 || result.body == NULL) {
        release_response(&result);
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        download_end(&progress);
        ui_error("Cannot save the download.");
        return FINDER_TRUE;
    }
    if (progress) {
        ui_progress_message(k, "Downloading", "Saving", 1, 1, 0);
    }
    kyu_disposition_name(result.disposition, name, (int)sizeof(name));
    rc = kyu_save_download((const unsigned char *)result.body, result.body_n,
                           k->set.download, name, written, (int)sizeof(written));
    release_response(&result);
    if (rc != 0) {
        copy_cap(k->stats.status, KYU_STAT_N, "Failed");
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        download_end(&progress);
        ui_error("Cannot save the download.");
        return FINDER_TRUE;
    }
    copy_cap(k->stats.status, KYU_STAT_N, "Download");
    status_set(k, KYU_BAR_DONE, NULL, STATUS_DEFER);
    download_end(&progress);
    return FINDER_TRUE;
}

static int
decode_view(const unsigned char *data, long n, int fmt, int *w, int *h,
            unsigned char **rgba, unsigned char **mono)
{
    PlatMemOwner previous;
    int rc;

    *rgba = NULL;
    *mono = NULL;
    previous = APP_ALLOC_SELECT_OWNER();
    rc = pic_decode_view(data, n, fmt, w, h, rgba, mono);
    APP_ALLOC_RESTORE_OWNER(previous);
    if (rc != 0 || (*rgba == NULL && *mono == NULL) || *w < 1 || *h < 1 || *w > 4096
        || *h > 8192) {
        pic_rgba_free(*rgba);
        pic_block_free(*mono);
        return -1;
    }
    return 0;
}

static int
take_view(Kyu *k, const unsigned char *data, long n, int fmt)
{
    const PicCodec *codec;
    UiColorMode mode;
    unsigned char *rgba, *mono;
    int w, h;

    /* GIF, PNG and JPEG share STB. Hold it across WRP slice requests. */
    if (!k->stb_held) {
        if (pic_codec_acquire(PIC_FMT_PNG, &codec) != 0) return -1;
        k->stb_held = FINDER_TRUE;
    }
    if (decode_view(data, n, fmt, &w, &h, &rgba, &mono) != 0) return -1;
    free_image(k);
    ui_get_color_mode(&mode);
    k->dither = mode.colors < 256;
    if (rgba != NULL) {
        map_view(k, rgba, w, h, mode.indexed);
    }
    k->mono = mono;
    k->img_kind = rgba != NULL ? IMG_MAPPED : IMG_MONO;
    k->img_w = w;
    k->img_h = h;
    return 0;
}

static int
take_native(Kyu *k, const unsigned char *data, long n)
{
    KyuPic pic;
    UiColorMode mode;
    UiColor *palette;
    int dither, phases, phase, i;

    if (kyu_decode_picture(data, n, &pic) != 0) {
        return -1;
    }
    ui_get_color_mode(&mode);
    dither = mode.colors < 256;
    phases = dither ? 16 : 1;
    palette = NULL;
    if (pic.kind == KYU_PIC_INDEX) {
        palette = malloc((size_t)phases * pic.colors * sizeof(*palette));
        if (palette == NULL) {
            kyu_pic_free(&pic);
            return -1;
        }
    }
    free_image(k);
    k->palette = palette;
    k->dither = dither;
    if (palette != NULL) {
        for (phase = 0; phase < phases; phase++) {
            for (i = 0; i < pic.colors; i++) {
                palette[phase * pic.colors + i] =
                    map_color(k, pic.pal + 3 * i, phase & 3, phase >> 2, mode.indexed);
            }
        }
    }
    k->pic = pic;
    k->img_w = pic.w;
    k->img_h = pic.h;
    k->img_kind = pic.kind == KYU_PIC_INDEX ? IMG_INDEX : IMG_ABM;
    return 0;
}

static int
standard_fmt(const unsigned char *data, long n)
{
    if (data == NULL || n < 2) {
        return -1;
    }
    if (n >= 6 && data[0] == 'G' && data[1] == 'I' && data[2] == 'F') {
        return PIC_FMT_GIF;
    }
    if (n >= 8 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N'
        && data[3] == 'G') {
        return PIC_FMT_PNG;
    }
    if (data[0] == 0xFF && data[1] == 0xD8) {
        return PIC_FMT_JPG;
    }
    return -1;
}

static void
show_slice(UiWindow *w, KyuHttpResult *result)
{
    Kyu *k;
    int rc, fmt;

    k = model_of(w);
    rc = -1;
    if (result->body != NULL && result->body_n > 0) {
        if (k->set.type == KYU_TYPE_GIF) {
            rc = take_view(k, (const unsigned char *)result->body, result->body_n,
                           PIC_FMT_GIF);
        } else if (k->set.type == KYU_TYPE_PNG) {
            rc = take_view(k, (const unsigned char *)result->body, result->body_n,
                           PIC_FMT_PNG);
        } else if (k->set.type == KYU_TYPE_JPEG) {
            rc = take_view(k, (const unsigned char *)result->body, result->body_n,
                           PIC_FMT_JPG);
        } else {
            fmt = standard_fmt((const unsigned char *)result->body, result->body_n);
            if (fmt >= 0) {
                rc = take_view(k, (const unsigned char *)result->body, result->body_n,
                               fmt);
            } else {
                rc =
                    take_native(k, (const unsigned char *)result->body, result->body_n);
            }
        }
    }
    if (rc != 0) {
        copy_cap(k->notice, (int)sizeof(k->notice), "Cannot show this page.");
        note_stats_image(k, result->content_type, -1);
    } else {
        k->notice[0] = '\0';
        k->slice_y = w->scroll_y;
        k->pend_y = w->scroll_y;
        note_stats_image(k, result->content_type, result->body_n);
    }
    ui_invalidate_window(w);
}

static void
fetch_slice(UiWindow *w, unsigned long load_started)
{
    Kyu *k;
    char url[KYU_URL_N], elapsed[32];
    KyuHttpResult result;
    int bw, bh, rc;
    unsigned long started, ms;

    k = model_of(w);
    if (k == NULL || k->busy || !k->loaded || k->page.img[0] == '\0') {
        return;
    }
    body_size(w, &bw, &bh);
    if (kyu_slice_url(k->set.host, k->page.img, w->scroll_y, bh, url, (int)sizeof(url))
        != 0) {
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        return;
    }
    load_begin(k);
    k->want_slice = FINDER_FALSE;
    memset(&result, 0, sizeof(result));
    started = plat_msec();
    plat_log("kyu slice begin host=%s y=%d h=%d", k->stats.host, w->scroll_y, bh);
    rc = exchange(k, url, NULL, kyu_type_accept(k->set.type), &result);
    plat_log_step(started, "kyu slice status=%ld bytes=%ld stopped=%d capped=%d",
                  result.code, result.body_n, result.stopped, result.capped);
    if (rc == 0 && result.code < 400) {
        show_slice(w, &result);
        if (k->notice[0] != '\0') {
            status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        } else {
            ms = plat_msec() - load_started;
            snprintf(elapsed, sizeof(elapsed), "%lu.%lus", ms / 1000, ms / 100 % 10);
            status_set(k, KYU_BAR_DONE, elapsed, STATUS_DEFER);
        }
    } else if (rc == 1 || result.stopped) {
        status_set(k, KYU_BAR_STOPPED, NULL, STATUS_DEFER);
    } else {
        copy_cap(k->notice, (int)sizeof(k->notice), "Cannot show this page.");
        ui_invalidate_window(w);
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
    }
    release_response(&result);
    load_end(k);
    if (k->want_resize || bw != k->sent_w || bh != k->sent_h) {
        k->want_resize = FINDER_FALSE;
        k->pend_w = -1;
        consider_work(w);
    } else if (k->want_slice || w->scroll_y != k->slice_y) {
        k->want_slice = FINDER_FALSE;
        k->pend_y = -1;
        consider_work(w);
    }
    after_request(w);
}

static void
apply_loaded(UiWindow *w, const KyuPage *parsed, int action, unsigned long started)
{
    Kyu *k;
    int same_url, refreshed, new_map;

    k = model_of(w);
    if (!parsed->ok) {
        copy_cap(k->notice, (int)sizeof(k->notice), "Cannot show this page.");
        ui_invalidate_window(w);
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        return;
    }
    same_url = parsed->landed[0] == '\0' || strcmp(parsed->landed, k->page.landed) == 0;
    refreshed = action == KYU_ACT_REFRESH && same_url;
    new_map = strcmp(parsed->map, k->page.map) != 0;
    if (new_map && !refreshed) {
        w->scroll_y = 0;
    }
    if ((new_map && !refreshed) || !same_url || !kyu_keys_allowed(parsed->kb)
        || (refreshed && parsed->kb != k->page.kb)) {
        k->keys_echo[0] = '\0';
        k->keys_pending[0] = '\0';
        k->keys_defer = FINDER_FALSE;
        k->keys_return = FINDER_FALSE;
        if (action == KYU_ACT_REFRESH) {
            clear_password(k);
        }
    }
    k->page = *parsed;
    k->loaded = FINDER_TRUE;
    k->notice[0] = '\0';
    if (k->page.kb != KYU_KB_PASSWORD) {
        clear_password(k);
    }
    if (!refreshed && k->page.landed[0] != '\0') {
        copy_cap(k->address, (int)sizeof(k->address), k->page.landed);
        copy_cap(k->nav, KYU_URL_N, k->page.landed);
        ui_field_set(k->address, &k->field, k->address, FINDER_FALSE,
                     (int)sizeof(k->address));
        k->field.focused = k->focus == BTN_ADDR;
        ui_field_set_face(&k->field, UI_FONT_PC6X8);
        k->field.cell_w = 6;
        k->field.cell_h = 8;
    }
    k->stats.kb = k->page.kb;
    k->stats.page_h = k->page.total_h;
    copy_cap(k->stats.page_url, KYU_URL_N,
             k->page.landed[0] != '\0' ? k->page.landed : k->nav);
    measure(w);
    k->slice_y = -1;
    k->pend_y = -1;
    fetch_slice(w, started);
}

static void
page_action(UiWindow *w, int action, const char *url, const char *fn)
{
    Kyu *k;
    char request[KYU_URL_N], query[1600];
    KyuHttpResult result;
    KyuPage parsed;
    KyuSettings wire;
    int bw, bh, rc;
    unsigned long started, ms;
    const char *status;

    k = model_of(w);
    if (k == NULL || k->busy) {
        return;
    }
    if (k->set.host[0] == '\0') {
        return;
    }
    if ((action == KYU_ACT_GO || action == KYU_ACT_BACK || action == KYU_ACT_RELOAD)
        && k->busy) {
        return;
    }
    body_size(w, &bw, &bh);
    wire = k->set;
    wire.colors = kyu_capture_colors(k->set.type, k->set.colors);
    if (action == KYU_ACT_CLICK) {
        if (url == NULL || url[0] == '\0' || (int)strlen(url) >= (int)sizeof(request)) {
            return;
        }
        memmove(request, url, strlen(url) + 1);
    } else if (kyu_page_query(query, (int)sizeof(query), url, fn, bw, bh,
                              kyu_color_name(wire.colors),
                              kyu_capture_type(k->set.type), kyu_zoom_name(k->set.zoom),
                              k->set.quality, kyu_type_is_jpeg(k->set.type))
                   != 0
               || kyu_request_url(k->set.host, query, request, (int)sizeof(request))
                      != 0) {
        ui_error("Cannot open this page.");
        return;
    }
    app_module_cancel_id(KYU_ID, TOK_SLICE);
    cancel_typing(k);
    app_module_cancel_id(KYU_ID, TOK_SIZE);
    if (action != KYU_ACT_REFRESH) {
        clear_password(k);
    }
    if (action != KYU_ACT_RECAPTURE && action != KYU_ACT_REFRESH) {
        k->keys_echo[0] = '\0';
        k->keys_pending[0] = '\0';
        k->keys_defer = FINDER_FALSE;
        k->keys_return = FINDER_FALSE;
    }
    kyu_stats_begin(&k->stats, k->set.host, action, url != NULL ? url : "", &wire, bw,
                    bh);
    k->sent_w = bw;
    k->sent_h = bh;
    k->pend_w = bw;
    k->pend_h = bh;
    load_begin(k);
    memset(&result, 0, sizeof(result));
    started = plat_msec();
    plat_log("kyu page begin action=%s host=%s", kyu_action_name(action), k->set.host);
    rc = exchange(k, request, NULL, NULL, &result);
    ms = plat_msec() - started;
    plat_log_step(started, "kyu page status=%ld bytes=%ld stopped=%d capped=%d",
                  result.code, result.body_n, result.stopped, result.capped);
    load_gap(k);
    status = "Failed";
    if (rc == 1 || result.stopped) {
        status = "Stopped";
        status_set(k, KYU_BAR_STOPPED, NULL, STATUS_DEFER);
    } else if (result.capped) {
        status = "Too large";
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
    } else if (rc == 0 && strstr(result.location, "/dl/") != NULL) {
        load_end(k);
        download_location(k, result.location);
        status = k->stats.status[0] != '\0' ? k->stats.status : "Download";
        kyu_stats_finish(&k->stats, status, ms, NULL, "", -1);
        release_response(&result);
        if (k->stats_win != NULL && k->stats_win->in_use) {
            ui_invalidate_window(k->stats_win);
        }
        after_request(w);
        return;
    } else if (rc == 0 && result.code < 400) {
        snprintf(k->stats.status, sizeof(k->stats.status), "%ld", result.code);
        status = k->stats.status;
    } else if (rc == 0) {
        snprintf(k->stats.status, sizeof(k->stats.status), "%ld", result.code);
        status = k->stats.status;
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
    } else {
        status = "Cannot open this page.";
        copy_cap(k->notice, (int)sizeof(k->notice), status);
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
    }
    memset(&parsed, 0, sizeof(parsed));
    if (rc == 0 && result.body != NULL) {
        kyu_parse_page(result.body, result.body_n, &parsed);
    }
    kyu_stats_finish(&k->stats, status, ms, &parsed, "", -1);
    if (rc == 0 && result.code < 400) {
        apply_loaded(w, &parsed, action, started);
    } else {
        ui_invalidate_window(w);
    }
    release_response(&result);
    if (k->stats_win != NULL && k->stats_win->in_use) {
        ui_invalidate_window(k->stats_win);
    }
    load_end(k);
    after_request(w);
}

static void
do_go(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    copy_cap(k->nav, KYU_URL_N, k->address);
    page_action(w, KYU_ACT_GO, k->nav[0] != '\0' ? k->nav : NULL, NULL);
}

static void
do_stop(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    if (k->busy) {
        k->stop_req = FINDER_TRUE;
        return;
    }
    page_action(w, KYU_ACT_STOP, k->nav[0] != '\0' ? k->nav : NULL, "St");
}

static void send_keyboard(UiWindow *w);

static void
activate(UiWindow *w, int part)
{
    Kyu *k;

    k = model_of(w);
    if (part == BTN_BACK) {
        page_action(w, KYU_ACT_BACK, k->nav[0] != '\0' ? k->nav : NULL, "Bk");
    } else if (part == BTN_STOP) {
        do_stop(w);
    } else if (part == BTN_RELOAD) {
        page_action(w, KYU_ACT_RELOAD, k->nav[0] != '\0' ? k->nav : NULL, "Re");
    } else if (part == BTN_REFRESH && refresh_enabled(k)) {
        /* WRP captures its current tab after Fn=St without navigating. */
        page_action(w, KYU_ACT_REFRESH,
                    k->page.landed[0] != '\0' ? k->page.landed : k->nav, "St");
    } else if (part == BTN_GO) {
        do_go(w);
    } else if (part == BTN_KB) {
        send_keyboard(w);
    }
}

static void
typing_wait(Kyu *k, unsigned remaining)
{
    /* Wake when the displayed seconds change, or when it is time to send. */
    k->typing_seconds = 1u + (remaining - 1u) / 1000u;
    invalidate_footer(k);
    app_module_schedule_id(KYU_ID, TOK_TYPE, 1u + (remaining - 1u) % 1000u,
                           DF_APP_WORK_NORMAL);
}

static void
arm_typing(Kyu *k)
{
    unsigned delay;

    cancel_typing(k);
    if (k->set.refresh <= 0 || !k->loaded) {
        return;
    }
    delay = (unsigned)k->set.refresh * 1000u;
    plat_log("kyu typing wait ms=%u", delay);
    /* Normal context only, so the wait cannot fire inside a request. */
    k->typing_until = (uint32_t)ui_now_ms() + delay;
    typing_wait(k, delay);
}

static void
echo_password(Kyu *k, const char *text)
{
    int i;
    unsigned char ch;

    if (k->page.kb != KYU_KB_PASSWORD || text == NULL) {
        return;
    }
    for (i = 0; text[i] != '\0'; i++) {
        ch = (unsigned char)text[i];
        if (ch == 8) {
            if (k->password_n > 0) {
                k->password_n--;
                k->password[k->password_n] = '\0';
            }
            continue;
        }
        if (ch < 32 || ch > 126) {
            continue;
        }
        if (k->password_n >= (int)sizeof(k->password) - 1) {
            break;
        }
        k->password[k->password_n++] = '*';
    }
    k->password[k->password_n] = '\0';
}

static void
queue_text(Kyu *k, const char *text)
{
    if (k == NULL || text == NULL || text[0] == '\0') {
        return;
    }
    kyu_keys_push(k->keys_pending, (int)sizeof(k->keys_pending), text);
    kyu_keys_echo(k->keys_echo, (int)sizeof(k->keys_echo), text,
                  k->page.kb == KYU_KB_PASSWORD);
    echo_password(k, text);
}

static int
queue_typing(Kyu *k, const UiInputEvent *ev)
{
    int key;
    char step[2];

    if (k == NULL || ev == NULL || !kyu_keys_allowed(k->page.kb)
        || k->focus != BTN_BODY) {
        return FINDER_FALSE;
    }
    if (ev->modifiers & (UI_MOD_CTRL | UI_MOD_ALT)) {
        return FINDER_FALSE;
    }
    key = (int)ev->key;
    if (key == UI_KEY_RETURN || key == '\n' || key == '\r') {
        k->keys_return = FINDER_TRUE;
        return FINDER_TRUE;
    }
    if (key == UI_KEY_BACKSPACE || key == 8) {
        key = 8;
    } else if (key < 32 || key > 126) {
        return FINDER_FALSE;
    }
    step[0] = (char)key;
    step[1] = '\0';
    queue_text(k, step);
    return FINDER_TRUE;
}

static void
post_keys(UiWindow *w, const char *text)
{
    Kyu *k;
    char url[KYU_URL_N], small_body[KYU_KEYS_BODY_N], *body;
    KyuHttpResult result;
    unsigned long started;
    int n, cap;

    k = model_of(w);
    if (!keys_send_enabled(k)) {
        return;
    }
    if (kyu_resolve(k->set.host, "/keys", url, (int)sizeof(url)) != 0) {
        return;
    }
    n = (int)strlen(text);
    cap = 2 + n * 3 + 1;
    body = cap <= (int)sizeof(small_body) ? small_body : malloc((size_t)cap);
    if (body == NULL) {
        plat_beep();
        return;
    }
    if (kyu_keys_body(text, body, cap) != 0) {
        if (body != small_body) free(body);
        return;
    }
    /* Each payload starts with all pending keys. Allow new keys during the post. */
    k->keys_pending[0] = '\0';
    k->busy = FINDER_TRUE;
    k->keys_quiet = FINDER_TRUE;
    ui_frame();
    memset(&result, 0, sizeof(result));
    started = plat_msec();
    plat_log("kyu keys begin n=%d", n);
    exchange(k, url, body, NULL, &result);
    if (body != small_body) free(body);
    plat_log_step(started, "kyu keys status=%ld stopped=%d", result.code,
                  result.stopped);
    k->keys_quiet = FINDER_FALSE;
    k->busy = FINDER_FALSE;
    release_response(&result);
    ui_invalidate_window(w);
    after_request(w);
}

static void
send_pending(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (keys_send_enabled(k) && k->keys_pending[0] != '\0') {
        post_keys(w, k->keys_pending);
    }
}

static int g_returning;

static void
after_request(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (k == NULL || k->busy) {
        return;
    }
    if (k->keys_return) {
        if (g_returning) {
            return;
        }
        k->keys_return = FINDER_FALSE;
        send_return(w);
        return;
    }
    if (!k->keys_defer && k->keys_pending[0] == '\0') {
        return;
    }
    k->keys_defer = FINDER_FALSE;
    if (k->keys_pending[0] == '\0') {
        return;
    }
    if (k->set.refresh <= 0) {
        cancel_typing(k);
        send_pending(w);
        return;
    }
    arm_typing(k);
}

static void
send_keyboard(UiWindow *w)
{
    Kyu *k;
    char text[KYU_KEYS_N + 1];

    k = model_of(w);
    if (!keys_send_enabled(k)) {
        return;
    }
    cancel_typing(k);
    text[0] = '\0';
    if (ui_prompt("Text to send", "Send", "", text, (int)sizeof(text)) != 1
        || text[0] == '\0') {
        after_request(w);
        return;
    }
    queue_text(k, text);
    ui_invalidate_window(w);
    send_pending(w);
    if (!k->stop_req && k->set.refresh > 0 && k->loaded) {
        arm_typing(k);
    }
}

static void
paste_keyboard(UiWindow *w)
{
    Kyu *k;
    char *text, *clip;
    size_t pending;
    int n;

    k = model_of(w);
    if (!keys_send_enabled(k)) {
        return;
    }
    pending = strlen(k->keys_pending);
    text = malloc(pending + PLAT_CLIP_MAX_CHARS + 1);
    if (text == NULL) {
        plat_beep();
        return;
    }
    clip = text + pending;
    n = plat_clip_get(clip, PLAT_CLIP_MAX_CHARS);
    if (n <= 0 || clip[0] == '\0') {
        free(text);
        return;
    }
    clip[n] = '\0';
    memcpy(text, k->keys_pending, pending);
    cancel_typing(k);
    kyu_keys_echo(k->keys_echo, (int)sizeof(k->keys_echo), clip,
                  k->page.kb == KYU_KB_PASSWORD);
    echo_password(k, clip);
    post_keys(w, text);
    free(text);
    if (!k->stop_req && k->set.refresh > 0 && k->loaded) {
        arm_typing(k);
    }
}

static void
send_return(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (k == NULL || g_returning) {
        return;
    }
    g_returning = FINDER_TRUE;
    k->keys_return = FINDER_FALSE;
    cancel_typing(k);
    send_pending(w);
    if (!k->stop_req) {
        page_action(w, KYU_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, "Rt");
    }
    if (!k->stop_req) {
        page_action(w, KYU_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, "St");
    }
    g_returning = FINDER_FALSE;
    after_request(w);
}

static void
typing_due(UiWindow *w, uint32_t now)
{
    Kyu *k;
    int32_t remaining;

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    remaining = (int32_t)(k->typing_until - now);
    if (remaining > 0) {
        typing_wait(k, (unsigned)remaining);
        return;
    }
    cancel_typing(k);
    plat_log("kyu typing due n=%d", (int)strlen(k->keys_pending));
    if (k->busy) {
        k->keys_defer = FINDER_TRUE;
        return;
    }
    send_pending(w);
    if (k->stop_req) {
        return;
    }
    if (k->set.refresh > 0 && k->loaded && kyu_keys_allowed(k->page.kb)) {
        page_action(w, KYU_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, "St");
    }
    after_request(w);
}

static void
typed_char(UiWindow *w, int ch)
{
    Kyu *k;
    char step[2];

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    step[0] = (char)(ch & 255);
    step[1] = '\0';
    queue_text(k, step);
    ui_invalidate_window(w);
    if (k->busy) {
        k->keys_defer = FINDER_TRUE;
        return;
    }
    if (k->keys_pending[0] == '\0') {
        cancel_typing(k);
        return;
    }
    after_request(w);
}

static int
scroll_local(UiWindow *w, const UiInputEvent *ev)
{
    Kyu *k;
    int key, bw, bh, step, max_y;

    k = model_of(w);
    key = (int)ev->key;
    body_size(w, &bw, &bh);
    max_y = w->content_h - bh;
    if (max_y < 0) {
        max_y = 0;
    }
    if (key == UI_KEY_LEFT || key == UI_KEY_RIGHT) {
        step = 16;
        w->scroll_y += key == UI_KEY_LEFT ? -step : step;
        if (w->scroll_y < 0) {
            w->scroll_y = 0;
        }
        if (w->scroll_y > max_y) {
            w->scroll_y = max_y;
        }
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (key == UI_KEY_SPACE) {
        step = bh - 16;
        if (step < 16) {
            step = 16;
        }
        w->scroll_y += step;
        if (w->scroll_y > max_y) {
            w->scroll_y = max_y;
        }
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    (void)k;
    return ui_input_scroll_key(w, ev);
}

static int
shortcut_key(const UiInputEvent *ev)
{
    int key;

    key = (int)ev->key;
    if (key == UI_KEY_CONTROL_L || key == UI_KEY_CONTROL_R || key == UI_KEY_ALT_LEFT
        || (key == UI_KEY_CONTROL_I && (ev->modifiers & UI_MOD_CTRL))
        || key == UI_KEY_CONTROL_K || key == UI_KEY_CONTROL_W || key == UI_KEY_CONTROL_Q
        || key == UI_KEY_F5) {
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

static int
capture(UiWindow *w, const UiInputEvent *ev)
{
    Kyu *k;
    int key, step;

    k = model_of(w);
    key = (int)ev->key;
    if (shortcut_key(ev)) {
        return FINDER_FALSE;
    }
    step = ui_input_tab_direction(ev);
    if (step) {
        int next;

        next = k->focus;
        do {
            next = (next + step + BTN_COUNT) % BTN_COUNT;
        } while (!button_enabled(k, next));
        set_focus(k, next);
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (key == UI_KEY_ESCAPE || key == 27) {
        do_stop(w);
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (k->focus == BTN_ADDR) {
        if (key == UI_KEY_RETURN || key == '\n' || key == '\r') {
            do_go(w);
            return FINDER_TRUE;
        }
        if (!ui_field_input(k->address, &k->field, ev)) {
            return FINDER_FALSE;
        }
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (k->focus != BTN_BODY && (key == UI_KEY_RETURN || key == UI_KEY_SPACE)) {
        activate(w, k->focus);
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (k->focus != BTN_BODY) {
        return FINDER_FALSE;
    }
    if (ev->modifiers & (UI_MOD_CTRL | UI_MOD_ALT)) {
        return FINDER_FALSE;
    }
    if (k->page.kb == KYU_KB_TEXT || k->page.kb == KYU_KB_PASSWORD) {
        if (key == UI_KEY_RETURN || key == '\n' || key == '\r') {
            if (k->busy) {
                k->keys_return = FINDER_TRUE;
                k->keys_defer = FINDER_TRUE;
            } else {
                send_return(w);
            }
            return FINDER_TRUE;
        }
        if (key == UI_KEY_BACKSPACE || key == 8) {
            typed_char(w, 8);
            return FINDER_TRUE;
        }
        if (key == UI_KEY_LEFT || key == UI_KEY_RIGHT || key == UI_KEY_UP
            || key == UI_KEY_DOWN || key == UI_KEY_HOME || key == UI_KEY_END
            || key == UI_KEY_PAGE_UP || key == UI_KEY_PAGE_DOWN) {
            return FINDER_TRUE;
        }
        if (key >= 32 && key <= 126) {
            typed_char(w, key);
            return FINDER_TRUE;
        }
        return FINDER_FALSE;
    }
    return scroll_local(w, ev);
}

static void
click_page(UiWindow *w, int mx, int my)
{
    Kyu *k;
    int sx, sy, sw, sh, x, y;
    char url[KYU_URL_N];

    k = model_of(w);
    if (k == NULL || k->busy || !k->loaded || k->page.map[0] == '\0') {
        return;
    }
    ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
    if (!ui_in_rect(mx, my, sx, sy, sw, sh)) {
        return;
    }
    x = mx - sx;
    y = my - sy + w->scroll_y;
    if (kyu_click_url(k->set.host, k->page.map, x, y, url, (int)sizeof(url)) != 0) {
        return;
    }
    page_action(w, KYU_ACT_CLICK, url, NULL);
}

static int
events(UiWindow *w, const UiInputEvent *ev)
{
    Kyu *k;
    UiState *ui;
    int part;

    k = model_of(w);
    ui = ui_get();
    part = hit_button(w, ev->x, ev->y);
    if (ev->type == UI_INPUT_MOTION) {
        if (ui->tracking == UI_TRACK_BTN) {
            k->inside = part == k->pressed;
        } else if (ui->tracking == UI_TRACK_CARET && k->focus == BTN_ADDR) {
            Btn b[BTN_COUNT];

            layout(w, b);
            ui_field_drag(k->address, &k->field, ev->x, ui_field_text_x(b[BTN_ADDR].x));
        }
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
        Btn b[BTN_COUNT];
        int sx, sy, sw, sh;

        layout(w, b);
        ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
        if (part == BTN_BODY && !ui_in_rect(ev->x, ev->y, sx, sy, sw, sh)) {
            return FINDER_FALSE;
        }
        if (!button_enabled(k, part)) {
            ui_invalidate_window(w);
            return FINDER_TRUE;
        }
        set_focus(k, part);
        if (part == BTN_ADDR) {
            ui_field_press(k->address, &k->field, ev->x, ev->y,
                           ui_field_text_x(b[BTN_ADDR].x), ev->time,
                           (ev->modifiers & UI_MOD_SHIFT) != 0);
            ui->tracking = UI_TRACK_CARET;
        } else {
            /* The release reaches this window only while button tracking is set. */
            k->pressed = part;
            k->inside = FINDER_TRUE;
            ui->tracking = UI_TRACK_BTN;
        }
        ui->track_win = slot_of(w);
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
        int pressed;

        pressed = k->pressed;
        k->pressed = BTN_BODY;
        k->inside = FINDER_FALSE;
        if (part != BTN_BODY && part == pressed) {
            activate(w, part);
        } else if (part == BTN_BODY && pressed == BTN_BODY) {
            click_page(w, ev->x, ev->y);
        }
    } else {
        return FINDER_FALSE;
    }
    ui_invalidate_window(w);
    return FINDER_TRUE;
}

static const UiTextField *
edit_field(const UiWindow *w)
{
    Kyu *k;

    k = (Kyu *)w->model;
    return k != NULL && k->field.focused ? &k->field : NULL;
}

static int
ibeam(UiWindow *w, int mx, int my)
{
    return hit_button(w, mx, my) == BTN_ADDR;
}

static UiCursorKind
page_cursor(UiWindow *w, int mx, int my)
{
    Kyu *k;
    int shape;

    k = model_of(w);
    shape = kyu_pointer(k != NULL && k->loading, ibeam(w, mx, my));
    if (shape == KYU_PTR_PROGRESS) {
        return UI_CUR_PROGRESS;
    }
    if (shape == KYU_PTR_IBEAM) {
        return UI_CUR_IBEAM;
    }
    return UI_CUR_NORMAL;
}

static int
form_close_query(UiWindow *w)
{
    form_dispose(w);
    return 1;
}

static void
destroy_form(UiWindow **slot)
{
    UiWindow *form;
    int idx;

    if (slot == NULL || *slot == NULL || !(*slot)->in_use) {
        if (slot != NULL) {
            *slot = NULL;
        }
        return;
    }
    form = *slot;
    idx = slot_of(form);
    *slot = NULL;
    if (form->model != NULL) {
        form_dispose(form);
    }
    ui_window_destroy(idx);
}

static void
dispose(UiWindow *w)
{
    Kyu *k;

    if (w == NULL) {
        return;
    }
    /* ui_window_destroy clears in_use before this runs. model_of would
     * miss the page, leave Statistics up, and unload under its draw. */
    if (w != g_win) {
        if (w->model != NULL) {
            form_dispose(w);
        }
        return;
    }
    k = (Kyu *)w->model;
    if (k == NULL) {
        return;
    }
    destroy_form(&k->settings);
    destroy_form(&k->stats_win);
    app_module_cancel_id(KYU_ID, TOK_SLICE);
    app_module_cancel_id(KYU_ID, TOK_TYPE);
    app_module_cancel_id(KYU_ID, TOK_SIZE);
    free_image(k);
    if (k->stb_held) {
        pic_codec_release(PIC_FMT_PNG);
    }
    curl_drop();
    if (g_win == w) {
        g_win = NULL;
    }
    free(k);
    w->model = NULL;
    log_memory("window closed");
}

static void
form_dispose(UiWindow *w)
{
    KyuForm *form;

    form = (KyuForm *)w->model;
    if (form != NULL && form->owner != NULL) {
        if (form->which == FORM_SETTINGS && form->owner->settings == w) {
            form->owner->settings = NULL;
        }
        if (form->which == FORM_STATS && form->owner->stats_win == w) {
            form->owner->stats_win = NULL;
        }
    }
    free(form);
    w->model = NULL;
}

/* Finder Settings footer: 12 px inset, the default ring, the button, and 8 px. */
static int
settings_rule_y(int top, int height)
{
    return top + height - 12 - UI_DEFAULT_RING - UI_BTN_H - 8;
}

static int
settings_button_y(int top, int height)
{
    int rule;

    rule = settings_rule_y(top, height);
    return rule + 1 + (top + height - rule - 1 - UI_BTN_H) / 2;
}

static void
form_layout(UiWindow *w, Btn *b)
{
    int x, y, width, height, by, row_x, browse_x;

    ui_window_content_rect(w, &x, &y, &width, &height);
    by = settings_button_y(y, height);
    row_x = x + FORM_PAD + FORM_LABEL_W + FORM_PAD;
    /* Right edge matches the server field. 8 px gap, as in Search. */
    browse_x = row_x + 230 - UI_BTN_H;
    b[FORM_HOST] = (Btn){row_x, y + 12, 230, 20};
    b[FORM_DOWN] = (Btn){row_x, y + 40, browse_x - 8 - row_x, 20};
    b[FORM_BROWSE] = (Btn){browse_x, y + 40, UI_BTN_H, UI_BTN_H};
    b[FORM_REFRESH] = (Btn){row_x, y + 68, 64, 20};
    b[FORM_CANCEL] = (Btn){x + width - 160, by, 72, 20};
    b[FORM_OK] = (Btn){x + width - 80, by, 72, 20};
}

static int
form_hit(UiWindow *w, int mx, int my)
{
    Btn b[FORM_COUNT];
    int i;

    form_layout(w, b);
    for (i = 0; i < FORM_COUNT; i++) {
        if (ui_in_rect(mx, my, b[i].x, b[i].y, b[i].w, b[i].h)) {
            return i;
        }
    }
    return -1;
}

static void
form_set_focus(KyuForm *form, int part)
{
    form->focus = part;
    form->host_f.focused = part == FORM_HOST;
    form->down_f.focused = part == FORM_DOWN;
    form->ref_f.focused = part == FORM_REFRESH;
}

static char *
form_text(KyuForm *form)
{
    if (form->focus == FORM_HOST) {
        return form->host;
    }
    if (form->focus == FORM_DOWN) {
        return form->download;
    }
    if (form->focus == FORM_REFRESH) {
        return form->refresh;
    }
    return NULL;
}

static UiTextField *
form_field(KyuForm *form)
{
    if (form->focus == FORM_HOST) {
        return &form->host_f;
    }
    if (form->focus == FORM_DOWN) {
        return &form->down_f;
    }
    if (form->focus == FORM_REFRESH) {
        return &form->ref_f;
    }
    return NULL;
}

static void
form_ok(UiWindow *w)
{
    KyuForm *form;
    Kyu *k;
    KyuSettings proposed, prev;
    long refresh;
    char *end;

    form = (KyuForm *)w->model;
    if (form == NULL || form->owner == NULL) {
        return;
    }
    k = form->owner;
    proposed = k->set;
    if (kyu_settings_apply_line(&proposed, "host", form->host) != 0
        || kyu_settings_apply_line(&proposed, "download", form->download) != 0) {
        ui_error("Cannot save Kyushiki settings.");
        return;
    }
    refresh = strtol(form->refresh, &end, 10);
    if (form->refresh[0] == '\0' || *end != '\0' || refresh < 0 || refresh > 60) {
        proposed.refresh = k->set.refresh;
    } else {
        proposed.refresh = (int)refresh;
    }
    prev = k->set;
    k->set = proposed;
    if (save_settings(k) != 0) {
        k->set = prev;
        return;
    }
    ui_close_window(slot_of(w));
    if (proposed.host[0] != '\0' && strcmp(prev.host, proposed.host) != 0) {
        speed_test(k, FINDER_TRUE);
    }
}

static void
form_browse(KyuForm *form)
{
    char path[FS_PATH_N];

    if (fileui_pick_folder(path, (int)sizeof(path)) != 1) {
        return;
    }
    if ((int)strlen(path) >= KYU_HOST_N) {
        ui_error("Cannot save Kyushiki settings.");
        return;
    }
    copy_cap(form->download, KYU_HOST_N, path);
    ui_field_set(form->download, &form->down_f, form->download, FINDER_FALSE,
                 KYU_HOST_N);
    form_set_focus(form, FORM_DOWN);
}

static void
form_activate(UiWindow *w, int part)
{
    KyuForm *form;

    form = (KyuForm *)w->model;
    if (part == FORM_OK) {
        form_ok(w);
    } else if (part == FORM_CANCEL) {
        ui_close_window(slot_of(w));
    } else if (part == FORM_BROWSE) {
        form_browse(form);
    }
}

static void
draw_settings(UiWindow *w)
{
    KyuForm *form;
    Btn b[FORM_COUNT];
    int x, y, width, height, rule, label_y;

    form = (KyuForm *)w->model;
    ui_window_content_rect(w, &x, &y, &width, &height);
    form_layout(w, b);
    /* Same face and row placement as Finder Settings field labels. */
    label_y = (UI_BTN_H - 14) / 2;
    ui_text(x + FORM_PAD, b[FORM_HOST].y + label_y, "Server", ui_color_black(),
            ui_color_white());
    ui_text(x + FORM_PAD, b[FORM_DOWN].y + label_y, "Download", ui_color_black(),
            ui_color_white());
    ui_text(x + FORM_PAD, b[FORM_REFRESH].y + label_y, "After typing", ui_color_black(),
            ui_color_white());
    ui_field_draw(b[FORM_HOST].x, b[FORM_HOST].y, b[FORM_HOST].w, b[FORM_HOST].h,
                  form->host, &form->host_f);
    ui_field_draw(b[FORM_DOWN].x, b[FORM_DOWN].y, b[FORM_DOWN].w, b[FORM_DOWN].h,
                  form->download, &form->down_f);
    ui_field_draw(b[FORM_REFRESH].x, b[FORM_REFRESH].y, b[FORM_REFRESH].w,
                  b[FORM_REFRESH].h, form->refresh, &form->ref_f);
    ui_text_face(UI_FONT_PC6X8, x + FORM_PAD, b[FORM_REFRESH].y + b[FORM_REFRESH].h + 6,
                 "Seconds after you stop typing. 0 turns this off.", ui_color_black(),
                 ui_color_white());
    rule = settings_rule_y(y, height);
    ui_fill_black(x, rule, x + width - 1, rule);
    ui_draw_button(b[FORM_BROWSE].x, b[FORM_BROWSE].y, b[FORM_BROWSE].w,
                   b[FORM_BROWSE].h, "", form->pressed == FORM_BROWSE && form->inside,
                   0);
    ui_icon_blit16(b[FORM_BROWSE].x + (b[FORM_BROWSE].w - ICON_SMALL) / 2,
                   b[FORM_BROWSE].y + (b[FORM_BROWSE].h - ICON_SMALL) / 2,
                   icon_folder(), form->pressed == FORM_BROWSE && form->inside);
    ui_draw_button(b[FORM_CANCEL].x, b[FORM_CANCEL].y, b[FORM_CANCEL].w,
                   b[FORM_CANCEL].h, "Cancel",
                   form->pressed == FORM_CANCEL && form->inside, 0);
    ui_draw_button(b[FORM_OK].x, b[FORM_OK].y, b[FORM_OK].w, b[FORM_OK].h, "OK",
                   form->pressed == FORM_OK && form->inside, 1);
    if (form->focus >= 0 && form->focus < FORM_COUNT) {
        ui_draw_focus_outline(b[form->focus].x, b[form->focus].y, b[form->focus].w,
                              b[form->focus].h, 2);
    }
}

static int
settings_capture(UiWindow *w, const UiInputEvent *ev)
{
    KyuForm *form;
    char *text;
    UiTextField *field;
    int key, step;

    form = (KyuForm *)w->model;
    key = (int)ev->key;
    step = ui_input_tab_direction(ev);
    if (step) {
        form_set_focus(form,
                       (form->focus + (step > 0 ? 1 : FORM_COUNT - 1)) % FORM_COUNT);
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (key == UI_KEY_ESCAPE || key == 27) {
        ui_close_window(slot_of(w));
        return FINDER_TRUE;
    }
    text = form_text(form);
    field = form_field(form);
    if (text != NULL && (key == UI_KEY_RETURN || key == '\n' || key == '\r')) {
        form_ok(w);
        return FINDER_TRUE;
    }
    if (text != NULL && field != NULL) {
        if (!ui_field_input(text, field, ev)) {
            return FINDER_FALSE;
        }
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (key == UI_KEY_RETURN || key == UI_KEY_SPACE) {
        form_activate(w, form->focus);
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

static int
settings_event(UiWindow *w, const UiInputEvent *ev)
{
    KyuForm *form;
    int part;

    form = (KyuForm *)w->model;
    part = form_hit(w, ev->x, ev->y);
    if (ev->type == UI_INPUT_MOTION && ui_get()->tracking == UI_TRACK_BTN) {
        form->inside = part == form->pressed;
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN
               && part >= 0) {
        Btn b[FORM_COUNT];

        form_layout(w, b);
        form_set_focus(form, part);
        if (part == FORM_HOST || part == FORM_DOWN || part == FORM_REFRESH) {
            ui_field_press(form_text(form), form_field(form), ev->x, ev->y,
                           ui_field_text_x(b[part].x), ev->time,
                           (ev->modifiers & UI_MOD_SHIFT) != 0);
        } else {
            form->pressed = part;
            form->inside = FINDER_TRUE;
            ui_get()->tracking = UI_TRACK_BTN;
            ui_get()->track_win = slot_of(w);
        }
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
        int pressed;

        pressed = form->pressed;
        form->pressed = -1;
        form->inside = FINDER_FALSE;
        if (part >= 0 && part == pressed) {
            form_activate(w, part);
        }
    } else {
        return FINDER_FALSE;
    }
    ui_invalidate_window(w);
    return FINDER_TRUE;
}

static const UiTextField *
settings_edit(const UiWindow *w)
{
    KyuForm *form;

    form = (KyuForm *)w->model;
    return form_field(form);
}

static int
settings_ibeam(UiWindow *w, int mx, int my)
{
    int part;

    part = form_hit(w, mx, my);
    return part == FORM_HOST || part == FORM_DOWN || part == FORM_REFRESH;
}

/* Same metrics as the File information groups. */
#define STAT_PAD 16
#define STAT_FIELD_Y 16
#define STAT_FIELD_H 16
#define STAT_FIELD_TEXT_H 8
#define STAT_FIELD_BOTTOM 12
#define STAT_LABEL_X 14
#define STAT_VALUE_GAP 8
#define STAT_GROUP_GAP 16
#define STAT_BOTTOM_PAD 17
#define STAT_FIELDS_H(rows)                                                                \
    (STAT_FIELD_Y + ((rows) - 1) * STAT_FIELD_H + STAT_FIELD_TEXT_H + STAT_FIELD_BOTTOM)

typedef struct StatLine {
    const char *key;
    const char *label;
} StatLine;

static const StatLine k_stat_request[] = {
    {"Host", "Host:"},     {"Action", "Action:"}, {"URL", "URL:"},
    {"Status", "Status:"}, {"Time", "Time:"},
};

static const StatLine k_stat_settings[] = {
    {"Image type", "Image type:"},
    {"Colors", "Colors:"},
    {"Zoom", "Zoom:"},
    {"Width", "Width:"},
    {"Height", "Height:"},
    {"Mode", "Mode:"},
    {"Slices", "Slices:"},
    {"Typing refresh", "Typing refresh:"},
};

static const StatLine k_stat_response[] = {
    {"Page URL", "Page URL:"}, {"Page height", "Page height:"}, {"Image", "Image:"},
    {"Format", "Format:"},     {"Image size", "Image size:"},   {"Focus", "Focus:"},
};

/* Long values end in an ellipsis, as they do in File information. */
static void
draw_fit6(int x, int y, const char *s, int max_w)
{
    char buf[KYU_URL_N];
    int n;

    if (s == NULL || max_w < 8) {
        return;
    }
    copy_cap(buf, (int)sizeof(buf), s);
    n = (int)strlen(buf);
    while (n > 4 && ui_text_measure(UI_FONT_PC6X8, buf, n) > max_w) {
        n--;
        buf[n] = '\0';
        buf[n - 1] = '.';
        buf[n - 2] = '.';
        buf[n - 3] = '.';
    }
    ui_text_face(UI_FONT_PC6X8, x, y, buf, ui_color_black(), ui_color_white());
}

static void
draw_stat_group(const KyuStats *st, int gx, int gy, int gw, const char *title,
                const StatLine *rows, int n)
{
    char value[KYU_URL_N];
    int i, y, w, lw, label_r, value_x, value_w;

    ui_draw_group_face(gx, gy, gw, STAT_FIELDS_H(n), title, UI_FONT_PC8X8);
    lw = 0;
    for (i = 0; i < n; i++) {
        w = ui_text_measure(UI_FONT_PC8X8, rows[i].label, (int)strlen(rows[i].label));
        if (w > lw) {
            lw = w;
        }
    }
    label_r = gx + STAT_LABEL_X + lw;
    value_x = label_r + STAT_VALUE_GAP;
    value_w = gx + gw - STAT_LABEL_X - value_x;
    if (value_w < 8) {
        value_w = 8;
    }
    y = gy + STAT_FIELD_Y;
    for (i = 0; i < n; i++) {
        w = ui_text_measure(UI_FONT_PC8X8, rows[i].label, (int)strlen(rows[i].label));
        ui_text_face(UI_FONT_PC8X8, label_r - w, y, rows[i].label, ui_color_black(),
                     ui_color_white());
        kyu_stats_text(st, rows[i].key, value, (int)sizeof(value));
        draw_fit6(value_x, y, value, value_w);
        y += STAT_FIELD_H;
    }
}

static int
stats_window_h(void)
{
    int content;

    content =
        STAT_PAD
        + STAT_FIELDS_H((int)(sizeof(k_stat_request) / sizeof(k_stat_request[0])))
        + STAT_GROUP_GAP
        + STAT_FIELDS_H((int)(sizeof(k_stat_settings) / sizeof(k_stat_settings[0])))
        + STAT_GROUP_GAP
        + STAT_FIELDS_H((int)(sizeof(k_stat_response) / sizeof(k_stat_response[0])))
        + STAT_BOTTOM_PAD;
    return UI_TITLEBAR_H + 2 * UI_FRAME + content;
}

static void
draw_stats(UiWindow *w)
{
    KyuForm *form;
    int x, y, width, height, gx, gy, gw;

    form = (KyuForm *)w->model;
    if (form == NULL || form->owner == NULL) {
        return;
    }
    ui_window_content_rect(w, &x, &y, &width, &height);
    (void)height;
    gx = x + STAT_PAD;
    gw = width - STAT_PAD * 2;
    gy = y + STAT_PAD;
    draw_stat_group(&form->owner->stats, gx, gy, gw, "Request", k_stat_request,
                    (int)(sizeof(k_stat_request) / sizeof(k_stat_request[0])));
    gy += STAT_FIELDS_H((int)(sizeof(k_stat_request) / sizeof(k_stat_request[0])))
          + STAT_GROUP_GAP;
    draw_stat_group(&form->owner->stats, gx, gy, gw, "Settings", k_stat_settings,
                    (int)(sizeof(k_stat_settings) / sizeof(k_stat_settings[0])));
    gy += STAT_FIELDS_H((int)(sizeof(k_stat_settings) / sizeof(k_stat_settings[0])))
          + STAT_GROUP_GAP;
    draw_stat_group(&form->owner->stats, gx, gy, gw, "Response", k_stat_response,
                    (int)(sizeof(k_stat_response) / sizeof(k_stat_response[0])));
}

static void
open_form(Kyu *k, int which)
{
    KyuForm *form;
    UiWindow *existing, *w;
    int slot, width, height, wx, wy;
    const char *title;

    existing = which == FORM_SETTINGS ? k->settings : k->stats_win;
    if (existing != NULL && existing->in_use) {
        ui_window_raise(slot_of(existing));
        return;
    }
    form = (KyuForm *)calloc(1, sizeof(*form));
    if (form == NULL) {
        ui_error("Cannot open this window.");
        return;
    }
    form->owner = k;
    form->which = which;
    form->pressed = -1;
    if (which == FORM_SETTINGS) {
        copy_cap(form->host, KYU_HOST_N, k->set.host);
        copy_cap(form->download, KYU_HOST_N, k->set.download);
        snprintf(form->refresh, sizeof(form->refresh), "%d", k->set.refresh);
        title = "Settings";
        width = 360;
        height = 176;
        wx = (UI_SCREEN_W - width) / 2;
        wy = (UI_SCREEN_H - height) / 2;
        if (wy < UI_MENUBAR_H) {
            wy = UI_MENUBAR_H;
        }
    } else {
        title = "Statistics";
        width = UI_INFO_W;
        height = stats_window_h();
        wx = (UI_SCREEN_W - width) / 2;
        wy = (UI_SCREEN_H - height) / 2;
        if (wy < UI_MENUBAR_H) {
            wy = UI_MENUBAR_H;
        }
    }
    slot = app_window_create(UI_WK_DIALOG, title, wx, wy, width, height);
    if (slot < 0) {
        free(form);
        return;
    }
    w = &ui_get()->windows[slot];
    w->model = form;
    w->context_tag = HELP_KYUSHIKI;
    w->close_query = form_close_query;
    if (which == FORM_SETTINGS) {
        w->draw_content = draw_settings;
        ui_window_set_input(w, settings_event);
        ui_window_set_key_input(w, settings_capture);
        w->edit_field = settings_edit;
        w->ibeam_at = settings_ibeam;
        w->content_cursor = UI_CUR_NORMAL;
        ui_field_set(form->host, &form->host_f, form->host, FINDER_FALSE, KYU_HOST_N);
        ui_field_set(form->download, &form->down_f, form->download, FINDER_FALSE,
                     KYU_HOST_N);
        ui_field_set(form->refresh, &form->ref_f, form->refresh, FINDER_FALSE,
                     (int)sizeof(form->refresh));
        form_set_focus(form, FORM_HOST);
        k->settings = w;
    } else {
        w->draw_content = draw_stats;
        k->stats_win = w;
        /* Bound so the front window keeps the Kyushiki menu. */
        if (app_module_bind_window(slot) != 0) {
            k->stats_win = NULL;
            free(form);
            w->model = NULL;
            w->draw_content = NULL;
            ui_window_destroy(slot);
            ui_error("Cannot open this window.");
            return;
        }
    }
    ui_invalidate_window(w);
}

static void
open_settings(Kyu *k)
{
    open_form(k, FORM_SETTINGS);
}

static void
open_stats(Kyu *k)
{
    if (!kyu_stats_ready(&k->stats)) {
        return;
    }
    open_form(k, FORM_STATS);
}

static int
apply_choice(Kyu *k, int cmd, int recapture)
{
    KyuSettings prev;

    prev = k->set;
    if (cmd >= CMD_KYU_TYPE_0 && cmd < CMD_KYU_TYPE_0 + KYU_TYPE_COUNT) {
        k->set.type = cmd - CMD_KYU_TYPE_0;
    } else if (cmd >= CMD_KYU_COLOR_0 && cmd < CMD_KYU_COLOR_0 + KYU_COLOR_COUNT) {
        k->set.colors = cmd - CMD_KYU_COLOR_0;
    } else if (cmd >= CMD_KYU_ZOOM_0 && cmd < CMD_KYU_ZOOM_0 + KYU_ZOOM_COUNT) {
        k->set.zoom = cmd - CMD_KYU_ZOOM_0;
    } else {
        return FINDER_FALSE;
    }
    if (save_settings(k) != 0) {
        k->set = prev;
        return FINDER_TRUE;
    }
    if (recapture && k->loaded && k->win != NULL) {
        page_action(k->win, KYU_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, NULL);
    }
    return FINDER_TRUE;
}

static void
speed_test_unavailable(void)
{
    ui_error(
        "Cannot test image speed. Check that the WRP server supports the picture test.");
}

static int
speed_test_pump(void *ctx, long now, long total)
{
    (void)ctx;
    (void)now;
    (void)total;
    return ui_progress_cancelled();
}

static int
speed_test_capture(Kyu *k, int type, int w, int h, char *url, int url_n)
{
    char query[160], request[KYU_URL_N];
    KyuHttpResult response;
    KyuPage page;
    int rc;

    /* WRP's sample endpoint uses GIF as the base format. Ask the normal
     * page route for PNG or JPEG, without navigating to a different URL. */
    if (kyu_page_query(query, (int)sizeof(query), NULL, "St", w, h,
                       kyu_color_name(k->set.colors), kyu_capture_type(type),
                       kyu_zoom_name(k->set.zoom), k->set.quality,
                       kyu_type_is_jpeg(type))
            != 0
        || kyu_request_url(k->set.host, query, request, (int)sizeof(request)) != 0) {
        return -1;
    }
    kyu_http_result_clear(&response);
    rc = kyu_http_exchange(g_curl, request, NULL, NULL, speed_test_pump, k,
                           finder_curl_set_ca, &response);
    if (rc == 0) {
        if (response.code == 200) {
            kyu_parse_page(response.body, response.body_n, &page);
            rc = kyu_slice_url(k->set.host, page.img, 0, h, url, url_n);
        } else {
            rc = -1;
        }
    }
    kyu_http_result_free(&response);
    return rc;
}

static int
speed_test_decode(int type, int fmt, const KyuHttpResult *result)
{
    const unsigned char *data;
    unsigned char *rgba, *mono;
    KyuPic pic;
    int w, h;

    data = (const unsigned char *)result->body;
    if (result->body_n < 10) return FINDER_FALSE;
    if (fmt >= 0) {
        if (standard_fmt(data, result->body_n) != fmt
            || decode_view(data, result->body_n, fmt, &w, &h, &rgba, &mono) != 0) {
            return FINDER_FALSE;
        }
        pic_rgba_free(rgba);
        pic_block_free(mono);
        return FINDER_TRUE;
    }
    /* A server can send a fallback format. Time only the format we requested. */
    if (type == KYU_TYPE_AB8 && memcmp(data, "AB8", 3) != 0) return FINDER_FALSE;
    if (type != KYU_TYPE_AB8
        && (memcmp(data, "ABM", 3) != 0
            || (data[3] == '3') != (type == KYU_TYPE_ABM3))) {
        return FINDER_FALSE;
    }
    if (kyu_decode_picture(data, result->body_n, &pic) != 0) return FINDER_FALSE;
    kyu_pic_free(&pic);
    return FINDER_TRUE;
}

static void
speed_test(Kyu *k, int setup)
{
    static const int formats[KYU_TYPE_COUNT] = {
        [KYU_TYPE_AB8] = -1,          [KYU_TYPE_ABM] = -1,
        [KYU_TYPE_ABM3] = -1,         [KYU_TYPE_GIF] = PIC_FMT_GIF,
        [KYU_TYPE_PNG] = PIC_FMT_PNG, [KYU_TYPE_JPEG] = PIC_FMT_JPG};
    const PicCodec *codec;
    KyuHttpResult result;
    unsigned long started, ms, fastest;
    char ref[80], url[KYU_URL_N], detail[80];
    int w, h, type, fmt, best, rc, had_curl, cancelled, no_response, stb_held;

    if (k->set.host[0] == '\0' || k->busy || ui_get()->progress_open) return;
    k->busy = FINDER_TRUE;
    if (setup
        && ui_confirm(
               "Run a speed test to find the fastest image type for this server?",
               "Skip", "Run test")
               != 2) {
        k->busy = FINDER_FALSE;
        return;
    }
    had_curl = g_curl_held;
    if (curl_hold() != 0) {
        speed_test_unavailable();
        k->busy = FINDER_FALSE;
        return;
    }
    body_size(k->win, &w, &h);
    best = -1;
    fastest = 0;
    cancelled = FINDER_FALSE;
    stb_held = FINDER_FALSE;
    kyu_http_result_clear(&result);
    for (type = 0; type < KYU_TYPE_COUNT; type++) {
        fmt = formats[type];
        snprintf(detail, sizeof(detail), "Testing %s (%d of %d)", kyu_type_label(type),
                 type + 1, KYU_TYPE_COUNT);
        ui_progress_message(k, "Image speed test", detail, type, KYU_TYPE_COUNT, 1);
        if (ui_get()->progress.cancelled) {
            cancelled = FINDER_TRUE;
            break;
        }
        if (fmt >= 0 && !stb_held) {
            if (pic_codec_acquire(PIC_FMT_PNG, &codec) != 0) continue;
            stb_held = FINDER_TRUE;
        }
        if (type == KYU_TYPE_PNG || type == KYU_TYPE_JPEG) {
            rc = speed_test_capture(k, type, w, h, url, (int)sizeof(url));
            if (rc == 1 || ui_progress_cancelled()) {
                cancelled = FINDER_TRUE;
                break;
            }
            if (rc != 0) continue;
        } else {
            snprintf(ref, sizeof(ref), "archaic-test?w=%d&h=%d&c=%s", w, h,
                     kyu_color_name(kyu_capture_colors(type, k->set.colors)));
            if (kyu_resolve(k->set.host, ref, url, (int)sizeof(url)) != 0) break;
        }
        started = plat_msec();
        rc = kyu_http_exchange(g_curl, url, NULL, kyu_type_accept(type),
                               speed_test_pump, k, finder_curl_set_ca, &result);
        if (rc == 0 && result.code == 200 && speed_test_decode(type, fmt, &result)) {
            ms = plat_msec() - started;
            if (best < 0 || ms < fastest) {
                best = type;
                fastest = ms;
            }
        }
        no_response = rc < 0 && result.code == 0;
        kyu_http_result_free(&result);
        if (rc == 1 || ui_progress_cancelled()) {
            cancelled = FINDER_TRUE;
            break;
        }
        if (no_response) break;
    }
    if (!cancelled) {
        ui_progress_message(k, "Image speed test", "Finished", KYU_TYPE_COUNT,
                            KYU_TYPE_COUNT, 0);
    }
    ui_progress_end();
    if (stb_held) pic_codec_release(PIC_FMT_PNG);
    if (!had_curl) curl_drop();
    if (!cancelled && best < 0) {
        speed_test_unavailable();
    } else if (!cancelled) {
        snprintf(detail, sizeof(detail), "Fastest image type is %s (%lu ms). Apply it?",
                 kyu_type_label(best), fastest);
        if (ui_confirm(detail, "Keep current", "Apply") == 2 && best != k->set.type) {
            k->busy = FINDER_FALSE;
            apply_choice(k, CMD_KYU_TYPE_0 + best, !setup);
        }
    }
    k->busy = FINDER_FALSE;
}

static void
fill_sub(const char *const *labels, int count, int base)
{
    UiMenu *m;
    int i;

    m = &ui_get()->submenu;
    memset(m, 0, sizeof(*m));
    for (i = 0; i < count; i++) {
        menu_add_item(m, labels[i], 0, 0, 0, base + i);
    }
}

static void
sync_edit_menu(UiMenu *m, const Kyu *k, const UiTextField *field)
{
    int row, selected, send;

    selected = field != NULL && field->sel_a != field->sel_b;
    send = keys_send_enabled(k);
    for (row = 0; row < m->nitems; row++) {
        UiMenuItem *item;

        item = &m->items[row];
        switch (item->command) {
        case CMD_UNDO:
            item->disabled = field == NULL || field->undo_pos == 0;
            break;
        case CMD_REDO:
            item->disabled = field == NULL || field->undo_pos >= field->undo_count;
            break;
        case CMD_CUT:
        case CMD_COPY:
        case CMD_CLEAR:
            item->disabled = !selected;
            break;
        case CMD_PASTE:
            item->disabled = field == NULL && !send;
            break;
        case CMD_SELECT_ALL:
            item->disabled = field == NULL;
            break;
        case CMD_KYU_KEYS:
            item->disabled = !send;
            break;
        }
    }
}

void
kyu_sync_menu(void)
{
    UiState *ui;
    UiWindow *w;
    Kyu *k;
    int i, opt, file;

    ui = ui_get();
    w = front_page();
    k = w != NULL ? model_of(w) : NULL;
    opt = -1;
    file = -1;
    for (i = 0; i < ui->nmenus; i++) {
        UiMenu *m;
        int row;

        m = &ui->menus[i];
        if (strcmp(m->title, "Options") == 0) {
            opt = i;
        } else if (strcmp(m->title, "File") == 0) {
            file = i;
            continue;
        } else if (strcmp(m->title, "Edit") == 0) {
            sync_edit_menu(m, k, ui_active_edit_field(ui));
            continue;
        } else if (strcmp(m->title, "Navigate") != 0) {
            continue;
        }
        if (k == NULL) continue;
        for (row = 0; row < m->nitems; row++) {
            if (m->items[row].command == CMD_KYU_REFRESH) {
                m->items[row].disabled = !refresh_enabled(k);
            } else if (m->items[row].command == CMD_KYU_SPEED_TEST) {
                m->items[row].disabled = k->set.host[0] == '\0' || k->busy;
            }
        }
    }
    if (k != NULL && file >= 0 && ui->menus[file].nitems > 0) {
        ui->menus[file].items[0].disabled = !kyu_stats_ready(&k->stats);
    }
    if (k != NULL && opt >= 0) {
        UiMenu *m;

        m = &ui->menus[opt];
        if (m->nitems > 3) {
            m->items[3].disabled = !kyu_colors_enabled(k->set.type);
        }
        if (m->nitems > 5) {
            m->items[5].disabled = !kyu_type_is_jpeg(k->set.type);
        }
    }
    if (!ui->menu_sub) {
        if (k != NULL) {
            k->sub_item = -1;
        }
        return;
    }
    if (k == NULL || ui->menu_open != opt || ui->menu_sub_item == k->sub_item) {
        return;
    }
    k->sub_item = ui->menu_sub_item;
    if (ui->menu_sub_item == 2) {
        fill_sub(g_type_menu, KYU_TYPE_COUNT, CMD_KYU_TYPE_0);
    } else if (ui->menu_sub_item == 3) {
        fill_sub(g_color_menu, KYU_COLOR_COUNT, CMD_KYU_COLOR_0);
    } else if (ui->menu_sub_item == 4) {
        fill_sub(g_zoom_menu, KYU_ZOOM_COUNT, CMD_KYU_ZOOM_0);
    } else {
        memset(&ui->submenu, 0, sizeof(ui->submenu));
    }
    ui_menu_invalidate_open();
}

int
kyu_checked(int cmd)
{
    UiWindow *w;
    Kyu *k;

    w = front_page();
    k = w != NULL ? model_of(w) : NULL;
    if (k == NULL) {
        return -1;
    }
    if (cmd >= CMD_KYU_TYPE_0 && cmd < CMD_KYU_TYPE_0 + KYU_TYPE_COUNT) {
        return cmd == CMD_KYU_TYPE_0 + k->set.type;
    }
    if (cmd >= CMD_KYU_COLOR_0 && cmd < CMD_KYU_COLOR_0 + KYU_COLOR_COUNT) {
        return cmd == CMD_KYU_COLOR_0 + k->set.colors;
    }
    if (cmd >= CMD_KYU_ZOOM_0 && cmd < CMD_KYU_ZOOM_0 + KYU_ZOOM_COUNT) {
        return cmd == CMD_KYU_ZOOM_0 + k->set.zoom;
    }
    return -1;
}

int
kyu_shortcut(int key)
{
    if (key == UI_KEY_CONTROL_L) {
        return CMD_KYU_ADDRESS;
    }
    if (key == UI_KEY_CONTROL_R) {
        return CMD_KYU_RELOAD;
    }
    if (key == UI_KEY_F5) {
        return CMD_KYU_REFRESH;
    }
    if (key == UI_KEY_ALT_LEFT) {
        return CMD_KYU_BACK;
    }
    if (key == UI_KEY_CONTROL_I) {
        return CMD_KYU_STATS;
    }
    if (key == UI_KEY_CONTROL_K) {
        return CMD_KYU_KEYS;
    }
    if (key == UI_KEY_CONTROL_V) {
        return CMD_PASTE;
    }
    if (ui_active_edit_field(ui_get()) != NULL) {
        switch (key) {
        case UI_KEY_CONTROL_X:
            return CMD_CUT;
        case UI_KEY_CONTROL_C:
            return CMD_COPY;
        case UI_KEY_CONTROL_A:
            return CMD_SELECT_ALL;
        }
    }
    return CMD_NONE;
}

int
kyu_command(int cmd)
{
    UiWindow *w;
    Kyu *k;
    char quality[8];

    w = front_page();
    k = w != NULL ? model_of(w) : NULL;
    if (k == NULL || cmd == CMD_CLOSE) {
        return FINDER_FALSE;
    }
    if (cmd == CMD_KYU_STATS) {
        open_stats(k);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_SETTINGS) {
        open_settings(k);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_SPEED_TEST) {
        speed_test(k, FINDER_FALSE);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_ADDRESS) {
        set_focus(k, BTN_ADDR);
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_BACK) {
        activate(w, BTN_BACK);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_RELOAD) {
        activate(w, BTN_RELOAD);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_REFRESH) {
        activate(w, BTN_REFRESH);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_STOP) {
        do_stop(w);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_GO) {
        do_go(w);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_KEYS) {
        send_keyboard(w);
        return FINDER_TRUE;
    }
    if (cmd == CMD_PASTE) {
        paste_keyboard(w);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_QUALITY) {
        KyuSettings prev;

        if (!kyu_type_is_jpeg(k->set.type)) {
            return FINDER_TRUE;
        }
        snprintf(quality, sizeof(quality), "%d", k->set.quality);
        if (ui_prompt("JPEG quality (1-100)", "OK", quality, quality,
                      (int)sizeof(quality))
            != 1) {
            return FINDER_TRUE;
        }
        prev = k->set;
        if (kyu_settings_apply_line(&k->set, "quality", quality) != 0) {
            k->set = prev;
            return FINDER_TRUE;
        }
        if (save_settings(k) != 0) {
            k->set = prev;
            return FINDER_TRUE;
        }
        if (k->loaded) {
            page_action(w, KYU_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, NULL);
        }
        return FINDER_TRUE;
    }
    return apply_choice(k, cmd, FINDER_TRUE);
}

static int
open_window(void)
{
    Kyu *k;
    UiWindow *w;
    int slot, x, y;

    if (g_win != NULL && g_win->in_use) {
        ui_window_raise(slot_of(g_win));
        return slot_of(g_win);
    }
    k = (Kyu *)calloc(1, sizeof(*k));
    if (k == NULL) {
        ui_error("Cannot open Kyushiki.");
        return -1;
    }
    k->sub_item = -1;
    k->slice_y = -1;
    k->pend_y = -1;
    k->pend_w = -1;
    k->pend_h = -1;
    kyu_stats_clear(&k->stats);
    load_settings(k);
    app_cascade_point(440, 280, &x, &y);
    slot = app_window_create(UI_WK_DOCUMENT, "Kyushiki", x, y, 440, 280);
    if (slot < 0 || app_module_bind_window(slot) != 0) {
        if (slot >= 0) {
            ui_window_destroy(slot);
        }
        free(k);
        return -1;
    }
    w = &ui_get()->windows[slot];
    k->win = w;
    w->model = k;
    w->min_w = 320;
    w->min_h = 140;
    w->context_tag = HELP_KYUSHIKI;
    w->fixed_top = UI_INFOSTRIP_H;
    w->fixed_bottom = UI_SCROLL_W;
    w->content_cursor = UI_CUR_NORMAL;
    w->scroll_vertical_only = 1;
    w->draw_header = draw_header;
    w->draw_footer = draw_status;
    w->draw_content = draw_content;
    ui_window_set_input(w, events);
    ui_window_set_key_input(w, capture);
    w->edit_field = edit_field;
    w->ibeam_at = ibeam;
    w->cursor_at = page_cursor;
    ui_field_set(k->address, &k->field, "", FINDER_FALSE, (int)sizeof(k->address));
    ui_field_set_face(&k->field, UI_FONT_PC6X8);
    k->field.cell_w = 6;
    k->field.cell_h = 8;
    set_focus(k, BTN_BODY);
    g_win = w;
    measure(w);
    ui_invalidate_window(w);
    if (k->set.host[0] == '\0') {
        open_settings(k);
    }
    return slot;
}

static void
run_settled(UiWindow *w)
{
    Kyu *k;
    int bw, bh;

    k = model_of(w);
    if (k == NULL || !k->loaded) {
        return;
    }
    if (view_held(w)) {
        consider_work(w);
        return;
    }
    body_size(w, &bw, &bh);
    if (k->busy) {
        if (bw != k->sent_w || bh != k->sent_h) {
            k->want_resize = FINDER_TRUE;
        } else if (w->scroll_y != k->slice_y) {
            k->want_slice = FINDER_TRUE;
        }
        return;
    }
    if (bw != k->sent_w || bh != k->sent_h) {
        k->pend_w = bw;
        k->pend_h = bh;
        page_action(w, KYU_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, NULL);
        return;
    }
    if (w->scroll_y != k->slice_y) {
        k->pend_y = w->scroll_y;
        fetch_slice(w, plat_msec());
    }
}

static void
kyu_loop(void *state, const DfAppWorkEvent *ev)
{
    (void)state;
    if (ev == NULL || ev->size < sizeof(*ev) || g_win == NULL || !g_win->in_use) {
        return;
    }
    if (ev->token == TOK_SLICE || ev->token == TOK_SIZE) {
        run_settled(g_win);
    } else if (ev->token == TOK_TYPE) {
        typing_due(g_win, ev->now_ms);
    }
}

static int32_t
kyu_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    if (host == NULL || host->size < sizeof(*host) || state == NULL
        || host->subscribe_events == NULL
        || host->subscribe_events(app, DF_APP_EVENT_GROUP_DISPLAY) != DF_APP_OK
        || kyu_register_menus() != 0
        || app_module_set_bound_close(NULL, dispose) != 0) {
        return DF_APP_ERROR;
    }
    APP_ALLOC_BIND(app);
    *state = NULL;
    return DF_APP_OK;
}

static int32_t
kyu_event(void *state, const DfAppEvent *ev)
{
    Kyu *k;

    (void)state;
    if (ev == NULL || ev->size < sizeof(*ev)
        || ev->kind != DF_APP_EVENT_DISPLAY_DID_CHANGE) {
        return DF_APP_UNHANDLED;
    }
    k = model_of(g_win);
    if (k != NULL && (k->img_kind == IMG_MAPPED || k->img_kind == IMG_INDEX)) {
        /* The old display's palette references disappeared with the mode. */
        memset(k->held_colors, 0, sizeof(k->held_colors));
        free_image(k);
        k->slice_y = -1;
        k->pend_y = -1;
        ui_invalidate_window(g_win);
    }
    return DF_APP_HANDLED;
}

static int32_t
open_request(void *state, const DfAppOpenRequest *request)
{
    (void)state;
    if (request == NULL || request->size < sizeof(*request)) {
        return DF_APP_ERROR;
    }
    return open_window() >= 0 ? DF_APP_OK : DF_APP_ERROR;
}

static void
kyu_shutdown(void *state)
{
    (void)state;
    if (g_win != NULL && g_win->in_use) {
        ui_window_destroy(slot_of(g_win));
    }
    APP_ALLOC_BIND(0);
}

#ifdef FINDER_APP_DXE
const DfAppApiV1 finder_app_v1 =
#else
const DfAppApiV1 kyushiki_app_v1 =
#endif
    {sizeof(DfAppApiV1),
     DF_APP_ABI_MAJOR,
     DF_APP_ABI_MINOR,
     kyu_init,
     open_request,
     kyu_event,
     NULL,
     kyu_loop,
     NULL,
     NULL,
     kyu_shutdown};
