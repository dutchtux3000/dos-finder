#include "shell/window.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#undef GrScreenX
#undef GrScreenY
#undef GrBlack
#undef GrWhite
#define GrScreenX() 640
#define GrScreenY() 480
#define GrBlack() 0
#define GrWhite() 15
int ui_close_window(int idx);
#include "../src/ui/ui_controls.c"
#include "../src/apps/mixer/mixer.c"

static UiState state;
static FinderPrefs saved;
static int muted_paths[4];
static int writes[4], levels[4], saves, logs, errors, fail_save, fail_port;
static char last_log[160];
static int lines[15][4], line_count, labels[4][2], label_count, checkbox_labels;
GrFont GrFont_PC8x8;

UiState *ui_get(void) { return &state; }
void prefs_get(FinderPrefs *p) { *p = saved; }
void prefs_set(const FinderPrefs *p) { saved = *p; }
int prefs_save(void) { saves++; return fail_save ? -1 : 0; }
int plat_mixer_set(int path, int level, int muted)
{
    assert(path >= 0 && path < 4 && level >= 0 && level <= 31);
    writes[path]++; levels[path] = level; muted_paths[path] = muted;
    return fail_port ? -1 : 1;
}
void plat_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, ap);
    va_end(ap);
    logs++;
}
int plat_clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
void ui_error(const char *s)
{
    assert(strcmp(s, "Cannot save Finder settings.") == 0);
    errors++;
}
void ui_invalidate_window(const UiWindow *w) { (void)w; }
void ui_window_raise(int i) { state.active_win = i; }
void ui_window_destroy(int i) { state.windows[i].in_use = 0; state.active_win = -1; }
int ui_close_window(int idx)
{
    UiWindow *w;

    if (idx < 0 || idx >= UI_MAX_WINDOWS) {
        return 0;
    }
    w = &state.windows[idx];
    if (!w->in_use) {
        return 0;
    }
    if (w->close_query != NULL && !w->close_query(w)) {
        return 0;
    }
    ui_window_destroy(idx);
    return 1;
}
int app_window_create(UiWindowKind kind, const char *title, int x, int y, int width, int height)
{
    UiWindow *w;
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (state.windows[i].in_use) continue;
        w = &state.windows[i];
        memset(w, 0, sizeof(*w));
        w->in_use = 1; w->kind = kind; w->has_close = 1;
        strcpy(w->title, title);
        w->x = x; w->y = y; w->w = width; w->h = height;
        state.active_win = i;
        return i;
    }
    return -1;
}
void ui_window_content_rect(const UiWindow *w, int *x, int *y, int *width, int *height)
{
    *x = w->x + UI_FRAME; *y = w->y + UI_FRAME + UI_TITLEBAR_H;
    *width = w->w - 2 * UI_FRAME; *height = w->h - 2 * UI_FRAME - UI_TITLEBAR_H;
}
int ui_in_rect(int x, int y, int rx, int ry, int width, int height)
{
    return x >= rx && y >= ry && x < rx + width && y < ry + height;
}
void GrLine(int a, int b, int c, int d, GrColor color)
{
    (void)color;
    assert(line_count < 15);
    lines[line_count][0] = a; lines[line_count][1] = b;
    lines[line_count][2] = c; lines[line_count][3] = d;
    line_count++;
}
void GrBox(int a, int b, int c, int d, GrColor color)
{ (void)a; (void)b; (void)c; (void)d; (void)color; }
void GrPlot(int x, int y, GrColor color)
{ (void)x; (void)y; (void)color; }
void ui_fill_black(int a, int b, int c, int d) { (void)a; (void)b; (void)c; (void)d; }
void ui_fill_white(int a, int b, int c, int d) { (void)a; (void)b; (void)c; (void)d; }
void ui_text(int x, int y, const char *text, GrColor fg, GrColor bg)
{
    (void)x; (void)y; (void)fg; (void)bg;
    assert(strcmp(text, "Mute") == 0); checkbox_labels++;
}
void ui_text_font(GrFont *font, int x, int y, const char *s, GrColor fg, GrColor bg)
{
    (void)font; (void)s; (void)fg; (void)bg;
    assert(label_count < 4);
    labels[label_count][0] = x; labels[label_count][1] = y;
    label_count++;
}

static void
event(UiWindow *w, int type, long action, int x, int y)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = type; ev.p1 = action; ev.p2 = x; ev.p3 = y;
    assert(mixer_event(w, &ev));
}

int
main(void)
{
    UiWindow *w;
    int i, x, y, height, before;

    saved.volmaster = 7; saved.volpcm = 18; saved.volmidi = 0; saved.volcd = 31;
    mixer_apply_startup();
    for (i = 0; i < 4; i++) assert(writes[i] == 1 && levels[i] == level_get(&saved, i));
    assert(logs == 1 && saves == 0);
    mixer_show(); w = &state.windows[0];
    assert(w->kind == UI_WK_DIALOG && w->w == 240 && w->has_close);
    assert(strcmp(w->title, "Sound mixer") == 0);
    assert(!w->has_zoom && !w->has_grow && mixer_is_front());
    assert(w->x == (640 - w->w) / 2 && w->y == (480 - w->h) / 2);
    draw_mixer(w);
    assert(line_count == 7 && label_count == 4 && checkbox_labels == 4);
    for (i = 0; i < 7; i++) {
        assert(lines[i][0] == lines[i][2] && lines[i][3] > lines[i][1]);
    }
    for (i = 0; i < 3; i++) {
        assert(lines[i][0] > lines[i + 3][0]
               && lines[i][0] < lines[i + 4][0]);
    }
    for (i = 0; i < 4; i++) {
        assert(labels[i][1] > lines[i + 3][3]);
        if (i > 0) assert(labels[i][0] > labels[i - 1][0]);
    }
    state.active_win = -1; mixer_show();
    assert(mixer_is_front() && !state.windows[1].in_use);
    event(w, GREV_KEY, GrKey_Home, 0, 0); assert(saved.volmaster == 0);
    event(w, GREV_KEY, GrKey_End, 0, 0); assert(saved.volmaster == 31);
    event(w, GREV_KEY, GrKey_Right, 0, 0);
    event(w, GREV_KEY, GrKey_Down, 0, 0); assert(saved.volpcm == 17 && saved.volmidi == 0);
    event(w, GREV_KEY, GrKey_Left, 0, 0); assert(g_focus == 0);
    slider_rect(w, 2, &x, &y, &height);
    before = saves;
    event(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 8, y + height - 1);
    assert(state.tracking == UI_TRACK_BTN && g_focus == 2);
    assert(saved.volmidi == 0 && saves == before);
    event(w, GREV_MMOVE, 0, x + 8, y + height / 2);
    assert(saved.volmidi > 0 && saved.volmidi < 31 && saves == before);
    before = logs;
    fail_port = 1;
    event(w, GREV_MMOVE, 0, x + 8, y - 500);
    assert(saved.volmidi == 31 && logs == before);
    fail_save = 1;
    event(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, x + 8, y + height + 500);
    assert(saved.volmidi == 0 && saves == 0 && errors == 0);
    assert(strstr(last_log, "MIDI: level=0 mute=0 port write failed") != NULL);
    event(w, GREV_KEY, GrKey_Up, 0, 0);
    assert(saved.volmidi == 1 && errors == 0 && saves == 0);
    fail_save = 0; fail_port = 0;
    event(w, GREV_KEY, GrKey_Up, 0, 0);
    assert(saved.volmidi == 2 && saves == 0);
    /* Mute retains the selected gain, including changes made while muted. */
    for (i = 0; i < 4; i++) {
        g_focus = i;
        g_focus_mute = 0;
        before = level_get(&saved, i);
        event(w, GREV_KEY, ' ', 0, 0);
        assert(mute_get(&saved, i) && muted_paths[i]);
        assert(level_get(&saved, i) == before && levels[i] == before);
        event(w, GREV_KEY, GrKey_Home, 0, 0);
        assert(level_get(&saved, i) == 0 && muted_paths[i]);
        event(w, GREV_KEY, GrKey_End, 0, 0);
        assert(level_get(&saved, i) == 31 && muted_paths[i]);
        event(w, GREV_KEY, ' ', 0, 0);
        assert(!mute_get(&saved, i) && !muted_paths[i] && levels[i] == 31);
    }
    mute_rect(w, 1, &x, &y);
    before = saves;
    event(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 22, y + 4);
    assert(g_focus == 1 && g_focus_mute && saves == before);
    event(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, x - 10, y + 4);
    assert(!saved.mutepcm && saves == before);
    event(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 22, y + 4);
    event(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, x + 22, y + 4);
    assert(saved.mutepcm && muted_paths[1] && saves == before);
    event(w, GREV_KEY, GrKey_Return, 0, 0);
    assert(!saved.mutepcm && !muted_paths[1]);
    event(w, GREV_KEY, GrKey_BackTab, 0, 0);
    assert(g_focus == 1 && !g_focus_mute);
    event(w, GREV_KEY, GrKey_Tab, 0, 0);
    assert(g_focus == 1 && g_focus_mute);
    event(w, GREV_KEY, GrKey_Tab, 0, 0);
    assert(g_focus == 2 && !g_focus_mute);
    /* Existing close assertions retain the selected MIDI level. */
    saved.volmidi = 2;
    saved.mutemaster = saved.mutepcm = saved.mutemidi = saved.mutecd = 1;
    mixer_apply_startup();
    for (i = 0; i < 4; i++) {
        assert(muted_paths[i] && levels[i] == level_get(&saved, i));
    }
    line_count = label_count = checkbox_labels = 0;
    draw_mixer(w);
    assert(line_count == 15 && checkbox_labels == 4);
    before = saves;
    event(w, GREV_KEY, GrKey_Escape, 0, 0);
    assert(!w->in_use && !mixer_is_front() && saved.volmidi == 2);
    assert(saves == before + 1 && errors == 0);
    assert(strstr(last_log, "mixer close: save FINDER.INI=0") != NULL);
    mixer_show(); assert(mixer_is_front() && saved.volmidi == 2 && saved.mutemidi);
    fail_save = 1;
    before = saves;
    assert(w->close_query(w));
    assert(saves == before + 1 && errors == 1);
    assert(strstr(last_log, "mixer close: save FINDER.INI=-1") != NULL);
    assert(w->close_query(w));
    assert(saves == before + 2 && errors == 1);
    fail_save = 0;
    assert(w->close_query(w));
    assert(saves == before + 3 && errors == 1);
    fail_save = 1;
    assert(w->close_query(w));
    assert(saves == before + 4 && errors == 2);
    ui_window_destroy(0);
    assert(!mixer_is_front() && saved.volmidi == 2);
    mixer_show(); w = &state.windows[0];
    fail_save = 0;
    before = saves;
    mixer_save_on_quit();
    assert(saves == before);
    event(w, GREV_KEY, GrKey_Home, 0, 0);
    assert(saved.volmaster == 0 && saves == before);
    mixer_save_on_quit();
    assert(saves == before + 1 && errors == 2);
    assert(strstr(last_log, "mixer quit: save FINDER.INI=0") != NULL);
    mixer_save_on_quit();
    assert(saves == before + 1);
    slider_rect(w, 2, &x, &y, &height);
    event(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 8, y + height - 1);
    event(w, GREV_MMOVE, 0, x + 8, y - 500);
    assert(saved.volmidi == 31 && g_drag == 2 && saves == before + 1);
    fail_save = 1;
    mixer_save_on_quit();
    assert(saved.volmidi == 31 && g_drag == -1 && saves == before + 2 && errors == 3);
    assert(strstr(last_log, "mixer quit: save FINDER.INI=-1") != NULL);
    mixer_save_on_quit();
    assert(saves == before + 3 && errors == 3);
    fail_save = 0;
    mixer_save_on_quit();
    assert(saves == before + 4 && errors == 3);
    mixer_save_on_quit();
    assert(saves == before + 4);
    puts("Mixer: startup, singleton, keyboard, drag, persistence, failures, mute, close passed");
    return 0;
}
