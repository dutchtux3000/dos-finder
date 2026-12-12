#include <stdio.h>
#include <string.h>
#ifdef __DJGPP__
#include <dpmi.h>
#include <time.h>
#endif
#include "platform/plat.h"
#include "libcpuid.h"

/* libcpuid.h is included only here. It pulls in stdbool.h. */

static int
copy_name(char *out, int n, const char *name)
{
    int i;

    if (name == NULL || name[0] == '\0') {
        return 0;
    }
    i = 0;
    while (name[i] != '\0' && i < n - 1) {
        out[i] = name[i];
        i++;
    }
    out[i] = '\0';
    return 1;
}

static int
name_from_id(const struct cpu_id_t *id, char *out, int n)
{
    const char *name;

    name = id->brand_str[0] != '\0' ? id->brand_str : id->cpu_codename;
    return copy_name(out, n, name);
}

#ifndef __DJGPP__
static int
linux_model_name(char *out, int n)
{
    FILE *fp;
    char line[256];
    const char *p;
    int i;

    if (out == NULL || n < 2) {
        return 0;
    }
    out[0] = '\0';
    fp = fopen("/proc/cpuinfo", "r");
    if (fp == NULL) {
        return 0;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (strncmp(line, "model name", 10) != 0) {
            continue;
        }
        p = line + 10;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p != ':') {
            continue;
        }
        p++;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        i = 0;
        while (p[i] != '\0' && p[i] != '\n' && p[i] != '\r' && i < n - 1) {
            out[i] = p[i];
            i++;
        }
        while (i > 0 && (out[i - 1] == ' ' || out[i - 1] == '\t')) {
            i--;
        }
        out[i] = '\0';
        fclose(fp);
        return i > 0;
    }
    fclose(fp);
    return 0;
}
#endif

/* 1 when s begins with MHz or GHz and the next character is not a letter. */
static int
speed_unit_at(const char *s)
{
    static const char *units[2] = {"MHZ", "GHZ"};
    int u, i;
    char c;

    for (u = 0; u < 2; u++) {
        for (i = 0; units[u][i] != '\0'; i++) {
            c = s[i];
            if (c >= 'a' && c <= 'z') {
                c = (char)(c - 'a' + 'A');
            }
            if (c != units[u][i]) {
                break;
            }
        }
        if (units[u][i] != '\0') {
            continue;
        }
        c = s[i];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        if (c < 'A' || c > 'Z') {
            return 1;
        }
    }
    return 0;
}

const char *
plat_cpu_name_speed(const char *name, const char **end)
{
    const char *s, *start;
    int frac;

    if (name == NULL) {
        return NULL;
    }
    s = name;
    while (*s != '\0') {
        if (*s < '0' || *s > '9') {
            s++;
            continue;
        }
        start = s;
        while (*s >= '0' && *s <= '9') {
            s++;
        }
        if (*s == '.') {
            s++;
            frac = 0;
            while (*s >= '0' && *s <= '9') {
                frac = 1;
                s++;
            }
            if (!frac) {
                continue;
            }
        }
        while (*s == ' ' || *s == '\t') {
            s++;
        }
        if (speed_unit_at(s)) {
            if (end != NULL) {
                *end = s + 3;
            }
            return start;
        }
    }
    return NULL;
}

int
plat_cpu_name_has_speed(const char *name)
{
    return plat_cpu_name_speed(name, NULL) != NULL;
}

int
plat_cpu_mhz(unsigned long long cycles, unsigned long long ticks,
             unsigned long long ticks_per_sec)
{
    unsigned long long den, mhz;

    if (cycles == 0 || ticks == 0 || ticks_per_sec == 0) {
        return 0;
    }
    /* Under 50 ms the nearest megahertz is not worth showing. */
    if (ticks > (~0ull) / 20ull || ticks * 20ull < ticks_per_sec) {
        return 0;
    }
    if (ticks > (~0ull) / 1000000ull) {
        return 0;
    }
    if (cycles > (~0ull) / ticks_per_sec) {
        return 0;
    }
    den = ticks * 1000000ull;
    mhz = (cycles * ticks_per_sec + den / 2ull) / den;
    if (mhz < 1ull || mhz > 9999ull) {
        return 0;
    }
    return (int)mhz;
}

void
plat_cpu_append_mhz(char *name, int n, int mhz)
{
    char suffix[24];
    int len, slen, i;

    if (name == NULL || n < 2 || mhz <= 0 || name[0] == '\0') {
        return;
    }
    if (plat_cpu_name_has_speed(name)) {
        return;
    }
    sprintf(suffix, " @ %d MHz", mhz);
    len = 0;
    while (len < n && name[len] != '\0') {
        len++;
    }
    if (len >= n) {
        return;
    }
    slen = (int)strlen(suffix);
    if (len + slen >= n) {
        return;
    }
    for (i = 0; i <= slen; i++) {
        name[len + i] = suffix[i];
    }
}

/* Intel 80386: NOP 3, DEC reg 2, Jcc taken 7.
 * Intel 80486: NOP 1, DEC reg 1, Jcc taken 3.
 * Register forms, so memory wait states do not add. */
int
plat_cpu_loop_cycles(int family)
{
    if (family == 3) {
        return 12;
    }
    if (family == 4) {
        return 5;
    }
    return 0;
}

/* NULL disables warnf. Identification must not print. */
static int
identify_live(struct cpu_raw_data_t *raw, struct cpu_id_t *id)
{
    cpuid_set_warn_function(NULL);
    if (cpuid_get_raw_data(raw) != 0) {
        return 0;
    }
    if (cpu_identify(raw, id) != 0) {
        return 0;
    }
    return 1;
}

#ifdef __DJGPP__
/* libcpuid's clock sample uses gettimeofday. DJGPP follows the BIOS
 * tick, about 55 ms, which is too coarse. uclock is the 1.193180 MHz
 * timer plat_msec already uses. The wait runs the CPU; it does not halt. */
/* One iteration is NOP, DEC ecx, Jcc taken. The count arrives in ecx. */
static void
spin_loop(unsigned long count)
{
    __asm__ __volatile__(".p2align 4\n\t"
                         "1:\n\t"
                         "nop\n\t"
                         "decl %%ecx\n\t"
                         "jnz 1b\n\t"
                         : "+c"(count)
                         :
                         : "cc");
}

static int
measure_loop_mhz(int cycles_each)
{
    unsigned long count;
    uclock_t t0, t1, elapsed, need;
    unsigned long long cycles, ticks, scaled;

    if (cycles_each <= 0) {
        return 0;
    }
    need = (uclock_t)UCLOCKS_PER_SEC / 10;
    count = 50000ul;
    (void)uclock();
    t0 = uclock();
    spin_loop(count);
    t1 = uclock();
    if (t1 <= t0) {
        return 0;
    }
    elapsed = t1 - t0;
    scaled = (unsigned long long)count * (unsigned long long)need
             / (unsigned long long)elapsed;
    if (scaled < 1000ull) {
        scaled = 1000ull;
    }
    if (scaled > 20000000ull) {
        scaled = 20000000ull;
    }
    count = (unsigned long)scaled;
    t0 = uclock();
    spin_loop(count);
    t1 = uclock();
    if (t1 <= t0) {
        return 0;
    }
    cycles = (unsigned long long)count * (unsigned long long)cycles_each;
    ticks = (unsigned long long)(t1 - t0);
    return plat_cpu_mhz(cycles, ticks, (unsigned long long)UCLOCKS_PER_SEC);
}

static unsigned
busy_spin(void)
{
    volatile unsigned acc;
    unsigned i;

    acc = 0;
    for (i = 0; i < 1000u; i++) {
        acc = acc + i;
    }
    return acc;
}

static int
measure_mhz(void)
{
    uclock_t t0, t1, need;
    uint64_t c0, c1;
    unsigned long long cycles, ticks;
    unsigned sink;

    need = (uclock_t)UCLOCKS_PER_SEC / 10;
    sink = 0;
    (void)uclock();
    t0 = uclock();
    cpu_rdtsc(&c0);
    do {
        sink = sink + busy_spin();
        t1 = uclock();
    } while (t1 >= t0 && (t1 - t0) < need);
    t1 = uclock();
    cpu_rdtsc(&c1);
    (void)sink;
    if (t1 <= t0 || c1 <= c0) {
        return 0;
    }
    cycles = (unsigned long long)(c1 - c0);
    ticks = (unsigned long long)(t1 - t0);
    return plat_cpu_mhz(cycles, ticks, (unsigned long long)UCLOCKS_PER_SEC);
}

/* Identified family wins. Otherwise the DPMI type: 3, 4, or 5 and up. */
static int
speed_family(const struct cpu_id_t *id, unsigned dpmi_cpu)
{
    if (id != NULL && id->x86.family >= 3) {
        return (int)id->x86.family;
    }
    if (dpmi_cpu >= 3u) {
        return (int)dpmi_cpu;
    }
    return 0;
}

/* RDTSC is a Pentium instruction. A 386 or 486 raises #UD. */
static int
use_tsc(const struct cpu_id_t *id, int family)
{
    if (id != NULL && id->flags[CPU_FEATURE_TSC] != 0) {
        return 1;
    }
    return family >= 5;
}

static void
append_dos_speed(char *out, int n, const struct cpu_id_t *id, unsigned dpmi_cpu)
{
    unsigned long started;
    int family, mhz, cycles;

    if (plat_cpu_name_has_speed(out)) {
        return;
    }
    family = speed_family(id, dpmi_cpu);
    if (family < 3) {
        return;
    }
    started = plat_msec();
    if (use_tsc(id, family)) {
        mhz = measure_mhz();
    } else {
        cycles = plat_cpu_loop_cycles(family);
        mhz = measure_loop_mhz(cycles);
    }
    plat_cpu_append_mhz(out, n, mhz);
    if (mhz > 0) {
        plat_log_step(started, "cpu speed %d MHz", mhz);
    } else {
        plat_log_step(started, "cpu speed failed");
    }
}
#endif

int
plat_cpu_identify(char *out, int n)
{
    struct cpu_raw_data_t raw;
    struct cpu_id_t id;

    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (out == NULL || n < 2) {
        return 0;
    }
    if (!identify_live(&raw, &id)) {
        return 0;
    }
    return name_from_id(&id, out, n);
}

int
plat_cpu_identify_file(const char *path, char *out, int n)
{
    struct cpu_raw_data_t raw;
    struct cpu_id_t id;

    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (path == NULL || out == NULL || n < 2) {
        return 0;
    }
    cpuid_set_warn_function(NULL);
    if (cpuid_deserialize_raw_data(&raw, path) != 0) {
        return 0;
    }
    if (cpu_identify(&raw, &id) != 0) {
        return 0;
    }
    return name_from_id(&id, out, n);
}

int
plat_cpu_name(char *out, int n)
{
#ifdef __DJGPP__
    struct cpu_raw_data_t raw;
    struct cpu_id_t id;
    __dpmi_version_ret vr;

    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (out == NULL || n < 2) {
        return 0;
    }
    if (identify_live(&raw, &id) && name_from_id(&id, out, n)) {
        append_dos_speed(out, n, &id, 0);
        return 1;
    }
    out[0] = '\0';
    if (__dpmi_get_version(&vr) != 0) {
        return 0;
    }
    if (!plat_cpu_label(vr.cpu, out, n)) {
        return 0;
    }
    append_dos_speed(out, n, NULL, vr.cpu);
    return 1;
#else
    if (plat_cpu_identify(out, n)) {
        return 1;
    }
    return linux_model_name(out, n);
#endif
}
