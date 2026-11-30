#include <stdio.h>
#include <string.h>
#include "apps/picture/picprog.h"

static int g_fail;

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "fail: %s\n", msg);
        g_fail = 1;
    }
}

static void
test_delay(void)
{
    const PicLoadSnap *s;

    pic_load_begin("PHOTO.JPG", 0);
    expect(pic_load_note(PIC_PHASE_READ, "Reading the file", 1, 2, 999) == 0,
           "999 ms does not ask for a paint");
    s = pic_load_snap();
    expect(s->show == 0, "999 ms keeps the dialog down");
    expect(s->done == 500, "progress is stored before the dialog opens");
    expect(pic_load_note(PIC_PHASE_READ, "Reading the file", 1, 2, 1000) == 1,
           "1000 ms asks for a paint");
    s = pic_load_snap();
    expect(s->show == 1, "1000 ms shows the dialog");
    expect(strcmp(s->title, "Opening PHOTO.JPG") == 0, "title names the file");
    expect(strcmp(s->stage, "Reading the file") == 0, "stage is the step");
    expect(s->total == PIC_LOAD_SCALE, "bar total is the whole load");
    expect(pic_load_note(PIC_PHASE_READ, "Reading the file", 1, 2, 1099) == 0,
           "a paint waits 100 ms");
    expect(pic_load_note(PIC_PHASE_DECODE, "Decoding the picture", 0, 10,
                         1100) == 1,
           "a new step paints immediately");
    s = pic_load_snap();
    expect(strcmp(s->stage, "Decoding the picture") == 0, "stage follows the step");
    expect(s->done == 1000, "decode starts after reading");
    pic_load_end();
    expect(pic_load_visible() == 0, "end hides the dialog");
    expect(pic_load_note(PIC_PHASE_MAP, "Mapping colors", 1, 1, 5000) == 0,
           "a note after end is ignored");
}

static void
test_bar(void)
{
    const PicLoadSnap *s;

    pic_load_begin(NULL, 10);
    pic_load_note(PIC_PHASE_DECODE, "Decoding the picture", 1, 2, 20);
    s = pic_load_snap();
    expect(strcmp(s->title, "Opening picture") == 0, "a missing name is picture");
    expect(s->done == 3500, "half of decode is 35 percent");
    pic_load_note(PIC_PHASE_DECODE, "Decoding the picture", 1, 10, 30);
    s = pic_load_snap();
    expect(s->done == 3500, "the bar does not move backward");
    pic_load_note(PIC_PHASE_MAP, "Mapping colors", 1, 1, 40);
    s = pic_load_snap();
    expect(s->done == PIC_LOAD_SCALE, "the last step fills the bar");
    expect(s->show == 0, "a fast load stays hidden");
    pic_load_end();
}

static unsigned long g_now;
static int g_paints;
static int g_last_redraw;
static int g_saw_cancelable;

static unsigned long
test_clock(void)
{
    return g_now;
}

static void
test_paint(const PicLoadSnap *snap, int redraw, void *ctx)
{
    (void)ctx;
    g_paints++;
    g_last_redraw = redraw;
    g_saw_cancelable = snap->cancelable;
}

static void
test_cancel(void)
{
    const PicLoadSnap *s;

    pic_load_set_hooks(NULL, NULL, NULL);
    pic_load_begin("PHOTO.JPG", 0);
    s = pic_load_snap();
    expect(s->cancelable == 0, "cancel starts off");
    pic_load_cancel();
    expect(pic_load_cancelled() == 0,
           "cancel is ignored while the step cannot stop");
    expect(pic_load_codec_note(PIC_PHASE_READ, "Reading the file", 1, 2) == 0,
           "a note does not stop before cancel");
    pic_load_set_cancelable(1);
    s = pic_load_snap();
    expect(s->cancelable == 1, "a stoppable step records cancel");
    pic_load_cancel();
    expect(pic_load_cancelled() == 1, "cancel sticks");
    expect(pic_load_codec_note(PIC_PHASE_READ, "Reading the file", 1, 2) == 1,
           "a later note reports the cancel");
    pic_load_set_cancelable(0);
    expect(pic_load_cancelled() == 1, "leaving the step keeps the cancel");
    s = pic_load_snap();
    expect(s->cancelable == 0, "the snap follows the step");
    pic_load_end();
    expect(pic_load_cancelled() == 0, "end clears the cancel");
    pic_load_cancel();
    expect(pic_load_cancelled() == 0, "cancel after end does nothing");
}

static void
test_cancel_paint(void)
{
    pic_load_set_hooks(test_clock, test_paint, NULL);
    g_now = 0;
    g_paints = 0;
    g_last_redraw = 0;
    g_saw_cancelable = 0;
    pic_load_begin("A.PNG", 0);
    pic_load_set_cancelable(1);
    expect(g_paints == 0, "a hidden load does not paint the button");
    g_now = 1000;
    expect(pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                               1, 10) == 0,
           "the first show does not cancel by itself");
    expect(g_paints == 1, "the first show paints");
    expect(g_last_redraw == 1, "the first show redraws");
    expect(g_saw_cancelable == 1, "the first show can cancel");
    g_now = 1050;
    expect(pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                               2, 10) == 0,
           "a throttled note keeps going");
    expect(g_paints == 2, "a cancelable note still asks for input");
    expect(g_last_redraw == 0, "a throttled note does not redraw the bar");
    pic_load_set_cancelable(0);
    expect(g_paints == 3, "turning cancel off redraws the button");
    expect(g_last_redraw == 1, "the button redraws");
    expect(g_saw_cancelable == 0, "the button redraw shows cancel off");
    g_now = 1099;
    expect(pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                               3, 10) == 0,
           "a note that cannot stop does not ask for input before the throttle");
    expect(g_paints == 3, "that note does not paint");
    g_now = 1200;
    expect(pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                               4, 10) == 0,
           "the throttle still paints");
    expect(g_paints == 4, "the bar paints on the throttle");
    expect(g_last_redraw == 1, "the throttle redraws");
    pic_load_set_cancelable(1);
    expect(g_paints == 5, "turning cancel on redraws");
    expect(g_saw_cancelable == 1, "the button redraw shows cancel on");
    pic_load_cancel();
    g_now = 1300;
    expect(pic_load_codec_note(PIC_PHASE_DECODE, "Decoding the picture",
                               5, 10) == 1,
           "cancel stops the next note");
    expect(g_paints == 5, "a cancelled note does not paint again");
    pic_load_end();
    pic_load_set_hooks(NULL, NULL, NULL);
}

int
main(void)
{
    test_delay();
    test_bar();
    test_cancel();
    test_cancel_paint();
    if (g_fail) {
        fprintf(stderr, "picture progress tests failed\n");
        return 1;
    }
    printf("picture progress tests passed\n");
    return 0;
}
