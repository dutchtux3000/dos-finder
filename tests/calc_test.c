#include "res/resources.h"
#include "shell/window.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "host/activity.h"

#undef UI_SCREEN_W
#undef UI_SCREEN_H
#define UI_SCREEN_W 640
#define UI_SCREEN_H 480
static void test_draw_button(int x, int y, int w, int h, const char *label, int pressed,
                             int is_default);
#define ui_draw_button test_draw_button
#include "../src/apps/calc/calc.c"
#include "../src/host/app_module.c"
#include "../src/shell/desktop.c"
#include "../src/host/menuutil.c"
#include "../src/host/menubar.c"
#include "../src/shell/finder_menu.c"
#include "../src/apps/editor/menu.c"
#include "../src/apps/picture/menu.c"
#include "../src/apps/sound/menu.c"
#include "../src/apps/cd/menu.c"
#include "../src/apps/calc/menu.c"
#undef ui_draw_button

const DfAppApiV1 viewer_app_v1 = {0};
const DfAppApiV1 video_app_v1 = {0};
const DfAppApiV1 kyushiki_app_v1 = {0};

void
viewer_launch(void)
{
}

static const DfAppHostApiV1 *g_pic_host;
static DfAppHandle g_pic_app;
static int g_pic_holds, g_pic_releases, g_pic_dialogs, g_alert_calls;
static int g_help_topic;
static DfAppDialogEvent g_pic_dialog;

static int32_t
picture_provider_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    g_pic_host = host;
    g_pic_app = app;
    if (state != NULL) {
        *state = NULL;
    }
    return DF_APP_OK;
}

static int32_t
picture_provider_event(void *state, const DfAppEvent *ev)
{
    const DfAppDialogEvent *dlg;

    (void)state;
    if (ev == NULL) {
        return DF_APP_UNHANDLED;
    }
    if (ev->kind == DF_APP_EVENT_ACTIVITY_HOLD) {
        g_pic_holds++;
        return DF_APP_HANDLED;
    }
    if (ev->kind == DF_APP_EVENT_ACTIVITY_RELEASE) {
        g_pic_releases++;
        return DF_APP_HANDLED;
    }
    if (ev->kind == DF_APP_EVENT_DIALOG && ev->payload != NULL
        && ev->payload_size >= sizeof(*dlg)) {
        dlg = ev->payload;
        g_pic_dialog = *dlg;
        g_pic_dialogs++;
        return DF_APP_HANDLED;
    }
    return DF_APP_UNHANDLED;
}

static int32_t
picture_provider_open(void *state, const DfAppOpenRequest *request)
{
    (void)state;
    (void)request;
    return DF_APP_OK;
}

static void
picture_provider_shutdown(void *state)
{
    (void)state;
}

const DfAppApiV1 picture_app_v1 = {sizeof(DfAppApiV1),
                                   DF_APP_ABI_MAJOR,
                                   DF_APP_ABI_MINOR,
                                   picture_provider_init,
                                   picture_provider_open,
                                   picture_provider_event,
                                   NULL,
                                   NULL,
                                   NULL,
                                   NULL,
                                   picture_provider_shutdown};

const DfAppApiV1 editor_app_v1 = {sizeof(DfAppApiV1),
                                  DF_APP_ABI_MAJOR,
                                  DF_APP_ABI_MINOR,
                                  picture_provider_init,
                                  picture_provider_open,
                                  NULL,
                                  NULL,
                                  NULL,
                                  NULL,
                                  NULL,
                                  picture_provider_shutdown};

const DfAppApiV1 sound_app_v1 = {sizeof(DfAppApiV1),
                                 DF_APP_ABI_MAJOR,
                                 DF_APP_ABI_MINOR,
                                 picture_provider_init,
                                 picture_provider_open,
                                 picture_provider_event,
                                 NULL,
                                 NULL,
                                 NULL,
                                 NULL,
                                 picture_provider_shutdown};

const DfAppApiV1 cd_app_v1 = {sizeof(DfAppApiV1),
                              DF_APP_ABI_MAJOR,
                              DF_APP_ABI_MINOR,
                              picture_provider_init,
                              picture_provider_open,
                              NULL,
                              NULL,
                              NULL,
                              NULL,
                              NULL,
                              picture_provider_shutdown};

const DfAppApiV1 mixer_app_v1 = {sizeof(DfAppApiV1),
                                 DF_APP_ABI_MAJOR,
                                 DF_APP_ABI_MINOR,
                                 picture_provider_init,
                                 picture_provider_open,
                                 NULL,
                                 NULL,
                                 NULL,
                                 NULL,
                                 NULL,
                                 picture_provider_shutdown};

int
editor_can_undo(void)
{
    return 0;
}
int
editor_can_redo(void)
{
    return 0;
}
void
editor_undo(EditorDoc *d)
{
    (void)d;
}
void
editor_redo(EditorDoc *d)
{
    (void)d;
}

static UiState test_ui;
static UiTextField g_field;
static UiTextField menu_field;
static long menu_field_key;

static const UiTextField *
fake_edit_field(const UiWindow *w)
{
    (void)w;
    return &menu_field;
}

static int
capture_edit_menu(UiWindow *w, GrEvent *ev)
{
    assert(w == &test_ui.windows[test_ui.active_win]);
    assert(ev->type == GREV_KEY && (ev->kbstat & GRKBS_CTRL));
    menu_field_key = ev->p1;
    return 1;
}
static int beeps, raised, drawn_buttons, pressed_key, invalidations;
static long test_now;
static char clipboard[256];
static int test_editor_front, test_picture_front;
static int test_picture_direction;
static int test_sound_front, test_sound_playing;
static int test_cd_front, test_cd_playing;
static int test_cd_can_play, test_cd_can_prev, test_cd_can_next;
static int test_cd_drives, test_cd_tracks;
static int test_cd_chose_drive, test_cd_chose_track;
static int test_cd_refreshes;
static int test_dos, shell_calls;
int
plat_is_dos(void)
{
    return test_dos;
}
void
plat_mem_release_heap(PlatMemOwner owner)
{
    (void)owner;
}
void
app_run_shell(void)
{
    shell_calls++;
}
int
editor_front_is_doc(void)
{
    return test_editor_front;
}
int
editor_menu_command(int cmd)
{
    (void)cmd;
    return 0;
}
int
picture_front_is(void)
{
    return test_picture_front;
}
int
sound_front_is(void)
{
    return test_sound_front;
}
int
sound_is_playing(void)
{
    return test_sound_playing;
}
int
picture_zoom_matches(int zoom)
{
    return zoom == PIC_ZOOM_FULL;
}

int
cdplay_drive_selected(void)
{
    return test_cd_chose_drive;
}

int
cdplay_track_selected(void)
{
    return test_cd_chose_track;
}

int
cdplay_front_is(void)
{
    return test_cd_front;
}
int
cdplay_is_playing(void)
{
    return test_cd_playing;
}
int
cdplay_can_play(void)
{
    return test_cd_can_play;
}
int
cdplay_can_prev(void)
{
    return test_cd_can_prev;
}
int
cdplay_can_next(void)
{
    return test_cd_can_next;
}
int
cdplay_drive_count(void)
{
    return test_cd_drives;
}
void
cdplay_refresh_drives(void)
{
    test_cd_refreshes++;
}
const char *
cdplay_drive_label(int index)
{
    static char buf[8];
    if (index < 0 || index >= test_cd_drives) {
        return "";
    }
    sprintf(buf, "%c:", 'D' + index);
    return buf;
}
int
cdplay_track_count(void)
{
    return test_cd_tracks;
}
const char *
cdplay_track_label(int index)
{
    static char buf[24];
    if (index < 0 || index >= test_cd_tracks) {
        return "";
    }
    sprintf(buf, "Track %02d", index + 1);
    return buf;
}
void
cdplay_choose_drive(int index)
{
    test_cd_chose_drive = index;
}
void
cdplay_choose_track(int index)
{
    test_cd_chose_track = index;
}
void
cdplay_press_play(void)
{
}
void
cdplay_press_stop(void)
{
}
void
cdplay_press_prev(void)
{
}
void
cdplay_press_next(void)
{
}
void
cdplay_show_info(void)
{
}
int
help_show(int topic, int section)
{
    g_help_topic = topic;
    (void)section;
    return 0;
}
void
help_front(void)
{
}
void
app_about(void)
{
}
void
app_settings(void)
{
}
int
editor_new_untitled(void)
{
    return 0;
}
EditorDoc *
editor_front(void)
{
    return NULL;
}
int
editor_save(EditorDoc *d)
{
    (void)d;
    return 0;
}
int
editor_save_as(EditorDoc *d)
{
    (void)d;
    return 0;
}
int
editor_revert(EditorDoc *d)
{
    (void)d;
    return 0;
}
void
editor_cut(EditorDoc *d)
{
    (void)d;
}
void
editor_copy(EditorDoc *d)
{
    (void)d;
}
void
editor_paste(EditorDoc *d)
{
    (void)d;
}
void
editor_toggle_wrap(void)
{
}
void
editor_find_open(void)
{
}
void
editor_find_replace_open(void)
{
}
void
app_file_cut(void)
{
}
void
app_file_copy(void)
{
}
void
app_file_paste(void)
{
}
void
app_new_folder(void)
{
}
void
picture_open_another(void)
{
}
void
sound_open_another(void)
{
}
void
app_open_selection(void)
{
}
void
app_open_with(void)
{
}
void
fileui_set_assoc_icon(int (*fn)(const char *name, char *icon, int n))
{
    (void)fn;
}
int
assoc_icon_name(const char *name, char *icon, int n)
{
    (void)name;
    (void)icon;
    (void)n;
    return 0;
}
uint32_t
finder_document_open(const char *logical)
{
    (void)logical;
    return 0;
}
int
finder_document_release(uint32_t doc)
{
    (void)doc;
    return -1;
}
int
finder_document_info(uint32_t doc, DfAppDocumentInfo *info)
{
    (void)doc;
    (void)info;
    return -1;
}
int
finder_document_retain_app(uint32_t doc, uint32_t app, uint32_t cookie)
{
    (void)doc;
    (void)app;
    (void)cookie;
    return -1;
}
int
finder_document_release_during(uint32_t doc, uint32_t cookie)
{
    (void)doc;
    (void)cookie;
    return -1;
}
uint32_t
finder_document_open_read(uint32_t doc)
{
    (void)doc;
    return 0;
}
void
finder_document_tag_reader(uint32_t reader, uint32_t app, uint32_t cookie)
{
    (void)reader;
    (void)app;
    (void)cookie;
}
int
finder_document_read(uint32_t reader, void *buf, uint32_t n)
{
    (void)reader;
    (void)buf;
    (void)n;
    return -1;
}
int
finder_document_seek(uint32_t reader, int32_t offset, int whence)
{
    (void)reader;
    (void)offset;
    (void)whence;
    return -1;
}
void
finder_document_close(uint32_t reader)
{
    (void)reader;
}
void
finder_document_fail_open(uint32_t cookie)
{
    (void)cookie;
}
void
finder_document_release_app(uint32_t app)
{
    (void)app;
}
uint32_t
finder_save_begin(uint32_t doc, uint32_t mode)
{
    (void)doc;
    (void)mode;
    return 0;
}
int
finder_save_write(uint32_t save, const void *buf, uint32_t n)
{
    (void)save;
    (void)buf;
    (void)n;
    return -1;
}
uint32_t
finder_save_commit(uint32_t save)
{
    (void)save;
    return 0;
}
void
finder_save_abort(uint32_t save)
{
    (void)save;
}
void
sound_show_info(void)
{
}
void
sound_press_play(void)
{
}
void
sound_press_stop(void)
{
}
void
sound_toggle_background(void)
{
}
void
picture_show_info(void)
{
}
int
picture_prepare_fullscreen(UiWindow *w)
{
    return w != NULL;
}
void
picture_set_zoom(int mode)
{
    (void)mode;
}
void
picture_step(int dir)
{
    test_picture_direction = dir;
}
void
picture_rotate(int clockwise)
{
    (void)clockwise;
}
static int slideshow_seconds;
void
picture_slideshow_set(int seconds)
{
    slideshow_seconds = seconds;
}
int
picture_slideshow_running(void)
{
    return slideshow_seconds > 0;
}
void
ui_window_end_fullscreen(void)
{
    test_ui.fullscreen = NULL;
}
void
ui_window_toggle_fullscreen(UiWindow *w)
{
    test_ui.fullscreen = test_ui.fullscreen == w ? NULL : w;
}
int
ui_close_window(int idx)
{
    (void)idx;
    return 0;
}
void
app_get_info(void)
{
}
void
app_duplicate(void)
{
}
void
app_copy_to(int move)
{
    (void)move;
}
void
app_extract_zips(void)
{
}
void
app_compress_sel(void)
{
}
void
app_delete_sel(void)
{
}
void
app_delete_now(void)
{
}
void
app_put_away(void)
{
}
void
app_empty_trash(void)
{
}
void
app_rename_sel(void)
{
}
void
app_eject_sel(void)
{
}
void
app_refresh_front(void)
{
}
void
app_request_quit(void)
{
}
void
app_request_power(int reboot)
{
    (void)reboot;
}
void
app_select_all(void)
{
}
void
ui_window_set_frame(UiWindow *w, int x, int y, int width, int height)
{
    w->x = x;
    w->y = y;
    w->w = width;
    w->h = height;
}
void
ui_window_zoom_toggle(UiWindow *w)
{
    assert(w->has_zoom && w->zoomed);
    w->zoomed = 0;
    ui_window_set_frame(w, w->rest_x, w->rest_y, w->rest_w, w->rest_h);
}
void
ui_window_destroy(int idx)
{
    test_ui.windows[idx].in_use = 0;
    test_ui.active_win = -1;
    app_module_window_destroyed(idx);
}
void
ui_dismiss_popups(void)
{
    test_ui.windows[0].pop_open = 0;
}
void
ui_focus_desktop(void)
{
    test_ui.active_win = -1;
}
void
app_clear_sel(void)
{
}
void
app_set_view(int view)
{
    (void)view;
}
void
app_set_sort(int sort)
{
    (void)sort;
}
int
mixer_levels_get(int row, int *level, int *mute)
{
    (void)row;
    (void)level;
    (void)mute;
    return -1;
}
int
mixer_levels_set(int row, int level, int mute)
{
    (void)row;
    (void)level;
    (void)mute;
    return -1;
}
int
mixer_levels_commit(const char *when)
{
    (void)when;
    return -1;
}
void
mixer_alert_reset(void)
{
}
void
GrLine(int x1, int y1, int x2, int y2, GrColor c)
{
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    (void)c;
}
void
GrBox(int x1, int y1, int x2, int y2, GrColor c)
{
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    (void)c;
}
void
GrPlot(int x, int y, GrColor c)
{
    (void)x;
    (void)y;
    (void)c;
}
void
GrFilledBox(int x1, int y1, int x2, int y2, GrColor c)
{
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    (void)c;
}
void
GrDrawString(void *text, int length, int x, int y, const GrTextOption *opt)
{
    (void)text;
    (void)length;
    (void)x;
    (void)y;
    (void)opt;
}
GrColor(GrBlack)(void)
{
    return 0;
}
GrColor(GrWhite)(void)
{
    return 15;
}
static const struct _GR_colorInfo g_calc_colors = {.ncolors = 16, .white = 15};
const struct _GR_colorInfo *const GrColorInfo = &g_calc_colors;
GrFont GrFont_PC8x8;
GrFont GrFont_PC8x14;
void
app_search(void)
{
}
void
app_search_locate(void)
{
}
void
ui_menu_close(void)
{
    test_ui.menu_open = -1;
}
void
app_sync_menus(void)
{
}
int
app_connection_front(void)
{
    return 0;
}
int
app_connection_command(int cmd)
{
    (void)cmd;
    return 0;
}
int
app_connection_menu_enabled(int cmd, int enabled)
{
    (void)cmd;
    return enabled;
}
void
ui_invalidate(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
int
plat_clip_put(const char *text, int n)
{
    memcpy(clipboard, text, (size_t)n);
    clipboard[n] = '\0';
    return n;
}
int
plat_clip_get(char *out, int maxlen)
{
    int n;
    n = (int)strlen(clipboard);
    if (n > maxlen) {
        n = maxlen;
    }
    memcpy(out, clipboard, (size_t)n);
    return n;
}
long
GrMsecTime(void)
{
    return test_now;
}

UiState *
ui_get(void)
{
    return &test_ui;
}
void
ui_mem_refresh(void)
{
}
int
ui_window_front(void)
{
    return test_ui.active_win;
}
void
ui_menu_invalidate_open(void)
{
}
void
plat_beep(void)
{
    beeps++;
}
void
ui_invalidate_window(const UiWindow *w)
{
    (void)w;
    invalidations++;
}
void
ui_window_raise(int i)
{
    raised++;
    test_ui.active_win = i;
}
int
app_window_create(UiWindowKind kind, const char *title, int x, int y, int width,
                  int height)
{
    UiWindow *w;
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!test_ui.windows[i].in_use) {
            w = &test_ui.windows[i];
            memset(w, 0, sizeof(*w));
            w->in_use = 1;
            w->kind = kind;
            strcpy(w->title, title);
            w->x = x;
            w->y = y;
            w->w = width;
            w->h = height;
            test_ui.active_win = i;
            return i;
        }
    }
    return -1;
}
void
ui_window_content_rect(const UiWindow *w, int *x, int *y, int *cw, int *ch)
{
    *x = w->x + UI_FRAME;
    *y = w->y + UI_FRAME + UI_TITLEBAR_H;
    *cw = w->w - 2 * UI_FRAME;
    *ch = w->h - 2 * UI_FRAME - UI_TITLEBAR_H;
}
void
ui_field_draw(int x, int y, int w, int h, const char *text, UiTextField *f)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    assert(f->caret == (int)strlen(text));
    assert(f->sel_a == (g_selected ? 0 : f->caret));
    assert(f->sel_b == f->caret);
    g_field = *f;
}
static void
test_draw_button(int x, int y, int w, int h, const char *label, int pressed,
                 int is_default)
{
    (void)x;
    (void)y;
    assert(w == (label[0] == '0' ? 2 * CALC_BTN_W + CALC_GAP : CALC_BTN_W));
    assert(h
           == (label[0] == '=' || label[0] == '+' ? 2 * CALC_BTN_H + CALC_GAP
                                                  : CALC_BTN_H));
    if (pressed) {
        pressed_key = label[0];
    }
    assert(is_default
           == (test_ui.active_win >= 0 && label[0] == g_keys[g_key_focus].label[0]));
    drawn_buttons++;
}

int
app_catalog_entry(const char *id, FinderAppEntry *out)
{
    memset(out, 0, sizeof(*out));
    strcpy(out->id, id);
    if (strcmp(id, "CDPLAYER.APP") == 0) {
        strcpy(out->name, "CD-Player");
        out->show_label = 1;
        return 0;
    }
    if (strcmp(id, "MIXER.APP") == 0) {
        strcpy(out->name, "Sound mixer");
        out->show_label = 0;
        return 0;
    }
    assert(strcmp(id, "CALC.APP") == 0);
    strcpy(out->name, "Calculator");
    out->show_label = 1;
    return 0;
}

static int catalog_reads;
static void (*catalog_changed)(const char *logical);

int
app_catalog_read(FinderAppEntry *out, int capacity)
{
    assert(capacity >= 3);
    catalog_reads++;
    app_catalog_entry("CALC.APP", &out[0]);
    app_catalog_entry("CDPLAYER.APP", &out[1]);
    app_catalog_entry("MIXER.APP", &out[2]);
    return 3;
}

int
app_catalog_root(char *root, int capacity)
{
    assert(capacity >= (int)sizeof("C:/APPS"));
    strcpy(root, "C:/APPS");
    return 0;
}

void
fs_watch_changes(void (*changed)(const char *logical))
{
    catalog_changed = changed;
}
int
plat_dos_path(const char *logical, char *out, int n)
{
    assert(strlen(logical) < (size_t)n);
    strcpy(out, logical);
    return 0;
}

static int show_menu_title;

int
prefs_menu_title_enabled(void)
{
    return show_menu_title;
}

void
prefs_get(FinderPrefs *prefs)
{
    memset(prefs, 0, sizeof(*prefs));
    prefs->app_pin_count = 3;
    strcpy(prefs->app_pins[0], "CALC.APP");
    strcpy(prefs->app_pins[1], "CDPLAYER.APP");
    strcpy(prefs->app_pins[2], "MIXER.APP");
}

void
ui_zoom_cancel(void)
{
}
void
ui_error(const char *msg)
{
    assert(!msg);
}
void
ui_alert(const char *msg)
{
    (void)msg;
    g_alert_calls++;
}
int
ui_confirm(const char *msg, const char *cancel, const char *ok)
{
    (void)msg;
    (void)cancel;
    (void)ok;
    return 2;
}
int
fileui_pick_file(char *out, int n)
{
    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    return 0;
}
int
fs_volume_of(const char *logical)
{
    char c;

    if (logical == NULL || logical[1] != ':') {
        return 0;
    }
    c = logical[0];
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    return (int)c;
}
void
plat_log(const char *fmt, ...)
{
    (void)fmt;
}
static int audio_calls, audio_failure;

int
plat_opl_present(void)
{
    audio_calls++;
    return 1;
}

void
plat_opl_notes_off(void)
{
    audio_calls++;
}

int
plat_audio_open(int rate, int channels, int bits, int frames, int *got)
{
    (void)rate;
    (void)channels;
    (void)bits;
    audio_calls++;
    *got = frames;
    return audio_failure;
}

void
plat_audio_close(void)
{
    audio_calls++;
}
long
plat_audio_position_ms(void)
{
    return 125;
}

int
plat_audio_ready(void)
{
    audio_calls++;
    return 1;
}
int
plat_audio_write(const void *pcm, int bytes)
{
    (void)pcm;
    (void)bytes;
    audio_calls++;
    return 0;
}
int
plat_audio_drain(void)
{
    audio_calls++;
    return 1;
}
void
plat_audio_silence(void)
{
    audio_calls++;
}
void
plat_audio_pause(void)
{
    audio_calls++;
}
void
plat_audio_resume(void)
{
    audio_calls++;
}

static void
check_audio_ownership(void)
{
    AppInstance *first, *second;
    int32_t got;
    int before;

    first = calloc(1, sizeof(*first));
    second = calloc(1, sizeof(*second));
    assert(first && second);
    first->id = app_module_new_owner();
    second->id = app_module_new_owner();
    g_call = first;
    audio_failure = PLAT_AUDIO_NOCARD;
    assert(host_api.audio_open(first->id, 22050, 1, 16, 512, &got)
           == PLAT_AUDIO_NOCARD);
    audio_failure = 0;
    assert(host_api.audio_open(first->id, 22050, 1, 16, 512, &got) == 0 && got == 512);
    assert(app_module_audio_position_ms(first->id) == 125);
    host_api.audio_pause(first->id);
    before = audio_calls;
    assert(host_api.audio_open(first->id, 22050, 1, 16, 512, &got) == DF_APP_AUDIO_BUSY
           && got == 0);
    g_call = second;
    assert(host_api.audio_open(second->id, 22050, 1, 16, 512, &got) == DF_APP_AUDIO_BUSY
           && got == 0);
    assert(app_module_audio_position_ms(first->id) < 0);
    assert(app_module_audio_position_ms(second->id) < 0);
    host_api.audio_close(first->id);
    host_api.audio_close(second->id);
    host_api.audio_silence(second->id);
    host_api.audio_pause(second->id);
    host_api.audio_resume(second->id);
    assert(!host_api.audio_ready(second->id));
    assert(host_api.audio_write(second->id, "xx", 2) < 0);
    assert(host_api.audio_drain(second->id) < 0);
    assert(audio_calls == before);
    g_call = first;
    host_api.audio_resume(first->id);
    assert(host_api.audio_ready(first->id));
    assert(host_api.audio_write(first->id, "xx", 2) == 0);
    assert(host_api.audio_drain(first->id) == 1);
    host_api.audio_silence(first->id);
    assert(audio_calls == before + 5);
    g_call = second;
    assert(host_api.audio_open(second->id, 22050, 1, 16, 512, &got) == 0);
    host_api.audio_close(second->id);
    assert(host_api.audio_open(second->id, 22050, 1, 16, 512, &got) == 0);
    g_call = NULL;
    before = audio_calls;
    release_instance(first);
    assert(audio_calls == before);
    release_instance(second);
    assert(audio_calls == before + 1);
}

int
fs_cd_audio(int letter, FsCdTrack *out, int max, int *n)
{
    (void)letter;
    (void)out;
    (void)max;
    if (n != NULL) {
        *n = 0;
    }
    return 0;
}
int
plat_cd_toc(int letter, PlatCdToc *out)
{
    (void)letter;
    (void)out;
    return 0;
}
int
plat_cd_play(int letter, unsigned long start, unsigned long nframes)
{
    (void)letter;
    (void)start;
    (void)nframes;
    return 0;
}
int
plat_cd_stop(int letter)
{
    (void)letter;
    return 0;
}
int
plat_cd_resume(int letter)
{
    (void)letter;
    return 0;
}
int
plat_cd_position(int letter, unsigned long *frame, int *playing, int *paused)
{
    (void)letter;
    if (frame != NULL) {
        *frame = 0;
    }
    if (playing != NULL) {
        *playing = 0;
    }
    if (paused != NULL) {
        *paused = 0;
    }
    return 0;
}
int
plat_cd_busy(int letter)
{
    (void)letter;
    return 0;
}
void
plat_cd_keep_playing(int letter)
{
    (void)letter;
}
void
plat_log_step(unsigned long start, const char *fmt, ...)
{
    (void)start;
    (void)fmt;
}
unsigned long
plat_msec(void)
{
    return (unsigned long)test_now;
}
const char *
fs_err_text(int err)
{
    (void)err;
    return "";
}
int
fs_exists(const char *path)
{
    (void)path;
    return 0;
}

int
fs_is_dir(const char *path)
{
    (void)path;
    return 0;
}
int
app_open_folder(const char *path, int x, int y)
{
    (void)path;
    (void)x;
    (void)y;
    return -1;
}

int
app_storage_get(AppStorage *store, const char *id, const char *key, char *value,
                uint32_t capacity)
{
    (void)store;
    (void)id;
    (void)key;
    (void)value;
    (void)capacity;
    return -1;
}
int
app_storage_set(AppStorage *store, const char *id, const char *key, const char *value)
{
    (void)store;
    (void)id;
    (void)key;
    (void)value;
    return -1;
}
int
app_storage_commit(AppStorage *store, const char *id)
{
    (void)store;
    (void)id;
    return -1;
}
FILE *
app_resource_open(const char *id, const char *name)
{
    (void)id;
    (void)name;
    return NULL;
}
void
app_storage_dispose(AppStorage *store)
{
    (void)store;
}

static int
test_command(int cmd)
{
    uint32_t command;

    switch (cmd) {
    case CMD_COPY:
        command = CALC_COPY;
        break;
    case CMD_CUT:
        command = CALC_CUT;
        break;
    case CMD_PASTE:
        command = CALC_PASTE;
        break;
    case CMD_CLEAR:
        command = CALC_CLEAR;
        break;
    case CMD_SELECT_ALL:
        command = CALC_SELECT_ALL;
        break;
    default:
        return 0;
    }
    return dispatch(front_window(), DF_APP_EVENT_COMMAND, &command, sizeof(command));
}

static void
test_key_rect(const UiWindow *w, int i, int *x, int *y, int *width, int *height)
{
    DfAppRect rect = calc_key_rect(i);
    *x = w->x + UI_FRAME + rect.x;
    *y = w->y + UI_FRAME + UI_TITLEBAR_H + rect.y;
    *width = rect.w;
    *height = rect.h;
}

static int
test_hit(const UiWindow *w, int x, int y)
{
    return calc_hit(x - w->x - UI_FRAME, y - w->y - UI_FRAME - UI_TITLEBAR_H);
}

static void
check_menus(void)
{
    UiMenu *m;
    int i, found;

    assert(test_ui.menus[0].glyph.draw != NULL);
    for (i = 1; i < test_ui.nmenus; i++) {
        assert(test_ui.menus[i].glyph.draw != test_ui.menus[0].glyph.draw);
    }
    m = &test_ui.menus[0];
    assert(m->nitems == 12);
    assert(m->items[0].command == CMD_ABOUT);
    assert(strcmp(m->items[0].label, "About DOS Finder") == 0);
    assert(m->items[1].separator);
    assert(m->items[2].command == CMD_APP_ENTRY_BASE);
    assert(strcmp(m->items[2].label, "Calculator") == 0);
    assert(m->items[3].command == CMD_APP_ENTRY_BASE + 1);
    assert(strcmp(m->items[3].label, "CD-Player") == 0);
    assert(m->items[4].command == CMD_APP_ENTRY_BASE + 2);
    assert(strcmp(m->items[4].label, "Sound mixer") == 0);
    assert(m->items[4].shortcut == 0);
    assert(m->items[5].command == CMD_APPLICATIONS);
    assert(strcmp(m->items[5].label, "Applications") == 0);
    assert(m->items[5].submenu == UI_SUBMENU_ALTERNATE);
    assert(m->items[6].separator);
    assert(m->items[7].command == CMD_SETTINGS);
    assert(strcmp(m->items[7].label, "Settings") == 0);
    assert(m->items[8].command == CMD_SEARCH);
    assert(strcmp(m->items[8].label, "Search") == 0);
    assert(m->items[8].shortcut == GrKey_Alt_F7);
    assert(m->items[9].command == CMD_DOS_SHELL);
    assert(strcmp(m->items[9].label, "DOS Command Shell") == 0);
    assert(m->items[9].disabled && m->items[9].shortcut == 0);
    assert(m->items[10].separator);
    assert(m->items[11].command == CMD_QUIT);
    assert(strcmp(m->items[11].label, "Quit to DOS") == 0);
    assert(m->items[11].shortcut == GrKey_Control_Q);
    test_dos = 1;
    menu_build_df(m);
    assert(!m->items[9].disabled);
    shell_calls = 0;
    menus_handle_command(CMD_DOS_SHELL);
    assert(shell_calls == 1);
    test_dos = 0;
    menu_build_df(m);
    for (i = 0; i < m->nitems; i++) {
        assert(m->items[i].command != CMD_HELP);
    }
    m = &test_ui.alternate_submenu;
    assert(m->nitems == 3);
    assert(strcmp(ui_menu_row(m, 0)->label, "Calculator") == 0);
    assert(ui_menu_row(m, 0)->command == CMD_APP_ENTRY_BASE);
    for (i = 0; i < m->nitems; i++) {
        assert(strcmp(ui_menu_row(m, i)->label, "Open Applications Folder") != 0);
    }
    m = &test_ui.menus[test_ui.nmenus - 1];
    assert(strcmp(m->title, "Help") == 0);
    assert(m->nitems == 3);
    assert(m->items[1].command == CMD_FIRST_USE && !m->items[1].disabled);
    assert(strcmp(m->items[1].label, "First time use") == 0);
    assert(m->items[1].shortcut == 0);
    assert(strcmp(m->items[0].label, "Help") == 0);
    assert(m->items[0].command == CMD_HELP);
    assert(m->items[0].shortcut == GrKey_F1);
    assert(!m->items[0].disabled);
    assert(strcmp(m->items[2].label, "General Shortcuts") == 0);
    assert(m->items[2].command == CMD_SHORTCUTS && !m->items[2].disabled);
    g_help_topic = -1;
    menus_handle_command(m->items[2].command);
    assert(g_help_topic == HELP_SHORTCUTS);
    found = 0;
    for (i = 0; i < test_ui.nmenus; i++) {
        m = &test_ui.menus[i];
        if (strcmp(m->title, "Window") == 0) {
            assert(m->items[0].command == CMD_MAXIMIZE && m->items[0].disabled);
            assert(m->items[1].command == CMD_DESKTOP && !m->items[1].disabled);
            assert(strcmp(m->items[1].label, "Desktop") == 0);
            assert(m->items[2].separator);
            assert(m->items[3].command == CMD_WINDOW_BASE);
            assert(strcmp(m->items[3].label, "Calculator") == 0);
            found = 1;
        }
    }
    assert(found);
}

static void
check_desktop_command(void)
{
    UiWindow *zoomed, *covering, *clear, *wide;
    UiMenu *m;
    UiBox label;

    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = test_ui.menu_open = -1;
    menu_add_window_menu();
    m = &test_ui.menus[0];
    assert(m->nitems == 4 && m->items[3].disabled);
    assert(strcmp(m->items[3].label, "Empty") == 0);
    assert(m->items[1].command == CMD_DESKTOP && !m->items[1].disabled);

    assert(app_window_create(UI_WK_FOLDER, "Zoomed", 2, 22, 636, 456) == 0);
    zoomed = &test_ui.windows[0];
    zoomed->z = 2;
    zoomed->has_zoom = zoomed->zoomed = zoomed->pop_open = 1;
    zoomed->rest_x = 45;
    zoomed->rest_y = 60;
    zoomed->rest_w = 400;
    zoomed->rest_h = 280;
    assert(app_window_create(UI_WK_DIALOG, "Covering", 350, 24, 130, 170) == 1);
    covering = &test_ui.windows[1];
    covering->z = 4;
    assert(app_window_create(UI_WK_DIALOG, "Clear", 380, 100, 230, 140) == 2);
    clear = &test_ui.windows[2];
    clear->z = 1;
    assert(app_window_create(UI_WK_DIALOG, "Wide", 10, 20, 620, 400) == 3);
    wide = &test_ui.windows[3];
    wide->has_grow = 1;
    wide->min_w = 360;
    wide->z = 3;
    test_ui.active_win = 0;
    test_ui.ndesk = 2;
    test_ui.desk[0].x = 584;
    test_ui.desk[0].y = 28;
    test_ui.desk[0].selected = 1;
    test_ui.desk[1].x = 504;
    test_ui.desk[1].y = 28;
    strcpy(test_ui.desk[1].label, "A long desktop item");
    ui_screen_label_box(520, 64, test_ui.desk[1].label, 640, &label);
    menus_sync_windows();
    assert(strcmp(m->items[0].label, "Restore") == 0);
    assert(m->items[3].command == CMD_WINDOW_BASE + 1);

    test_ui.modal.open = 1;
    menus_handle_command(m->items[1].command);
    assert(test_ui.active_win == 0 && zoomed->zoomed && zoomed->pop_open);
    test_ui.modal.open = 0;
    menus_handle_command(m->items[1].command);
    assert(test_ui.active_win == -1 && test_ui.desk[0].selected);
    assert(!zoomed->zoomed && !zoomed->pop_open);
    assert(zoomed->x == 45 && zoomed->y == 60 && zoomed->w == 400);
    assert(covering->x + covering->w + UI_SHADOW == label.x && covering->y == 24);
    assert(clear->x == 380 && clear->w == 230);
    assert(wide->x == 0 && wide->w + UI_SHADOW == label.x);
    assert(zoomed->z == 2 && covering->z == 4 && clear->z == 1 && wide->z == 3);
    menus_sync_windows();
    assert(m->items[0].disabled && strcmp(m->items[0].label, "Maximize") == 0);
    test_ui.desk[1].x = 304;
    menus_handle_command(m->items[1].command);
    assert(wide->x == 0 && wide->w == wide->min_w);
    menus_handle_command(m->items[3].command);
    assert(test_ui.active_win == 1);
}

static void
sequence(const char *keys, const char *expect)
{
    g_call = g_apps;
    while (*keys) {
        calc_input((unsigned char)*keys++);
    }
    g_call = NULL;
    assert(strcmp(g_readout, expect) == 0);
}

static int
key(UiWindow *w, int code, int mods)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = code;
    ev.kbstat = mods;
    return w->capture_key(w, &ev);
}

static void
mouse(UiWindow *w, int type, int button, int x, int y)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.p1 = button;
    ev.p2 = x;
    ev.p3 = y;
    w->event_content(w, &ev);
}

static void
test_playback_host(void)
{
    DfAppWindow win;
    DfAppDialogRequest req;
    DfAppActivityDesc desc;
    uint32_t act, op;
    int entered, i;

    entered = app_module_enter_linked("PICTURE.APP", "Picture Viewer");
    assert(entered == 2);
    assert(g_pic_host != NULL);
    win = g_pic_host->window_create(g_pic_app, "Picture", 200, 120);
    assert(win != 0);
    memset(&req, 0, sizeof(req));
    req.size = sizeof(req);
    req.kind = DF_APP_DIALOG_ALERT;
    req.window = win;
    req.token = 7;
    memcpy(req.text, "Held", 5);
    g_alert_calls = 0;
    g_pic_dialogs = 0;
    assert(g_pic_host->dialog_request(g_pic_app, &req) == DF_APP_OK);
    assert(g_alert_calls == 0);
    app_module_leave_linked(entered);
    assert(g_alert_calls == 1);
    assert(g_pic_dialogs == 1);
    assert(g_pic_dialog.token == 7 && g_pic_dialog.result == 1);

    g_alert_calls = 0;
    g_pic_dialogs = 0;
    entered = app_module_enter_linked("PICTURE.APP", "Picture Viewer");
    assert(entered == 1);
    win = g_pic_host->window_create(g_pic_app, "Picture", 180, 100);
    assert(win != 0);
    req.window = win;
    req.token = 8;
    assert(g_pic_host->dialog_request(g_pic_app, &req) == DF_APP_OK);
    ui_window_destroy(test_ui.active_win);
    app_module_leave_linked(entered);
    assert(g_alert_calls == 0 && g_pic_dialogs == 0);

    g_pic_holds = 0;
    g_pic_releases = 0;
    entered = app_module_enter_linked("PICTURE.APP", "Picture Viewer");
    assert(entered == 1);
    memset(&desc, 0, sizeof(desc));
    desc.size = sizeof(desc);
    desc.activity_class = DF_APP_ACTIVITY_STREAM;
    act = g_pic_host->activity_register(g_pic_app, &desc);
    assert(act != 0);
    app_module_leave_linked(entered);
    op = 0;
    assert(app_activity_acquire(DF_APP_HOLD_MUTATION, DF_APP_ACTIVITY_STREAM, 0, &op)
           == 0);
    assert(g_pic_holds == 1);
    app_activity_release_op(op);
    assert(g_pic_releases == 1);
    entered = app_module_enter_linked("PICTURE.APP", "Picture Viewer");
    assert(entered == 1);
    g_pic_host->activity_unregister(g_pic_app, act);
    app_module_leave_linked(entered);

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (test_ui.windows[i].in_use) {
            ui_window_destroy(i);
        }
    }
    app_module_collect();
}

static int
bind_menu_fixture(const char *id, const char *name, int (*register_menus)(void))
{
    int entered, slot;

    entered = app_module_enter_linked(id, name);
    assert(entered == 2 && register_menus() == 0);
    slot = app_window_create(UI_WK_DIALOG, name, 20, 40, 320, 100);
    assert(slot >= 0 && app_module_bind_window(slot) == 0);
    app_module_leave_linked(entered);
    return slot;
}

int
main(void)
{
    UiWindow *w;
    long saved_now;
    int i, x, y, cx, cy, cw, ch, width, height, before, entered, menu_slot;

    app_launch_id("CALC.APP");
    assert(test_ui.windows[test_ui.active_win].context_tag == HELP_CALC);
    entered = app_module_enter_linked("CALC.APP", "Calculator");
    assert(entered == 1);
    assert(host_api.window_set_help_topic(g_app, g_window, "missing.md")
           == DF_APP_ERROR);
    assert(test_ui.windows[test_ui.active_win].context_tag == HELP_CALC);
    assert(host_api.window_set_help_topic(g_app + 1, g_window, "mixer.md")
           == DF_APP_ERROR);
    assert(host_api.window_set_help_topic(g_app, g_window, "mixer.md") == DF_APP_OK);
    assert(test_ui.windows[test_ui.active_win].context_tag == HELP_MIXER);
    assert(host_api.window_set_help_topic(g_app, g_window, NULL) == DF_APP_OK);
    assert(test_ui.windows[test_ui.active_win].context_tag == -1);
    assert(host_api.window_set_help_topic(g_app, g_window, "calc.md") == DF_APP_OK);
    app_module_leave_linked(entered);
    sequence("2+3*4=", "20");
    sequence("C8-3=", "5");
    sequence("C8/4=", "2");
    sequence("C2+*3=", "6");
    sequence("C2+3+4=", "9");
    sequence("C2-3=", "-1");
    sequence("C1/3=", "0.3333333333");
    sequence("C.5+.25=", "0.75");
    sequence("C1..2", "1.2");
    sequence("C0003", "3");
    sequence("C1234567890123", "123456789012");
    sequence("\b\b", "1234567890");
    sequence("C8+\b2=", "10");
    sequence("C12\b\b\b", "0");
    sequence("C1/0=", "Error");
    assert(beeps == 1);
    sequence("+", "Error");
    sequence("4", "4");
    sequence("C999999999999+1=", "Error");
    assert(beeps == 2);
    sequence("C1/0=C", "0");
    assert(!g_op && !g_error);
    sequence("9=2", "2");
    sequence("C0.1+0.2=", "0.3");
    sequence("C1-2*999999999999=", "Error");

    w = &test_ui.windows[0];
    assert(w->in_use && w->kind == UI_WK_DIALOG);
    assert(!w->has_grow && !w->has_zoom);
    assert(w->x >= 0 && w->y >= UI_MENUBAR_H);
    assert(w->x + w->w <= 640 && w->y + w->h <= 480);
    test_ui.menu_open = -1;
    menus_init();
    assert(catalog_reads == 1 && catalog_changed);
    catalog_changed("C:/APPS2/OTHER.APP");
    app_menu_prepare(0);
    assert(catalog_reads == 1);
    catalog_changed("c:/apps/OTHER.APP/MANIFEST.INI");
    catalog_changed("C:/APPS/OTHER.APP/MAIN.APP");
    app_menu_prepare(1);
    assert(catalog_reads == 1);
    app_menu_prepare(0);
    assert(catalog_reads == 2);
    app_menu_prepare(0);
    assert(catalog_reads == 2);
    test_ui.active_win = -1;
    menus_apply_front();
    check_menus();
    menu_slot = bind_menu_fixture("EDITOR.APP", "Text Editor", editor_register_menus);
    test_editor_front = 1;
    menus_apply_front();
    check_menus();
    assert(strcmp(test_ui.menus[2].items[0].label, "Undo") == 0);
    test_editor_front = 0;
    ui_window_destroy(menu_slot);
    app_module_collect();
    menu_slot =
        bind_menu_fixture("PICTURE.APP", "Picture Viewer", picture_register_menus);
    test_picture_front = 1;
    menus_apply_front();
    check_menus();
    assert(strcmp(test_ui.menus[2].title, "Image") == 0);
    test_picture_front = 0;
    ui_window_destroy(menu_slot);
    app_module_collect();
    test_ui.active_win = 0;
    menus_apply_front();
    check_menus();
    assert(test_ui.nmenus == 5);
    assert(strcmp(test_ui.menus[1].title, "File") == 0);
    assert(test_ui.menus[1].nitems == 1);
    assert(test_ui.menus[1].items[0].command == CMD_CLOSE);
    assert(strcmp(test_ui.menus[2].title, "Edit") == 0);
    assert(test_ui.menus[2].nitems == 5);
    assert(test_ui.menus[2].items[0].command == CMD_APP_ACTION_BASE + CALC_CUT);
    assert(test_ui.menus[2].items[0].disabled);
    assert(test_ui.menus[2].items[1].command == CMD_APP_ACTION_BASE + CALC_COPY);
    assert(test_ui.menus[2].items[2].command == CMD_APP_ACTION_BASE + CALC_PASTE);
    assert(test_ui.menus[2].items[3].command == CMD_APP_ACTION_BASE + CALC_CLEAR);
    assert(test_ui.menus[2].items[4].command == CMD_APP_ACTION_BASE + CALC_SELECT_ALL);
    menus_apply_front();
    assert(test_ui.menu_context[0] == '\0');
    show_menu_title = 1;
    menus_apply_front();
    assert(strcmp(test_ui.menu_context, "Calculator") == 0);
    assert(test_ui.menus[2].items[0].disabled);
    assert(menus_shortcut_command(GrKey_Control_W) == CMD_CLOSE);
    assert(menus_shortcut_command(GrKey_Control_Q) == CMD_QUIT);
    assert(menus_shortcut_command(GrKey_Control_C) == CMD_APP_ACTION_BASE + CALC_COPY);
    assert(menus_shortcut_command(GrKey_Control_V) == CMD_APP_ACTION_BASE + CALC_PASTE);
    assert(menus_shortcut_command(GrKey_Control_A)
           == CMD_APP_ACTION_BASE + CALC_SELECT_ALL);
    assert(menus_shortcut_command(GrKey_Control_X) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Control_N) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Alt_F7) == CMD_SEARCH);
    test_ui.kb_shift = 1;
    assert(menus_shortcut_command(GrKey_Delete) == CMD_NONE);
    test_ui.kb_shift = 0;
    test_ui.active_win = -1;
    menus_apply_front();
    assert(strcmp(test_ui.menu_context, "DOS-Finder") == 0);
    show_menu_title = 0;
    menus_apply_front();
    assert(test_ui.menu_context[0] == '\0');
    assert(strcmp(test_ui.menus[3].title, "View") == 0);
    assert(menus_shortcut_command(GrKey_Delete) == CMD_DELETE);
    assert(menus_shortcut_command(GrKey_Control_Backspace) == CMD_DELETE);
    test_ui.kb_shift = 1;
    assert(menus_shortcut_command(GrKey_Delete) == CMD_DELETE_NOW);
    assert(menus_shortcut_command(GrKey_Control_Backspace) == CMD_DELETE);
    test_ui.kb_shift = 0;
    menu_slot = bind_menu_fixture("SOUND.APP", "Sound Player", sound_register_menus);
    test_sound_front = 1;
    menus_apply_front();
    assert(app_menu_owner() != 0);
    assert(test_ui.nmenus == 5);
    assert(strcmp(test_ui.menus[1].title, "File") == 0);
    assert(test_ui.menus[1].nitems == 4);
    assert(test_ui.menus[1].items[0].command == CMD_OPEN);
    assert(test_ui.menus[1].items[1].command == CMD_CLOSE);
    assert(test_ui.menus[1].items[2].separator);
    assert(test_ui.menus[1].items[3].command == CMD_SND_INFO);
    assert(strcmp(test_ui.menus[1].items[3].label, "Sound information") == 0);
    assert(strcmp(test_ui.menus[2].title, "Controls") == 0);
    assert(test_ui.menus[2].nitems == 4);
    assert(test_ui.menus[2].items[0].command == CMD_SND_PLAY);
    assert(strcmp(test_ui.menus[2].items[0].label, "Play") == 0);
    assert(test_ui.menus[2].items[0].shortcut == GrKey_Space);
    assert(test_ui.menus[2].items[0].shortcut_letter == 0);
    assert(test_ui.menus[2].items[1].command == CMD_SND_STOP);
    assert(strcmp(test_ui.menus[2].items[1].label, "Stop") == 0);
    assert(test_ui.menus[2].items[1].shortcut == GrKey_Control_S);
    assert(test_ui.menus[2].items[1].shortcut_letter == 'S');
    assert(test_ui.menus[2].items[2].separator);
    assert(test_ui.menus[2].items[3].command == CMD_SND_SOUNDBG);
    assert(strcmp(test_ui.menus[2].items[3].label, "Always keep on playing") == 0);
    assert(test_ui.menus[2].items[3].shortcut == 0);
    assert(menus_shortcut_command(GrKey_Space) == CMD_SND_PLAY);
    assert(menus_shortcut_command(GrKey_Control_S) == CMD_SND_STOP);
    assert(menus_shortcut_command(GrKey_Control_O) == CMD_OPEN);
    assert(menus_shortcut_command(GrKey_Control_I) == CMD_SND_INFO);
    assert(menus_shortcut_command(GrKey_Control_W) == CMD_CLOSE);
    assert(menus_shortcut_command(GrKey_Control_Q) == CMD_QUIT);
    assert(menus_shortcut_command(GrKey_Control_N) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Delete) == CMD_NONE);
    test_sound_playing = 1;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Pause") == 0);
    test_sound_playing = 0;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Play") == 0);
    check_menus();
    test_sound_front = 0;
    ui_window_destroy(menu_slot);
    app_module_collect();
    test_ui.active_win = -1;
    menus_apply_front();
    menu_slot = bind_menu_fixture("CDPLAYER.APP", "CD-Player", cd_register_menus);
    test_cd_front = 1;
    test_cd_playing = 0;
    test_cd_can_play = 1;
    test_cd_can_prev = 0;
    test_cd_can_next = 1;
    test_cd_drives = 2;
    test_cd_tracks = 3;
    test_cd_chose_drive = -1;
    test_cd_chose_track = -1;
    menus_apply_front();
    assert(test_ui.nmenus == 6);
    assert(strcmp(test_ui.menus[1].title, "File") == 0);
    assert(test_ui.menus[1].nitems == 4);
    assert(test_ui.menus[1].items[0].command == CMD_NONE);
    assert(test_ui.menus[1].items[0].submenu);
    assert(strcmp(test_ui.menus[1].items[0].label, "Open") == 0);
    assert(test_ui.menus[1].items[0].shortcut == 0);
    assert(test_ui.menus[1].items[1].command == CMD_CLOSE);
    assert(test_ui.menus[1].items[2].separator);
    assert(test_ui.menus[1].items[3].command == CMD_CD_INFO);
    assert(strcmp(test_ui.menus[1].items[3].label, "Track information") == 0);
    assert(strcmp(test_ui.menus[2].title, "Controls") == 0);
    assert(test_ui.menus[2].nitems == 5);
    assert(test_ui.menus[2].items[0].command == CMD_CD_PLAY);
    assert(strcmp(test_ui.menus[2].items[0].label, "Play") == 0);
    assert(test_ui.menus[2].items[0].shortcut == GrKey_Space);
    assert(!test_ui.menus[2].items[0].disabled);
    assert(test_ui.menus[2].items[1].command == CMD_CD_STOP);
    assert(test_ui.menus[2].items[1].shortcut == GrKey_Control_S);
    assert(test_ui.menus[2].items[1].shortcut_letter == 'S');
    assert(!test_ui.menus[2].items[1].disabled);
    assert(test_ui.menus[2].items[2].separator);
    assert(test_ui.menus[2].items[3].command == CMD_CD_PREV);
    assert(test_ui.menus[2].items[3].shortcut == GrKey_Control_Left);
    assert(test_ui.menus[2].items[3].disabled);
    assert(test_ui.menus[2].items[4].command == CMD_CD_NEXT);
    assert(test_ui.menus[2].items[4].shortcut == GrKey_Control_Right);
    assert(!test_ui.menus[2].items[4].disabled);
    assert(strcmp(test_ui.menus[3].title, "Tracks") == 0);
    assert(test_ui.menus[3].more != NULL);
    assert(test_ui.menus[3].nitems == 3);
    assert(strcmp(ui_menu_row(&test_ui.menus[3], 0)->label, "Track 01") == 0);
    assert(ui_menu_row(&test_ui.menus[3], 2)->command == CMD_CD_TRACK_BASE + 2);
    assert(test_ui.submenu.nitems == 2);
    assert(strcmp(ui_menu_row(&test_ui.submenu, 0)->label, "D:") == 0);
    assert(strcmp(ui_menu_row(&test_ui.submenu, 1)->label, "E:") == 0);
    assert(ui_menu_row(&test_ui.submenu, 1)->command == CMD_CD_DRIVE_BASE + 1);
    assert(menus_shortcut_command(GrKey_Space) == CMD_CD_PLAY);
    assert(menus_shortcut_command(GrKey_Control_S) == CMD_CD_STOP);
    assert(menus_shortcut_command(GrKey_Control_Left) == CMD_CD_PREV);
    assert(menus_shortcut_command(GrKey_Control_Right) == CMD_CD_NEXT);
    test_ui.kb_ctrl = 1;
    assert(menus_shortcut_command(GrKey_Left) == CMD_CD_PREV);
    assert(menus_shortcut_command(GrKey_Right) == CMD_CD_NEXT);
    test_ui.kb_ctrl = 0;
    assert(menus_shortcut_command(GrKey_Control_W) == CMD_CLOSE);
    assert(menus_shortcut_command(GrKey_Control_I) == CMD_CD_INFO);
    assert(menus_shortcut_command(GrKey_Control_Q) == CMD_QUIT);
    assert(menus_shortcut_command(GrKey_Control_O) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Control_N) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Delete) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_Escape) == CMD_NONE);
    assert(menus_shortcut_command(GrKey_F1) == CMD_HELP);
    assert(menus_shortcut_command(GrKey_Alt_F7) == CMD_SEARCH);
    test_cd_playing = 1;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Pause") == 0);
    test_cd_playing = 0;
    test_cd_can_play = 0;
    test_cd_can_next = 0;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Play") == 0);
    assert(test_ui.menus[2].items[0].disabled);
    assert(test_ui.menus[2].items[1].disabled);
    assert(test_ui.menus[2].items[4].disabled);
    check_menus();
    menus_handle_command(CMD_CD_DRIVE_BASE + 1);
    menus_handle_command(CMD_CD_TRACK_BASE + 2);
    assert(test_cd_chose_drive == 1);
    assert(test_cd_chose_track == 2);
    assert(app_menu_checked(CMD_CD_TRACK_BASE + 2) == 1);
    test_cd_front = 0;
    ui_window_destroy(menu_slot);
    assert(test_ui.menus[3].more == NULL && test_ui.submenu.more == NULL);
    app_module_collect();
    test_ui.active_win = 0;
    menus_apply_front();
    assert(test_ui.menus[2].nitems == 5);
    sequence("C12.5", "12.5");
    assert(test_command(CMD_COPY));
    assert(strcmp(clipboard, "12.5") == 0);
    assert(test_command(CMD_CUT));
    assert(strcmp(g_readout, "12.5") == 0);
    assert(test_command(CMD_SELECT_ALL));
    w->draw_content(w);
    assert(g_field.sel_a == 0 && g_field.sel_b == 4);
    sequence("3", "3");
    assert(!g_selected);
    assert(test_command(CMD_SELECT_ALL));
    sequence("\b", "0");
    sequence("C2+", "2");
    strcpy(clipboard, " -3.5\r\n");
    assert(test_command(CMD_PASTE));
    sequence("=", "-1.5");
    before = beeps;
    strcpy(clipboard, "1+2");
    test_command(CMD_PASTE);
    assert(beeps == before + 1 && strcmp(g_readout, "-1.5") == 0);
    strcpy(clipboard, "1234567890123");
    test_command(CMD_PASTE);
    assert(beeps == before + 2 && strcmp(g_readout, "-1.5") == 0);
    strcpy(clipboard, "1.2.3");
    test_command(CMD_PASTE);
    assert(beeps == before + 3);
    strcpy(clipboard, "");
    test_command(CMD_PASTE);
    assert(beeps == before + 4);
    sequence("C1/0=", "Error");
    strcpy(clipboard, "42");
    test_command(CMD_PASTE);
    assert(!g_error && strcmp(g_readout, "42") == 0);
    assert(test_command(CMD_SELECT_ALL));
    assert(test_command(CMD_CLEAR));
    assert(!g_selected && !g_op && !g_error);
    assert(strcmp(g_readout, "0") == 0);
    assert(!test_command(CMD_CLOSE));
    test_ui.active_win = -1;
    assert(!test_command(CMD_PASTE));
    test_ui.active_win = 0;
    drawn_buttons = 0;
    sequence("6*7=", "42");
    app_launch_id("CALC.APP");
    assert(raised == 1 && !test_ui.windows[1].in_use);
    assert(strcmp(g_readout, "42") == 0);
    assert(!key(w, GrKey_Control_Q, GRKBS_CTRL));
    assert(!key(w, GrKey_Control_W, GRKBS_CTRL));
    assert(!key(w, GrKey_Control_V, GRKBS_CTRL));
    assert(!key(w, '1', GRKBS_CTRL));
    assert(!key(w, 'x', 0));
    assert(key(w, GrKey_Escape, 0));
    assert(key(w, '7', 0));
    assert(key(w, '+', 0));
    assert(key(w, '5', 0));
    assert(key(w, GrKey_Return, 0));
    assert(strcmp(g_readout, "12") == 0);
    assert(key(w, 'c', 0));
    assert(key(w, '8', 0));
    assert(key(w, GrKey_BackSpace, 0));
    assert(strcmp(g_readout, "0") == 0);
    w->draw_content(w);
    assert(g_field.focused && drawn_buttons == CALC_NKEYS);
    test_ui.active_win = -1;
    w->draw_content(w);
    assert(!g_field.focused);
    test_ui.active_win = 0;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    for (i = 0; i < CALC_NKEYS; i++) {
        test_key_rect(w, i, &x, &y, &width, &height);
        assert(x >= cx && x + width <= cx + cw);
        assert(y >= cy && y + height <= cy + ch);
        assert(test_hit(w, x + 1, y + 1) == i);
        assert(test_hit(w, x + width - 1, y + height - 1) == i);
    }
    test_key_rect(w, 4, &x, &y, &width, &height); /* 7 */
    mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 1, y + 1);
    assert(test_ui.tracking == UI_TRACK_BTN && g_down == 4 && g_over);
    mouse(w, GREV_MMOVE, 0, 0, 0);
    assert(!g_over);
    mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, 0, 0);
    assert(strcmp(g_readout, "0") == 0 && g_down == -1);
    mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 1, y + 1);
    mouse(w, GREV_MMOVE, 0, 0, 0);
    mouse(w, GREV_MMOVE, 0, x + 1, y + 1);
    assert(g_over);
    mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, x + 1, y + 1);
    assert(strcmp(g_readout, "7") == 0 && g_down == -1);
    assert(g_key_focus == 4);
    assert(key(w, GrKey_Tab, GRKBS_SHIFT) && g_key_focus == 3);
    assert(key(w, GrKey_BackTab, 0) && g_key_focus == 2);
    test_now = 1000;
    assert(key(w, '=', 0));
    assert(app_module_wake(DF_APP_WORK_NORMAL, 2000) == 1100);
    assert(app_module_wake(DF_APP_WORK_NORMAL, 1050) == 1050);
    pressed_key = 0;
    w->draw_content(w);
    assert(pressed_key == '=');
    before = invalidations;
    test_now = 1099;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)test_now);
    assert(invalidations == before && g_key_down >= 0);
    test_now = 1100;
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)test_now);
    assert(invalidations == before + 1 && g_key_down == -1);
    assert(app_module_wake(DF_APP_WORK_NORMAL, 2000) == 2000);
    saved_now = test_now;
    before = invalidations;
    test_now = (long)0xFFFFFFF0u;
    assert(app_module_schedule_id("CALC.APP", 2, 100, DF_APP_WORK_NORMAL) == 0);
    app_module_tick(DF_APP_WORK_MODAL, 0x30ul);
    app_module_tick(DF_APP_WORK_SCREENSAVER, 0x30ul);
    app_module_tick(DF_APP_WORK_NORMAL, 0x30ul);
    assert(invalidations == before);
    assert(app_module_wake(DF_APP_WORK_NORMAL, 0x100) == (long)0x54);
    assert(app_module_wake(DF_APP_WORK_MODAL, 0x100) == 0x100);
    assert(app_module_wake(DF_APP_WORK_SCREENSAVER, 0x100) == 0x100);
    test_now = 0x54;
    app_module_tick(DF_APP_WORK_NORMAL, 0x54ul);
    assert(invalidations == before);
    assert(app_module_wake(DF_APP_WORK_NORMAL, 0x100) == 0x100);
    test_now = 5000;
    assert(app_module_schedule_id("CALC.APP", 3, 0,
                                  DF_APP_WORK_NORMAL | DF_APP_WORK_MODAL
                                      | DF_APP_WORK_SCREENSAVER)
           == 0);
    app_module_tick(DF_APP_WORK_MODAL, 5000ul);
    assert(app_module_wake(DF_APP_WORK_NORMAL, 9000) == 9000);
    assert(app_module_wake(DF_APP_WORK_SCREENSAVER, 9000) == 9000);
    /* An alert keeps the app on the stack. Modal work still runs. */
    entered = app_module_enter_linked("CALC.APP", "Calculator");
    assert(entered == 1);
    g_key_down = 4;
    test_now = 6000;
    before = invalidations;
    assert(app_module_schedule_id("CALC.APP", 1, 0, DF_APP_WORK_MODAL) == 0);
    app_module_tick(DF_APP_WORK_MODAL, 6000ul);
    assert(invalidations == before + 1 && g_key_down == -1);
    app_module_leave_linked(entered);
    test_now = saved_now;
    pressed_key = 0;
    w->draw_content(w);
    assert(pressed_key == 0);
    assert(key(w, '0', 0));
    test_now = 1150;
    assert(key(w, '3', 0));
    pressed_key = 0;
    w->draw_content(w);
    assert(pressed_key == '3' && app_module_wake(DF_APP_WORK_NORMAL, 2000) == 1250);
    assert(key(w, GrKey_Escape, 0));
    pressed_key = 0;
    w->draw_content(w);
    assert(pressed_key == 'C');
    mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 1, y + 1);
    assert(g_key_down == -1);
    mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, 0, 0);
    assert(key(w, '1', 0));
    assert(app_module_schedule_id("CALC.APP", 4, 5000,
                                  DF_APP_WORK_NORMAL | DF_APP_WORK_MODAL
                                      | DF_APP_WORK_SCREENSAVER)
           == 0);
    before = invalidations;
    assert(w->close_query(w));
    ui_window_destroy((int)(w - test_ui.windows));
    app_module_collect();
    assert(app_module_wake(DF_APP_WORK_NORMAL, 2000) == 2000);
    test_now = 20000;
    app_module_tick(DF_APP_WORK_NORMAL, 20000ul);
    app_module_tick(DF_APP_WORK_MODAL, 20000ul);
    app_module_tick(DF_APP_WORK_SCREENSAVER, 20000ul);
    assert(invalidations == before);
    app_launch_id("CALC.APP");
    assert(strcmp(g_readout, "0") == 0);
    w = &test_ui.windows[test_ui.active_win];
    w->edit_field = fake_edit_field;
    w->capture_key = capture_edit_menu;
    menus_handle_command(CMD_COPY);
    assert(menu_field_key == GrKey_Control_C);
    menus_handle_command(CMD_PASTE);
    assert(menu_field_key == GrKey_Control_V);
    menus_handle_command(CMD_UNDO);
    assert(menu_field_key == GrKey_Control_Z);
    menus_handle_command(CMD_REDO);
    assert(menu_field_key == GrKey_Control_Y);
    assert(menus_shortcut_command(GrKey_Control_Y) == CMD_REDO);
    menus_handle_command(CMD_CLEAR);
    assert(menu_field_key == GrKey_Control_Y);
    menu_field.sel_b = 1;
    menus_handle_command(CMD_CLEAR);
    assert(menu_field_key == GrKey_Delete);
    ui_window_destroy((int)(w - test_ui.windows));
    app_module_collect();
    test_playback_host();
    menu_slot =
        bind_menu_fixture("PICTURE.APP", "Picture Viewer", picture_register_menus);
    w = &test_ui.windows[menu_slot];
    w->kind = UI_WK_PICTURE;
    w->draw_content = NULL;
    w->edit_field = NULL;
    w->capture_key = NULL;
    test_picture_front = 1;
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].title, "Image") == 0);
    assert(!test_ui.menus[2].items[0].disabled && !test_ui.menus[2].items[1].disabled);
    assert(test_ui.menus[2].items[0].command == CMD_PIC_FULLSCREEN);
    assert(strcmp(test_ui.menus[2].items[0].label, "Fullscreen") == 0);
    assert(strcmp(test_ui.menus[2].items[1].label, "Slideshow") == 0);
    assert(test_ui.menus[2].items[1].submenu && test_ui.submenu.nitems == 6);
    assert(strcmp(test_ui.submenu.items[0].label, "5 sec") == 0);
    assert(strcmp(test_ui.submenu.items[1].label, "10 sec") == 0);
    assert(strcmp(test_ui.submenu.items[2].label, "30 sec") == 0);
    assert(strcmp(test_ui.submenu.items[3].label, "1 min") == 0);
    assert(test_ui.submenu.items[5].disabled);
    menus_handle_command(test_ui.submenu.items[0].command);
    assert(slideshow_seconds == 5);
    menus_handle_command(test_ui.submenu.items[1].command);
    assert(slideshow_seconds == 10);
    menus_handle_command(test_ui.submenu.items[2].command);
    assert(slideshow_seconds == 30);
    menus_handle_command(test_ui.submenu.items[3].command);
    assert(slideshow_seconds == 60);
    menus_apply_front();
    assert(!test_ui.submenu.items[5].disabled);
    menus_handle_command(test_ui.submenu.items[5].command);
    assert(slideshow_seconds == 0);
    menus_apply_front();
    assert(test_ui.submenu.items[5].disabled);
    assert(menus_shortcut_command(GrKey_F4) == CMD_PIC_FULLSCREEN);
    menus_handle_command(CMD_PIC_FULLSCREEN);
    assert(test_ui.fullscreen == w);
    menus_apply_front();
    assert(strcmp(test_ui.menus[2].items[0].label, "Exit fullscreen") == 0);
    assert(menus_shortcut_command('P') == CMD_PIC_PREV);
    assert(menus_shortcut_command('N') == CMD_PIC_NEXT);
    menus_handle_command(CMD_PIC_PREV);
    assert(test_picture_direction == -1);
    menus_handle_command(CMD_PIC_NEXT);
    assert(test_picture_direction == 1);
    assert(menus_shortcut_command(GrKey_Control_RBracket) == CMD_PIC_ROT_CW);
    test_ui.kb_ctrl = 1;
    assert(menus_shortcut_command(GrKey_Control_LBracket) == CMD_PIC_ROT_CCW);
    test_ui.kb_ctrl = 0;
    menus_handle_command(CMD_PIC_FULLSCREEN);
    assert(test_ui.fullscreen == NULL);
    test_picture_front = 0;
    ui_window_destroy(menu_slot);
    app_module_collect();
    check_desktop_command();
    assert(test_ui.submenu.nitems == 0);
    check_audio_ownership();
    puts("Calculator and Finder menu tests passed");
    return 0;
}

void
ui_draw_df_glyph(int x, int y, int invert)
{
    (void)x;
    (void)y;
    (void)invert;
}
int
ui_df_glyph_w(void)
{
    return 12;
}
int
ui_df_glyph_h(void)
{
    return 12;
}
