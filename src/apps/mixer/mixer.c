#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "finder_app.h"

/* Content size. The host adds the frame and title bar: the window is 240 by 209. */
#define MIX_CONTENT_W 238
#define MIX_CONTENT_H 188
#define MIX_TRACK_W 20
#define MIX_TRACK_H 120
#define MIX_COLUMNS 4

static const DfAppHostApiV1 *g_host;
static DfAppHandle g_app;
static DfAppWindow g_window;
static int g_focus;
static int g_focus_mute;
static int g_check_down = -1;
static int g_drag = -1;
static int g_port_failed;
static const char *g_names[MIX_COLUMNS] = {"Master", "PCM", "MIDI", "CD"};

static void
slider_box(int row, int32_t *x, int32_t *y)
{
    *x = (2 * row + 1) * MIX_CONTENT_W / 8 - MIX_TRACK_W / 2;
    *y = 12;
}

static void
mute_box(int row, int32_t *x, int32_t *y)
{
    int32_t sx, sy;

    slider_box(row, &sx, &sy);
    *x = sx + MIX_TRACK_W / 2 - 25;
    *y = sy + MIX_TRACK_H + 32;
}

static int
inside(int32_t px, int32_t py, int32_t x, int32_t y, int32_t w, int32_t h)
{
    return px >= x && py >= y && px < x + w && py < y + h;
}

static void
log_level(int row)
{
    int32_t level, mute;
    char line[80];

    if (g_host->mixer_get(g_app, row, &level, &mute) != DF_APP_OK) return;
    snprintf(line, sizeof(line), "mixer %s: level=%d mute=%d%s", g_names[row],
             (int)level, (int)mute, g_port_failed ? " port write failed" : "");
    g_host->log_line(g_app, line);
    g_port_failed = 0;
}

static void
set_row(int row, int level, int mute)
{
    if (g_host->mixer_set(g_app, row, level, mute) != DF_APP_OK) {
        g_port_failed = 1;
    }
}

static void
move_thumb(int32_t py)
{
    int32_t x, y, level, mute, pos;

    slider_box(g_drag, &x, &y);
    if (g_host->mixer_get(g_app, g_drag, &level, &mute) != DF_APP_OK) return;
    pos = g_host->slider_value(py - y, MIX_TRACK_H, 31, 1);
    set_row(g_drag, 31 - (int)pos, (int)mute);
    g_host->window_invalidate(g_app, g_window);
}

static void
focus_step(int direction)
{
    if (direction > 0) {
        if (g_focus_mute) {
            g_focus = (g_focus + 1) % MIX_COLUMNS;
        }
    } else if (!g_focus_mute) {
        g_focus = (g_focus + MIX_COLUMNS - 1) % MIX_COLUMNS;
    }
    g_focus_mute = !g_focus_mute;
}

static void
level_key(uint32_t key)
{
    int32_t level, mute, next;

    if (g_focus_mute) return;
    if (g_host->mixer_get(g_app, g_focus, &level, &mute) != DF_APP_OK) return;
    next = level;
    if (key == DF_APP_KEY_HOME) {
        next = 0;
    } else if (key == DF_APP_KEY_END) {
        next = 31;
    } else if (key == DF_APP_KEY_DOWN) {
        next = level > 0 ? level - 1 : 0;
    } else if (key == DF_APP_KEY_UP) {
        next = level < 31 ? level + 1 : 31;
    } else {
        return;
    }
    set_row(g_focus, (int)next, (int)mute);
    log_level(g_focus);
}

static int32_t
on_key(const DfAppKey *key)
{
    uint32_t code;
    int32_t level, mute;

    code = key->key;
    if ((code == DF_APP_KEY_TAB || code == DF_APP_KEY_BACKTAB)
        && (key->modifiers & (DF_APP_MOD_CTRL | DF_APP_MOD_ALT)) != 0) {
        return DF_APP_UNHANDLED;
    }
    if (code == DF_APP_KEY_ESCAPE) {
        g_host->window_close(g_app, g_window);
    } else if (code == DF_APP_KEY_BACKTAB
               || (code == DF_APP_KEY_TAB && (key->modifiers & DF_APP_MOD_SHIFT))) {
        focus_step(-1);
    } else if (code == DF_APP_KEY_TAB) {
        focus_step(1);
    } else if (code == ' ' || (g_focus_mute && code == DF_APP_KEY_ENTER)) {
        if (g_host->mixer_get(g_app, g_focus, &level, &mute) != DF_APP_OK) {
            return DF_APP_HANDLED;
        }
        set_row(g_focus, (int)level, mute ? 0 : 1);
        log_level(g_focus);
    } else if (code == DF_APP_KEY_LEFT || code == DF_APP_KEY_RIGHT) {
        g_focus =
            (g_focus + (code == DF_APP_KEY_LEFT ? MIX_COLUMNS - 1 : 1)) % MIX_COLUMNS;
    } else if (code == DF_APP_KEY_UP || code == DF_APP_KEY_DOWN
               || code == DF_APP_KEY_HOME || code == DF_APP_KEY_END) {
        level_key(code);
    } else {
        return DF_APP_UNHANDLED;
    }
    g_host->window_invalidate(g_app, g_window);
    return DF_APP_HANDLED;
}

static int32_t
on_pointer(uint32_t kind, const DfAppPointer *p)
{
    int32_t x, y;
    int row;

    if (kind == DF_APP_EVENT_POINTER_DOWN) {
        for (row = 0; row < MIX_COLUMNS; row++) {
            mute_box(row, &x, &y);
            if (inside(p->x, p->y, x, y - 1, 50, 14)) {
                g_focus = row;
                g_focus_mute = 1;
                g_check_down = row;
                g_host->window_track_pointer(g_app, g_window);
                g_host->window_invalidate(g_app, g_window);
                return DF_APP_HANDLED;
            }
            slider_box(row, &x, &y);
            if (!inside(p->x, p->y, x, y, MIX_TRACK_W, MIX_TRACK_H)) continue;
            g_focus = row;
            g_focus_mute = 0;
            g_drag = row;
            g_port_failed = 0;
            g_host->window_track_pointer(g_app, g_window);
            move_thumb(p->y);
            return DF_APP_HANDLED;
        }
        return DF_APP_UNHANDLED;
    }
    if (kind == DF_APP_EVENT_POINTER_UP && g_check_down >= 0) {
        row = g_check_down;
        g_check_down = -1;
        mute_box(row, &x, &y);
        if (inside(p->x, p->y, x, y - 1, 50, 14)) {
            int32_t level, mute;

            if (g_host->mixer_get(g_app, row, &level, &mute) == DF_APP_OK) {
                set_row(row, (int)level, mute ? 0 : 1);
                log_level(row);
            }
        }
        g_host->window_invalidate(g_app, g_window);
        return DF_APP_HANDLED;
    }
    if (kind == DF_APP_EVENT_POINTER_MOVE && g_check_down >= 0) return DF_APP_HANDLED;
    if (kind == DF_APP_EVENT_POINTER_MOVE && g_drag >= 0) {
        move_thumb(p->y);
        return DF_APP_HANDLED;
    }
    if (kind == DF_APP_EVENT_POINTER_UP && g_drag >= 0) {
        move_thumb(p->y);
        row = g_drag;
        g_drag = -1;
        log_level(row);
        return DF_APP_HANDLED;
    }
    return DF_APP_UNHANDLED;
}

static void
draw_mixer(DfAppWindow window, DfAppPaint paint)
{
    int32_t level, mute, x, y, label_w;
    int i;
    int front;

    (void)window;
    front = g_host->window_focused(g_app, g_window) == DF_APP_OK;
    for (i = 1; i < MIX_COLUMNS; i++) {
        x = i * MIX_CONTENT_W / MIX_COLUMNS;
        g_host->draw_line(paint, x, 12, x, MIX_CONTENT_H - 13);
    }
    for (i = 0; i < MIX_COLUMNS; i++) {
        slider_box(i, &x, &y);
        label_w = (int32_t)strlen(g_names[i]) * 8;
        g_host->draw_text(paint, x + MIX_TRACK_W / 2 - label_w / 2,
                          y + MIX_TRACK_H + 12, g_names[i], DF_APP_FONT_SMALL);
        level = 31;
        mute = 0;
        g_host->mixer_get(g_app, i, &level, &mute);
        g_host->draw_slider(paint, x, y, MIX_TRACK_H, 1, 31 - (int)level, 31);
        if (i == g_focus && !g_focus_mute && front) {
            g_host->draw_focus(paint, x, y - 2, MIX_TRACK_W, MIX_TRACK_H + 4, 2);
        }
        mute_box(i, &x, &y);
        g_host->draw_checkbox(paint, x, y, 12, mute ? 1 : 0, 0);
        g_host->draw_text(paint, x + 18, y - 1, "Mute", DF_APP_FONT_UI);
        if (i == g_focus && g_focus_mute && front) {
            g_host->draw_focus(paint, x, y - 1, 50, 14, 4);
        }
    }
}

static int32_t
mixer_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    if (host == NULL || host->size < offsetof(DfAppHostApiV1, session_enable)
        || state == NULL || !host->window_use_finder_menu
        || !host->window_set_help_topic || !host->levels_begin) {
        return DF_APP_ERROR;
    }
    g_host = host;
    g_app = app;
    *state = NULL;
    return DF_APP_OK;
}

static int32_t
mixer_open(void *state, const DfAppOpenRequest *request)
{
    (void)state;
    (void)request;
    if (g_window) return g_host->window_raise(g_app, g_window);
    g_window =
        g_host->window_create(g_app, "Sound mixer", MIX_CONTENT_W, MIX_CONTENT_H);
    if (!g_window) return DF_APP_ERROR;
    if (g_host->window_use_finder_menu(g_app, g_window) != DF_APP_OK
        || g_host->window_set_help_topic(g_app, g_window, "mixer.md") != DF_APP_OK) {
        g_host->window_close(g_app, g_window);
        g_window = 0;
        return DF_APP_ERROR;
    }
    g_host->levels_begin(g_app);
    g_focus = 0;
    g_focus_mute = 0;
    g_check_down = -1;
    g_drag = -1;
    g_port_failed = 0;
    return DF_APP_OK;
}

static int32_t
mixer_event(void *state, const DfAppEvent *event)
{
    (void)state;
    if (event == NULL || event->window != g_window || event->payload == NULL) {
        return DF_APP_UNHANDLED;
    }
    if (event->kind == DF_APP_EVENT_KEY) {
        if (event->payload_size < sizeof(DfAppKey)) return DF_APP_UNHANDLED;
        return on_key((const DfAppKey *)event->payload);
    }
    if (event->kind == DF_APP_EVENT_POINTER_DOWN
        || event->kind == DF_APP_EVENT_POINTER_UP
        || event->kind == DF_APP_EVENT_POINTER_MOVE) {
        if (event->payload_size < sizeof(DfAppPointer)) return DF_APP_UNHANDLED;
        return on_pointer(event->kind, (const DfAppPointer *)event->payload);
    }
    return DF_APP_UNHANDLED;
}

static void
mixer_draw(void *state, DfAppWindow window, DfAppPaint paint)
{
    (void)state;
    if (window == g_window && g_host != NULL) {
        draw_mixer(window, paint);
    }
}

static int32_t
mixer_can_close(void *state, DfAppWindow window, uint32_t reason)
{
    int row;

    (void)state;
    if (window != g_window || reason != DF_APP_CLOSE_USER) return DF_APP_CLOSE_ALLOW;
    row = g_drag;
    g_drag = -1;
    g_check_down = -1;
    if (row >= 0) {
        log_level(row);
    }
    g_host->levels_commit(g_app);
    return DF_APP_CLOSE_ALLOW;
}

static void
mixer_closed(void *state, DfAppWindow window, uint32_t reason)
{
    (void)state;
    (void)reason;
    if (window == g_window) {
        g_window = 0;
        g_drag = -1;
        g_check_down = -1;
    }
}

static void
mixer_shutdown(void *state)
{
    (void)state;
    g_window = 0;
    g_host = NULL;
}

#ifdef FINDER_APP_DXE
const DfAppApiV1 finder_app_v1 =
#else
const DfAppApiV1 mixer_app_v1 =
#endif
    {sizeof(DfAppApiV1), DF_APP_ABI_MAJOR, 1,    mixer_init,      mixer_open,
     mixer_event,        mixer_draw,       NULL, mixer_can_close, mixer_closed,
     mixer_shutdown};
