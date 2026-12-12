#include <stdio.h>
#include <string.h>
#include "platform/memmeter.h"
#include "platform/plat.h"

static int g_on;
static int g_seen;
static unsigned long g_used;
static unsigned long g_peak;
static MemAppUsage g_apps[MEM_APP_MAX];
static int g_app_count;
static int (*g_read_apps)(MemAppUsage *, int);

static void
clear_sample(void)
{
    g_seen = 0;
    g_used = 0;
    g_peak = 0;
    g_app_count = 0;
}

void
mem_set_app_reader(int (*reader)(MemAppUsage *, int))
{
    g_read_apps = reader;
}

int
mem_read_apps(MemAppUsage *out, int max)
{
    return g_read_apps && out && max > 0 ? g_read_apps(out, max) : 0;
}

unsigned long
mem_shared_k(unsigned long used_k, const MemAppUsage *apps, int n)
{
    unsigned long long bytes;
    int i;

    bytes = 0;
    for (i = 0; i < n; i++) {
        bytes += apps[i].bytes;
    }
    return bytes / 1024 < used_k ? used_k - (unsigned long)(bytes / 1024) : 0;
}

static void
mem_format_app_kib(unsigned long bytes, char *out, int size)
{
    snprintf(out, (size_t)size, "%lu.%lu KiB", bytes / 1024,
             ((bytes % 1024) * 10) / 1024);
}

/* Same file-size scale as Finder memory in About, starting from KB. */
static void
format_kb(unsigned long kb, char *buf, int n)
{
    static const char *suffix[] = {"KB", "MB", "GB", "TB"};
    unsigned long rem_hi, rem_lo, sub, frac;
    int unit;

    unit = 0;
    rem_hi = 0;
    rem_lo = 0;
    while (unit < 3 && kb >= 1024ul) {
        rem_lo = rem_hi;
        rem_hi = kb % 1024ul;
        kb /= 1024ul;
        unit++;
    }
    sub = rem_hi * 1024ul + rem_lo;
    frac = (sub * 100ul) / (1024ul * 1024ul);
    snprintf(buf, (size_t)n, "%lu.%02lu %s", kb, frac, suffix[unit]);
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
    MemAppUsage apps[MEM_APP_MAX];
    unsigned long used;
    int n, i, changed;

    if (!g_on) {
        return 0;
    }
    used = 0;
    plat_mem_info(NULL, &used);
    changed = mem_note(used);
    n = mem_read_apps(apps, MEM_APP_MAX);
    if (n != g_app_count) {
        changed = 1;
    }
    for (i = 0; i < n; i++) {
        if (i >= g_app_count || g_apps[i].bytes != apps[i].bytes
            || strcmp(g_apps[i].name, apps[i].name) != 0) {
            g_apps[i] = apps[i];
            changed = 1;
        }
    }
    g_app_count = n;
    return changed;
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
    char scaled[32], peak[32], line[160], app_kib[24];
    int i, n;

    if (!g_on || !g_seen || rows == NULL || max_rows < 1) {
        return 0;
    }
    format_kb(g_used, scaled, (int)sizeof(scaled));
    format_kb(g_peak, peak, (int)sizeof(peak));
    snprintf(line, sizeof(line), "Memory %s (%luKB)  peak %s (%luKB)", scaled, g_used,
             peak, g_peak);
    snprintf(rows[0], PERF_ROW, "%.*s", PERF_ROW - 1, line);
    n = 1;
    if (g_read_apps && n < max_rows) {
        snprintf(rows[n++], PERF_ROW, "Finder and shared  %lu KiB",
                 mem_shared_k(g_used, g_apps, g_app_count));
    }
    for (i = 0; i < g_app_count && n < max_rows; i++) {
        mem_format_app_kib(g_apps[i].bytes, app_kib, (int)sizeof(app_kib));
        snprintf(rows[n++], PERF_ROW, "  %.44s  %s", g_apps[i].name, app_kib);
    }
    return n;
}
