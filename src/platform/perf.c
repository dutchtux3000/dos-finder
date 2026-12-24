#include <stdio.h>
#include <string.h>
#include "platform/perf.h"
#include "platform/plat.h"

#define PERF_LOOP_STACK 4

static PerfPassTotals pass_totals;

void
perf_pass_record(int phase, unsigned long start, unsigned long end)
{
    unsigned long elapsed = end - start;

    /* Some DOS clocks briefly step backwards. */
    if (phase < 0 || phase >= PASS_COUNT || elapsed > 0x7ffffffful) return;
    pass_totals.ms[phase] += elapsed;
    if (phase == PASS_POLL) {
        pass_totals.polls++;
    } else if (phase == PASS_WAIT) {
        pass_totals.waits++;
    }
}

void
perf_pass_totals(PerfPassTotals *out)
{
    *out = pass_totals;
}

static int g_on;
static int g_depth[PERF_FRAME_N];
static unsigned long g_stamp[PERF_FRAME_N];
static unsigned long g_last[PERF_FRAME_N];
static unsigned long g_peak[PERF_FRAME_N];
static int g_clip_w, g_clip_h, g_view_w, g_view_h;
static PerfTaskSample g_task[PERF_TASK_N];
static int g_loop_sp;
static int g_loop_over;
static int g_loop_pause[PERF_LOOP_STACK];
static unsigned long g_loop_stamp[PERF_LOOP_STACK];
static unsigned long g_loop_acc[PERF_LOOP_STACK];

static int
frame_slot(int slot)
{
    return slot >= 0 && slot < PERF_FRAME_N;
}

static void
copy_label(char *dst, int n, const char *src)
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
clear_frames(void)
{
    int i;

    for (i = 0; i < PERF_FRAME_N; i++) {
        g_depth[i] = 0;
        g_stamp[i] = 0;
        g_last[i] = 0;
        g_peak[i] = 0;
    }
    g_clip_w = g_clip_h = g_view_w = g_view_h = 0;
}

static void
clear_tasks(void)
{
    int i;

    for (i = 0; i < PERF_TASK_N; i++) {
        g_task[i].last = 0;
        g_task[i].peak = 0;
        g_task[i].extra = 0;
        g_task[i].seen = 0;
        g_task[i].label[0] = '\0';
    }
}

void
perf_set(int on)
{
    int next;

    next = on ? 1 : 0;
    if (next == g_on) {
        return;
    }
    g_on = next;
    g_loop_sp = 0;
    g_loop_over = 0;
    clear_frames();
    clear_tasks();
}

int
perf_on(void)
{
    return g_on;
}

int
perf_switch(const char *arg)
{
    if (arg == NULL) {
        return 0;
    }
    if (plat_pathcasecmp(arg, "--perf") == 0) {
        return 1;
    }
#ifdef __DJGPP__
    if (plat_pathcasecmp(arg, "/perf") == 0) {
        return 1;
    }
#endif
    return 0;
}

void
perf_clear(int slot)
{
    if (!g_on || !frame_slot(slot) || g_depth[slot] != 0) {
        return;
    }
    g_last[slot] = 0;
}

void
perf_add(int slot, unsigned long ms)
{
    if (!g_on || !frame_slot(slot)) {
        return;
    }
    g_last[slot] += ms;
    if (g_last[slot] > g_peak[slot]) {
        g_peak[slot] = g_last[slot];
    }
}

void
perf_begin(int slot)
{
    if (!g_on || !frame_slot(slot)) {
        return;
    }
    if (g_depth[slot] == 0) {
        g_stamp[slot] = plat_msec();
    }
    g_depth[slot]++;
}

void
perf_end(int slot)
{
    unsigned long ms;

    if (!g_on || !frame_slot(slot) || g_depth[slot] <= 0) {
        return;
    }
    g_depth[slot]--;
    if (g_depth[slot] > 0) {
        return;
    }
    ms = plat_msec() - g_stamp[slot];
    perf_add(slot, ms);
}

void
perf_prepare_paint(void)
{
    if (!g_on) {
        return;
    }
    g_last[PERF_PAINT] = 0;
    g_last[PERF_BLIT] = 0;
    g_last[PERF_PICTURE] = 0;
    g_clip_w = 0;
    g_clip_h = 0;
    g_view_w = 0;
    g_view_h = 0;
}

void
perf_frame_reset(void)
{
    int i;

    if (!g_on) {
        return;
    }
    for (i = 0; i < PERF_FRAME_N; i++) {
        if (i == PERF_LOOP) {
            continue;
        }
        if (g_depth[i] == 0) {
            g_last[i] = 0;
        }
    }
    g_clip_w = 0;
    g_clip_h = 0;
    g_view_w = 0;
    g_view_h = 0;
}

static void
loop_catch(int level)
{
    if (g_loop_pause[level] == 0) {
        g_loop_acc[level] += plat_msec() - g_loop_stamp[level];
    }
}

void
perf_loop_begin(void)
{
    int level;

    if (!g_on) {
        return;
    }
    if (g_loop_sp >= PERF_LOOP_STACK) {
        g_loop_over++;
        return;
    }
    if (g_loop_sp > 0) {
        loop_catch(g_loop_sp - 1);
    }
    level = g_loop_sp;
    g_loop_pause[level] = 0;
    g_loop_acc[level] = 0;
    g_loop_stamp[level] = plat_msec();
    g_loop_sp++;
}

void
perf_loop_end(void)
{
    int level;
    unsigned long ms;

    if (!g_on) {
        return;
    }
    if (g_loop_over > 0) {
        g_loop_over--;
        return;
    }
    if (g_loop_sp <= 0) {
        return;
    }
    level = g_loop_sp - 1;
    loop_catch(level);
    ms = g_loop_acc[level];
    g_loop_sp--;
    g_last[PERF_LOOP] = ms;
    if (ms > g_peak[PERF_LOOP]) {
        g_peak[PERF_LOOP] = ms;
    }
    if (g_loop_sp > 0 && g_loop_pause[g_loop_sp - 1] == 0) {
        g_loop_stamp[g_loop_sp - 1] = plat_msec();
    }
}

void
perf_loop_pause(void)
{
    int level;

    if (!g_on || g_loop_sp <= 0 || g_loop_over > 0) {
        return;
    }
    level = g_loop_sp - 1;
    if (g_loop_pause[level] == 0) {
        g_loop_acc[level] += plat_msec() - g_loop_stamp[level];
    }
    g_loop_pause[level]++;
}

void
perf_loop_resume(void)
{
    int level;

    if (!g_on || g_loop_sp <= 0 || g_loop_over > 0) {
        return;
    }
    level = g_loop_sp - 1;
    if (g_loop_pause[level] <= 0) {
        return;
    }
    g_loop_pause[level]--;
    if (g_loop_pause[level] == 0) {
        g_loop_stamp[level] = plat_msec();
    }
}

void
perf_picture_clip(int w, int h, int view_w, int view_h)
{
    unsigned long area, prev;

    if (!g_on || w < 1 || h < 1) {
        return;
    }
    if (view_w < 0) {
        view_w = 0;
    }
    if (view_h < 0) {
        view_h = 0;
    }
    area = (unsigned long)w * (unsigned long)h;
    prev = (unsigned long)g_clip_w * (unsigned long)g_clip_h;
    if (area < prev) {
        return;
    }
    g_clip_w = w;
    g_clip_h = h;
    g_view_w = view_w;
    g_view_h = view_h;
}

void
perf_task(int kind, unsigned long ms, unsigned long extra, const char *label)
{
    PerfTaskSample *t;

    if (!g_on || kind < 0 || kind >= PERF_TASK_N) {
        return;
    }
    t = &g_task[kind];
    t->last = ms;
    if (ms > t->peak) {
        t->peak = ms;
    }
    t->extra = extra;
    t->seen = 1;
    copy_label(t->label, (int)sizeof(t->label), label);
}

void
perf_snap(PerfSnap *out)
{
    int i;

    if (out == NULL) {
        return;
    }
    out->on = g_on;
    for (i = 0; i < PERF_FRAME_N; i++) {
        out->frame[i].last = g_last[i];
        out->frame[i].peak = g_peak[i];
    }
    out->clip_w = g_clip_w;
    out->clip_h = g_clip_h;
    out->view_w = g_view_w;
    out->view_h = g_view_h;
    for (i = 0; i < PERF_TASK_N; i++) {
        out->task[i] = g_task[i];
    }
}

static unsigned long
percent_of(unsigned long part, unsigned long whole)
{
    unsigned long pct;

    if (whole == 0 || part == 0) {
        return 0;
    }
    if (part >= whole) {
        return 100;
    }
    pct = (part / whole) * 100ul;
    pct += (part % whole) * 100ul / whole;
    if (pct > 100ul) {
        pct = 100ul;
    }
    return pct;
}

static int
add_row(char rows[][PERF_ROW], int n, int max, const char *text)
{
    if (text == NULL || text[0] == '\0' || n >= max) {
        return n;
    }
    copy_label(rows[n], PERF_ROW, text);
    return n + 1;
}

static void
title_verb(char *dst, int n, const char *label)
{
    copy_label(dst, n, label);
    if (dst[0] >= 'a' && dst[0] <= 'z') {
        dst[0] = (char)(dst[0] - 'a' + 'A');
    }
    if (dst[0] == '\0') {
        copy_label(dst, n, "File");
    }
}

int
perf_format(char rows[][PERF_ROW], int max_rows)
{
    char line[PERF_ROW];
    char verb[16];
    unsigned long paint, pic, other, pct, area, view;
    int n;

    if (!g_on || rows == NULL || max_rows < 1) {
        return 0;
    }
    paint = g_last[PERF_PAINT];
    pic = g_last[PERF_PICTURE];
    other = paint > pic ? paint - pic : 0;
    n = 0;
    if (g_clip_w > 0 && g_clip_h > 0) {
        area = (unsigned long)g_clip_w * (unsigned long)g_clip_h;
        view = (unsigned long)g_view_w * (unsigned long)g_view_h;
        pct = percent_of(area, view);
        snprintf(line, sizeof(line), "Paint %lu copy %lu pic %lu %dx%d %lu%% other %lu",
                 paint, g_last[PERF_BLIT], pic, g_clip_w, g_clip_h, pct, other);
    } else {
        snprintf(line, sizeof(line), "Paint %lu copy %lu pic %lu other %lu", paint,
                 g_last[PERF_BLIT], pic, other);
    }
    n = add_row(rows, n, max_rows, line);
    snprintf(line, sizeof(line), "Players %lu dispatch %lu peak paint %lu pic %lu",
             g_last[PERF_PLAYERS], g_last[PERF_DISPATCH], g_peak[PERF_PAINT],
             g_peak[PERF_PICTURE]);
    n = add_row(rows, n, max_rows, line);
    snprintf(line, sizeof(line), "Loop %lu peak %lu", g_last[PERF_LOOP],
             g_peak[PERF_LOOP]);
    n = add_row(rows, n, max_rows, line);
    if (g_task[PERF_TASK_READ].seen || g_task[PERF_TASK_DECODE].seen
        || g_task[PERF_TASK_MAP].seen) {
        snprintf(line, sizeof(line), "Pic read %lu decode %lu map %lu",
                 g_task[PERF_TASK_READ].last, g_task[PERF_TASK_DECODE].last,
                 g_task[PERF_TASK_MAP].last);
        n = add_row(rows, n, max_rows, line);
    }
    if (g_task[PERF_TASK_LIST].seen) {
        snprintf(line, sizeof(line), "List %lu ms %lu %s peak %lu",
                 g_task[PERF_TASK_LIST].last, g_task[PERF_TASK_LIST].extra,
                 g_task[PERF_TASK_LIST].label[0] != '\0' ? g_task[PERF_TASK_LIST].label
                                                         : "folder",
                 g_task[PERF_TASK_LIST].peak);
        n = add_row(rows, n, max_rows, line);
    }
    if (g_task[PERF_TASK_FILE].seen) {
        title_verb(verb, (int)sizeof(verb), g_task[PERF_TASK_FILE].label);
        snprintf(line, sizeof(line), "%s %lu ms %luB peak %lu", verb,
                 g_task[PERF_TASK_FILE].last, g_task[PERF_TASK_FILE].extra,
                 g_task[PERF_TASK_FILE].peak);
        n = add_row(rows, n, max_rows, line);
    }
    if (g_task[PERF_TASK_SEARCH].seen) {
        snprintf(line, sizeof(line), "Search %lu ms %lu files peak %lu",
                 g_task[PERF_TASK_SEARCH].last, g_task[PERF_TASK_SEARCH].extra,
                 g_task[PERF_TASK_SEARCH].peak);
        n = add_row(rows, n, max_rows, line);
    }
    return n;
}
