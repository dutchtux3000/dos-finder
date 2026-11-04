#ifndef FINDER_PROGRESS_FILL_H
#define FINDER_PROGRESS_FILL_H

/* Black pixels in a bar `width` px wide. done and tot are bytes.
 * A 32-bit unsigned long wraps done * width. This dialog's bar is 266 px,
 * so the product overflows near 16 MB. WINDOWS.ZIP is 34 MB uncompressed,
 * and the fill jumped back to empty about halfway, then finished short. */
static int
progress_bar_fill(unsigned long done, unsigned long tot, int width)
{
    unsigned long long pixels;

    if (width <= 0 || tot == 0 || done == 0) {
        return 0;
    }
    if (done > tot) {
        done = tot;
    }
    pixels = ((unsigned long long)done * (unsigned long long)width) / tot;
    if (pixels > (unsigned long long)width) {
        return width;
    }
    return (int)pixels;
}

#endif
