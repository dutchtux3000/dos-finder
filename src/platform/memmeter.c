#include <stdio.h>
#include <string.h>
#include "platform/memmeter.h"
#include "platform/plat.h"

static int g_on;
static int g_seen;
static unsigned long g_used;
static unsigned long g_peak;

static void
clear_sample(void)
{
    g_seen = 0;
    g_used = 0;
    g_peak = 0;
}

/* Same file-size scale as Finder memory in About, starting from KB. */
static void
scale_kb(unsigned long kb, char *tmp, int n)
{
    static const char *suffix[] = { "", "K", "MB", "GB", "TB" };
    unsigned long rem_hi, rem_lo, sub, frac;
    int unit;

    if (tmp == NULL || n < 2) {
        return;
    }
    unit = 1;
    rem_hi = 0;
    rem_lo = 0;
    while (unit < 4 && kb >= 1024ul) {
        rem_lo = rem_hi;
        rem_hi = kb % 1024ul;
        kb /= 1024ul;
        unit++;
    }
    sub = rem_hi * 1024ul + rem_lo;
    frac = (sub * 100ul) / (1024ul * 1024ul);
    snprintf(tmp, (size_t)n, "%lu.%02lu%s", kb, frac, suffix[unit]);
}

/* "1.50MB" becomes "1.50 MB", matching About. */
static void
format_kb(unsigned long kb, char *buf, int n)
{
    char raw[32];
    int i, j;

    if (buf == NULL || n < 2) {
        return;
    }
    scale_kb(kb, raw, (int)sizeof(raw));
    j = 0;
    for (i = 0; raw[i] != '\0' && j < n - 1; i++) {
        if (raw[i] >= 'A' && raw[i] <= 'Z' && j > 0
            && buf[j - 1] >= '0' && buf[j - 1] <= '9') {
            buf[j++] = ' ';
            if (j >= n - 1) {
                break;
            }
        }
        buf[j++] = raw[i];
    }
    buf[j] = '\0';
}

void
mem_set(int on)
{
    int next;

    next = on ? 1 : 0;
    if (next == g_on) {
        return;
    }
    g_on = next;
    clear_sample();
}

int
mem_on(void)
{
    return g_on;
}

int
mem_switch(const char *arg)
{
    if (arg == NULL) {
        return 0;
    }
    if (plat_pathcasecmp(arg, "--mem") == 0) {
        return 1;
    }
#ifdef __DJGPP__
    if (plat_pathcasecmp(arg, "/mem") == 0) {
        return 1;
    }
#endif
    return 0;
}

int
mem_note(unsigned long used_k)
{
    int changed;

    if (!g_on) {
        return 0;
    }
    changed = 0;
    if (!g_seen || used_k != g_used) {
        g_used = used_k;
        changed = 1;
    }
    if (!g_seen || used_k > g_peak) {
        g_peak = used_k;
        changed = 1;
    }
    g_seen = 1;
    return changed;
}

int
mem_sample(void)
{
    unsigned long used;

    if (!g_on) {
        return 0;
    }
    used = 0;
    plat_mem_info(NULL, &used);
    return mem_note(used);
}

void
mem_snap(MemSnap *out)
{
    if (out == NULL) {
        return;
    }
    out->on = g_on;
    out->seen = g_seen;
    out->used_k = g_used;
    out->peak_k = g_peak;
}

int
mem_format(char rows[][PERF_ROW], int max_rows)
{
    char scaled[32], peak[32], line[160];
    int i;

    if (!g_on || !g_seen || rows == NULL || max_rows < 1) {
        return 0;
    }
    format_kb(g_used, scaled, (int)sizeof(scaled));
    format_kb(g_peak, peak, (int)sizeof(peak));
    snprintf(line, sizeof(line), "Memory %s (%luK)  peak %s (%luK)",
             scaled, g_used, peak, g_peak);
    for (i = 0; i < PERF_ROW - 1 && line[i] != '\0'; i++) {
        rows[0][i] = line[i];
    }
    rows[0][i] = '\0';
    return 1;
}
