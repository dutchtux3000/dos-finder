#include "apps/video/decoder.h"
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#include <mgrxkeys.h>
#include "finder_app.h"
#include "apps/help/topics.h"
#include "host/app_module.h"
#include "host/activity.h"
#include "host/app_storage.h"
#include "fs/ini.h"
#include "host/assoc.h"
#include "host/document.h"
#include "fileui/fileui.h"
#include "host/menuutil.h"
#include "platform/dxe.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "platform/plat_memory.h"
#include "shell/menus.h"
#include "shell/app.h"
#include "shell/prefs.h"
#include "shell/window.h"
#include "apps/mixer/mixer.h"
#include "ui/font_backend.h"
#include "apps/editor/wrapset.h"
#include "apps/picture/piccodec.h"
#include "apps/picture/picmeta.h"
#include "apps/picture/picprog.h"
#include "apps/sound/soundset.h"
#include "shell/selection.h"
#include "apps/sound/clip.h"
#include "platform/perf.h"
#include "platform/memmeter.h"
#include "res/resources.h"
#include "shell/connections.h"
#include "ui/damage.h"
#include "fs/fs.h"

#define APP_WORK_MAX 8
#define APP_MENU_MAX (UI_MAX_MENUS - 4)

typedef struct {
    uint32_t contexts, token, due;
    unsigned long ready;
} AppWork;

typedef struct {
    char path[FS_PATH_N];
    char state[APP_SESSION_STATE_N];
} AppSession;

typedef struct AppInstance {
    struct AppInstance *next;
    FinderAppEntry entry;
    DfAppHandle id;
    const DfAppApiV1 *api;
    void *state, *image;
    int windows, sdk_session;
    uint32_t event_groups;
    AppStorage storage;
    const char *native_name;
    const void *native_interface;
    size_t native_size;
    AppBoundMenus bound_menus;
    AppBoundHooks bound_hooks;
    AppBoundDocuments documents;
    int (*bound_confirm_close)(UiWindow *);
    void (*bound_dispose)(UiWindow *);
    AppWork work[APP_WORK_MAX];
} AppInstance;

typedef struct AppWindow {
    AppInstance *app;
    struct AppWindow *next_closed;
    DfAppWindow id;
    uint32_t reason;
    int slot, nmenus, finder_menu, bound;
    AppSession *session;
    UiMenu *menus[APP_MENU_MAX];
} AppWindow;

#ifndef __DJGPP__
extern const DfAppApiV1 viewer_app_v1;
extern const DfAppApiV1 kyushiki_app_v1;
extern const DfAppApiV1 picture_app_v1;
extern const DfAppApiV1 editor_app_v1;
extern const DfAppApiV1 sound_app_v1;
extern const DfAppApiV1 video_app_v1;
extern const DfAppApiV1 cd_app_v1;
extern const DfAppApiV1 mixer_app_v1;
#endif

static AppInstance *g_apps, *g_call;
static AppWindow *g_slots[UI_MAX_WINDOWS], *g_closed;
static struct {
    PlatMemOwner owner;
    const char *name;
} g_resident[UI_MAX_WINDOWS];
static DfAppWindow g_bound_menu_window;
static DfAppDisplayInfo g_display;
static int g_display_ready;
static DfAppDisplayInfo g_pending_info[2];
static uint32_t g_pending_kind[2];
static int32_t g_pending_outcome[2];
static int g_pending_n, g_flushing;
static uint32_t g_id;
static unsigned long g_pass;
static int g_ticking, g_shutdown, g_closing, g_dialog_open;
/* Set only around loop. open and event may show an alert; that alert's
 * modal pump still runs scheduled work, including this app's. */
static AppInstance *g_in_loop;
static int g_tick_depth;
#define SDK_ACT_MAX 8
typedef struct {
    int used;
    AppInstance *app;
    uint32_t activity;
} SdkAct;
static SdkAct g_sdk_act[SDK_ACT_MAX];
static uint32_t g_doc_serial, g_doc_cookie;
static DfAppPaint g_paint;
static AppWindow *g_paint_window;
static FinderAppEntry g_catalog[APP_CATALOG_MAX];
static char g_catalog_path[FS_PATH_N];
static int g_catalog_count, g_catalog_dirty;
static UiMenuItem g_catalog_rows[APP_CATALOG_MAX];

PlatMemOwner
app_module_alloc_owner(void)
{
    return g_call ? g_call->id : PLAT_MEM_SHARED;
}

PlatMemOwner
app_module_new_owner(void)
{
    return ++g_id;
}

#ifdef __DJGPP__
#include "net/curl_use.h"
_Static_assert(sizeof(DfAppApiV1) == 44, "SDK descriptor layout");
_Static_assert(sizeof(DfAppWorkEvent) == 20, "SDK work event layout");
_Static_assert(sizeof(DfAppEvent) == 20, "SDK event layout");
_Static_assert(sizeof(DfAppDialogEvent) == 276, "SDK dialog result layout");
_Static_assert(offsetof(DfAppDialogEvent, document) == 272,
               "SDK picker document offset");

static void *
sdk_malloc(size_t n)
{
    return plat_mem_malloc(app_module_alloc_owner(), n);
}

static void *
sdk_calloc(size_t count, size_t n)
{
    return plat_mem_calloc(app_module_alloc_owner(), count, n);
}

static void *
sdk_realloc(void *p, size_t n)
{
    return plat_mem_realloc(app_module_alloc_owner(), p, n);
}

static void *
app_import(const char *name)
{
#define DXE_EXPORT(symbol) if (strcmp(name, "_" #symbol) == 0) return (void *)(symbol);
#define malloc sdk_malloc
#define calloc sdk_calloc
#define realloc sdk_realloc
#define free plat_mem_free
#include "host/app_imports.h"
#undef free
#undef realloc
#undef calloc
#undef malloc
#undef DXE_EXPORT
    return NULL;
}

extern void __divdi3(void);

static void *
native_import(const char *name)
{
    void *symbol = app_import(name);

    if (symbol) return symbol;
#define DXE_EXPORT(symbol) if (strcmp(name, "_" #symbol) == 0) return (void *)&(symbol);
#include "host/native_imports.h"
#undef DXE_EXPORT
    return NULL;
}
#endif

static AppWindow *
window_by_id(DfAppHandle app, DfAppWindow id)
{
    int i;

    if (!g_call || g_call->id != app) return NULL;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (g_slots[i] && g_slots[i]->app == g_call && g_slots[i]->id == id) {
            return g_slots[i];
        }
    }
    return NULL;
}

static AppWindow *
front_window(void)
{
    int i;

    i = ui_get()->active_win;
    return i >= 0 && i < UI_MAX_WINDOWS && ui_get()->windows[i].in_use ? g_slots[i]
                                                                       : NULL;
}

static AppInstance *
window_app(int slot)
{
    if (slot < 0 || slot >= UI_MAX_WINDOWS || !ui_get()->windows[slot].in_use) {
        return NULL;
    }
    return g_slots[slot] ? g_slots[slot]->app : NULL;
}

static int
dispatch(AppWindow *w, uint32_t kind, const void *payload, uint32_t bytes)
{
    AppInstance *previous, *app;
    DfAppEvent ev;
    int result;

    if (!w || g_call || !w->app->api->event) return 0;
    previous = g_call;
    app = w->app;
    ev.size = sizeof(ev);
    ev.kind = kind;
    ev.window = w->id;
    ev.payload_size = bytes;
    ev.payload = payload;
    g_call = app;
    result = app->api->event(app->state, &ev);
    g_call = previous;
    return result == DF_APP_HANDLED;
}

static void
module_draw(UiWindow *w)
{
    AppWindow *win;

    win = g_slots[w - ui_get()->windows];
    if (!win || g_call || !win->app->api->draw) return;
    g_call = win->app;
    g_paint = ++g_id;
    g_paint_window = win;
    g_call->api->draw(g_call->state, win->id, g_paint);
    g_paint_window = NULL;
    g_call = NULL;
}

static int
module_key(UiWindow *w, GrEvent *event)
{
    DfAppKey key;

    key.modifiers = (event->kbstat & GRKBS_SHIFT ? DF_APP_MOD_SHIFT : 0)
                    | (event->kbstat & GRKBS_CTRL ? DF_APP_MOD_CTRL : 0)
                    | (event->kbstat & GRKBS_ALT ? DF_APP_MOD_ALT : 0);
    if (event->p1 == GrKey_BackTab) {
        key.key = DF_APP_KEY_BACKTAB;
    } else if (event->p1 == GrKey_Left) {
        key.key = DF_APP_KEY_LEFT;
    } else if (event->p1 == GrKey_Up) {
        key.key = DF_APP_KEY_UP;
    } else if (event->p1 == GrKey_Right) {
        key.key = DF_APP_KEY_RIGHT;
    } else if (event->p1 == GrKey_Down) {
        key.key = DF_APP_KEY_DOWN;
    } else if (event->p1 == GrKey_Home) {
        key.key = DF_APP_KEY_HOME;
    } else if (event->p1 == GrKey_End) {
        key.key = DF_APP_KEY_END;
    } else if (event->p1 <= 255) {
        key.key = (uint32_t)event->p1;
    } else {
        key.key = 0;
    }
    return key.key != 0
           && dispatch(g_slots[w - ui_get()->windows], DF_APP_EVENT_KEY, &key,
                       sizeof(key));
}

static int
module_pointer(UiWindow *w, GrEvent *event)
{
    DfAppPointer pointer;
    uint32_t kind;
    int x, y, cw, ch;

    if (event->type == GREV_KEY) return 1;
    if (event->type == GREV_MMOVE) {
        kind = DF_APP_EVENT_POINTER_MOVE;
    } else if (event->type == GREV_MOUSE && event->p1 == GRMOUSE_LB_PRESSED) {
        kind = DF_APP_EVENT_POINTER_DOWN;
    } else if (event->type == GREV_MOUSE && event->p1 == GRMOUSE_LB_RELEASED) {
        kind = DF_APP_EVENT_POINTER_UP;
    } else {
        return 0;
    }
    ui_window_content_rect(w, &x, &y, &cw, &ch);
    pointer.x = (int32_t)event->p2 - x;
    pointer.y = (int32_t)event->p3 - y;
    return dispatch(g_slots[w - ui_get()->windows], kind, &pointer, sizeof(pointer));
}

static int
module_can_close(AppWindow *win, uint32_t reason)
{
    AppInstance *app;
    int allowed;

    if (!win) return 1;
    app = win->app;
    if (win->bound ? !app->bound_confirm_close : !app->api->can_close) return 1;
    if (g_call) return 0;
    g_call = app;
    if (win->bound) {
        allowed = app->bound_confirm_close(&ui_get()->windows[win->slot]);
    } else {
        allowed =
            app->api->can_close(app->state, win->id, reason) == DF_APP_CLOSE_ALLOW;
    }
    g_call = NULL;
    return allowed;
}

static int
module_close(UiWindow *w)
{
    return module_can_close(g_slots[w - ui_get()->windows], DF_APP_CLOSE_USER);
}

static void
register_window(AppWindow *win, int slot, int bound)
{
    win->slot = slot;
    win->id = ++g_id;
    win->app = g_call;
    win->bound = bound;
    g_call->windows++;
    g_slots[slot] = win;
    ui_get()->windows[slot].close_query = module_close;
}

static DfAppWindow
host_window_create(DfAppHandle app, const char *name, int32_t width, int32_t height)
{
    AppWindow *win;
    UiWindow *w;
    int slot;

    if (!g_call || g_call->id != app || !name || g_shutdown || g_closing || width < 1
        || height < 1 || width > UI_SCREEN_W - 2 * UI_FRAME
        || height > UI_SCREEN_H - UI_MENUBAR_H - UI_TITLEBAR_H - 2 * UI_FRAME) {
        return 0;
    }
    win = calloc(1, sizeof(*win));
    if (!win) return 0;
    width += 2 * UI_FRAME;
    height += 2 * UI_FRAME + UI_TITLEBAR_H;
    slot = app_window_create(UI_WK_DIALOG, name, (UI_SCREEN_W - width) / 2,
                             (UI_SCREEN_H - height) / 2, width, height);
    if (slot < 0) {
        free(win);
        return 0;
    }
    register_window(win, slot, 0);
    w = &ui_get()->windows[slot];
    w->min_w = w->w;
    w->min_h = w->h;
    w->draw_content = module_draw;
    w->capture_key = module_key;
    w->event_content = module_pointer;
    return win->id;
}

static int32_t
host_window_raise(DfAppHandle app, DfAppWindow id)
{
    AppWindow *w = window_by_id(app, id);

    if (!w) return DF_APP_ERROR;
    ui_window_raise(w->slot);
    return DF_APP_OK;
}

static int32_t
host_window_close(DfAppHandle app, DfAppWindow id)
{
    AppWindow *w = window_by_id(app, id);

    if (!w) return DF_APP_ERROR;
    w->reason = DF_APP_CLOSE_USER;
    return DF_APP_OK;
}

static int32_t
host_window_invalidate(DfAppHandle app, DfAppWindow id)
{
    AppWindow *w = window_by_id(app, id);

    if (!w) return DF_APP_ERROR;
    ui_invalidate_window(&ui_get()->windows[w->slot]);
    return DF_APP_OK;
}

static int32_t
host_window_focus(DfAppHandle app, DfAppWindow id)
{
    AppWindow *w = window_by_id(app, id);

    return w && front_window() == w;
}

static int32_t
host_window_track(DfAppHandle app, DfAppWindow id)
{
    AppWindow *w = window_by_id(app, id);

    if (!w || w != front_window()) return DF_APP_ERROR;
    ui_get()->tracking = UI_TRACK_BTN;
    ui_get()->track_win = w->slot;
    return DF_APP_OK;
}

static int32_t
host_window_use_finder_menu(DfAppHandle app, DfAppWindow id)
{
    AppWindow *w = window_by_id(app, id);

    if (!w) return DF_APP_ERROR;
    w->finder_menu = 1;
    return DF_APP_OK;
}

static int32_t
host_window_set_help_topic(DfAppHandle app, DfAppWindow id, const char *topic)
{
    AppWindow *w = window_by_id(app, id);
    int tag = -1;

    if (!w) return DF_APP_ERROR;
    if (topic) {
        tag = help_topic_link(topic, (int)strlen(topic));
        if (tag < 0) return DF_APP_ERROR;
    }
    ui_get()->windows[w->slot].context_tag = tag;
    return DF_APP_OK;
}

static int32_t
host_menu_item(DfAppHandle app, DfAppWindow id, const char *title, const char *label,
               uint32_t command, uint32_t ctrl_key, int32_t enabled)
{
    AppWindow *w;
    UiMenu *m;
    int i, key;

    w = window_by_id(app, id);
    if (!w || w->bound || !title || !label || !*title || !*label
        || strlen(title) >= sizeof(m->title) || command == 0 || command >= 100
        || (ctrl_key && (ctrl_key < 'A' || ctrl_key > 'Z'))) {
        return DF_APP_ERROR;
    }
    for (i = 0; i < w->nmenus; i++) {
        if (strcmp(title, w->menus[i]->title) == 0) break;
    }
    if (i == w->nmenus) {
        if (w->nmenus == APP_MENU_MAX) return DF_APP_ERROR;
        m = calloc(1, sizeof(*m));
        if (!m) return DF_APP_ERROR;
        strcpy(m->title, title);
        w->menus[w->nmenus++] = m;
    }
    m = w->menus[i];
    if (m->nitems >= UI_MAX_ITEMS) return DF_APP_ERROR;
    key = ctrl_key ? (int)(ctrl_key - 'A') + GrKey_Control_A : 0;
    menu_add_item(m, label, key, (char)ctrl_key, !enabled,
                  CMD_APP_ACTION_BASE + (int)command);
    return DF_APP_OK;
}

static int
paint_rect(DfAppPaint paint, const DfAppRect *rect, UiBox *box)
{
    int x, y, w, h;

    if (!g_paint_window || g_paint != paint || !rect) return 0;
    ui_window_content_rect(&ui_get()->windows[g_paint_window->slot], &x, &y, &w, &h);
    if (rect->x < 0 || rect->y < 0 || rect->w <= 0 || rect->h <= 0 || rect->x > w
        || rect->w > w - rect->x || rect->y > h || rect->h > h - rect->y) {
        return 0;
    }
    box->x = x + rect->x;
    box->y = y + rect->y;
    box->w = rect->w;
    box->h = rect->h;
    return 1;
}

static void
host_draw_button(DfAppPaint paint, const DfAppRect *rect, const char *text,
                 int32_t pressed, int32_t focused)
{
    UiBox box;

    if (text && paint_rect(paint, rect, &box)) {
        ui_draw_button(box.x, box.y, box.w, box.h, text, pressed, focused);
    }
}

static void
host_draw_readout(DfAppPaint paint, const DfAppRect *rect, const char *text,
                  int32_t selected, int32_t focused)
{
    UiTextField field;
    UiBox box;

    if (!text || !paint_rect(paint, rect, &box)) return;
    memset(&field, 0, sizeof(field));
    field.caret = (int)strlen(text);
    field.sel_a = selected ? 0 : field.caret;
    field.sel_b = field.caret;
    field.focused = focused;
    ui_field_draw(box.x, box.y, box.w, box.h, text, &field);
}

static int32_t
host_clip_get(DfAppHandle app, char *out, uint32_t n)
{
    return g_call && app == g_call->id && out && n <= INT_MAX
               ? plat_clip_get(out, (int)n)
               : DF_APP_ERROR;
}

static void
host_clip_put(DfAppHandle app, const char *text, uint32_t n)
{
    if (g_call && app == g_call->id && text && n <= INT_MAX) {
        plat_clip_put(text, (int)n);
    }
}

static void
host_beep(DfAppHandle app)
{
    if (g_call && app == g_call->id) {
        plat_beep();
    }
}

static int32_t
arm_work(AppInstance *app, uint32_t token, uint32_t delay, uint32_t contexts)
{
    AppWork *work;
    int i, free_slot;

    free_slot = -1;
    for (i = 0; i < APP_WORK_MAX; i++) {
        work = &app->work[i];
        if (!work->contexts) {
            if (free_slot < 0) {
                free_slot = i;
            }
        } else if (work->token == token) {
            free_slot = i;
            break;
        }
    }
    if (free_slot < 0) return DF_APP_ERROR;
    work = &app->work[free_slot];
    work->token = token;
    work->contexts = contexts;
    work->due = (uint32_t)GrMsecTime() + delay;
    work->ready = g_pass + 1;
    return DF_APP_OK;
}

static int32_t
host_schedule(DfAppHandle app, uint32_t token, uint32_t delay, uint32_t contexts)
{
    if (!g_call || app != g_call->id || !g_call->windows || g_shutdown || !contexts
        || (contexts & ~7u) || delay > INT32_MAX) {
        return DF_APP_ERROR;
    }
    return arm_work(g_call, token, delay, contexts);
}

static void
host_cancel(DfAppHandle app, uint32_t token)
{
    int i;

    if (!g_call || app != g_call->id) {
        return;
    }
    for (i = 0; i < APP_WORK_MAX; i++) {
        if (g_call->work[i].token == token) {
            g_call->work[i].contexts = 0;
        }
    }
}

static uint32_t
host_resource_open(DfAppHandle app, const char *name)
{
    int i;

    if (!g_call || app != g_call->id) {
        return 0;
    }
    for (i = 0; i < 8; i++) {
        if (!g_call->storage.resources[i]) {
            g_call->storage.resources[i] = app_resource_open(g_call->entry.id, name);
            return g_call->storage.resources[i] ? (uint32_t)(i + 1) : 0;
        }
    }
    return 0;
}

static int32_t
host_resource_read(DfAppHandle app, uint32_t file, void *out, uint32_t n)
{
    FILE *fp;
    size_t read;

    if (!g_call || app != g_call->id || file < 1 || file > 8 || !out || n > INT_MAX) {
        return DF_APP_ERROR;
    }
    fp = g_call->storage.resources[file - 1];
    if (!fp) return DF_APP_ERROR;
    read = fread(out, 1, n, fp);
    return ferror(fp) ? DF_APP_ERROR : (int32_t)read;
}

static void
host_resource_close(DfAppHandle app, uint32_t file)
{
    if (g_call && app == g_call->id && file >= 1 && file <= 8
        && g_call->storage.resources[file - 1]) {
        fclose(g_call->storage.resources[file - 1]);
        g_call->storage.resources[file - 1] = NULL;
    }
}

static int32_t
host_settings_get(DfAppHandle app, const char *key, char *out, uint32_t n)
{
    return g_call && app == g_call->id
               ? app_storage_get(&g_call->storage, g_call->entry.id, key, out, n)
               : DF_APP_ERROR;
}

static int32_t
host_settings_set(DfAppHandle app, const char *key, const char *value)
{
    if (!value) return DF_APP_ERROR;
    return g_call && app == g_call->id
               ? app_storage_set(&g_call->storage, g_call->entry.id, key, value)
               : DF_APP_ERROR;
}

static int32_t
host_settings_remove(DfAppHandle app, const char *key)
{
    return g_call && app == g_call->id
               ? app_storage_set(&g_call->storage, g_call->entry.id, key, NULL)
               : DF_APP_ERROR;
}

static int32_t
host_settings_commit(DfAppHandle app)
{
    return g_call && app == g_call->id
               ? app_storage_commit(&g_call->storage, g_call->entry.id)
               : DF_APP_ERROR;
}

static int32_t
host_document_info(DfAppHandle app, DfAppDocument doc, DfAppDocumentInfo *info)
{
    int err;

    if (!g_call || app != g_call->id || info == NULL) {
        return DF_APP_ERROR;
    }
    err = finder_document_info(doc, info);
    return err == 0 ? DF_APP_OK : DF_APP_ERROR;
}

static int32_t
host_session_enable(DfAppHandle app)
{
    if (!g_call || g_call->id != app || g_call->windows || !g_closing) {
        return DF_APP_ERROR;
    }
    g_call->sdk_session = 1;
    return DF_APP_OK;
}

static int32_t
host_window_set_session(DfAppHandle app, DfAppWindow window, DfAppDocument doc,
                        const char *state)
{
    AppWindow *w;
    DfAppDocumentInfo info;
    size_t n;

    w = window_by_id(app, window);
    if (!w || !w->app->sdk_session || w->bound) return DF_APP_ERROR;
    if (!state) {
        free(w->session);
        w->session = NULL;
        return DF_APP_OK;
    }
    for (n = 0; state[n]; n++) {
        if (n == DF_APP_SESSION_STATE_MAX || state[n] < ' ' || state[n] > '~') {
            return DF_APP_ERROR;
        }
    }
    if (!n || (!doc && !w->session)) return DF_APP_ERROR;
    if (doc) {
        info.size = sizeof(info);
        if (host_document_info(app, doc, &info) != DF_APP_OK
            || info.source != DF_APP_SOURCE_LOCAL || strpbrk(info.location, "\r\n\t")) {
            return DF_APP_ERROR;
        }
    }
    if (!w->session) {
        w->session = malloc(sizeof(*w->session));
        if (!w->session) return DF_APP_ERROR;
    }
    if (doc) strcpy(w->session->path, info.location);
    memcpy(w->session->state, state, n + 1);
    return DF_APP_OK;
}

static int32_t
host_document_retain(DfAppHandle app, DfAppDocument doc)
{
    if (!g_call || app != g_call->id) {
        return DF_APP_ERROR;
    }
    return finder_document_retain_app(doc, (uint32_t)app, g_doc_cookie) == 0
               ? DF_APP_OK
               : DF_APP_ERROR;
}

static int32_t
host_document_release(DfAppHandle app, DfAppDocument doc)
{
    if (!g_call || app != g_call->id) {
        return DF_APP_ERROR;
    }
    return finder_document_release_during(doc, g_doc_cookie) == 0 ? DF_APP_OK
                                                                  : DF_APP_ERROR;
}

static uint32_t
host_document_open_read(DfAppHandle app, DfAppDocument doc)
{
    uint32_t reader;

    if (!g_call || app != g_call->id) {
        return 0;
    }
    reader = finder_document_open_read(doc);
    if (reader != 0) {
        finder_document_tag_reader(reader, (uint32_t)app, g_doc_cookie);
    }
    return reader;
}

static int32_t
host_document_read(DfAppHandle app, uint32_t reader, void *buf, uint32_t n)
{
    if (!g_call || app != g_call->id) {
        return DF_APP_ERROR;
    }
    return finder_document_read(reader, buf, n);
}

static int32_t
host_document_seek(DfAppHandle app, uint32_t reader, int32_t offset, int32_t whence)
{
    if (!g_call || app != g_call->id) {
        return DF_APP_ERROR;
    }
    return finder_document_seek(reader, offset, (int)whence);
}

static void
host_document_close(DfAppHandle app, uint32_t reader)
{
    if (!g_call || app != g_call->id) {
        return;
    }
    finder_document_close(reader);
}

static int32_t
host_subscribe(DfAppHandle app, uint32_t groups)
{
    if (!g_call || app != g_call->id) {
        return DF_APP_ERROR;
    }
    if (groups & ~(uint32_t)DF_APP_EVENT_GROUP_DISPLAY) return DF_APP_ERROR;
    g_call->event_groups = groups;
    return DF_APP_OK;
}

static int32_t
host_display_info(DfAppHandle app, DfAppDisplayInfo *info)
{
    uint32_t n;

    if (!g_call || app != g_call->id || info == NULL || !g_display_ready) {
        return DF_APP_ERROR;
    }
    n = info->size;
    if (n < sizeof(g_display)) return DF_APP_ERROR;
    memcpy(info, &g_display, sizeof(g_display));
    return DF_APP_OK;
}

static uint32_t
host_save_begin(DfAppHandle app, DfAppWindow window, DfAppDocument doc, uint32_t mode)
{
    (void)window;
    if (!g_call || app != g_call->id) {
        return 0;
    }
    return finder_save_begin(doc, mode);
}

static int32_t
host_save_write(DfAppHandle app, uint32_t save, const void *buf, uint32_t n)
{
    if (!g_call || app != g_call->id) {
        return DF_APP_ERROR;
    }
    return finder_save_write(save, buf, n);
}

static uint32_t
host_save_commit(DfAppHandle app, uint32_t save)
{
    if (!g_call || app != g_call->id) {
        return 0;
    }
    return finder_save_commit(save);
}

static void
host_save_abort(DfAppHandle app, uint32_t save)
{
    if (!g_call || app != g_call->id) {
        return;
    }
    finder_save_abort(save);
}

static int
dispatch_instance(AppInstance *app, uint32_t kind, const void *payload, uint32_t bytes)
{
    DfAppEvent ev;
    AppInstance *previous;
    int result;

    if (app == NULL || app->api == NULL || app->api->event == NULL) {
        return DF_APP_ERROR;
    }
    if (g_call == app) {
        return DF_APP_ERROR;
    }
    previous = g_call;
    ev.size = sizeof(ev);
    ev.kind = kind;
    ev.window = 0;
    ev.payload_size = bytes;
    ev.payload = payload;
    g_call = app;
    result = app->api->event(app->state, &ev);
    g_call = previous;
    return result;
}

static int
sdk_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    SdkAct *slot;
    DfAppActivityEvent ev;
    int result;

    slot = ctx;
    if (slot == NULL || !slot->used || slot->app == NULL) {
        return DF_APP_ERROR;
    }
    ev.size = sizeof(ev);
    ev.activity = activity;
    ev.token = token;
    ev.reason = reason;
    result = dispatch_instance(slot->app, DF_APP_EVENT_ACTIVITY_HOLD, &ev, sizeof(ev));
    return result == DF_APP_HANDLED ? DF_APP_HANDLED : DF_APP_ERROR;
}

static void
sdk_release(void *ctx, uint32_t activity, uint32_t token)
{
    SdkAct *slot;
    DfAppActivityEvent ev;

    slot = ctx;
    if (slot == NULL || !slot->used || slot->app == NULL) {
        return;
    }
    ev.size = sizeof(ev);
    ev.activity = activity;
    ev.token = token;
    ev.reason = 0;
    (void)dispatch_instance(slot->app, DF_APP_EVENT_ACTIVITY_RELEASE, &ev, sizeof(ev));
}

static uint32_t
host_activity_register(DfAppHandle app, const DfAppActivityDesc *desc)
{
    int i, slot;
    uint32_t id;

    if (g_call == NULL || app != g_call->id || desc == NULL
        || desc->size < sizeof(*desc)) {
        return 0;
    }
    slot = -1;
    for (i = 0; i < SDK_ACT_MAX; i++) {
        if (!g_sdk_act[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        return 0;
    }
    g_sdk_act[slot].used = 1;
    g_sdk_act[slot].app = g_call;
    g_sdk_act[slot].activity = 0;
    id = app_activity_listen(desc->activity_class, desc->device, sdk_hold, sdk_release,
                             &g_sdk_act[slot]);
    if (id == 0) {
        g_sdk_act[slot].used = 0;
        g_sdk_act[slot].app = NULL;
        return 0;
    }
    g_sdk_act[slot].activity = id;
    return id;
}

static void
host_activity_unregister(DfAppHandle app, DfAppActivity activity)
{
    int i;

    if (g_call == NULL || app != g_call->id || activity == 0) {
        return;
    }
    for (i = 0; i < SDK_ACT_MAX; i++) {
        if (g_sdk_act[i].used && g_sdk_act[i].app == g_call
            && g_sdk_act[i].activity == activity) {
            app_activity_silence(activity);
            g_sdk_act[i].used = 0;
            g_sdk_act[i].app = NULL;
            g_sdk_act[i].activity = 0;
            return;
        }
    }
}

static int32_t
host_dialog_request(DfAppHandle app, const DfAppDialogRequest *req)
{
    if (!req || !req->window || !window_by_id(app, req->window)) return DF_APP_ERROR;
    return app_dialog_submit(app, req) == 0 ? DF_APP_OK : DF_APP_ERROR;
}

static int
open_host_dialog(const DfAppDialogRequest *req, DfAppDialogEvent *event)
{
    int rc;

    if (req->kind == DF_APP_DIALOG_ALERT) {
        ui_alert(req->text);
        event->result = 1;
        return 0;
    }
    if (req->kind == DF_APP_DIALOG_CONFIRM) {
        rc = ui_confirm(req->text, req->cancel[0] != '\0' ? req->cancel : "Cancel",
                        req->accept[0] != '\0' ? req->accept : "OK");
        event->result = rc;
        return 0;
    }
    if (req->kind == DF_APP_DIALOG_OPEN
        && fileui_pick_file(event->path, sizeof(event->path))) {
        event->document = finder_document_open(event->path);
        if (event->document == 0) {
            event->path[0] = '\0';
            event->result = DF_APP_ERROR;
        } else {
            event->result = 1;
        }
    }
    return 0;
}

static void
flush_dialogs(void)
{
    DfAppDialogEvent event;
    AppWindow *win;
    uint32_t app_id, window;
    int i;

    if (g_call != NULL || g_ticking || g_dialog_open) {
        return;
    }
    g_dialog_open = 1;
    while (app_dialog_flush(open_host_dialog, &app_id, &window, &event)) {
        win = NULL;
        for (i = 0; i < UI_MAX_WINDOWS; i++) {
            if (g_slots[i] != NULL && g_slots[i]->id == window
                && g_slots[i]->app != NULL && g_slots[i]->app->id == app_id) {
                win = g_slots[i];
                break;
            }
        }
        (void)dispatch(win, DF_APP_EVENT_DIALOG, &event, sizeof(event));
        if (event.document != 0) {
            finder_document_release(event.document);
        }
    }
    g_dialog_open = 0;
}

static void
sdk_drop_app(AppInstance *app)
{
    int i;

    for (i = 0; i < SDK_ACT_MAX; i++) {
        if (g_sdk_act[i].used && g_sdk_act[i].app == app) {
            app_activity_silence(g_sdk_act[i].activity);
            g_sdk_act[i].used = 0;
            g_sdk_act[i].app = NULL;
            g_sdk_act[i].activity = 0;
        }
    }
}

static DfAppHandle audio_owner;
static const SndClip *opl_clip;

static int
audio_caller(DfAppHandle app)
{
    int i;

    if (!app) return 0;
    if (g_call) return g_call->id == app;
    /* Native input and activity callbacks run outside SDK dispatch. */
    for (i = 0; i < UI_MAX_WINDOWS; ++i) {
        if (g_slots[i] && g_slots[i]->bound && g_slots[i]->app->id == app) return 1;
    }
    return 0;
}

static int
owns_pcm(DfAppHandle app)
{
    return app == audio_owner && !opl_clip && audio_caller(app);
}

long
app_module_audio_position_ms(DfAppHandle app)
{
    return owns_pcm(app) ? plat_audio_position_ms() : -1;
}

static void
audio_release(DfAppHandle app, int silence)
{
    if (!app || audio_owner != app) return;
    if (opl_clip) {
        plat_opl_notes_off();
        opl_clip = NULL;
    } else if (silence) {
        plat_audio_silence();
    } else {
        plat_audio_close();
    }
    audio_owner = 0;
}

int
app_module_open_opl(DfAppHandle app, const SndClip *clip)
{
    if (!audio_caller(app) || !clip || !clip->direct_opl) return DF_APP_ERROR;
    if (audio_owner) return DF_APP_AUDIO_BUSY;
    if (!plat_opl_present()) return PLAT_AUDIO_NOCARD;
    audio_owner = app;
    opl_clip = clip;
    return PLAT_AUDIO_OK;
}

int
app_module_owns_opl(const SndClip *clip)
{
    return clip && clip == opl_clip;
}

static int32_t
host_audio_open(DfAppHandle app, int32_t rate, int32_t channels, int32_t bits,
                int32_t frames, int32_t *got)
{
    int n, rc;

    if (!got) return DF_APP_ERROR;
    *got = 0;
    if (!audio_caller(app)) return DF_APP_ERROR;
    if (audio_owner) return DF_APP_AUDIO_BUSY;
    n = 0;
    rc = plat_audio_open((int)rate, (int)channels, (int)bits, (int)frames, &n);
    if (rc == PLAT_AUDIO_OK) {
        audio_owner = app;
        *got = n;
    }
    return rc;
}

static void
host_audio_close(DfAppHandle app)
{
    if (audio_caller(app)) {
        audio_release(app, FINDER_FALSE);
    }
}

static int32_t
host_audio_ready(DfAppHandle app)
{
    return owns_pcm(app) ? plat_audio_ready() : 0;
}

static int32_t
host_audio_write(DfAppHandle app, const void *pcm, int32_t bytes)
{
    return owns_pcm(app) ? plat_audio_write(pcm, (int)bytes) : DF_APP_ERROR;
}

static int32_t
host_audio_drain(DfAppHandle app)
{
    return owns_pcm(app) ? plat_audio_drain() : DF_APP_ERROR;
}

static void
host_audio_silence(DfAppHandle app)
{
    if (audio_caller(app)) {
        audio_release(app, FINDER_TRUE);
    }
}

static void
host_audio_pause(DfAppHandle app)
{
    if (owns_pcm(app)) {
        plat_audio_pause();
    }
}

static void
host_audio_resume(DfAppHandle app)
{
    if (owns_pcm(app)) {
        plat_audio_resume();
    }
}

static int32_t
host_disc_tracks(DfAppHandle app, int32_t letter, DfAppDiscToc *out)
{
    static FsCdTrack audio[PLAT_CD_MAX];
    int n, i, rc;

    (void)app;
    if (out == NULL || out->size < sizeof(*out)) {
        return EINVAL;
    }
    n = 0;
    rc = fs_cd_audio((int)letter, audio, PLAT_CD_MAX, &n);
    if (rc != 0) {
        return rc;
    }
    if (n > DF_APP_DISC_MAX) {
        n = DF_APP_DISC_MAX;
    }
    out->count = n;
    for (i = 0; i < n; i++) {
        out->track[i].number = audio[i].number;
        out->track[i].start_frame = (uint32_t)audio[i].start_frame;
        out->track[i].frames = (uint32_t)audio[i].frames;
    }
    return 0;
}

static int32_t
host_disc_play(DfAppHandle app, int32_t letter, uint32_t start_frame, uint32_t nframes)
{
    (void)app;
    return plat_cd_play((int)letter, start_frame, nframes);
}

static int32_t
host_disc_stop(DfAppHandle app, int32_t letter)
{
    (void)app;
    return plat_cd_stop((int)letter);
}

static int32_t
host_disc_resume(DfAppHandle app, int32_t letter)
{
    (void)app;
    return plat_cd_resume((int)letter);
}

static int32_t
host_disc_position(DfAppHandle app, int32_t letter, uint32_t *frame, int32_t *playing,
                   int32_t *paused)
{
    unsigned long got;
    int play, pause, rc;

    (void)app;
    got = 0;
    play = 0;
    pause = 0;
    rc = plat_cd_position((int)letter, &got, &play, &pause);
    if (frame != NULL) {
        *frame = (uint32_t)got;
    }
    if (playing != NULL) {
        *playing = play;
    }
    if (paused != NULL) {
        *paused = pause;
    }
    return rc;
}

static void
host_disc_keep_playing(DfAppHandle app, int32_t letter)
{
    (void)app;
    plat_cd_keep_playing((int)letter);
}

static int
paint_point(DfAppPaint paint, int32_t x, int32_t y, int *sx, int *sy)
{
    int cx, cy, cw, ch;

    if (!g_paint_window || g_paint != paint || x < 0 || y < 0) return 0;
    ui_window_content_rect(&ui_get()->windows[g_paint_window->slot], &cx, &cy, &cw,
                           &ch);
    if (x >= cw || y >= ch) return 0;
    *sx = cx + (int)x;
    *sy = cy + (int)y;
    return 1;
}

static void
host_draw_line(DfAppPaint paint, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    int ax, ay, bx, by;

    if (paint_point(paint, x1, y1, &ax, &ay) && paint_point(paint, x2, y2, &bx, &by)) {
        GrLine(ax, ay, bx, by, GrBlack());
    }
}

static void
host_draw_text(DfAppPaint paint, int32_t x, int32_t y, const char *text, uint32_t font)
{
    int sx, sy;

    if (text == NULL || !paint_point(paint, x, y, &sx, &sy)) return;
    ui_text_font(font == DF_APP_FONT_SMALL ? &GrFont_PC8x8 : &GrFont_PC8x14, sx, sy,
                 text, GrBlack(), GrWhite());
}

static void
host_draw_slider(DfAppPaint paint, int32_t x, int32_t y, int32_t length,
                 int32_t vertical, int32_t value, int32_t maximum)
{
    DfAppRect rect;
    UiBox box;

    if (length < 1 || value < 0 || maximum < 0) return;
    rect.x = x;
    rect.y = y;
    rect.w = vertical ? 20 : length;
    rect.h = vertical ? length : 20;
    if (paint_rect(paint, &rect, &box)) {
        ui_draw_slider(box.x, box.y, (int)length, vertical ? 1 : 0,
                       (unsigned long)value, (unsigned long)maximum);
    }
}

static void
host_draw_checkbox(DfAppPaint paint, int32_t x, int32_t y, int32_t size, int32_t on,
                   int32_t pressed)
{
    DfAppRect rect;
    UiBox box;

    rect.x = x;
    rect.y = y;
    rect.w = size;
    rect.h = size;
    if (paint_rect(paint, &rect, &box)) {
        ui_draw_checkbox(box.x, box.y, (int)size, on ? 1 : 0, pressed ? 1 : 0);
    }
}

static void
host_draw_focus(DfAppPaint paint, int32_t x, int32_t y, int32_t w, int32_t h,
                int32_t outset)
{
    DfAppRect rect;
    UiBox box;

    if (w < 1 || h < 1 || outset < 0) return;
    rect.x = x - outset;
    rect.y = y - outset;
    rect.w = w + 2 * outset;
    rect.h = h + 2 * outset;
    if (rect.x < 0 || rect.y < 0) return;
    if (paint_rect(paint, &rect, &box)) {
        ui_draw_focus_outline(box.x + (int)outset, box.y + (int)outset, (int)w, (int)h,
                              (int)outset);
    }
}

static int32_t
host_slider_value(int32_t position, int32_t length, int32_t maximum, int32_t snap)
{
    if (length < 0 || maximum < 0) return 0;
    return (int32_t)ui_slider_value_at((int)position, (int)length,
                                       (unsigned long)maximum, snap ? 1 : 0);
}

static int32_t
host_mixer_get(DfAppHandle app, int32_t row, int32_t *level, int32_t *mute)
{
    int got_level, got_mute;

    if (!g_call || app != g_call->id || level == NULL || mute == NULL) {
        return DF_APP_ERROR;
    }
    if (mixer_levels_get((int)row, &got_level, &got_mute) != 0) return DF_APP_ERROR;
    *level = got_level;
    *mute = got_mute;
    return DF_APP_OK;
}

static int32_t
host_mixer_set(DfAppHandle app, int32_t row, int32_t level, int32_t mute)
{
    if (!g_call || app != g_call->id) {
        return DF_APP_ERROR;
    }
    return mixer_levels_set((int)row, (int)level, (int)mute) == 0 ? DF_APP_OK
                                                                  : DF_APP_ERROR;
}

static int32_t
host_levels_commit(DfAppHandle app)
{
    if (!g_call || app != g_call->id) {
        return DF_APP_ERROR;
    }
    return mixer_levels_commit("close") == 0 ? DF_APP_OK : DF_APP_ERROR;
}

static void
host_log_line(DfAppHandle app, const char *line)
{
    if (!g_call || app != g_call->id || line == NULL) return;
    plat_log("%s", line);
}

static void
host_levels_begin(DfAppHandle app)
{
    if (g_call && app == g_call->id) mixer_alert_reset();
}

static const DfAppHostApiV1 host_api = {sizeof(DfAppHostApiV1),
                                        DF_APP_ABI_MINOR,
                                        host_window_create,
                                        host_window_raise,
                                        host_window_close,
                                        host_window_invalidate,
                                        host_window_focus,
                                        host_window_track,
                                        host_menu_item,
                                        host_draw_button,
                                        host_draw_readout,
                                        host_clip_get,
                                        host_clip_put,
                                        host_beep,
                                        host_schedule,
                                        host_cancel,
                                        host_resource_open,
                                        host_resource_read,
                                        host_resource_close,
                                        host_settings_get,
                                        host_settings_set,
                                        host_settings_remove,
                                        host_settings_commit,
                                        host_document_info,
                                        host_document_retain,
                                        host_document_release,
                                        host_document_open_read,
                                        host_document_read,
                                        host_document_seek,
                                        host_document_close,
                                        host_subscribe,
                                        host_display_info,
                                        host_save_begin,
                                        host_save_write,
                                        host_save_commit,
                                        host_save_abort,
                                        host_activity_register,
                                        host_activity_unregister,
                                        host_dialog_request,
                                        host_audio_open,
                                        host_audio_close,
                                        host_audio_ready,
                                        host_audio_write,
                                        host_audio_drain,
                                        host_audio_silence,
                                        host_audio_pause,
                                        host_audio_resume,
                                        host_disc_tracks,
                                        host_disc_play,
                                        host_disc_stop,
                                        host_disc_resume,
                                        host_disc_position,
                                        host_disc_keep_playing,
                                        host_draw_line,
                                        host_draw_text,
                                        host_draw_slider,
                                        host_draw_checkbox,
                                        host_draw_focus,
                                        host_slider_value,
                                        host_mixer_get,
                                        host_mixer_set,
                                        host_levels_commit,
                                        host_log_line,
                                        host_window_use_finder_menu,
                                        host_window_set_help_topic,
                                        host_levels_begin,
                                        host_session_enable,
                                        host_window_set_session};

static int
valid_api(AppInstance *app)
{
    const DfAppApiV1 *api;

    api = app->api;
    if (!api || api->size < sizeof(*api) || api->abi_major != DF_APP_ABI_MAJOR
        || api->min_host_minor > DF_APP_ABI_MINOR || !api->init || !api->open
        || !api->shutdown) {
        return 0;
    }
#ifdef __DJGPP__
    if (app->image == NULL) return 1;
    if (!dxe_contains(app->image, api, api->size)) return 0;
#define VALID_CALLBACK(member) (!api->member || dxe_contains(app->image, (const void *)api->member, 1))
    return VALID_CALLBACK(init) && VALID_CALLBACK(open) && VALID_CALLBACK(event)
           && VALID_CALLBACK(draw) && VALID_CALLBACK(loop) && VALID_CALLBACK(can_close)
           && VALID_CALLBACK(closed) && VALID_CALLBACK(shutdown);
#undef VALID_CALLBACK
#else
    return 1;
#endif
}

static void
release_instance(AppInstance *app)
{
    /* An app may register activities before init returns successfully. */
    audio_release(app->id, FINDER_FALSE);
    sdk_drop_app(app);
    app_storage_dispose(&app->storage);
#ifdef __DJGPP__
    if (app->image) {
        unsigned long started;
        unsigned long long bytes;

        started = plat_msec();
        bytes = plat_block_direct_bytes();
        dxe_close(app->image);
        plat_log_step(started, "App %s unload: %lu direct bytes released",
                      app->entry.id,
                      (unsigned long)(bytes - plat_block_direct_bytes()));
    }
#endif
    plat_mem_release_heap(app->id);
    free(app);
}

static int
load_provider(AppInstance *app)
{
#ifdef __DJGPP__
    char relative[40], path[PLAT_PATH_N];
    int result;
#endif

#ifndef __DJGPP__
    if (strcasecmp(app->entry.id, "PICTURE.APP") == 0) {
        app->image = NULL;
        app->api = &picture_app_v1;
        return valid_api(app) ? DXE_OK : DXE_BAD;
    }
    if (strcasecmp(app->entry.id, "VIEWER.APP") == 0) {
        app->api = &viewer_app_v1;
        return valid_api(app) ? DXE_OK : DXE_BAD;
    }
    if (strcasecmp(app->entry.id, "KYUSHIKI.APP") == 0) {
        app->api = &kyushiki_app_v1;
        return valid_api(app) ? DXE_OK : DXE_BAD;
    }
    if (strcasecmp(app->entry.id, "EDITOR.APP") == 0) {
        app->image = NULL;
        app->api = &editor_app_v1;
        return valid_api(app) ? DXE_OK : DXE_BAD;
    }
    if (strcasecmp(app->entry.id, "VIDEO.APP") == 0) {
        app->image = NULL;
        app->api = &video_app_v1;
        return valid_api(app) ? DXE_OK : DXE_BAD;
    }
    if (strcasecmp(app->entry.id, "SOUND.APP") == 0) {
        app->image = NULL;
        app->api = &sound_app_v1;
        return valid_api(app) ? DXE_OK : DXE_BAD;
    }
    if (strcasecmp(app->entry.id, "CDPLAYER.APP") == 0) {
        app->image = NULL;
        app->api = &cd_app_v1;
        return valid_api(app) ? DXE_OK : DXE_BAD;
    }
#endif
#ifdef __DJGPP__
    snprintf(relative, sizeof(relative), "APPS/%s/MAIN.APP", app->entry.id);
    if (plat_sibling_path(relative, path, sizeof(path)) != 0) return DXE_BAD;
    if (app->entry.native_abi != 0 && app->entry.native_abi != APP_NATIVE_ABI) {
        return DXE_BAD;
    }
    result = dxe_open_app(path, app->entry.native_abi ? native_import : app_import,
                          &app->image);
    if (result != DXE_OK) return result;
    app->api = dxe_sym_sized(app->image, "_finder_app_v1", sizeof(DfAppApiV1));
#else
    if (strcasecmp(app->entry.id, "MIXER.APP") == 0) {
        app->image = NULL;
        app->api = &mixer_app_v1;
    } else if (strcasecmp(app->entry.id, "CALC.APP") == 0) {
        app->api = &finder_app_v1;
    } else {
        return DXE_BAD;
    }
#endif
    return valid_api(app) ? DXE_OK : DXE_BAD;
}

static AppInstance *
find_app(const char *id)
{
    AppInstance *app;

    if (id == NULL) return NULL;
    for (app = g_apps; app != NULL; app = app->next) {
        if (strcasecmp(app->entry.id, id) == 0) return app;
    }
    return NULL;
}

int
app_module_loaded(const char *id)
{
    return find_app(id) != NULL;
}

int
app_module_set_native_interface(const char *name, const void *interface, size_t size)
{
#ifdef __DJGPP__
    size_t offset, length;
    void (*callback)(void);
#endif

    if (!g_call || g_call->windows || g_call->native_interface || !name
        || !interface || !size) {
        return -1;
    }
#ifdef __DJGPP__
    /* Native interfaces are arrays of required function pointers in typed
     * structs. DJGPP uses the same flat pointer representation for each. */
    if (g_call->entry.native_abi != APP_NATIVE_ABI || size % sizeof(callback)
        || !dxe_contains(g_call->image, interface, size)) {
        return -1;
    }
    for (length = 0; length < 64; length++) {
        if (!dxe_contains(g_call->image, name + length, 1)) return -1;
        if (!name[length]) break;
    }
    if (!length || length == 64) return -1;
    for (offset = 0; offset < size; offset += sizeof(callback)) {
        memcpy(&callback, (const char *)interface + offset, sizeof(callback));
        if (!dxe_contains(g_call->image, (const void *)callback, 1)) return -1;
    }
#endif
    g_call->native_name = name;
    g_call->native_interface = interface;
    g_call->native_size = size;
    return 0;
}

const void *
app_module_native_interface(const char *id, const char *name, size_t size)
{
    AppInstance *app = find_app(id);

    if (!app || !app->native_interface || app->native_size != size
        || strcmp(app->native_name, name) != 0) {
        return NULL;
    }
    return app->native_interface;
}

static void
queue_display(const DfAppDisplayInfo *info, uint32_t kind, int32_t outcome)
{
    if (g_pending_n >= 2) {
        g_pending_info[0] = g_pending_info[1];
        g_pending_kind[0] = g_pending_kind[1];
        g_pending_outcome[0] = g_pending_outcome[1];
        g_pending_n = 1;
    }
    g_pending_info[g_pending_n] = *info;
    g_pending_kind[g_pending_n] = kind;
    g_pending_outcome[g_pending_n] = outcome;
    g_pending_n++;
}

static void
deliver_display(const DfAppDisplayInfo *info, uint32_t kind, int32_t outcome)
{
    AppInstance *app;
    DfAppDisplayEvent payload;
    DfAppEvent ev;
    const char *which;

    g_display = *info;
    g_display.size = sizeof(g_display);
    g_display_ready = 1;
    which = kind == DF_APP_EVENT_DISPLAY_WILL_CHANGE ? "will change" : "did change";
    for (app = g_apps; app != NULL; app = app->next) {
        if (app->windows == 0 || app->api->event == NULL) continue;
        if ((app->event_groups & DF_APP_EVENT_GROUP_DISPLAY) == 0) continue;
        memset(&payload, 0, sizeof(payload));
        payload.size = sizeof(payload);
        payload.outcome = outcome;
        payload.info = *info;
        memset(&ev, 0, sizeof(ev));
        ev.size = sizeof(ev);
        ev.kind = kind;
        ev.window = 0;
        ev.payload_size = sizeof(payload);
        ev.payload = &payload;
        g_call = app;
        (void)app->api->event(app->state, &ev);
        g_call = NULL;
        plat_log("display notice %s generation %u outcome %d", which, info->generation,
                 (int)outcome);
    }
}

static void
flush_display(void)
{
    DfAppDisplayInfo info;
    uint32_t kind;
    int32_t outcome;

    if (g_call != NULL || g_ticking || g_flushing) return;
    g_flushing = 1;
    while (g_pending_n > 0 && g_call == NULL && !g_ticking) {
        info = g_pending_info[0];
        kind = g_pending_kind[0];
        outcome = g_pending_outcome[0];
        g_pending_n--;
        if (g_pending_n > 0) {
            g_pending_info[0] = g_pending_info[1];
            g_pending_kind[0] = g_pending_kind[1];
            g_pending_outcome[0] = g_pending_outcome[1];
        }
        deliver_display(&info, kind, outcome);
    }
    g_flushing = 0;
}

void
app_module_display(const DfAppDisplayInfo *info, uint32_t kind, int outcome)
{
    DfAppDisplayInfo copy;

    if (info == NULL || info->size < sizeof(*info)) return;
    copy = *info;
    copy.size = sizeof(copy);
    if (kind == 0) {
        g_display = copy;
        g_display_ready = 1;
        return;
    }
    if (g_call != NULL || g_ticking || g_flushing) {
        queue_display(&copy, kind, outcome);
        return;
    }
    deliver_display(&copy, kind, outcome);
    flush_display();
}

int
app_module_enter_linked(const char *id, const char *name)
{
    AppInstance *app;
    unsigned long started;
    int result;
    const char *error;

    if (id == NULL || name == NULL || id[0] == '\0' || g_shutdown || g_ticking) {
        return -1;
    }
    if (g_call != NULL) return strcasecmp(g_call->entry.id, id) == 0 ? 0 : -1;
    app = find_app(id);
    if (app != NULL) {
        g_call = app;
        return 1;
    }
    app = calloc(1, sizeof(*app));
    if (app == NULL) {
        ui_zoom_cancel();
        ui_error("There is not enough memory.");
        return -1;
    }
    if ((int)strlen(id) >= APP_ID_N
        || (int)strlen(name) >= (int)sizeof(app->entry.name)) {
        free(app);
        ui_zoom_cancel();
        ui_error("Cannot open this app. Check MANIFEST.INI and MAIN.APP.");
        return -1;
    }
    memcpy(app->entry.id, id, strlen(id) + 1);
    memcpy(app->entry.name, name, strlen(name) + 1);
#ifdef __DJGPP__
    result = app_catalog_entry(id, &app->entry);
    assoc_parse_abort();
    if (result != 0) {
        free(app);
        ui_zoom_cancel();
        ui_error("Cannot open this app. Check MANIFEST.INI and MAIN.APP.");
        return -1;
    }
#else
    /* Linked providers supply the same display names as their DOS manifests. */
    app->entry.show_label = 1;
#endif
    app->id = (DfAppHandle)app_module_new_owner();
    started = plat_msec();
    result = load_provider(app);
    if (result == DXE_OK) {
        g_call = app;
        g_closing = 1;
        result = app->api->init(&host_api, app->id, &app->state) == DF_APP_OK ? DXE_OK
                                                                              : DXE_BAD;
        g_closing = 0;
        if (result != DXE_OK) {
            g_call = NULL;
        }
    }
    error = result == DXE_MISSING ? "missing app image"
            : result == DXE_READ  ? "unreadable app image"
            : result == DXE_NOMEM ? "not enough memory"
            : result == DXE_BAD   ? "incompatible app image or initialization failed"
                                  : "ok";
    plat_log_step(started, "App %s load: error %d (%s)", id, result, error);
    if (result != DXE_OK) {
        release_instance(app);
        ui_zoom_cancel();
        ui_error(result == DXE_NOMEM ? "There is not enough memory." : error);
        return -1;
    }
    app->next = g_apps;
    g_apps = app;
    return 2;
}

void
app_module_leave_linked(int entered)
{
    if (entered > 0) {
        g_call = NULL;
        flush_display();
        flush_dialogs();
    }
}

int
app_module_set_bound_menus(const AppBoundMenus *menus)
{
    if (!g_call || g_call->windows || !menus || !menus->build || !menus->command) {
        return -1;
    }
#ifdef __DJGPP__
#define VALID_MENU(member)                                                            \
    (!menus->member || dxe_contains(g_call->image, (const void *)menus->member, 1))
    if (!VALID_MENU(build) || !VALID_MENU(sync) || !VALID_MENU(checked)
        || !VALID_MENU(shortcut) || !VALID_MENU(command)) {
        return -1;
    }
#undef VALID_MENU
#endif
    g_call->bound_menus = *menus;
    return 0;
}

int
app_module_set_bound_close(int (*confirm)(UiWindow *), void (*dispose)(UiWindow *))
{
    if (!g_call || g_call->windows || !dispose) return -1;
#ifdef __DJGPP__
    if ((confirm && !dxe_contains(g_call->image, (const void *)confirm, 1))
        || !dxe_contains(g_call->image, (const void *)dispose, 1)) {
        return -1;
    }
#endif
    g_call->bound_confirm_close = confirm;
    g_call->bound_dispose = dispose;
    return 0;
}

int
app_module_set_bound_hooks(const AppBoundHooks *hooks)
{
    if (!g_call || g_call->windows || !hooks) return -1;
#ifdef __DJGPP__
#define VALID_HOOK(member)                                                            \
    (!hooks->member || dxe_contains(g_call->image, (const void *)hooks->member, 1))
    if (!VALID_HOOK(prepare_frame) || !VALID_HOOK(idle) || !VALID_HOOK(inhibit_saver)) {
        return -1;
    }
#undef VALID_HOOK
#endif
    g_call->bound_hooks = *hooks;
    return 0;
}

int
app_module_set_bound_documents(const AppBoundDocuments *documents)
{
    if (!g_call || g_call->windows || !documents) return -1;
#ifdef __DJGPP__
#define VALID_DOCUMENT(member)                                                         \
    (!documents->member || dxe_contains(g_call->image, (const void *)documents->member, 1))
    if (!VALID_DOCUMENT(moved) || !VALID_DOCUMENT(capture)
        || !VALID_DOCUMENT(can_restore) || !VALID_DOCUMENT(restore)) {
        return -1;
    }
#undef VALID_DOCUMENT
#endif
    g_call->documents = *documents;
    return 0;
}

void
app_module_document_moved(const char *from, const char *to)
{
    AppInstance *previous = g_call;
    AppWindow *w;
    DfAppDocumentMove move;
    DfAppEvent event;
    char old_path[FS_PATH_N], new_path[FS_PATH_N];
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = g_slots[i];
        if (!w) continue;
        if (w->app->documents.moved) {
            g_call = w->app;
            g_call->documents.moved(&ui_get()->windows[i], from, to);
        } else if (w->session) {
            strcpy(old_path, w->session->path);
            fs_retarget_path(w->session->path, sizeof(w->session->path), from, to);
            if (w->app->api->event && strcmp(old_path, w->session->path) != 0) {
                strcpy(new_path, w->session->path);
                move.previous_path = old_path;
                move.path = new_path;
                event = (DfAppEvent){sizeof(event), DF_APP_EVENT_DOCUMENT_MOVED, w->id,
                                     sizeof(move), &move};
                g_call = w->app;
                g_call->api->event(g_call->state, &event);
            }
        }
    }
    g_call = previous;
}

int
app_module_capture_document(int slot, char *id, char *path, char *state)
{
    AppWindow *w;
    AppInstance *app;
    AppInstance *previous = g_call;
    int captured;

    if (slot < 0 || slot >= UI_MAX_WINDOWS || !(w = g_slots[slot])) return 0;
    app = w->app;
    if (w->session) {
        strcpy(path, w->session->path);
        strcpy(state, w->session->state);
        strcpy(id, app->entry.id);
        return 1;
    }
    if (!app->documents.capture) return 0;
    g_call = app;
    captured = app->documents.capture(&ui_get()->windows[slot], path, FS_PATH_N, state,
                                      APP_SESSION_STATE_N);
    g_call = previous;
    if (captured) strcpy(id, app->entry.id);
    return captured;
}

void
app_module_restore_document(int slot, const char *state)
{
    AppInstance *app = window_app(slot);
    AppInstance *previous = g_call;

    if (app && app->documents.restore) {
        g_call = app;
        app->documents.restore(&ui_get()->windows[slot], state);
        g_call = previous;
    }
}

int
app_module_parse_session_state(const char *state, unsigned *values, int count)
{
    char *end;
    unsigned long value;
    int i;

    if (!state || strncmp(state, "1 ", 2)) return 0;
    state += 2;
    for (i = 0; i < count; i++) {
        if (*state < '0' || *state > '9') return 0;
        errno = 0;
        value = strtoul(state, &end, 10);
        if (errno == ERANGE || value > UINT_MAX
            || *end != (i == count - 1 ? '\0' : ' ')) {
            return 0;
        }
        values[i] = (unsigned)value;
        state = end + 1;
    }
    return 1;
}

int
app_module_bind_window(int slot)
{
    AppWindow *win;

    if (!g_call || g_shutdown || slot < 0 || slot >= UI_MAX_WINDOWS
        || !ui_get()->windows[slot].in_use) {
        return -1;
    }
    win = g_slots[slot];
    if (win) return win->bound && win->app == g_call ? 0 : -1;
    win = calloc(1, sizeof(*win));
    if (!win) return -1;
    register_window(win, slot, 1);
    return 0;
}

DfAppWindow
app_module_window_id(int slot)
{
    if (slot < 0 || slot >= UI_MAX_WINDOWS || !g_slots[slot]) return 0;
    return g_slots[slot]->id;
}

int
app_module_schedule_id(const char *id, uint32_t token, uint32_t delay,
                       uint32_t contexts)
{
    AppInstance *app;

    if (g_shutdown || !contexts || (contexts & ~7u) || delay > INT32_MAX) return -1;
    app = find_app(id);
    if (app == NULL || app->windows == 0) return -1;
    return arm_work(app, token, delay, contexts) == DF_APP_OK ? 0 : -1;
}

void
app_module_cancel_id(const char *id, uint32_t token)
{
    AppInstance *app;
    int i;

    app = find_app(id);
    if (app == NULL) return;
    for (i = 0; i < APP_WORK_MAX; i++) {
        if (app->work[i].token == token) {
            app->work[i].contexts = 0;
        }
    }
}

static int
launch(const char *id, uint32_t reason, uint32_t document, const char *saved_path,
       const char *saved_state)
{
    AppInstance *app;
    FinderAppEntry entry;
    DfAppOpenRequest request;
    unsigned long started;
    uint32_t before, cookie;
    int result, i;
    const char *error;

    if (g_call || g_shutdown) return 0;
    request.size = sizeof(request);
    request.reason = reason;
    request.document = document;
    request.saved_state = NULL;
    started = plat_msec();
    result = app_catalog_entry(id, &entry);
    if (result != 0) {
        plat_log_step(started, "App bundle %s: error %d (%s)", id, result,
                      fs_err_text(result));
        ui_zoom_cancel();
        if (!saved_path)
            ui_error("Cannot open this app. Check MANIFEST.INI and MAIN.APP.");
        return 0;
    }
    for (app = g_apps; app && strcasecmp(app->entry.id, entry.id) != 0;
         app = app->next) {
    }
    if (!app) {
        app = calloc(1, sizeof(*app));
        if (!app) {
            ui_zoom_cancel();
            if (!saved_path) ui_error("There is not enough memory.");
            return 0;
        }
        app->entry = entry;
        app->id = (DfAppHandle)app_module_new_owner();
        result = load_provider(app);
        if (result == DXE_OK) {
            g_call = app;
            g_closing = 1;
            result = app->api->init(&host_api, app->id, &app->state) == DF_APP_OK
                         ? DXE_OK
                         : DXE_BAD;
            g_closing = 0;
            g_call = NULL;
        }
        error = result == DXE_MISSING ? "missing app image"
                : result == DXE_READ  ? "unreadable app image"
                : result == DXE_NOMEM ? "not enough memory"
                : result == DXE_BAD ? "incompatible app image or initialization failed"
                                    : "ok";
        plat_log_step(started, "App %s load: error %d (%s)", id, result, error);
        if (result != DXE_OK) {
            release_instance(app);
            ui_zoom_cancel();
            if (!saved_path) ui_error(error);
            return 0;
        }
        app->next = g_apps;
        g_apps = app;
    }
    if (saved_path) {
        g_call = app;
        result = app->sdk_session
                 || (app->documents.can_restore
                     && app->documents.can_restore(saved_path, saved_state));
        g_call = NULL;
        if (!result || !fs_exists(saved_path)) {
            plat_log_step(started, "App %s restore %s: skipped (%s)", id, saved_path,
                          result ? "path unavailable" : "state or source rejected");
            return 0;
        }
        request.document = finder_document_open(saved_path);
        if (!request.document) return 0;
        if (app->sdk_session) {
            request.reason = DF_APP_LAUNCH_RESTORE;
            request.saved_state = saved_state;
        }
    }
    before = g_id;
    g_doc_serial++;
    if (g_doc_serial == 0) {
        g_doc_serial = 1;
    }
    cookie = g_doc_serial;
    g_doc_cookie = cookie;
    g_call = app;
    result = app->api->open(app->state, &request);
    g_call = NULL;
    g_doc_cookie = 0;
    if (saved_path) finder_document_release(request.document);
    if (result != DF_APP_OK) {
        finder_document_fail_open(cookie);
        for (i = 0; i < UI_MAX_WINDOWS; i++) {
            if (g_slots[i] && g_slots[i]->app == app && g_slots[i]->id > before) {
                ui_window_destroy(i);
            }
        }
        ui_zoom_cancel();
    }
    plat_log_step(started, "App %s open: result %d", id, result);
    return result == DF_APP_OK;
}

void
app_launch_id(const char *id)
{
    (void)launch(id, DF_APP_LAUNCH_MENU, 0, NULL, NULL);
}

int
app_launch_file(const char *path)
{
    char id[FS_NAME_N];

    if (!app_bundle_path(path) || fs_basename(path, id, sizeof(id)) != 0) return 0;
    return launch(id, DF_APP_LAUNCH_PATH, 0, NULL, NULL) ? 1 : -1;
}

int
app_open_bundle(const char *id)
{
    return launch(id, DF_APP_LAUNCH_PATH, 0, NULL, NULL) ? 0 : -1;
}

int
app_open_bundle_document(const char *id, uint32_t document)
{
    int front;
    AppInstance *app;

    if (!launch(id, DF_APP_LAUNCH_PATH, document, NULL, NULL)) return -1;
    front = ui_window_front();
    app = window_app(front);
    return app && strcasecmp(app->entry.id, id) == 0 ? front : 0;
}

int
app_module_open_saved_document(const char *id, const char *path, const char *state)
{
    AppInstance *app;
    int slot;

    if (!launch(id, DF_APP_LAUNCH_PATH, 0, path, state)) {
        app_module_collect();
        return -1;
    }
    slot = ui_window_front();
    app = window_app(slot);
    return app && !strcasecmp(app->entry.id, id) ? slot : -1;
}

void
app_open_catalog(void)
{
    char root[FS_PATH_N];

    if (app_catalog_root(root, sizeof(root)) == 0 && fs_is_dir(root)) {
        app_open_folder(root, -1, -1);
    } else {
        ui_error("Install applications in the APPS folder beside Finder.");
    }
}

void
app_module_bind_resident(int slot, PlatMemOwner owner, const char *name)
{
    if (slot < 0 || slot >= UI_MAX_WINDOWS) return;
    g_resident[slot].owner = owner;
    g_resident[slot].name = name;
}

void
app_module_window_destroyed(int slot)
{
    AppWindow *w;
    AppInstance *app, *previous;

    if (slot < 0 || slot >= UI_MAX_WINDOWS) return;
    g_resident[slot].owner = PLAT_MEM_SHARED;
    g_resident[slot].name = NULL;
    w = g_slots[slot];
    if (!w) return;
    g_slots[slot] = NULL;
    app = w->app;
    if (w->id == g_bound_menu_window) {
        /* Drop borrowed menu rows before their bundle can unload. */
        ui_menu_close();
        memset(&ui_get()->submenu, 0, sizeof(ui_get()->submenu));
        app_menu_begin();
        ui_invalidate(0, 0, UI_SCREEN_W, UI_MENUBAR_H);
    }
    app_dialog_drop_window(w->id);
    if (w->bound && app->bound_dispose) {
        previous = g_call;
        g_call = app;
        app->bound_dispose(&ui_get()->windows[slot]);
        g_call = previous;
    }
    app->windows--;
    if (!app->windows) {
        memset(app->work, 0, sizeof(app->work));
    }
    w->reason = g_shutdown ? DF_APP_CLOSE_SHUTDOWN : DF_APP_CLOSE_USER;
    w->next_closed = g_closed;
    g_closed = w;
}

void
app_module_collect(void)
{
    AppWindow *w;
    AppInstance **link, *app;
    int i, unloaded;

    if (g_call || g_ticking) return;
    flush_display();
    flush_dialogs();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (g_slots[i] && g_slots[i]->reason == DF_APP_CLOSE_USER) {
            g_slots[i]->reason = 0;
            ui_close_window(i);
        }
    }
    while ((w = g_closed) != NULL) {
        g_closed = w->next_closed;
        g_call = w->app;
        g_closing = 1;
        if (g_call->api->closed) {
            g_call->api->closed(g_call->state, w->id, w->reason);
        }
        g_closing = 0;
        g_call = NULL;
        for (i = 0; i < w->nmenus; i++) {
            free(w->menus[i]);
        }
        free(w->session);
        free(w);
    }
    flush_dialogs();
    unloaded = 0;
    for (link = &g_apps; (app = *link) != NULL;) {
        if (app->windows) {
            link = &app->next;
            continue;
        }
        *link = app->next;
        g_call = app;
        g_closing = 1;
        app->api->shutdown(app->state);
        g_closing = 0;
        g_call = NULL;
        finder_document_release_app(app->id);
        release_instance(app);
        unloaded = 1;
    }
    if (unloaded) {
        ui_mem_refresh();
    }
}

static unsigned long
window_memory(const AppWindow *w)
{
    return sizeof(*w) + (unsigned long)w->nmenus * sizeof(UiMenu);
}

static unsigned long
instance_bytes(AppInstance *app)
{
    AppWindow *w;
    unsigned long bytes;
    int i;

    bytes = sizeof(*app) + plat_mem_owner_bytes(app->id);
#ifdef __DJGPP__
    bytes += dxe_allocated_bytes(app->image);
#endif
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = g_slots[i];
        if (w && w->app == app) {
            bytes += window_memory(w) + sizeof(UiWindow);
        }
    }
    for (w = g_closed; w != NULL; w = w->next_closed) {
        if (w->app == app) {
            bytes += window_memory(w);
        }
    }
    return bytes;
}

unsigned long
app_module_owned_bytes(const char *id)
{
    AppInstance *app = find_app(id);

    return app ? instance_bytes(app) : 0;
}

int
app_module_memory(MemAppUsage *out, int max)
{
    AppInstance *app;
    unsigned long bytes;
    const UiWindow *windows;
    int i, j, n;

    windows = ui_get()->windows;
    n = 0;
    for (app = g_apps; app != NULL && n < max; app = app->next) {
        bytes = instance_bytes(app);
        snprintf(out[n].name, sizeof(out[n].name), "%s", app->entry.name);
        out[n++].bytes = bytes;
    }
    for (i = 0; i < UI_MAX_WINDOWS && n < max; i++) {
        if (!windows[i].in_use || !g_resident[i].owner) continue;
        /* A resident app may bind several windows to one handle. */
        for (j = 0; j < i; j++) {
            if (windows[j].in_use && g_resident[j].owner == g_resident[i].owner) break;
        }
        if (j < i) continue;
        bytes = plat_mem_owner_bytes(g_resident[i].owner);
        for (j = i; j < UI_MAX_WINDOWS; j++) {
            if (windows[j].in_use && g_resident[j].owner == g_resident[i].owner) {
                bytes += sizeof(windows[j]);
            }
        }
        snprintf(out[n].name, sizeof(out[n].name), "%s", g_resident[i].name);
        out[n++].bytes = bytes;
    }
    return n;
}

int
app_module_confirm_shutdown(void)
{
    int i, allowed;

    if (g_call || g_ticking || g_shutdown) return 0;
    allowed = 1;
    g_closing = 1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (g_slots[i] && !g_slots[i]->bound
            && !module_can_close(g_slots[i], DF_APP_CLOSE_SHUTDOWN)) {
            allowed = 0;
            break;
        }
    }
    for (i = 0; allowed && i < UI_MAX_WINDOWS; i++) {
        if (g_slots[i] && g_slots[i]->bound
            && !module_can_close(g_slots[i], DF_APP_CLOSE_SHUTDOWN)) {
            allowed = 0;
        }
    }
    g_closing = 0;
    return allowed;
}

void
app_module_shutdown(void)
{
    int i;

    g_shutdown = 1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (g_slots[i]) {
            ui_window_destroy(i);
        }
    }
    app_module_collect();
}

static void
run_bound_hook(int frame)
{
    AppInstance *app, *previous;
    void (*hook)(void);

    if (g_shutdown) return;
    previous = g_call;
    for (app = g_apps; app; app = app->next) {
        hook = frame ? app->bound_hooks.prepare_frame : app->bound_hooks.idle;
        if (app->windows && hook) {
            g_call = app;
            hook();
        }
    }
    g_call = previous;
}

void
app_module_prepare_frame(void)
{
    run_bound_hook(1);
}

void
app_module_idle(void)
{
    perf_clear(PERF_PLAYERS);
    perf_begin(PERF_PLAYERS);
    run_bound_hook(0);
    perf_end(PERF_PLAYERS);
}

int
app_module_inhibits_saver(void)
{
    AppInstance *app, *previous;
    int inhibited;

    if (g_shutdown) return 0;
    previous = g_call;
    inhibited = 0;
    for (app = g_apps; app && !inhibited; app = app->next) {
        if (app->windows && app->bound_hooks.inhibit_saver) {
            g_call = app;
            inhibited = app->bound_hooks.inhibit_saver();
        }
    }
    g_call = previous;
    return inhibited;
}

/* Deliver due work. Skip an app whose loop is already on the stack.
 * An alert opened from open or event keeps g_call set and used to
 * skip this whole pass, so a playing file's PCM queue ran dry. */
static void
dispatch_due(uint32_t context, unsigned long now)
{
    AppInstance *app, *previous;
    AppWork *work;
    DfAppWorkEvent ev;
    int i;

    for (app = g_apps; app != NULL; app = app->next) {
        if (!app->windows || app->api == NULL || app->api->loop == NULL) {
            continue;
        }
        if (app == g_in_loop) {
            continue;
        }
        for (i = 0; i < APP_WORK_MAX; i++) {
            work = &app->work[i];
            if (!(work->contexts & context) || work->ready > g_pass
                || (int32_t)((uint32_t)now - work->due) < 0) {
                continue;
            }
            ev.size = sizeof(ev);
            ev.token = work->token;
            ev.context = context;
            ev.now_ms = (uint32_t)now;
            ev.due_ms = work->due;
            work->contexts = 0;
            previous = g_call;
            g_call = app;
            g_in_loop = app;
            app->api->loop(app->state, &ev);
            g_in_loop = NULL;
            g_call = previous;
        }
    }
}

void
app_module_tick(uint32_t context, unsigned long now)
{
    if (g_tick_depth > 4) {
        return;
    }
    if (g_ticking) {
        g_tick_depth++;
        dispatch_due(context, now);
        g_tick_depth--;
        return;
    }
    flush_display();
    g_ticking = 1;
    g_pass++;
    dispatch_due(context, now);
    g_ticking = 0;
    flush_display();
    flush_dialogs();
}

long
app_module_wake(uint32_t context, long until)
{
    AppInstance *app;
    AppWork *work;
    int i;

    for (app = g_apps; app; app = app->next) {
        if (!app->windows || !app->api->loop) continue;
        for (i = 0; i < APP_WORK_MAX; i++) {
            work = &app->work[i];
            if ((work->contexts & context)
                && (int32_t)(work->due - (uint32_t)until) < 0) {
                until = (long)work->due;
            }
        }
    }
    return until;
}

int
app_module_front_is(const char *id)
{
    AppInstance *app;

    app = window_app(ui_get()->active_win);
    return id != NULL && app != NULL && strcasecmp(app->entry.id, id) == 0;
}

static AppInstance *
front_bound_menus(void)
{
    AppWindow *w = front_window();

    return w && w->bound && !w->finder_menu && w->app->bound_menus.build ? w->app
                                                                         : NULL;
}

uint32_t
app_menu_owner(void)
{
    AppWindow *w = front_window();

    if (!w || w->finder_menu || (w->bound && !w->app->bound_menus.build)) return 0;
    return w->id;
}

const char *
app_menu_label(void)
{
    AppInstance *app = window_app(ui_get()->active_win);

    return app && app->entry.show_label ? app->entry.name : "DOS-Finder";
}

void
app_menu_sync(void)
{
    AppInstance *app = front_bound_menus();

    if (app && app->bound_menus.sync) app->bound_menus.sync();
}

int
app_menu_checked(int cmd)
{
    AppInstance *app = front_bound_menus();

    return app && app->bound_menus.checked ? app->bound_menus.checked(cmd) : -1;
}

void
app_menu_begin(void)
{
    UiState *ui = ui_get();

    g_bound_menu_window = 0;
    memset(ui->menus, 0, sizeof(ui->menus));
    ui->nmenus = 1;
    menu_build_df(&ui->menus[0]);
}

void
app_menu_build(void)
{
    AppInstance *app = front_bound_menus();
    AppWindow *w;
    UiState *ui;
    UiMenu *m;
    int i;

    w = front_window();
    if (!app && !w) return;
    ui = ui_get();
    if (app) {
        g_bound_menu_window = w->id;
        app->bound_menus.build();
        app_menu_sync();
    } else {
        m = &ui->menus[ui->nmenus++];
        memset(m, 0, sizeof(*m));
        strcpy(m->title, "File");
        menu_add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
        for (i = 0; i < w->nmenus; i++) {
            ui->menus[ui->nmenus++] = *w->menus[i];
        }
    }
    menu_add_window_menu();
    menu_add_help_menu();
}

int
app_menu_shortcut(int key)
{
    AppInstance *app = front_bound_menus();
    AppWindow *w;
    const UiMenuItem *item;
    int i, j;

    w = front_window();
    if ((!app && (!w || w->finder_menu)) || key == 0) return CMD_NONE;
    if (key == GrKey_Control_W) return CMD_CLOSE;
    if (key == GrKey_Control_Q) return CMD_QUIT;
    if (app) {
        return app->bound_menus.shortcut ? app->bound_menus.shortcut(key) : CMD_NONE;
    }
    for (i = 0; i < w->nmenus; i++) {
        for (j = 0; j < w->menus[i]->nitems; j++) {
            item = ui_menu_row(w->menus[i], j);
            if (!item->disabled && item->shortcut == key) return item->command;
        }
    }
    return CMD_NONE;
}

int
app_menu_action(int cmd)
{
    AppInstance *app = front_bound_menus();
    AppWindow *w;
    const UiMenuItem *item;
    uint32_t command;
    int i, j;

    if (app) {
        int handled;

        if (g_call) return 0;
        g_call = app;
        handled = app->bound_menus.command(cmd);
        g_call = NULL;
        flush_display();
        flush_dialogs();
        return handled;
    }
    w = front_window();
    if (!w || w->finder_menu || cmd < CMD_APP_ACTION_BASE
        || cmd >= CMD_APP_ACTION_BASE + 100)
        return 0;
    for (i = 0; i < w->nmenus; i++) {
        for (j = 0; j < w->menus[i]->nitems; j++) {
            item = ui_menu_row(w->menus[i], j);
            if (item->command != cmd) continue;
            command = (uint32_t)(cmd - CMD_APP_ACTION_BASE);
            if (!item->disabled) {
                dispatch(w, DF_APP_EVENT_COMMAND, &command, sizeof(command));
            }
            return 1;
        }
    }
    return 0;
}

static void
refresh_catalog(void)
{
    g_catalog_count = app_catalog_read(g_catalog, APP_CATALOG_MAX);
    g_catalog_dirty = 0;
}

void
app_catalog_ensure(void)
{
    if (g_catalog_dirty) {
        refresh_catalog();
    }
}

int
app_catalog_cached(const char *id, char *name, int name_n)
{
    int i;

    if (id == NULL) return 0;
    if (g_catalog_dirty) {
        refresh_catalog();
    }
    for (i = 0; i < g_catalog_count; i++) {
        if (strcasecmp(g_catalog[i].id, id) != 0) continue;
        if (name != NULL && name_n > 0) {
            strncpy(name, g_catalog[i].name, (size_t)name_n - 1);
            name[name_n - 1] = '\0';
        }
        return 1;
    }
    return 0;
}

void
app_catalog_changed(const char *logical)
{
    char path[FS_PATH_N];
    const char *parent, *child;
    size_t len;

    if (g_catalog_dirty || !g_catalog_path[0]
        || plat_dos_path(logical, path, sizeof(path)) != 0) {
        return;
    }
    parent = g_catalog_path;
    child = path;
    if (strlen(child) < strlen(parent)) {
        parent = path;
        child = g_catalog_path;
    }
    len = strlen(parent);
    if (strncasecmp(parent, child, len) == 0
        && (child[len] == '\0' || child[len] == '/' || parent[len - 1] == '/')) {
        g_catalog_dirty = 1;
    }
}

void
app_menu_init(void)
{
    char root[FS_PATH_N];

    fileui_set_assoc_icon(assoc_icon_name);
    g_catalog_path[0] = '\0';
    if (app_catalog_root(root, sizeof(root)) == 0) {
        plat_dos_path(root, g_catalog_path, sizeof(g_catalog_path));
    }
    fs_watch_changes(app_catalog_changed);
    refresh_catalog();
}

void
app_menu_append(UiMenu *m)
{
    const FinderPrefs *prefs;
    FinderPrefs values;
    int i, j;

    prefs_get(&values);
    prefs = &values;
    for (i = 0; i < prefs->app_pin_count; i++) {
        for (j = 0; j < g_catalog_count; j++) {
            if (strcasecmp(prefs->app_pins[i], g_catalog[j].id) == 0) {
                menu_add_item(m, g_catalog[j].name, 0, 0, 0, CMD_APP_ENTRY_BASE + j);
                break;
            }
        }
    }
    menu_add_item(m, "Applications", 0, 0, 0, CMD_APPLICATIONS);
    m->items[m->nitems - 1].submenu = UI_SUBMENU_ALTERNATE;
}

void
app_menu_prepare(int index)
{
    UiState *ui;
    UiMenu *m;
    int i;

    if (index != 0) return;
    ui = ui_get();
    if (g_catalog_dirty) {
        refresh_catalog();
    }
    menu_build_df(&ui->menus[0]);
    m = &ui->alternate_submenu;
    memset(m, 0, sizeof(*m));
    if (g_catalog_count <= 0) {
        menu_add_item(m, "Empty", 0, 0, 1, CMD_NONE);
        return;
    }
    m->more = g_catalog_rows;
    for (i = 0; i < g_catalog_count; i++) {
        UiMenuItem *row;

        row = &g_catalog_rows[i];
        memset(row, 0, sizeof(*row));
        menu_clip_label(row->label, g_catalog[i].name);
        row->command = CMD_APP_ENTRY_BASE + i;
    }
    m->nitems = g_catalog_count;
}

int
app_menu_command(int cmd)
{
    if (cmd == CMD_OPEN_APPLICATIONS || cmd == CMD_APPLICATIONS) {
        app_open_catalog();
        return 1;
    }
    if (cmd >= CMD_APP_ENTRY_BASE && cmd < CMD_APP_ENTRY_BASE + g_catalog_count) {
        app_launch_id(g_catalog[cmd - CMD_APP_ENTRY_BASE].id);
        return 1;
    }
    return 0;
}
