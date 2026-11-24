#ifndef FINDER_MEMMETER_H
#define FINDER_MEMMETER_H

#include "platform/perf.h"

/* Opt-in reading of memory allocated by this program. Calls return
 * immediately while the meter is off. The peak lasts until the next
 * mem_set. The meter is not stored in FINDER.INI. */

void mem_set(int on);
int  mem_on(void);
/* 1 for --mem. On DOS, /mem does the same. */
int  mem_switch(const char *arg);

/* Record a used-kilobyte total. Tests hand this in.
 * Returns 1 when the shown figures change. */
int  mem_note(unsigned long used_k);
/* Read the program total from plat_mem_info and record it. */
int  mem_sample(void);

typedef struct MemSnap {
    int on;
    int seen;
    unsigned long used_k;
    unsigned long peak_k;
} MemSnap;

void mem_snap(MemSnap *out);

/* One text row for the screen panel. Returns the number of rows.
 * Zero while the meter is off or before the first sample. */
int mem_format(char rows[][PERF_ROW], int max_rows);

#endif
