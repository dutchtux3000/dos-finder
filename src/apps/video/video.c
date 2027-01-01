#include <stdio.h>
#include <string.h>
#include "host/app_alloc.h"
#include "res/resources.h"
#include "shell/app.h"
#include "shell/window.h"
#include "fileui/fileui.h"
#include "apps/help/topics.h"
#include "apps/video/decoder.h"
#include "apps/video/menu.h"
#include "apps/video/stats.h"
#include "fs/fs.h"
#include "host/document.h"
#include "host/activity.h"
#include "host/app_module.h"
#include "platform/plat.h"
#include "platform/perf.h"
#include "ui/finderui.h"

#define VID_MIN_W 320
#define VID_MIN_H 200
#define VID_NO_MEMORY (-3)
#define VID_PAD 8
#define VID_GAP 8
#define VID_ROW 20
#define VID_TRANSPORT_H (UI_GROWBOX + UI_BTN_H + VID_PAD + VID_ROW)
#define VID_GLYPH_PAD 6
#define VID_THUMB UI_SLIDER_THUMB
#define VIDEO_PLAY_TOKEN 1u
#define VIDEO_OPEN_TOKEN 2u
#define VIDEO_AUDIO_TOKEN 3u
#define VIDEO_SEEK_TOKEN 4u
APP_ALLOC_DEFINE_OWNER()

typedef struct {
    const VideoApi *api;
    Video *decoder;
    VideoFrame *frame;
    VideoInfo info;
    uint32_t doc, pos, seek_target;
    int seek_armed;
    int preset_w, preset_h, window_w, window_h;
    int skipped, pending;
    uint32_t pending_ms, decode_ms;
    char logical[FS_PATH_N];
} Movie;
static Movie movie;
static int g_win = -1, g_focus, g_down, g_over, g_dragging;
static unsigned long g_drag_ms;
/* User intent survives focus and file-operation holds. Only running
 * playback has an armed frame deadline. */
static int playing, running, holds, stopped;
static int background;
static uint32_t activity, deadline;
static UiColor cells[256], palette[256];
static int count;
static const DfAppHostApiV1 *g_host;
static DfAppHandle g_app;

typedef struct {
    int x, y, w, h;
} Part;

typedef struct VidLay {
    Part port, picture;
    int track_x;
    int track_y;
    int track_w;
    int play_x;
    int play_y;
    int play_w;
    int stop_x;
    int stop_y;
    int stop_w;
    int text_y;
    int label_x;
    int clock_x;
} VidLay;

static void refresh_player(int picture);

int
video_front_is(void)
{
    UiState *ui;
    UiWindow *w;

    if (g_win < 0 || g_win >= UI_MAX_WINDOWS) {
        return 0;
    }
    ui = ui_get();
    w = &ui->windows[g_win];
    if (!w->in_use || w->model != &movie) {
        return 0;
    }
    return ui->active_win == g_win
           || (stats_slot() >= 0 && ui->active_win == stats_slot());
}

void
video_toggle_fullscreen(void)
{
    UiWindow *w;

    if (g_win < 0) return;
    w = &ui_get()->windows[g_win];
    if (ui_window_front() != g_win) {
        ui_window_raise(g_win);
    }
    ui_window_toggle_fullscreen(w);
    if (ui_get()->fullscreen == w) {
        ui_cursor_fullscreen_idle(3000);
    }
}

static int
fullscreen_playing(void)
{
    return running && g_win >= 0 && ui_get()->fullscreen == &ui_get()->windows[g_win];
}

void
video_show_stats(void)
{
    stats_open(g_win);
}

int
video_is_playing(void)
{
    return running;
}

static void
invalidate(void)
{
    if (g_win >= 0) {
        ui_invalidate_window(&ui_get()->windows[g_win]);
    }
}

/* Only the installed movie may own a device. Preparing a replacement must
 * leave the current movie and its queued audio intact on failure. */
static struct {
    unsigned char *pcm;
    int frames, bytes, pending, draining, tried, unavailable;
    uint32_t end, pause_at;
    int started, tail_ticks, consecutive_skips;
    long position;
    uint32_t last_progress, waits, drops, maximum_late;
    uint32_t audio_ms, decode_ms, convert_ms, draw_ms, frames_decoded, read_waits;
    uint32_t retries, yields;
    UiPaintTotals initial;
    PerfPassTotals loop;
    unsigned long picture_only, full_content, controls_ms;
    unsigned long sliders, clocks, buttons, labels;
    int trace, read_wait, awaiting_draw, painted;
    uint32_t requested_at, drawn_at, before_draw_ms, after_draw_ms, draws, longest_draw;
} output;

static void
audio_close(void)
{
    app_module_cancel_id("VIDEO.APP", VIDEO_AUDIO_TOKEN);
    if (output.pcm) {
        plat_log(
            "video: sync position=%ld ms, waits=%lu, skipped=%lu, peak late=%lu ms",
            output.position, (unsigned long)output.waits, (unsigned long)output.drops,
            (unsigned long)output.maximum_late);
        g_host->audio_close(g_app);
        plat_log("video: totals frames=%lu decode=%lu ms convert=%lu ms "
                 "port=%lu ms audio=%lu ms audio read waits=%lu",
                 (unsigned long)output.frames_decoded, (unsigned long)output.decode_ms,
                 (unsigned long)output.convert_ms, (unsigned long)output.draw_ms,
                 (unsigned long)output.audio_ms, (unsigned long)output.read_waits);
        plat_log("video: redraws=%lu request to draw=%lu ms draw to next work=%lu ms "
                 "longest round trip=%lu ms",
                 (unsigned long)output.draws, (unsigned long)output.before_draw_ms,
                 (unsigned long)output.after_draw_ms,
                 (unsigned long)output.longest_draw);
        plat_log("video: immediate retries=%lu catch-up yields=%lu",
                 (unsigned long)output.retries, (unsigned long)output.yields);
        if (output.trace) {
            UiPaintTotals end;
            PerfPassTotals loop;
            int i;

            perf_pass_totals(&loop);
            for (i = 0; i < PASS_COUNT; i++) {
                loop.ms[i] -= output.loop.ms[i];
            }
            plat_log("video: loop setup=%lu ms polls=%lu (%lu ms) waits=%lu (%lu ms) "
                     "input=%lu ms work=%lu ms idle=%lu ms frame=%lu ms clock=%lu ms",
                     loop.ms[PASS_SETUP], loop.polls - output.loop.polls,
                     loop.ms[PASS_POLL], loop.waits - output.loop.waits,
                     loop.ms[PASS_WAIT], loop.ms[PASS_INPUT], loop.ms[PASS_WORK],
                     loop.ms[PASS_IDLE], loop.ms[PASS_FRAME], loop.ms[PASS_CLOCK]);

            ui_paint_totals(&end);
            plat_log("video: Finder paint=%lu ms GrBitBlt=%lu ms copies=%lu "
                     "pixels=%llu",
                     end.paint_ms - output.initial.paint_ms,
                     end.transfer_ms - output.initial.transfer_ms,
                     end.transfers - output.initial.transfers,
                     end.pixels - output.initial.pixels);
            plat_log("video: picture only=%lu full content=%lu controls=%lu ms "
                     "slider=%lu clock=%lu buttons=%lu status=%lu",
                     output.picture_only, output.full_content, output.controls_ms,
                     output.sliders, output.clocks, output.buttons, output.labels);
        }
        plat_block_free(output.pcm);
    }
    memset(&output, 0, sizeof(output));
}

static void
audio_finish(const char *reason)
{
    if (reason) {
        plat_log("video: %s, continuing silently", reason);
    }
    audio_close();
    output.tried = FINDER_TRUE;
    output.unavailable = reason != NULL;
    movie.api->audio_read(movie.decoder, NULL, 0);
    refresh_player(FINDER_FALSE);
}

static void
audio_tick(void)
{
    int rc, budget = 6;
    uint32_t now, begin = output.trace ? plat_msec() : 0;

    while (!output.draining && budget-- && g_host->audio_ready(g_app)) {
        if (!output.pending) {
            PlatMemOwner prev = APP_ALLOC_SELECT_OWNER();
            rc = movie.api->audio_read(movie.decoder, output.pcm, output.frames);
            APP_ALLOC_RESTORE_OWNER(prev);
            output.read_wait = rc == VIDEO_AUDIO_WAIT;
            if (output.read_wait) {
                output.read_waits++;
                break;
            }
            if (rc < 0) {
                audio_finish("audio decode failed");
                return;
            }
            if (!rc) {
                output.draining = FINDER_TRUE;
                break;
            }
            if (rc < output.frames) {
                int bytes = rc * movie.info.channels * 2;
                memset(output.pcm + bytes, 0, output.bytes - bytes);
            }
            if (!output.started) {
                movie.api->get_info(movie.decoder, &movie.info);
            }
            output.pending = FINDER_TRUE;
        }
        if (!output.started && movie.info.audio_origin > 0
            && (uint32_t)movie.info.audio_origin
                   > movie.pos + movie.info.interval / 2) {
            break;
        }
        rc = g_host->audio_write(g_app, output.pcm, output.bytes);
        if (rc > 0) break;
        if (rc < 0) {
            audio_finish("audio write failed");
            return;
        }
        output.pending = FINDER_FALSE;
        /* Estimate late feeds separately from the presentation clock. */
        now = plat_msec();
        /* After an underrun the SB16 may accept several periods before
         * restarting DMA. A successful write is progress for the timeout,
         * but only the device cursor can advance the presentation clock. */
        output.last_progress = now;
        if (!output.started || (int32_t)(now - output.end) > 0) {
            if (output.started) {
                stats_audio_late();
            }
            output.started = FINDER_TRUE;
            output.end = now;
        }
        output.end += (output.frames * 1000 + movie.info.rate - 1) / movie.info.rate;
    }
    if (output.trace) {
        uint32_t elapsed = plat_msec() - begin;

        if (elapsed < INT32_MAX) {
            output.audio_ms += elapsed;
        }
    }
    if (output.draining) {
        rc = g_host->audio_drain(g_app);
        if (rc <= 0) {
            audio_finish(rc ? "audio drain failed" : NULL);
            return;
        }
    }
    if (app_module_schedule_id("VIDEO.APP", VIDEO_AUDIO_TOKEN, 10,
                               DF_APP_WORK_NORMAL)) {
        audio_finish("cannot schedule audio");
    }
}

static void
audio_start(void)
{
    int32_t frames, rc;
    int rate = movie.info.rate;

    if (!rate) return;
    if (output.pcm) {
        output.end += plat_msec() - output.pause_at;
        output.last_progress = plat_msec();
        output.consecutive_skips = 0;
        g_host->audio_resume(g_app);
    } else {
        if (output.tried) return;
        rc = g_host->audio_open(g_app, rate, movie.info.channels, 16, rate / 20,
                                &frames);
        if (rc) {
            audio_finish(rc == DF_APP_AUDIO_BUSY ? "sound card busy"
                                                 : "no audio device");
            return;
        }
        if (frames > 0 && frames <= rate / 4) {
            output.frames = frames;
            output.bytes = frames * movie.info.channels * 2;
            output.pcm = plat_block_realloc(NULL, output.bytes);
        }
        if (!output.pcm) {
            g_host->audio_close(g_app);
            audio_finish("cannot allocate audio period");
            return;
        }
        output.trace = plat_log_active();
        if (output.trace) {
            ui_paint_totals(&output.initial);
            perf_pass_totals(&output.loop);
        }
        plat_log("video: PCM %d Hz, %d channels, %d frames per period", rate,
                 movie.info.channels, output.frames);
    }
    audio_tick();
}

static void
arm(uint32_t delay)
{
    if (app_module_schedule_id("VIDEO.APP", VIDEO_PLAY_TOKEN, delay, DF_APP_WORK_NORMAL)
        != 0) {
        plat_log("video: could not schedule playback");
        running = playing = FINDER_FALSE;
        audio_close();
    }
}

static void
cancel_preview(void)
{
    if (movie.seek_armed) {
        app_module_cancel_id("VIDEO.APP", VIDEO_SEEK_TOKEN);
        movie.seek_armed = FINDER_FALSE;
    }
    movie.seek_target = 0;
}

/* Modal loops leave the player in front but do not service its normal
 * playback work. Pause the device before it repeats the last PCM period. */
static int
playback_available(void)
{
    UiState *ui = ui_get();

    return !holds && !ui->dialog_open && !ui->modal.open && !ui->progress_open
           && (background || video_front_is());
}

static void
apply_focus_hold(void)
{
    int available = playback_available();
    int active = playing && available;

    /* Paused movies also need preview work. A hold suspends disk reads. */
    if (movie.seek_target && available && !movie.seek_armed) {
        if (app_module_schedule_id("VIDEO.APP", VIDEO_SEEK_TOKEN, 0, DF_APP_WORK_NORMAL)
            == 0) {
            movie.seek_armed = FINDER_TRUE;
        } else {
            plat_log("video: could not schedule seek");
            movie.seek_target = 0;
            active = playing = FINDER_FALSE;
        }
    }

    if (running || active) {
        stats_sample(plat_msec(), running != active);
    }
    if (running == active) return;
    running = active;
    if (active && !movie.seek_target) {
        movie.skipped = FINDER_FALSE;
        audio_start();
        deadline = plat_msec() + movie.info.interval;
        arm(movie.info.interval);
    } else {
        app_module_cancel_id("VIDEO.APP", VIDEO_PLAY_TOKEN);
        app_module_cancel_id("VIDEO.APP", VIDEO_AUDIO_TOKEN);
        if (output.pcm) {
            output.awaiting_draw = output.painted = FINDER_FALSE;
            output.pause_at = plat_msec();
            g_host->audio_pause(g_app);
        }
    }
    refresh_player(FINDER_FALSE);
}

int
video_background_enabled(void)
{
    return background;
}

void
video_toggle_background(void)
{
    int next = !background;

    if (g_host->settings_set(g_app, "videobg", next ? "1" : "0") != DF_APP_OK
        || g_host->settings_commit(g_app) != DF_APP_OK) {
        ui_error("Cannot save Always keep on playing.");
        return;
    }
    background = next;
    apply_focus_hold();
}

static int
on_hold(void *ctx, uint32_t id, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)id;
    (void)token;
    (void)reason;
    ++holds;
    apply_focus_hold();
    return DF_APP_HANDLED;
}

static void
on_release(void *ctx, uint32_t id, uint32_t token)
{
    (void)ctx;
    (void)id;
    (void)token;
    --holds;
    apply_focus_hold();
}

static void
dispose(Movie *m)
{
    if (m->api) {
        m->api->close(m->decoder);
        video_release();
    }
    if (m->frame) {
        plat_block_free(m->frame);
    }
    if (m->doc) {
        finder_document_release(m->doc);
    }
    memset(m, 0, sizeof(*m));
}

static void
release_current(void)
{
    playing = FINDER_FALSE;
    apply_focus_hold();
    if (activity) {
        app_activity_silence(activity);
        activity = 0;
    }
    holds = 0;
    ui_palette_release(cells, count);
    count = 0;
    video_publish(NULL, NULL);
    cancel_preview();
    audio_close();
    dispose(&movie);
}

static void
update_palette(void)
{
    int i;
    unsigned char used[256] = {0};
    int n = 0;

    if (!movie.info.pal8) return;
    if (count) {
        for (i = 0; i < movie.frame->w * movie.frame->h; i++) {
            used[movie.frame->pixels[i]] = 1;
        }
    }
    for (i = 0; i < 256; i++) {
        uint32_t color = movie.frame->palette[i];
        unsigned char rgba[4] = {color >> 16, color >> 8, color, 255};
        if (!count) {
            ui_color_pack_rgba(&palette[i], rgba, 1);
        } else if (used[i]) {
            palette[i] = cells[n % count];
            if (n < count) {
                ui_palette_set(cells[n], rgba[0], rgba[1], rgba[2]);
            }
            n++;
        }
    }
}

/* Scale only the visible rows. Reuse a horizontal map and the last
 * expanded scanline, including when a source row repeats in fullscreen.
 * Fixed-size strips keep scratch storage independent of display size. */
static void
draw_picture(const Part *area)
{
    enum { STRIP = 512 };
    union {
        UiColor indexed[STRIP];
        unsigned char rgba[STRIP * 4];
    } row;
    uint16_t column[STRIP];
    const VideoFrame *f = movie.frame;
    int x, y, i, left, top, right, bottom;

    ui_clip_get(&left, &top, &right, &bottom);
    if (left < area->x) {
        left = area->x;
    }
    if (top < area->y) {
        top = area->y;
    }
    if (right >= area->x + area->w) {
        right = area->x + area->w - 1;
    }
    if (bottom >= area->y + area->h) {
        bottom = area->y + area->h - 1;
    }
    for (x = left; x <= right; x += STRIP) {
        int n = right - x + 1 < STRIP ? right - x + 1 : STRIP;
        int last = -1;

        for (i = 0; i < n; i++) {
            column[i] = (x + i - area->x) * f->w / area->w;
        }
        for (y = top; y <= bottom; y++) {
            int sy = (y - area->y) * f->h / area->h;

            if (movie.info.pal8) {
                if (sy != last) {
                    const unsigned char *src = f->pixels + sy * f->w;

                    for (i = 0; i < n; i++) {
                        row.indexed[i] = palette[src[column[i]]];
                    }
                }
                ui_draw_scanline(x, y, row.indexed, n);
            } else {
                const unsigned char *src = f->pixels + sy * f->w * 4;

                if (f->w == area->w) {
                    ui_draw_rgba_row(x, y, src + (x - area->x) * 4, n);
                } else {
                    if (sy != last) {
                        for (i = 0; i < n; i++) {
                            memcpy(row.rgba + i * 4, src + column[i] * 4, 4);
                        }
                    }
                    ui_draw_rgba_row(x, y, row.rgba, n);
                }
            }
            last = sy;
        }
    }
}

static void
draw_port(const VidLay *l)
{
    const Part *a = &l->port, *p = &l->picture;
    int right = a->x + a->w - 1, bottom = a->y + a->h - 1;
    UiColor black = ui_hw_black();

    if (p->y > a->y) {
        ui_fill_rect(a->x, a->y, right, p->y - 1, black);
    }
    if (p->y + p->h <= bottom) {
        ui_fill_rect(a->x, p->y + p->h, right, bottom, black);
    }
    if (p->x > a->x) {
        ui_fill_rect(a->x, a->y, p->x - 1, bottom, black);
    }
    if (p->x + p->w <= right) {
        ui_fill_rect(p->x + p->w, a->y, right, bottom, black);
    }
    draw_picture(p);
}

static int
decode(Movie *m)
{
    PlatMemOwner prev = APP_ALLOC_SELECT_OWNER();
    int rc = m->api->decode_frame(m->decoder, &m->pos);

    if (rc == 1) {
        rc = m->api->render(m->decoder, m->frame);
    }

    APP_ALLOC_RESTORE_OWNER(prev);
    return rc;
}

static int
start(Movie *m)
{
    char logical[FS_PATH_N], path[PLAT_PATH_N];
    PlatMemOwner prev;
    int rc;

    if (finder_document_read_path(m->doc, logical, sizeof(logical))
        || plat_host_path(logical, path, sizeof(path))) {
        return -1;
    }
    prev = APP_ALLOC_SELECT_OWNER();
    rc = m->api->open(path, &m->decoder, &m->info, plat_log);
    APP_ALLOC_RESTORE_OWNER(prev);
    if (rc) return rc;
    if (!m->frame) {
        m->frame = plat_block_realloc(NULL, video_frame_bytes(&m->info));
        if (!m->frame) return VID_NO_MEMORY;
    } else if (m->frame->w != m->info.width || m->frame->h != m->info.height) {
        /* Rewind reuses the installed buffer. The file may have changed. */
        return -1;
    }
    if (decode(m) != 1) return -1;
    m->api->get_info(m->decoder, &m->info);
    return 0;
}

static void
finish_seek(void)
{
    cancel_preview();
    movie.pending = movie.skipped = FINDER_FALSE;
    if (running && playing) {
        audio_start();
        deadline = plat_msec() + movie.info.interval;
        arm(movie.info.interval);
    }
    stats_seek();
    update_palette();
    apply_focus_hold();
    refresh_player(FINDER_TRUE);
}

/* FLIC seeks start at the first picture. Reconstruct delta frames in
 * bounded batches, keeping the previous picture until the target is ready. */
static void
seek_preview(uint32_t ms)
{
    int flic = !strcmp(movie.info.codec, "flic");
    int remaining = flic ? 8 : 64;
    int ready = FINDER_FALSE;
    PlatMemOwner prev = APP_ALLOC_SELECT_OWNER();
    uint32_t pos;
    int rc;

    do {
        rc = movie.api->decode_frame(movie.decoder, &pos);
        if (rc != 1) break;
        remaining--;
        if (pos + movie.info.interval > ms || (!flic && !remaining)) {
            rc = movie.api->render(movie.decoder, movie.frame);
            if (rc == 1) {
                movie.pos = pos;
            }
            ready = FINDER_TRUE;
            break;
        }
        movie.api->render(movie.decoder, NULL);
    } while (remaining);
    APP_ALLOC_RESTORE_OWNER(prev);
    if (rc == 1 && !ready) {
        movie.seek_target = ms;
        apply_focus_hold();
        return;
    }
    movie.api->get_info(movie.decoder, &movie.info);
    if (rc < 1) {
        playing = FINDER_FALSE;
    }
    finish_seek();
}

static void
media_seek(unsigned long ms)
{
    int rc;

    if (!ms) {
        const char *ext = strrchr(movie.logical, '.');
        Movie first = movie;

        /* Keep the raw MPEG picture index across Stop and end of file. */
        if (ext && !plat_pathcasecmp(ext, ".M1V") && !movie.info.has_audio) {
            PlatMemOwner prev = APP_ALLOC_SELECT_OWNER();

            rc = movie.api->seek(movie.decoder, 0);
            APP_ALLOC_RESTORE_OWNER(prev);
            if (!rc && decode(&movie) == 1) goto rewound;
        }
        first.decoder = NULL;
        rc = start(&first);
        if (rc) {
            movie.api->close(first.decoder);
            plat_log("video: rewind failed (%d)", rc);
            return;
        }
        audio_close();
        movie.api->close(movie.decoder);
        movie.decoder = first.decoder;
        movie.pos = first.pos;
        movie.info = first.info;
    } else {
        PlatMemOwner prev;
        if (!movie.info.duration) return;
        if (ms >= movie.info.duration) {
            ms = movie.info.duration - 1;
        }
        prev = APP_ALLOC_SELECT_OWNER();
        rc = movie.api->seek(movie.decoder, ms);
        APP_ALLOC_RESTORE_OWNER(prev);
        if (rc < 0) return;
        audio_close();
        cancel_preview();
        stopped = FINDER_FALSE;
        seek_preview(ms);
        return;
    }
rewound:
    finish_seek();
}

void
video_press_stop(void)
{
    /* DOS repeats held shortcuts. Reopening an already rewound movie
     * on every repeat can keep the UI busy reading the same frame. */
    if (stopped && !movie.pos) return;
    stopped = FINDER_TRUE;
    playing = FINDER_FALSE;
    apply_focus_hold();
    audio_close();
    media_seek(0);
    refresh_player(FINDER_FALSE);
}

void
video_press_play(void)
{
    stopped = FINDER_FALSE;
    playing = !playing;
    apply_focus_hold();
}

static unsigned long
media_total_ms(void)
{
    return movie.info.duration;
}

static unsigned long
media_ms(void)
{
    if (g_dragging) return g_drag_ms;
    return movie.seek_target ? movie.seek_target : movie.pos;
}

/* A primed period has not played yet. Only use the device position
 * after the first write. A stalled driver must not freeze the window. */
static int
audio_time(uint32_t now, int64_t *ms)
{
    long position;

    if (!output.started) return FINDER_FALSE;
    position = app_module_audio_position_ms(g_app);
    if (position < 0) return FINDER_FALSE;
    if (position > output.position) {
        output.position = position;
        output.last_progress = now;
    } else if ((int32_t)(now - output.last_progress) > 500) {
        /* A ready device waiting for a demux packet is not a failed
         * device. Let video consume the queued pictures on its timer
         * until the next audio packet can be reached. */
        if (output.read_wait && g_host->audio_ready(g_app)) return FINDER_FALSE;
        audio_finish("playback clock stalled");
        return FINDER_FALSE;
    }
    *ms = (int64_t)movie.info.audio_origin + output.position;
    return FINDER_TRUE;
}

static int
advance_frame(void)
{
    uint32_t begin, now, previous = movie.pos;
    int64_t clock_ms, lead;
    int rc, synced;
    PlatMemOwner owner;

    if (!movie.pending) {
        begin = plat_msec();
        owner = APP_ALLOC_SELECT_OWNER();
        rc = movie.api->decode_frame(movie.decoder, &movie.pending_ms);
        APP_ALLOC_RESTORE_OWNER(owner);
        if (rc != 1) return rc;
        movie.decode_ms = plat_msec() - begin;
        if (movie.decode_ms > INT32_MAX) {
            movie.decode_ms = 0;
        }
        output.decode_ms += movie.decode_ms;
        output.frames_decoded++;
    }
    now = plat_msec();
    synced = audio_time(now, &clock_ms);
    if (synced) {
        lead = (int64_t)movie.pending_ms - clock_ms;
        if (lead > 0) {
            /* The codec holds the early frame without replacing the display. */
            movie.pending = FINDER_TRUE;
            output.waits++;
            arm(lead > 20 ? 20 : (uint32_t)lead);
            return 1;
        }
        if (-lead > output.maximum_late) {
            output.maximum_late = (uint32_t)-lead;
        }
        /* A slow draw can cost several picture intervals. Consume late
         * reference frames to free demux space for audio. Bound the run
         * of skips so even an overloaded machine still shows progress. */
        movie.skipped =
            output.consecutive_skips < 6
            && -lead >= (output.consecutive_skips ? 2 : 1) * movie.info.interval;
        if (movie.skipped) {
            output.drops++;
            output.consecutive_skips++;
        } else {
            output.consecutive_skips = 0;
        }
        lead += movie.info.interval;
        deadline = now + (lead > 0 ? (uint32_t)lead : 0);
    } else {
        output.consecutive_skips = 0;
        deadline += movie.pending_ms > previous ? movie.pending_ms - previous
                                                : movie.info.interval;
    }
    movie.pending = FINDER_FALSE;
    movie.pos = movie.pending_ms;
    begin = plat_msec();
    rc = movie.api->render(movie.decoder, synced && movie.skipped ? NULL : movie.frame);
    now = plat_msec();
    if ((int32_t)(now - begin) > 0) {
        output.convert_ms += now - begin;
        movie.decode_ms += now - begin;
    }
    if (!synced) {
        int late = (int32_t)(deadline - now) < -(int32_t)movie.info.interval;

        movie.skipped = late && !movie.skipped;
        if (late) {
            deadline = now;
        }
    }
    return rc;
}

static void
video_app_loop(void *state, const DfAppWorkEvent *work)
{
    uint32_t prev, begin, now;
    int rc, remaining = 4;
    int32_t delay;

    (void)state;
    apply_focus_hold();
    if (!work) return;
    if (work->token == VIDEO_SEEK_TOKEN) {
        movie.seek_armed = FINDER_FALSE;
        if (movie.seek_target && playback_available()) {
            seek_preview(movie.seek_target);
        }
        return;
    }
    if (!running || movie.seek_target) return;
    if (output.painted) {
        uint32_t gap;

        now = plat_msec();
        gap = now - output.requested_at;
        if (gap < INT32_MAX && (int32_t)(now - output.drawn_at) >= 0) {
            output.after_draw_ms += now - output.drawn_at;
            output.draws++;
            if (gap > output.longest_draw) {
                output.longest_draw = gap;
            }
        }
        output.painted = FINDER_FALSE;
    }
    if (work->token == VIDEO_AUDIO_TOKEN && output.pcm) {
        audio_tick();
        return;
    }
    if (work->token != VIDEO_PLAY_TOKEN) return;
    begin = plat_msec();
    do {
        prev = movie.pos;
        rc = advance_frame();
        if (rc != 1) {
            /* Keep the last picture up while the final periods drain. */
            if (!rc && output.pcm && output.tail_ticks++ < 50) {
                arm(20);
                return;
            }
            video_press_stop();
            if (rc < 0) {
                plat_log("video: decode failed at %lu ms (%d)", (unsigned long)prev,
                         rc);
                ui_error("Unable to decode this video.");
            }
            return;
        }
        if (movie.pending) return;
        /* Freeing a picture slot can unblock the next PCM packet. */
        if (output.pcm && !output.draining && g_host->audio_ready(g_app)) {
            audio_tick();
        }
        stats_decoded(movie.decode_ms, movie.skipped);
        if (!output.consecutive_skips) break;
        /* Even a single missed interval means the next picture may
         * already be due. Check its timestamp before yielding to Finder,
         * subject to the same four-picture and 20 ms limits. */
        if (!--remaining || (uint32_t)(plat_msec() - begin) >= 20) {
            output.yields++;
            break;
        }
        output.retries++;
    } while (1);
    if (!movie.skipped) {
        update_palette();
        refresh_player(FINDER_TRUE);
        if (output.trace) {
            output.requested_at = plat_msec();
            output.awaiting_draw = FINDER_TRUE;
        }
    }
    delay = (int32_t)(deadline - plat_msec());
    arm(delay > 0 ? (uint32_t)delay : 1);
}

static void
fmt_one(char *dst, unsigned long ms)
{
    unsigned long m, sec;

    sec = ms / 1000ul;
    m = sec / 60ul;
    sec = sec % 60ul;
    if (m > 999ul) {
        m = 999ul;
    }
    sprintf(dst, "%02lu:%02lu", m, sec);
}

static void
fmt_clock(char *dst, int n, unsigned long left, unsigned long right)
{
    char a[16], b[16];
    int i, j;

    if (dst == NULL || n < 1) {
        return;
    }
    fmt_one(a, left);
    fmt_one(b, right);
    i = 0;
    for (j = 0; a[j] != '\0' && i < n - 1; j++) {
        dst[i++] = a[j];
    }
    if (i < n - 1) {
        dst[i++] = '/';
    }
    for (j = 0; b[j] != '\0' && i < n - 1; j++) {
        dst[i++] = b[j];
    }
    dst[i] = '\0';
}

static int
wider_glyph(int a, int b)
{
    if (b > a) {
        return b;
    }
    return a;
}

static Part
fit_picture(Part port, const VideoFrame *frame)
{
    int width = frame->w, height = frame->h;
    int w = port.w, h = port.h;

    if (w * height > h * width) {
        w = h * width / height;
        if (w < 1) {
            w = 1;
        }
    } else {
        h = w * height / width;
        if (h < 1) {
            h = 1;
        }
    }
    return (Part){port.x + (port.w - w) / 2, port.y + (port.h - h) / 2, w, h};
}

static void
video_layout(const UiWindow *w, VidLay *lay)
{
    int cx, cy, cw, ch, mark, inner;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    inner = cw - VID_PAD * 2;
    if (inner < VID_THUMB + 1) {
        inner = VID_THUMB + 1;
    }
    lay->track_x = cx + VID_PAD;
    /* Leave the bottom right corner free for the standard grow box. */
    lay->track_y = cy + ch - VID_TRANSPORT_H;
    lay->port = (Part){lay->track_x + 1, cy + VID_PAD, inner - 2,
                       lay->track_y - VID_GAP - cy - VID_PAD};
    if (ui_get()->fullscreen == w) {
        lay->port = (Part){0, 0, UI_SCREEN_W, UI_SCREEN_H};
    }
    /* Minimum control width can leave extra space around a small movie.
     * Manual resizing, zoom and fullscreen use the entire available port. */
    if (!w->zoomed && ui_get()->fullscreen != w && w->w == movie.window_w
        && w->h == movie.window_h) {
        lay->picture = (Part){lay->port.x + (lay->port.w - movie.preset_w) / 2,
                              lay->port.y + (lay->port.h - movie.preset_h) / 2,
                              movie.preset_w, movie.preset_h};
    } else {
        lay->picture = fit_picture(lay->port, movie.frame);
    }
    lay->track_w = inner;
    lay->play_y = lay->track_y + VID_ROW + VID_PAD;
    mark = wider_glyph(ui_play_glyph_w(), ui_pause_glyph_w());
    lay->play_w = mark + VID_GLYPH_PAD * 2;
    lay->stop_w = ui_stop_glyph_w() + VID_GLYPH_PAD * 2;
    lay->stop_y = lay->play_y;
    lay->play_x = cx + VID_PAD;
    lay->stop_x = lay->play_x + lay->play_w + VID_GAP;
    lay->label_x = lay->stop_x + lay->stop_w + VID_GAP * 2 - 4;
    lay->text_y = lay->play_y + (UI_BTN_H - 8) / 2;
    /* PC8x8, mm:ss/mm:ss with an optional hundreds digit on each side. */
    lay->clock_x =
        lay->track_x + lay->track_w
        - 8 * (11 + (media_ms() >= 6000000ul) + (media_total_ms() >= 6000000ul));
}

/* Compute the frame before creating the window so the opening outline
 * matches the same preset used by the Controls menu. */
static void
video_size_preset(Movie *m, int cmd)
{
    int extra_w = 2 * (UI_FRAME + VID_PAD + 1);
    int extra_h = 2 * UI_FRAME + UI_TITLEBAR_H + VID_PAD + VID_GAP + VID_TRANSPORT_H;
    int scale = cmd == CMD_VID_HALF ? 1 : cmd == CMD_VID_NORMAL ? 2 : 4;
    Part available = {0, 0, UI_SCREEN_W - extra_w,
                      UI_SCREEN_H - UI_MENUBAR_H - extra_h};

    m->preset_w = (m->frame->w * scale + 1) / 2;
    m->preset_h = (m->frame->h * scale + 1) / 2;
    if (m->preset_w > available.w || m->preset_h > available.h) {
        Part picture = fit_picture(available, m->frame);

        m->preset_w = picture.w;
        m->preset_h = picture.h;
    }
    m->window_w = m->preset_w + extra_w;
    m->window_h = m->preset_h + extra_h;
    if (m->window_w < VID_MIN_W) {
        m->window_w = VID_MIN_W;
    }
    if (m->window_h < VID_MIN_H) {
        m->window_h = VID_MIN_H;
    }
}

static void
apply_video_size(UiWindow *w)
{
    if (ui_get()->fullscreen == w) {
        ui_window_end_fullscreen();
    }
    ui_window_raise(g_win);
    w->zoomed = FINDER_FALSE;
    ui_window_set_frame(w, w->x, w->y, movie.window_w, movie.window_h);
    ui_window_clamp_frame(w);
    invalidate();
}

void
video_set_size(int cmd)
{
    video_size_preset(&movie, cmd);
    apply_video_size(&ui_get()->windows[g_win]);
}

enum { PLAY, STOP, SLIDER, STATUS, CLOCK, PARTS };

static void
control_bounds(const VidLay *l, Part parts[PARTS])
{
    int r = UI_DEFAULT_RING;

    parts[PLAY] =
        (Part){l->play_x - r, l->play_y - r, l->play_w + 2 * r, UI_BTN_H + 2 * r};
    parts[STOP] =
        (Part){l->stop_x - r, l->stop_y - r, l->stop_w + 2 * r, UI_BTN_H + 2 * r};
    parts[SLIDER] = (Part){l->track_x - 3, l->track_y - 3, l->track_w + 6, VID_ROW + 6};
    parts[STATUS] = (Part){l->label_x, l->text_y, l->clock_x - l->label_x - VID_GAP, 8};
    parts[CLOCK] =
        (Part){l->clock_x, l->text_y, l->track_x + l->track_w - l->clock_x, 8};
}

static const char *
player_status(void)
{
    if (!running) return stopped ? "Stopped" : "Paused";
    if (movie.info.has_audio && (!movie.info.rate || output.unavailable)) {
        return "Playing silently";
    }
    return "Playing";
}

/* Track requested pixels, even if a covering window hides them. Exposure
 * always paints current state independently of this invalidation cache. */
static void
refresh_player(int picture)
{
    static int thumb, focus, pressed, pause_icon, clock_width, track_width;
    static unsigned long seconds, duration;
    static const char *label;
    VidLay l;
    Part parts[PARTS];
    int i, next, down, changed[PARTS];
    const char *status;
    unsigned long ms, total;

    if (g_win < 0 || !movie.frame) return;
    video_layout(&ui_get()->windows[g_win], &l);
    if (picture) {
        ui_invalidate(l.picture.x, l.picture.y, l.picture.w, l.picture.h);
    }
    if (ui_get()->fullscreen == &ui_get()->windows[g_win]) {
        track_width = 0;
        return;
    }
    control_bounds(&l, parts);
    ms = media_ms();
    total = media_total_ms();
    next = ui_slider_offset(l.track_w, ms, total);
    down = g_over ? g_down : 0;
    status = player_status();
    changed[PLAY] = running != pause_icon || (pressed == 1) != (down == 1)
                    || (focus == 1) != (g_focus == 1);
    changed[STOP] = (pressed == 2) != (down == 2) || (focus == 2) != (g_focus == 2);
    changed[SLIDER] =
        track_width != l.track_w || next != thumb || (focus == 3) != (g_focus == 3);
    if (track_width == l.track_w && next != thumb && focus == g_focus) {
        /* Only the two thumb extents and the track between them change. */
        int first = next < thumb ? next : thumb;
        int last = next > thumb ? next : thumb;

        parts[SLIDER] =
            (Part){l.track_x + first, l.track_y, last - first + VID_THUMB, VID_ROW};
    }
    changed[STATUS] = status != label || clock_width != parts[CLOCK].w;
    changed[CLOCK] = seconds != ms / 1000 || duration != total / 1000;
    if (clock_width != parts[CLOCK].w) {
        /* Clear both old and new text extents, including the gap. */
        parts[STATUS].w = l.track_x + l.track_w - l.label_x;
        changed[CLOCK] = FINDER_FALSE;
    }
    for (i = 0; i < PARTS; i++) {
        if (changed[i]) {
            ui_invalidate(parts[i].x, parts[i].y, parts[i].w, parts[i].h);
        }
    }
    track_width = l.track_w;
    thumb = next;
    focus = g_focus;
    pressed = down;
    pause_icon = running;
    label = status;
    seconds = ms / 1000;
    duration = total / 1000;
    clock_width = parts[CLOCK].w;
}

static int
hit_control(const UiWindow *w, int mx, int my)
{
    VidLay lay;

    video_layout(w, &lay);
    if (ui_in_rect(mx, my, lay.play_x, lay.play_y, lay.play_w, UI_BTN_H)) {
        return 1;
    }
    if (ui_in_rect(mx, my, lay.stop_x, lay.stop_y, lay.stop_w, UI_BTN_H)) {
        return 2;
    }
    if (media_total_ms()
        && ui_in_rect(mx, my, lay.track_x, lay.track_y, lay.track_w, VID_ROW)) {
        return 3;
    }
    return 0;
}

static unsigned long
drag_ms(const UiWindow *w, int mx)
{
    VidLay lay;

    video_layout(w, &lay);
    return ui_slider_value_at(mx - lay.track_x, lay.track_w, media_total_ms(), 0);
}

static void
draw_glyph_button(int x, int y, int w, int h, int gw, int gh, int pressed, int mark,
                  int focused)
{
    UiGlyphDraw draw;

    draw = ui_draw_play_glyph;
    if (mark == 1) {
        draw = ui_draw_pause_glyph;
    } else if (mark == 2) {
        draw = ui_draw_stop_glyph;
    }
    ui_draw_glyph_button(x, y, w, h, draw, gw, gh, pressed, 0, focused);
}

static void
draw_video(UiWindow *w)
{
    VidLay l;
    Part parts[PARTS];
    char clock[24];
    unsigned long begin;
    int i, hit[PARTS], active, gw, gh, left, top, right, bottom;

    video_layout(w, &l);
    if (ui_clip_hits(l.port.x, l.port.y, l.port.x + l.port.w - 1,
                     l.port.y + l.port.h - 1)) {
        int visible =
            ui_clip_hits(l.picture.x, l.picture.y, l.picture.x + l.picture.w - 1,
                         l.picture.y + l.picture.h - 1);

        begin = plat_msec();
        if (visible && output.awaiting_draw) {
            uint32_t gap = begin - output.requested_at;

            if (gap < INT32_MAX) {
                output.before_draw_ms += gap;
            }
            output.drawn_at = begin;
            output.painted = FINDER_TRUE;
            output.awaiting_draw = FINDER_FALSE;
        }
        draw_port(&l);
        begin = plat_msec() - begin;
        if (begin > INT32_MAX) {
            begin = 0;
        }
        output.draw_ms += begin;
        if (visible) {
            stats_presented(begin);
        }
        ui_clip_get(&left, &top, &right, &bottom);
        if (ui_get()->fullscreen == w || bottom < l.track_y - 3) {
            output.picture_only++;
            return;
        }
        if (left <= l.track_x && right >= l.track_x + l.track_w - 1 && top <= l.port.y
            && bottom >= l.play_y + UI_BTN_H - 1) {
            output.full_content++;
        }
    }
    begin = output.trace ? plat_msec() : 0;
    control_bounds(&l, parts);
    for (i = 0; i < PARTS; ++i) {
        Part *p = &parts[i];

        hit[i] = ui_clip_hits(p->x, p->y, p->x + p->w - 1, p->y + p->h - 1);
    }
    active = ui_window_front() == g_win;
    if (hit[SLIDER]) {
        ui_clip_get(&left, &top, &right, &bottom);
        if (g_focus == 3 && active
            && (left < l.track_x || right >= l.track_x + l.track_w || top < l.track_y
                || bottom >= l.track_y + VID_ROW)) {
            ui_draw_focus_outline(l.track_x, l.track_y, l.track_w, VID_ROW, 3);
        }
        ui_draw_slider(l.track_x, l.track_y, l.track_w, 0, media_ms(),
                       media_total_ms());
        output.sliders++;
    }
    if (hit[PLAY]) {
        gw = running ? ui_pause_glyph_w() : ui_play_glyph_w();
        gh = running ? ui_pause_glyph_h() : ui_play_glyph_h();
        draw_glyph_button(l.play_x, l.play_y, l.play_w, UI_BTN_H, gw, gh,
                          g_down == 1 && g_over, running, g_focus == 1 && active);
        output.buttons++;
    }
    if (hit[STOP]) {
        draw_glyph_button(l.stop_x, l.stop_y, l.stop_w, UI_BTN_H, ui_stop_glyph_w(),
                          ui_stop_glyph_h(), g_down == 2 && g_over, 2,
                          g_focus == 2 && active);
        output.buttons++;
    }
    if (hit[STATUS]) {
        ui_clip_push(l.label_x, l.text_y, l.clock_x - VID_GAP - 1, l.text_y + 7);
        ui_text_face(UI_FONT_PC6X8, l.label_x, l.text_y, player_status(),
                     ui_color_black(), ui_color_white());
        ui_clip_pop();
        output.labels++;
    }
    if (hit[CLOCK]) {
        fmt_clock(clock, sizeof(clock), media_ms(), media_total_ms());
        ui_text_face(UI_FONT_PC8X8, l.clock_x, l.text_y, clock, ui_color_black(),
                     ui_color_white());
        output.clocks++;
    }
    if (output.trace) {
        output.controls_ms += plat_msec() - begin;
    }
}

static int video_event(UiWindow *w, const UiInputEvent *ev);
static int
video_capture(UiWindow *w, const UiInputEvent *ev)
{
    if (ui_get()->fullscreen == w) return 0;
    if (ev->key == ' ' && (g_focus == 1 || g_focus == 2)) {
        return video_event(w, ev);
    }
    return 0;
}

static int
video_event(UiWindow *w, const UiInputEvent *ev)
{
    UiState *ui;
    static const int order[] = {3, 1, 2};
    int hit, mx, my, step;
    unsigned long ms;

    if (ev->type == UI_INPUT_KEY) {
        if (ui_get()->fullscreen == w) {
            ms = media_ms();
            if (media_total_ms()
                && ui_slider_key(ev->key, media_total_ms(), 5000, &ms)) {
                media_seek(ms);
                return 1;
            }
            return 0;
        }
        step = ui_input_tab_direction(ev);
        ms = media_ms();
        if (step != 0) {
            g_focus = ui_focus_next(order, 3, g_focus, step);
        } else if ((ev->key == UI_KEY_RETURN || ev->key == ' ') && g_focus == 1) {
            video_press_play();
        } else if ((ev->key == UI_KEY_RETURN || ev->key == ' ') && g_focus == 2) {
            video_press_stop();
        } else if (g_focus == 3 && media_total_ms() != 0
                   && ui_slider_key(ev->key, media_total_ms(), 5000, &ms)) {
            media_seek(ms);
        } else {
            return 0;
        }
        refresh_player(FINDER_FALSE);
        return 1;
    }
    if (ev->type != UI_INPUT_BUTTON && ev->type != UI_INPUT_MOTION) {
        return 0;
    }
    mx = (int)ev->x;
    my = (int)ev->y;
    hit = hit_control(w, mx, my);
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
        g_down = hit;
        if (hit != 0) {
            g_focus = hit;
        }
        g_over = (hit == 1 || hit == 2);
        g_dragging = FINDER_FALSE;
        if (hit == 3) {
            g_dragging = FINDER_TRUE;
            g_drag_ms = drag_ms(w, mx);
            g_over = FINDER_FALSE;
        }
        if (hit != 0) {
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = (int)(w - ui->windows);
        }
        refresh_player(FINDER_FALSE);
        return 1;
    }
    if (ev->type == UI_INPUT_MOTION && g_down != 0) {
        if (g_down == 3) {
            g_drag_ms = drag_ms(w, mx);
        } else {
            g_over = hit == g_down;
        }
        refresh_player(FINDER_FALSE);
        return 1;
    }
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
        if (g_down == 3) {
            g_drag_ms = drag_ms(w, mx);
            g_dragging = FINDER_FALSE;
            media_seek(g_drag_ms);
        } else if (g_down != 0 && hit == g_down) {
            if (g_down == 1) {
                video_press_play();
            } else if (g_down == 2) {
                video_press_stop();
            }
        }
        g_down = 0;
        g_over = FINDER_FALSE;
        g_dragging = FINDER_FALSE;
        refresh_player(FINDER_FALSE);
        return 1;
    }
    return 1;
}

static const char *
video_location(UiWindow *w)
{
    (void)w;
    return movie.logical;
}

static void
video_close(UiWindow *w)
{
    /* The window slot outlives the DXE that owns movie. */
    w->model = NULL;
    if (stats_slot() >= 0) {
        if (w == &ui_get()->windows[stats_slot()]) {
            stats_detach();
            return;
        }
        ui_window_destroy(stats_slot());
    }
    release_current();
    g_win = -1;
    g_down = g_over = g_dragging = FINDER_FALSE;
}

static int
video_open_document(const char *logical, uint32_t supplied)
{
    Movie next = {0};
    UiColorMode mode;
    char title[UI_TITLE_N], size_error[UI_MSG_N];
    int rc, idx = g_win;
    UiWindow *w;
    unsigned long started = plat_msec();
    const char *why = "Unable to open this video.";

    if (!ui_get_color_mode(&mode) || mode.colors < 256) {
        ui_error("Video needs 256 colors or more.");
        return -1;
    }
    ui_cursor_begin_wait();
    if (supplied) {
        if (finder_document_retain(supplied)) goto fail;
        next.doc = supplied;
    } else {
        next.doc = finder_document_open(logical);
    }
    if (!next.doc
        || finder_document_logical_path(next.doc, next.logical, sizeof(next.logical))) {
        goto fail;
    }
    if (!fs_video_kind(next.logical)) {
        why = "This file is not a video.";
        goto fail;
    }
    if (finder_document_prepare(next.doc, NULL)) goto fail;
    next.api = video_acquire_api(VIDEO_ABI);
    if (!next.api) {
        why = "Unable to load FFMPEG.DXE.";
        goto fail;
    }
    if (fs_basename(next.logical, title, sizeof(title))) {
        strcpy(title, "Video Player");
    }
    rc = start(&next);
    if (rc) {
        if (rc == VID_NO_MEMORY) {
            why = "There is not enough memory.";
        } else if (rc == VIDEO_TOO_LARGE) {
            snprintf(size_error, sizeof(size_error),
                     "%.26s%s is too large.\n"
                     "This video is %d x %d pixels.\n"
                     "The maximum is %d x %d pixels.",
                     title, strlen(title) > 26 ? "..." : "", next.info.width,
                     next.info.height, VIDEO_MAX_WIDTH, VIDEO_MAX_HEIGHT);
            why = size_error;
        }
        goto fail;
    }
    if ((mode.indexed || mode.colors < 32768) && !next.info.pal8) {
        why = "This video needs 15-bit color or more.";
        goto fail;
    }
    video_size_preset(&next, CMD_VID_NORMAL);
    if (idx < 0) {
        idx = app_window_create(UI_WK_DIALOG, title, (UI_SCREEN_W - next.window_w) / 2,
                                UI_MENUBAR_H
                                    + (UI_SCREEN_H - UI_MENUBAR_H - next.window_h) / 2,
                                next.window_w, next.window_h);
        if (idx < 0) goto fail;
        if (app_module_bind_window(idx)) {
            ui_window_destroy(idx);
            goto fail;
        }
    }
    if (!activity) {
        activity =
            app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, on_hold, on_release, NULL);
        if (!activity) {
            if (g_win < 0) {
                ui_window_destroy(idx);
            }
            goto fail;
        }
    }
    if (mode.indexed && !count) {
        count = ui_palette_reserve(cells, 256);
        if (!count) {
            why = "No palette cells are available.";
            if (g_win < 0) {
                ui_window_destroy(idx);
            }
            goto fail;
        }
    }
    cancel_preview();
    audio_close();
    dispose(&movie);
    movie = next;
    stats_reset(&movie.info);
    g_win = idx;
    w = &ui_get()->windows[idx];
    strcpy(w->title, title);
    w->model = &movie;
    w->has_grow = w->has_zoom = FINDER_TRUE;
    w->min_w = VID_MIN_W;
    w->min_h = VID_MIN_H;
    w->context_tag = HELP_VIDEO;
    w->draw_content = draw_video;
    w->draw_fullscreen = draw_video;
    w->location = video_location;
    ui_window_set_input(w, video_event);
    ui_window_set_key_input(w, video_capture);
    g_focus = 3;
    g_dragging = g_down = g_over = FINDER_FALSE;
    video_publish(movie.logical, &movie.info);
    update_palette();
    apply_video_size(w);
    playing = FINDER_TRUE;
    stopped = FINDER_FALSE;
    running = FINDER_FALSE;
    apply_focus_hold();
    ui_cursor_end_wait();
    plat_log_step(started, "video open %s: %dx%d", logical, movie.info.width,
                  movie.info.height);
    return idx;
fail:
    dispose(&next);
    ui_cursor_end_wait();
    ui_zoom_cancel();
    plat_log_step(started, "video open %s: %s", logical, why);
    ui_error(why);
    return -1;
}

static int
queue_open_dialog(void)
{
    DfAppDialogRequest req;
    DfAppWindow window;
    int entered, rc;

    window = app_module_window_id(g_win);
    if (g_host == NULL || g_host->dialog_request == NULL || window == 0) {
        return 0;
    }
    entered = app_module_enter_linked("VIDEO.APP", "Video Player");
    if (entered < 0) {
        return 0;
    }
    memset(&req, 0, sizeof(req));
    req.size = sizeof(req);
    req.kind = DF_APP_DIALOG_OPEN;
    req.window = window;
    req.token = VIDEO_OPEN_TOKEN;
    rc = g_host->dialog_request(g_app, &req) == DF_APP_OK;
    app_module_leave_linked(entered);
    return rc;
}

void
video_open_another(void)
{
    char dest[FS_PATH_N];

    if (queue_open_dialog()) {
        return;
    }
    if (!fileui_pick_file(dest, (int)sizeof(dest))) {
        return;
    }
    video_open_document(dest, 0);
}

void
video_show_info(void)
{
    DfAppDocumentInfo info = {0};
    FolderRecord entry = {0};
    char folder[FS_PATH_N];

    info.size = sizeof(info);
    if (!finder_document_info(movie.doc, &info) && info.source == DF_APP_SOURCE_REMOTE
        && !fs_parent(movie.logical, folder, sizeof(folder))) {
        entry.label = info.name;
        entry.size = info.size_bytes;
        entry.mtime = info.mtime;
        app_info_show_remote(folder, &entry);
    } else {
        app_info_show(movie.logical);
    }
}

static int32_t
video_app_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    static const AppBoundHooks hooks = {NULL, apply_focus_hold, fullscreen_playing};
    char value[8];

    if (!host || !state || !host->settings_get || !host->settings_set
        || !host->settings_commit || !host->subscribe_events
        || host->subscribe_events(app, DF_APP_EVENT_GROUP_DISPLAY) != DF_APP_OK
        || video_register_menus() || app_module_set_bound_close(NULL, video_close)
        || app_module_set_bound_hooks(&hooks)) {
        return DF_APP_ERROR;
    }
    g_host = host;
    g_app = app;
    APP_ALLOC_BIND(app);
    background = host->settings_get(app, "videobg", value, sizeof(value)) == 1
                 && !strcmp(value, "1");
    *state = NULL;
    return DF_APP_OK;
}

static int32_t
video_app_open(void *state, const DfAppOpenRequest *request)
{
    char path[FS_PATH_N];

    (void)state;
    if (request == NULL || request->size < sizeof(*request)) {
        return DF_APP_ERROR;
    }
    if (request->document == 0) {
        video_open_another();
        return DF_APP_OK;
    }
    if (finder_document_logical_path(request->document, path, sizeof(path)) != 0) {
        return DF_APP_ERROR;
    }
    return video_open_document(path, request->document) >= 0 ? DF_APP_OK : DF_APP_ERROR;
}

static int32_t
video_app_event(void *state, const DfAppEvent *event)
{
    const DfAppDialogEvent *dialog;

    (void)state;
    if (event && event->kind == DF_APP_EVENT_DISPLAY_WILL_CHANGE) {
        ui_palette_release(cells, count);
        count = 0;
        return DF_APP_HANDLED;
    }
    if (event && event->kind == DF_APP_EVENT_DISPLAY_DID_CHANGE && movie.frame) {
        UiColorMode mode;
        if (!ui_get_color_mode(&mode) || mode.colors < 256
            || (mode.indexed
                && (!movie.info.pal8 || !(count = ui_palette_reserve(cells, 256))))) {
            ui_close_window(g_win);
        } else {
            update_palette();
            invalidate();
        }
        return DF_APP_HANDLED;
    }
    if (event == NULL || event->kind != DF_APP_EVENT_DIALOG) {
        return DF_APP_UNHANDLED;
    }
    if (event->payload == NULL || event->payload_size < sizeof(DfAppDialogEvent)) {
        return DF_APP_ERROR;
    }
    dialog = (const DfAppDialogEvent *)event->payload;
    if (dialog->result == DF_APP_ERROR) {
        ui_error("There is not enough memory.");
        return DF_APP_ERROR;
    }
    if (dialog->result != 1 || dialog->document == 0) {
        return DF_APP_HANDLED;
    }
    if (video_open_document(dialog->path, dialog->document) < 0) {
        return DF_APP_ERROR;
    }
    return DF_APP_HANDLED;
}

static void
video_app_closed(void *state, DfAppWindow window, uint32_t reason)
{
    (void)state;
    (void)window;
    (void)reason;
}

static void
video_app_shutdown(void *state)
{
    (void)state;
    release_current();
    g_win = -1;
    g_host = NULL;
    g_app = 0;
    APP_ALLOC_BIND(0);
}

#ifdef FINDER_APP_DXE
const DfAppApiV1 finder_app_v1 =
#else
const DfAppApiV1 video_app_v1 =
#endif
    {sizeof(DfAppApiV1),
     DF_APP_ABI_MAJOR,
     DF_APP_ABI_MINOR,
     video_app_init,
     video_app_open,
     video_app_event,
     NULL,
     video_app_loop,
     NULL,
     video_app_closed,
     video_app_shutdown};
