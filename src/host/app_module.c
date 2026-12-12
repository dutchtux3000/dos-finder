#include <errno.h>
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
#include "apps/editor/provider.h"
#include "apps/editor/pc8x14t.h"
#include "apps/editor/wrapset.h"
#include "apps/picture/provider.h"
#include "apps/picture/piccodec.h"
#include "apps/picture/picprog.h"
#include "apps/sound/provider.h"
#include "apps/cd/provider.h"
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

typedef struct AppInstance {
    struct AppInstance *next;
    FinderAppEntry entry;
    DfAppHandle id;
    const DfAppApiV1 *api;
    void *state, *image;
    int windows;
    uint32_t event_groups;
    AppStorage storage;
    AppWork work[APP_WORK_MAX];
} AppInstance;

typedef struct AppWindow {
    AppInstance *app;
    struct AppWindow *next_closed;
    DfAppWindow id;
    uint32_t reason;
    int slot, nmenus;
    UiMenu *menus[APP_MENU_MAX];
} AppWindow;

extern const DfAppApiV1 picture_app_v1;
extern const DfAppApiV1 editor_app_v1;
extern const DfAppApiV1 sound_app_v1;
extern const DfAppApiV1 cd_app_v1;
extern const DfAppApiV1 mixer_app_v1;

static AppInstance *g_apps, *g_call;
static AppWindow *g_slots[UI_MAX_WINDOWS], *g_closed;
/* Picture, editor, sound, and CD windows stay out of g_slots so the resident menu keeps the bar. */
static struct {
    PlatMemOwner owner;
    const char *name;
} g_resident[UI_MAX_WINDOWS];
static AppInstance *g_foreign[UI_MAX_WINDOWS];
static DfAppWindow g_foreign_id[UI_MAX_WINDOWS];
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

static void *
picture_import(const char *name)
{
#define DXE_EXPORT(symbol) if (strcmp(name, "_" #symbol) == 0) return (void *)&(symbol);
#include "host/picture_imports.h"
#undef DXE_EXPORT
    return NULL;
}

static int
load_picture_provider(AppInstance *app, const char *path)
{
    const PictureProviderV1 *provider;
    int result;

    result = dxe_open_app(path, picture_import, &app->image);
    if (result != DXE_OK) return result;
    provider = dxe_sym_sized(app->image, "_finder_picture_v1", sizeof(*provider));
    if (!provider || provider->app.size != sizeof(*provider)) return DXE_BAD;
#define PICTURE_CALLBACK(member) dxe_contains(app->image, (const void *)provider->member, 1)
    if (!PICTURE_CALLBACK(open_path) || !PICTURE_CALLBACK(replace_path)
        || !PICTURE_CALLBACK(shutdown_windows) || !PICTURE_CALLBACK(sync_palette)
        || !PICTURE_CALLBACK(retarget) || !PICTURE_CALLBACK(window_state)
        || !PICTURE_CALLBACK(cached_info) || !PICTURE_CALLBACK(zoom_matches)
        || !PICTURE_CALLBACK(set_zoom) || !PICTURE_CALLBACK(open_another)
        || !PICTURE_CALLBACK(step) || !PICTURE_CALLBACK(slideshow_set)
        || !PICTURE_CALLBACK(slideshow_running) || !PICTURE_CALLBACK(rotate)
        || !PICTURE_CALLBACK(show_info)) {
        return DXE_BAD;
    }
#undef PICTURE_CALLBACK
    app->api = &provider->app;
    return DXE_OK;
}

static void *
editor_import(const char *name)
{
#define DXE_EXPORT(symbol) if (strcmp(name, "_" #symbol) == 0) return (void *)&(symbol);
#include "host/editor_imports.h"
#undef DXE_EXPORT
    return NULL;
}

static int
load_editor_provider(AppInstance *app, const char *path)
{
    const EditorProviderV1 *provider;
    int result;

    result = dxe_open_app(path, editor_import, &app->image);
    if (result != DXE_OK) return result;
    provider = dxe_sym_sized(app->image, "_finder_editor_v1", sizeof(*provider));
    if (!provider || provider->app.size != sizeof(*provider)) return DXE_BAD;
#define EDITOR_CALLBACK(member) dxe_contains(app->image, (const void *)provider->member, 1)
    if (!EDITOR_CALLBACK(open_file) || !EDITOR_CALLBACK(open_copy)
        || !EDITOR_CALLBACK(new_untitled) || !EDITOR_CALLBACK(confirm_close)
        || !EDITOR_CALLBACK(dispose) || !EDITOR_CALLBACK(shutdown_windows)
        || !EDITOR_CALLBACK(command) || !EDITOR_CALLBACK(can_undo)
        || !EDITOR_CALLBACK(can_redo) || !EDITOR_CALLBACK(toggle_wrap)
        || !EDITOR_CALLBACK(window_state) || !EDITOR_CALLBACK(restore_caret)
        || !EDITOR_CALLBACK(retarget_window) || !EDITOR_CALLBACK(sync_lock)) {
        return DXE_BAD;
    }
#undef EDITOR_CALLBACK
    app->api = &provider->app;
    return DXE_OK;
}

static void *
sound_import(const char *name)
{
#define DXE_EXPORT(symbol) if (strcmp(name, "_" #symbol) == 0) return (void *)&(symbol);
#include "host/sound_imports.h"
#undef DXE_EXPORT
    return NULL;
}

static int
load_sound_provider(AppInstance *app, const char *path)
{
    const SoundProviderV1 *provider;
    int result;

    result = dxe_open_app(path, sound_import, &app->image);
    if (result != DXE_OK) return result;
    provider = dxe_sym_sized(app->image, "_finder_sound_v1", sizeof(*provider));
    if (!provider || provider->app.size != sizeof(*provider)) return DXE_BAD;
#define SOUND_CALLBACK(member) dxe_contains(app->image, (const void *)provider->member, 1)
    if (!SOUND_CALLBACK(open_path) || !SOUND_CALLBACK(tick_focus)
        || !SOUND_CALLBACK(is_playing) || !SOUND_CALLBACK(front_is)
        || !SOUND_CALLBACK(press_play) || !SOUND_CALLBACK(press_stop)
        || !SOUND_CALLBACK(open_another) || !SOUND_CALLBACK(show_info)
        || !SOUND_CALLBACK(shutdown_windows)) {
        return DXE_BAD;
    }
#undef SOUND_CALLBACK
    app->api = &provider->app;
    return DXE_OK;
}

static void *
cd_import(const char *name)
{
#define DXE_EXPORT(symbol) if (strcmp(name, "_" #symbol) == 0) return (void *)&(symbol);
#include "host/cd_imports.h"
#undef DXE_EXPORT
    return NULL;
}

static int
load_cd_provider(AppInstance *app, const char *path)
{
    const CdProviderV1 *provider;
    int result;

    result = dxe_open_app(path, cd_import, &app->image);
    if (result != DXE_OK) return result;
    provider = dxe_sym_sized(app->image, "_finder_cd_v1", sizeof(*provider));
    if (!provider || provider->app.size != sizeof(*provider)) return DXE_BAD;
#define CD_CALLBACK(member) dxe_contains(app->image, (const void *)provider->member, 1)
    if (!CD_CALLBACK(open_track) || !CD_CALLBACK(drive) || !CD_CALLBACK(shutdown)
        || !CD_CALLBACK(front_is) || !CD_CALLBACK(is_playing) || !CD_CALLBACK(can_play)
        || !CD_CALLBACK(can_prev) || !CD_CALLBACK(can_next) || !CD_CALLBACK(press_play)
        || !CD_CALLBACK(press_stop) || !CD_CALLBACK(press_prev)
        || !CD_CALLBACK(press_next) || !CD_CALLBACK(drive_count)
        || !CD_CALLBACK(refresh_drives) || !CD_CALLBACK(drive_label)
        || !CD_CALLBACK(drive_selected) || !CD_CALLBACK(track_count)
        || !CD_CALLBACK(track_label) || !CD_CALLBACK(track_selected)
        || !CD_CALLBACK(choose_drive) || !CD_CALLBACK(choose_track)
        || !CD_CALLBACK(show_info)) {
        return DXE_BAD;
    }
#undef CD_CALLBACK
    app->api = &provider->app;
    return DXE_OK;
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
    int result;

    if (!win || !win->app->api->can_close) return 1;
    if (g_call) return 0;
    g_call = win->app;
    result = g_call->api->can_close(g_call->state, win->id, reason);
    g_call = NULL;
    return result == DF_APP_CLOSE_ALLOW;
}

static int
module_close(UiWindow *w)
{
    return module_can_close(g_slots[w - ui_get()->windows], DF_APP_CLOSE_USER);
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
    win->slot = slot;
    win->id = ++g_id;
    win->app = g_call;
    g_call->windows++;
    g_slots[slot] = win;
    w = &ui_get()->windows[slot];
    w->min_w = w->w;
    w->min_h = w->h;
    w->draw_content = module_draw;
    w->capture_key = module_key;
    w->event_content = module_pointer;
    w->close_query = module_close;
    if (strcasecmp(g_call->entry.id, "CALC.APP") == 0) {
        w->context_tag = HELP_CALC;
    }
    if (strcasecmp(g_call->entry.id, "MIXER.APP") == 0) {
        w->context_tag = HELP_MIXER;
        mixer_alert_reset();
    }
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
host_menu_item(DfAppHandle app, DfAppWindow id, const char *title, const char *label,
               uint32_t command, uint32_t ctrl_key, int32_t enabled)
{
    AppWindow *w;
    UiMenu *m;
    int i, key;

    w = window_by_id(app, id);
    if (!w || !title || !label || !*title || !*label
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
    int i;

    if (g_call == NULL || app != g_call->id || req == NULL || req->window == 0) {
        return DF_APP_ERROR;
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (g_slots[i] != NULL && g_slots[i]->app == g_call
            && g_slots[i]->id == req->window) {
            return app_dialog_submit(app, req) == 0 ? DF_APP_OK : DF_APP_ERROR;
        }
        if (g_foreign[i] == g_call && g_foreign_id[i] == req->window) {
            return app_dialog_submit(app, req) == 0 ? DF_APP_OK : DF_APP_ERROR;
        }
    }
    return DF_APP_ERROR;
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
        if (win != NULL) {
            (void)dispatch(win, DF_APP_EVENT_DIALOG, &event, sizeof(event));
        } else {
            for (i = 0; i < UI_MAX_WINDOWS; i++) {
                if (g_foreign_id[i] == window && g_foreign[i] != NULL
                    && g_foreign[i]->id == app_id) {
                    (void)dispatch_instance(g_foreign[i], DF_APP_EVENT_DIALOG, &event,
                                            sizeof(event));
                    break;
                }
            }
        }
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

static int32_t
host_audio_open(DfAppHandle app, int32_t rate, int32_t channels, int32_t bits,
                int32_t frames, int32_t *got)
{
    int n, rc;

    (void)app;
    if (got == NULL) return DF_APP_ERROR;
    n = 0;
    rc = plat_audio_open((int)rate, (int)channels, (int)bits, (int)frames, &n);
    *got = n;
    return rc;
}

static void
host_audio_close(DfAppHandle app)
{
    (void)app;
    plat_audio_close();
}

static int32_t
host_audio_ready(DfAppHandle app)
{
    (void)app;
    return plat_audio_ready();
}

static int32_t
host_audio_write(DfAppHandle app, const void *pcm, int32_t bytes)
{
    (void)app;
    return plat_audio_write(pcm, (int)bytes);
}

static int32_t
host_audio_drain(DfAppHandle app)
{
    (void)app;
    return plat_audio_drain();
}

static void
host_audio_silence(DfAppHandle app)
{
    (void)app;
    plat_audio_silence();
}

static void
host_audio_pause(DfAppHandle app)
{
    (void)app;
    plat_audio_pause();
}

static void
host_audio_resume(DfAppHandle app)
{
    (void)app;
    plat_audio_resume();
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
                                        host_log_line};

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
    if (strcasecmp(app->entry.id, "EDITOR.APP") == 0) {
        app->image = NULL;
        app->api = &editor_app_v1;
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
    if (strcasecmp(app->entry.id, "PICTURE.APP") == 0) {
        result = load_picture_provider(app, path);
        if (result != DXE_OK) return result;
    } else if (strcasecmp(app->entry.id, "EDITOR.APP") == 0) {
        result = load_editor_provider(app, path);
        if (result != DXE_OK) return result;
    } else if (strcasecmp(app->entry.id, "SOUND.APP") == 0) {
        result = load_sound_provider(app, path);
        if (result != DXE_OK) return result;
    } else if (strcasecmp(app->entry.id, "CDPLAYER.APP") == 0) {
        result = load_cd_provider(app, path);
        if (result != DXE_OK) return result;
    } else {
        result = dxe_open_app(path, app_import, &app->image);
        if (result != DXE_OK) return result;
        app->api = dxe_sym_sized(app->image, "_finder_app_v1", sizeof(DfAppApiV1));
    }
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

#ifdef __DJGPP__
const PictureProviderV1 *
app_module_picture(void)
{
    AppInstance *app = find_app("PICTURE.APP");

    return app ? (const PictureProviderV1 *)app->api : NULL;
}

const EditorProviderV1 *
app_module_editor(void)
{
    AppInstance *app = find_app("EDITOR.APP");

    return app ? (const EditorProviderV1 *)app->api : NULL;
}

const SoundProviderV1 *
app_module_sound(void)
{
    AppInstance *app = find_app("SOUND.APP");

    return app ? (const SoundProviderV1 *)app->api : NULL;
}

const CdProviderV1 *
app_module_cd(void)
{
    AppInstance *app = find_app("CDPLAYER.APP");

    return app ? (const CdProviderV1 *)app->api : NULL;
}
#endif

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
    if (strcasecmp(id, "PICTURE.APP") == 0 || strcasecmp(id, "EDITOR.APP") == 0
        || strcasecmp(id, "SOUND.APP") == 0 || strcasecmp(id, "CDPLAYER.APP") == 0) {
        result = app_catalog_entry(id, &app->entry);
        assoc_parse_abort();
        if (result != 0) {
            free(app);
            ui_zoom_cancel();
            ui_error("Cannot open this app. Check MANIFEST.INI and MAIN.APP.");
            return -1;
        }
    }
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
app_module_bind_window(int slot)
{
    if (g_call == NULL || g_shutdown || slot < 0 || slot >= UI_MAX_WINDOWS) return -1;
    if (g_foreign[slot] == g_call) return 0;
    if (g_foreign[slot] != NULL || g_slots[slot] != NULL) return -1;
    g_foreign[slot] = g_call;
    if (g_foreign_id[slot] == 0) {
        g_foreign_id[slot] = ++g_id;
    }
    g_call->windows++;
    return 0;
}

DfAppWindow
app_module_foreign_window(int slot)
{
    if (slot < 0 || slot >= UI_MAX_WINDOWS) return 0;
    return g_foreign_id[slot];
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
launch(const char *id, uint32_t reason, uint32_t document)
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
    started = plat_msec();
    result = app_catalog_entry(id, &entry);
    if (result != 0) {
        plat_log_step(started, "App bundle %s: error %d (%s)", id, result,
                      fs_err_text(result));
        ui_zoom_cancel();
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
            ui_error("There is not enough memory.");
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
            ui_error(error);
            return 0;
        }
        app->next = g_apps;
        g_apps = app;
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
    (void)launch(id, DF_APP_LAUNCH_MENU, 0);
}

int
app_launch_file(const char *path)
{
    char id[FS_NAME_N];

    if (!app_bundle_path(path) || fs_basename(path, id, sizeof(id)) != 0) return 0;
    return launch(id, DF_APP_LAUNCH_PATH, 0) ? 1 : -1;
}

int
app_open_bundle(const char *id)
{
    return launch(id, DF_APP_LAUNCH_PATH, 0) ? 0 : -1;
}

int
app_open_bundle_document(const char *id, uint32_t document)
{
    int front;
    AppInstance *app;

    if (!launch(id, DF_APP_LAUNCH_PATH, document)) return -1;
    front = ui_window_front();
    if (front < 0) return 0;
    app = g_slots[front] ? g_slots[front]->app : g_foreign[front];
    return app && strcasecmp(app->entry.id, id) == 0 ? front : 0;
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
    AppInstance *app;

    if (slot < 0 || slot >= UI_MAX_WINDOWS) return;
    g_resident[slot].owner = PLAT_MEM_SHARED;
    g_resident[slot].name = NULL;
    if (g_slots[slot] != NULL) {
        w = g_slots[slot];
        app_dialog_drop_window(w->id);
        g_slots[slot] = NULL;
        w->app->windows--;
        if (!w->app->windows) {
            memset(w->app->work, 0, sizeof(w->app->work));
        }
        w->reason = g_shutdown ? DF_APP_CLOSE_SHUTDOWN : DF_APP_CLOSE_USER;
        w->next_closed = g_closed;
        g_closed = w;
        return;
    }
    app = g_foreign[slot];
    if (app == NULL) return;
    g_foreign[slot] = NULL;
    if (g_foreign_id[slot] != 0) {
        app_dialog_drop_window(g_foreign_id[slot]);
    }
    if (app->windows > 0) {
        app->windows--;
    }
    if (!app->windows) {
        memset(app->work, 0, sizeof(app->work));
    }
    w = calloc(1, sizeof(*w));
    if (w == NULL) {
        g_foreign_id[slot] = 0;
        return;
    }
    w->app = app;
    w->id = g_foreign_id[slot];
    g_foreign_id[slot] = 0;
    w->slot = slot;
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

int
app_module_memory(MemAppUsage *out, int max)
{
    AppInstance *app;
    AppWindow *w;
    unsigned long bytes;
    const UiWindow *windows;
    int i, j, n;

    windows = ui_get()->windows;
    n = 0;
    for (app = g_apps; app != NULL && n < max; app = app->next) {
        bytes = sizeof(*app) + plat_mem_owner_bytes(app->id);
#ifdef __DJGPP__
        bytes += dxe_allocated_bytes(app->image);
#endif
        for (i = 0; i < UI_MAX_WINDOWS; i++) {
            w = g_slots[i];
            if (w && w->app == app) {
                bytes += window_memory(w);
            }
            if ((w && w->app == app) || g_foreign[i] == app) {
                bytes += sizeof(windows[i]);
            }
        }
        for (w = g_closed; w != NULL; w = w->next_closed) {
            if (w->app == app) {
                bytes += window_memory(w);
            }
        }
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
        if (!module_can_close(g_slots[i], DF_APP_CLOSE_SHUTDOWN)) {
            allowed = 0;
            break;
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
    AppWindow *w;

    w = front_window();
    return id != NULL && w != NULL && w->app != NULL
           && strcasecmp(w->app->entry.id, id) == 0;
}

uint32_t
app_menu_owner(void)
{
    AppWindow *w = front_window();

    /* The mixer keeps the Finder bar. Its title stays DOS-Finder. */
    if (!w || strcasecmp(w->app->entry.id, "MIXER.APP") == 0) return 0;
    return w->id;
}

const char *
app_menu_label(void)
{
    AppWindow *w = front_window();

    return w && w->app->entry.show_label ? w->app->entry.name : "DOS-Finder";
}

void
app_menu_build(void)
{
    AppWindow *w;
    UiState *ui;
    UiMenu *m;
    int i;

    w = front_window();
    if (!w) return;
    ui = ui_get();
    ui->nmenus = 0;
    menu_build_df(&ui->menus[ui->nmenus++]);
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    for (i = 0; i < w->nmenus; i++) {
        ui->menus[ui->nmenus++] = *w->menus[i];
    }
    menu_add_window_menu();
    menu_add_help_menu();
}

int
app_menu_shortcut(int key)
{
    AppWindow *w;
    const UiMenuItem *item;
    int i, j;

    w = front_window();
    if (!w || key == 0) return CMD_NONE;
    if (key == GrKey_Control_W) return CMD_CLOSE;
    if (key == GrKey_Control_Q) return CMD_QUIT;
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
    AppWindow *w;
    const UiMenuItem *item;
    uint32_t command;
    int i, j;

    w = front_window();
    if (!w || cmd < CMD_APP_ACTION_BASE || cmd >= CMD_APP_ACTION_BASE + 100) return 0;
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
