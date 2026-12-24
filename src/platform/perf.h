#ifndef FINDER_PERF_H
#define FINDER_PERF_H

/* Opt-in task timings. Every call returns immediately while the meter
 * is off and does not read the clock. Peaks last until the next
 * perf_set. The meter is not stored in FINDER.INI. */

#define PERF_PAINT     0
#define PERF_BLIT      1
#define PERF_PICTURE   2
#define PERF_PLAYERS   3
#define PERF_DISPATCH  4
/* One event-loop pass, without screen drawing or an input wait. */
#define PERF_LOOP      5
#define PERF_FRAME_N   6

/* Sticky tasks. The last sample stays until the next one of that kind. */
#define PERF_TASK_READ    0
#define PERF_TASK_DECODE  1
#define PERF_TASK_MAP     2
#define PERF_TASK_LIST    3
#define PERF_TASK_FILE    4
#define PERF_TASK_SEARCH  5
#define PERF_TASK_N       6

#define PERF_ROW 72

/* Cumulative main-loop phases for --log, independent of the F11 meter.
 * A poll starts with work already due. A wait starts before its deadline. */
enum {
    PASS_SETUP,
    PASS_POLL,
    PASS_WAIT,
    PASS_INPUT,
    PASS_WORK,
    PASS_IDLE,
    PASS_FRAME,
    PASS_CLOCK,
    PASS_COUNT
};
typedef struct {
    unsigned long ms[PASS_COUNT];
    unsigned long polls, waits;
} PerfPassTotals;

void perf_pass_record(int phase, unsigned long start, unsigned long end);
void perf_pass_totals(PerfPassTotals *out);

void perf_set(int on);
int perf_on(void);
/* 1 for --perf. On DOS, /perf does the same. */
int perf_switch(const char *arg);

/* Sum a span into a frame slot. Nested begins of the same slot time
 * the outer span only. Turning the meter off drops an open span. */
void perf_begin(int slot);
void perf_end(int slot);
/* Add a known millisecond count. Tests use this instead of sleeping. */
void perf_add(int slot, unsigned long ms);
/* Zero this slot's current total. The peak stays. */
void perf_clear(int slot);

/* Zero paint, copy, picture, and the picture clip before a frame.
 * Dispatch and player totals stay. */
void perf_prepare_paint(void);
/* Zero paint, copy, picture, players, and dispatch. The loop pass
 * stays until the next one. Peaks and sticky tasks stay. */
void perf_frame_reset(void);

/* Time one event-loop pass. Screen drawing and input waits call
 * pause and resume so they stay out of the sample. A nested pass
 * suspends the outer one and records its own sample. Turning the
 * meter off drops an open pass. */
void perf_loop_begin(void);
void perf_loop_end(void);
void perf_loop_pause(void);
void perf_loop_resume(void);

/* Largest picture region walked during this frame. view_w and view_h
 * are the scaled picture, used as the percent denominator. */
void perf_picture_clip(int w, int h, int view_w, int view_h);

/* Record a finished task. label is copied and may be NULL. */
void perf_task(int kind, unsigned long ms, unsigned long extra, const char *label);

typedef struct PerfSample {
    unsigned long last;
    unsigned long peak;
} PerfSample;

typedef struct PerfTaskSample {
    unsigned long last;
    unsigned long peak;
    unsigned long extra;
    int seen;
    char label[16];
} PerfTaskSample;

typedef struct PerfSnap {
    int on;
    PerfSample frame[PERF_FRAME_N];
    int clip_w, clip_h, view_w, view_h;
    PerfTaskSample task[PERF_TASK_N];
} PerfSnap;

void perf_snap(PerfSnap *out);

/* Text rows for the screen panel. Returns the number of rows.
 * Zero while the meter is off. */
int perf_format(char rows[][PERF_ROW], int max_rows);

#endif
