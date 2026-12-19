#include "shell/window.h"
#include "shell/prefs.h"
#include "apps/mixer/mixer.h"
#include "apps/sound/audioset.h"
#include "platform/plat.h"
#include "host/app_module.h"
#include "finder_app.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../src/ui/ui_controls.c"

#define WIN_ID 1u
#define APP_ID 1u

extern const DfAppApiV1 mixer_app_v1;

static FinderPrefs saved;
static DfAppHostApiV1 host;
static int muted_paths[4];
static int writes[4], levels[4], saves, logs, errors, fail_save, fail_port;
static int front, tracking, creates, raises;
static int outer_x, outer_y, outer_w, outer_h;
static int has_close, has_zoom, has_grow, kind;
static char last_log[160];
static int lines[8][4], line_count;
static int text_count, slider_count, check_count;
static struct {
    int x, y;
    unsigned font;
    char text[16];
} texts[8];
static struct {
    int x, y, length, vertical, value, maximum;
} sliders[4];
static struct {
    int x, y, on;
} checks[4];

void
prefs_get(FinderPrefs *p)
{
    *p = saved;
}
void
prefs_set(const FinderPrefs *p)
{
    saved = *p;
}
int
audio_levels_commit(void)
{
    saves++;
    return fail_save ? -1 : 0;
}
int
app_module_front_is(const char *id)
{
    (void)id;
    return front;
}
int
plat_mixer_set(int path, int level, int muted)
{
    assert(path >= 0 && path < 4 && level >= 0 && level <= 31);
    writes[path]++;
    levels[path] = level;
    muted_paths[path] = muted;
    return fail_port ? -1 : 1;
}
void
plat_log(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, ap);
    va_end(ap);
    logs++;
}
void
ui_error(const char *s)
{
    assert(strcmp(s, "Cannot save sound levels.") == 0);
    errors++;
}

static DfAppWindow
stub_window_create(DfAppHandle app, const char *name, int32_t width, int32_t height)
{
    (void)app;
    assert(strcmp(name, "Sound mixer") == 0);
    assert(width == 238 && height == 188);
    creates++;
    front = 1;
    tracking = 0;
    kind = UI_WK_DIALOG;
    has_close = 1;
    has_zoom = 0;
    has_grow = 0;
    outer_w = (int)width + 2 * UI_FRAME;
    outer_h = (int)height + 2 * UI_FRAME + UI_TITLEBAR_H;
    outer_x = (640 - outer_w) / 2;
    outer_y = (480 - outer_h) / 2;
    return WIN_ID;
}

static int32_t
stub_window_raise(DfAppHandle app, DfAppWindow id)
{
    (void)app;
    assert(id == WIN_ID);
    raises++;
    front = 1;
    return DF_APP_OK;
}

static int32_t
stub_window_close(DfAppHandle app, DfAppWindow id)
{
    (void)app;
    assert(id == WIN_ID);
    assert(mixer_app_v1.can_close(NULL, id, DF_APP_CLOSE_USER) == DF_APP_CLOSE_ALLOW);
    mixer_app_v1.closed(NULL, id, DF_APP_CLOSE_USER);
    front = 0;
    return DF_APP_OK;
}

static int32_t
stub_window_invalidate(DfAppHandle app, DfAppWindow id)
{
    (void)app;
    (void)id;
    return DF_APP_OK;
}

static int32_t
stub_window_focused(DfAppHandle app, DfAppWindow id)
{
    (void)app;
    (void)id;
    return front ? DF_APP_OK : DF_APP_ERROR;
}

static int32_t
stub_window_track(DfAppHandle app, DfAppWindow id)
{
    (void)app;
    (void)id;
    tracking = 1;
    return DF_APP_OK;
}

static void
stub_draw_line(DfAppPaint paint, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    (void)paint;
    assert(line_count < 8);
    lines[line_count][0] = (int)x1;
    lines[line_count][1] = (int)y1;
    lines[line_count][2] = (int)x2;
    lines[line_count][3] = (int)y2;
    line_count++;
}

static void
stub_draw_text(DfAppPaint paint, int32_t x, int32_t y, const char *text, uint32_t font)
{
    (void)paint;
    assert(text_count < 8 && text != NULL && strlen(text) < sizeof(texts[0].text));
    texts[text_count].x = (int)x;
    texts[text_count].y = (int)y;
    texts[text_count].font = font;
    strcpy(texts[text_count].text, text);
    text_count++;
}

static void
stub_draw_slider(DfAppPaint paint, int32_t x, int32_t y, int32_t length,
                 int32_t vertical, int32_t value, int32_t maximum)
{
    (void)paint;
    assert(slider_count < 4);
    sliders[slider_count].x = (int)x;
    sliders[slider_count].y = (int)y;
    sliders[slider_count].length = (int)length;
    sliders[slider_count].vertical = (int)vertical;
    sliders[slider_count].value = (int)value;
    sliders[slider_count].maximum = (int)maximum;
    slider_count++;
}

static void
stub_draw_checkbox(DfAppPaint paint, int32_t x, int32_t y, int32_t size, int32_t on,
                   int32_t pressed)
{
    (void)paint;
    (void)size;
    (void)pressed;
    assert(check_count < 4);
    checks[check_count].x = (int)x;
    checks[check_count].y = (int)y;
    checks[check_count].on = (int)on;
    check_count++;
}

static void
stub_draw_focus(DfAppPaint paint, int32_t x, int32_t y, int32_t w, int32_t h,
                int32_t outset)
{
    (void)paint;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)outset;
}

static int32_t
stub_slider_value(int32_t position, int32_t length, int32_t maximum, int32_t snap)
{
    if (length < 0 || maximum < 0) return 0;
    return (int32_t)ui_slider_value_at((int)position, (int)length,
                                       (unsigned long)maximum, snap ? 1 : 0);
}

static int32_t
stub_mixer_get(DfAppHandle app, int32_t row, int32_t *level, int32_t *mute)
{
    int got_level, got_mute;

    (void)app;
    if (mixer_levels_get((int)row, &got_level, &got_mute) != 0) return DF_APP_ERROR;
    *level = got_level;
    *mute = got_mute;
    return DF_APP_OK;
}

static int32_t
stub_mixer_set(DfAppHandle app, int32_t row, int32_t level, int32_t mute)
{
    (void)app;
    return mixer_levels_set((int)row, (int)level, (int)mute) == 0 ? DF_APP_OK
                                                                  : DF_APP_ERROR;
}

static int32_t
stub_levels_commit(DfAppHandle app)
{
    (void)app;
    return mixer_levels_commit("close") == 0 ? DF_APP_OK : DF_APP_ERROR;
}

static void
stub_log_line(DfAppHandle app, const char *line)
{
    (void)app;
    plat_log("%s", line);
}

static int32_t
stub_window_use_finder_menu(DfAppHandle app, DfAppWindow id)
{
    (void)app;
    assert(id == WIN_ID);
    return DF_APP_OK;
}

static int32_t
stub_window_set_help_topic(DfAppHandle app, DfAppWindow id, const char *topic)
{
    (void)app;
    assert(id == WIN_ID && strcmp(topic, "mixer.md") == 0);
    return DF_APP_OK;
}

static void
stub_levels_begin(DfAppHandle app)
{
    (void)app;
    mixer_alert_reset();
}

static void
build_host(void)
{
    memset(&host, 0, sizeof(host));
    host.size = sizeof(host);
    host.abi_minor = DF_APP_ABI_MINOR;
    host.window_create = stub_window_create;
    host.window_raise = stub_window_raise;
    host.window_close = stub_window_close;
    host.window_invalidate = stub_window_invalidate;
    host.window_focused = stub_window_focused;
    host.window_track_pointer = stub_window_track;
    host.draw_line = stub_draw_line;
    host.draw_text = stub_draw_text;
    host.draw_slider = stub_draw_slider;
    host.draw_checkbox = stub_draw_checkbox;
    host.draw_focus = stub_draw_focus;
    host.slider_value = stub_slider_value;
    host.mixer_get = stub_mixer_get;
    host.mixer_set = stub_mixer_set;
    host.levels_commit = stub_levels_commit;
    host.log_line = stub_log_line;
    host.window_use_finder_menu = stub_window_use_finder_menu;
    host.window_set_help_topic = stub_window_set_help_topic;
    host.levels_begin = stub_levels_begin;
}

static int
level_of(int row)
{
    if (row == 0) return saved.volmaster;
    if (row == 1) return saved.volpcm;
    if (row == 2) return saved.volmidi;
    return saved.volcd;
}

static int
mute_of(int row)
{
    if (row == 0) return saved.mutemaster;
    if (row == 1) return saved.mutepcm;
    if (row == 2) return saved.mutemidi;
    return saved.mutecd;
}

static void
show(void)
{
    assert(mixer_app_v1.open(NULL, NULL) == DF_APP_OK);
}

static int32_t
send_key(uint32_t code, uint32_t modifiers)
{
    DfAppKey key;
    DfAppEvent ev;

    memset(&key, 0, sizeof(key));
    memset(&ev, 0, sizeof(ev));
    key.key = code;
    key.modifiers = modifiers;
    ev.size = sizeof(ev);
    ev.kind = DF_APP_EVENT_KEY;
    ev.window = WIN_ID;
    ev.payload_size = sizeof(key);
    ev.payload = &key;
    return mixer_app_v1.event(NULL, &ev);
}

static void
key(uint32_t code)
{
    assert(send_key(code, 0) == DF_APP_HANDLED);
}

static void
pointer(uint32_t kind_code, int x, int y)
{
    DfAppPointer p;
    DfAppEvent ev;

    memset(&p, 0, sizeof(p));
    memset(&ev, 0, sizeof(ev));
    p.x = x;
    p.y = y;
    ev.size = sizeof(ev);
    ev.kind = kind_code;
    ev.window = WIN_ID;
    ev.payload_size = sizeof(p);
    ev.payload = &p;
    assert(mixer_app_v1.event(NULL, &ev) == DF_APP_HANDLED);
}

static void
slider_at(int row, int *x, int *y)
{
    *x = (2 * row + 1) * 238 / 8 - 10;
    *y = 12;
}

static void
mute_at(int row, int *x, int *y)
{
    int sx, sy;

    slider_at(row, &sx, &sy);
    *x = sx + 10 - 25;
    *y = sy + 120 + 32;
}

static void
paint(void)
{
    line_count = text_count = slider_count = check_count = 0;
    mixer_app_v1.draw(NULL, WIN_ID, 1);
}

static int
mute_labels(void)
{
    int i, n;

    n = 0;
    for (i = 0; i < text_count; i++) {
        if (strcmp(texts[i].text, "Mute") == 0) {
            n++;
        }
    }
    return n;
}

static void
check_columns(int muted)
{
    int i, seen, prev;
    const char *expect[4];

    expect[0] = "Master";
    expect[1] = "PCM";
    expect[2] = "MIDI";
    expect[3] = "CD";
    assert(line_count == 3 && slider_count == 4 && check_count == 4);
    assert(mute_labels() == 4);
    for (i = 0; i < 3; i++) {
        assert(lines[i][0] == lines[i][2] && lines[i][3] > lines[i][1]);
        assert(lines[i][0] > sliders[i].x && lines[i][0] < sliders[i + 1].x);
    }
    seen = 0;
    prev = 0;
    for (i = 0; i < text_count; i++) {
        if (texts[i].font != DF_APP_FONT_SMALL) continue;
        assert(seen < 4);
        assert(strcmp(texts[i].text, expect[seen]) == 0);
        assert(texts[i].y > sliders[seen].y + sliders[seen].length);
        if (seen > 0) {
            assert(texts[i].x > prev);
        }
        prev = texts[i].x;
        seen++;
    }
    assert(seen == 4);
    for (i = 0; i < 4; i++) {
        assert(sliders[i].vertical == 1 && sliders[i].maximum == 31);
        assert(sliders[i].length == 120);
        assert(checks[i].on == (muted ? 1 : 0));
    }
}

static void
destroy_window(void)
{
    mixer_app_v1.closed(NULL, WIN_ID, DF_APP_CLOSE_SHUTDOWN);
    front = 0;
}

int
main(void)
{
    void *state;
    int i, before, x, y, pcm;

    state = NULL;
    build_host();
    assert(mixer_app_v1.init(&host, APP_ID, &state) == DF_APP_OK);
    saved.volmaster = 7;
    saved.volpcm = 18;
    saved.volmidi = 0;
    saved.volcd = 31;
    mixer_apply_startup();
    for (i = 0; i < 4; i++) {
        assert(writes[i] == 1 && levels[i] == level_of(i));
    }
    assert(logs == 1 && saves == 0);
    show();
    assert(kind == UI_WK_DIALOG && outer_w == 240 && outer_h == 209 && has_close);
    assert(!has_zoom && !has_grow && mixer_is_front());
    assert(outer_x == (640 - outer_w) / 2 && outer_y == (480 - outer_h) / 2);
    assert(creates == 1);
    paint();
    check_columns(0);
    assert(sliders[0].value == 24 && sliders[1].value == 13);
    assert(sliders[2].value == 31 && sliders[3].value == 0);
    front = 0;
    show();
    assert(mixer_is_front() && creates == 1 && raises == 1);
    assert(send_key(DF_APP_KEY_TAB, DF_APP_MOD_CTRL) == DF_APP_UNHANDLED);
    key(DF_APP_KEY_HOME);
    assert(saved.volmaster == 0);
    assert(send_key('A', 0) == DF_APP_UNHANDLED);
    assert(saved.volmaster == 0);
    key(DF_APP_KEY_END);
    assert(saved.volmaster == 31);
    key(DF_APP_KEY_RIGHT);
    key(DF_APP_KEY_DOWN);
    assert(saved.volpcm == 17 && saved.volmidi == 0);
    key(DF_APP_KEY_LEFT);
    key(DF_APP_KEY_HOME);
    assert(saved.volmaster == 0 && saved.volpcm == 17);
    slider_at(2, &x, &y);
    before = saves;
    pointer(DF_APP_EVENT_POINTER_DOWN, x + 8, y + 120 - 1);
    assert(tracking && saved.volmidi == 0 && saves == before);
    pointer(DF_APP_EVENT_POINTER_MOVE, x + 8, y + 120 / 2);
    assert(saved.volmidi > 0 && saved.volmidi < 31 && saves == before);
    before = logs;
    fail_port = 1;
    pointer(DF_APP_EVENT_POINTER_MOVE, x + 8, y - 500);
    assert(saved.volmidi == 31 && logs == before);
    fail_save = 1;
    pointer(DF_APP_EVENT_POINTER_UP, x + 8, y + 120 + 500);
    assert(saved.volmidi == 0 && saves == 0 && errors == 0);
    assert(strstr(last_log, "MIDI: level=0 mute=0 port write failed") != NULL);
    key(DF_APP_KEY_UP);
    assert(saved.volmidi == 1 && errors == 0 && saves == 0);
    fail_save = 0;
    fail_port = 0;
    key(DF_APP_KEY_UP);
    assert(saved.volmidi == 2 && saves == 0);
    /* The drag left focus on MIDI. Return to the Master slider. */
    key(DF_APP_KEY_LEFT);
    key(DF_APP_KEY_LEFT);
    for (i = 0; i < 4; i++) {
        before = level_of(i);
        key(' ');
        assert(mute_of(i) && muted_paths[i]);
        assert(level_of(i) == before && levels[i] == before);
        key(DF_APP_KEY_HOME);
        assert(level_of(i) == 0 && muted_paths[i]);
        key(DF_APP_KEY_END);
        assert(level_of(i) == 31 && muted_paths[i]);
        key(' ');
        assert(!mute_of(i) && !muted_paths[i] && levels[i] == 31);
        if (i < 3) {
            key(DF_APP_KEY_RIGHT);
        }
    }
    key(DF_APP_KEY_LEFT);
    for (i = 0; i < 11; i++) {
        key(DF_APP_KEY_DOWN);
    }
    assert(saved.volmidi == 20);
    key(DF_APP_KEY_LEFT);
    for (i = 0; i < 11; i++) {
        key(DF_APP_KEY_DOWN);
    }
    assert(saved.volpcm == 20);
    mute_at(1, &x, &y);
    before = saves;
    pointer(DF_APP_EVENT_POINTER_DOWN, x + 22, y + 4);
    pointer(DF_APP_EVENT_POINTER_UP, x - 10, y + 4);
    assert(!saved.mutepcm && saves == before);
    pointer(DF_APP_EVENT_POINTER_DOWN, x + 22, y + 4);
    pointer(DF_APP_EVENT_POINTER_UP, x + 22, y + 4);
    assert(saved.mutepcm && muted_paths[1] && saves == before);
    key(DF_APP_KEY_ENTER);
    assert(!saved.mutepcm && !muted_paths[1]);
    key(DF_APP_KEY_BACKTAB);
    key(DF_APP_KEY_UP);
    assert(saved.volpcm == 21);
    pcm = saved.volpcm;
    key(DF_APP_KEY_TAB);
    key(DF_APP_KEY_UP);
    assert(saved.volpcm == pcm && saved.volmidi == 20);
    key(DF_APP_KEY_TAB);
    key(DF_APP_KEY_UP);
    assert(saved.volmidi == 21 && saved.volpcm == pcm);
    saved.volmidi = 2;
    saved.mutemaster = saved.mutepcm = saved.mutemidi = saved.mutecd = 1;
    mixer_apply_startup();
    for (i = 0; i < 4; i++) {
        assert(muted_paths[i] && levels[i] == level_of(i));
    }
    paint();
    check_columns(1);
    before = saves;
    key(DF_APP_KEY_ESCAPE);
    assert(!mixer_is_front() && saved.volmidi == 2);
    assert(saves == before + 1 && errors == 0);
    assert(strstr(last_log, "mixer close: save AUDIO.INI=0") != NULL);
    show();
    assert(mixer_is_front() && saved.volmidi == 2 && saved.mutemidi);
    fail_save = 1;
    before = saves;
    assert(mixer_app_v1.can_close(NULL, WIN_ID, DF_APP_CLOSE_USER)
           == DF_APP_CLOSE_ALLOW);
    assert(saves == before + 1 && errors == 1);
    assert(strstr(last_log, "mixer close: save AUDIO.INI=-1") != NULL);
    assert(mixer_app_v1.can_close(NULL, WIN_ID, DF_APP_CLOSE_USER)
           == DF_APP_CLOSE_ALLOW);
    assert(saves == before + 2 && errors == 1);
    fail_save = 0;
    assert(mixer_app_v1.can_close(NULL, WIN_ID, DF_APP_CLOSE_USER)
           == DF_APP_CLOSE_ALLOW);
    assert(saves == before + 3 && errors == 1);
    fail_save = 1;
    assert(mixer_app_v1.can_close(NULL, WIN_ID, DF_APP_CLOSE_USER)
           == DF_APP_CLOSE_ALLOW);
    assert(saves == before + 4 && errors == 2);
    destroy_window();
    assert(!mixer_is_front() && saved.volmidi == 2);
    show();
    fail_save = 0;
    before = saves;
    mixer_save_on_quit();
    assert(saves == before);
    key(DF_APP_KEY_HOME);
    assert(saved.volmaster == 0 && saves == before);
    mixer_save_on_quit();
    assert(saves == before + 1 && errors == 2);
    assert(strstr(last_log, "mixer quit: save AUDIO.INI=0") != NULL);
    mixer_save_on_quit();
    assert(saves == before + 1);
    slider_at(2, &x, &y);
    pointer(DF_APP_EVENT_POINTER_DOWN, x + 8, y + 120 - 1);
    pointer(DF_APP_EVENT_POINTER_MOVE, x + 8, y - 500);
    assert(saved.volmidi == 31 && saves == before + 1);
    fail_save = 1;
    mixer_save_on_quit();
    assert(saved.volmidi == 31 && saves == before + 2 && errors == 3);
    assert(strstr(last_log, "mixer quit: save AUDIO.INI=-1") != NULL);
    mixer_save_on_quit();
    assert(saves == before + 3 && errors == 3);
    fail_save = 0;
    mixer_save_on_quit();
    assert(saves == before + 4 && errors == 3);
    mixer_save_on_quit();
    assert(saves == before + 4);
    puts(
        "Mixer: startup, singleton, keyboard, drag, persistence, failures, mute, close passed");
    return 0;
}
