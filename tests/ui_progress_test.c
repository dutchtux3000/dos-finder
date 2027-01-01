#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "platform/plat_input.h"
#include "ui/finderui.h"

#undef UI_SCREEN_W
#undef UI_SCREEN_H
#define UI_SCREEN_W 640
#define UI_SCREEN_H 480
#undef GrBlack
#undef GrWhite
#define GrBlack() 0
#define GrWhite() 1

/* Distinguish the DOS non-yielding poll from normal MGRX idle reads. */
static int polls, idle_reads, queued;

static void
poll_input(GrEvent *ev)
{
    polls++;
    memset(ev, 0, sizeof(*ev));
    ev->type = GREV_NULL;
    if (queued) {
        ev->type = GREV_KEY;
        queued--;
        ev->p1 = queued ? 'x' : 27;
    }
}

int
GrEventCheck(void)
{
    idle_reads++;
    return queued != 0;
}

void
GrEventRead(GrEvent *ev)
{
    idle_reads++;
    poll_input(ev);
}

#undef plat_event_poll
#define plat_event_poll poll_input
#include "../src/ui/ui_progress.c"

void
ui_idle_tick(void)
{
}

void
ui_clock_refresh(void)
{
}

int
ui_filter_event(GrEvent *ev)
{
    (void)ev;
    return 0;
}

int
ui_perf_key(const GrEvent *ev)
{
    (void)ev;
    return 0;
}

int
ui_mem_key(const GrEvent *ev)
{
    (void)ev;
    return 0;
}

int
ui_wheel_dispatch(GrEvent *ev)
{
    (void)ev;
    return 0;
}

void
ui_pointer_position(int mx, int my)
{
    (void)mx;
    (void)my;
}

int
ui_in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static UiState state;
static unsigned char pixels[480][640];
static int headlines, details, invalidations;
static int headline_x;
static int detail_x[4], detail_y[4];
UiState *
ui_get(void)
{
    return &state;
}
void
GrPlot(int x, int y, GrColor color)
{
    assert(x >= 0 && x < 640 && y >= 0 && y < 480);
    pixels[y][x] = (unsigned char)color;
}
static void
fill(int x, int y, int xx, int yy, GrColor color)
{
    int px, py;
    for (py = y; py <= yy; py++) {
        for (px = x; px <= xx; px++) {
            GrPlot(px, py, color);
        }
    }
}
void
GrBox(int x, int y, int xx, int yy, GrColor color)
{
    fill(x, y, xx, y, color);
    fill(x, yy, xx, yy, color);
    fill(x, y, x, yy, color);
    fill(xx, y, xx, yy, color);
}
void
ui_fill_white(int x, int y, int xx, int yy)
{
    fill(x, y, xx, yy, 1);
}
void
ui_fill_black(int x, int y, int xx, int yy)
{
    fill(x, y, xx, yy, 0);
}
GrColor
GrAllocColor(int r, int g, int b)
{
    assert(r == 170 && g == 170 && b == 170);
    return 7;
}
void
GrFilledBox(int x, int y, int xx, int yy, GrColor color)
{
    fill(x, y, xx, yy, color);
}
void
ui_draw_modal_frame(int x, int y, int w, int h)
{
    fill(x, y, x + w - 1, y + h - 1, 1);
}
int
ui_text_width(const char *s)
{
    return (int)strlen(s) * 8;
}
void
ui_text(int x, int y, const char *s, GrColor fg, GrColor bg)
{
    headline_x = x;
    (void)y;
    (void)s;
    (void)fg;
    (void)bg;
    headlines++;
}
void
ui_text_font(GrFont *font, int x, int y, const char *s, GrColor fg, GrColor bg)
{
    assert(font == &GrFont_PC6x8);
    if (details >= 0 && details < 4) {
        detail_x[details] = x;
        detail_y[details] = y;
    }
    (void)s;
    (void)fg;
    (void)bg;
    details++;
}
int
GrFontStringWidth(const GrFont *font, const void *text, int len, int type)
{
    (void)font;
    (void)text;
    (void)type;
    return len * 6;
}
GrFont GrFont_PC6x8;
void
ui_draw_button(int x, int y, int w, int h, const char *s, int pressed, int def)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)s;
    (void)pressed;
    (void)def;
}
void
ui_draw_button_disabled(int x, int y, int w, int h, const char *s)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)s;
}
static int last_inval_h;
static int frames;
static unsigned long fake_ms;
void
ui_invalidate(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    assert(w > 0 && h > 0);
    last_inval_h = h;
    invalidations++;
}
void
ui_frame(void)
{
    frames++;
}
void
ui_cursor_update(int mx, int my)
{
    (void)mx;
    (void)my;
}
long
GrMsecTime(void)
{
    return (long)fake_ms;
}

static void
test_input(void)
{
    int before;

    assert(ui_progress_message(&state, "Copying", "A.TXT", 0, 1, 0));
    assert(polls == 1 && idle_reads == 0);
    before = frames;
    assert(!ui_progress_cancelled());
    assert(polls == 2 && idle_reads == 0 && frames == before);

    queued = 2;
    assert(!ui_progress_cancelled() && queued == 0);
    queued = 2;
    assert(ui_progress_input(&state, 1));
    assert(state.progress.cancelled && queued == 0 && idle_reads == 0);
    ui_progress_end();
}

static void test_refresh(void);

int
main(void)
{
    UiProgress *p;
    int x, y, w, bx, by, px, py, expected;

    p = &state.progress;
    p->nlines = 2;
    strcpy(p->lines[0], "Discovering 5 of the 5 files");
    strcpy(p->lines[1], "File : C:/SOURCE.TXT");
    p->indeterminate = state.progress_open = 1;
    p->animation_ms = 1000;
    progress_place(p);
    progress_bar_row(p, &x, &y, &w, &bx, &by);
    ui_draw_progress();
    assert(headlines == 1 && details == 1);
    for (py = 0; py < UI_PROGRESS_BAR_H; py++) {
        for (px = 0; px < w; px++) {
            expected = 0;
            if (px > 0 && px < w - 1 && py > 0 && py < UI_PROGRESS_BAR_H - 1) {
                expected = (px + py) % 8 == 0 ? 0 : 7;
            }
            assert(pixels[y + py][x + px] == expected);
        }
    }
    assert(!progress_animate(1099) && invalidations == 0);
    assert(progress_animate(1100) && p->animation_phase == 1);
    assert(last_inval_h == UI_PROGRESS_BAR_H);
    ui_draw_progress();
    for (px = 2; px < w - 1; px++) {
        assert(pixels[y + 1][x + px] == (px % 8 == 0 ? 0 : 7));
    }
    assert(progress_animate(1900) && p->animation_phase == 1);
    p->indeterminate = 0;
    p->done = 1;
    p->total = 2;
    assert(!progress_animate(2000));
    headlines = details = 0;
    ui_draw_progress();
    assert(headlines == 1 && details == 1);
    p->nlines = 3;
    strcpy(p->lines[1], "From: C:/SOURCE.TXT");
    strcpy(p->lines[2], "To  : D:/DEST.TXT");
    headlines = details = 0;
    assert(progress_height(p) == 94);
    p->nlines = 2;
    assert(progress_height(p) == 82);
    p->nlines = 3;
    ui_draw_progress();
    assert(headlines == 1 && details == 2);
    assert(detail_y[1] - detail_y[0] == 12);
    assert(detail_x[0] == headline_x + 1);
    assert(detail_x[1] == detail_x[0]);
    assert(pixels[y + 1][x + 1] == 0);
    assert(pixels[y + 1][x + w - 2] == 1);
    state.progress_open = 0;
    p->indeterminate = 1;
    assert(!progress_animate(2100));
    test_refresh();
    test_input();
    puts(
        "Progress: striped pixels, timing, rightward motion, fonts, determinate transition, 500 ms refresh and non-blocking input passed");
    return 0;
}

/* Counts stay current on every call. The screen paints on open, on a
 * layout change, on close, and at most every 500 ms between those. */
static void
test_refresh(void)
{
    const char *lines[3];
    int owner, at;

    memset(&state, 0, sizeof(state));
    frames = 0;
    fake_ms = 10000;
    lines[0] = "Copying 0 of the 5 files";
    lines[1] = "From: C:/A.TXT";
    lines[2] = "To  : D:/A.TXT";
    assert(ui_progress_show(&owner, lines, 3, 0, 5, 0, 1));
    assert(frames == 1 && state.progress_open);
    assert(strcmp(state.progress.lines[0], lines[0]) == 0);

    fake_ms = 10499;
    lines[0] = "Copying 2 of the 5 files";
    assert(ui_progress_show(&owner, lines, 3, 2, 5, 0, 1));
    assert(frames == 1 && state.progress.done == 2);
    assert(strcmp(state.progress.lines[0], "Copying 2 of the 5 files") == 0);

    fake_ms = 10500;
    lines[0] = "Copying 3 of the 5 files";
    assert(ui_progress_show(&owner, lines, 3, 3, 5, 0, 1));
    assert(frames == 2);
    assert(strcmp(state.progress.lines[0], "Copying 3 of the 5 files") == 0);

    fake_ms = 10510;
    lines[0] = "Discovering 1 of the 1 files";
    lines[1] = "File : C:/A.TXT";
    assert(ui_progress_show(&owner, lines, 2, 0, 1, 1, 1));
    assert(frames == 3 && state.progress.nlines == 2);
    assert(state.progress.indeterminate);

    fake_ms = 10520;
    lines[0] = "Discovering 4 of the 4 files";
    assert(ui_progress_show(&owner, lines, 2, 0, 1, 1, 1));
    assert(frames == 3);
    assert(strcmp(state.progress.lines[0], "Discovering 4 of the 4 files") == 0);
    at = frames;
    ui_progress_end();
    assert(frames == at + 2 && !state.progress_open);

    fake_ms = 20000;
    lines[0] = "Deleting 0 of the 1 files";
    lines[1] = "File : C:/B.TXT";
    assert(ui_progress_show(&owner, lines, 2, 0, 1, 0, 1));
    at = frames;
    fake_ms = 20600;
    lines[0] = "Deleting 1 of the 1 files";
    assert(ui_progress_show(&owner, lines, 2, 1, 1, 0, 1));
    assert(frames == at + 1);
    at = frames;
    ui_progress_end();
    assert(frames == at + 1 && !state.progress_open);
}
