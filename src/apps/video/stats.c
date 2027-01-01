#include <stdio.h>
#include <string.h>
#include "apps/help/topics.h"
#include "apps/video/stats.h"
#include "fs/fs.h"
#include "host/app_module.h"
#include "platform/plat.h"
#include "shell/window.h"
#include "ui/finderui.h"

#define STATS_W 268
#define STATS_H 326

static int slot = -1, down, over, pending;
static const VideoInfo *source;
static VideoStats stats;
static uint32_t sample_start, sample_frames;

int
stats_slot(void)
{
    return slot;
}

void
stats_detach(void)
{
    slot = -1;
    down = over = FINDER_FALSE;
}

static void
refresh(void)
{
    if (slot < 0) return;
    video_memory(&stats.player, &stats.decoder, &stats.shared);
    ui_invalidate_window(&ui_get()->windows[slot]);
}

void
stats_sample(uint32_t now, int restart)
{
    uint32_t elapsed = now - sample_start;

    if (!restart && elapsed < 1000) return;
    stats.fps100 = restart ? 0 : (stats.presented - sample_frames) * 100000u / elapsed;
    sample_start = now;
    sample_frames = stats.presented;
    refresh();
}

void
stats_reset(const VideoInfo *info)
{
    source = info;
    memset(&stats, 0, sizeof(stats));
    pending = FINDER_FALSE;
    stats_sample(plat_msec(), FINDER_TRUE);
}

void
stats_audio_late(void)
{
    stats.late_audio++;
}

void
stats_seek(void)
{
    pending = FINDER_FALSE;
    stats_sample(plat_msec(), FINDER_TRUE);
}

void
stats_decoded(uint32_t elapsed, int late)
{
    /* A new decode overwrites the single frame buffer. */
    if (pending) {
        stats.dropped++;
    }
    stats.decoded++;
    stats.decode_ms += elapsed;
    pending = !late;
    if (late) {
        stats.dropped++;
    }
}

void
stats_presented(uint32_t elapsed)
{
    if (!pending) return;
    pending = FINDER_FALSE;
    stats.presented++;
    stats.draw_ms += elapsed;
}

static void
row(int x, int y, int width, const char *label, const char *value)
{
    int len = ui_text_measure(UI_FONT_PC6X8, value, (int)strlen(value));

    ui_text_face(UI_FONT_PC8X8, x + 10, y, label, ui_color_black(), ui_color_white());
    ui_text_face(UI_FONT_PC6X8, x + width - 10 - len, y, value, ui_color_black(),
                 ui_color_white());
}

static void
decimal(char *buf, unsigned long scaled, const char *unit)
{
    snprintf(buf, 40, "%lu.%02lu%s", scaled / 100, scaled % 100, unit);
}

static unsigned long
ratio(uint32_t sum, uint32_t count, unsigned scale)
{
    return count ? (unsigned long)((double)sum * scale / count + 0.5) : 0;
}

static void
reset_position(UiWindow *w, int *x, int *y)
{
    int width, height;

    ui_window_content_rect(w, x, y, &width, &height);
    *x += width - UI_BTN_W - 10;
    *y += height - UI_BTN_H - 10;
}

static void
draw_stats(UiWindow *w)
{
    char buf[40];
    int x, y, width, height, i, left;
    const char *labels[] = {"Player", "Decoder", "Shared DXE", "Total"};
    unsigned long bytes[] = {stats.player, stats.decoder, stats.shared,
                             stats.player + stats.decoder + stats.shared};

    ui_window_content_rect(w, &x, &y, &width, &height);
    left = x + 18;
    x += 8;
    y += 8;
    width -= 16;
    ui_draw_group_face(x, y, width, 60, "Video", UI_FONT_PC8X8);
    row(x, y + 14, width, "Codec", source->codec);
    snprintf(buf, sizeof(buf), "%d x %d", source->width, source->height);
    row(x, y + 28, width, "Resolution", buf);
    decimal(buf, ratio(source->fps_num, source->fps_den, 100), "");
    row(x, y + 42, width, "Source FPS", buf);
    y += 68;
    ui_draw_group_face(x, y, width, 88, "Playback", UI_FONT_PC8X8);
    decimal(buf, stats.fps100, "");
    row(x, y + 14, width, "Drawn FPS", buf);
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)stats.decoded);
    row(x, y + 28, width, "Decoded", buf);
    i = (int)ratio(stats.dropped, stats.decoded, 1000);
    snprintf(buf, sizeof(buf), "%lu (%d.%d%%)", (unsigned long)stats.dropped, i / 10,
             i % 10);
    row(x, y + 42, width, "Dropped", buf);
    decimal(buf, ratio(stats.decode_ms, stats.decoded, 100), " ms");
    row(x, y + 56, width, "Avg decode", buf);
    decimal(buf, ratio(stats.draw_ms, stats.presented, 100), " ms");
    row(x, y + 70, width, "Avg draw", buf);
    y += 96;
    ui_draw_group_face(x, y, width, 74, "Memory", UI_FONT_PC8X8);
    for (i = 0; i < 4; i++) {
        fs_format_memory(bytes[i], FINDER_FALSE, buf, sizeof(buf));
        row(x, y + 14 + i * 14, width, labels[i], buf);
    }
    reset_position(w, &x, &y);
    if (source->rate) {
        snprintf(buf, sizeof(buf), "Late audio %lu", (unsigned long)stats.late_audio);
        ui_text_face(UI_FONT_PC8X8, left, y + (UI_BTN_H - 8) / 2, buf, ui_color_black(),
                     ui_color_white());
    }
    ui_draw_button(x, y, UI_BTN_W, UI_BTN_H, "Reset", down && over, 1);
}

static int
stats_event(UiWindow *w, const UiInputEvent *ev)
{
    int x, y, hit;

    if (ev->type == UI_INPUT_KEY) {
        if (ev->key != UI_KEY_RETURN) return 0;
        stats_reset(source);
        return 1;
    }
    reset_position(w, &x, &y);
    hit = ui_in_rect(ev->x, ev->y, x, y, UI_BTN_W, UI_BTN_H);
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN && hit) {
        down = over = FINDER_TRUE;
        ui_get()->tracking = UI_TRACK_BTN;
        ui_get()->track_win = slot;
    } else if (down && ev->type == UI_INPUT_MOTION) {
        over = hit;
    } else if (down && ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
        down = FINDER_FALSE;
        if (hit) {
            stats_reset(source);
        }
    } else {
        return 0;
    }
    ui_invalidate_window(w);
    return 1;
}

void
stats_open(int player)
{
    UiWindow *w = &ui_get()->windows[player];
    int x = w->x + w->w + 8;

    if (slot >= 0) {
        ui_window_raise(slot);
        return;
    }
    if (x + STATS_W > UI_SCREEN_W) {
        x = w->x >= STATS_W + 8 ? w->x - STATS_W - 8 : UI_SCREEN_W - STATS_W;
    }
    slot = app_window_create(UI_WK_DIALOG, "Playback statistics", x, w->y, STATS_W,
                             STATS_H);
    if (slot < 0) return;
    if (app_module_bind_window(slot)) {
        ui_window_destroy(slot);
        stats_detach();
        ui_error("There is not enough memory.");
        return;
    }
    w = &ui_get()->windows[slot];
    w->model = &stats;
    w->has_zoom = w->has_grow = FINDER_FALSE;
    w->min_w = STATS_W;
    w->min_h = STATS_H;
    w->context_tag = HELP_VIDEO;
    w->draw_content = draw_stats;
    ui_window_set_input(w, stats_event);
    ui_window_raise(slot);
    refresh();
}
