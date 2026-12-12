#include "host/app_alloc.h"
#include "res/resources.h"
#include "shell/window.h"
#include "apps/help/topics.h"
/* One modeless CD player. The drive plays the disc. This window
 * keeps the position, the drive list, and the track list. It does
 * not open the PCM device and it does not stop a WAV, MP3, MIDI, or module.
 * The window stays 320 px wide and CD_H tall. A CD-ROM list a quarter
 * of the row wide sits beside the track list, then the position
 * slider, then Prev, Play/Pause, Stop, and Next. An open list hangs
 * past the frame, including above the window, and is drawn in its
 * own clip. The status is PC6x8.
 * The time is PC8x8. */
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "apps/cd/provider.h"
#include "shell/app.h"
#include "shell/selection.h"
#include "fs/fs.h"
#include "host/activity.h"
#include "host/app_module.h"
#include "platform/plat.h"
#include "ui/finderui.h"

#define CD_PAD 8
#define CD_GAP 8
#define CD_THUMB UI_SLIDER_THUMB
#define CD_ROW 20
#define CD_GLYPH_PAD 6
#define CD_W 320
#define CD_H (UI_FRAME * 2 + UI_TITLEBAR_H + CD_PAD \
    + UI_BTN_H + CD_GAP \
    + CD_ROW + CD_PAD + UI_BTN_H + CD_PAD)
#define CD_POP_ROW 16
/* The drive plays the audio. The clock and the next-track check share
 * this interval. A file player still wakes faster to refill its buffer. */
#define CD_CLOCK_MS 200
#define CD_PLAY_TOKEN 1u
#define CD_WORK (DF_APP_WORK_NORMAL | DF_APP_WORK_MODAL | DF_APP_WORK_SCREENSAVER)
/* Wait out the folder open, then start this track again. A second
 * try covers a play that the open stops. Then the button shows Play. */
#define CD_HOLD_WAIT 400
#define POP_NONE  0
#define POP_DRIVE 1
#define POP_TRACK 2

typedef struct CdLay {
    int drive_x;
    int drive_y;
    int drive_w;
    int tpop_x;
    int tpop_y;
    int tpop_w;
    int track_x;
    int track_y;
    int track_w;
    int prev_x;
    int prev_w;
    int play_x;
    int play_y;
    int play_w;
    int stop_x;
    int stop_y;
    int stop_w;
    int next_x;
    int next_w;
    int text_y;
    int label_x;
} CdLay;

APP_ALLOC_DEFINE_OWNER()

static int g_win = -1;
static int g_playing;
static int g_paused;
/* Host operation holds. Distinct from the drive's own pause
 * and from the stuck-frame timer below. */
static int g_op_holds;
static int g_op_paused;
static uint32_t g_activity;
static uint32_t g_activity_device;
static int g_played;
static int g_down;
static int g_focus;
static int g_over;
static int g_dragging;
static unsigned long g_drag_ms;
static unsigned long g_paint_bucket;
static int g_letter;
static int g_n;
static int g_i;
static unsigned long g_off;
/* A folder open can knock the drive out of play mode. These time the
 * restart of the same track so a burst of idle reports sends one play. */
static unsigned long g_hold_ms;
static int g_hold_tries;
static int g_ndrives;
static char g_letters[26];
static char g_drive_label[26][32];
static char g_track_label[PLAT_CD_MAX][12];
static FsCdTrack g_tracks[PLAT_CD_MAX];
static int g_pop;
static int g_pop_hilite;
static int g_pop_scroll;
static int g_pop_skip;
static char g_logical[FS_PATH_N];
static char g_title[UI_TITLE_N];
static const DfAppHostApiV1 *g_host;
static DfAppHandle g_app;

static void draw_cd(UiWindow *w);
static void draw_pop_list(UiWindow *w);
static int cd_event(UiWindow *w, GrEvent *ev);
static int cd_capture(UiWindow *w, GrEvent *ev);
static int cd_wheel(UiWindow *w, int mx, int my, int dx, int dy);
static int cd_close(UiWindow *w);
static void cd_pop_dismiss(UiWindow *w);
static void cd_layout(const UiWindow *w, CdLay *lay);
static int cd_play_from(unsigned long off);
static void cd_enter(int letter);
static int frame_in_track(unsigned long frame);
static void cd_apply_title(void);
static void cdplay_pause(void);
static void cdplay_resume(void);

static void
copy_text(char *dst, int n, const char *src)
{
    int i;

    if (dst == NULL || n < 1) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static int
disc_tracks(int letter, FsCdTrack *out, int max, int *n)
{
    static DfAppDiscToc toc;
    int i, count, rc;

    if (n != NULL) {
        *n = 0;
    }
    memset(&toc, 0, sizeof(toc));
    toc.size = sizeof(toc);
    rc = g_host->disc_tracks(g_app, letter, &toc);
    if (rc != 0) {
        return rc;
    }
    count = toc.count;
    if (count > max) {
        count = max;
    }
    if (count < 0) {
        count = 0;
    }
    for (i = 0; i < count; i++) {
        out[i].number = toc.track[i].number;
        out[i].start_frame = toc.track[i].start_frame;
        out[i].frames = toc.track[i].frames;
        out[i].bytes = toc.track[i].frames * 2352ul;
    }
    if (n != NULL) {
        *n = count;
    }
    return 0;
}

static int
disc_play(int letter, unsigned long start, unsigned long nframes)
{
    return g_host->disc_play(g_app, letter, (uint32_t)start, (uint32_t)nframes);
}

static int
disc_stop(int letter)
{
    return g_host->disc_stop(g_app, letter);
}

static int
disc_resume(int letter)
{
    return g_host->disc_resume(g_app, letter);
}

static int
disc_position(int letter, unsigned long *frame, int *playing, int *paused)
{
    uint32_t got;
    int32_t play, pause;
    int rc;

    got = 0;
    play = 0;
    pause = 0;
    rc = g_host->disc_position(g_app, letter, &got, &play, &pause);
    *frame = got;
    *playing = play;
    *paused = pause;
    return rc;
}

static void
disc_keep(int letter)
{
    g_host->disc_keep_playing(g_app, letter);
}

static void
cd_arm(void)
{
    if (g_playing && !g_paused) {
        (void)app_module_schedule_id("CDPLAYER.APP", CD_PLAY_TOKEN, CD_CLOCK_MS,
                                     CD_WORK);
        return;
    }
    app_module_cancel_id("CDPLAYER.APP", CD_PLAY_TOKEN);
}

static int
window_live(void)
{
    UiWindow *w;

    if (g_win < 0 || g_win >= UI_MAX_WINDOWS) {
        return 0;
    }
    w = &ui_get()->windows[g_win];
    return w->in_use && w->draw_content == draw_cd;
}

static void
invalidate_cd(void)
{
    if (window_live()) {
        ui_invalidate_window(&ui_get()->windows[g_win]);
    }
}

static int
cd_on_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)activity;
    (void)token;
    (void)reason;
    if (g_op_holds >= 8 || !g_playing) {
        return DF_APP_ERROR;
    }
    if (!g_paused) {
        cdplay_pause();
        if (!g_paused) {
            return DF_APP_ERROR;
        }
        g_op_paused = 1;
    }
    g_op_holds++;
    return DF_APP_HANDLED;
}

static void
cd_on_release(void *ctx, uint32_t activity, uint32_t token)
{
    (void)ctx;
    (void)activity;
    (void)token;
    if (g_op_holds > 0) {
        g_op_holds--;
    }
    if (g_op_holds == 0 && g_op_paused) {
        g_op_paused = 0;
        cdplay_resume();
    }
}

static void
cd_activity_sync(void)
{
    uint32_t device, id;

    if (g_playing && g_letter != 0) {
        device = (uint32_t)g_letter;
        if (g_activity != 0 && g_activity_device == device) {
            cd_arm();
            return;
        }
        if (g_activity != 0) {
            app_activity_silence(g_activity);
            g_activity = 0;
            g_activity_device = 0;
            g_op_holds = 0;
            g_op_paused = 0;
        }
        id = app_activity_listen(DF_APP_ACTIVITY_DEVICE, device, cd_on_hold,
                                 cd_on_release, NULL);
        if (id == 0) {
            cdplay_pause();
            g_op_paused = 0;
            g_op_holds = 0;
            cd_arm();
            return;
        }
        g_activity = id;
        g_activity_device = device;
        cd_arm();
        return;
    }
    if (g_activity != 0) {
        app_activity_silence(g_activity);
        g_activity = 0;
        g_activity_device = 0;
        g_op_holds = 0;
        g_op_paused = 0;
    }
    cd_arm();
}

static void
stop_hardware(void)
{
    if (g_letter != 0) {
        disc_stop(g_letter);
        disc_stop(g_letter);
    }
    g_playing = 0;
    g_paused = 0;
    cd_activity_sync();
}

static void
release_disc(void)
{
    cd_pop_dismiss(NULL);
    stop_hardware();
    g_letter = 0;
    g_n = 0;
    g_i = 0;
    g_off = 0;
    g_logical[0] = '\0';
    g_dragging = 0;
    g_paint_bucket = 0;
}

static int
wider_glyph(int a, int b)
{
    if (b > a) {
        return b;
    }
    return a;
}

static void
cd_layout(const UiWindow *w, CdLay *lay)
{
    int cx, cy, cw, ch, mark, inner, span;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    inner = cw - CD_PAD * 2;
    if (inner < CD_THUMB + 1) {
        inner = CD_THUMB + 1;
    }
    lay->drive_x = cx + CD_PAD;
    lay->drive_y = cy + CD_PAD;
    span = inner - CD_GAP;
    if (span < 80) {
        span = 80;
    }
    lay->drive_w = span / 4;
    if (lay->drive_w < 48) {
        lay->drive_w = 48;
    }
    lay->tpop_w = span - lay->drive_w;
    if (lay->tpop_w < 40) {
        lay->tpop_w = 40;
    }
    lay->tpop_x = lay->drive_x + lay->drive_w + CD_GAP;
    lay->tpop_y = lay->drive_y;
    lay->track_x = cx + CD_PAD;
    lay->track_w = inner;
    lay->track_y = lay->drive_y + UI_BTN_H + CD_GAP;
    lay->play_y = lay->track_y + CD_ROW + CD_PAD;
    mark = wider_glyph(ui_play_glyph_w(), ui_pause_glyph_w());
    lay->play_w = mark + CD_GLYPH_PAD * 2;
    lay->stop_w = ui_stop_glyph_w() + CD_GLYPH_PAD * 2;
    lay->stop_y = lay->play_y;
    lay->prev_w = ui_prev_glyph_w() + CD_GLYPH_PAD * 2;
    lay->next_w = ui_next_glyph_w() + CD_GLYPH_PAD * 2;
    lay->prev_x = cx + CD_PAD;
    lay->play_x = lay->prev_x + lay->prev_w + CD_GAP;
    lay->stop_x = lay->play_x + lay->play_w + CD_GAP;
    lay->next_x = lay->stop_x + lay->stop_w + CD_GAP;
    lay->label_x = lay->next_x + lay->next_w + CD_GAP * 2 - 4;
    lay->text_y = lay->play_y + (UI_BTN_H - 8) / 2;
}

static int
transport_ready(void)
{
    return g_letter != 0 && g_n > 0 && g_i >= 0 && g_i < g_n;
}

static int
can_step(int dir)
{
    int next;

    if (g_n < 1 || g_i < 0 || g_i >= g_n) {
        return 0;
    }
    next = g_i + dir;
    return next >= 0 && next < g_n;
}

static int
hit_control(const UiWindow *w, int mx, int my)
{
    CdLay lay;

    cd_layout(w, &lay);
    if (can_step(-1)
        && ui_in_rect(mx, my, lay.prev_x, lay.play_y, lay.prev_w, UI_BTN_H)) {
        return 4;
    }
    if (transport_ready()
        && ui_in_rect(mx, my, lay.play_x, lay.play_y, lay.play_w, UI_BTN_H)) {
        return 1;
    }
    if (transport_ready()
        && ui_in_rect(mx, my, lay.stop_x, lay.stop_y, lay.stop_w, UI_BTN_H)) {
        return 2;
    }
    if (can_step(1)
        && ui_in_rect(mx, my, lay.next_x, lay.play_y, lay.next_w, UI_BTN_H)) {
        return 5;
    }
    if (ui_in_rect(mx, my, lay.drive_x, lay.drive_y, lay.drive_w, UI_BTN_H)) {
        return 6;
    }
    if (ui_in_rect(mx, my, lay.tpop_x, lay.tpop_y, lay.tpop_w, UI_BTN_H)) {
        return 7;
    }
    if (ui_in_rect(mx, my, lay.track_x, lay.track_y, lay.track_w, CD_ROW)) {
        return 3;
    }
    return 0;
}

static unsigned long
media_total_ms(void)
{
    if (g_n > 0 && g_i >= 0 && g_i < g_n) {
        return g_tracks[g_i].frames * 1000ul / 75ul;
    }
    return 0;
}

static unsigned long
media_pos_ms(void)
{
    unsigned long ms, total;

    ms = g_off * 1000ul / 75ul;
    total = media_total_ms();
    if (total > 0 && ms > total) {
        ms = total;
    }
    return ms;
}

static unsigned long
media_ms(void)
{
    if (g_dragging) {
        return g_drag_ms;
    }
    return media_pos_ms();
}

static unsigned long
drag_ms(const UiWindow *w, int mx)
{
    CdLay lay;

    cd_layout(w, &lay);
    return ui_slider_value_at(mx - lay.track_x, lay.track_w, media_total_ms(), 0);
}

static const char *
status_label(void)
{
    if (g_n < 1) {
        return "No audio CD";
    }
    if (g_paused) {
        return "Paused";
    }
    if (g_playing) {
        return "Playing";
    }
    if (g_played) {
        return "Stopped";
    }
    return "Sound";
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
status_text_w(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC8x8, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
draw_cd_popup(int x, int y, int w, int h, const char *label, int pressed, int disabled,
              int focused)
{
    if (disabled) {
        ui_draw_popup_disabled(x, y, w, h, label);
    } else {
        ui_draw_popup(x, y, w, h, label, pressed, focused);
    }
}

/* mark: 0 play, 1 pause, 2 stop, 3 prev, 4 next. */
static void
draw_glyph_button(int x, int y, int w, int h, int gw, int gh, int pressed, int mark,
                  int disabled, int focused)
{
    UiGlyphDraw draw;

    draw = ui_draw_play_glyph;
    if (mark == 1) {
        draw = ui_draw_pause_glyph;
    } else if (mark == 2) {
        draw = ui_draw_stop_glyph;
    } else if (mark == 3) {
        draw = ui_draw_prev_glyph;
    } else if (mark == 4) {
        draw = ui_draw_next_glyph;
    }
    ui_draw_glyph_button(x, y, w, h, draw, gw, gh, pressed, disabled, focused);
}

static void
draw_pos_slider(int x, int y, int w, unsigned long ms, unsigned long total)
{
    ui_draw_slider(x, y, w, 0, ms, total);
}

static void
remember_drives(void)
{
    int i;

    g_ndrives = fs_cd_drives(g_letters, 26);
    for (i = 0; i < g_ndrives; i++) {
        fs_cd_drive_label(g_letters[i], g_drive_label[i], 32);
    }
}

static void
remember_tracks(void)
{
    int i;

    for (i = 0; i < g_n && i < PLAT_CD_MAX; i++) {
        sprintf(g_track_label[i], "Track %02d", g_tracks[i].number);
    }
}

static void
set_names(void)
{
    if (g_n > 0 && g_i >= 0 && g_i < g_n && g_letter != 0) {
        sprintf(g_title, "Track %02d", g_tracks[g_i].number);
        sprintf(g_logical, "%c:/Track %02d", g_letter, g_tracks[g_i].number);
    } else if (g_letter != 0) {
        copy_text(g_title, UI_TITLE_N, "CD-Player");
        sprintf(g_logical, "%c:/CD-Player", g_letter);
    } else {
        copy_text(g_title, UI_TITLE_N, "CD-Player");
        copy_text(g_logical, FS_PATH_N, "CD-Player");
    }
}

static void
cd_apply_title(void)
{
    UiWindow *w;

    set_names();
    if (!window_live()) {
        return;
    }
    w = &ui_get()->windows[g_win];
    copy_text(w->title, UI_TITLE_N, g_title);
}

static const char *
drive_caption(void)
{
    static char buf[32];

    if (g_letter == 0) {
        return "CD-ROM";
    }
    fs_cd_drive_label(g_letter, buf, (int)sizeof(buf));
    if (buf[0] == '\0') {
        return "CD-ROM";
    }
    return buf;
}

static const char *
track_caption(void)
{
    static char buf[16];

    if (g_n < 1 || g_i < 0 || g_i >= g_n) {
        return "Track";
    }
    sprintf(buf, "Track %02d", g_tracks[g_i].number);
    return buf;
}

static void
cd_enter(int letter)
{
    int n, rc;

    cd_pop_dismiss(NULL);
    stop_hardware();
    g_letter = letter;
    g_n = 0;
    g_i = 0;
    g_off = 0;
    g_playing = 0;
    g_paused = 0;
    g_played = 0;
    g_hold_ms = 0;
    g_hold_tries = 0;
    n = 0;
    if (letter != 0) {
        rc = disc_tracks(letter, g_tracks, PLAT_CD_MAX, &n);
        if (rc != 0) {
            n = 0;
        }
    }
    g_n = n;
    if (n > 0) {
        g_played = 1;
    }
    remember_tracks();
    set_names();
}

static int
cd_play_from(unsigned long off)
{
    unsigned long total, nframes, start;
    int rc;

    if (!transport_ready()) {
        plat_beep();
        cd_activity_sync();
        return -1;
    }
    total = g_tracks[g_i].frames;
    if (off > total) {
        off = total;
    }
    nframes = total - off;
    if (nframes == 0) {
        if (g_playing || g_paused) {
            disc_stop(g_letter);
            disc_stop(g_letter);
            g_playing = 0;
            g_paused = 0;
            g_played = 1;
        }
        g_off = off;
        cd_activity_sync();
        return 0;
    }
    disc_stop(g_letter);
    disc_stop(g_letter);
    start = g_tracks[g_i].start_frame + off;
    rc = disc_play(g_letter, start, nframes);
    g_off = off;
    if (rc != 0) {
        plat_log("cd play %s: result %d", g_logical, rc);
        cd_activity_sync();
        return rc;
    }
    g_playing = 1;
    g_paused = 0;
    g_played = 1;
    g_paint_bucket = (off * 1000ul / 75ul) / (unsigned long)CD_CLOCK_MS;
    plat_log("cd play %s: result %d", g_logical, 0);
    cd_activity_sync();
    if (g_op_holds > 0 && !g_paused) {
        cdplay_pause();
    }
    return 0;
}

static int
initial_drive(int prefer)
{
    int i;

    if (prefer != 0) {
        return prefer;
    }
    for (i = 0; i < g_ndrives; i++) {
        if (fs_cd_cached_audio(g_letters[i])) {
            return g_letters[i];
        }
    }
    if (g_ndrives > 0) {
        return g_letters[0];
    }
    return 0;
}

static int
ensure_window(void)
{
    UiWindow *w;
    int x, y;

    if (window_live()) {
        w = &ui_get()->windows[g_win];
        copy_text(w->title, UI_TITLE_N, g_title);
        w->draw_popup = draw_pop_list;
        w->pop_dismiss = cd_pop_dismiss;
        w->on_wheel = cd_wheel;
        ui_zoom_cancel();
        ui_window_raise(g_win);
        ui_invalidate_window(w);
        return g_win;
    }
    x = (UI_SCREEN_W - CD_W) / 2 + 16;
    y = (UI_SCREEN_H - CD_H) / 2 + 16;
    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    if (x + CD_W > UI_SCREEN_W) {
        x = UI_SCREEN_W - CD_W;
    }
    if (y + CD_H > UI_SCREEN_H) {
        y = UI_SCREEN_H - CD_H;
    }
    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    g_win = app_window_create(UI_WK_DIALOG, g_title, x, y, CD_W, CD_H);
    if (g_win < 0) {
        return -1;
    }
    w = &ui_get()->windows[g_win];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = CD_W;
    w->min_h = CD_H;
    w->context_tag = HELP_CD;
    w->draw_content = draw_cd;
    w->event_content = cd_event;
    w->capture_key = cd_capture;
    g_focus = g_ndrives > 0 ? 6 : 0;
    w->on_wheel = cd_wheel;
    w->close_query = cd_close;
    w->draw_popup = draw_pop_list;
    w->pop_dismiss = cd_pop_dismiss;
    ui_invalidate_window(w);
    return g_win;
}

static int
pop_count(void)
{
    if (g_pop == POP_DRIVE) {
        return g_ndrives;
    }
    if (g_pop == POP_TRACK) {
        return g_n;
    }
    return 0;
}

/* Opens downward from the button. When the screen ends first, the
 * list shifts up and can hang above the window. It stays under the
 * menu bar. Rows scroll only when the list is taller than that
 * screen space. */
static void
pop_place(const UiWindow *w, int *x, int *y, int *pw, int *ph, int *rows)
{
    CdLay lay;
    int by, n, need, vis, top, limit, i, width;

    cd_layout(w, &lay);
    if (g_pop == POP_TRACK) {
        *x = lay.tpop_x;
        *pw = lay.tpop_w;
        by = lay.tpop_y;
    } else {
        *x = lay.drive_x;
        *pw = lay.drive_w;
        by = lay.drive_y;
        for (i = 0; i < g_ndrives; i++) {
            width = ui_text_width(g_drive_label[i]) + ui_check_glyph_w() + 8;
            if (width > *pw) {
                *pw = width;
            }
        }
        if (*pw > UI_SCREEN_W - UI_SHADOW) {
            *pw = UI_SCREEN_W - UI_SHADOW;
        }
        if (*x + *pw + UI_SHADOW > UI_SCREEN_W) {
            *x = UI_SCREEN_W - *pw - UI_SHADOW;
        }
        if (*x < 0) {
            *x = 0;
        }
    }
    n = pop_count();
    if (n < 1) {
        n = 1;
    }
    top = UI_MENUBAR_H;
    limit = UI_SCREEN_H - top;
    if (by < top) {
        by = top;
    }
    need = n * CD_POP_ROW + 2;
    vis = n;
    if (need > limit) {
        vis = (limit - 2) / CD_POP_ROW;
        if (vis < 1) {
            vis = 1;
        }
        if (vis > n) {
            vis = n;
        }
        need = vis * CD_POP_ROW + 2;
    }
    if (by + need <= UI_SCREEN_H) {
        *y = by;
    } else {
        *y = UI_SCREEN_H - need;
        if (*y < top) {
            *y = top;
        }
    }
    *ph = need;
    *rows = vis;
}

static int
pop_rows_fit(const UiWindow *w)
{
    int x, y, pw, ph, rows;

    pop_place(w, &x, &y, &pw, &ph, &rows);
    return rows;
}

static void
pop_rect(const UiWindow *w, int *x, int *y, int *pw, int *ph)
{
    int rows;

    pop_place(w, x, y, pw, ph, &rows);
}

static void
sync_pop_rect(UiWindow *w)
{
    int x, y, pw, ph;

    if (w == NULL || g_pop == POP_NONE) {
        return;
    }
    pop_rect(w, &x, &y, &pw, &ph);
    w->pop_x = x;
    w->pop_y = y;
    w->pop_w = pw;
    w->pop_h = ph;
}

static void
inval_list(const UiWindow *w)
{
    if (w != NULL && w->pop_w > 0 && w->pop_h > 0) {
        ui_invalidate(w->pop_x, w->pop_y, w->pop_w + UI_SHADOW, w->pop_h + UI_SHADOW);
        return;
    }
    ui_invalidate_window(w);
}

static int
cd_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    int x, y, pw, ph, rows, n, top;

    (void)dx;
    if (g_pop == POP_NONE || dy == 0) {
        return 1;
    }
    pop_place(w, &x, &y, &pw, &ph, &rows);
    if (!ui_in_rect(mx, my, x, y, pw, ph)) {
        return 1;
    }
    n = pop_count();
    if (n <= rows) {
        return 1;
    }
    top = ui_wheel_rows(g_pop_scroll, n, rows, dy, 1);
    if (top != g_pop_scroll) {
        g_pop_scroll = top;
        inval_list(w);
    }
    return 1;
}

/* The window stays CD_H. The list rectangle may extend past it. */
static void
pop_arm(UiWindow *w)
{
    w->pop_open = 1;
    w->draw_popup = draw_pop_list;
    w->pop_dismiss = cd_pop_dismiss;
    sync_pop_rect(w);
    inval_list(w);
    ui_invalidate_window(w);
}

static void
cd_pop_dismiss(UiWindow *w)
{
    int old_h;

    if (w == NULL && window_live()) {
        w = &ui_get()->windows[g_win];
    }
    g_pop = POP_NONE;
    g_pop_hilite = -1;
    g_pop_scroll = 0;
    g_pop_skip = 0;
    if (w == NULL) {
        return;
    }
    old_h = w->pop_h;
    if (w->pop_w > 0 && old_h > 0) {
        ui_invalidate(w->pop_x, w->pop_y, w->pop_w + UI_SHADOW, old_h + UI_SHADOW);
    }
    w->pop_open = 0;
    w->pop_x = 0;
    w->pop_y = 0;
    w->pop_w = 0;
    w->pop_h = 0;
    ui_invalidate_window(w);
}

static void
pop_reveal(const UiWindow *w, int index)
{
    int vis;

    if (index < 0) {
        return;
    }
    vis = pop_rows_fit(w);
    if (index < g_pop_scroll) {
        g_pop_scroll = index;
    }
    if (index >= g_pop_scroll + vis) {
        g_pop_scroll = index - vis + 1;
    }
    if (g_pop_scroll < 0) {
        g_pop_scroll = 0;
    }
}

static int
pop_selected(void)
{
    int i;

    if (g_pop == POP_DRIVE) {
        for (i = 0; i < g_ndrives; i++) {
            if (g_letters[i] == g_letter) {
                return i;
            }
        }
        return -1;
    }
    return g_i;
}

static const char *
pop_text(int i)
{
    if (g_pop == POP_DRIVE) {
        if (i < 0 || i >= g_ndrives) {
            return "";
        }
        return g_drive_label[i];
    }
    if (i < 0 || i >= g_n) {
        return "";
    }
    return g_track_label[i];
}

static int
pop_row_at(const UiWindow *w, int mx, int my)
{
    int x, y, pw, ph;

    pop_rect(w, &x, &y, &pw, &ph);
    return ui_choice_row_at(x, y, pw, CD_POP_ROW, pop_count(), g_pop_scroll,
                            pop_rows_fit(w), mx, my);
}

static void
pop_edge(UiWindow *w, int row)
{
    int vis, n;

    n = pop_count();
    vis = pop_rows_fit(w);
    if (row >= 0 && row == g_pop_scroll && g_pop_scroll > 0) {
        g_pop_scroll--;
    } else if (row >= 0 && vis > 0 && row == g_pop_scroll + vis - 1
               && g_pop_scroll + vis < n) {
        g_pop_scroll++;
    }
}

static int g_blink_row;
static UiWindow *g_blink_win;

static void
pop_blink_paint(int inverted, void *ctx)
{
    (void)ctx;
    g_pop_hilite = inverted ? g_blink_row : -1;
    inval_list(g_blink_win);
}

static void
pop_choose(UiWindow *w, int row)
{
    int letter, rc;

    if (g_pop == POP_DRIVE) {
        if (row < 0 || row >= g_ndrives) {
            cd_pop_dismiss(w);
            return;
        }
        g_blink_row = row;
        g_blink_win = w;
        g_pop_hilite = row;
        ui_choice_blink(pop_blink_paint, NULL);
        letter = g_letters[row];
        cd_pop_dismiss(w);
        ui_frame();
        cd_enter(letter);
        cd_apply_title();
        invalidate_cd();
        return;
    }
    if (row < 0 || row >= g_n) {
        cd_pop_dismiss(w);
        return;
    }
    g_blink_row = row;
    g_blink_win = w;
    g_pop_hilite = row;
    ui_choice_blink(pop_blink_paint, NULL);
    g_i = row;
    g_off = 0;
    cd_pop_dismiss(w);
    ui_frame();
    cd_apply_title();
    rc = cd_play_from(0);
    if (rc > 0) {
        ui_error("This CD cannot be played.");
    }
    invalidate_cd();
}

static void
open_pop(UiWindow *w, int which, int opening_press)
{
    UiState *ui;
    int n, cur;

    if (which == POP_DRIVE) {
        remember_drives();
        n = g_ndrives;
    } else {
        remember_tracks();
        n = g_n;
    }
    if (n < 1) {
        return;
    }
    g_pop = which;
    g_pop_scroll = 0;
    g_pop_skip = opening_press;
    g_down = 0;
    g_over = 0;
    cur = pop_selected();
    g_pop_hilite = cur;
    w->pop_dismiss = cd_pop_dismiss;
    pop_arm(w);
    pop_reveal(w, g_pop_hilite);
    inval_list(w);
    if (opening_press) {
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = g_win;
    }
}

static void
pop_key(UiWindow *w, long k)
{
    int n;

    g_pop_skip = 0;
    n = pop_count();
    if (k == GrKey_Escape || k == 27) {
        cd_pop_dismiss(w);
        return;
    }
    if (ui_choice_navigate(k, n, &g_pop_hilite)) {
        if (n > 0) {
            pop_reveal(w, g_pop_hilite);
            inval_list(w);
        }
        return;
    }
    if ((k == GrKey_Return || k == '\n' || k == '\r') && g_pop_hilite >= 0) {
        pop_choose(w, g_pop_hilite);
    }
}

static int
pop_on_button(const UiWindow *w, int mx, int my)
{
    int hit;

    hit = hit_control(w, mx, my);
    if (g_pop == POP_DRIVE) {
        return hit == 6;
    }
    if (g_pop == POP_TRACK) {
        return hit == 7;
    }
    return 0;
}

static int
pop_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int row, mx, my;

    mx = (int)ev->p2;
    my = (int)ev->p3;
    if (ev->type == GREV_KEY) {
        pop_key(w, (long)ev->p1);
        return 1;
    }
    if (ev->type == GREV_MMOVE) {
        row = pop_row_at(w, mx, my);
        pop_edge(w, row);
        row = pop_row_at(w, mx, my);
        if (row != g_pop_hilite) {
            g_pop_hilite = row;
        }
        inval_list(w);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        row = pop_row_at(w, mx, my);
        g_pop_skip = 0;
        if (row >= 0) {
            g_pop_hilite = row;
        }
        ui = ui_get();
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = g_win;
        inval_list(w);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        row = pop_row_at(w, mx, my);
        row = ui_choice_release(row, g_pop_skip, pop_on_button(w, mx, my));
        g_pop_skip = 0;
        if (row >= 0) {
            pop_choose(w, row);
        } else if (row != UI_CHOICE_KEEP) {
            cd_pop_dismiss(w);
        }
        return 1;
    }
    return 1;
}

static const char *
choice_label(void *ctx, int index)
{
    (void)ctx;
    return pop_text(index);
}

static void
draw_pop_list(UiWindow *w)
{
    int x, y, pw, ph;

    if (pop_count() < 1) return;
    pop_rect(w, &x, &y, &pw, &ph);
    ui_draw_choice_list(x, y, pw, CD_POP_ROW, pop_count(), g_pop_scroll,
                        pop_rows_fit(w), pop_selected(), g_pop_hilite, choice_label,
                        NULL);
}

static void
draw_cd(UiWindow *w)
{
    CdLay lay;
    char clock[24];
    const char *label;
    int cx, cy, cw, ch, tw, gw, gh, mark, clock_x;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    (void)ch;
    cd_layout(w, &lay);
    if (g_pop != POP_DRIVE) {
        draw_cd_popup(lay.drive_x, lay.drive_y, lay.drive_w, UI_BTN_H, drive_caption(),
                      g_down == 6 && g_over, g_ndrives < 1,
                      g_focus == 6 && ui_window_front() == g_win);
    }
    if (g_pop != POP_TRACK) {
        draw_cd_popup(lay.tpop_x, lay.tpop_y, lay.tpop_w, UI_BTN_H, track_caption(),
                      g_down == 7 && g_over, g_n < 1,
                      g_focus == 7 && ui_window_front() == g_win);
    }
    if (g_focus == 3 && transport_ready() && ui_window_front() == g_win) {
        ui_draw_focus_outline(lay.track_x, lay.track_y, lay.track_w, CD_ROW, 3);
    }
    draw_pos_slider(lay.track_x, lay.track_y, lay.track_w, media_ms(),
                    media_total_ms());
    if (g_playing && !g_paused) {
        gw = ui_pause_glyph_w();
        gh = ui_pause_glyph_h();
        mark = 1;
    } else {
        gw = ui_play_glyph_w();
        gh = ui_play_glyph_h();
        mark = 0;
    }
    draw_glyph_button(lay.prev_x, lay.play_y, lay.prev_w, UI_BTN_H, ui_prev_glyph_w(),
                      ui_prev_glyph_h(), g_down == 4 && g_over, 3, !can_step(-1),
                      g_focus == 4 && ui_window_front() == g_win);
    draw_glyph_button(lay.play_x, lay.play_y, lay.play_w, UI_BTN_H, gw, gh,
                      g_down == 1 && g_over, mark, !transport_ready(),
                      g_focus == 1 && ui_window_front() == g_win);
    draw_glyph_button(lay.stop_x, lay.stop_y, lay.stop_w, UI_BTN_H, ui_stop_glyph_w(),
                      ui_stop_glyph_h(), g_down == 2 && g_over, 2, !transport_ready(),
                      g_focus == 2 && ui_window_front() == g_win);
    draw_glyph_button(lay.next_x, lay.play_y, lay.next_w, UI_BTN_H, ui_next_glyph_w(),
                      ui_next_glyph_h(), g_down == 5 && g_over, 4, !can_step(1),
                      g_focus == 5 && ui_window_front() == g_win);
    label = status_label();
    fmt_clock(clock, (int)sizeof(clock), media_ms(), media_total_ms());
    tw = status_text_w(clock);
    clock_x = cx + cw - CD_PAD - tw;
    if (clock_x > lay.label_x + CD_GAP) {
        ui_clip_push(lay.label_x, lay.text_y, clock_x - CD_GAP - 1, lay.text_y + 7);
        ui_text_font(&GrFont_PC6x8, lay.label_x, lay.text_y, label, GrBlack(),
                     GrWhite());
        ui_clip_pop();
    }
    ui_text_font(&GrFont_PC8x8, clock_x, lay.text_y, clock, GrBlack(), GrWhite());
    /* Refresh the hanging rectangle before its clip is pushed. */
    sync_pop_rect(w);
}

static void
press_play(void)
{
    unsigned long frame;
    int rc, playing, paused;

    if (!transport_ready()) {
        return;
    }
    if (g_playing && g_paused) {
        if (g_op_holds > 0) {
            g_op_paused = 1;
            cd_arm();
            invalidate_cd();
            return;
        }
        frame = 0;
        playing = 0;
        paused = 0;
        disc_position(g_letter, &frame, &playing, &paused);
        /* A drive that fell back to the lead-in is stopped. MSCDEX
         * resume only continues a pause, so play from the offset. */
        if (paused && frame_in_track(frame)) {
            rc = disc_resume(g_letter);
            if (rc != 0) {
                ui_error("This CD cannot be played.");
                plat_log("cd resume %s: result %d", g_logical, rc);
            } else {
                g_paused = 0;
                plat_log("cd resume %s", g_logical);
            }
        } else {
            g_hold_ms = 0;
            g_hold_tries = 0;
            rc = cd_play_from(g_off);
            if (rc > 0) {
                ui_error("This CD cannot be played.");
            }
        }
    } else if (g_playing) {
        if (g_op_holds > 0) {
            g_op_paused = 0;
        }
        rc = disc_stop(g_letter);
        if (rc != 0) {
            ui_error("This CD cannot be played.");
            plat_log("cd pause %s: result %d", g_logical, rc);
        } else {
            g_paused = 1;
            plat_log("cd pause %s", g_logical);
        }
    } else {
        rc = cd_play_from(g_off);
        if (rc > 0) {
            ui_error("This CD cannot be played.");
        }
    }
    cd_arm();
    invalidate_cd();
}

static void
press_stop(void)
{
    int rc, rc2;

    if (!transport_ready()) {
        return;
    }
    rc = 0;
    rc2 = 0;
    if (g_letter != 0) {
        rc = disc_stop(g_letter);
        rc2 = disc_stop(g_letter);
    }
    g_playing = 0;
    g_paused = 0;
    cd_activity_sync();
    g_off = 0;
    g_played = 1;
    g_hold_ms = 0;
    g_hold_tries = 0;
    plat_log("cd stop %s", g_logical);
    if (rc != 0 || rc2 != 0) {
        ui_error("This CD cannot be played.");
    }
    invalidate_cd();
}

static void
cd_step(int dir)
{
    int rc;

    if (!can_step(dir)) {
        return;
    }
    g_i += dir;
    g_off = 0;
    cd_apply_title();
    rc = cd_play_from(0);
    if (rc > 0) {
        ui_error("This CD cannot be played.");
    }
    invalidate_cd();
}

static int
cd_capture(UiWindow *w, GrEvent *ev)
{
    if (g_pop != POP_NONE || (ev->p1 == ' ' && g_focus != 0 && g_focus != 3)) {
        return cd_event(w, ev);
    }
    return 0;
}

static void
cd_focus_step(int direction)
{
    int order[7], n;

    n = 0;
    if (g_ndrives > 0) {
        order[n++] = 6;
    }
    if (g_n > 0) {
        order[n++] = 7;
    }
    if (transport_ready()) {
        order[n++] = 3;
        if (can_step(-1)) {
            order[n++] = 4;
        }
        order[n++] = 1;
        order[n++] = 2;
        if (can_step(1)) {
            order[n++] = 5;
        }
    }
    g_focus = ui_focus_next(order, n, g_focus, direction);
}

static int
cd_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int hit, mx, my, step;
    unsigned long ms;

    if (ev->type == GREV_KEY) {
        if (g_pop != POP_NONE) {
            pop_key(w, (long)ev->p1);
            return 1;
        }
        step = ui_tab_direction(ev);
        ms = media_ms();
        if (step != 0) {
            cd_focus_step(step);
        } else if ((ev->p1 == GrKey_Return || ev->p1 == ' ') && g_focus != 3) {
            switch (g_focus) {
            case 1:
                press_play();
                break;
            case 2:
                press_stop();
                break;
            case 4:
                cd_step(-1);
                break;
            case 5:
                cd_step(1);
                break;
            case 6:
                open_pop(w, POP_DRIVE, 0);
                break;
            case 7:
                open_pop(w, POP_TRACK, 0);
                break;
            default:
                return 0;
            }
        } else if (g_focus == 3 && transport_ready()
                   && ui_slider_key(ev->p1, media_total_ms(), 5000, &ms)) {
            cd_play_from(ms * 75ul / 1000ul);
        } else {
            return 0;
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type != GREV_MOUSE && ev->type != GREV_MMOVE) {
        return 0;
    }
    if (g_pop != POP_NONE) {
        return pop_event(w, ev);
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    hit = hit_control(w, mx, my);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        if (hit != 0) {
            g_focus = hit;
        }
        if (hit == 6) {
            open_pop(w, POP_DRIVE, 1);
            return 1;
        }
        if (hit == 7) {
            open_pop(w, POP_TRACK, 1);
            return 1;
        }
        g_down = hit;
        g_over = (hit == 1 || hit == 2 || hit == 4 || hit == 5);
        g_dragging = 0;
        if (hit == 3) {
            g_dragging = 1;
            g_drag_ms = drag_ms(w, mx);
            g_over = 0;
        }
        if (hit != 0) {
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = (int)(w - ui->windows);
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MMOVE && g_down != 0) {
        if (g_down == 3) {
            g_drag_ms = drag_ms(w, mx);
        } else {
            g_over = hit == g_down;
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        if (g_down == 3) {
            g_drag_ms = drag_ms(w, mx);
            g_dragging = 0;
            if (transport_ready()) {
                cd_play_from(g_drag_ms * 75ul / 1000ul);
            }
        } else if (g_down != 0 && hit == g_down) {
            if (g_down == 1) {
                press_play();
            } else if (g_down == 2) {
                press_stop();
            } else if (g_down == 4) {
                cd_step(-1);
            } else if (g_down == 5) {
                cd_step(1);
            }
        }
        g_down = 0;
        g_over = 0;
        g_dragging = 0;
        ui_invalidate_window(w);
        return 1;
    }
    return 1;
}

static int
cd_close(UiWindow *w)
{
    (void)w;
    if (g_logical[0] != '\0') {
        plat_log("cd close %s", g_logical);
    }
    release_disc();
    g_win = -1;
    g_down = 0;
    g_over = 0;
    g_played = 0;
    return 1;
}

static int
frame_in_track(unsigned long frame)
{
    unsigned long end;

    if (g_n <= 0 || g_i < 0 || g_i >= g_n) {
        return 0;
    }
    end = g_tracks[g_i].start_frame + g_tracks[g_i].frames;
    return frame >= g_tracks[g_i].start_frame && frame < end;
}

/* 1 when the reported frame is more than one second before the end.
 * Frame 150 is the lead-in, 00:02:00, not the end of a later track. */
static int
frame_before_end(unsigned long frame)
{
    unsigned long end;

    if (g_n <= 0 || g_i < 0 || g_i >= g_n) {
        return 0;
    }
    end = g_tracks[g_i].start_frame + g_tracks[g_i].frames;
    return frame + 75ul < end;
}

static void
poll_disc(void)
{
    unsigned long frame, ms, bucket, now;
    int playing, paused, rc;

    if (g_letter == 0) {
        return;
    }
    if ((!g_playing && !g_paused) || g_dragging) {
        return;
    }
    frame = 0;
    playing = 0;
    paused = 0;
    disc_position(g_letter, &frame, &playing, &paused);
    if (g_playing && !g_paused && !playing && !paused) {
        /* The folder open stops the disc and the Q channel sits on
         * the lead-in. Resume cannot start it: the drive is stopped,
         * not paused. Play this track again from the saved offset.
         * A frame within one second of the end still advances. */
        /* g_off is the last real position. Near the end of the
         * track, a lead-in report is the song finishing. */
        if (frame_before_end(frame) && g_off + 75ul < g_tracks[g_i].frames) {
            now = plat_msec();
            if (g_hold_ms == 0) {
                g_hold_ms = now;
                plat_log("cd hold %s frame %lu", g_logical, frame);
            }
            if (g_hold_tries < 2 && now - g_hold_ms >= (unsigned long)CD_HOLD_WAIT) {
                g_hold_tries++;
                g_hold_ms = now;
                plat_log("cd hold %s resume off %lu", g_logical, g_off);
                rc = cd_play_from(g_off);
                if (rc > 0) {
                    ui_error("This CD cannot be played.");
                }
                invalidate_cd();
                return;
            }
            if (g_hold_tries >= 2 && now - g_hold_ms >= (unsigned long)CD_HOLD_WAIT) {
                g_playing = 0;
                g_paused = 0;
                g_hold_ms = 0;
                g_hold_tries = 0;
                plat_log("cd hold %s stopped", g_logical);
                cd_activity_sync();
                invalidate_cd();
                return;
            }
            disc_keep(g_letter);
            return;
        }
        g_hold_ms = 0;
        g_hold_tries = 0;
        plat_log("cd end %s frame %lu", g_logical, frame);
        if (g_n > 0 && g_i >= 0 && g_i + 1 < g_n) {
            g_playing = 0;
            g_paused = 0;
            g_played = 1;
            g_i++;
            g_off = 0;
            cd_apply_title();
            rc = cd_play_from(0);
            if (rc > 0) {
                ui_error("This CD cannot be played.");
            }
            invalidate_cd();
            return;
        }
        g_off = 0;
        g_playing = 0;
        g_paused = 0;
        g_played = 1;
        plat_log("cd stop %s", g_logical);
        cd_activity_sync();
        invalidate_cd();
        return;
    }
    if (g_n > 0 && g_i >= 0 && g_i < g_n && frame >= g_tracks[g_i].start_frame) {
        g_off = frame - g_tracks[g_i].start_frame;
        if (g_off > g_tracks[g_i].frames) {
            g_off = g_tracks[g_i].frames;
        }
    }
    if (playing) {
        g_hold_ms = 0;
        g_hold_tries = 0;
    }
    ms = g_off * 1000ul / 75ul;
    bucket = ms / (unsigned long)CD_CLOCK_MS;
    if (bucket != g_paint_bucket) {
        g_paint_bucket = bucket;
        invalidate_cd();
    }
}

static int
front_cd_letter(void)
{
    FolderView *m;
    int letter;

    m = app_selection_front_folder();
    if (m != NULL && m->path != NULL) {
        letter = fs_volume_of(m->path);
        if (letter != 0 && plat_drive_kind(letter) == PLAT_DRIVE_CDROM) {
            return letter;
        }
    }
    return 0;
}

static int
bind_player(int idx)
{
    if (idx < 0) {
        return -1;
    }
    if (app_module_bind_window(idx) == 0) {
        return idx;
    }
    release_disc();
    g_win = -1;
    ui_get()->windows[idx].close_query = NULL;
    ui_window_destroy(idx);
    return -1;
}

static int
show_bound(int prefer)
{
    int idx;

    if (window_live()) {
        idx = ensure_window();
        return bind_player(idx);
    }
    remember_drives();
    cd_enter(initial_drive(prefer));
    idx = ensure_window();
    if (idx < 0) {
        release_disc();
        plat_log("cd open %s: result %d", g_logical, -1);
        return -1;
    }
    idx = bind_player(idx);
    if (idx < 0) {
        plat_log("cd open %s: result %d", g_logical, -1);
        return -1;
    }
    plat_log("cd open %s: result %d", g_logical, idx);
    invalidate_cd();
    return idx;
}

static int
open_track_bound(int letter, int number)
{
    int i, idx, rc;

    remember_drives();
    cd_enter(letter);
    for (i = 0; i < g_n; i++) {
        if (g_tracks[i].number == number) {
            g_i = i;
            break;
        }
    }
    cd_apply_title();
    idx = ensure_window();
    if (idx < 0) {
        release_disc();
        plat_log("cd open %s: result %d", g_logical, -1);
        return -1;
    }
    idx = bind_player(idx);
    if (idx < 0) {
        plat_log("cd open %s: result %d", g_logical, -1);
        return -1;
    }
    if (i >= g_n || g_n < 1) {
        plat_beep();
        plat_log("cd open %s: result %d", g_logical, idx);
        invalidate_cd();
        return idx;
    }
    g_off = 0;
    rc = cd_play_from(0);
    if (rc > 0) {
        ui_error("This CD cannot be played.");
    }
    plat_log("cd open %s: result %d", g_logical, idx);
    invalidate_cd();
    return idx;
}

#ifndef FINDER_APP_DXE
int
cdplay_open_track(int letter, int number)
{
    int entered, idx;

    entered = app_module_enter_linked("CDPLAYER.APP", "CD-Player");
    if (entered < 0) {
        return -1;
    }
    idx = open_track_bound(letter, number);
    app_module_leave_linked(entered);
    return idx;
}
#endif

int
cdplay_drive(void)
{
    if (g_letter == 0 || !g_playing || g_paused) {
        return 0;
    }
    return g_letter;
}

int
cdplay_front_is(void)
{
    return window_live() && ui_get()->active_win == g_win;
}

int
cdplay_is_playing(void)
{
    return g_playing && !g_paused;
}

int
cdplay_can_play(void)
{
    return transport_ready();
}

int
cdplay_can_prev(void)
{
    return can_step(-1);
}

int
cdplay_can_next(void)
{
    return can_step(1);
}

void
cdplay_press_play(void)
{
    if (!window_live()) {
        return;
    }
    press_play();
}

void
cdplay_press_stop(void)
{
    if (!window_live()) {
        return;
    }
    press_stop();
}

void
cdplay_press_prev(void)
{
    if (!window_live()) {
        return;
    }
    cd_step(-1);
}

void
cdplay_press_next(void)
{
    if (!window_live()) {
        return;
    }
    cd_step(1);
}

int
cdplay_drive_count(void)
{
    return g_ndrives;
}

void
cdplay_refresh_drives(void)
{
    remember_drives();
}

const char *
cdplay_drive_label(int index)
{
    if (index < 0 || index >= g_ndrives) {
        return "";
    }
    return g_drive_label[index];
}

int
cdplay_drive_selected(void)
{
    int i;

    if (g_letter == 0) {
        return -1;
    }
    for (i = 0; i < g_ndrives; i++) {
        if (g_letters[i] == g_letter) {
            return i;
        }
    }
    return -1;
}

int
cdplay_track_count(void)
{
    return g_n;
}

const char *
cdplay_track_label(int index)
{
    if (index < 0 || index >= g_n) {
        return "";
    }
    return g_track_label[index];
}

int
cdplay_track_selected(void)
{
    if (g_n < 1 || g_i < 0 || g_i >= g_n) {
        return -1;
    }
    return g_i;
}

void
cdplay_choose_drive(int index)
{
    if (!window_live()) {
        return;
    }
    remember_drives();
    if (index < 0 || index >= g_ndrives) {
        return;
    }
    cd_enter(g_letters[index]);
    cd_apply_title();
    invalidate_cd();
}

void
cdplay_choose_track(int index)
{
    int rc;

    if (!window_live()) {
        return;
    }
    if (index < 0 || index >= g_n) {
        return;
    }
    cd_pop_dismiss(NULL);
    g_i = index;
    g_off = 0;
    cd_apply_title();
    rc = cd_play_from(0);
    if (rc > 0) {
        ui_error("This CD cannot be played.");
    }
    invalidate_cd();
}

void
cdplay_show_info(void)
{
    if (!window_live() || g_letter == 0 || g_n < 1 || g_i < 0 || g_i >= g_n) {
        plat_beep();
        return;
    }
    app_info_show(g_logical);
}

static void
cdplay_pause(void)
{
    int rc;

    if (!g_playing || g_paused) {
        return;
    }
    rc = 0;
    if (g_letter != 0) {
        rc = disc_stop(g_letter);
    }
    if (rc != 0) {
        plat_log("cd pause %s: result %d", g_logical, rc);
        return;
    }
    g_paused = 1;
    cd_arm();
    plat_log("cd pause %s", g_logical);
    invalidate_cd();
}

static void
cdplay_resume(void)
{
    int rc;

    if (!g_paused || g_op_holds > 0) {
        return;
    }
    rc = 0;
    if (g_letter != 0) {
        rc = disc_resume(g_letter);
    }
    if (rc != 0) {
        plat_log("cd resume %s: result %d", g_logical, rc);
        return;
    }
    g_paused = 0;
    cd_arm();
    plat_log("cd resume %s", g_logical);
    invalidate_cd();
}

void
cdplay_shutdown(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].draw_content != draw_cd) {
            continue;
        }
        plat_log("cd shutdown");
        ui->windows[i].close_query = NULL;
        release_disc();
        g_win = -1;
        g_down = 0;
        g_over = 0;
        g_played = 0;
        ui_window_destroy(i);
    }
#ifndef FINDER_APP_DXE
    app_module_collect();
#endif
}

static int32_t
cd_app_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    if (host == NULL || state == NULL || host->size < sizeof(*host)
        || host->disc_tracks == NULL || host->disc_play == NULL
        || host->disc_stop == NULL || host->disc_resume == NULL
        || host->disc_position == NULL || host->disc_keep_playing == NULL) {
        return DF_APP_ERROR;
    }
    *state = NULL;
    g_host = host;
    g_app = app;
    APP_ALLOC_BIND(app);
    return DF_APP_OK;
}

static int32_t
cd_app_open(void *state, const DfAppOpenRequest *request)
{
    (void)state;
    (void)request;
    return show_bound(front_cd_letter()) >= 0 ? DF_APP_OK : DF_APP_ERROR;
}

static void
cd_app_loop(void *state, const DfAppWorkEvent *work)
{
    (void)state;
    if (work == NULL || work->token != CD_PLAY_TOKEN) {
        return;
    }
    /* A disc keeps playing when this window is not front. */
    poll_disc();
    cd_arm();
}

static void
cd_app_closed(void *state, DfAppWindow window, uint32_t reason)
{
    (void)state;
    (void)window;
    (void)reason;
}

static void
cd_app_shutdown(void *state)
{
    (void)state;
    release_disc();
    g_win = -1;
    g_host = NULL;
    g_app = 0;
    APP_ALLOC_BIND(0);
}

#ifdef FINDER_APP_DXE
const CdProviderV1 finder_cd_v1 = {
    {sizeof(CdProviderV1), DF_APP_ABI_MAJOR, DF_APP_ABI_MINOR, cd_app_init, cd_app_open,
     NULL, NULL, cd_app_loop, NULL, cd_app_closed, cd_app_shutdown},
    .open_track = open_track_bound,
    .drive = cdplay_drive,
    .shutdown = cdplay_shutdown,
    .front_is = cdplay_front_is,
    .is_playing = cdplay_is_playing,
    .can_play = cdplay_can_play,
    .can_prev = cdplay_can_prev,
    .can_next = cdplay_can_next,
    .press_play = cdplay_press_play,
    .press_stop = cdplay_press_stop,
    .press_prev = cdplay_press_prev,
    .press_next = cdplay_press_next,
    .drive_count = cdplay_drive_count,
    .refresh_drives = cdplay_refresh_drives,
    .drive_label = cdplay_drive_label,
    .drive_selected = cdplay_drive_selected,
    .track_count = cdplay_track_count,
    .track_label = cdplay_track_label,
    .track_selected = cdplay_track_selected,
    .choose_drive = cdplay_choose_drive,
    .choose_track = cdplay_choose_track,
    .show_info = cdplay_show_info,
};
#else
const DfAppApiV1 cd_app_v1 = {sizeof(DfAppApiV1),
                              DF_APP_ABI_MAJOR,
                              DF_APP_ABI_MINOR,
                              cd_app_init,
                              cd_app_open,
                              NULL,
                              NULL,
                              cd_app_loop,
                              NULL,
                              cd_app_closed,
                              cd_app_shutdown};
#endif
