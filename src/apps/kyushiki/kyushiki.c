#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "apps/help/topics.h"
#include "apps/kyushiki/internal.h"
#include "apps/kyushiki/bookmarks.h"
#include "apps/kyushiki/kyu_profiles.h"
#include "apps/kyushiki/prp_picture.h"
#include "apps/kyushiki/prp_swap.h"
#include "apps/kyushiki/kyu_pixels.h"
#include "apps/kyushiki/kyu_debug.h"
#include "apps/kyushiki/prp_download.h"
#include "apps/kyushiki/prp_transport.h"
#include "apps/kyushiki/wrp_http.h"
#include "apps/kyushiki/wrp_picfmt.h"
#include "apps/kyushiki/wrp_proto.h"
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
    BTN_FORWARD,
    BTN_RELOAD,
    BTN_REFRESH,
    BTN_BOOKMARK,
    BTN_ADDR,
    BTN_GO,
    BTN_KB,
    BTN_FIND,
    BTN_PREV,
    BTN_NEXT,
    BTN_CLEAR,
    BTN_COUNT
};

enum { IMG_NONE = 0, IMG_INDEX, IMG_ABM, IMG_MAPPED, IMG_MONO };

_Static_assert(sizeof(UiColor) == 4, "Mapped pixels reuse the RGBA buffer");

enum { FORM_SETTINGS = 0, FORM_STATS = 1, FORM_INPUT };
enum {
    INPUT_BUTTON,
    INPUT_COUNT,
    INPUT_KEY,
    INPUT_SHIFT,
    INPUT_CTRL,
    INPUT_ALT,
    INPUT_META
};

static const char *const input_buttons[] = {"Left", "Middle", "Right"};
static const char *const input_counts[] = {"Single", "Double", "Triple"};
static const char *const input_keys[] = {
    "Pointer", "enter",  "backspace", "tab",  "escape", "up",     "down",  "left",
    "right",   "pageup", "pagedown",  "home", "end",    "delete", "space", "shift",
    "ctrl",    "alt",    "meta",      "a",    "b",      "c",      "d",     "e",
    "f",       "g",      "h",         "i",    "j",      "k",      "l",     "m",
    "n",       "o",      "p",         "q",    "r",      "s",      "t",     "u",
    "v",       "w",      "x",         "y",    "z",      "0",      "1",     "2",
    "3",       "4",      "5",         "6",    "7",      "8",      "9"};
static const char *const input_mods[] = {"Shift", "Ctrl", "Alt", "Meta"};

enum { STATUS_DEFER = 0, STATUS_NOW = 1, STATUS_PACE = 2 };

enum {
    FORM_PROTOCOL = 0,
    FORM_DOWN,
    FORM_BROWSE,
    FORM_HOST,
    FORM_REFRESH,
    FORM_LEVEL,
    FORM_TLS,
    FORM_POLICY,
    FORM_UPDATES,
    FORM_MOUSE,
    FORM_DEBOUNCE,
    FORM_INACTIVE,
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
static const char *const protocols[] = {"Web Rendering Proxy (WRP)",
                                        "Page Render Protocol (PRP)"};

static const char *const policies[] = {"Allow", "Block", "Same page"};
static const char *const levels[] = {"Level 1", "Level 2"};

enum { LEVEL_COUNT = sizeof(levels) / sizeof(*levels) };

typedef struct Btn {
    int x, y, w, h;
} Btn;

typedef struct Kyu Kyu;

/* Each action follows offset bytes of the pending printable text. */
typedef struct {
    size_t offset;
    PrpAction action;
    unsigned modifiers;
    char name[10];
    int x, y;
} PrpInputAction;

typedef struct KyuForm {
    Kyu *owner;
    int which;
    int focus;
    int pressed;
    int inside;
    int prp, tls, level, hilite, opening, armed;
    int preference[FORM_COUNT];
    char rate_label[20];
    int top, rows, input[3], page_id;
    unsigned generation;
    unsigned modifiers;
    char host[2][UI_FIELD_N];
    char download[UI_FIELD_N];
    char refresh[8];
    UiTextField host_f[2], down_f, ref_f;
} KyuForm;

/* Bound DOS memory even when a server announces a very large MAP. */
enum { PRP_CURSOR_LIMIT = 4096, PRP_SCROLL_IDLE_MS = 1000 };

typedef struct {
    PrpArea rect;
    int id;
    char *type, *href;
} PrpHit;

typedef struct {
    PrpHit *areas;
    size_t text_bytes;
    int count, capacity;
} PrpCursorMap;

typedef struct {
    int id, used, loaded, draft, push, finding;
    /* Navigation belongs to this tab, even if a push changes the selection. */
    PrpAction pending[8];
    int pending_count, pending_find;
    char destination[KYU_URL_N];
    uint32_t elapsed;
    char address[KYU_URL_N];
    PrpImage staged, displayed;
    UiBox damage;
    char query[UI_FIELD_N], searched[UI_FIELD_N];
    PrpPage snapshot;
    PrpPicture picture;
    PrpSwapFile *file;
    uint32_t slot_generation, selected;
    int swap_failed, recover, requested_full, preview_pending;
    PrpTransfer upload;
    unsigned chooser, challenge;
    char realm[UI_MSG_N];
    PrpCursorMap cursors, staged_cursors;
    KyuPixels stage_pixels;
    unsigned char *stage_mono;
    int stage_w, stage_h;
    int img_kind;
    int img_w, img_h;
    WrpPic pic;
    KyuPixels pixels;
    UiColor *palette;
    unsigned char held_colors[256];
    int dither;
    unsigned char *mono;
} KyuView;

typedef struct {
    int physical, button, count, page, pending, armed;
    int left, top, width, height, x, y, sent_x, sent_y, sent;
    unsigned modifiers, sent_modifiers;
    uint32_t last;
    struct {
        int x, y, count;
        uint32_t time;
    } clicks[3];
} PrpPointer;

typedef struct PrpWheel {
    int x, y, dx, dy;
    struct PrpWheel *next;
} PrpWheel;

struct Kyu {
    PrpWheel *wheel_head, *wheel_tail;
    PrpPointer pointer;
    KyuView views[PRP_PAGE_LIMIT], *view;
    PrpSwap swap;
    KyuView *job;
    uint32_t slot_serial, selection_serial, display_serial;
    int swap_warning;
    int download_page, menu_ids[PRP_PAGE_LIMIT];
    UiTabHit tab_press;
    UiTextField find_field;
    UiWindow *win;
    UiWindow *settings;
    UiWindow *stats_win;
    WrpSettings set;
    PrpSettings profile;
    PrpTransport transport;
    int display_resuming;
    int page_command, command_page;
    int pending_image, pending_zoom;
    PrpDownload download;
    KyuView *uploading;
    const char *upload_problem;
    unsigned request_serial;
    char requester[160];
    int declined, progress;
    const char *transfer_status;
    int prp;
    int remote_focus, testing, samples;
    unsigned generation;
    uint32_t token, settled, started;
    int prp_scroll_x, prp_scroll_y, prp_scroll_pending;
    uint32_t prp_scroll_due;
    char results[180];
    PrpView sample_view;
    const char *fastest_format;
    uint32_t fastest_ms;
    char submitted[KYU_URL_N];
    char clipped[KYU_URL_N];
    WrpPage page;
    WrpStats stats;
    char address[KYU_URL_N];
    char nav[KYU_URL_N];
    UiTextField field;
    UiLongHistory address_history;
    int focus;
    int pressed;
    int inside;
    int busy;
    /* Stays set between the page and its picture so the cursor does not flash. */
    int loading;
    int stop_req;
    int sent_w, sent_h;
    int pend_w, pend_h, pend_y;
    int slice_y;
    int want_slice;
    int want_resize;
    int stb_held, jpeg_held;
    /* Characters shown since the page last changed, and the part not sent yet. */
    char keys_echo[KYU_KEYS_N + 1];
    char keys_pending[KYU_KEYS_N + 1];
    uint32_t prp_type_due;
    PrpInputAction input_actions[16];
    size_t input_count;
    int keys_defer;
    int keys_return;
    uint32_t typing_until;
    unsigned typing_seconds;
    /* Key posts must not replace the Downloading line. */
    int keys_quiet;
    char notice[sizeof(((PrpSession *)0)->error)];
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

static const char *const prp_types[] = {"png", "jpeg", "gif"};
static const char *const prp_colors[] = {"full", "2", "16", "216", "256"};
static const char *const prp_dithers[] = {"Nearest", "Floyd-Steinberg", "Ordered"};
static const char *const g_type_menu[WRP_TYPE_COUNT] = {"AB8", "ABM", "ABM3",
                                                        "GIF", "PNG", "JPEG"};

static const char *const wrp_palettes[WRP_PALETTE_COUNT] = {"2", "16", "216", "256"};
static const char *const wrp_dithers[WRP_DITHER_COUNT] = {"None", "All", "Photos only"};

static const char *const g_zoom_menu[WRP_ZOOM_COUNT] = {"0.7", "0.8", "0.9", "1.0",
                                                        "1.1", "1.2", "1.3"};

static void destroy_form(UiWindow **slot);
static void reset_page(Kyu *k);
static void set_address(Kyu *k, const char *url);
static void prp_run(Kyu *k, uint32_t now);
static void prp_apply_options(Kyu *k, uint32_t now);
static void prp_page_action(Kyu *k, int command, int id);
static void prp_sync_pages(Kyu *k, UiMenu *menu);
static int prp_start(Kyu *k, const PrpResume *saved, const char *target, uint32_t now);
static void prp_mouse_tick(Kyu *k, uint32_t now);
static void prp_pointer_reset(Kyu *k);
static int prp_wheel(UiWindow *w, int mx, int my, int dx, int dy);
static void prp_go(Kyu *k);
static void prp_disconnect(Kyu *k);

static void wrp_page_action(UiWindow *w, int action, const char *url, const char *fn);
static int wrp_speed_test_pump(void *ctx, long now, long total);
static int wrp_download_pump(void *ctx, long dl_now, long dl_total);
static void wrp_after_request(UiWindow *w);
static void wrp_send_pending(UiWindow *w);
static void wrp_send_return(UiWindow *w);
static void wrp_typing_due(UiWindow *w, uint32_t now);
static int wrp_queue_typing(Kyu *k, const UiInputEvent *ev);
static void form_dispose(UiWindow *w);
static void open_settings(Kyu *k);
static void open_stats(Kyu *k);
static void free_image(KyuView *v);
static void wrp_speed_test(Kyu *k, int setup);

static Kyu *
model_of(UiWindow *w)
{
    if (w == NULL || !w->in_use || w->model == NULL) {
        return NULL;
    }
    return (Kyu *)w->model;
}

int
kyu_prp_selected(void)
{
    Kyu *k = model_of(g_win);
    return k && k->prp;
}

static int
kyu_level2(void)
{
    Kyu *k = model_of(g_win);

    return k && k->prp && k->profile.level == 2;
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
    /* Bound child windows keep the browser menu. */
    k = model_of(g_win);
    if (k != NULL
        && (active == k->stats_win || active == kyu_debug_window()
            || active == kyu_books_window())) {
        return g_win;
    }
    return NULL;
}

static int
slot_of(const UiWindow *w)
{
    return (int)(w - ui_get()->windows);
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
prp_pending(const Kyu *k)
{
    return k->page_command || k->view->pending_count || k->view->pending_find
           || k->pending_image || k->pending_zoom;
}

static int
prp_can_stop(const Kyu *k)
{
    return k->loading
           || (k->transport.attached
               && (prp_pending(k) || !prp_ready(&k->transport.session)));
}

static int
prp_has_page(const Kyu *k)
{
    return k->transport.session.state == PRP_ACTIVE && k->view->loaded && !k->testing;
}

static int
keys_enabled(const Kyu *k)
{
    if (k && k->prp) {
        return prp_has_page(k) && !k->view->file && !k->view->recover
               && k->view->snapshot.focus >= 0 && !k->loading;
    }
    return k != NULL && wrp_keys_allowed(k->page.kb);
}

static int
keys_send_enabled(const Kyu *k)
{
    return keys_enabled(k) && !k->busy
           && (k->prp ? k->focus != BTN_ADDR && k->focus != BTN_FIND
                      : k->set.host[0] != '\0');
}

static int
page_ready(const Kyu *k)
{
    if (k->prp) {
        return k->view->loaded && !k->view->file && !k->view->preview_pending
               && !k->view->recover && !k->view->pending_count
               && prp_ready(&k->transport.session) && !k->testing;
    }
    return !k->prp && k->view->loaded && !k->busy && k->set.host[0] != '\0'
           && (k->page.landed[0] != '\0' || k->nav[0] != '\0');
}

static int
page_selection(const Kyu *k)
{
    return k && k->prp && (k->transport.session.features & PRP_F_SELECTION)
           && ui_get()->active_win == slot_of(k->win) && k->focus == BTN_BODY;
}

static int
selection_ready(const Kyu *k)
{
    return page_selection(k) && !k->busy && !prp_pending(k) && page_ready(k);
}

static int
button_enabled(const Kyu *k, int part)
{
    if (part == BTN_BOOKMARK) return kyu_books_ready() && kyu_current_url();
    if (part >= BTN_FIND) {
        return k->view->finding && (part == BTN_FIND || prp_has_page(k));
    }
    if (k->prp) {
        if (part == BTN_GO) {
            return !k->testing && k->transport.session.state != PRP_CLOSING;
        }
        if (part == BTN_FORWARD) {
            return prp_has_page(k) && k->view->snapshot.forward;
        }
        if (part == BTN_BACK) {
            return prp_has_page(k) && k->view->snapshot.back;
        }
        if (part == BTN_RELOAD) {
            return prp_has_page(k);
        }
        if (part == BTN_REFRESH) {
            return k->loading || prp_has_page(k);
        }
        if (part == BTN_KB) {
            return keys_enabled(k);
        }
        return FINDER_TRUE;
    }
    if (part == BTN_FORWARD) return FINDER_FALSE;
    if (part == BTN_KB) return keys_enabled(k);
    if (part == BTN_REFRESH) return k->loading || page_ready(k);
    return FINDER_TRUE;
}

static void
layout(UiWindow *w, Btn *b)
{
    int x, y, width, height, cursor, gap, i;

    ui_window_content_rect(w, &x, &y, &width, &height);
    gap = 4;
    cursor = x + gap;
    y += TOOL_Y;
    width = w->w - 2 * UI_FRAME;
    for (i = BTN_BACK; i <= BTN_BOOKMARK; i++) {
        b[i] = (Btn){cursor, y - 2, 23, 15};
        cursor += 23 + gap;
    }
    b[BTN_KB] = (Btn){x + width - gap - 28, y, 28, CONTROL_H};
    b[BTN_GO] = (Btn){b[BTN_KB].x - gap - 28, y, 28, CONTROL_H};
    b[BTN_ADDR] = (Btn){cursor, y, b[BTN_GO].x - gap - cursor, CONTROL_H};
    if (b[BTN_ADDR].w < 20) {
        b[BTN_ADDR].w = 20;
    }
    b[BTN_BODY] = (Btn){0, 0, 0, 0};
    y += UI_INFOSTRIP_H + (kyu_level2() ? UI_TAB_H : 0);
    b[BTN_CLEAR] = (Btn){x + width - 50, y, 46, CONTROL_H};
    b[BTN_NEXT] = (Btn){x + width - 158, y, 40, CONTROL_H};
    b[BTN_PREV] = (Btn){x + width - 226, y, 64, CONTROL_H};
    b[BTN_FIND] = (Btn){x + 46, y, width - 276, CONTROL_H};
}

static int
hit_button(UiWindow *w, int mx, int my)
{
    Btn b[BTN_COUNT];
    int i;

    layout(w, b);
    for (i = BTN_BACK; i < (model_of(w)->view->finding ? BTN_COUNT : BTN_FIND); i++) {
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
    k->find_field.focused = part == BTN_FIND;
}

static void
prp_find_field(Kyu *k, int select)
{
    char *text = k->view->query;

    ui_field_set(text, &k->find_field, text, select, UI_FIELD_N);
    ui_field_set_face(&k->find_field, UI_FONT_PC6X8);
    k->find_field.cell_w = 6;
    k->find_field.cell_h = 8;
    k->find_field.focused = k->focus == BTN_FIND;
}

static void
prp_find_reset(Kyu *k, KyuView *v)
{
    v->pending_find = 0;
    v->query[0] = v->searched[0] = 0;
    if (k->view->finding && k->view == v) {
        prp_find_field(k, FINDER_FALSE);
    }
}

static void
prp_display_text(char *dst, size_t size, const char *text)
{
    size_t n = 0;

    while (*text && n + 1 < size) {
        unsigned char c = *text++;

        if ((c & 192) != 128) {
            dst[n++] = c >= 32 && c < 127 ? (char)c : '?';
        }
    }
    dst[n] = 0;
}

static void
prp_caption(UiWindow *w, const char *title)
{
    static const char suffix[] = " - Kyushiki";
    char text[UI_TITLE_N];
    size_t n;
    int space;

    prp_display_text(text, sizeof(text) - sizeof(suffix) + 1, title);
    n = strlen(text);
    space = w->w - (w->has_zoom ? 64 : 48) - 12 - ui_text_width(suffix);
    while (n && ui_text_width(text) > space) {
        text[--n] = 0;
    }
    strcpy(w->title, n ? strcat(text, suffix) : "Kyushiki");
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
    w->fixed_top = UI_INFOSTRIP_H + (k->view->finding ? UI_INFOSTRIP_H : 0)
                   + (k->prp && k->profile.level == 2 ? UI_TAB_H : 0);
    w->fixed_top_rule = k->prp && k->profile.level == 2 && !k->view->finding
                            ? UI_HEADER_CUSTOM
                            : UI_HEADER_DOUBLE;
    w->on_wheel = k->prp ? prp_wheel : NULL;
    w->footer_scroll_left = k->prp ? 136 : 0;
    /* Reserve the vertical bar before the first request so SIZE cannot change VIEW. */
    w->has_scroll = FINDER_TRUE;
    w->scroll_horizontal_only = FINDER_FALSE;
    w->scroll_vertical_only = FINDER_TRUE;
    body_size(w, &bw, &bh);
    if (k->prp) {
        const PrpPage *p = &k->view->snapshot;
        int scroll = k->view->loaded && k->transport.session.scroll && p->scrollable;
        int horizontal = scroll && p->width > bw;

        prp_caption(w, k->view->loaded ? p->title : "");
        w->scroll_vertical_only = !horizontal;
        w->content_w = horizontal ? p->width : bw;
        w->content_h = scroll && p->height > bh ? p->height : bh;
        if (w->scroll_x > w->content_w - bw) {
            w->scroll_x = w->content_w - bw;
        }
        if (w->scroll_y > w->content_h - bh) {
            w->scroll_y = w->content_h - bh;
        }
        return;
    }
    w->content_w = bw;
    if (k->view->loaded && k->page.total_h > bh) {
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
wrp_arm_view(Kyu *k, int token, int delay, int bw, int bh, int y)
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
wrp_consider_work(UiWindow *w)
{
    Kyu *k;
    int bw, bh, held, size_changed, scroll_changed, kind;

    k = model_of(w);
    if (k == NULL || k->prp || !k->view->loaded) {
        return;
    }
    body_size(w, &bw, &bh);
    held = view_held(w);
    size_changed = bw != k->sent_w || bh != k->sent_h;
    scroll_changed = w->scroll_y != k->slice_y;
    kind = wrp_plan_view(held, k->busy, size_changed, scroll_changed);
    if (kind == WRP_VIEW_IDLE) {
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
    if (kind == WRP_VIEW_PARK) {
        /* The release paints the final size or row. Drop a request armed mid-drag. */
        if (size_changed) {
            wrp_arm_view(k, TOK_SIZE, (int)wrp_view_delay(kind), -1, -1, 0);
        } else {
            wrp_arm_view(k, TOK_SLICE, (int)wrp_view_delay(kind), 0, 0, -1);
        }
        return;
    }
    if (kind == WRP_VIEW_RECAPTURE) {
        if (bw != k->pend_w || bh != k->pend_h) {
            wrp_arm_view(k, TOK_SIZE, (int)wrp_view_delay(kind), bw, bh, 0);
        }
        return;
    }
    if (w->scroll_y != k->pend_y) {
        wrp_arm_view(k, TOK_SLICE, (int)wrp_view_delay(kind), 0, 0, w->scroll_y);
    }
}

static void
free_image(KyuView *v)
{
    unsigned i;

    for (i = 0; i < sizeof(v->held_colors); i++) {
        if (v->held_colors[i]) {
            ui_color_release(i);
        }
    }
    memset(v->held_colors, 0, sizeof(v->held_colors));
    wrp_pic_free(&v->pic);
    pic_block_free(v->pixels.data);
    free(v->palette);
    pic_block_free(v->mono);
    v->pixels = (KyuPixels){0};
    v->palette = NULL;
    v->mono = NULL;
    if (v->picture.storage == PRP_PIC_RAM) {
        v->picture.storage = PRP_PIC_NONE;
        prp_picture_invalidate(&v->picture);
    }
    v->img_kind = IMG_NONE;
    v->img_w = 0;
    v->img_h = 0;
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
wrp_cancel_typing(Kyu *k)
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
        kyu_copy_text(k->bar, (int)sizeof(k->bar), next);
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
    if (*k->notice) {
        k->notice[0] = 0;
        ui_invalidate_window(k->win);
    }
    ui_invalidate(k->win->x, k->win->y + UI_FRAME + UI_TITLEBAR_H, k->win->w,
                  UI_INFOSTRIP_H);
    status_set(k, KYU_BAR_DOWNLOADING, NULL, STATUS_NOW);
    pointer_refresh();
}

/* The picture request follows at once. Leave the progress cursor drawn. */
static void
wrp_load_gap(Kyu *k)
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
        ui_invalidate(k->win->x, k->win->y + UI_FRAME + UI_TITLEBAR_H, k->win->w,
                      UI_INFOSTRIP_H);
        pointer_refresh();
    }
}

static int
wrp_pump(void *ctx, long dl_now, long dl_total)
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
        if (ev.type == UI_INPUT_KEY && wrp_queue_typing(k, &ev)) {
            k->keys_defer = FINDER_TRUE;
            invalidate_footer(k);
            continue;
        }
        if (ev.type == UI_INPUT_BUTTON && ev.button == UI_BUTTON_LEFT_DOWN
            && k->win != NULL) {
            layout(k->win, b);
            if (ui_in_rect(ev.x, ev.y, b[BTN_REFRESH].x, b[BTN_REFRESH].y,
                           b[BTN_REFRESH].w, b[BTN_REFRESH].h)) {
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
wrp_release_response(WrpHttpResult *result)
{
    wrp_http_result_free(result);
    log_memory("response released");
}

static int
wrp_exchange_pump(Kyu *k, const char *url, const char *post, const char *accept,
                  WrpHttpPump fn, WrpHttpResult *out)
{
    int err;

    log_memory("before request");
    err = curl_hold();
    if (err != 0) {
        return -1;
    }
    k->stop_req = FINDER_FALSE;
    kyu_debug_request(FINDER_FALSE, url, post);
    err = wrp_http_exchange(g_curl, url, post, accept, fn, k, finder_curl_set_ca, out);
    if (kyu_debug_window()) {
        char msg[100];
        const char *type = strstr(out->content_type, "text/html") ? "text/html"
                           : strstr(out->content_type, "image/")  ? "image"
                                                                  : "data";

        snprintf(msg, sizeof(msg), "HTTP %ld %s %ld bytes%s", out->code, type,
                 out->body_n, err ? " (failed)" : "");
        kyu_debug(FINDER_FALSE, KYU_IN, msg);
    }
    log_memory("response received");
    return err;
}

static int
wrp_exchange(Kyu *k, const char *url, const char *post, const char *accept,
             WrpHttpResult *out)
{
    return wrp_exchange_pump(k, url, post, accept, wrp_pump, out);
}

/* Keep the normal frame so Restore also works after a maximized launch. */
static void
save_window(const UiWindow *w)
{
    AppStorage store = {0};
    char buf[64];

    snprintf(buf, sizeof(buf), "%d,%d,%d,%d,%d", w->zoomed ? w->rest_x : w->x,
             w->zoomed ? w->rest_y : w->y, w->zoomed ? w->rest_w : w->w,
             w->zoomed ? w->rest_h : w->h, w->zoomed);
    if (app_storage_set(&store, KYU_ID, "window", buf)
        || app_storage_commit(&store, KYU_ID)) {
        plat_log("Cannot save Kyushiki window settings.");
    }
    app_storage_dispose(&store);
}

static int
load_window(int *x, int *y, int *width, int *height)
{
    AppStorage store = {0};
    char buf[64], *p = buf, *end;
    int fields[5], i, found;
    long value;

    found = app_storage_get(&store, KYU_ID, "window", buf, sizeof(buf));
    app_storage_dispose(&store);
    if (found != 1) return FINDER_FALSE;
    for (i = 0; i < 5; i++) {
        value = strtol(p, &end, 10);
        if (p == end || value < 0 || value > SHRT_MAX
            || *end != (i == 4 ? '\0' : ',')) {
            return FINDER_FALSE;
        }
        fields[i] = (int)value;
        p = end + 1;
    }
    if (!fields[2] || !fields[3] || fields[4] > 1) return FINDER_FALSE;
    *x = fields[0];
    *y = fields[1];
    *width = fields[2];
    *height = fields[3];
    return fields[4];
}

static int
save_settings(Kyu *k)
{
    if (kyu_profiles_save(&k->set, &k->profile, k->prp)) {
        ui_error("Cannot save Kyushiki settings.");
        return -1;
    }
    return 0;
}

static void
load_settings(Kyu *k)
{
    UiColorMode mode;
    int result;

    ui_get_color_mode(&mode);
    result = kyu_profiles_load(&k->set, &k->profile, &k->prp, mode.colors);
    if (result) {
        ui_error(result == -2 ? "Cannot migrate Kyushiki settings. Save to retry."
                              : "Cannot read Kyushiki settings.");
    }
}

static void
wrp_note_stats_image(Kyu *k, const char *format, long bytes)
{
    kyu_copy_text(k->stats.format, WRP_STAT_N, format);
    k->stats.image_bytes = bytes;
    kyu_copy_text(k->stats.image, KYU_URL_N, k->page.img);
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

/* A full indexed palette rejects colors outside MGRX's matching tolerance.
 * Fall back to the nearest reserved EGA color without acquiring a new cell. */
static UiColor
prp_ega_color(int r, int g, int b)
{
    int i, best = 0, distance = INT_MAX;

    for (i = 0; i < 16; i++) {
        int base = (i & 8) ? 85 : 0;
        int dr = r - base - ((i & 4) ? 170 : 0);
        int dg = g - base - (i == 6 ? 85 : (i & 2) ? 170 : 0);
        int db = b - base - ((i & 1) ? 170 : 0);
        int error = dr * dr + dg * dg + db * db;

        if (error < distance) {
            best = i;
            distance = error;
        }
    }
    return icons_ega(best);
}

static UiColor
map_color(KyuView *v, const unsigned char *rgb, int x, int y, int indexed)
{
    UiColor color;
    int t;

    /* Keep pure ink and paper identical across mapped and packed PRP frames. */
    if (v->used && rgb[0] == rgb[1] && rgb[1] == rgb[2]) {
        if (!rgb[0]) return ui_hw_black();
        if (rgb[0] == 255) return ui_hw_white();
    }
    t = v->dither ? (g_bayer[y & 3][x & 3] - 8) * 8 : 0;
    if (!ui_color_acquire(clamp8(rgb[0] + t), clamp8(rgb[1] + t), clamp8(rgb[2] + t),
                          &color)) {
        if (v->used && indexed) {
            return prp_ega_color(clamp8(rgb[0] + t), clamp8(rgb[1] + t),
                                 clamp8(rgb[2] + t));
        }
        return ui_hw_black();
    }
    if (indexed && color < sizeof(v->held_colors)) {
        /* Keep one palette reference per cell for this slice. */
        if (v->held_colors[color]) {
            ui_color_release(color);
        } else {
            v->held_colors[color] = 1;
        }
    }
    return color;
}

static void
map_pixels(KyuView *v, KyuPixels *dst, int stride, unsigned char *rgba, int w, int h,
           int indexed, int left, int top)
{
    uint32_t previous[16], rgb;
    UiColor mapped[16];
    int x, y, phase;

    /* Flat regions of a page repeat the same RGB value at each dither position. */
    memset(previous, 0xff, sizeof(previous));
    pic_over_white(rgba, w, h);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            long at;
            const unsigned char *p;

            at = (long)y * w + x;
            p = rgba + 4 * at;
            phase = v->dither ? 4 * (y & 3) + (x & 3) : 0;
            rgb = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
            if (previous[phase] != rgb) {
                previous[phase] = rgb;
                mapped[phase] = map_color(v, p, left + x, top + y, indexed);
            }
            kyu_pixel_set(dst, (top + y) * stride + left + x, mapped[phase]);
        }
    }
}

static void
draw_image(UiWindow *w)
{
    Kyu *k;
    UiColor black, white;
    int sx, sy, sw, sh, y, x, bpl, dx, dy, y0, y1, x0, x1, cx1, cy1, cx2, cy2;

    k = model_of(w);
    ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
    if (sw < 1 || sh < 1) {
        return;
    }
    ui_fill_rect(sx, sy, sx + sw - 1, sy + sh - 1, ui_hw_white());
    if (k->view->file) return;
    black = k->prp ? ui_hw_black() : ui_color_black();
    white = k->prp ? ui_hw_white() : ui_color_white();
    dx = dy = 0;
    if (ui_live_scroll()) {
        if (k->prp && !k->view->recover
            && k->view->snapshot.id == k->transport.session.page.id) {
            /* The displayed frame stays anchored to its completed SIZE. */
            dx = w->scroll_x - k->view->snapshot.x;
            dy = w->scroll_y - k->view->snapshot.y;
        } else if (!k->prp && k->slice_y >= 0) {
            dy = w->scroll_y - k->slice_y;
        }
    }
    /* The window compositor clips to both the dirty region and the viewport. */
    ui_clip_get(&cx1, &cy1, &cx2, &cy2);
    if (dx > -sw && dx < k->view->img_w && dy > -sh && dy < k->view->img_h
        && ui_clip_span(sx - dx, 0, k->view->img_w, cx1, cx2, &x0, &x1)
        && ui_clip_span(sy - dy, 0, k->view->img_h, cy1, cy2, &y0, &y1)) {
        bpl = (k->view->img_w + 7) / 8;
        for (y = y0; y < y1; y++) {
            const UiColor *row;
            long start;

            start = (long)y * k->view->img_w;
            row = g_row;
            if (k->view->img_kind == IMG_MAPPED) {
                const KyuPixels *pixels = &k->view->pixels;

                if (pixels->bits == 32) {
                    row = (const UiColor *)pixels->data + start + x0;
                } else {
                    for (x = x0; x < x1; x++) {
                        g_row[x - x0] = kyu_pixel_get(pixels, start + x);
                    }
                }
            } else {
                for (x = x0; x < x1; x++) {
                    if (k->view->img_kind == IMG_ABM) {
                        int bit;

                        bit = k->view->pic.pix[(long)y * bpl + (x >> 3)]
                              & (0x80 >> (x & 7));
                        g_row[x - x0] = bit ? black : white;
                    } else if (k->view->img_kind == IMG_MONO) {
                        long at;

                        at = start + x;
                        g_row[x - x0] = (k->view->mono[at >> 3] & (0x80 >> (at & 7)))
                                            ? white
                                            : black;
                    } else {
                        int index, phase;

                        index = k->view->pic.pix[start + x];
                        phase = k->view->dither ? 4 * (y & 3) + (x & 3) : 0;
                        g_row[x - x0] =
                            index < k->view->pic.colors
                                ? k->view->palette[phase * k->view->pic.colors + index]
                                : black;
                    }
                }
            }
            ui_draw_scanline(sx + x0 - dx, sy + y - dy, row, x1 - x0);
        }
        k->view->preview_pending = FINDER_FALSE;
    }
}

enum { KYU_TAB_MAX_WIDTH = 128 };

typedef struct {
    UiTab items[PRP_PAGE_LIMIT];
    char labels[PRP_PAGE_LIMIT][32];
} KyuTabs;

static UiTabs
prp_tabs(Kyu *k, KyuTabs *data)
{
    PrpSession *s = &k->transport.session;
    int x, y, width, height, i, count = 0;

    ui_window_content_rect(k->win, &x, &y, &width, &height);
    for (i = 0; i < PRP_PAGE_LIMIT; i++) {
        KyuView *v = &k->views[i];
        PrpPage *p = v->used ? prp_find_page(s, v->id) : NULL;
        char *label = data->labels[count];
        int pos = count;

        if (!p) continue;
        /* New ids increase, but the renderer's picture slots are reused. */
        while (pos && data->items[pos - 1].id > p->id) {
            data->items[pos] = data->items[pos - 1];
            pos--;
        }
        prp_display_text(label, sizeof(data->labels[0]),
                         *v->snapshot.title ? v->snapshot.title : p->url);
        if (!*label) {
            snprintf(label, sizeof(data->labels[0]), "Page %d", p->id);
        }
        data->items[pos] = (UiTab){p->id, label};
        count++;
    }
    return (UiTabs){x,
                    y + UI_INFOSTRIP_H,
                    k->win->w - 2 * UI_FRAME,
                    KYU_TAB_MAX_WIDTH,
                    data->items,
                    count,
                    s->page.id,
                    count > 1,
                    FINDER_TRUE,
                    prp_supports_action(s, PRP_NEWPAGE)};
}

static void
draw_header(UiWindow *w)
{
    Kyu *k;
    Btn b[BTN_COUNT];
    static const char *const labels[BTN_COUNT] = {[BTN_GO] = "Go",
                                                  [BTN_KB] = "KB",
                                                  [BTN_PREV] = "Previous",
                                                  [BTN_NEXT] = "Next",
                                                  [BTN_CLEAR] = "Clear"};
    int i;

    k = model_of(w);
    layout(w, b);
    if (kyu_level2()) {
        KyuTabs data;
        UiTabs tabs = prp_tabs(k, &data);

        ui_draw_tabs(&tabs, k->tab_press);
    }
    if (k->view->finding) {
        const PrpPage *p = &k->transport.session.page;
        char count[32] = "";
        int x = b[BTN_FIND].x - 46, y = b[BTN_FIND].y;

        ui_text_face(UI_FONT_PC6X8, x + 4, y + 2, "Search", ui_color_black(),
                     ui_color_white());
        if (!strcmp(k->view->searched, k->view->query)) {
            if (p->no_match) {
                strcpy(count, "No match");
            } else if (p->matches) {
                snprintf(count, sizeof(count), "%d of %d", p->match, p->matches);
                if (strlen(count) > 10) {
                    snprintf(count, sizeof(count), "%d/%d", p->match, p->matches);
                    count[10] = 0;
                }
            }
        }
        ui_text_face(UI_FONT_PC6X8, b[BTN_NEXT].x + 44, y + 2, count, ui_color_black(),
                     ui_color_white());
    }
    for (i = BTN_BACK; i < (k->view->finding ? BTN_COUNT : BTN_FIND); i++) {
        int enabled, pressed;

        enabled = button_enabled(k, i);
        if (i == BTN_BOOKMARK) {
            UiGlyphDraw star = kyu_books_current_row() >= 0
                                   ? ui_draw_bookmark_glyph
                                   : ui_draw_bookmark_empty_glyph;

            ui_draw_glyph_button(b[i].x, b[i].y, b[i].w, b[i].h, star,
                                 ui_bookmark_glyph_w(), ui_bookmark_glyph_h(),
                                 k->pressed == i && k->inside, !enabled,
                                 k->focus == i && enabled);
            continue;
        }
        if (i <= BTN_REFRESH) {
            static const UiGlyphDraw glyph[] = {
                ui_draw_help_back_glyph, ui_draw_help_forward_glyph,
                ui_draw_reload_glyph, ui_draw_refresh_glyph, ui_draw_stop_glyph};
            static int (*const widths[])(void) = {
                ui_help_back_glyph_w, ui_help_forward_glyph_w, ui_reload_glyph_w,
                ui_refresh_glyph_w, ui_stop_glyph_w};
            static int (*const heights[])(void) = {
                ui_help_back_glyph_h, ui_help_forward_glyph_h, ui_reload_glyph_h,
                ui_refresh_glyph_h, ui_stop_glyph_h};
            int g = i == BTN_REFRESH && k->loading ? 4 : i - BTN_BACK;

            ui_draw_glyph_button(b[i].x, b[i].y, b[i].w, b[i].h, glyph[g], widths[g](),
                                 heights[g](), k->pressed == i && k->inside, !enabled,
                                 k->focus == i && enabled);
            continue;
        }
        if (i == BTN_FIND) {
            ui_field_draw(b[i].x, b[i].y, b[i].w, b[i].h, k->view->query,
                          &k->find_field);
        } else if (i == BTN_ADDR && *k->requester) {
            ui_clip_push(b[i].x, b[i].y, b[i].x + b[i].w - 1, b[i].y + b[i].h - 1);
            ui_text_face(UI_FONT_PC6X8, b[i].x + 2, b[i].y + 2, k->requester,
                         ui_color_black(), ui_color_white());
            ui_clip_pop();
        } else if (i == BTN_ADDR) {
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
    {
        const char *protocol = !k->prp                 ? "WRP"
                               : k->profile.level == 2 ? "PRP L2"
                                                       : "PRP L1";
        const char *status = k->prp && k->pointer.armed ? "Click (Esc)" : k->bar;
        int divider = x + (k->prp ? 44 : 26);

        if (k->prp && bw > w->footer_scroll_left) bw = w->footer_scroll_left;
        ui_clip_push(x, y, x + bw - 1, y + bh - 1);
        ui_text_face(UI_FONT_PC6X8, x + 4, ty, protocol, ui_color_black(),
                     ui_color_white());
        ui_text_face(UI_FONT_PC6X8, divider + 5, ty, status, ui_color_black(),
                     ui_color_white());
        /* After the text, so the rule meets the top and bottom of the bar. */
        ui_vline(divider, y, y + bh - 1, ui_color_black());
        ui_clip_pop();
        left_w = divider + 5 - x
                 + ui_text_measure(UI_FONT_PC6X8, status, (int)strlen(status));
    }
    if (k->prp) return;
    if (!wrp_keys_allowed(k->page.kb)) {
        return;
    }
    max_w = bw - 8 - left_w - (left_w > 0 ? 8 : 0);
    countdown[0] = '\0';
    if (k->typing_seconds != 0 && k->keys_pending[0] != '\0') {
        snprintf(countdown, sizeof(countdown), " (%us)", k->typing_seconds);
    }
    suffix_n = (int)strlen(countdown);
    wrp_keys_status(k->keys_echo, max_w / 6 - suffix_n, right,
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

/* Finder changes the window offsets directly for scrollbar and keyboard input.
 * Keep the newest target separate from the position of the rendered frame. */
static void
prp_track_scroll(Kyu *k, uint32_t due)
{
    UiWindow *w = k->win;

    if (k->view->file || k->view->recover) {
        w->scroll_x = k->prp_scroll_x;
        w->scroll_y = k->prp_scroll_y;
        return;
    }
    if (!k->view->loaded || !k->transport.session.scroll
        || (k->prp_scroll_x == w->scroll_x && k->prp_scroll_y == w->scroll_y)) {
        return;
    }
    k->prp_scroll_x = w->scroll_x;
    k->prp_scroll_y = w->scroll_y;
    k->prp_scroll_pending = FINDER_TRUE;
    k->prp_scroll_due = due;
}

static void
prp_set_position(Kyu *k, int x, int y)
{
    k->win->scroll_x = k->prp_scroll_x = x;
    k->win->scroll_y = k->prp_scroll_y = y;
    k->prp_scroll_pending = FINDER_FALSE;
}

/* Page errors belong to window chrome. Never write into a page's pixels,
 * cursor map or saved preview. Use the same geometry for pointer exclusion. */
enum { NOTICE_COLS = 48, NOTICE_ROWS = 8, NOTICE_PAD = 16, NOTICE_LINE = 12 };
typedef struct {
    UiBox box;
    int rows;
    char line[NOTICE_ROWS][NOTICE_COLS + 1];
} PageNotice;

static int
notice_layout(Kyu *k, PageNotice *n)
{
    const char *text = k->notice;
    int x, y, w, h, cols, rows, widest = 0;

    if (!*text) return FINDER_FALSE;
    ui_window_scroll_rect(k->win, &x, &y, &w, &h);
    cols = (w - 2 * NOTICE_PAD - 2 * UI_SHADOW) / 8;
    rows = (h - 2 * UI_DIALOG_FRAME - 2 * UI_SHADOW - 8) / NOTICE_LINE + 1;
    if (cols < 4 || h < 2 * UI_DIALOG_FRAME + 8 + 2 * UI_SHADOW) return FINDER_FALSE;
    if (cols > NOTICE_COLS) cols = NOTICE_COLS;
    if (rows > NOTICE_ROWS) rows = NOTICE_ROWS;
    n->rows = 0;
    while (*text && n->rows < rows) {
        char *line = n->line[n->rows++];
        int len = strlen(text), split;

        if (len > cols) {
            len = cols;
            if (n->rows < rows) {
                for (split = cols; split > 0 && text[split] != ' '; split--) {
                }
                if (split) len = split;
            }
        }
        memcpy(line, text, len);
        line[len] = 0;
        text += len;
        while (*text == ' ') {
            text++;
        }
        if (*text && n->rows == rows) {
            strcpy(line + len - 3, "...");
        }
        if (len > widest) widest = len;
    }
    n->box.w = widest * 8 + 2 * NOTICE_PAD;
    n->box.h = 36 + (n->rows - 1) * NOTICE_LINE;
    if (n->box.h > h - 2 * UI_SHADOW) n->box.h = h - 2 * UI_SHADOW;
    n->box.x = x + (w - n->box.w) / 2;
    n->box.y = y + (h - n->box.h) / 2;
    return FINDER_TRUE;
}

static int
notice_hit(Kyu *k, int x, int y)
{
    PageNotice n;

    return notice_layout(k, &n) && ui_in_rect(x, y, n.box.x, n.box.y, n.box.w, n.box.h);
}

static void
draw_notice(Kyu *k)
{
    PageNotice n;
    UiBox *box = &n.box;
    int i, y;

    if (!notice_layout(k, &n)) return;
    ui_draw_modal_frame(box->x, box->y, box->w, box->h);
    y = box->y + (box->h - 8 - (n.rows - 1) * NOTICE_LINE) / 2;
    for (i = 0; i < n.rows; i++) {
        int width = ui_text_measure(UI_FONT_PC8X8, n.line[i], strlen(n.line[i]));

        ui_text_face(UI_FONT_PC8X8, box->x + (box->w - width) / 2, y, n.line[i],
                     ui_color_black(), ui_color_white());
        y += NOTICE_LINE;
    }
}

static void
draw_content(UiWindow *w)
{
    Kyu *k = model_of(w);

    measure(w);
    if (k->prp) {
        prp_track_scroll(k, plat_msec() + PRP_SCROLL_IDLE_MS);
    }
    draw_image(w);
    draw_notice(k);
    wrp_consider_work(w);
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
    if (k->prp) {
        char headline[FS_NAME_N + 16];
        const char *lines[2] = {headline, now ? detail : "Waiting for server..."};

        snprintf(headline, sizeof(headline), "Downloading %s", k->download.name);
        return ui_progress_show(k, lines, 2, done, bar, !total, cancelable)
               && ui_progress_input(k, cancelable);
    }
    return ui_progress_message(k, "Downloading", detail, done, bar, cancelable);
}

static int
wrp_download_pump(void *ctx, long dl_now, long dl_total)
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
wrp_download_location(Kyu *k, const char *location)
{
    char url[KYU_URL_N], name[FS_NAME_N], written[FS_PATH_N];
    WrpHttpResult result;
    unsigned long started;
    int rc, choice, progress;

    if (location == NULL || strstr(location, "/dl/") == NULL) {
        return FINDER_FALSE;
    }
    choice = ui_confirm("Download this file?", "Cancel", "Download");
    if (choice != 2) {
        kyu_copy_text(k->stats.status, WRP_STAT_N, "Cancelled");
        status_set(k, KYU_BAR_CANCELLED, NULL, STATUS_DEFER);
        return FINDER_TRUE;
    }
    if (wrp_resolve(k->set.host, location, url, (int)sizeof(url)) != 0) {
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        ui_error("Cannot save the download.");
        return FINDER_TRUE;
    }
    progress = download_show(k, 0, 0, 1);
    if (progress && ui_get()->progress.cancelled) {
        kyu_copy_text(k->stats.status, WRP_STAT_N, "Cancelled");
        status_set(k, KYU_BAR_CANCELLED, NULL, STATUS_DEFER);
        download_end(&progress);
        return FINDER_TRUE;
    }
    memset(&result, 0, sizeof(result));
    started = plat_msec();
    plat_log("kyu download begin host=%s", k->stats.host);
    rc = wrp_exchange_pump(k, url, NULL, NULL, wrp_download_pump, &result);
    plat_log_step(started, "kyu download status=%ld bytes=%ld stopped=%d", result.code,
                  result.body_n, result.stopped);
    if (rc == 1 || result.stopped) {
        wrp_release_response(&result);
        kyu_copy_text(k->stats.status, WRP_STAT_N, "Stopped");
        status_set(k, KYU_BAR_STOPPED, NULL, STATUS_DEFER);
        download_end(&progress);
        return FINDER_TRUE;
    }
    if (rc != 0 || result.body == NULL) {
        wrp_release_response(&result);
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        download_end(&progress);
        ui_error("Cannot save the download.");
        return FINDER_TRUE;
    }
    if (progress) {
        ui_progress_message(k, "Downloading", "Saving", 1, 1, 0);
    }
    wrp_disposition_name(result.disposition, name, (int)sizeof(name));
    rc = kyu_save_download((const unsigned char *)result.body, result.body_n,
                           k->set.download, name, written, (int)sizeof(written));
    wrp_release_response(&result);
    if (rc != 0) {
        kyu_copy_text(k->stats.status, WRP_STAT_N, "Failed");
        status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
        download_end(&progress);
        ui_error("Cannot save the download.");
        return FINDER_TRUE;
    }
    kyu_copy_text(k->stats.status, WRP_STAT_N, "Download");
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
        return rc == -2 ? -2 : -1;
    }
    return 0;
}

/* Keep each decoder loaded across slices, independently of other windows. */
static int
hold_decoder(int fmt, int *stb, int *jpeg)
{
    const PicCodec *codec;
    int *held = fmt == PIC_FMT_JPG ? jpeg : stb;

    if (*held) return 0;
    if (pic_codec_acquire(fmt, &codec) != 0) return -1;
    *held = FINDER_TRUE;
    return 0;
}

static void
drop_decoders(int *stb, int *jpeg)
{
    if (*stb) {
        pic_codec_release(PIC_FMT_PNG);
        *stb = FINDER_FALSE;
    }
    if (*jpeg) {
        pic_codec_release(PIC_FMT_JPG);
        *jpeg = FINDER_FALSE;
    }
}

static int
take_view(Kyu *k, const unsigned char *data, long n, int fmt)
{
    UiColorMode mode;
    unsigned char *rgba, *mono;
    int w, h;

    if (hold_decoder(fmt, &k->stb_held, &k->jpeg_held)) return -1;
    if (decode_view(data, n, fmt, &w, &h, &rgba, &mono) != 0) return -1;
    free_image(k->view);
    ui_get_color_mode(&mode);
    k->view->dither = mode.colors < 256;
    if (rgba != NULL) {
        k->view->pixels = (KyuPixels){rgba, 32};
        map_pixels(k->view, &k->view->pixels, w, rgba, w, h, mode.indexed, 0, 0);
    }
    k->view->mono = mono;
    k->view->img_kind = rgba != NULL ? IMG_MAPPED : IMG_MONO;
    k->view->img_w = w;
    k->view->img_h = h;
    return 0;
}

static int
wrp_take_native(Kyu *k, const unsigned char *data, long n)
{
    WrpPic pic;
    UiColorMode mode;
    UiColor *palette;
    int dither, phases, phase, i;

    if (wrp_decode_picture(data, n, &pic) != 0) {
        return -1;
    }
    ui_get_color_mode(&mode);
    dither = mode.colors < 256;
    phases = dither ? 16 : 1;
    palette = NULL;
    if (pic.kind == WRP_PIC_INDEX) {
        palette = malloc((size_t)phases * pic.colors * sizeof(*palette));
        if (palette == NULL) {
            wrp_pic_free(&pic);
            return -1;
        }
    }
    free_image(k->view);
    k->view->palette = palette;
    k->view->dither = dither;
    if (palette != NULL) {
        for (phase = 0; phase < phases; phase++) {
            for (i = 0; i < pic.colors; i++) {
                palette[phase * pic.colors + i] = map_color(
                    k->view, pic.pal + 3 * i, phase & 3, phase >> 2, mode.indexed);
            }
        }
    }
    k->view->pic = pic;
    k->view->img_w = pic.w;
    k->view->img_h = pic.h;
    k->view->img_kind = pic.kind == WRP_PIC_INDEX ? IMG_INDEX : IMG_ABM;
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
wrp_show_slice(UiWindow *w, WrpHttpResult *result)
{
    Kyu *k;
    int rc, fmt;

    k = model_of(w);
    rc = -1;
    if (result->body != NULL && result->body_n > 0) {
        if (k->set.type == WRP_TYPE_GIF) {
            rc = take_view(k, (const unsigned char *)result->body, result->body_n,
                           PIC_FMT_GIF);
        } else if (k->set.type == WRP_TYPE_PNG) {
            rc = take_view(k, (const unsigned char *)result->body, result->body_n,
                           PIC_FMT_PNG);
        } else if (k->set.type == WRP_TYPE_JPEG) {
            rc = take_view(k, (const unsigned char *)result->body, result->body_n,
                           PIC_FMT_JPG);
        } else {
            fmt = standard_fmt((const unsigned char *)result->body, result->body_n);
            if (fmt >= 0) {
                rc = take_view(k, (const unsigned char *)result->body, result->body_n,
                               fmt);
            } else {
                rc = wrp_take_native(k, (const unsigned char *)result->body,
                                     result->body_n);
            }
        }
    }
    if (kyu_debug_window()) {
        const char *format = g_type_menu[k->set.type];

        fmt = standard_fmt((const unsigned char *)result->body, result->body_n);
        if (fmt == PIC_FMT_GIF) {
            format = "GIF";
        } else if (fmt == PIC_FMT_PNG) {
            format = "PNG";
        } else if (fmt == PIC_FMT_JPG) {
            format = "JPEG";
        }
        kyu_debug_image(FINDER_FALSE, format, rc ? 0 : k->view->img_w,
                        rc ? 0 : k->view->img_h, result->body_n, rc);
    }
    if (rc != 0) {
        kyu_copy_text(k->notice, (int)sizeof(k->notice), "Cannot show this page.");
        wrp_note_stats_image(k, result->content_type, -1);
    } else {
        k->notice[0] = '\0';
        k->slice_y = w->scroll_y;
        k->pend_y = w->scroll_y;
        wrp_note_stats_image(k, result->content_type, result->body_n);
    }
    ui_invalidate_window(w);
}

static void
wrp_load_error(Kyu *k, const char *reason, long code)
{
    if (code >= 400) {
        snprintf(k->notice, sizeof(k->notice), "%s (HTTP %ld)", reason, code);
    } else {
        kyu_copy_text(k->notice, sizeof(k->notice), reason);
    }
    status_set(k, KYU_BAR_FAILED, NULL, STATUS_DEFER);
    ui_invalidate_window(k->win);
}

static void
wrp_fetch_slice(UiWindow *w, unsigned long load_started)
{
    Kyu *k;
    char url[KYU_URL_N], elapsed[32];
    WrpHttpResult result;
    int bw, bh, rc;
    unsigned long started, ms;

    k = model_of(w);
    if (k == NULL || k->busy || !k->view->loaded || k->page.img[0] == '\0') {
        return;
    }
    body_size(w, &bw, &bh);
    if (wrp_slice_url(k->set.host, k->page.img, w->scroll_y, bh, url, (int)sizeof(url))
        != 0) {
        wrp_load_error(k, "Cannot open the page image.", 0);
        return;
    }
    load_begin(k);
    k->want_slice = FINDER_FALSE;
    memset(&result, 0, sizeof(result));
    started = plat_msec();
    plat_log("kyu slice begin host=%s y=%d h=%d", k->stats.host, w->scroll_y, bh);
    rc = wrp_exchange(k, url, NULL, wrp_type_accept(k->set.type), &result);
    plat_log_step(started, "kyu slice status=%ld bytes=%ld stopped=%d capped=%d",
                  result.code, result.body_n, result.stopped, result.capped);
    if (rc || result.code >= 400) {
        kyu_debug_image(FINDER_FALSE, g_type_menu[k->set.type], 0, 0, result.body_n,
                        FINDER_TRUE);
    }
    if (rc == 0 && !result.capped && !result.stopped && result.code < 400) {
        wrp_show_slice(w, &result);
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
        wrp_load_error(k,
                       result.capped ? "The page image is too large."
                                     : "Cannot show this page.",
                       result.code);
    }
    wrp_release_response(&result);
    load_end(k);
    if (k->want_resize || bw != k->sent_w || bh != k->sent_h) {
        k->want_resize = FINDER_FALSE;
        k->pend_w = -1;
        wrp_consider_work(w);
    } else if (k->want_slice || w->scroll_y != k->slice_y) {
        k->want_slice = FINDER_FALSE;
        /* Repainting a failed slice must not start another request. */
        k->pend_y = *k->notice ? w->scroll_y : -1;
        wrp_consider_work(w);
    }
    wrp_after_request(w);
}

static void
wrp_apply_loaded(UiWindow *w, const WrpPage *parsed, int action, unsigned long started)
{
    Kyu *k;
    int same_url, refreshed, new_map;

    k = model_of(w);
    if (!parsed->ok) {
        wrp_load_error(k, "Cannot show this page.", 0);
        return;
    }
    if (kyu_debug_window()) {
        char msg[100];

        snprintf(msg, sizeof(msg), "Map height=%d focus=%d", parsed->total_h,
                 parsed->kb);
        kyu_debug(FINDER_FALSE, KYU_IN, msg);
    }
    same_url = parsed->landed[0] == '\0' || strcmp(parsed->landed, k->page.landed) == 0;
    refreshed = action == WRP_ACT_REFRESH && same_url;
    new_map = strcmp(parsed->map, k->page.map) != 0;
    if (new_map && !refreshed) {
        w->scroll_y = 0;
    }
    if ((new_map && !refreshed) || !same_url || !wrp_keys_allowed(parsed->kb)
        || (refreshed && parsed->kb != k->page.kb)) {
        k->keys_echo[0] = '\0';
        k->keys_pending[0] = '\0';
        k->keys_defer = FINDER_FALSE;
        k->keys_return = FINDER_FALSE;
    }
    k->page = *parsed;
    k->view->loaded = FINDER_TRUE;
    k->notice[0] = '\0';
    if (!refreshed && k->page.landed[0] != '\0') {
        kyu_copy_text(k->nav, KYU_URL_N, k->page.landed);
        set_address(k, k->page.landed);
    }
    k->stats.kb = k->page.kb;
    k->stats.page_h = k->page.total_h;
    kyu_copy_text(k->stats.page_url, KYU_URL_N,
                  k->page.landed[0] != '\0' ? k->page.landed : k->nav);
    measure(w);
    k->slice_y = -1;
    k->pend_y = -1;
    wrp_fetch_slice(w, started);
}

static void
wrp_page_action(UiWindow *w, int action, const char *url, const char *fn)
{
    Kyu *k;
    char query[1600], request[sizeof(query) + KYU_HOST_N + 16];
    WrpHttpResult result;
    WrpPage parsed;
    WrpSettings wire;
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
    if ((action == WRP_ACT_GO || action == WRP_ACT_BACK || action == WRP_ACT_RELOAD)
        && k->busy) {
        return;
    }
    body_size(w, &bw, &bh);
    wire = k->set;
    wire.colors = wrp_capture_colors(k->set.type, k->set.colors);
    if (action == WRP_ACT_CLICK) {
        if (url == NULL || url[0] == '\0' || (int)strlen(url) >= (int)sizeof(request)) {
            return;
        }
        memmove(request, url, strlen(url) + 1);
    } else if (wrp_page_query(query, (int)sizeof(query), url, fn, bw, bh,
                              wrp_color_name(wire.colors),
                              wrp_capture_type(k->set.type), wrp_zoom_name(k->set.zoom),
                              k->set.quality, wrp_type_is_jpeg(k->set.type))
                   != 0
               || wrp_request_url(k->set.host, query, request, (int)sizeof(request))
                      != 0) {
        wrp_load_error(k, "Cannot open this page.", 0);
        return;
    }
    app_module_cancel_id(KYU_ID, TOK_SLICE);
    wrp_cancel_typing(k);
    app_module_cancel_id(KYU_ID, TOK_SIZE);
    if (action != WRP_ACT_RECAPTURE && action != WRP_ACT_REFRESH) {
        k->keys_echo[0] = '\0';
        k->keys_pending[0] = '\0';
        k->keys_defer = FINDER_FALSE;
        k->keys_return = FINDER_FALSE;
    }
    wrp_stats_begin(&k->stats, k->set.host, action, url != NULL ? url : "", &wire, bw,
                    bh);
    k->sent_w = bw;
    k->sent_h = bh;
    k->pend_w = bw;
    k->pend_h = bh;
    load_begin(k);
    memset(&result, 0, sizeof(result));
    started = plat_msec();
    plat_log("kyu page begin action=%s host=%s", wrp_action_name(action), k->set.host);
    rc = wrp_exchange(k, request, NULL, NULL, &result);
    ms = plat_msec() - started;
    plat_log_step(started, "kyu page status=%ld bytes=%ld stopped=%d capped=%d",
                  result.code, result.body_n, result.stopped, result.capped);
    wrp_load_gap(k);
    status = "Failed";
    if (rc == 1 || result.stopped) {
        status = "Stopped";
        status_set(k, KYU_BAR_STOPPED, NULL, STATUS_DEFER);
    } else if (result.capped) {
        status = "Too large";
        wrp_load_error(k, "The page is too large.", 0);
    } else if (rc == 0 && strstr(result.location, "/dl/") != NULL) {
        load_end(k);
        wrp_download_location(k, result.location);
        status = k->stats.status[0] != '\0' ? k->stats.status : "Download";
        wrp_stats_finish(&k->stats, status, ms, NULL, "", -1);
        wrp_release_response(&result);
        if (k->stats_win != NULL && k->stats_win->in_use) {
            ui_invalidate_window(k->stats_win);
        }
        wrp_after_request(w);
        return;
    } else if (rc == 0 && result.code < 400) {
        snprintf(k->stats.status, sizeof(k->stats.status), "%ld", result.code);
        status = k->stats.status;
    } else if (rc == 0) {
        snprintf(k->stats.status, sizeof(k->stats.status), "%ld", result.code);
        status = k->stats.status;
        wrp_load_error(k, "Cannot open this page.", result.code);
    } else {
        status = "Cannot open this page.";
        wrp_load_error(k, status, 0);
    }
    memset(&parsed, 0, sizeof(parsed));
    if (rc == 0 && result.body != NULL) {
        wrp_parse_page(result.body, result.body_n, &parsed);
    }
    wrp_stats_finish(&k->stats, status, ms, &parsed, "", -1);
    if (rc == 0 && !result.capped && !result.stopped && result.code < 400) {
        wrp_apply_loaded(w, &parsed, action, started);
    } else {
        ui_invalidate_window(w);
    }
    wrp_release_response(&result);
    if (k->stats_win != NULL && k->stats_win->in_use) {
        ui_invalidate_window(k->stats_win);
    }
    load_end(k);
    wrp_after_request(w);
}

static void
prp_discard_stage(KyuView *v)
{
    v->damage = (UiBox){0};
    if (v->picture.work == PRP_PIC_RENDERING) {
        v->picture.work = PRP_PIC_IDLE;
    }
    pic_block_free(v->stage_pixels.data);
    pic_block_free(v->stage_mono);
    v->stage_pixels = (KyuPixels){0};
    v->stage_mono = NULL;
}

static void
prp_clear_cursors(PrpCursorMap *map)
{
    int i;

    for (i = 0; i < map->count; i++) {
        free(map->areas[i].type);
    }
    free(map->areas);
    memset(map, 0, sizeof(*map));
}

static void
prp_release_view(KyuView *v, int keep_picture)
{
    v->pending_count = v->pending_find = 0;
    v->destination[0] = 0;
    prp_transfer_cancel(&v->upload);
    memset(v->realm, 0, sizeof(v->realm));
    v->chooser = v->challenge = 0;
    prp_discard_stage(v);
    prp_clear_cursors(&v->cursors);
    prp_clear_cursors(&v->staged_cursors);
    if (v->file) {
        v->file->retired = FINDER_TRUE;
        keep_picture = FINDER_FALSE;
    }
    if (!keep_picture) {
        free_image(v);
        memset(v, 0, sizeof(*v));
    }
}

static void
prp_release_views(Kyu *k, int keep_current)
{
    int i;

    for (i = 0; i < PRP_PAGE_LIMIT; i++) {
        KyuView *v = &k->views[i];

        prp_release_view(v, keep_current && v == k->view);
    }
    k->job = NULL;
    if (prp_swap_dispose(&k->swap)) {
        kyu_debug(FINDER_TRUE, KYU_LOCAL, "Could not remove all page cache files");
    }
    k->swap_warning = FINDER_FALSE;
}

static void
prp_pop_wheel(Kyu *k)
{
    PrpWheel *first = k->wheel_head;

    k->wheel_head = first->next;
    if (!k->wheel_head) {
        k->wheel_tail = NULL;
    }
    free(first);
}

static void
prp_clear_wheel(Kyu *k)
{
    while (k->wheel_head) {
        prp_pop_wheel(k);
    }
}

static void
prp_clear_input(Kyu *k)
{
    memset(k->keys_pending, 0, sizeof(k->keys_pending));
    memset(k->input_actions, 0, sizeof(k->input_actions));
    k->input_count = 0;
    k->prp_type_due = 0;
}

static void
prp_disconnect(Kyu *k)
{
    PrpTransport *t = &k->transport;
    uint32_t now = plat_msec();

    prp_pointer_reset(k);
    prp_clear_wheel(k);
    prp_clear_input(k);
    k->page_command = 0;
    k->pending_image = k->pending_zoom = FINDER_FALSE;
    k->testing = FINDER_FALSE;
    k->samples = 0;
    k->generation++;
    if (k->token) {
        app_module_cancel_id(KYU_ID, k->token);
    }
    if (prp_download_cancel(&k->download)) {
        kyu_debug(FINDER_TRUE, KYU_LOCAL, "Download cleanup failed");
    }
    download_end(&k->progress);
    if (k->prp) {
        k->busy = FINDER_FALSE;
    }
    k->declined = FINDER_FALSE;
    k->transfer_status = NULL;
    k->display_resuming = FINDER_FALSE;
    if (t->attached && t->session.state != PRP_LOST) {
        prp_quit(&t->session, now);
        /* Teardown owns the last reference. Drain without dispatching
         * nested UI events. prp_tick bounds the peer wait to two seconds. */
        while (t->session.state == PRP_CLOSING && prp_pump(t, plat_msec()) > 0) {
            usleep(1000);
        }
    }
    if (k->view->finding) {
        k->view->pending_find = 0;
        k->view->finding = FINDER_FALSE;
        set_focus(k, BTN_BODY);
    }
    k->tab_press = (UiTabHit){0};
    k->uploading = NULL;
    k->upload_problem = NULL;
    k->requester[0] = 0;
    kyu_debug_disconnect();
    prp_transport_dispose(t);
    prp_release_views(k, FINDER_TRUE);
    if (k->prp) {
        curl_drop();
    }
}

static void
prp_display_change(Kyu *k)
{
    PrpSession *s = &k->transport.session;
    PrpResume saved = {0};

    /* Take the socket-loss snapshot before teardown. QUIT would destroy
     * the retained pages. A profile reset or window close disposes the
     * disconnected session, including this pending credential. */
    if (!k->testing && (s->features & PRP_F_RESUME) && *s->resume.id) {
        prp_closed(s);
        saved = s->resume;
    }
    prp_disconnect(k);
    s->resume = saved;
}

static void
set_address(Kyu *k, const char *url)
{
    ui_field_set_long(k->address, &k->field, url, FINDER_FALSE, sizeof(k->address),
                      &k->address_history);
    ui_field_set_face(&k->field, UI_FONT_PC6X8);
    k->field.cell_w = 6;
    k->field.cell_h = 8;
    k->field.focused = k->focus == BTN_ADDR;
    kyu_copy_text(k->clipped, sizeof(k->clipped),
                  strlen(url) >= sizeof(k->address) ? k->address : "");
}

static void
reset_page(Kyu *k)
{
    prp_disconnect(k);
    app_module_cancel_id(KYU_ID, TOK_SLICE);
    app_module_cancel_id(KYU_ID, TOK_SIZE);
    wrp_cancel_typing(k);
    destroy_form(&k->stats_win);
    free_image(k->view);
    drop_decoders(&k->stb_held, &k->jpeg_held);
    curl_drop();
    memset(&k->page, 0, sizeof(k->page));
    memset(k->view, 0, sizeof(*k->view));
    strcpy(k->win->title, "Kyushiki");
    wrp_stats_clear(&k->stats);
    prp_clear_input(k);
    memset(k->keys_echo, 0, sizeof(k->keys_echo));
    k->keys_defer = k->keys_return = k->want_slice = k->want_resize = FINDER_FALSE;
    k->view->loaded = k->loading = k->stop_req = FINDER_FALSE;
    prp_set_position(k, 0, 0);
    k->pend_w = k->pend_h = k->pend_y = k->slice_y = k->sub_item = -1;
    k->nav[0] = k->notice[0] = k->bar[0] = k->submitted[0] = 0;
    set_focus(k, BTN_BODY);
    set_address(k, "");
    measure(k->win);
}

static int
prp_color_bits(const UiColorMode *mode)
{
    int depth = finder_screen_bpp();

    if (mode->colors == 16) return 4;
    if (mode->colors == 256) return 8;
    /* Preserve the mapped display value, including any unusual channel layout. */
    if ((depth == 15 || depth == 16) && ui_hw_white() <= 0xffffu) return 16;
    if (depth == 24 && ui_hw_white() <= 0xffffffu) return 24;
    return 32;
}

static int
prp_alloc_pixels(KyuPixels *pixels, size_t count, int bits)
{
    size_t bytes = kyu_pixel_bytes(count, bits);

    pixels->data = plat_block_realloc(NULL, bytes);
    if (!pixels->data) return -1;
    pixels->bits = bits;
    if (bits == 4) {
        memset(pixels->data, 0, bytes);
    }
    return 0;
}

/* Clone the baseline once per snapshot. Only a color patch promotes mono. */
static int
prp_patch_base(KyuView *v, int color, int bits)
{
    size_t count, i;

    if (v->stage_pixels.data || (v->stage_mono && !color)) return 0;
    if (!v->stage_mono) {
        v->stage_w = v->img_w;
        v->stage_h = v->img_h;
    }
    count = (size_t)v->stage_w * v->stage_h;
    if (!count || count > PRP_WIDTH_MAX * PRP_HEIGHT_MAX) return -1;
    if (v->stage_mono || v->mono) {
        const unsigned char *src = v->stage_mono ? v->stage_mono : v->mono;

        if (color) {
            UiColor white = ui_hw_white(), black = ui_hw_black();

            if (prp_alloc_pixels(&v->stage_pixels, count, bits)) return -1;
            for (i = 0; i < count; i++) {
                kyu_pixel_set(&v->stage_pixels, i,
                              src[i >> 3] & (128 >> (i & 7)) ? white : black);
            }
            pic_block_free(v->stage_mono);
            v->stage_mono = NULL;
        } else {
            size_t bytes = (count + 7) / 8;

            v->stage_mono = plat_block_realloc(NULL, bytes);
            if (!v->stage_mono) return -1;
            memcpy(v->stage_mono, src, bytes);
        }
    } else {
        size_t bytes = kyu_pixel_bytes(count, v->pixels.bits);

        if (!v->pixels.data) return -1;
        v->stage_pixels.data = plat_block_realloc(NULL, bytes);
        if (!v->stage_pixels.data) return -1;
        v->stage_pixels.bits = v->pixels.bits;
        memcpy(v->stage_pixels.data, v->pixels.data, bytes);
    }
    return 0;
}

static void
prp_copy_mono_patch(KyuView *v, const PrpMessage *m, const unsigned char *mono)
{
    int w = m->image.width, x, y;
    UiColor white = ui_hw_white(), black = ui_hw_black();

    for (y = 0; y < m->image.height; y++) {
        int dst = (m->patch_y + y) * v->stage_w + m->patch_x;
        int src = y * w;

        for (x = 0; x < w; x++, src++, dst++) {
            int bit = mono[src >> 3] & (128 >> (src & 7));
            int mask = 128 >> (dst & 7);

            if (v->stage_pixels.data) {
                kyu_pixel_set(&v->stage_pixels, dst, bit ? white : black);
            } else if (bit) {
                v->stage_mono[dst >> 3] |= mask;
            } else {
                v->stage_mono[dst >> 3] &= ~mask;
            }
        }
    }
}

/* The staged picture and the visible one share one palette reference per
 * color. Release cells no longer used after publication or cancellation. */
static void
prp_trim_palette(KyuView *v)
{
    unsigned char used[256] = {0};
    int i;

    if (v->file) return;
    if (v->pixels.data) {
        for (i = 0; i < v->img_w * v->img_h; i++) {
            UiColor color = kyu_pixel_get(&v->pixels, i);

            if (color < sizeof(used)) {
                used[color] = 1;
            }
        }
    }
    for (i = 0; i < 256; i++) {
        if (!used[i] && v->held_colors[i]) {
            ui_color_release(i);
            v->held_colors[i] = 0;
        }
    }
}

static int
prp_stage(Kyu *k, KyuView *v, const PrpMessage *m, const unsigned char *bytes)
{
    UiColorMode mode;
    unsigned char *rgba, *mono;
    int w, h, rc, fmt;

    fmt = standard_fmt(bytes, m->image.length);
    if (hold_decoder(fmt, &k->stb_held, &k->jpeg_held)) return -1;
    rc = decode_view(bytes, m->image.length, fmt, &w, &h, &rgba, &mono);
    if (rc) return rc;
    if (w != m->image.width || h != m->image.height) {
        pic_rgba_free(rgba);
        pic_block_free(mono);
        return -1;
    }
    /* Exact black and white can stay packed, including patches whose
     * first pixel is in the middle of a destination byte. */
    if (rgba && (k->transport.session.features & PRP_F_PARTIAL)
        && (!m->patch || v->stage_mono || (!v->stage_pixels.data && v->mono))) {
        PlatMemOwner previous = APP_ALLOC_SELECT_OWNER();

        rc = pic_pack_mono(rgba, w, h, &mono);
        APP_ALLOC_RESTORE_OWNER(previous);
        if (rc == 1) {
            pic_rgba_free(rgba);
            rgba = NULL;
        }
    }
    ui_get_color_mode(&mode);
    v->dither = mode.colors < 256;
    if (m->patch) {
        if (prp_patch_base(v, rgba != NULL, prp_color_bits(&mode))) {
            pic_rgba_free(rgba);
            pic_block_free(mono);
            return -2;
        }
        if (mono) {
            prp_copy_mono_patch(v, m, mono);
            pic_block_free(mono);
        }
    } else {
        int bits = prp_color_bits(&mode);

        prp_discard_stage(v);
        prp_picture_begin(&v->picture);
        v->stage_mono = mono;
        v->stage_w = w;
        v->stage_h = h;
        if (rgba && bits == 32) {
            v->stage_pixels = (KyuPixels){rgba, 32};
        } else if (rgba && prp_alloc_pixels(&v->stage_pixels, (size_t)w * h, bits)) {
            pic_rgba_free(rgba);
            return -2;
        }
    }
    if (rgba) {
        map_pixels(v, &v->stage_pixels, v->stage_w, rgba, w, h, mode.indexed,
                   m->patch_x, m->patch_y);
        if (v->stage_pixels.data != rgba) {
            pic_rgba_free(rgba);
        }
    }
    if (!v->damage.w) {
        v->damage = (UiBox){m->patch_x, m->patch_y, w, h, NULL};
    } else {
        int right = v->damage.x + v->damage.w;
        int bottom = v->damage.y + v->damage.h;

        if (m->patch_x < v->damage.x) {
            v->damage.x = m->patch_x;
        }
        if (m->patch_y < v->damage.y) {
            v->damage.y = m->patch_y;
        }
        v->damage.w = (right > m->patch_x + w ? right : m->patch_x + w) - v->damage.x;
        v->damage.h = (bottom > m->patch_y + h ? bottom : m->patch_y + h) - v->damage.y;
    }
    v->staged = m->image;
    return 0;
}

/* Keep the committed bytes and their palette. A skipped snapshot changes
 * freshness, never the revision pinned by a cache writer. */
static void
prp_freeze(KyuView *v)
{
    if (v->stage_pixels.data || v->stage_mono) {
        prp_discard_stage(v);
        prp_trim_palette(v);
    }
    prp_picture_invalidate(&v->picture);
    v->recover = FINDER_TRUE;
}

static void
prp_show_page(Kyu *k)
{
    PrpPage *p = &k->transport.session.page;
    KyuView *v = &k->views[p->slot];

    if (v != k->view || !v->used || v->id != p->id) {
        KyuView *old = k->view;
        int editing = !old->selected
                      && (k->focus == BTN_ADDR || strcmp(k->address, k->submitted));

        /* A roster can reuse the outgoing slot before we switch views.
         * Never copy the closed page's address draft to its replacement. */
        if (old->used && old->selected) {
            if (old->stage_pixels.data || old->stage_mono || old->push
                || old->requested_full) {
                prp_freeze(old);
            }
            old->requested_full = FINDER_FALSE;
            old->draft = strcmp(k->address, k->submitted) != 0;
            kyu_copy_text(old->address, sizeof(old->address), k->address);
        }
        prp_pointer_reset(k);
        prp_clear_wheel(k);
        k->view = v;
        v->selected = ++k->selection_serial;
        v->preview_pending = v->recover && v->picture.storage != PRP_PIC_NONE;
        v->swap_failed = FINDER_FALSE;
        if (k->view->finding) {
            prp_find_field(k, FINDER_FALSE);
        }
        v->used = FINDER_TRUE;
        v->id = p->id;
        if (!v->slot_generation) {
            v->slot_generation = ++k->slot_serial;
        }
        k->generation++;
        k->remote_focus = p->focus;
        prp_clear_input(k);
        k->pressed = -1;
        k->pend_w = k->pend_h = -1;
        k->transfer_status = NULL;
        if (!editing) {
            set_focus(k, v->finding ? BTN_FIND : BTN_BODY);
            set_address(k, p->url);
            strcpy(k->submitted, k->address);
            if (v->draft) {
                set_address(k, v->address);
            }
        }
        prp_set_position(k, p->x, p->y);
    }
    if (kyu_level2() && !ui_get()->menu_sub) {
        prp_sync_pages(k, NULL);
    }
    measure(k->win);
    if (k->stats_win) {
        ui_invalidate_window(k->stats_win);
    }
    ui_invalidate_window(k->win);
    pointer_refresh();
}

static void
prp_reconcile_views(Kyu *k)
{
    PrpSession *s = &k->transport.session;
    int i;

    for (i = 0; i < PRP_PAGE_LIMIT; i++) {
        KyuView *v = &k->views[i];

        if (v->used && !prp_find_page(s, v->id)) {
            prp_release_view(v, FINDER_FALSE);
        }
    }
    for (i = 0; i < s->page_count; i++) {
        PrpPage *p = i ? &s->others[i - 1] : &s->page;
        KyuView *v = &k->views[p->slot];

        if (!v->used && p->complete) {
            /* The previous selection may already belong to a new background
             * page. Only the incoming active page waits for prp_show_page. */
            v->used = p != &s->page;
            v->loaded = FINDER_TRUE;
            v->id = p->id;
            v->slot_generation = ++k->slot_serial;
            v->snapshot = *p;
            prp_freeze(v);
        }
    }
    if (*k->download.url && !prp_find_page(s, k->download_page)) {
        prp_download_cancel(&k->download);
        download_end(&k->progress);
        k->busy = FINDER_FALSE;
        k->transfer_status = NULL;
    }
    prp_show_page(k);
}

static int
prp_sink(void *ctx, const PrpMessage *m, const unsigned char *bytes)
{
    Kyu *k = ctx;
    PrpSession *s = &k->transport.session;
    UiColorMode mode;
    PrpPage *p = m->page < 0 ? &s->page : prp_find_page(s, m->page);
    KyuView *v;
    PrpCursorMap *map;

    if (m->kind == PRP_TEXT) {
        /* The session accepts TEXT only for a pending Copy on this page. */
        if (p != &s->page || !page_selection(k) || k->view->id != m->page) return 0;
        if (!m->count) {
            k->transfer_status = "No selection";
        } else if (m->count > PLAT_CLIP_MAX_CHARS) {
            snprintf(s->error, sizeof(s->error), "Selection exceeds %d bytes.",
                     PLAT_CLIP_MAX_CHARS);
        } else if (memchr(bytes, 0, m->count)
                   || plat_clip_put((const char *)bytes, m->count) != m->count) {
            strcpy(s->error, "Could not copy selection.");
        } else {
            k->transfer_status = "Copied";
        }
        return 0;
    }
    if (m->kind == PRP_PAGES) {
        prp_reconcile_views(k);
        return 0;
    }
    if (!p) return -1;
    v = &k->views[p->slot];
    if (m->page >= 0 && (!v->used || v->id != p->id)) {
        if (v->used) {
            prp_release_view(v, FINDER_FALSE);
        }
        v->used = FINDER_TRUE;
        v->id = p->id;
        v->slot_generation = ++k->slot_serial;
    }
    map = &v->staged_cursors;
    if (m->kind == PRP_CHANGED) {
        v->push = FINDER_TRUE;
        if (p != &s->page) {
            prp_freeze(v);
        }
        return 0;
    }

    if (m->kind == PRP_MATCH || m->kind == PRP_NOMATCH) {
        if (p == &s->page && k->view->finding) {
            ui_invalidate_window(k->win);
        }
        return 0;
    }
    if (m->kind == PRP_MAP) {
        int count = m->count < PRP_CURSOR_LIMIT ? m->count : PRP_CURSOR_LIMIT;

        prp_clear_cursors(map);
        if (count) {
            map->areas = malloc(count * sizeof(*map->areas));
            if (map->areas) {
                map->capacity = count;
            }
        }
        return 0;
    }
    if (m->kind == PRP_AREA) {
        if (map->count < map->capacity && m->area_type && *m->area_type
            && (kyu_level2() || m->area.kind != PRP_AREA_NORMAL)) {
            PrpHit *hit = &map->areas[map->count++];
            int width = p->requested_view.width, height = p->requested_view.height;
            size_t type = strlen(m->area_type) + 1,
                   href = m->href ? strlen(m->href) + 1 : 0;

            memset(hit, 0, sizeof(*hit));
            hit->id = m->area_id;
            hit->rect = m->area;
            if (hit->rect.x < 0) {
                hit->rect.width += hit->rect.x;
                hit->rect.x = 0;
            }
            if (hit->rect.y < 0) {
                hit->rect.height += hit->rect.y;
                hit->rect.y = 0;
            }
            if (hit->rect.width > width - hit->rect.x) {
                hit->rect.width = width - hit->rect.x;
            }
            if (hit->rect.height > height - hit->rect.y) {
                hit->rect.height = height - hit->rect.y;
            }
            if (hit->rect.width <= 0 || hit->rect.height <= 0) {
                map->count--;
                return 0;
            }
            /* Hints never control dispatch. Bound optional strings per map. */
            if (kyu_level2() && map->text_bytes + type + href <= 65536) {
                hit->type = malloc(type + href);
                if (hit->type) {
                    memcpy(hit->type, m->area_type, type);
                    if (href) {
                        hit->href = hit->type + type;
                        memcpy(hit->href, m->href, href);
                    }
                    map->text_bytes += type + href;
                }
            }
        }
        return 0;
    }
    if (m->kind == PRP_AUTHREQ) {
        kyu_copy_text(v->realm, sizeof(v->realm), m->text);
        v->challenge = ++k->request_serial;
        return 0;
    }
    if (m->kind == PRP_UPLOAD) {
        prp_transfer_cancel(&v->upload);
        v->chooser = ++k->request_serial;
        if (prp_upload_offer(&v->upload, k->profile.host, k->profile.tls, m->text)) {
            p->upload_pending = FINDER_FALSE;
            k->upload_problem = "Invalid upload address.";
        }
        return 0;
    }
    if (m->kind == PRP_DOWNLOAD) {
        if (prp_download_offer(&k->download, k->profile.host, k->profile.tls, m->text,
                               m->filename, m->file_size)) {
            k->declined = FINDER_TRUE;
        } else {
            k->download_page = p->id;
        }
        return 0;
    }
    if (m->kind == PRP_ERROR && m->page < 0 && k->testing) {
        k->testing = FINDER_FALSE;
        k->samples = 0;
        return 0;
    }
    if (m->kind == PRP_TEST) {
        uint32_t before = plat_msec(), finished, elapsed;
        const char *name = prp_format_name(m->image.format);
        char row[56];
        unsigned char *rgba, *mono;
        int width, height, rc;

        rc = decode_view(bytes, m->image.length, standard_fmt(bytes, m->image.length),
                         &width, &height, &rgba, &mono);
        if (rc) return rc;
        pic_rgba_free(rgba);
        pic_block_free(mono);
        if (width != m->image.width || height != m->image.height) {
            return -1;
        }
        finished = plat_msec();
        elapsed = finished - k->started;
        if (!k->fastest_format || elapsed < k->fastest_ms
            || (elapsed == k->fastest_ms && !strcmp(k->profile.type, name))) {
            k->fastest_format = name;
            k->fastest_ms = elapsed;
        }
        snprintf(row, sizeof(row), " %s %lu/%lu ms", name,
                 (unsigned long)(before - k->started),
                 (unsigned long)(finished - before));
        if (strlen(k->results) + strlen(row) < sizeof(k->results)) {
            strcat(k->results, row);
        }
        return 0;
    }
    if (p == &s->page
        && (m->kind == PRP_PAGE || m->kind == PRP_ERROR
            || (m->kind == PRP_FOCUS && m->focus != k->remote_focus))) {
        prp_clear_input(k);
        k->generation++;
        k->remote_focus = s->page.focus;
        if (m->kind != PRP_FOCUS) {
            prp_clear_wheel(k);
        }
        if (m->kind == PRP_PAGE) {
            prp_set_position(k, 0, 0);
        }
    }
    if (m->kind == PRP_FRAME) {
        /* The session has already checked framing, payload and patch bounds.
         * A selected preview can only be replaced by its own full reply.
         * Ignore pushes interleaved before that reply and abandoned requests. */
        if (p != &s->page || v->file || v->picture.work == PRP_PIC_SAVING
            || (v->recover
                && (!v->requested_full || !p->recovering || v->push || m->patch
                    || p->received_frame))) {
            prp_freeze(v);
            return 0;
        }
        return prp_stage(k, v, m, bytes);
    }
    if (m->kind == PRP_PAGE || m->kind == PRP_ERROR) {
        memset(v->realm, 0, sizeof(v->realm));
        v->challenge = v->chooser = 0;
        prp_transfer_cancel(&v->upload);
        if (m->kind == PRP_ERROR && p == &s->page) {
            k->testing = FINDER_FALSE;
            k->samples = 0;
            prp_set_position(k, s->page.x, s->page.y);
        }
        v->push = FINDER_FALSE;
        prp_discard_stage(v);
        if (m->kind == PRP_PAGE) {
            prp_picture_invalidate(&v->picture);
        }
        prp_trim_palette(v);
        prp_clear_cursors(map);
    }
    if (m->kind == PRP_STATUS && !m->loading && !p->failed) {
        const PrpPage *old = &v->snapshot;
        UiBox damage = v->damage;
        int same_chrome = v->push && v == k->view && !k->loading
                          && old->width == p->width && old->height == p->height
                          && old->scrollable == p->scrollable && old->focus == p->focus
                          && old->back == p->back && old->forward == p->forward
                          && old->x == p->x && old->y == p->y
                          && k->win->scroll_x == p->x && k->win->scroll_y == p->y
                          && !strcmp(old->title, p->title) && !strcmp(old->url, p->url);

        v->damage = (UiBox){0};
        if (v->stage_pixels.data || v->stage_mono) {
            pic_block_free(v->pixels.data);
            pic_block_free(v->mono);
            v->pixels = v->stage_pixels;
            v->mono = v->stage_mono;
            v->img_kind = v->pixels.data ? IMG_MAPPED : IMG_MONO;
            v->stage_pixels = (KyuPixels){0};
            v->stage_mono = NULL;
            v->img_w = v->stage_w;
            v->img_h = v->stage_h;
            v->displayed = v->staged;
            prp_picture_publish(&v->picture);
            if (!v->picture.needs_render) {
                v->recover = v->requested_full = FINDER_FALSE;
            }
            ui_get_color_mode(&mode);
            if (mode.indexed) {
                prp_trim_palette(v);
            }
        }
        if (v->picture.storage == PRP_PIC_NONE && !v->recover) return -1;
        if (v->recover && v->requested_full && !v->push && p == &s->page) {
            strcpy(s->error, "Full picture missing. Press F5 to retry.");
        }
        if (v->loaded && strcmp(v->snapshot.url, p->url) && !p->matches
            && !p->no_match) {
            prp_find_reset(k, v);
        }
        v->snapshot = *p;
        prp_clear_cursors(&v->cursors);
        v->cursors = *map;
        memset(map, 0, sizeof(*map));
        /* The footer times the last user request, not each animation tick. */
        if (!v->push) {
            v->elapsed = (uint32_t)plat_msec() - (v == k->view ? k->started : p->since);
        }
        v->push = FINDER_FALSE;
        v->loaded = FINDER_TRUE;
        if (p != &s->page) {
            ui_invalidate(k->win->x,
                          k->win->y + UI_FRAME + UI_TITLEBAR_H + UI_INFOSTRIP_H,
                          k->win->w, UI_TAB_H);
            return 0;
        }
        if (same_chrome) {
            int x, y, w, h;

            ui_window_scroll_rect(k->win, &x, &y, &w, &h);
            if (w == v->img_w && h == v->img_h) {
                if (damage.w) {
                    ui_invalidate(x + damage.x, y + damage.y, damage.w, damage.h);
                }
                if (k->stats_win) {
                    ui_invalidate_window(k->stats_win);
                }
                pointer_refresh();
                return 0;
            }
        }
        if (v->snapshot.position_reported && !k->prp_scroll_pending) {
            prp_set_position(k, v->snapshot.x, v->snapshot.y);
        }
        prp_show_page(k);
        if (!v->pending_count && prp_ready(s) && k->focus != BTN_ADDR
            && !strcmp(k->submitted, k->address)) {
            set_address(k, s->page.url);
            strcpy(k->submitted, k->address);
        }
    }
    return 0;
}

static void
prp_status(Kyu *k, const char *status, const char *detail, int loading)
{
    char message[sizeof(k->notice)];

    prp_display_text(message, sizeof(message), detail);
    if (k->loading != loading || strcmp(status, k->bar) || strcmp(message, k->notice)) {
        if (k->loading != loading
            && (k->pressed == BTN_REFRESH || k->pressed == BTN_BODY)) {
            k->pressed = -1;
        }
        k->loading = loading;
        kyu_copy_text(k->bar, sizeof(k->bar), status);
        kyu_copy_text(k->notice, sizeof(k->notice), message);
        ui_invalidate_window(k->win);
        pointer_refresh();
    }
}

static void
prp_view_size(Kyu *k, PrpView *v, int maximized)
{
    UiWindow *w = k->win;
    UiWindow zoomed;

    if (maximized) {
        /* Use Finder's zoom margins and permanent chrome, without changing the page. */
        zoomed = *w;
        zoomed.w = UI_SCREEN_W - 2 * UI_ZOOM_MARGIN;
        zoomed.h = UI_SCREEN_H - UI_MENUBAR_H - 2 * UI_ZOOM_MARGIN;
        zoomed.has_scroll = FINDER_FALSE;
        zoomed.fixed_top = UI_INFOSTRIP_H + (k->profile.level == 2 ? UI_TAB_H : 0);
        w = &zoomed;
    }
    body_size(w, &v->width, &v->height);
    if (v->width > PRP_WIDTH_MAX) {
        v->width = PRP_WIDTH_MAX;
    }
    if (v->height > PRP_HEIGHT_MAX) {
        v->height = PRP_HEIGHT_MAX;
    }
    v->percent = k->profile.zoom;
}

static int
prp_submit(Kyu *k, PrpRequest r, uint32_t now)
{
    if (k->view->file) return -1;
    if (k->view->recover) {
        if (k->view->preview_pending
            || (r.action != PRP_REFRESH && r.action != PRP_VIEW)) {
            return -1;
        }
        r.full = FINDER_TRUE;
    }
    if (prp_request(&k->transport.session, &r, now)) {
        return -1;
    }
    if (r.full) {
        k->view->requested_full = FINDER_TRUE;
    }
    k->transfer_status = NULL;
    k->started = now;
    if (r.action == PRP_NAV || r.action == PRP_BACK || r.action == PRP_FORWARD
        || r.action == PRP_RELOAD) {
        prp_clear_input(k);
        prp_clear_wheel(k);
        prp_set_position(k, k->transport.session.page.x, k->transport.session.page.y);
        prp_find_reset(k, k->view);
    }
    return 0;
}

/* The wire still permits only one outstanding operation. Keep UI intent
 * separate from text input and revalidate history when the reply arrives. */
static void
prp_navigate(Kyu *k, PrpAction action)
{
    KyuView *v = k->view;
    int i;

    if (v->recover && v->requested_full && prp_ready(&k->transport.session)) {
        /* Retry a failed baseline before sending the queued command. */
        v->requested_full = FINDER_FALSE;
    }
    if (action == PRP_NAV) {
        v->pending_count = 0;
        strcpy(v->destination, k->address);
    } else if (action == PRP_RELOAD || action == PRP_REFRESH) {
        for (i = 0; i < v->pending_count; i++) {
            if (v->pending[i] == action) return;
        }
    }
    if (v->pending_count == (int)(sizeof(v->pending) / sizeof(*v->pending))) {
        ui_error("Too many pending navigation requests.");
        return;
    }
    v->pending[v->pending_count++] = action;
    set_focus(k, BTN_BODY);
    prp_run(k, plat_msec());
}

static void
prp_dispatch(Kyu *k, uint32_t now)
{
    KyuView *v = k->view;
    PrpSession *s = &k->transport.session;

    if (!prp_ready(s) || k->testing) return;
    if (k->page_command) {
        int cmd = k->page_command;
        int id = k->command_page;

        k->page_command = 0;
        if (cmd >= CMD_PRP_PAGE_0) {
            if (!prp_select_page(s, id)) {
                prp_show_page(k);
            }
        } else if (cmd == CMD_PRP_CLOSE) {
            prp_close_page(s, id, now);
        } else {
            PrpRequest r = {.action = cmd == CMD_PRP_NEW ? PRP_NEWPAGE : PRP_LIST};

            prp_request(s, &r, now);
        }
        return;
    }
    if (v->file || v->preview_pending) return;
    while (v->pending_count) {
        PrpRequest r = {.action = v->pending[0]};

        if (v->recover && r.action != PRP_REFRESH) return;
        v->pending_count--;
        memmove(v->pending, v->pending + 1, v->pending_count * sizeof(*v->pending));
        if (r.action == PRP_NAV) {
            r.text = v->destination;
            strcpy(k->submitted, r.text);
        }
        if (!prp_submit(k, r, now)) return;
    }
    if (v->recover) return;
    /* Each notch has its own target and snapshot, even at a document edge. */
    if (k->wheel_head) {
        PrpWheel *wheel = k->wheel_head;
        PrpRequest r = {.action = PRP_WHEEL,
                        .x = wheel->x,
                        .y = wheel->y,
                        .dx = wheel->dx,
                        .dy = wheel->dy};

        if (!prp_submit(k, r, now)) {
            prp_pop_wheel(k);
        }
        return;
    }
    if (v->pending_find) {
        PrpRequest r = {0};
        int part = v->pending_find;

        v->pending_find = 0;
        if (part == BTN_CLEAR) {
            r.action = PRP_CLEAR;
        } else if (strcmp(v->query, v->searched)
                   || (part == BTN_FIND && !k->transport.session.page.matches)) {
            r.action = PRP_SEARCH;
            r.text = v->query;
        } else {
            r.action = part == BTN_PREV ? PRP_PREV : PRP_NEXT;
        }
        if (!prp_submit(k, r, now)) {
            if (r.action == PRP_CLEAR) {
                prp_find_reset(k, k->view);
            } else if (r.action == PRP_SEARCH) {
                strcpy(v->searched, v->query);
            }
        }
        ui_invalidate_window(k->win);
        return;
    }
    if (k->pending_image || k->pending_zoom) {
        prp_apply_options(k, now);
    }
}

static int
prp_queue_action(Kyu *k, PrpRequest r)
{
    PrpInputAction *item;
    char line[PRP_LINE_N];

    if (r.action == PRP_KEY
        && (prp_encode(&r, k->transport.session.page.id, line)
            || strlen(r.text) >= sizeof(item->name)))
        return -1;
    if (k->input_count == sizeof(k->input_actions) / sizeof(*item)) {
        ui_error("Too many pending keys.");
        return -1;
    }
    item = &k->input_actions[k->input_count++];
    item->offset = strlen(k->keys_pending);
    item->action = r.action;
    item->modifiers = r.modifiers;
    item->x = r.x;
    item->y = r.y;
    if (r.text) {
        strcpy(item->name, r.text);
    }
    return 0;
}

/* Level 1 waits for a snapshot between commands. Level 2 can queue
 * TYPE and KEY together even when neither produces a snapshot. */
static void
prp_flush_input(Kyu *k, uint32_t now)
{
    PrpSession *s = &k->transport.session;
    char *text = k->keys_pending;
    PrpInputAction *item = k->input_actions;

    while (!k->testing && prp_ready(s) && s->page.focus >= 0
           && (k->input_count || *text)) {
        PrpRequest r = {0};
        size_t i, n = k->input_count ? item->offset : strlen(text);

        if (!k->input_count && (int32_t)(now - k->prp_type_due) < 0) return;
        if (n) {
            char saved = text[n];
            int result;

            text[n] = 0;
            r.action = PRP_TYPE;
            r.text = text;
            result = prp_submit(k, r, now);
            text[n] = saved;
            if (result) return;
            memmove(text, text + n, strlen(text + n) + 1);
            memset(text + strlen(text), 0, sizeof(k->keys_pending) - strlen(text));
            for (i = 0; i < k->input_count; i++) {
                item[i].offset -= n;
            }
        } else {
            r.action = item->action;
            r.modifiers = item->modifiers;
            r.text = item->name;
            r.x = item->x;
            r.y = item->y;
            if (prp_submit(k, r, now)) return;
            k->input_count--;
            memmove(item, item + 1, k->input_count * sizeof(*item));
            memset(item + k->input_count, 0, sizeof(*item));
        }
    }
}

static void
prp_next(Kyu *k, uint32_t now)
{
    PrpSession *s = &k->transport.session;
    UiWindow *w = k->win;
    PrpRequest r = {0};
    PrpView v;

    if (!prp_ready(s)) {
        return;
    }
    if (k->view->file || k->view->preview_pending) return;
    if (k->view->recover) {
        if (k->view->requested_full) return;
        prp_view_size(k, &v, FINDER_FALSE);
        if (v.width == s->page.view.width && v.height == s->page.view.height
            && v.percent == s->page.view.percent) {
            r.action = PRP_REFRESH;
            prp_submit(k, r, now);
            return;
        }
        /* An actual resize supplies its own complete snapshot below. */
    }
    if (k->testing) {
        if (!k->samples) {
            k->samples = s->formats;
        }
        if (k->samples < 0) {
            k->testing = FINDER_FALSE;
            return;
        }
        r.action = PRP_SAMPLE;
        r.view = k->sample_view;
        r.format = k->samples & -k->samples;
        k->samples -= r.format;
        if (!k->samples) {
            k->samples = -1;
        }
        prp_submit(k, r, plat_msec());
        return;
    }
    if ((k->input_count || k->keys_pending[0]) && s->page.focus >= 0) {
        prp_flush_input(k, now);
        return;
    }
    prp_view_size(k, &v, FINDER_FALSE);
    if ((ui_get()->tracking == UI_TRACK_GROW && ui_get()->track_win == slot_of(w))
        || k->pend_w != v.width || k->pend_h != v.height) {
        k->pend_w = v.width;
        k->pend_h = v.height;
        k->settled = now + 100;
        return;
    }
    if ((int32_t)(now - k->settled) < 0) {
        return;
    }
    /* Do not automatically retry the same rejected VIEW. A new command
     * or a different geometry can still proceed after a server error. */
    if ((v.width != s->page.view.width || v.height != s->page.view.height
         || v.percent != s->page.view.percent)
        && (v.width != s->page.rejected_view.width
            || v.height != s->page.rejected_view.height
            || v.percent != s->page.rejected_view.percent)) {
        /* A transient Find row can disappear before the debounce expires.
         * The baseline changes only once a real VIEW is queued. */
        r.action = PRP_VIEW;
        r.view = v;
        r.full = kyu_level2();
        if (!prp_submit(k, r, now) && r.full) {
            prp_freeze(k->view);
        }
    } else if (!k->view->recover && s->scroll && k->prp_scroll_pending
               && (int32_t)(now - k->prp_scroll_due) >= 0) {
        r.action = PRP_SCROLL;
        r.x = w->scroll_x;
        r.y = w->scroll_y;
        if ((r.x == s->page.x && r.y == s->page.y) || !prp_submit(k, r, now)) {
            k->prp_scroll_pending = FINDER_FALSE;
        }
    }
}

static void
swap_report(Kyu *k, const char *reason)
{
    if (!k->swap_warning) {
        kyu_debug(FINDER_TRUE, KYU_LOCAL, reason);
        k->swap_warning = FINDER_TRUE;
        k->transfer_status = "Cache error";
    }
}

/* Rank pictured tabs by selection only. An unselected popup sorts behind
 * every previously visited page. Slot order breaks ties between popups. */
static KyuView *
swap_candidate(Kyu *k)
{
    KyuView *save = NULL, *load = NULL;
    int limit = k->profile.inactive_tabs;
    int i, j;

    if (k->view->file && !k->view->swap_failed) return k->view;
    for (i = 0; i < PRP_PAGE_LIMIT; i++) {
        KyuView *v = &k->views[i];
        int rank = 0;

        if (v == k->view || !v->used || !v->loaded || v->swap_failed
            || v->picture.storage == PRP_PIC_NONE || v->stage_mono
            || v->stage_pixels.data) {
            continue;
        }
        for (j = 0; j < PRP_PAGE_LIMIT; j++) {
            KyuView *other = &k->views[j];

            if (other != k->view && other->picture.storage != PRP_PIC_NONE
                && (other->selected > v->selected
                    || (other->selected == v->selected && j < i))) {
                rank++;
            }
        }
        if (limit == PRP_INACTIVE_ALL || rank < limit) {
            if (v->file && (!load || v->selected > load->selected)) {
                load = v;
            }
        } else if (!v->file && (!save || v->selected < save->selected)) {
            save = v;
        }
    }
    return save ? save : load;
}

static int
swap_tick(Kyu *k)
{
    enum { SWAP_BUDGET_MS = 16 };
    unsigned long start = plat_msec();
    KyuView *v = swap_candidate(k);
    PrpSwap *swap = &k->swap;
    unsigned char *restored = NULL;
    int result, reading;

    /* Release, slot reuse and selection can occur in the network pump.
     * Never dereference a source retained across calls to the pump. */
    if (k->job
        && (k->job != v
            || (v->picture.work != PRP_PIC_SAVING
                && v->picture.work != PRP_PIC_RESTORING))) {
        if (k->job->picture.work == PRP_PIC_SAVING
            || k->job->picture.work == PRP_PIC_RESTORING) {
            k->job->picture.work = PRP_PIC_IDLE;
        }
        prp_swap_cancel(swap);
        k->job = NULL;
    }
    if (prp_swap_collect(swap)) {
        swap_report(k, "Could not remove a page cache file");
    }
    if (!v) return FINDER_FALSE;
    reading = v->file != NULL;
    if (!k->job) {
        PrpSwapKey key = {
            k->token,           v->id,
            v->slot_generation, v->picture.revision,
            k->display_serial,  v->img_w,
            v->img_h,           v->img_kind == IMG_MONO ? 1 : v->pixels.bits};

        result =
            reading ? prp_swap_load(swap, &key, v->file) : prp_swap_save(swap, &key);
        if (result != SWAP_MORE) {
            goto failed;
        }
        k->job = v;
        v->picture.work = reading ? PRP_PIC_RESTORING : PRP_PIC_SAVING;
    }
    /* Keep the same source pinned for this slice. Re-evaluate the selected
     * tab and service the network before the next slice. */
    do {
        result = prp_swap_step(swap, v->mono ? v->mono : v->pixels.data, &v->file,
                               &restored);
    } while (result == SWAP_MORE && plat_msec() - start < SWAP_BUDGET_MS);
    if (result == SWAP_MORE) return FINDER_TRUE;
    if (result != SWAP_DONE) {
        goto failed;
    }
    if (reading) {
        v->file = NULL;
        if (v->img_kind == IMG_MONO) {
            v->mono = restored;
        } else {
            v->pixels.data = restored;
        }
        v->picture.storage = PRP_PIC_RAM;
        if (v == k->view) {
            v->preview_pending = v->recover;
            ui_invalidate_window(k->win);
            pointer_refresh();
        }
    } else {
        pic_block_free(v->mono);
        pic_block_free(v->pixels.data);
        v->mono = v->pixels.data = NULL;
        v->picture.storage = PRP_PIC_DISK;
        if (k->view->file) {
            k->view->swap_failed = FINDER_FALSE;
        }
    }
    v->picture.work = PRP_PIC_IDLE;
    k->job = NULL;
    return FINDER_TRUE;

failed:
    v->picture.work = PRP_PIC_IDLE;
    k->job = NULL;
    v->swap_failed = FINDER_TRUE;
    if (reading && result != SWAP_NO_RAM) {
        v->file->retired = FINDER_TRUE;
        v->file = NULL;
        free_image(v);
        v->picture.storage = PRP_PIC_NONE;
        v->preview_pending = FINDER_FALSE;
        prp_freeze(v);
        v->requested_full = FINDER_FALSE;
    }
    swap_report(k, !reading ? "Page cache write failed. Keeping picture in RAM."
                   : result == SWAP_NO_RAM
                       ? "Not enough memory to restore page. Reselect to retry."
                       : "Invalid page cache. Requesting a full picture on selection.");
    return FINDER_TRUE;
}

static void
prp_run(Kyu *k, uint32_t now)
{
    PrpSession *s = &k->transport.session;
    int result, fresh, swapping = FINDER_FALSE;
    int idle = (s->features & PRP_F_UPDATES) && s->offer.updates > 20
                   ? 1000 / s->offer.updates
                   : 50;

    /* Observe input before an incoming SIZE can replace the offsets. */
    prp_track_scroll(k, now + PRP_SCROLL_IDLE_MS);
    prp_dispatch(k, now);
    prp_flush_input(k, now);
    k->transport.yield_when_ready = prp_pending(k);
    result = prp_pump(&k->transport, now);
    if (result > 0) {
        prp_dispatch(k, now);
        swapping = kyu_level2() && s->state == PRP_ACTIVE && swap_tick(k);

        if (kyu_level2() && !k->view->file && !k->view->recover) {
            prp_mouse_tick(k, now);
            if (k->pointer.pending && k->profile.mouse_rate > 20) {
                idle = 1000 / k->profile.mouse_rate;
            }
        }
        prp_next(k, now);
        if (k->keys_pending[0] && (int32_t)(k->prp_type_due - now) > 0
            && k->prp_type_due - now < (unsigned)idle) {
            idle = k->prp_type_due - now;
        }
    }
    /* Zero delay yields to Finder and resumes on its next pass without
     * waiting for a DOS timer tick between batches. */
    if (result > 0
        && app_module_schedule_id(KYU_ID, k->token,
                                  swapping ? 0
                                  : s->queued || k->download.attached || k->uploading
                                      ? 1
                                  : prp_ready(s) ? idle
                                                 : 10,
                                  KYU_WORK)) {
        prp_fail(s, "Cannot schedule PRP.");
        result = -1;
    }
    if (k->uploading && (!k->uploading->upload.attached || s->state == PRP_CLOSING)) {
        if (s->state == PRP_CLOSING) {
            prp_transfer_cancel(&k->uploading->upload);
        }
        k->uploading = NULL;
        download_end(&k->progress);
        k->busy = FINDER_FALSE;
    }
    if (k->display_resuming && s->state == PRP_ACTIVE) {
        k->display_resuming = FINDER_FALSE;
    }
    fresh = result <= 0 && k->display_resuming && !strcmp(s->error, "resume failed");
    if (fresh || (result < 0 && s->resume.count && !k->testing)) {
        /* Only a rejected display resume falls back to a blank session.
         * Socket loss still gets exactly one immediate resume attempt. */
        PrpResume saved = s->resume;

        prp_disconnect(k);
        k->started = now;
        if (!prp_start(k, fresh ? NULL : &saved, NULL, now)) {
            prp_status(k, fresh ? "Connecting" : "Resuming", "", FINDER_TRUE);
            if (app_module_schedule_id(KYU_ID, k->token, 1, KYU_WORK)) {
                prp_disconnect(k);
                prp_status(k, "Offline", "Press Go to reconnect.", FINDER_FALSE);
            }
        }
        return;
    }
    if (result <= 0) {
        const char *reason = *s->error ? s->error : "Connection closed.";

        if (!strcmp(reason, "resume failed")) {
            reason = "Resume failed. Press Go for a new session.";
        } else if (!strcmp(reason, "resumed")) {
            reason = "Session opened elsewhere. Press Go for a new session.";
        }
        prp_status(k, "Offline", reason, FINDER_FALSE);
        prp_disconnect(k);
    } else if (s->state == PRP_CLOSING) {
        if (prp_download_cancel(&k->download)) {
            kyu_debug(FINDER_TRUE, KYU_LOCAL, "Download cleanup failed");
        }
        download_end(&k->progress);
        k->busy = FINDER_FALSE;
        prp_status(k, "Closing", s->error, FINDER_TRUE);
    } else if (s->resume.count) {
        prp_status(k, "Resuming", "", FINDER_TRUE);
    } else if (k->view->file) {
        prp_status(k, k->view->swap_failed ? "Out of RAM" : "Restoring",
                   k->view->swap_failed ? "Reselect tab to retry." : "", FINDER_FALSE);
    } else if (k->view->recover) {
        int retry = k->view->requested_full && prp_ready(s);

        if (retry) {
            k->view->pending_count = 0;
        }
        prp_status(k, retry ? "Retry F5" : "Refreshing", s->error,
                   !retry && !s->page.view_pending);
    } else if (s->page.stopping) {
        prp_status(k, "Stopping", "", FINDER_FALSE);
    } else if (k->view->pending_count || s->page.navigating || s->page.loading
               || s->page.refreshing || k->testing || s->state != PRP_ACTIVE) {
        prp_status(k, s->state == PRP_CONNECTING ? "Connecting" : "Loading", "",
                   FINDER_TRUE);
    } else if (prp_ready(s)) {
        char done[32];

        snprintf(done, sizeof(done), "Done %lu.%02lu s",
                 (unsigned long)k->view->elapsed / 1000,
                 (unsigned long)(k->view->elapsed % 1000) / 10);
        prp_status(k,
                   *s->error            ? "Failed"
                   : k->transfer_status ? k->transfer_status
                   : !s->scroll         ? "No scroll"
                                        : done,
                   s->error, FINDER_FALSE);

    } else if (k->loading || (s->page.waiting && !s->page.changed)) {
        prp_status(k, "Updating", "", FINDER_FALSE);
    }
}

static void
prp_image_receipt(const PrpImage *image, size_t size, int failed)
{
    kyu_debug_image(FINDER_TRUE, prp_format_name(image->format), image->width,
                    image->height, (long)size, failed);
}

static PrpOffer
prp_offer(const PrpSettings *p)
{
    PrpOffer offer = {{0, 0, p->zoom},
                      PRP_PNG | PRP_JPEG | PRP_GIF,
                      !strcmp(p->type, "jpeg")  ? PRP_JPEG
                      : !strcmp(p->type, "gif") ? PRP_GIF
                                                : PRP_PNG,
                      !strcmp(p->type, "jpeg") ? 0 : (int)strtol(p->colors, NULL, 10),
                      p->quality,
                      p->dither[0],
                      p->level == 2 ? PRP_F_ALL : PRP_F_SCROLL,
                      p->updates,
                      p->popup};

    return offer;
}

static int
prp_start(Kyu *k, const PrpResume *saved, const char *target, uint32_t now)
{
    PrpSession *s = &k->transport.session;
    PrpOffer offer = prp_offer(&k->profile);

    prp_view_size(k, &offer.view, FINDER_FALSE);
    if (curl_hold()) {
        k->testing = FINDER_FALSE;
        prp_status(k, "Offline", "Networking unavailable.", FINDER_FALSE);
        return -1;
    }
    prp_release_views(k, FINDER_FALSE);
    k->view = &k->views[0];
    strcpy(k->win->title, "Kyushiki");
    if ((saved ? prp_resume(s, &offer, saved, prp_sink, k, now)
               : prp_begin(s, &offer, target, prp_sink, k, now))
        || prp_connect(&k->transport, g_curl, finder_curl_websocket(), k->profile.host,
                       k->profile.tls, finder_curl_set_ca)) {
        prp_status(k, "Offline", s->error, FINDER_FALSE);
        prp_disconnect(k);
        return -1;
    }
    s->trace_received = kyu_debug_received;
    s->trace_sent = kyu_debug_sent;
    s->trace_image = prp_image_receipt;
    /* Stale scheduled work cannot service a replacement connection. */
    if (++k->token < 4) {
        k->token = 4;
    }
    return 0;
}

static void
prp_go(Kyu *k)
{
    PrpSession *s = &k->transport.session;
    PrpRequest nav = {.action = PRP_NAV, .text = k->address};
    uint32_t now = plat_msec();

    if (k->transport.attached && !button_enabled(k, BTN_GO)) return;
    k->display_resuming = !k->transport.attached && s->resume.count && !k->testing
                          && !strcmp(k->address, k->submitted);
    if (!k->display_resuming && !k->testing && *k->clipped
        && !strcmp(k->address, k->clipped)) {
        ui_error("Enter the full address first.");
        return;
    }
    if (!*k->profile.host) {
        open_settings(k);
        return;
    }
    if (k->transport.attached) {
        char line[PRP_LINE_N];

        if (prp_encode(&nav, 0, line)) {
            ui_error("Enter a page address.");
            return;
        }
        if (s->state == PRP_ACTIVE) {
            prp_navigate(k, PRP_NAV);
            return;
        }
        strcpy(s->target, k->address);
    } else if (prp_start(k, k->display_resuming ? &s->resume : NULL,
                         k->testing ? NULL : k->address, now)) {
        return;
    }
    k->transfer_status = NULL;
    k->started = now;
    strcpy(k->submitted, k->address);
    set_focus(k, BTN_BODY);
    prp_run(k, now);
}

static void
do_go(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    if (k->prp) {
        prp_go(k);
        return;
    }
    if (!*k->set.host) {
        open_settings(k);
        return;
    }
    kyu_copy_text(k->nav, KYU_URL_N, k->address);
    wrp_page_action(w, WRP_ACT_GO, k->nav[0] != '\0' ? k->nav : NULL, NULL);
}

const char *
kyu_current_url(void)
{
    Kyu *k = model_of(g_win);
    const char *url;

    if (!k || !k->view->loaded || k->testing || (!k->prp && (k->loading || k->busy))) {
        return NULL;
    }
    if (k->prp) {
        const PrpPage *p = &k->view->snapshot;

        if (p->url_clipped) return NULL;
        url = p->url;
    } else {
        if (k->page.url_clipped) return NULL;
        url = *k->page.landed ? k->page.landed : k->stats.page_url;
    }
    return kyu_bookmark_url(url) ? url : NULL;
}

const char *
kyu_current_title(void)
{
    Kyu *k = model_of(g_win);

    return k && k->prp ? k->view->snapshot.title : NULL;
}

int
kyu_can_visit(void)
{
    Kyu *k = model_of(g_win);

    return k && !k->busy && !k->testing && (k->prp || !k->loading)
           && button_enabled(k, BTN_GO);
}

void
kyu_visit(const char *url)
{
    Kyu *k = model_of(g_win);

    ui_window_raise(slot_of(g_win));
    set_address(k, url);
    ui_invalidate_window(g_win);
    do_go(g_win);
}

static void
do_stop(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    if (k->prp) {
        PrpSession *s = &k->transport.session;
        PrpRequest stop = {.action = PRP_STOP};
        KyuView *v = k->view;
        uint32_t now = plat_msec();

        if (!prp_can_stop(k)) return;
        if (s->state != PRP_ACTIVE) {
            /* No live document during connection or session recovery. */
            prp_disconnect(k);
            prp_status(k, "Stopped", "", FINDER_FALSE);
            return;
        }
        if (k->testing) {
            k->testing = FINDER_FALSE;
            k->samples = 0;
        } else {
            if (!s->page.stopping && prp_request(s, &stop, now)) {
                ui_error("Cannot send Stop.");
                return;
            }
            /* Drop only this tab's queued navigation. Its current picture,
             * other tabs and transfer grants remain valid. */
            v->pending_count = 0;
            v->destination[0] = 0;
            v->challenge = 0;
            memset(v->realm, 0, sizeof(v->realm));
        }
        prp_clear_wheel(k);
        if (!k->busy && k->loading) {
            k->transfer_status = "Stopped";
        }
        prp_run(k, now);
        return;
    }
    if (k->busy) {
        k->stop_req = FINDER_TRUE;
        return;
    }
    wrp_page_action(w, WRP_ACT_STOP, k->nav[0] != '\0' ? k->nav : NULL, "St");
}

static void send_keyboard(UiWindow *w);

static void
activate(UiWindow *w, int part)
{
    Kyu *k;

    k = model_of(w);
    if (!button_enabled(k, part)) return;
    if (part >= BTN_FIND) {
        k->view->pending_find = part;
        set_focus(k, BTN_FIND);
        prp_run(k, plat_msec());
        return;
    }
    if (part == BTN_REFRESH && k->loading) {
        do_stop(w);
        return;
    }
    if (k->prp && part >= BTN_BACK && part <= BTN_REFRESH) {
        static const PrpAction actions[] = {PRP_BACK, PRP_FORWARD, PRP_RELOAD,
                                            PRP_REFRESH};

        prp_navigate(k, actions[part - BTN_BACK]);
    } else if (part == BTN_BACK) {
        wrp_page_action(w, WRP_ACT_BACK, k->nav[0] != '\0' ? k->nav : NULL, "Bk");
    } else if (part == BTN_RELOAD) {
        wrp_page_action(w, WRP_ACT_RELOAD, k->nav[0] != '\0' ? k->nav : NULL, "Re");
    } else if (part == BTN_REFRESH && page_ready(k)) {
        /* WRP captures its current tab after Fn=St without navigating. */
        wrp_page_action(w, WRP_ACT_REFRESH,
                        k->page.landed[0] != '\0' ? k->page.landed : k->nav, "St");
    } else if (part == BTN_BOOKMARK) {
        kyu_books_toggle();
    } else if (part == BTN_GO) {
        do_go(w);
    } else if (part == BTN_KB) {
        send_keyboard(w);
    }
}

static void
wrp_typing_wait(Kyu *k, unsigned remaining)
{
    /* Wake when the displayed seconds change, or when it is time to send. */
    k->typing_seconds = 1u + (remaining - 1u) / 1000u;
    invalidate_footer(k);
    app_module_schedule_id(KYU_ID, TOK_TYPE, 1u + (remaining - 1u) % 1000u,
                           DF_APP_WORK_NORMAL);
}

static void
wrp_arm_typing(Kyu *k)
{
    unsigned delay;

    wrp_cancel_typing(k);
    if (k->set.refresh <= 0 || !k->view->loaded) {
        return;
    }
    delay = (unsigned)k->set.refresh * 1000u;
    plat_log("kyu typing wait ms=%u", delay);
    /* Normal context only, so the wait cannot fire inside a request. */
    k->typing_until = (uint32_t)ui_now_ms() + delay;
    wrp_typing_wait(k, delay);
}

static void
wrp_queue_text(Kyu *k, const char *text)
{
    if (k == NULL || text == NULL || text[0] == '\0') {
        return;
    }
    wrp_keys_push(k->keys_pending, (int)sizeof(k->keys_pending), text);
    wrp_keys_echo(k->keys_echo, (int)sizeof(k->keys_echo), text,
                  k->page.kb == WRP_KB_PASSWORD);
}

static int
wrp_queue_typing(Kyu *k, const UiInputEvent *ev)
{
    int key;
    char step[2];

    if (k == NULL || ev == NULL || !wrp_keys_allowed(k->page.kb)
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
    wrp_queue_text(k, step);
    return FINDER_TRUE;
}

static void
wrp_post_keys(UiWindow *w, const char *text)
{
    Kyu *k;
    char url[KYU_URL_N], small_body[KYU_KEYS_BODY_N], *body;
    WrpHttpResult result;
    unsigned long started;
    int n, cap;

    k = model_of(w);
    if (!keys_send_enabled(k)) {
        return;
    }
    if (wrp_resolve(k->set.host, "/keys", url, (int)sizeof(url)) != 0) {
        return;
    }
    n = (int)strlen(text);
    cap = 2 + n * 3 + 1;
    body = cap <= (int)sizeof(small_body) ? small_body : malloc((size_t)cap);
    if (body == NULL) {
        plat_beep();
        return;
    }
    if (wrp_keys_body(text, body, cap) != 0) {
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
    wrp_exchange(k, url, body, NULL, &result);
    if (body != small_body) free(body);
    plat_log_step(started, "kyu keys status=%ld stopped=%d", result.code,
                  result.stopped);
    k->keys_quiet = FINDER_FALSE;
    k->busy = FINDER_FALSE;
    wrp_release_response(&result);
    ui_invalidate_window(w);
    wrp_after_request(w);
}

static void
wrp_send_pending(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (keys_send_enabled(k) && k->keys_pending[0] != '\0') {
        wrp_post_keys(w, k->keys_pending);
    }
}

static int g_returning;

static void
wrp_after_request(UiWindow *w)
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
        wrp_send_return(w);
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
        wrp_cancel_typing(k);
        wrp_send_pending(w);
        return;
    }
    wrp_arm_typing(k);
}

static void
prp_input(Kyu *k, const char *text, int immediate)
{
    size_t i, n = strlen(k->keys_pending), add = strlen(text);
    uint32_t now = plat_msec();

    if (!keys_enabled(k)) return;
    for (i = 0; i < add; i++) {
        if ((unsigned char)text[i] < 32 || (unsigned char)text[i] > 126) {
            ui_error("Use one line of printable ASCII.");
            return;
        }
    }
    if (n + add > KYU_KEYS_N) {
        ui_error("Too much pending text (255 characters).");
        return;
    }
    memcpy(k->keys_pending + n, text, add + 1);
    set_focus(k, BTN_BODY);
    if (immediate || n + add == KYU_KEYS_N) {
        k->prp_type_due = now;
        prp_run(k, now);
    } else {
        k->prp_type_due = now + prp_delays_ms[k->profile.delay_index];
    }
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
    if (k->prp) {
        unsigned generation = k->generation;

        if (ui_prompt("Text to send", "Send", "", text, sizeof(text)) == 1 && text[0]
            && generation == k->generation) {
            prp_input(k, text, FINDER_TRUE);
        }
        memset(text, 0, sizeof(text));
        return;
    }
    wrp_cancel_typing(k);
    text[0] = '\0';
    if (ui_prompt("Text to send", "Send", "", text, (int)sizeof(text)) != 1
        || text[0] == '\0') {
        wrp_after_request(w);
        return;
    }
    wrp_queue_text(k, text);
    ui_invalidate_window(w);
    wrp_send_pending(w);
    if (!k->stop_req && k->set.refresh > 0 && k->view->loaded) {
        wrp_arm_typing(k);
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
    if (k->prp) {
        prp_input(k, clip, FINDER_TRUE);
        memset(clip, 0, n);
        free(text);
        return;
    }
    memcpy(text, k->keys_pending, pending);
    wrp_cancel_typing(k);
    wrp_keys_echo(k->keys_echo, (int)sizeof(k->keys_echo), clip,
                  k->page.kb == WRP_KB_PASSWORD);
    wrp_post_keys(w, text);
    free(text);
    if (!k->stop_req && k->set.refresh > 0 && k->view->loaded) {
        wrp_arm_typing(k);
    }
}

static void
wrp_send_return(UiWindow *w)
{
    Kyu *k;

    k = model_of(w);
    if (k == NULL || g_returning) {
        return;
    }
    g_returning = FINDER_TRUE;
    k->keys_return = FINDER_FALSE;
    wrp_cancel_typing(k);
    wrp_send_pending(w);
    if (!k->stop_req) {
        wrp_page_action(w, WRP_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, "Rt");
    }
    if (!k->stop_req) {
        wrp_page_action(w, WRP_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, "St");
    }
    g_returning = FINDER_FALSE;
    wrp_after_request(w);
}

static void
wrp_typing_due(UiWindow *w, uint32_t now)
{
    Kyu *k;
    int32_t remaining;

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    remaining = (int32_t)(k->typing_until - now);
    if (remaining > 0) {
        wrp_typing_wait(k, (unsigned)remaining);
        return;
    }
    wrp_cancel_typing(k);
    plat_log("kyu typing due n=%d", (int)strlen(k->keys_pending));
    if (k->busy) {
        k->keys_defer = FINDER_TRUE;
        return;
    }
    wrp_send_pending(w);
    if (k->stop_req) {
        return;
    }
    if (k->set.refresh > 0 && k->view->loaded && wrp_keys_allowed(k->page.kb)) {
        wrp_page_action(w, WRP_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, "St");
    }
    wrp_after_request(w);
}

static void
wrp_typed_char(UiWindow *w, int ch)
{
    Kyu *k;
    char step[2];

    k = model_of(w);
    if (k == NULL) {
        return;
    }
    step[0] = (char)(ch & 255);
    step[1] = '\0';
    wrp_queue_text(k, step);
    ui_invalidate_window(w);
    if (k->busy) {
        k->keys_defer = FINDER_TRUE;
        return;
    }
    if (k->keys_pending[0] == '\0') {
        wrp_cancel_typing(k);
        return;
    }
    wrp_after_request(w);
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

static unsigned
prp_modifiers(const UiInputEvent *ev)
{
    return (ev->modifiers & UI_MOD_SHIFT ? PRP_SHIFT : 0)
           | (ev->modifiers & UI_MOD_CTRL ? PRP_CTRL : 0)
           | (ev->modifiers & UI_MOD_ALT ? PRP_ALT : 0);
}

static int
prp_remote_key(Kyu *k, const UiInputEvent *ev)
{
    static const struct {
        int key;
        const char *name;
    } keys[] = {{UI_KEY_TAB, "tab"},
                {UI_KEY_BACK_TAB, "tab"},
                {UI_KEY_ESCAPE, "escape"},
                {UI_KEY_RETURN, "enter"},
                {UI_KEY_BACKSPACE, "backspace"},
                {UI_KEY_DELETE, "delete"},
                {UI_KEY_CONTROL_BACKSPACE, "backspace"},
                {UI_KEY_SPACE, "space"},
                {UI_KEY_LEFT, "left"},
                {UI_KEY_RIGHT, "right"},
                {UI_KEY_UP, "up"},
                {UI_KEY_DOWN, "down"},
                {UI_KEY_CONTROL_LEFT, "left"},
                {UI_KEY_CONTROL_RIGHT, "right"},
                {UI_KEY_HOME, "home"},
                {UI_KEY_END, "end"},
                {UI_KEY_PAGE_UP, "pageup"},
                {UI_KEY_PAGE_DOWN, "pagedown"},
                {UI_KEY_SHIFT_LEFT, "left"},
                {UI_KEY_SHIFT_RIGHT, "right"},
                {UI_KEY_SHIFT_UP, "up"},
                {UI_KEY_SHIFT_DOWN, "down"},
                {UI_KEY_SHIFT_HOME, "home"},
                {UI_KEY_SHIFT_END, "end"},
                {UI_KEY_SHIFT_PAGE_UP, "pageup"},
                {UI_KEY_SHIFT_PAGE_DOWN, "pagedown"}};
    char text[2] = {0};
    PrpRequest r = {.action = PRP_KEY, .modifiers = prp_modifiers(ev)};
    int key = ev->key;
    size_t i;
    uint32_t now = plat_msec();

    if (key == UI_KEY_CONTROL_V) return FINDER_FALSE;
    if ((r.modifiers & PRP_CTRL) && key >= 1 && key <= 26) {
        text[0] = 'a' + key - 1;
        r.text = text;
    } else if ((key == 32 && !r.modifiers)
               || (key > 32 && key <= 126 && !(r.modifiers & (PRP_CTRL | PRP_ALT)))) {
        text[0] = key;
        prp_input(k, text, FINDER_FALSE);
        return FINDER_TRUE;
    } else if (key > 32 && key <= 126) {
        text[0] = key >= 'A' && key <= 'Z' ? key + 32 : key;
        r.text = text;
    } else {
        for (i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
            if (key == keys[i].key) {
                r.text = keys[i].name;
                break;
            }
        }
        if (key == UI_KEY_BACK_TAB) {
            r.modifiers |= PRP_SHIFT;
        }
    }
    if (!r.text) return FINDER_FALSE;
    if (!prp_queue_action(k, r)) {
        prp_run(k, now);
    }
    return FINDER_TRUE;
}

static int
prp_digit(int key, int ctrl)
{
    /* DOS stores Ctrl+1 through Ctrl+0 as extended scan codes. */
    if (key >= 0x0102 && key <= 0x010b) return (key - 0x0101) % 10;
    if (ctrl && key >= '0' && key <= '9') return key - '0';
    return -1;
}

static int
shortcut_key(const UiInputEvent *ev)
{
    int key;

    key = (int)ev->key;
    if (key == UI_KEY_CONTROL_D || key == UI_KEY_CONTROL_L || key == UI_KEY_CONTROL_R
        || key == UI_KEY_ALT_LEFT || key == UI_KEY_ALT_RIGHT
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
    if (k->pointer.armed && key == UI_KEY_ESCAPE) {
        prp_pointer_reset(k);
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (kyu_level2()
        && (key == UI_KEY_CONTROL_F || key == UI_KEY_CONTROL_N
            || prp_digit(key, ev->modifiers & UI_MOD_CTRL) >= 0))
        return FINDER_FALSE;
    if (shortcut_key(ev)) {
        return FINDER_FALSE;
    }
    if (k->prp && key == UI_KEY_ESCAPE && k->focus < BTN_FIND && prp_can_stop(k)) {
        do_stop(w);
        return FINDER_TRUE;
    }
    if (page_selection(k)) {
        if (key == UI_KEY_CONTROL_C || key == UI_KEY_CONTROL_A) return FINDER_FALSE;
        /* Remote Cut could delete text without copying it to Finder. */
        if (key == UI_KEY_CONTROL_X) return FINDER_TRUE;
    }
    if (kyu_level2() && k->focus == BTN_BODY && keys_enabled(k)) {
        return prp_remote_key(k, ev);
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
    if (key == UI_KEY_ESCAPE && k->focus >= BTN_FIND) {
        k->view->pending_find = 0;
        k->view->finding = FINDER_FALSE;
        set_focus(k, BTN_BODY);
        measure(w);
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (k->focus == BTN_FIND) {
        if (key == UI_KEY_RETURN || key == '\n') {
            activate(w, BTN_FIND);
        } else if (ui_field_input(k->view->query, &k->find_field, ev)) {
            k->view->pending_find = 0;
            ui_invalidate_window(w);
        } else {
            return FINDER_FALSE;
        }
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
    if (k->prp) {
        if (k->view->recover || k->view->file) return FINDER_TRUE;
        if (key == UI_KEY_PAGE_DOWN || key == UI_KEY_PAGE_UP) {
            int h = k->view->snapshot.view.height;
            int max = w->content_h - h;

            if (!k->transport.session.scroll || max <= 0) {
                return FINDER_TRUE;
            }
            if (key == UI_KEY_PAGE_DOWN) {
                w->scroll_y = w->scroll_y >= max - h ? max : w->scroll_y + h;
            } else {
                w->scroll_y = w->scroll_y < h ? 0 : w->scroll_y - h;
            }
            /* Page Up/Down explicitly asks for a full viewport. */
            prp_track_scroll(k, plat_msec());
            ui_invalidate_window(w);
            return FINDER_TRUE;
        }
        if (keys_enabled(k)) {
            char text[2] = {(char)key, 0};

            if (key == UI_KEY_RETURN || key == '\n' || key == '\r'
                || key == UI_KEY_BACKSPACE || key == 8) {
                PrpRequest r = {0};

                r.action =
                    key == UI_KEY_BACKSPACE || key == 8 ? PRP_BACKSPACE : PRP_ENTER;
                if (!prp_queue_action(k, r)) {
                    prp_run(k, plat_msec());
                }
            } else if (key >= 32 && key <= 255) {
                prp_input(k, text, FINDER_FALSE);
            } else {
                return FINDER_FALSE;
            }
            return FINDER_TRUE;
        }
        if (!ui_input_scroll_key(w, ev)) return FINDER_FALSE;
        prp_track_scroll(k, plat_msec());
        return FINDER_TRUE;
    }
    if (k->page.kb == WRP_KB_TEXT || k->page.kb == WRP_KB_PASSWORD) {
        if (key == UI_KEY_RETURN || key == '\n' || key == '\r') {
            if (k->busy) {
                k->keys_return = FINDER_TRUE;
                k->keys_defer = FINDER_TRUE;
            } else {
                wrp_send_return(w);
            }
            return FINDER_TRUE;
        }
        if (key == UI_KEY_BACKSPACE || key == 8) {
            wrp_typed_char(w, 8);
            return FINDER_TRUE;
        }
        if (key == UI_KEY_LEFT || key == UI_KEY_RIGHT || key == UI_KEY_UP
            || key == UI_KEY_DOWN || key == UI_KEY_HOME || key == UI_KEY_END
            || key == UI_KEY_PAGE_UP || key == UI_KEY_PAGE_DOWN) {
            return FINDER_TRUE;
        }
        if (key >= 32 && key <= 126) {
            wrp_typed_char(w, key);
            return FINDER_TRUE;
        }
        return FINDER_FALSE;
    }
    return scroll_local(w, ev);
}

static void
wrp_click_page(UiWindow *w, int mx, int my)
{
    Kyu *k;
    int sx, sy, sw, sh, x, y;
    char url[KYU_URL_N];

    k = model_of(w);
    if (k == NULL || k->busy || !k->view->loaded || k->page.map[0] == '\0') {
        return;
    }
    ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
    if (!ui_in_rect(mx, my, sx, sy, sw, sh)) {
        return;
    }
    x = mx - sx;
    y = my - sy + w->scroll_y;
    if (wrp_click_url(k->set.host, k->page.map, x, y, url, (int)sizeof(url)) != 0) {
        return;
    }
    wrp_page_action(w, WRP_ACT_CLICK, url, NULL);
}

static int
prp_page_point(Kyu *k, int mx, int my, int *px, int *py)
{
    UiWindow *w = k->win;
    int x, y, width, height;

    ui_window_scroll_rect(w, &x, &y, &width, &height);
    *px = mx - x;
    *py = my - y;
    return ui_in_rect(mx, my, x, y, width, height) && !notice_hit(k, mx, my)
           && *px < k->view->img_w && *py < k->view->img_h
           && w->scroll_x == k->view->snapshot.x && w->scroll_y == k->view->snapshot.y;
}

static int
prp_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    Kyu *k = model_of(w);
    PrpSession *s = &k->transport.session;
    PrpWheel *wheel;
    int x, y;

    if (!s->scroll || s->state != PRP_ACTIVE || !k->view->loaded || k->busy
        || k->view->file || k->view->recover || k->view->preview_pending
        || k->view->pending_count || k->page_command || k->testing || s->page.navigating
        || s->page.loading || s->page.view_pending
        || !prp_page_point(k, mx, my, &x, &y)) {
        return FINDER_FALSE;
    }
    wheel = malloc(sizeof(*wheel));
    if (!wheel) {
        ui_error("Not enough memory to scroll.");
        return FINDER_TRUE;
    }
    *wheel = (PrpWheel){x, y, dx * w->wheel_step_x, dy * w->wheel_step_y, NULL};
    if (k->wheel_tail) {
        k->wheel_tail->next = wheel;
    } else {
        k->wheel_head = wheel;
    }
    k->wheel_tail = wheel;
    prp_run(k, plat_msec());
    return FINDER_TRUE;
}

static void
prp_pointer_reset(Kyu *k)
{
    UiState *ui = ui_get();

    if (k->pointer.physical && ui->tracking == UI_TRACK_BTN
        && ui->track_win == slot_of(k->win)) {
        ui->tracking = UI_TRACK_NONE;
    }
    memset(&k->pointer, 0, sizeof(k->pointer));
}

static int
prp_motion(Kyu *k, uint32_t now, int flush)
{
    PrpPointer *g = &k->pointer;
    PrpRequest r = {
        .action = PRP_MOUSE, .x = g->x, .y = g->y, .modifiers = g->modifiers};
    int rate = k->profile.mouse_rate;

    if (!g->pending) return 0;
    if (!rate) {
        if (!g->physical) {
            g->pending = FINDER_FALSE;
            return 0;
        }
        rate = 20;
    }
    if (!flush && g->sent && now - g->last < (unsigned)(999 + rate) / rate) return 0;
    if (!g->sent || g->x != g->sent_x || g->y != g->sent_y
        || g->modifiers != g->sent_modifiers) {
        if (prp_request(&k->transport.session, &r, now)) return -1;
        g->sent_x = g->x;
        g->sent_y = g->y;
        g->sent_modifiers = g->modifiers;
        g->last = now;
        g->sent = FINDER_TRUE;
    }
    g->pending = FINDER_FALSE;
    return 0;
}

static void
prp_release(Kyu *k, uint32_t now)
{
    PrpPointer *g = &k->pointer;
    PrpSession *s = &k->transport.session;
    PrpRequest up = {.action = PRP_UP,
                     .button = g->button,
                     .count = g->count,
                     .modifiers = g->modifiers,
                     .x = g->x,
                     .y = g->y};

    if (s->page.id == g->page && s->page.held_button) {
        if (prp_motion(k, now, FINDER_TRUE) || prp_request(s, &up, now)) return;
        k->started = now;
    }
    if (ui_get()->tracking == UI_TRACK_BTN && ui_get()->track_win == slot_of(k->win)) {
        ui_get()->tracking = UI_TRACK_NONE;
    }
    g->physical = g->pending = 0;
}

static void
prp_mouse_tick(Kyu *k, uint32_t now)
{
    UiState *ui = ui_get();
    PrpPointer *g = &k->pointer;
    int slot = slot_of(k->win);
    int active = ui->active_win == slot && ui->menu_open < 0 && !ui->dialog_open
                 && !ui->progress_open && !ui->modal.open;

    if (g->physical
        && (!active || ui->tracking != UI_TRACK_BTN || ui->track_win != slot
            || g->page != k->transport.session.page.id)) {
        prp_release(k, now);
    } else if (active
               && (g->physical
                   || (ui->tracking == UI_TRACK_NONE && ui->mouse_x == g->left + g->x
                       && ui->mouse_y == g->top + g->y))) {
        prp_motion(k, now, FINDER_FALSE);
    } else {
        g->pending = FINDER_FALSE;
    }
}

static int
prp_pointer_event(UiWindow *w, const UiInputEvent *ev)
{
    Kyu *k = model_of(w);
    PrpPointer *g;
    PrpSession *s;
    uint32_t now = plat_msec();
    int x, y, sw, sh, b = ev->button;
    int motion = ev->type == UI_INPUT_MOTION;
    unsigned mods = prp_modifiers(ev);

    if (!k || !kyu_level2() || k->busy) return FINDER_FALSE;
    g = &k->pointer;
    s = &k->transport.session;
    if (g->physical) {
        int outside;

        if (!motion && b != g->physical + 3) return FINDER_TRUE;
        x = ev->x - g->left;
        y = ev->y - g->top;
        outside = x < 0 || y < 0 || x >= g->width || y >= g->height;
        g->x = x < 0 ? 0 : x >= g->width ? g->width - 1 : x;
        g->y = y < 0 ? 0 : y >= g->height ? g->height - 1 : y;
        g->pending = FINDER_TRUE;
        if (!motion || outside) {
            prp_release(k, now);
        } else {
            prp_motion(k, now, FINDER_FALSE);
        }
        if (s->queued) prp_run(k, now);
        return FINDER_TRUE;
    }
    if (ui_get()->tracking != UI_TRACK_NONE || (!motion && (b < 1 || b > 3)))
        return FINDER_FALSE;
    if (k->view->file || k->view->recover) return FINDER_FALSE;
    if (!prp_page_point(k, ev->x, ev->y, &x, &y)) {
        g->pending = FINDER_FALSE;
        return FINDER_FALSE;
    }
    if (!page_ready(k)) return FINDER_TRUE;
    ui_window_scroll_rect(w, &g->left, &g->top, &sw, &sh);
    g->width = sw < k->view->img_w ? sw : k->view->img_w;
    g->height = sh < k->view->img_h ? sh : k->view->img_h;
    g->page = s->page.id;
    g->x = x;
    g->y = y;
    if (motion) {
        if (!g->armed) {
            g->modifiers = mods;
            g->pending = FINDER_TRUE;
            prp_motion(k, now, FINDER_FALSE);
        }
    } else {
        PrpRequest down = {.action = PRP_DOWN, .x = x, .y = y};
        int i = b - 1;

        set_focus(k, BTN_BODY);
        if (!g->armed) {
            if ((uint32_t)ev->time - g->clicks[i].time >= (unsigned)ui_dblclick_ms()
                || abs(x - g->clicks[i].x) >= 4 || abs(y - g->clicks[i].y) >= 4
                || g->clicks[i].count >= 3) {
                g->clicks[i].count = 0;
            }
            g->count = ++g->clicks[i].count;
            g->clicks[i].time = ev->time;
            g->clicks[i].x = x;
            g->clicks[i].y = y;
            g->button = b;
            g->modifiers = mods;
        }
        down.modifiers = g->modifiers;
        down.button = g->button;
        down.count = g->count;
        if (g->armed) {
            down.action = PRP_CLICK;
        }
        k->prp_type_due = now;
        prp_flush_input(k, now);
        if (prp_request(s, &down, now)) return FINDER_TRUE;
        g->pending = FINDER_FALSE;
        g->sent = FINDER_TRUE;
        g->sent_x = x;
        g->sent_y = y;
        g->sent_modifiers = g->modifiers;
        g->last = now;
        if (g->armed) {
            g->armed = FINDER_FALSE;
            k->started = now;
        } else {
            g->physical = b;
            ui_get()->tracking = UI_TRACK_BTN;
            ui_get()->track_win = slot_of(w);
        }
        ui_invalidate_window(w);
    }
    if (s->queued) prp_run(k, now);
    return FINDER_TRUE;
}

static int
events(UiWindow *w, const UiInputEvent *ev)
{
    Kyu *k;
    UiState *ui;
    int part, modified;

    k = model_of(w);
    ui = ui_get();
    if (kyu_level2() && ev->type == UI_INPUT_BUTTON
        && (ev->button == UI_BUTTON_LEFT_DOWN || k->tab_press.part)) {
        KyuTabs data;
        UiTabs tabs = prp_tabs(k, &data);

        if (ev->button == UI_BUTTON_LEFT_DOWN
            && ui_in_rect(ev->x, ev->y, tabs.x, tabs.y, tabs.width, UI_TAB_H)) {
            k->tab_press = ui_tabs_hit(&tabs, ev->x, ev->y);
            if (k->tab_press.part) {
                ui->tracking = UI_TRACK_BTN;
                ui->track_win = slot_of(w);
                ui_invalidate_window(w);
            }
            return FINDER_TRUE;
        }
        if (ev->button == UI_BUTTON_LEFT_UP && k->tab_press.part) {
            UiTabHit hit = ui_tabs_release(&tabs, &k->tab_press, ev->x, ev->y);

            if (hit.part) {
                int command = hit.part == UI_TAB_ADD     ? CMD_PRP_NEW
                              : hit.part == UI_TAB_CLOSE ? CMD_PRP_CLOSE
                                                         : CMD_PRP_PAGE_0;

                prp_page_action(k, command, hit.id);
            }
            ui_invalidate_window(w);
            return FINDER_TRUE;
        }
    }
    /* Lock and Insert state can accompany an ordinary mouse press. */
    modified = ev->modifiers & (UI_MOD_SHIFT | UI_MOD_CTRL | UI_MOD_ALT);
    part = hit_button(w, ev->x, ev->y);
    if (ev->type == UI_INPUT_MOTION) {
        if (ui->tracking == UI_TRACK_BTN) {
            k->inside = part == k->pressed;
        } else if (ui->tracking == UI_TRACK_CARET && k->focus == BTN_FIND) {
            Btn b[BTN_COUNT];

            layout(w, b);
            ui_field_drag(k->view->query, &k->find_field, ev->x,
                          ui_field_text_x(b[BTN_FIND].x));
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
        if (part == BTN_BODY && notice_hit(k, ev->x, ev->y)) return FINDER_TRUE;
        if (kyu_level2() && part == BTN_BODY) {
            return prp_pointer_event(w, ev);
        }
        if (k->prp && part == BTN_BODY && (modified || !page_ready(k))) {
            return FINDER_TRUE;
        }
        if (!button_enabled(k, part)) {
            ui_invalidate_window(w);
            return FINDER_TRUE;
        }
        set_focus(k, part);
        if (part == BTN_FIND) {
            ui_field_press(k->view->query, &k->find_field, ev->x, ev->y,
                           ui_field_text_x(b[BTN_FIND].x), ev->time,
                           (ev->modifiers & UI_MOD_SHIFT) != 0);
            ui->tracking = UI_TRACK_CARET;
        } else if (part == BTN_ADDR) {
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
        } else if (k->prp && !kyu_level2() && part == BTN_BODY && pressed == BTN_BODY
                   && !modified && page_ready(k)) {
            uint32_t now = plat_msec();
            PrpRequest r = {.action = PRP_CLICK};

            if (prp_page_point(k, ev->x, ev->y, &r.x, &r.y)
                && !(k->keys_pending[0] || k->input_count ? prp_queue_action(k, r)
                                                          : prp_submit(k, r, now))) {
                prp_run(k, now);
            }
        } else if (!k->prp && part == BTN_BODY && pressed == BTN_BODY
                   && !notice_hit(k, ev->x, ev->y)) {
            wrp_click_page(w, ev->x, ev->y);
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
    if (k && k->view->finding && k->find_field.focused) return &k->find_field;
    return k != NULL && k->field.focused ? &k->field : NULL;
}

static int
ibeam(UiWindow *w, int mx, int my)
{
    int part = hit_button(w, mx, my);

    return part == BTN_ADDR || part == BTN_FIND;
}

static UiCursorKind
page_cursor(UiWindow *w, int mx, int my)
{
    Kyu *k;
    int shape, x, y, i;

    k = model_of(w);
    shape = kyu_pointer(k && k->loading && (!k->prp || !k->view->recover),
                        ibeam(w, mx, my));
    if (shape == KYU_PTR_PROGRESS) {
        return UI_CUR_PROGRESS;
    }
    if (shape == KYU_PTR_IBEAM) {
        return UI_CUR_IBEAM;
    }
    if (k && k->prp && !k->view->file && !k->view->recover && page_ready(k)
        && prp_page_point(k, mx, my, &x, &y)) {
        for (i = k->view->cursors.count - 1; i >= 0; i--) {
            const PrpArea *a = &k->view->cursors.areas[i].rect;

            if ((unsigned)x - (unsigned)a->x < (unsigned)a->width
                && (unsigned)y - (unsigned)a->y < (unsigned)a->height) {
                return a->kind == PRP_AREA_LINK   ? UI_CUR_HAND
                       : a->kind == PRP_AREA_TEXT ? UI_CUR_IBEAM
                                                  : UI_CUR_NORMAL;
            }
        }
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

static int
confirm_close(UiWindow *w)
{
    Kyu *k = model_of(g_win);

    if (w != g_win || !k || !k->prp || k->transport.session.page_count <= 1)
        return FINDER_TRUE;

    return ui_confirm("Close Kyushiki and all open pages?", "Cancel", "Close") == 2;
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
    if (w == kyu_books_window()) {
        kyu_books_dispose();
        return;
    }
    if (w == kyu_debug_window()) {
        kyu_debug_dispose(w);
        return;
    }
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
    save_window(w);
    kyu_books_shutdown();
    if (kyu_debug_window()) {
        ui_window_destroy(slot_of(kyu_debug_window()));
    }
    prp_disconnect(k);
    destroy_form(&k->settings);
    destroy_form(&k->stats_win);
    app_module_cancel_id(KYU_ID, TOK_SLICE);
    app_module_cancel_id(KYU_ID, TOK_TYPE);
    app_module_cancel_id(KYU_ID, TOK_SIZE);
    free_image(k->view);
    drop_decoders(&k->stb_held, &k->jpeg_held);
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
        if (form->which != FORM_STATS && form->owner->settings == w) {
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

static int
settings_extra_height(const KyuForm *form)
{
    if (!form->prp) return 0;
    return 28 * (form->level == 2 ? 5 : 1);
}

static int
settings_height(const KyuForm *form)
{
    return 268 + settings_extra_height(form);
}

static void
settings_resize(UiWindow *w)
{
    int height = settings_height(w->model);

    if (height == w->h) return;
    ui_invalidate_window(w);
    w->y += (w->h - height) / 2;
    w->h = height;
    if (w->y + height > UI_SCREEN_H) {
        w->y = UI_SCREEN_H - height;
    }
    if (w->y < UI_MENUBAR_H) {
        w->y = UI_MENUBAR_H;
    }
    ui_invalidate_window(w);
}

static int
settings_popup(int part)
{
    return part == FORM_PROTOCOL || part == FORM_LEVEL
           || (part >= FORM_POLICY && part <= FORM_INACTIVE);
}

static void
form_layout(UiWindow *w, Btn *b)
{
    const KyuForm *form = w->model;
    int x, y, width, height, by, row_x, browse_x;

    ui_window_content_rect(w, &x, &y, &width, &height);
    by = settings_button_y(y, height);
    if (form->which == FORM_INPUT) {
        int i;

        for (i = 0; i < 3; i++) {
            b[i] = (Btn){x + 128, y + 12 + i * 28, width - 144, 20};
        }
        for (i = 0; i < 4; i++) {
            b[INPUT_SHIFT + i] = (Btn){x + 18 + i * 79, y + 110, 66, 12};
        }
        b[FORM_CANCEL] = (Btn){x + width - 160, by, 72, 20};
        b[FORM_OK] = (Btn){x + width - 80, by, 72, 20};
        return;
    }
    row_x = x + 175;
    browse_x = row_x + 211;
    b[FORM_PROTOCOL] = (Btn){row_x, y + 31, 231, 20};
    b[FORM_DOWN] = (Btn){row_x, y + 60, 203, 20};
    b[FORM_BROWSE] = (Btn){browse_x, y + 60, 20, 20};
    b[FORM_HOST] = (Btn){row_x, y + 123, 231, 20};
    b[FORM_REFRESH] = (Btn){row_x, y + 151, 48, 20};
    b[FORM_LEVEL] = (Btn){row_x, y + 151, 88, 20};
    b[FORM_TLS] = (Btn){row_x, y + 177, 124, 12};
    b[FORM_INACTIVE] = (Btn){x + 215, y + 311, 136, 20};
    b[FORM_POLICY] = (Btn){row_x, y + 199, 144, 20};
    b[FORM_UPDATES] = (Btn){row_x, y + 227, 144, 20};
    b[FORM_MOUSE] = (Btn){row_x, y + 255, 144, 20};
    b[FORM_DEBOUNCE] = (Btn){row_x, y + (form->level == 2 ? 283 : 199), 176, 20};
    b[FORM_CANCEL] = (Btn){x + width - 160, by, 72, 20};
    b[FORM_OK] = (Btn){x + width - 80, by, 72, 20};
}

static int
form_visible(const KyuForm *form, int part)
{
    if (part == FORM_DEBOUNCE) return form->which == FORM_SETTINGS && form->prp;
    if ((part >= FORM_POLICY && part <= FORM_MOUSE) || part == FORM_INACTIVE) {
        return form->which == FORM_SETTINGS && form->prp && form->level == 2;
    }
    if (form->which == FORM_INPUT) return FINDER_TRUE;
    if (part == FORM_REFRESH) return !form->prp;
    if (part == FORM_LEVEL || part == FORM_TLS) return form->prp;
    return FINDER_TRUE;
}

static int
form_hit(UiWindow *w, int mx, int my)
{
    Btn b[FORM_COUNT];
    int i;

    form_layout(w, b);
    for (i = 0; i < FORM_COUNT; i++) {
        if (form_visible(w->model, i)
            && ui_in_rect(mx, my, b[i].x, b[i].y, b[i].w, b[i].h)) {
            return i;
        }
    }
    return -1;
}

static void
form_set_focus(KyuForm *form, int part)
{
    form->focus = part;
    if (form->which == FORM_INPUT) return;
    form->host_f[0].focused = part == FORM_HOST && !form->prp;
    form->host_f[1].focused = part == FORM_HOST && form->prp;
    form->down_f.focused = part == FORM_DOWN;
    form->ref_f.focused = part == FORM_REFRESH;
}

static char *
form_text(KyuForm *form)
{
    if (form->which == FORM_INPUT) return NULL;
    if (form->focus == FORM_HOST) {
        return form->host[form->prp];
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
    if (form->which == FORM_INPUT) return NULL;
    if (form->focus == FORM_HOST) {
        return &form->host_f[form->prp];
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
    WrpSettings proposed;
    PrpSettings profile;
    char endpoint[PRP_ENDPOINT_N];
    int changed, switched, reset, connected;

    form = w->model;
    k = form->owner;
    proposed = k->set;
    profile = k->profile;
    if (wrp_settings_apply_line(&proposed, "download", form->download)) {
        form_set_focus(form, FORM_DOWN);
        ui_error("Use a download path of up to 127 characters.");
        return;
    }
    if (wrp_settings_apply_line(&proposed, "host", form->host[0])) {
        form->prp = FINDER_FALSE;
        settings_resize(w);
        form_set_focus(form, FORM_HOST);
        ui_error("Use a WRP server of up to 127 characters.");
        return;
    }
    if (wrp_settings_apply_line(&proposed, "refresh", form->refresh)) {
        form->prp = FINDER_FALSE;
        settings_resize(w);
        form_set_focus(form, FORM_REFRESH);
        ui_error("Enter a delay from 0 to 60 seconds.");
        return;
    }
    if (*form->host[1] && (form->prp || strcmp(form->host[1], profile.host))
        && prp_endpoint(form->host[1], form->tls, endpoint)) {
        form->prp = FINDER_TRUE;
        settings_resize(w);
        form_set_focus(form, FORM_HOST);
        ui_error("Enter a PRP server as host:port (up to 127 characters).");
        return;
    }
    strcpy(profile.host, form->host[1]);
    profile.tls = form->tls;
    profile.level = form->level;
    profile.popup = form->preference[FORM_POLICY];
    profile.updates = form->preference[FORM_UPDATES];
    profile.delay_index = form->preference[FORM_DEBOUNCE];
    profile.inactive_tabs = form->preference[FORM_INACTIVE] - 1;
    profile.mouse_rate = form->preference[FORM_MOUSE];
    switched = form->prp != k->prp;
    changed = strcmp(k->set.host, proposed.host) != 0;
    reset = switched
            || (form->prp ? (strcmp(profile.host, k->profile.host)
                             || profile.tls != k->profile.tls
                             || profile.level != k->profile.level)
                          : changed);
    connected = reset && k->prp && k->transport.attached;
    if (connected
        && ui_confirm("Changing settings will close all PRP pages.", "Cancel", "Apply")
               != 2) {
        return;
    }
    if (k->busy || kyu_profiles_save(&proposed, &profile, form->prp)) {
        ui_error("Cannot save Kyushiki settings.");
        return;
    }
    if (reset) {
        reset_page(k);
    }
    if (k->profile.inactive_tabs != profile.inactive_tabs) {
        int i;

        k->swap_warning = FINDER_FALSE;
        for (i = 0; i < PRP_PAGE_LIMIT; i++) {
            k->views[i].swap_failed = FINDER_FALSE;
        }
    }
    k->set = proposed;
    k->profile = profile;
    k->prp = form->prp;
    measure(k->win);
    if (switched) {
        kyu_debug(k->prp, KYU_LOCAL,
                  k->prp ? "Switched from WRP" : "Switched from PRP");
    }
    ui_close_window(slot_of(w));
    ui_invalidate_window(k->win);
    if (connected && k->prp && *profile.host) {
        /* reset_page cleared the address. Start blank on the new endpoint. */
        prp_go(k);
    } else if (!reset && k->prp && profile.level == 2 && k->transport.attached) {
        PrpSession *s = &k->transport.session;
        int failed = FINDER_FALSE;

        if ((s->features & PRP_F_NEWPAGE) && profile.popup != s->offer.popup) {
            failed = prp_popup_policy(s, profile.popup);
        }
        if ((s->features & PRP_F_UPDATES) && profile.updates != s->offer.updates) {
            failed |= prp_update_rate(s, profile.updates);
        }
        if (s->queued) {
            prp_run(k, plat_msec());
        }
        if (failed) {
            ui_error("Saved for next session. Cannot apply now.");
        }
    } else if (!k->prp && *proposed.host && changed) {
        wrp_speed_test(k, FINDER_TRUE);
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
    kyu_copy_text(form->download, UI_FIELD_N, path);
    ui_field_set(form->download, &form->down_f, form->download, FINDER_FALSE,
                 UI_FIELD_N);
    form_set_focus(form, FORM_DOWN);
}

enum { CHOICE_ROW_H = 16 };

static int
choice_count(const KyuForm *f)
{
    if (f->which == FORM_INPUT) {
        return f->focus == INPUT_KEY ? sizeof(input_keys) / sizeof(*input_keys) : 3;
    }
    if (f->focus == FORM_INACTIVE) return PRP_PAGE_LIMIT + 1;
    if (f->focus == FORM_DEBOUNCE) return PRP_DELAY_COUNT;
    if (f->focus == FORM_POLICY) return 3;
    if (f->focus == FORM_UPDATES || f->focus == FORM_MOUSE) return 31;
    return f->focus == FORM_PROTOCOL ? 2 : LEVEL_COUNT;
}

static int
choice_selected(const KyuForm *f)
{
    if (f->which == FORM_INPUT) return f->input[f->focus];
    if (f->focus >= FORM_POLICY) return f->preference[f->focus];
    return f->focus == FORM_PROTOCOL ? f->prp : f->level - 1;
}

static const char *
preference_label(KyuForm *f, int part, int value)
{
    if (part == FORM_INACTIVE) {
        if (!value) return "All (default)";
        snprintf(f->rate_label, sizeof(f->rate_label), "%d", value - 1);
        return f->rate_label;
    }
    if (part == FORM_DEBOUNCE) {
        int ms = prp_delays_ms[value];

        snprintf(f->rate_label, sizeof(f->rate_label), "%d ms%s", ms,
                 value == PRP_DELAY_DEFAULT ? " (default)"
                 : ms == 1000               ? " (1 sec)"
                                            : "");
        return f->rate_label;
    }
    if (part == FORM_POLICY) return policies[value];
    if (!value) return "Off";
    snprintf(f->rate_label, sizeof(f->rate_label), "%d%s", value,
             value == (part == FORM_MOUSE ? 20 : 4) ? " (default)" : "");
    return f->rate_label;
}

static const char *
choice_label(void *ctx, int i)
{
    KyuForm *f = ctx;

    if (f->which == FORM_INPUT) {
        return f->focus == INPUT_KEY     ? input_keys[i]
               : f->focus == INPUT_COUNT ? input_counts[i]
                                         : input_buttons[i];
    }
    if (f->focus >= FORM_POLICY) return preference_label(f, f->focus, i);
    return f->focus == FORM_PROTOCOL ? protocols[i] : levels[i];
}

static void
choice_draw(UiWindow *w)
{
    KyuForm *f = w->model;
    int count = choice_count(f);

    ui_draw_choice_list(w->pop_x, w->pop_y, w->pop_w, CHOICE_ROW_H, count, f->top,
                        f->rows, choice_selected(f), f->hilite, choice_label, f);
}

static void
choice_close(UiWindow *w)
{
    KyuForm *f = w->model;

    f->armed = f->opening = FINDER_FALSE;
    ui_popup_invalidate(w);
    w->pop_open = 0;
    w->pop_w = w->pop_h = 0;
    ui_invalidate_window(w);
}

static void
choice_open(UiWindow *w, int mouse)
{
    KyuForm *f = w->model;
    Btn b[FORM_COUNT], a;
    UiBox box = {0};
    int count = choice_count(f);

    form_layout(w, b);
    a = b[f->focus];
    box.x = a.x;
    box.y = a.y;
    box.w = a.w;
    f->rows =
        ui_choice_popup_layout(&box, UI_SCREEN_W, UI_SCREEN_H, CHOICE_ROW_H, count);
    f->top = 0;
    ui_choice_popup_reveal(choice_selected(f), f->rows, &f->top);
    if (!f->rows) {
        plat_beep();
        return;
    }
    f->armed = f->opening = mouse;
    f->hilite = -1;
    w->draw_popup = choice_draw;
    w->pop_dismiss = choice_close;
    w->pop_x = box.x;
    w->pop_y = box.y;
    w->pop_w = box.w;
    w->pop_h = box.h;
    w->pop_open = 1;
    if (mouse) {
        ui_get()->tracking = UI_TRACK_BTN;
        ui_get()->track_win = slot_of(w);
    }
    ui_popup_invalidate(w);
}

typedef struct {
    UiWindow *win;
    int row;
} ChoiceBlink;

static void
choice_blink(int inverted, void *ctx)
{
    ChoiceBlink *blink = ctx;
    KyuForm *f = blink->win->model;

    f->hilite = inverted ? blink->row : -1;
    ui_popup_invalidate(blink->win);
}

static int
choice_input(UiWindow *w, const UiInputEvent *ev)
{
    KyuForm *f = w->model;
    int count = choice_count(f);
    UiBox box = {.x = w->pop_x, .y = w->pop_y, .w = w->pop_w, .h = w->pop_h};
    int row;

    if (ev->type == UI_INPUT_KEY) {
        f->armed = f->opening = FINDER_FALSE;
        if (ev->key == UI_KEY_ESCAPE || ev->key == 27) {
            choice_close(w);
            return FINDER_TRUE;
        }
        row = f->hilite;
        if (ev->key != UI_KEY_RETURN && ev->key != '\r' && ev->key != '\n') {
            if (ev->key == UI_KEY_PAGE_UP || ev->key == UI_KEY_PAGE_DOWN) {
                row = ev->key == UI_KEY_PAGE_UP ? 0 : count - 1;
            } else {
                ui_choice_navigate(ev->key, count, &row);
            }
            if (row != f->hilite) {
                ui_choice_popup_reveal(row, f->rows, &f->top);
                f->hilite = row;
                ui_popup_invalidate(w);
            }
            return FINDER_TRUE;
        }
        if (row < 0) return FINDER_TRUE;
    } else {
        row = ui_choice_popup_hit(&box, CHOICE_ROW_H, count, f->top, f->rows, ev->x,
                                  ev->y);
        if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN
            && ui_choice_popup_scroll(row, count, f->rows, &f->top)) {
            f->hilite = -1;
            f->armed = FINDER_FALSE;
            ui_popup_invalidate(w);
            return FINDER_TRUE;
        }
        if (ev->type == UI_INPUT_MOTION) {
            if (f->hilite != row) {
                f->hilite = row;
                ui_popup_invalidate(w);
            }
            return FINDER_TRUE;
        }
        if (ev->type != UI_INPUT_BUTTON) return FINDER_TRUE;
        if (ev->button == UI_BUTTON_LEFT_DOWN) {
            if (row < 0) {
                choice_close(w);
                return FINDER_TRUE;
            }
            f->hilite = row;
            f->armed = FINDER_TRUE;
            f->opening = FINDER_FALSE;
            ui_get()->tracking = UI_TRACK_BTN;
            ui_get()->track_win = slot_of(w);
            ui_popup_invalidate(w);
            return FINDER_TRUE;
        }
        if (ev->button != UI_BUTTON_LEFT_UP || !f->armed) return FINDER_TRUE;
        row = ui_choice_release(row, f->opening, form_hit(w, ev->x, ev->y) == f->focus);
        f->armed = f->opening = FINDER_FALSE;
        if (row == UI_CHOICE_KEEP) return FINDER_TRUE;
    }
    if (row >= 0 && row < count) {
        ChoiceBlink blink = {w, row};

        f->hilite = row;
        ui_choice_blink(choice_blink, &blink);
        if (f->which == FORM_INPUT) {
            f->input[f->focus] = row;
        } else if (f->focus == FORM_PROTOCOL) {
            f->prp = row;
        } else if (f->focus == FORM_LEVEL) {
            f->level = row + 1;
        } else {
            f->preference[f->focus] = row;
        }
    }
    choice_close(w);
    if (f->which == FORM_SETTINGS) {
        settings_resize(w);
    }
    return FINDER_TRUE;
}

static void
draw_input(UiWindow *w)
{
    static const char *const labels[] = {"Button", "Count", "Key"};
    KyuForm *f = w->model;
    Btn b[FORM_COUNT];
    int i, x, y, width, height, rule;

    ui_window_content_rect(w, &x, &y, &width, &height);
    form_layout(w, b);
    for (i = 0; i < 3; i++) {
        const char *value = i == INPUT_KEY      ? input_keys[f->input[i]]
                            : i == INPUT_BUTTON ? input_buttons[f->input[i]]
                                                : input_counts[f->input[i]];

        ui_text(x + 18, b[i].y + 3, labels[i], ui_color_black(), ui_color_white());
        ui_draw_popup(b[i].x, b[i].y, b[i].w, b[i].h, value, FINDER_FALSE,
                      f->focus == i);
    }
    for (i = INPUT_SHIFT; i <= INPUT_META; i++) {
        ui_draw_checkbox(b[i].x, b[i].y, 12,
                         !!(f->modifiers & (1u << (i - INPUT_SHIFT))),
                         f->pressed == i && f->inside);
        ui_text(b[i].x + 18, b[i].y - 1, input_mods[i - INPUT_SHIFT], ui_color_black(),
                ui_color_white());
    }
    ui_text_face(UI_FONT_PC6X8, x + 18, y + 134,
                 f->input[INPUT_KEY] ? "Keys require a focused page field."
                                     : "Pointer arms the next click. Esc cancels.",
                 ui_color_black(), ui_color_white());
    rule = settings_rule_y(y, height);
    ui_fill_black(x, rule, x + width - 1, rule);
    for (i = FORM_OK; i <= FORM_CANCEL; i++) {
        ui_draw_button(b[i].x, b[i].y, b[i].w, b[i].h, i == FORM_OK ? "Send" : "Cancel",
                       f->pressed == i && f->inside, i == FORM_OK);
    }
    if (f->focus > INPUT_KEY) {
        Btn a = b[f->focus];

        ui_draw_focus_outline(a.x, a.y, a.w, a.h, 2);
    }
}

static void
prp_send_input(UiWindow *w, KyuForm *form)
{
    Kyu *k = form->owner;
    int key = form->input[INPUT_KEY];
    uint32_t now = plat_msec();

    if (form->page_id != k->transport.session.page.id
        || form->generation != k->generation || !page_ready(k)) {
        ui_close_window(slot_of(w));
        return;
    }
    prp_pointer_reset(k);
    if (key) {
        PrpRequest r = {0};

        if (!keys_enabled(k)) {
            ui_error("Focus a field on the page first.");
            return;
        }
        r.action = PRP_KEY;
        r.text = input_keys[key];
        r.modifiers = form->modifiers;
        if (key >= 15 && key <= 18) {
            r.modifiers &= ~(1u << (key - 15));
        }
        if (prp_queue_action(k, r)) return;
    } else {
        k->pointer.armed = FINDER_TRUE;
        k->pointer.button = form->input[INPUT_BUTTON] + 1;
        k->pointer.count = form->input[INPUT_COUNT] + 1;
        k->pointer.modifiers = form->modifiers;
    }
    set_focus(k, BTN_BODY);
    ui_close_window(slot_of(w));
    ui_window_raise(slot_of(k->win));
    ui_invalidate_window(k->win);
    prp_run(k, now);
}

static void
form_activate(UiWindow *w, int part)
{
    KyuForm *form;

    form = (KyuForm *)w->model;
    if (form->which == FORM_INPUT) {
        if (part <= INPUT_KEY) {
            choice_open(w, FINDER_FALSE);
        } else if (part <= INPUT_META) {
            form->modifiers ^= 1u << (part - INPUT_SHIFT);
            ui_invalidate_window(w);
        } else if (part == FORM_OK) {
            prp_send_input(w, form);
        } else {
            ui_close_window(slot_of(w));
        }
    } else if (settings_popup(part)) {
        choice_open(w, FINDER_FALSE);
    } else if (part == FORM_TLS) {
        form->tls = !form->tls;
        ui_invalidate_window(w);
    } else if (part == FORM_OK) {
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
    label_y = (UI_BTN_H - 14) / 2;
    ui_draw_group_face(x + 11, y + 17, width - 22, 74, "General", UI_FONT_PC8X14);
    ui_draw_group_face(x + 11, y + 108, width - 22, 90 + settings_extra_height(form),
                       protocols[form->prp], UI_FONT_PC8X14);
    ui_text(x + 23, b[FORM_PROTOCOL].y + label_y, "Protocol to use", ui_color_black(),
            ui_color_white());
    ui_draw_popup(b[FORM_PROTOCOL].x, b[FORM_PROTOCOL].y, 231, 20, protocols[form->prp],
                  FINDER_FALSE, form->focus == FORM_PROTOCOL);
    ui_text(x + 23, b[FORM_DOWN].y + label_y, "Download location", ui_color_black(),
            ui_color_white());
    ui_field_draw(b[FORM_DOWN].x, b[FORM_DOWN].y, b[FORM_DOWN].w, 20, form->download,
                  &form->down_f);
    ui_text(x + 23, b[FORM_HOST].y + label_y, "Server", ui_color_black(),
            ui_color_white());
    ui_field_draw(b[FORM_HOST].x, b[FORM_HOST].y, b[FORM_HOST].w, 20,
                  form->host[form->prp], &form->host_f[form->prp]);
    if (form->prp) {
        ui_text(x + 23, b[FORM_LEVEL].y + label_y, "Level", ui_color_black(),
                ui_color_white());
        ui_draw_popup(b[FORM_LEVEL].x, b[FORM_LEVEL].y, 88, 20, levels[form->level - 1],
                      FINDER_FALSE, form->focus == FORM_LEVEL);
        ui_draw_checkbox(b[FORM_TLS].x, b[FORM_TLS].y, 12, form->tls,
                         form->pressed == FORM_TLS && form->inside);
        ui_text(b[FORM_TLS].x + 20, b[FORM_TLS].y - 1, "Use TLS (WSS)",
                ui_color_black(), ui_color_white());
        {
            static const char *const labels[] = {"Popup policy", "Page updates",
                                                 "Mouse updates", "Typing delay",
                                                 "Inactive tabs in memory"};
            int i;

            for (i = FORM_POLICY; i <= FORM_INACTIVE; i++) {
                Btn a = b[i];

                if (!form_visible(form, i)) continue;

                ui_text(x + 23, a.y + label_y, labels[i - FORM_POLICY],
                        ui_color_black(), ui_color_white());
                ui_draw_popup(a.x, a.y, a.w, a.h,
                              preference_label(form, i, form->preference[i]),
                              FINDER_FALSE, form->focus == i);
                if (i == FORM_UPDATES || i == FORM_MOUSE) {
                    ui_text_face(UI_FONT_PC6X8, a.x + a.w + 8, a.y + 6, "per second",
                                 ui_color_black(), ui_color_white());
                }
            }
        }
    } else {
        ui_text(x + 23, b[FORM_REFRESH].y + label_y, "After typing", ui_color_black(),
                ui_color_white());
        ui_field_draw(b[FORM_REFRESH].x, b[FORM_REFRESH].y, b[FORM_REFRESH].w, 20,
                      form->refresh, &form->ref_f);
        ui_text(b[FORM_REFRESH].x + 56, b[FORM_REFRESH].y + label_y, "seconds",
                ui_color_black(), ui_color_white());
        ui_text_face(UI_FONT_PC6X8, b[FORM_REFRESH].x, b[FORM_REFRESH].y + 26,
                     "0 sends each character immediately.", ui_color_black(),
                     ui_color_white());
    }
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
    if (!settings_popup(form->focus)) {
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
    if (w->pop_open) return choice_input(w, ev);
    key = (int)ev->key;
    step = ui_input_tab_direction(ev);
    if (step) {
        int next = form->focus;

        do {
            next = (next + step + FORM_COUNT) % FORM_COUNT;
        } while (!form_visible(form, next));
        form_set_focus(form, next);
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
        ui_invalidate_window(w);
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
    if (w->pop_open) return choice_input(w, ev);
    part = form_hit(w, ev->x, ev->y);
    if (ev->type == UI_INPUT_MOTION && ui_get()->tracking == UI_TRACK_BTN) {
        form->inside = part == form->pressed;
    } else if (ev->type == UI_INPUT_MOTION && ui_get()->tracking == UI_TRACK_CARET
               && form_field(form)) {
        Btn b[FORM_COUNT];

        form_layout(w, b);
        ui_field_drag(form_text(form), form_field(form), ev->x,
                      ui_field_text_x(b[form->focus].x));
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN
               && part >= 0) {
        Btn b[FORM_COUNT];

        form_layout(w, b);
        form_set_focus(form, part);
        if (form->which == FORM_INPUT ? part <= INPUT_KEY : settings_popup(part)) {
            choice_open(w, FINDER_TRUE);
        } else if (form_field(form)) {
            ui_get()->tracking = UI_TRACK_CARET;
            ui_get()->track_win = slot_of(w);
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
    kyu_copy_text(buf, (int)sizeof(buf), s);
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
draw_stat_group(const WrpStats *st, int gx, int gy, int gw, const char *title,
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
        if (st) {
            wrp_stats_text(st, rows[i].key, value, (int)sizeof(value));
        } else {
            kyu_copy_text(value, sizeof(value), rows[i].key);
        }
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
    if (form->owner->prp) {
        Kyu *k = form->owner;
        PrpPage *p = &k->view->snapshot;
        char id[16], elapsed[32], view[48], content[32], scroll[32], bytes[32],
            title[256], features[PRP_LINE_N] = {0};
        char *names = features + strlen("FEATURES ");
        unsigned accepted = k->transport.session.features;
        StatLine page[] = {{levels[k->profile.level - 1], "Profile:"},
                           {accepted ? names : "None", "Features:"},
                           {"", ""},
                           {title, "Title:"},
                           {id, "Page ID:"},
                           {p->focus >= 0 ? "Yes" : "No", "Focus:"},
                           {p->back ? "Yes" : "No", "Back:"},
                           {p->forward ? "Yes" : "No", "Forward:"}};
        StatLine image[] = {{prp_format_name(k->view->displayed.format), "Format:"},
                            {bytes, "Bytes:"},
                            {view, "Viewport:"},
                            {content, "Content:"},
                            {scroll, "Position:"},
                            {elapsed, "Time:"}};

        /* Reuse the negotiated wire names, wrapping at a word boundary. */
        if (accepted && !prp_features(accepted, features)) {
            names[strlen(names) - 1] = 0;
            if (strlen(names) > 40) {
                char *more = names + 40;

                while (more > names && *more != ' ') {
                    more--;
                }
                *more++ = 0;
                page[2].key = more;
            }
        }
        prp_display_text(title, sizeof(title), p->title);
        snprintf(id, sizeof(id), "%d", p->id);
        snprintf(elapsed, sizeof(elapsed), "%lu ms", (unsigned long)k->view->elapsed);
        snprintf(view, sizeof(view), "%d x %d at %d%%", p->view.width, p->view.height,
                 p->view.percent);
        snprintf(content, sizeof(content), "%d x %d", p->width, p->height);
        snprintf(scroll, sizeof(scroll), "%d, %d", p->x, p->y);
        snprintf(bytes, sizeof(bytes), "%d", k->view->displayed.length);
        draw_stat_group(NULL, gx, gy, gw, "PRP page", page, 8);
        draw_stat_group(NULL, gx, gy + STAT_FIELDS_H(8) + STAT_GROUP_GAP, gw, "Frame",
                        image, 6);
        return;
    }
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

    existing = which != FORM_STATS ? k->settings : k->stats_win;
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
    if (which == FORM_INPUT) {
        title = "Send input";
        width = 344;
        height = 218;
        wx = (UI_SCREEN_W - width) / 2;
        wy = (UI_SCREEN_H - height) / 2;
        form->page_id = k->transport.session.page.id;
        form->generation = k->generation;
    } else if (which == FORM_SETTINGS) {
        form->prp = k->prp;
        form->tls = k->profile.tls;
        form->preference[FORM_POLICY] = k->profile.popup;
        form->preference[FORM_UPDATES] = k->profile.updates;
        form->preference[FORM_DEBOUNCE] = k->profile.delay_index;
        form->preference[FORM_INACTIVE] = k->profile.inactive_tabs + 1;
        form->preference[FORM_MOUSE] = k->profile.mouse_rate;
        form->level = k->profile.level <= LEVEL_COUNT ? k->profile.level : 1;
        ui_field_set(form->host[0], &form->host_f[0], k->set.host, FINDER_FALSE,
                     UI_FIELD_N);
        ui_field_set(form->host[1], &form->host_f[1], k->profile.host, FINDER_FALSE,
                     UI_FIELD_N);
        ui_field_set(form->download, &form->down_f, k->set.download, FINDER_FALSE,
                     UI_FIELD_N);
        snprintf(form->refresh, sizeof(form->refresh), "%d", k->set.refresh);
        title = "Settings";
        width = 432;
        height = settings_height(form);
        wx = (UI_SCREEN_W - width) / 2;
        wy = (UI_SCREEN_H - height) / 2;
        if (wy < UI_MENUBAR_H) {
            wy = UI_MENUBAR_H;
        }
    } else {
        title = "Statistics";
        width = UI_INFO_W;
        height = k->prp ? stats_window_h() - STAT_FIELDS_H(5) - STAT_GROUP_GAP
                        : stats_window_h();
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
    if (which == FORM_INPUT) {
        w->draw_content = draw_input;
        w->modal_owner = k->win;
        ui_window_set_input(w, settings_event);
        ui_window_set_key_input(w, settings_capture);
        w->content_cursor = UI_CUR_NORMAL;
        k->settings = w;
    } else if (which == FORM_SETTINGS) {
        w->draw_content = draw_settings;
        ui_window_set_input(w, settings_event);
        ui_window_set_key_input(w, settings_capture);
        w->edit_field = settings_edit;
        w->ibeam_at = settings_ibeam;
        w->content_cursor = UI_CUR_NORMAL;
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
    if (k->prp ? !k->view->loaded : !wrp_stats_ready(&k->stats)) {
        return;
    }
    open_form(k, FORM_STATS);
}

static int
apply_choice(Kyu *k, int cmd, int recapture)
{
    WrpSettings prev;

    prev = k->set;
    if (cmd >= CMD_KYU_TYPE_0 && cmd < CMD_KYU_TYPE_0 + WRP_TYPE_COUNT) {
        k->set.type = cmd - CMD_KYU_TYPE_0;
    } else if (cmd >= CMD_KYU_COLOR_0 && cmd < CMD_KYU_COLOR_0 + WRP_PALETTE_COUNT) {
        k->set.colors =
            (cmd - CMD_KYU_COLOR_0) * WRP_DITHER_COUNT + prev.colors % WRP_DITHER_COUNT;
    } else if (cmd >= CMD_KYU_DITHER_0 && cmd < CMD_KYU_DITHER_0 + WRP_DITHER_COUNT) {
        k->set.colors =
            prev.colors - prev.colors % WRP_DITHER_COUNT + cmd - CMD_KYU_DITHER_0;
    } else if (cmd >= CMD_KYU_ZOOM_0 && cmd < CMD_KYU_ZOOM_0 + WRP_ZOOM_COUNT) {
        k->set.zoom = cmd - CMD_KYU_ZOOM_0;
    } else {
        return FINDER_FALSE;
    }
    if (save_settings(k) != 0) {
        k->set = prev;
        return FINDER_TRUE;
    }
    if (recapture && k->view->loaded && k->win != NULL) {
        wrp_page_action(k->win, WRP_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL,
                        NULL);
    }
    return FINDER_TRUE;
}

static void
wrp_speed_test_unavailable(void)
{
    ui_error(
        "Cannot test image speed. Check that the WRP server supports the picture test.");
}

static int
wrp_speed_test_pump(void *ctx, long now, long total)
{
    (void)ctx;
    (void)now;
    (void)total;
    return ui_progress_cancelled();
}

static int
wrp_speed_test_capture(Kyu *k, int type, int w, int h, char *url, int url_n)
{
    char query[160], request[KYU_URL_N];
    WrpHttpResult response;
    WrpPage page;
    int rc;

    /* WRP's sample endpoint uses GIF as the base format. Ask the normal
     * page route for PNG or JPEG, without navigating to a different URL. */
    if (wrp_page_query(query, (int)sizeof(query), NULL, "St", w, h,
                       wrp_color_name(k->set.colors), wrp_capture_type(type),
                       wrp_zoom_name(k->set.zoom), k->set.quality,
                       wrp_type_is_jpeg(type))
            != 0
        || wrp_request_url(k->set.host, query, request, (int)sizeof(request)) != 0) {
        return -1;
    }
    wrp_http_result_clear(&response);
    rc = wrp_exchange_pump(k, request, NULL, NULL, wrp_speed_test_pump, &response);
    if (rc == 0) {
        if (response.code == 200) {
            wrp_parse_page(response.body, response.body_n, &page);
            rc = wrp_slice_url(k->set.host, page.img, 0, h, url, url_n);
        } else {
            rc = -1;
        }
    }
    wrp_http_result_free(&response);
    return rc;
}

static int
wrp_speed_test_decode(int type, int fmt, const WrpHttpResult *result)
{
    const unsigned char *data;
    unsigned char *rgba, *mono;
    WrpPic pic;
    int w, h;

    data = (const unsigned char *)result->body;
    if (result->body_n < 10) return FINDER_FALSE;
    if (fmt >= 0) {
        if (standard_fmt(data, result->body_n) != fmt
            || decode_view(data, result->body_n, fmt, &w, &h, &rgba, &mono) != 0) {
            return FINDER_FALSE;
        }
        kyu_debug_image(FINDER_FALSE, g_type_menu[type], w, h, result->body_n,
                        FINDER_FALSE);
        pic_rgba_free(rgba);
        pic_block_free(mono);
        return FINDER_TRUE;
    }
    /* A server can send a fallback format. Time only the format we requested. */
    if (type == WRP_TYPE_AB8 && memcmp(data, "AB8", 3) != 0) return FINDER_FALSE;
    if (type != WRP_TYPE_AB8
        && (memcmp(data, "ABM", 3) != 0
            || (data[3] == '3') != (type == WRP_TYPE_ABM3))) {
        return FINDER_FALSE;
    }
    if (wrp_decode_picture(data, result->body_n, &pic) != 0) return FINDER_FALSE;
    kyu_debug_image(FINDER_FALSE, g_type_menu[type], pic.w, pic.h, result->body_n,
                    FINDER_FALSE);
    wrp_pic_free(&pic);
    return FINDER_TRUE;
}

static void
wrp_speed_test(Kyu *k, int setup)
{
    static const int formats[WRP_TYPE_COUNT] = {
        [WRP_TYPE_AB8] = -1,          [WRP_TYPE_ABM] = -1,
        [WRP_TYPE_ABM3] = -1,         [WRP_TYPE_GIF] = PIC_FMT_GIF,
        [WRP_TYPE_PNG] = PIC_FMT_PNG, [WRP_TYPE_JPEG] = PIC_FMT_JPG};
    WrpHttpResult result;
    unsigned long started, ms, fastest;
    char ref[80], url[KYU_URL_N], detail[80];
    int w, h, type, fmt, best, rc, had_curl, cancelled, no_response, stb_held,
        jpeg_held;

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
        wrp_speed_test_unavailable();
        k->busy = FINDER_FALSE;
        return;
    }
    body_size(k->win, &w, &h);
    best = -1;
    fastest = 0;
    cancelled = FINDER_FALSE;
    stb_held = jpeg_held = FINDER_FALSE;
    wrp_http_result_clear(&result);
    for (type = 0; type < WRP_TYPE_COUNT; type++) {
        fmt = formats[type];
        snprintf(detail, sizeof(detail), "Testing %s (%d of %d)", wrp_type_label(type),
                 type + 1, WRP_TYPE_COUNT);
        ui_progress_message(k, "Image speed test", detail, type, WRP_TYPE_COUNT, 1);
        if (ui_get()->progress.cancelled) {
            cancelled = FINDER_TRUE;
            break;
        }
        if (fmt >= 0 && hold_decoder(fmt, &stb_held, &jpeg_held)) continue;
        if (type == WRP_TYPE_PNG || type == WRP_TYPE_JPEG) {
            rc = wrp_speed_test_capture(k, type, w, h, url, (int)sizeof(url));
            if (rc == 1 || ui_progress_cancelled()) {
                cancelled = FINDER_TRUE;
                break;
            }
            if (rc != 0) continue;
        } else {
            snprintf(ref, sizeof(ref), "archaic-test?w=%d&h=%d&c=%s", w, h,
                     wrp_color_name(wrp_capture_colors(type, k->set.colors)));
            if (wrp_resolve(k->set.host, ref, url, (int)sizeof(url)) != 0) break;
        }
        started = plat_msec();
        rc = wrp_exchange_pump(k, url, NULL, wrp_type_accept(type), wrp_speed_test_pump,
                               &result);
        if (rc == 0 && result.code == 200
            && wrp_speed_test_decode(type, fmt, &result)) {
            ms = plat_msec() - started;
            if (best < 0 || ms < fastest) {
                best = type;
                fastest = ms;
            }
        } else {
            kyu_debug_image(FINDER_FALSE, g_type_menu[type], 0, 0, result.body_n,
                            FINDER_TRUE);
        }
        no_response = rc < 0 && result.code == 0;
        wrp_http_result_free(&result);
        if (rc == 1 || ui_progress_cancelled()) {
            cancelled = FINDER_TRUE;
            break;
        }
        if (no_response) break;
    }
    if (!cancelled) {
        ui_progress_message(k, "Image speed test", "Finished", WRP_TYPE_COUNT,
                            WRP_TYPE_COUNT, 0);
    }
    ui_progress_end();
    drop_decoders(&stb_held, &jpeg_held);
    if (!had_curl) curl_drop();
    if (!cancelled && best < 0) {
        wrp_speed_test_unavailable();
    } else if (!cancelled) {
        snprintf(detail, sizeof(detail), "Fastest image type is %s (%lu ms). Apply it?",
                 wrp_type_label(best), fastest);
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
    int row, selected, send, page;

    selected = field != NULL && field->sel_a != field->sel_b;
    page = !field && selection_ready(k);
    send = keys_send_enabled(k);
    if ((m->nitems > 10) != kyu_level2()) {
        kyu_edit_menu(m, kyu_level2());
    }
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
            item->disabled = !selected;
            break;
        case CMD_COPY:
        case CMD_CLEAR:
            item->disabled =
                !selected && !(page && k->transport.session.page.selection_bytes);
            break;
        case CMD_PASTE:
            item->disabled = field == NULL && !send;
            break;
        case CMD_SELECT_ALL:
            item->disabled = !field && !page;
            break;
        case CMD_PRP_SELECT_DOCUMENT:
            item->disabled = !page;
            break;
        case CMD_PRP_FIND:
            item->disabled = !k || !(k->transport.session.features & PRP_F_SEARCH);
            break;
        case CMD_KYU_KEYS:
            item->disabled = !send;
            break;
        }
    }
}

/* Freeze ids while the submenu is open. Page numbers follow visual order. */
static void
prp_sync_pages(Kyu *k, UiMenu *menu)
{
    KyuTabs data;
    UiTabs tabs = prp_tabs(k, &data);
    PrpSession *s = &k->transport.session;
    int row;

    if (menu) {
        memset(menu, 0, sizeof(*menu));
        menu_add_item(menu, "Refresh Page List", 0, 0,
                      !prp_supports_action(s, PRP_LIST), CMD_PRP_LIST);
        if (tabs.count) menu_add_sep(menu);
    }
    for (row = 0; row < PRP_PAGE_LIMIT; row++) {
        int id = row < tabs.count ? tabs.items[row].id : -1;

        k->menu_ids[row] = id;
        if (menu && id >= 0) {
            PrpPage *p = prp_find_page(s, id);

            menu_add_item(menu, tabs.items[row].label, 0, '1' + row,
                          !p || !p->complete || s->state != PRP_ACTIVE,
                          CMD_PRP_PAGE_0 + row);
        }
    }
}

void
kyu_sync_menu(void)
{
    UiState *ui;
    UiWindow *w;
    Kyu *k;
    int i, opt, nav;

    ui = ui_get();
    w = front_page();
    k = w != NULL ? model_of(w) : NULL;
    opt = nav = -1;
    for (i = 0; i < ui->nmenus; i++) {
        UiMenu *m;
        int row;

        m = &ui->menus[i];
        if (!strcmp(m->title, "Bookmarks")) {
            kyu_books_menu(m);
            continue;
        }
        if (strcmp(m->title, "Options") == 0) {
            opt = i;
        } else if (strcmp(m->title, "File") == 0) {
            if (k) {
                int pages = kyu_level2();
                PrpSession *s = &k->transport.session;

                if ((m->items[0].command == CMD_PRP_NEW) != pages) {
                    kyu_file_menu(m, pages);
                }
                for (row = 0; row < m->nitems; row++) {
                    UiMenuItem *item = &m->items[row];

                    if (item->command == CMD_PRP_NEW) {
                        item->disabled = !prp_supports_action(s, PRP_NEWPAGE);
                    } else if (item->command == CMD_PRP_CLOSE) {
                        item->disabled = !prp_supports_action(s, PRP_CLOSE);
                    } else if (item->command == CMD_KYU_STATS) {
                        item->disabled =
                            k->prp ? !k->view->loaded : !wrp_stats_ready(&k->stats);
                    }
                }
            }
            continue;
        } else if (strcmp(m->title, "Edit") == 0) {
            sync_edit_menu(m, k, ui_active_edit_field(ui));
            continue;
        } else if (strcmp(m->title, "Navigate") != 0) {
            continue;
        }
        if (k == NULL) continue;
        if (i != opt) {
            nav = i;
            if (m->nitems != (kyu_level2() ? 9 : k->prp ? 7 : 6)) {
                kyu_protocol_menu(m, FINDER_FALSE);
                if (kyu_level2()) {
                    menu_add_sep(m);
                    menu_add_item(m, "Pages", 0, 0, 0, CMD_NONE);
                    m->items[m->nitems - 1].submenu = UI_SUBMENU_DEFAULT;
                }
            }
        }
        for (row = 0; row < m->nitems; row++) {
            if (m->items[row].command == CMD_KYU_BACK) {
                m->items[row].disabled = !button_enabled(k, BTN_BACK);
            } else if (m->items[row].command == CMD_KYU_FORWARD) {
                m->items[row].disabled = !button_enabled(k, BTN_FORWARD);
            } else if (m->items[row].command == CMD_KYU_RELOAD) {
                m->items[row].disabled = !button_enabled(k, BTN_RELOAD);
            } else if (m->items[row].command == CMD_KYU_STOP) {
                m->items[row].disabled = k->prp && !prp_can_stop(k);
            } else if (m->items[row].command == CMD_KYU_REFRESH) {
                m->items[row].disabled = k->prp ? !prp_has_page(k) : !page_ready(k);
            } else if (m->items[row].command == CMD_KYU_SPEED_TEST) {
                m->items[row].disabled =
                    k->prp
                        ? !*k->profile.host || (k->transport.attached && !page_ready(k))
                        : !*k->set.host || k->busy;
            }
        }
    }
    if (k && kyu_level2() && ui->menu_sub && ui->menu_open == nav) {
        if (k->sub_item != ui->menu_sub_item) {
            prp_sync_pages(k, &ui->submenu);
            k->sub_item = ui->menu_sub_item;
        }
        return;
    }
    if (k != NULL && opt >= 0) {
        UiMenu *m = &ui->menus[opt];
        int locked =
            k->prp
            && (k->testing || k->busy
                || (k->transport.attached && k->transport.session.state != PRP_ACTIVE));
        int jpeg =
            k->prp ? !strcmp(k->profile.type, "jpeg") : wrp_type_is_jpeg(k->set.type);

        m->items[2].disabled = locked;
        m->items[3].disabled =
            locked || (k->prp ? jpeg : !wrp_colors_enabled(k->set.type));
        m->items[4].disabled = locked;
        m->items[5].disabled = locked || !jpeg;
        m->items[6].disabled = m->items[3].disabled;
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
        if (k->prp) {
            int row;

            fill_sub(prp_types, 3, CMD_KYU_TYPE_0);
            for (row = 0; row < 3; row++) {
                ui->submenu.items[row].disabled =
                    k->transport.attached
                    && !(k->transport.session.formats & (1 << row));
            }
        } else {
            fill_sub(g_type_menu, WRP_TYPE_COUNT, CMD_KYU_TYPE_0);
        }
    } else if (ui->menu_sub_item == 3) {
        if (k->prp) {
            fill_sub(prp_colors, 5, CMD_KYU_COLOR_0);
        } else {
            fill_sub(wrp_palettes, WRP_PALETTE_COUNT, CMD_KYU_COLOR_0);
        }
    } else if (ui->menu_sub_item == 4) {
        if (k->prp) {
            char scale[PRP_SCALE_N];
            int row;

            memset(&ui->submenu, 0, sizeof(ui->submenu));
            for (row = 0; row < PRP_ZOOM_COUNT; row++) {
                prp_scale(scale, prp_zooms[row]);
                menu_add_item(&ui->submenu, scale, 0, 0, 0, CMD_PRP_ZOOM_0 + row);
            }
        } else {
            fill_sub(g_zoom_menu, WRP_ZOOM_COUNT, CMD_KYU_ZOOM_0);
        }
    } else if (ui->menu_sub_item == 6) {
        fill_sub(k->prp ? prp_dithers : wrp_dithers, 3, CMD_KYU_DITHER_0);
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
    if (cmd >= CMD_PRP_PAGE_0 && cmd < CMD_PRP_PAGE_0 + PRP_PAGE_LIMIT) {
        return k->menu_ids[cmd - CMD_PRP_PAGE_0] == k->transport.session.page.id;
    }
    if (cmd >= CMD_KYU_TYPE_0 && cmd < CMD_KYU_TYPE_0 + WRP_TYPE_COUNT) {
        if (k->prp) {
            return cmd < CMD_KYU_TYPE_0 + 3
                   && !strcmp(prp_types[cmd - CMD_KYU_TYPE_0], k->profile.type);
        }
        return cmd == CMD_KYU_TYPE_0 + k->set.type;
    }
    if (cmd >= CMD_KYU_COLOR_0 && cmd < CMD_KYU_COLOR_0 + 5) {
        if (k->prp) {
            return cmd < CMD_KYU_COLOR_0 + 5
                   && !strcmp(prp_colors[cmd - CMD_KYU_COLOR_0], k->profile.colors);
        }
        return cmd == CMD_KYU_COLOR_0 + k->set.colors / WRP_DITHER_COUNT;
    }
    if (cmd >= CMD_KYU_ZOOM_0 && cmd < CMD_KYU_ZOOM_0 + WRP_ZOOM_COUNT) {
        return !k->prp && cmd == CMD_KYU_ZOOM_0 + k->set.zoom;
    } else if (cmd >= CMD_PRP_ZOOM_0 && cmd < CMD_PRP_ZOOM_0 + PRP_ZOOM_COUNT) {
        return k->prp && k->profile.zoom == prp_zooms[cmd - CMD_PRP_ZOOM_0];
    } else if (cmd >= CMD_KYU_DITHER_0 && cmd < CMD_KYU_DITHER_0 + 3) {
        if (!k->prp) return cmd == CMD_KYU_DITHER_0 + k->set.colors % WRP_DITHER_COUNT;
        return k->profile.dither[0] == "ndp"[cmd - CMD_KYU_DITHER_0];
    }
    return -1;
}

int
kyu_shortcut(int key)
{
    if (key == UI_KEY_CONTROL_D) {
        return kyu_books_ready() && kyu_current_url() ? CMD_KYU_BOOK_ADD : CMD_NONE;
    }
    if (kyu_level2()) {
        int digit = prp_digit(key, ui_get()->kb_ctrl);

        if (page_selection(model_of(g_win))) {
            if (key == UI_KEY_CONTROL_C) return CMD_COPY;
            if (key == UI_KEY_CONTROL_A) return CMD_SELECT_ALL;
        }
        if (key == UI_KEY_CONTROL_F) return CMD_PRP_FIND;
        if (key == UI_KEY_CONTROL_N) return CMD_PRP_NEW;
        if (digit >= 0 && digit <= PRP_PAGE_LIMIT) {
            Kyu *k = model_of(g_win);
            int row = digit ? digit - 1 : PRP_PAGE_LIMIT - 1;

            prp_sync_pages(k, NULL);
            while (!digit && row > 0 && k->menu_ids[row] < 0) {
                row--;
            }
            return k->menu_ids[row] < 0 ? CMD_NONE : CMD_PRP_PAGE_0 + row;
        }
    }
    if (key == UI_KEY_CONTROL_L) {
        return CMD_KYU_ADDRESS;
    }
    if (key == UI_KEY_CONTROL_R) {
        return CMD_KYU_RELOAD;
    }
    if (key == UI_KEY_F5) {
        return CMD_KYU_REFRESH;
    }
    if (key == UI_KEY_ALT_RIGHT && kyu_prp_selected()) {
        return CMD_KYU_FORWARD;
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

/* Save preferences immediately. Apply the latest values between snapshots. */
static void
prp_apply_options(Kyu *k, uint32_t now)
{
    PrpSession *s = &k->transport.session;
    PrpOffer image = prp_offer(&k->profile);
    int failed, i;

    if (k->pending_zoom) {
        k->pending_zoom = FINDER_FALSE;
        failed = prp_zoom(s, k->profile.zoom, now);
    } else {
        k->pending_image = FINDER_FALSE;
        failed = prp_prefer(s, &image, now);
    }
    if (failed) {
        strcpy(s->error, "Cannot apply settings until reconnect.");
        return;
    }
    for (i = 0; i < PRP_PAGE_LIMIT; i++) {
        KyuView *v = &k->views[i];

        if (v != k->view && v->used) {
            prp_freeze(v);
        }
    }
    k->started = now;
    k->transfer_status = NULL;
}

static void
prp_option(Kyu *k, int cmd)
{
    PrpSettings p = k->profile;
    PrpSession *s = &k->transport.session;
    PrpOffer image;
    int zoom = cmd >= CMD_PRP_ZOOM_0 && cmd < CMD_PRP_ZOOM_0 + PRP_ZOOM_COUNT;

    if (k->busy || k->testing || (k->transport.attached && s->state != PRP_ACTIVE)) {
        return;
    }
    if (cmd == CMD_KYU_SPEED_TEST) {
        if (!*p.host || (k->transport.attached && !page_ready(k))) {
            return;
        }
        k->samples = 0;
        k->testing = FINDER_TRUE;
        k->fastest_format = NULL;
        prp_view_size(k, &k->sample_view, FINDER_TRUE);
        snprintf(k->results, sizeof(k->results), "%dx%d receive/decode",
                 k->sample_view.width, k->sample_view.height);
        if (k->transport.attached) {
            prp_run(k, plat_msec());
        } else {
            prp_go(k);
        }
        return;
    }
    if (cmd == CMD_KYU_QUALITY) {
        char text[8], *end;
        long value;

        snprintf(text, sizeof(text), "%d", p.quality);
        if (ui_prompt("JPEG quality (1-100)", "OK", text, text, sizeof(text)) != 1) {
            return;
        }
        value = strtol(text, &end, 10);
        if (*end || value < 1 || value > 100) {
            ui_error("Enter a quality from 1 to 100.");
            return;
        }
        p.quality = (int)value;
    } else if (cmd >= CMD_KYU_TYPE_0 && cmd < CMD_KYU_TYPE_0 + 3) {
        strcpy(p.type, prp_types[cmd - CMD_KYU_TYPE_0]);
    } else if (cmd >= CMD_KYU_COLOR_0 && cmd < CMD_KYU_COLOR_0 + 5) {
        strcpy(p.colors, prp_colors[cmd - CMD_KYU_COLOR_0]);
    } else if (cmd >= CMD_KYU_DITHER_0 && cmd < CMD_KYU_DITHER_0 + 3) {
        p.dither[0] = "ndp"[cmd - CMD_KYU_DITHER_0];
    } else if (zoom) {
        p.zoom = prp_zooms[cmd - CMD_PRP_ZOOM_0];
    } else {
        return;
    }
    if (!memcmp(&k->profile, &p, sizeof(p))) {
        return;
    }
    image = prp_offer(&p);
    if (k->transport.attached && strcmp(k->profile.type, p.type)
        && !(s->formats & image.preferred)) {
        ui_error("This server did not offer that format.");
        return;
    }
    if (kyu_profiles_save(&k->set, &p, FINDER_TRUE)) {
        ui_error("Cannot save PRP settings.");
        return;
    }
    k->profile = p;
    if (k->transport.attached && (!zoom || kyu_level2())) {
        if (zoom) {
            k->pending_zoom = FINDER_TRUE;
        } else {
            k->pending_image = FINDER_TRUE;
        }
        prp_run(k, plat_msec());
    }
    ui_invalidate_window(k->win);
}

static void
prp_speed_result(Kyu *k)
{
    char message[UI_MSG_N];
    int i;

    k->samples = 0;
    if (!k->fastest_format) return;
    snprintf(message, sizeof(message), "Fastest: %s (%lu ms). Apply it?\n%s",
             k->fastest_format, (unsigned long)k->fastest_ms, k->results);
    if (ui_confirm(message, "Keep current", "Apply") != 2) return;
    for (i = 0; i < 3; i++) {
        if (!strcmp(k->fastest_format, prp_types[i])) {
            prp_option(k, CMD_KYU_TYPE_0 + i);
            return;
        }
    }
}

static void
prp_page_action(Kyu *k, int command, int id)
{
    PrpSession *s = &k->transport.session;
    uint32_t now = plat_msec();

    if (k->busy || k->testing) return;
    if (command >= CMD_PRP_PAGE_0 && !prp_select_page(s, id)) {
        k->page_command = 0;
        prp_show_page(k);
    } else {
        if (s->state != PRP_ACTIVE) return;
        k->page_command = command;
        k->command_page = id;
    }
    prp_run(k, now);
}

int
kyu_input_enabled(void)
{
    Kyu *k = model_of(g_win);

    return k && kyu_level2() && !k->view->recover && page_ready(k) && !k->busy;
}

void
kyu_send_input(void)
{
    if (kyu_input_enabled()) {
        open_form(model_of(g_win), FORM_INPUT);
    }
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
    if (kyu_level2()
        && ((cmd >= CMD_PRP_NEW && cmd <= CMD_PRP_LIST)
            || (cmd >= CMD_PRP_PAGE_0 && cmd < CMD_PRP_PAGE_0 + PRP_PAGE_LIMIT))) {
        int id = cmd >= CMD_PRP_PAGE_0 ? k->menu_ids[cmd - CMD_PRP_PAGE_0]
                                       : k->transport.session.page.id;

        prp_page_action(k, cmd, id);
        return FINDER_TRUE;
    }
    if (cmd == CMD_COPY || cmd == CMD_CLEAR || cmd == CMD_SELECT_ALL
        || cmd == CMD_PRP_SELECT_DOCUMENT) {
        PrpRequest r = {0};
        uint32_t now = plat_msec();

        if (!selection_ready(k)) return FINDER_TRUE;
        if ((cmd == CMD_COPY || cmd == CMD_CLEAR)
            && !k->transport.session.page.selection_bytes) {
            return FINDER_TRUE;
        }
        r.action = cmd == CMD_COPY         ? PRP_GETSELECTION
                   : cmd == CMD_CLEAR      ? PRP_CLEARSELECTION
                   : cmd == CMD_SELECT_ALL ? PRP_SELECTALL
                                           : PRP_SELECTALL_DOCUMENT;
        k->prp_type_due = now;
        prp_flush_input(k, now);
        if (!prp_submit(k, r, now)) {
            prp_run(k, now);
        }
        return FINDER_TRUE;
    }
    if (cmd == CMD_PRP_FIND && kyu_level2()) {
        if (k->transport.session.features & PRP_F_SEARCH) {
            k->view->finding = FINDER_TRUE;
            set_focus(k, BTN_FIND);
            prp_find_field(k, FINDER_TRUE);
            measure(w);
            ui_invalidate_window(w);
        }
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_BOOKMARKS) {
        kyu_books_open();
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_BOOK_ADD) {
        kyu_books_add();
        return FINDER_TRUE;
    }
    if (cmd >= CMD_KYU_BOOK_0 && cmd < CMD_KYU_BOOK_0 + 5) {
        kyu_books_visit(cmd - CMD_KYU_BOOK_0);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_DEBUG) {
        kyu_debug_open();
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_STATS) {
        open_stats(k);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_SETTINGS) {
        open_settings(k);
        return FINDER_TRUE;
    }
    if (k->prp
        && (cmd == CMD_KYU_SPEED_TEST || cmd == CMD_KYU_QUALITY
            || (cmd >= CMD_KYU_TYPE_0 && cmd < CMD_KYU_COLOR_0 + 5)
            || (cmd >= CMD_PRP_ZOOM_0 && cmd < CMD_PRP_ZOOM_0 + PRP_ZOOM_COUNT)
            || (cmd >= CMD_KYU_DITHER_0 && cmd < CMD_KYU_DITHER_0 + 3))) {
        prp_option(k, cmd);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_SPEED_TEST) {
        wrp_speed_test(k, FINDER_FALSE);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_ADDRESS) {
        set_focus(k, BTN_ADDR);
        ui_invalidate_window(w);
        return FINDER_TRUE;
    }
    if (cmd == CMD_KYU_FORWARD && k->prp) {
        activate(w, BTN_FORWARD);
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
        if (k->prp && prp_has_page(k)) {
            prp_navigate(k, PRP_REFRESH);
        } else if (!k->prp) {
            activate(w, BTN_REFRESH);
        }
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
        WrpSettings prev;

        if (!wrp_type_is_jpeg(k->set.type)) {
            return FINDER_TRUE;
        }
        snprintf(quality, sizeof(quality), "%d", k->set.quality);
        if (ui_prompt("JPEG quality (1-100)", "OK", quality, quality,
                      (int)sizeof(quality))
            != 1) {
            return FINDER_TRUE;
        }
        prev = k->set;
        if (wrp_settings_apply_line(&k->set, "quality", quality) != 0) {
            k->set = prev;
            return FINDER_TRUE;
        }
        if (save_settings(k) != 0) {
            k->set = prev;
            return FINDER_TRUE;
        }
        if (k->view->loaded) {
            wrp_page_action(w, WRP_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL,
                            NULL);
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
    int slot, x, y, width = 440, height = 280, maximized;

    if (g_win != NULL && g_win->in_use) {
        ui_window_raise(slot_of(g_win));
        return slot_of(g_win);
    }
    k = (Kyu *)calloc(1, sizeof(*k));
    if (k == NULL) {
        ui_error("Cannot open Kyushiki.");
        return -1;
    }
    k->view = &k->views[0];
    k->sub_item = -1;
    k->slice_y = -1;
    k->pend_y = -1;
    k->pend_w = -1;
    k->pend_h = -1;
    wrp_stats_clear(&k->stats);
    load_settings(k);
    app_cascade_point(width, height, &x, &y);
    maximized = load_window(&x, &y, &width, &height);
    slot = app_window_create(UI_WK_DOCUMENT, "Kyushiki", x, y, width, height);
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
    ui_window_clamp_frame(w);
    if (maximized) {
        ui_window_zoom_toggle(w);
    }
    w->context_tag = HELP_KYUSHIKI;
    w->fixed_bottom = UI_SCROLL_W;
    w->content_cursor = UI_CUR_NORMAL;
    w->scroll_vertical_only = 1;
    w->draw_header = draw_header;
    w->draw_footer = draw_status;
    w->draw_content = draw_content;
    ui_window_set_input(w, events);
    ui_window_set_pointer_input(w, prp_pointer_event);
    ui_window_set_key_input(w, capture);
    w->edit_field = edit_field;
    w->ibeam_at = ibeam;
    w->cursor_at = page_cursor;
    set_focus(k, BTN_BODY);
    set_address(k, "");
    g_win = w;
    kyu_books_init(w);
    measure(w);
    ui_invalidate_window(w);
    if (!(k->prp ? k->profile.host[0] : k->set.host[0])) {
        open_settings(k);
    } else if (kyu_level2()) {
        prp_go(k);
    }
    return slot;
}

static void
wrp_run_settled(UiWindow *w)
{
    Kyu *k;
    int bw, bh;

    k = model_of(w);
    if (k == NULL || k->prp || !k->view->loaded) {
        return;
    }
    if (view_held(w)) {
        wrp_consider_work(w);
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
        wrp_page_action(w, WRP_ACT_RECAPTURE, k->nav[0] != '\0' ? k->nav : NULL, NULL);
        return;
    }
    if (w->scroll_y != k->slice_y) {
        k->pend_y = w->scroll_y;
        wrp_fetch_slice(w, plat_msec());
    }
}

/* Socket callbacks only stage grants. Run prompts and disk transfers after
 * returning from the WebSocket pump, with no second dispatch into curl. */
static void
prp_transfer(Kyu *k)
{
    PrpDownload *d = &k->download;
    int rc = 0, cancelled = FINDER_FALSE;

    if (!d->url[0] || k->transport.session.state == PRP_CLOSING) {
        return;
    }
    if (!d->attached) {
        UiState *ui = ui_get();
        char question[UI_MSG_N];

        if (ui->progress_open || ui->dialog_open || ui->modal.open
            || ui->tracking != UI_TRACK_NONE || ui->menu_open >= 0) {
            return;
        }
        snprintf(question, sizeof(question), "Download %.*s?",
                 (int)sizeof(question) - 11, *d->name ? d->name : "DOWNLOAD.BIN");
        if (ui_confirm(question, "Cancel", "Download") != 2) {
            prp_download_cancel(d);
            k->transfer_status = "Cancelled";
            return;
        }
        if (!k->transport.attached || !*d->url) {
            return;
        }
        kyu_debug(FINDER_TRUE, KYU_OUT, "GET [download]");
        rc = prp_download_start(d, k->set.download, g_curl, k->transport.ws,
                                finder_curl_set_ca);
    }
    if (!rc) {
        k->busy = FINDER_TRUE;
        k->transfer_status = "Downloading";
        k->progress =
            download_show(k, d->received > LONG_MAX ? LONG_MAX : (long)d->received,
                          d->expected > LONG_MAX ? 0 : (long)d->expected, FINDER_TRUE);
        cancelled = k->progress && ui_get()->progress.cancelled;
        rc = cancelled ? prp_download_cancel(d) : prp_download_step(d);
        if (rc == 1) {
            return;
        }
    }
    download_end(&k->progress);
    k->busy = FINDER_FALSE;
    k->transfer_status = rc ? "Failed" : cancelled ? "Cancelled" : "Saved";
    kyu_debug(FINDER_TRUE, KYU_LOCAL, k->transfer_status);
    if (rc) {
        ui_error(rc == -2   ? "Cannot remove the partial download."
                 : rc == -3 ? "Download timed out waiting for data."
                            : "Cannot save the download.");
    }
}

typedef struct {
    Kyu *owner;
    int page, auth;
    unsigned serial;
} PrpPrompt;

static int
prp_prompt_live(void *ctx)
{
    PrpPrompt *request = ctx;
    Kyu *k = request->owner;
    PrpSession *s = &k->transport.session;
    PrpPage *p;
    KyuView *v;

    if (!k->transport.attached) return FINDER_FALSE;
    prp_run(k, plat_msec());
    if (s->state != PRP_ACTIVE && s->state != PRP_INITIALIZING) return FINDER_FALSE;
    p = prp_find_page(s, request->page);
    if (!p) return FINDER_FALSE;
    v = &k->views[p->slot];
    return request->auth ? p->auth_pending && v->challenge == request->serial
                         : p->upload_pending && v->chooser == request->serial;
}

static void
prp_credentials(PrpPrompt *request, KyuView *v)
{
    Kyu *k = request->owner;
    PrpSession *s = &k->transport.session;
    char description[UI_MSG_N], user[UI_FIELD_N], password[UI_FIELD_N];
    int login, valid, rc = 0;
    size_t i;
    volatile char *secret;

    snprintf(description, sizeof(description), "Realm: %.220s", v->realm);
    do {
        login = ui_authenticate("Authentication required", description, NULL, user,
                                sizeof(user), password, sizeof(password),
                                prp_prompt_live, request);
        valid = !login
                || (!strchr(user, ':') && prp_text_valid(user, strlen(user))
                    && prp_text_valid(password, strlen(password)));
        if (!prp_prompt_live(request)) {
            valid = FINDER_TRUE;
        } else if (valid) {
            rc = prp_auth_reply(s, request->page, login ? user : NULL,
                                login ? password : NULL, plat_msec());
            memset(v->realm, 0, sizeof(v->realm));
        } else {
            snprintf(description, sizeof(description),
                     "Use a username without a colon.\nRealm: %.170s", v->realm);
        }
        secret = user;
        for (i = 0; i < sizeof(user); i++) {
            secret[i] = 0;
        }
        secret = password;
        for (i = 0; i < sizeof(password); i++) {
            secret[i] = 0;
        }
    } while (!valid);
    secret = description;
    for (i = 0; i < sizeof(description); i++) {
        secret[i] = 0;
    }
    if (rc) {
        prp_fail(s, "Cannot send authentication reply.");
    }
    if (k->transport.attached) {
        prp_run(k, plat_msec());
    }
}

static void
prp_upload_done(Kyu *k, KyuView *v, int rc, int cancelled)
{
    PrpPage *p = prp_find_page(&k->transport.session, v->id);

    if (p) {
        p->upload_pending = FINDER_FALSE;
        p->since = plat_msec();
    }
    download_end(&k->progress);
    k->busy = FINDER_FALSE;
    k->uploading = NULL;
    k->transfer_status = rc || k->upload_problem ? "Failed"
                         : cancelled             ? "Cancelled"
                                                 : "Uploaded";
    kyu_debug(FINDER_TRUE, KYU_LOCAL, k->transfer_status);
    if (rc && !k->upload_problem) {
        k->upload_problem = rc == -404   ? "Upload expired or already used."
                            : rc == -405 ? "Server rejected the upload method."
                            : rc == -413 ? "Server rejected the file size."
                            : rc == -3   ? "Upload timed out."
                                         : "Upload failed.";
    }
}

static void
prp_upload_progress(Kyu *k)
{
    KyuView *v = k->uploading;
    PrpTransfer *d = &v->upload;
    int rc, cancelled;
    char detail[80], headline[FS_NAME_N + 16];
    const char *lines[] = {headline, detail};
    unsigned long done, bar;

    cancelled = !d->file;
    snprintf(headline, sizeof(headline), "%s %s",
             cancelled ? "Cancelling" : "Uploading", d->name);
    kyu_download_meter((long)d->received, (long)d->expected, detail, sizeof(detail),
                       &done, &bar);
    if (cancelled) {
        strcpy(detail, "Waiting for server...");
    }
    k->progress = ui_progress_show(k, lines, 2, done, bar, !d->expected, !cancelled)
                  && ui_progress_input(k, !cancelled);
    if (!cancelled && k->progress && ui_get()->progress.cancelled) {
        cancelled = FINDER_TRUE;
        rc = prp_transfer_cancel(d);
    } else {
        rc = prp_transfer_step(d);
    }
    if (rc != 1) {
        prp_upload_done(k, v, rc, cancelled);
    }
}

typedef struct {
    Kyu *owner;
    uint32_t token;
    int page, id;
} PrpQuestion;

static int
prp_question_live(void *ctx)
{
    PrpQuestion *q = ctx;
    Kyu *k = q->owner;
    PrpSession *s = &k->transport.session;
    const PrpDialog *d;

    if (!k->transport.attached || k->token != q->token) return FINDER_FALSE;
    prp_run(k, plat_msec());
    d = prp_dialog(s);
    return k->token == q->token && d && d->page == q->page && d->id == q->id;
}

static void
prp_question(Kyu *k, const PrpDialog *d)
{
    PrpSession *s = &k->transport.session;
    PrpQuestion q = {k, k->token, d->page, d->id};
    char message[UI_MSG_N], value[UI_FIELD_N], initial[UI_FIELD_N];
    const char *answer = NULL, *src = d->message;
    int ok, prompt = d->type == PRP_PROMPT;
    size_t n;

    if (prp_find_page(s, d->page)->stopping) return;
    ui_window_raise(slot_of(k->win));
    n = snprintf(message, sizeof(message), "From %s\n\n", d->origin);
    if (n >= sizeof(message) - 4 || (prompt && strlen(d->value) >= sizeof(value))) {
        ui_error("The website's origin or prompt value is too long to display.");
        ok = FINDER_FALSE;
    } else {
        while (*src && n < sizeof(message) - 1) {
            unsigned char c = *src++;

            if (c == '\r') {
                if (*src == '\n') {
                    src++;
                }
                c = '\n';
            }
            if ((c & 192) != 128) {
                message[n++] = c == '\n' || (c >= 32 && c < 127) ? (char)c : '?';
            }
        }
        message[n] = 0;
        if (*src) {
            strcpy(message + n - 3, "...");
        }
        if (prompt) {
            prp_display_text(initial, sizeof(initial), d->value);
            strcpy(value, initial);
        }
        ok = ui_question_checked(message, d->type != PRP_ALERT, prompt ? value : NULL,
                                 sizeof(value), prp_question_live, &q);
    }
    /* The modal loop may have consumed DIALOGEND or reconnected. */
    if (!prp_question_live(&q)) return;
    d = prp_dialog(s);
    if (ok && prompt) {
        answer = !strcmp(value, initial) ? d->value : value;
    }
    if (prp_dialog_reply(s, q.page, q.id, ok, answer, plat_msec())) {
        ui_error("Cannot send the answer. Check the text and try again.");
    } else {
        prp_run(k, plat_msec());
    }
}

static int
prp_prompts(Kyu *k)
{
    PrpSession *s = &k->transport.session;
    UiState *ui = ui_get();
    int i;

    if (!kyu_level2() && !prp_dialog(s)) return FINDER_FALSE;
    if (ui->progress_open || ui->dialog_open || ui->modal.open || k->settings
        || ui->tracking != UI_TRACK_NONE || ui->menu_open >= 0)
        return FINDER_TRUE;
    if (prp_dialog(s)) {
        prp_question(k, prp_dialog(s));
        return FINDER_TRUE;
    }
    if (k->upload_problem) {
        const char *problem = k->upload_problem;

        k->upload_problem = NULL;
        ui_error(problem);
        return FINDER_TRUE;
    }
    for (i = 0; i < s->page_count; i++) {
        PrpPage *p = i ? &s->others[i - 1] : &s->page;
        KyuView *v = &k->views[p->slot];
        PrpPrompt request = {k, p->id, p->auth_pending,
                             p->auth_pending ? v->challenge : v->chooser};

        if (!p->auth_pending && !p->upload_pending) continue;
        snprintf(k->requester, sizeof(k->requester), "%s | Page %d | %s",
                 request.auth ? "Login" : "Upload", p->id, k->profile.host);
        ui_window_raise(slot_of(k->win));
        ui_invalidate_window(k->win);
        if (request.auth) {
            prp_credentials(&request, v);
        } else {
            char path[FS_PATH_N];
            int chosen = fileui_pick_file_checked(path, sizeof(path), "Upload",
                                                  prp_prompt_live, &request);

            if (prp_prompt_live(&request)) {
                if (prp_upload_start(&v->upload, chosen ? path : NULL, g_curl,
                                     k->transport.ws, finder_curl_set_ca,
                                     &k->upload_problem)) {
                    prp_upload_done(k, v, -1, FINDER_FALSE);
                } else {
                    char logline[FS_NAME_N + 48];

                    if (v->upload.file) {
                        snprintf(logline, sizeof(logline), "POST %s %lu bytes",
                                 v->upload.name, (unsigned long)v->upload.expected);
                    } else {
                        strcpy(logline, "DELETE [upload]");
                    }
                    kyu_debug(FINDER_TRUE, KYU_OUT, logline);
                    k->uploading = v;
                    k->busy = FINDER_TRUE;
                    k->transfer_status = "Uploading";
                    prp_upload_progress(k);
                }
            }
        }
        k->requester[0] = 0;
        ui_invalidate_window(k->win);
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

static void
kyu_loop(void *state, const DfAppWorkEvent *ev)
{
    (void)state;
    if (ev == NULL || ev->size < sizeof(*ev) || g_win == NULL || !g_win->in_use) {
        return;
    }
    if (model_of(g_win)->prp) {
        Kyu *k = model_of(g_win);

        if (ev->token == k->token && k->transport.attached) {
            /* PRP input and transport deadlines both use the platform clock. */
            prp_run(k, plat_msec());
            if (ev->token != k->token || !k->transport.attached
                || k->transport.session.state == PRP_CLOSING)
                return;
            if (k->uploading) {
                prp_upload_progress(k);
                return;
            }
            if (k->download.attached || ev->context == DF_APP_WORK_NORMAL) {
                if (!k->download.attached && prp_prompts(k)) return;
                prp_transfer(k);
                if (!k->progress && !ui_get()->dialog_open) {
                    if (k->declined) {
                        k->declined = FINDER_FALSE;
                        ui_error("Additional or invalid download declined.");
                    } else if (k->samples == -1 && !k->testing
                               && !*k->transport.session.error) {
                        prp_speed_result(k);
                    }
                }
            }
        }
        return;
    }
    if (ev->token == TOK_SLICE || ev->token == TOK_SIZE) {
        wrp_run_settled(g_win);
    } else if (ev->token == TOK_TYPE) {
        wrp_typing_due(g_win, ev->now_ms);
    }
}

static int32_t
kyu_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    if (host == NULL || host->size < sizeof(*host) || state == NULL
        || host->subscribe_events == NULL
        || host->subscribe_events(app, DF_APP_EVENT_GROUP_DISPLAY) != DF_APP_OK
        || kyu_register_menus() != 0
        || app_module_set_bound_close(confirm_close, dispose) != 0) {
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
    if (k && k->prp && k->transport.attached) {
        int i;

        for (i = 0; i < PRP_PAGE_LIMIT; i++) {
            memset(k->views[i].held_colors, 0, sizeof(k->views[i].held_colors));
        }
    }
    if (k) {
        k->display_serial++;
    }
    if (k != NULL
        && ((k->prp && k->transport.attached) || k->view->img_kind == IMG_MAPPED
            || k->view->img_kind == IMG_INDEX)) {
        /* The old display's palette references disappeared with the mode. */
        memset(k->view->held_colors, 0, sizeof(k->view->held_colors));
        free_image(k->view);
        k->slice_y = -1;
        k->pend_y = -1;
        if (k->prp) {
            prp_display_change(k);
            k->view->loaded = FINDER_FALSE;
            measure(k->win);
            prp_status(k, "Offline", "Press Go to reconnect.", FINDER_FALSE);
        }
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
