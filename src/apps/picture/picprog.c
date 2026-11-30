#include <string.h>
#include "apps/picture/picprog.h"

/* Read 10, decode 50, prepare 10, map 30. The sum is PIC_LOAD_SCALE. */
static const unsigned long g_weight[PIC_PHASE_N] = {
    1000ul, 5000ul, 1000ul, 3000ul
};

static int g_active;
static int g_cancelable;
static int g_cancelled;
static unsigned long g_start;
static unsigned long g_last_paint;
static unsigned long g_done;
static PicLoadSnap g_snap;
static PicLoadClock g_clock;
static PicLoadPaint g_paint;
static void *g_ctx;

static void
copy_cap(char *dst, int n, const char *src)
{
    int i;

    if (n < 1) {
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

static void
set_title(const char *name)
{
    const char *prefix;
    const char *n;
    int i, k;

    prefix = "Opening ";
    n = (name != NULL && name[0] != '\0') ? name : "picture";
    k = 0;
    for (i = 0; prefix[i] != '\0' && k < (int)sizeof(g_snap.title) - 1; i++) {
        g_snap.title[k++] = prefix[i];
    }
    for (i = 0; n[i] != '\0' && k < (int)sizeof(g_snap.title) - 1; i++) {
        g_snap.title[k++] = n[i];
    }
    g_snap.title[k] = '\0';
}

static unsigned long
phase_done(int phase, unsigned long done, unsigned long total)
{
    unsigned long base, frac;
    int i;

    base = 0;
    if (phase < 0) {
        phase = 0;
    }
    if (phase >= PIC_PHASE_N) {
        phase = PIC_PHASE_N - 1;
    }
    for (i = 0; i < phase; i++) {
        base += g_weight[i];
    }
    frac = 0;
    if (total > 0) {
        if (done > total) {
            done = total;
        }
        frac = (unsigned long)(((unsigned long long)g_weight[phase]
                                * (unsigned long long)done)
                               / (unsigned long long)total);
    }
    return base + frac;
}

void
pic_load_set_hooks(PicLoadClock clock, PicLoadPaint paint, void *ctx)
{
    g_clock = clock;
    g_paint = paint;
    g_ctx = ctx;
}

void
pic_load_begin(const char *name, unsigned long now_ms)
{
    memset(&g_snap, 0, sizeof(g_snap));
    g_snap.total = PIC_LOAD_SCALE;
    set_title(name);
    g_start = now_ms;
    g_last_paint = now_ms;
    g_done = 0;
    g_cancelable = 0;
    g_cancelled = 0;
    g_active = 1;
}

void
pic_load_end(void)
{
    g_active = 0;
    g_cancelable = 0;
    g_cancelled = 0;
    g_snap.show = 0;
    g_snap.cancelable = 0;
}

void
pic_load_set_cancelable(int on)
{
    int next;

    if (!g_active) {
        return;
    }
    next = on ? 1 : 0;
    if (g_cancelable == next) {
        return;
    }
    g_cancelable = next;
    g_snap.cancelable = next;
    /* The dialog is about to close. Do not flash the button off. */
    if (g_cancelled || !g_snap.show || g_paint == NULL) {
        return;
    }
    g_paint(&g_snap, 1, g_ctx);
}

void
pic_load_cancel(void)
{
    if (!g_active || !g_cancelable || g_cancelled) {
        return;
    }
    g_cancelled = 1;
}

int
pic_load_cancelled(void)
{
    return g_active && g_cancelled;
}

const PicLoadSnap *
pic_load_snap(void)
{
    return &g_snap;
}

int
pic_load_visible(void)
{
    return g_active && g_snap.show;
}

int
pic_load_note(int phase, const char *stage, unsigned long done,
              unsigned long total, unsigned long now_ms)
{
    unsigned long elapsed, next;
    int stage_changed, paint;

    if (!g_active) {
        return 0;
    }
    if (stage != NULL && strcmp(g_snap.stage, stage) != 0) {
        copy_cap(g_snap.stage, (int)sizeof(g_snap.stage), stage);
        stage_changed = 1;
    } else {
        stage_changed = 0;
    }
    next = phase_done(phase, done, total);
    if (next > g_done) {
        g_done = next;
    }
    g_snap.done = g_done;
    g_snap.total = PIC_LOAD_SCALE;
    if (now_ms < g_start) {
        elapsed = 0;
    } else {
        elapsed = now_ms - g_start;
    }
    if (elapsed < PIC_LOAD_SHOW_MS) {
        return 0;
    }
    paint = 0;
    if (!g_snap.show) {
        g_snap.show = 1;
        paint = 1;
    }
    if (stage_changed) {
        paint = 1;
    }
    if (g_last_paint > now_ms
        || now_ms - g_last_paint >= PIC_LOAD_PAINT_MS) {
        paint = 1;
    }
    if (paint) {
        g_last_paint = now_ms;
    }
    return paint;
}

int
pic_load_codec_note(int phase, const char *stage, unsigned long done,
                    unsigned long total)
{
    int redraw;

    if (!g_active) {
        return 0;
    }
    if (g_cancelled) {
        return 1;
    }
    if (g_clock == NULL) {
        return 0;
    }
    redraw = pic_load_note(phase, stage, done, total, g_clock());
    if (g_snap.show && g_paint != NULL && (redraw || g_cancelable)) {
        g_paint(&g_snap, redraw, g_ctx);
    }
    return g_cancelled;
}
