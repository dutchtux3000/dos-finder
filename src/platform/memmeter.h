#ifndef FINDER_MEMMETER_H
#define FINDER_MEMMETER_H

#include "platform/perf.h"

/* Opt-in reading of memory allocated by this program. Calls return
 * immediately while the meter is off. The peak lasts until the next
 * mem_set. The meter is not stored in FINDER.INI. */

void mem_set(int on);
int mem_on(void);
#define MEM_APP_MAX 24
#define MEM_APP_NAME_N 64

typedef struct MemAppUsage {
    char name[MEM_APP_NAME_N];
    unsigned long bytes;
} MemAppUsage;

/* The host supplies live rows for the meter and About. */
void mem_set_app_reader(int (*reader)(MemAppUsage *out, int max));
int mem_read_apps(MemAppUsage *out, int max);
unsigned long mem_shared_k(unsigned long used_k, const MemAppUsage *apps, int n);
/* 1 for --mem. On DOS, /mem does the same. */
int mem_switch(const char *arg);

/* Record a used-kilobyte total. Tests hand this in.
 * Returns 1 when the shown figures change. */
int mem_note(unsigned long used_k);
/* Read the program total from plat_mem_info and record it. */
int mem_sample(void);

typedef struct MemSnap {
    int on;
    int seen;
    unsigned long used_k;
    unsigned long peak_k;
} MemSnap;

void mem_snap(MemSnap *out);

/* The total, shared memory, and app text rows. Returns the number of rows.
 * Zero while the meter is off or before the first sample. */
int mem_format(char rows[][PERF_ROW], int max_rows);

#endif
