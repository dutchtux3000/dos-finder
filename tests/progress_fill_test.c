#include <stdio.h>
#include "ui/progress_fill.h"

static int g_fail;

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "fail: %s\n", msg);
        g_fail = 1;
    }
}

/* Low 32 bits of the product, which is what DOS unsigned long used to keep. */
static int
fill_wrapped32(unsigned long done, unsigned long tot, int width)
{
    unsigned long long prod;

    if (tot == 0) {
        return 0;
    }
    prod = (unsigned long long)done * (unsigned long long)width;
    return (int)((prod & 0xFFFFFFFFULL) / tot);
}

static void
test_edges(void)
{
    expect(progress_bar_fill(0, 100, 10) == 0, "zero done");
    expect(progress_bar_fill(5, 0, 10) == 0, "zero total");
    expect(progress_bar_fill(3, 4, 0) == 0, "zero width");
    expect(progress_bar_fill(3, 4, -1) == 0, "negative width");
    expect(progress_bar_fill(1, 2, 10) == 5, "half of a short bar");
    expect(progress_bar_fill(4, 4, 10) == 10, "exact total fills the bar");
    expect(progress_bar_fill(9, 4, 10) == 10, "past the total stays full");
}

/* WINDOWS.ZIP uncompressed size, and the Extract dialog bar:
 * 360 - 12 - 62 - 8 - 12 = 266. */
static void
test_windows_zip(void)
{
    unsigned long tot, done, step;
    int width, prev, now, wrapped;

    tot = 34298388UL;
    width = 266;
    prev = 0;
    step = 100000UL;
    for (done = 0; done < tot; done += step) {
        now = progress_bar_fill(done, tot, width);
        expect(now >= prev, "fill never moves backward");
        expect(now <= width, "fill stays inside the bar");
        if (now < prev || now > width) {
            return;
        }
        prev = now;
    }
    expect(progress_bar_fill(tot, tot, width) == width, "archive end is full");

    /* First byte count whose 32-bit product overflows. */
    done = (0xFFFFFFFFUL / (unsigned long)width) + 1UL;
    now = progress_bar_fill(done, tot, width);
    wrapped = fill_wrapped32(done, tot, width);
    expect(now >= progress_bar_fill(done - 1, tot, width),
           "no drop at the 32-bit boundary");
    expect(wrapped < now, "old 32-bit fill jumps backward here");
    expect(progress_bar_fill(tot / 2, tot, width) > width / 4,
           "halfway through the bytes is still a visible bar");
    expect(progress_bar_fill(tot / 2, tot, width) < (width * 3) / 4,
           "halfway through the bytes is not already full");
}

int
main(void)
{
    test_edges();
    test_windows_zip();
    if (g_fail) {
        return 1;
    }
    printf("progress fill ok\n");
    return 0;
}
