#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#ifdef __linux__
#include <sys/sysinfo.h>
#endif
#include "platform/plat.h"
#include "platform/perf.h"

#ifndef CPU_FIXTURE
#define CPU_FIXTURE "tests/fixtures/pentium-ii-dixon.cpuid"
#endif
#ifndef CPU_BRAND_FIXTURE
#define CPU_BRAND_FIXTURE "tests/fixtures/pentium-ii-brand.cpuid"
#endif

static int g_fail;

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "fail: %s\n", msg);
        g_fail = 1;
    }
}

/* First model name, trimmed, independent of plat_cpu_name. */
static int
read_model(char *out, int n)
{
    FILE *fp;
    char line[256];
    const char *p;
    int i;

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

static void
test_dos_version(void)
{
    char buf[16];

    strcpy(buf, "x");
    expect(plat_dos_version(NULL, 8) == 0, "null dos version");
    expect(plat_dos_version(buf, (int)sizeof(buf)) == 0, "linux has no dos");
    expect(buf[0] == '\0', "linux dos version is empty");

    plat_format_dos_version(0x0500u, buf, (int)sizeof(buf));
    expect(strcmp(buf, "5.00") == 0, "dosbox 5.00");
    plat_format_dos_version(0x070Au, buf, (int)sizeof(buf));
    expect(strcmp(buf, "7.10") == 0, "freedos 7.10");
    plat_format_dos_version(0x0616u, buf, (int)sizeof(buf));
    expect(strcmp(buf, "6.22") == 0, "dos 6.22");
}

static void
test_cpu_label(void)
{
    char buf[32];

    expect(plat_cpu_label(2, buf, (int)sizeof(buf)) == 1, "286");
    expect(strcmp(buf, "80286") == 0, "286 name");
    expect(plat_cpu_label(4, buf, (int)sizeof(buf)) == 1, "486");
    expect(strcmp(buf, "80486") == 0, "486 name");
    expect(plat_cpu_label(5, buf, (int)sizeof(buf)) == 1, "pentium");
    expect(strcmp(buf, "Pentium or higher") == 0, "pentium name");
    expect(plat_cpu_label(6, buf, (int)sizeof(buf)) == 1, "p6");
    expect(strcmp(buf, "Pentium or higher") == 0, "p6 name");
}

static void
test_cpu_name(void)
{
    char got[160], want[160], ident[160];
    int have, identified;

    expect(plat_cpu_name(NULL, 16) == 0, "null cpu");
    expect(plat_cpu_name(got, 1) == 0, "short cpu buffer");
    expect(plat_cpu_identify(NULL, 16) == 0, "null identify");
    expect(plat_cpu_identify(got, 1) == 0, "short identify buffer");
    expect(plat_cpu_identify_file(NULL, got, (int)sizeof(got)) == 0,
           "null identify path");
    expect(plat_cpu_identify_file("tests/fixtures/missing.cpuid", got,
                                  (int)sizeof(got)) == 0,
           "missing identify file");
    expect(plat_cpu_identify_file(CPU_FIXTURE, got, (int)sizeof(got)) == 1,
           "dixon identify");
    expect(strcmp(got, "Pentium II (Dixon)") == 0, "dixon codename");
    expect(plat_cpu_identify_file(CPU_BRAND_FIXTURE, got, (int)sizeof(got)) == 1,
           "brand identify");
    expect(strcmp(got, "Intel Pentium II") == 0, "brand wins over codename");

    identified = plat_cpu_identify(ident, (int)sizeof(ident));
    have = read_model(want, (int)sizeof(want));
    if (identified) {
        expect(plat_cpu_name(got, (int)sizeof(got)) == 1, "cpu name reads");
        expect(strcmp(got, ident) == 0, "cpu name matches identify");
        expect(strchr(got, '\n') == NULL, "cpu name has no newline");
        return;
    }
    if (!have) {
        expect(plat_cpu_name(got, (int)sizeof(got)) == 0,
               "no model leaves cpu out");
        return;
    }
    expect(plat_cpu_name(got, (int)sizeof(got)) == 1, "cpu name reads model");
    expect(strcmp(got, want) == 0, "cpu name matches model name");
    expect(strchr(got, '\n') == NULL, "model name has no newline");
}

static void
test_bios_ram(void)
{
    /* 16MB: 15360 KB between 1MB and 16MB, nothing above. */
    expect(plat_e801_ram_kb(15360, 0, 15360, 0) == 16384ul, "16MB e801");
    /* 32MB: the same 15360 KB, plus 256 blocks of 64KB. */
    expect(plat_e801_ram_kb(15360, 256, 15360, 256) == 32768ul, "32MB e801");
    expect(plat_e801_ram_kb(15360, 0, 0, 99) == 16384ul, "e801 prefers ax/bx");
    expect(plat_e801_ram_kb(0, 0, 15360, 0) == 16384ul, "16MB in cx/dx");
    expect(plat_e801_ram_kb(0, 0, 15360, 256) == 32768ul, "32MB in cx/dx");
    expect(plat_e801_ram_kb(0, 0, 0, 0) == 0, "e801 empty is not 1MB");
    expect(plat_e801_ram_kb(0x3C01u, 0, 15360, 0) == 0, "e801 ax past 15MB");
    expect(plat_e801_ram_kb(0, 0, 0x3C01u, 1) == 0, "e801 cx past 15MB");
    expect(plat_ah88_ram_kb(15360) == 16384ul, "16MB ah88");
    expect(plat_ah88_ram_kb(31744) == 32768ul, "32MB ah88");
    expect(plat_ah88_ram_kb(0) == 0, "ah88 zero");
}

static void
test_mem(void)
{
    unsigned long phys, used, again;
    PlatMemStats stats;
#ifdef __linux__
    struct sysinfo si;
    unsigned long unit, want;
#endif

    plat_mem_info(NULL, NULL);
    expect(plat_init() == 0, "plat_init");
    plat_mem_info(&phys, &used);
    expect(phys > 1024ul, "physical memory");
    expect(used > 0, "memory used by this process");
    expect(used < phys, "used is smaller than physical");
    expect(used < 512ul * 1024ul, "used is this process");
#ifdef __linux__
    if (sysinfo(&si) == 0) {
        unit = si.mem_unit ? (unsigned long)si.mem_unit : 1ul;
        want = (unsigned long)((si.totalram * unit) / 1024ul);
        expect(phys == want, "physical is the host total");
    }
#endif
    plat_mem_info(&again, &used);
    expect(again == phys, "physical stays put");
    expect(used > 0, "used after a second read");
    plat_mem_stats(NULL);
    plat_mem_stats(&stats);
    expect(stats.physical_k == phys, "extended physical matches accessor");
    expect(stats.used_k > 0, "extended process total");
#ifdef __linux__
    expect(stats.have_virtual_allocated, "host commitment is available");
    expect(stats.have_virtual_available, "host commitment budget is available");
#endif

}

static void
test_log(void)
{
    char cwd[PLAT_PATH_N], tmp[] = "/tmp/finder-logtest-XXXXXX";
    char line[256], tail;
    char *args[3];
    FILE *fp;
    unsigned long started, elapsed, duration;

    args[0] = "finder";
    args[1] = "--LoG";
    args[2] = NULL;
    expect(plat_log_requested(2, args), "log switch ignores case");
    expect(!plat_log_requested(1, args), "log switch is opt in");
    expect(!plat_log_switch("--logger"), "log switch matches whole argument");
    expect(!plat_log_switch("/log"), "slash log is DOS only");
    if (getcwd(cwd, sizeof(cwd)) == NULL || mkdtemp(tmp) == NULL) {
        expect(0, "log test sandbox");
        return;
    }
    if (chdir(tmp) != 0) {
        expect(0, "log test chdir");
        rmdir(tmp);
        return;
    }
    mkdir("dosroot", 0755);
    mkdir("dosroot/C", 0755);
    plat_set_exe("finder");
    plat_log("disabled");
    plat_log_step(plat_msec(), "disabled timed");
    expect(access("dosroot/C/FINDER.LOG", F_OK) != 0,
           "logging off creates no file");
    /* Before plat_init: this must retain even a platform startup failure. */
    plat_log_open("FINDER.LOG");
    started = plat_msec();
    usleep(20000);
    errno = EACCES;
    plat_log_step(started, "timed %s", "boot");
    expect(errno == EACCES, "logging preserves operation errno");
    fp = fopen("dosroot/C/FINDER.LOG", "r");
    expect(fp != NULL, "log opens before plat_init and flushes each line");
    if (fp != NULL) {
        line[0] = '\0';
        expect(fgets(line, sizeof(line), fp) != NULL, "timed log line");
        elapsed = 0;
        duration = 0;
        expect(sscanf(line, "%lu ms: timed boot (%lu ms)%c",
                      &elapsed, &duration, &tail) == 3, "timestamp and duration");
        expect(elapsed >= 20 && duration >= 20, "milliseconds advance");
        expect(fgetc(fp) == EOF, "one call writes one line");
        fclose(fp);
    }
    plat_log_open("FINDER.LOG");
    plat_log("replacement");
    plat_log_close();
    plat_log("disabled again");
    fp = fopen("dosroot/C/FINDER.LOG", "r");
    expect(fp != NULL, "replacement log exists");
    if (fp != NULL) {
        line[0] = '\0';
        expect(fgets(line, sizeof(line), fp) != NULL, "replacement line");
        expect(strstr(line, "replacement") != NULL, "second open replaces text");
        expect(fgetc(fp) == EOF, "old and disabled lines absent");
        fclose(fp);
    }
    unlink("dosroot/C/FINDER.LOG");
    rmdir("dosroot/C");
    rmdir("dosroot");
    expect(chdir(cwd) == 0, "restore log test cwd");
    rmdir(tmp);
}

static void
test_dos_paths(void)
{
    char out[300], input[300], shortout[13];
    int i;

    expect(plat_dos_path("C:/Long filename.TXT", out, sizeof(out)) == 0
           && strcmp(out, "C:/Long filename.TXT") == 0,
           "DOS save path preserves Long filename.TXT");
    expect(plat_dos_path("c:\\Long folder name\\Long image filename.PNG", out, sizeof(out)) == 0
           && strcmp(out, "C:/Long folder name/Long image filename.PNG") == 0,
           "DOS picture and Info paths preserve all components");
    expect(plat_dos_path("c:/Long folder/./discard/../Long image.PNG", out, sizeof(out)) == 0
           && strcmp(out, "C:/Long folder/Long image.PNG") == 0,
           "DOS dot and parent normalization retains long names");
    expect(plat_dos_path("C:/../../SHORT.TXT", out, sizeof(out)) == 0
           && strcmp(out, "C:/SHORT.TXT") == 0, "DOS parent stays at drive root");
    expect(plat_dos_path("C:/SHORT.TXT", out, sizeof(out)) == 0
           && strcmp(out, "C:/SHORT.TXT") == 0, "DOS 8.3 path unchanged");
    strcpy(input, "C:/");
    for (i = 0; i < 40; i++) {
        strcat(input, "a/");
    }
    strcat(input, "Long filename.TXT");
    expect(plat_dos_path(input, out, sizeof(out)) == 0
           && strcmp(input, out) == 0, "DOS paths retain more than sixteen components");
    strcpy(input, "C:/");
    memset(input + 3, 'x', 255);
    input[258] = '\0';
    expect(plat_dos_path(input, out, sizeof(out)) == 0
           && strcmp(input, out) == 0, "DOS maximum component is not shortened");
    input[258] = 'x'; input[259] = '\0';
    expect(plat_dos_path(input, out, sizeof(out)) == ENAMETOOLONG,
           "DOS overlong component is rejected");
    strcpy(input, "C:/a/");
    memset(input + 5, 'x', 254);
    input[259] = '\0';
    expect(plat_dos_path(input, out, sizeof(out)) == 0
           && strcmp(input, out) == 0, "DOS 259-character joined path fits");
    input[259] = 'x'; input[260] = '\0';
    expect(plat_dos_path(input, out, sizeof(out)) == ENAMETOOLONG,
           "DOS 260-character path rejected even with large caller buffer");
    strcpy(shortout, "unchanged");
    expect(plat_dos_path("C:/Long filename.TXT", shortout, sizeof(shortout)) == ENAMETOOLONG
           && strcmp(shortout, "unchanged") == 0, "DOS small output buffer fails without truncated path");
    expect(plat_dos_path(NULL, out, sizeof(out)) == PLAT_ERR_SANDBOX
           && plat_dos_path("/no-drive", out, sizeof(out)) == PLAT_ERR_SANDBOX,
           "DOS malformed path rejected");
}

static int
row_has(char rows[][PERF_ROW], int n, const char *text)
{
    int i;

    for (i = 0; i < n; i++) {
        if (strstr(rows[i], text) != NULL) {
            return 1;
        }
    }
    return 0;
}

static void
test_perf(void)
{
    PerfSnap snap;
    char rows[8][PERF_ROW];
    int n;

    perf_set(0);
    perf_add(PERF_PAINT, 50);
    perf_begin(PERF_DISPATCH);
    perf_end(PERF_DISPATCH);
    perf_task(PERF_TASK_SEARCH, 10, 3, "search");
    perf_snap(&snap);
    expect(!snap.on, "meter starts off");
    expect(snap.frame[PERF_PAINT].last == 0, "off leaves paint at zero");
    expect(snap.frame[PERF_PAINT].peak == 0, "off leaves the paint peak at zero");
    expect(snap.task[PERF_TASK_SEARCH].seen == 0, "off leaves search unseen");
    expect(perf_format(rows, 8) == 0, "off formats no rows");

    perf_set(1);
    perf_add(PERF_PAINT, 40);
    perf_add(PERF_PAINT, 2);
    perf_add(PERF_BLIT, 5);
    perf_add(PERF_PICTURE, 11);
    perf_picture_clip(10, 8, 100, 80);
    perf_picture_clip(2, 2, 100, 80);
    perf_task(PERF_TASK_FILE, 20, 1000, "copy");
    perf_task(PERF_TASK_READ, 12, 0, NULL);
    perf_snap(&snap);
    expect(snap.on, "meter is on");
    expect(snap.frame[PERF_PAINT].last == 42, "paint sums a handed-in span");
    expect(snap.frame[PERF_PAINT].peak == 42, "paint peak follows the sum");
    expect(snap.frame[PERF_BLIT].last == 5, "copy records the handed-in span");
    expect(snap.frame[PERF_PICTURE].last == 11, "picture records the handed-in span");
    expect(snap.clip_w == 10 && snap.clip_h == 8, "largest picture clip is kept");
    expect(snap.task[PERF_TASK_FILE].last == 20, "copy task time");
    expect(snap.task[PERF_TASK_FILE].extra == 1000, "copy task bytes");
    expect(strcmp(snap.task[PERF_TASK_FILE].label, "copy") == 0, "copy verb");
    expect(snap.task[PERF_TASK_READ].last == 12, "picture read task");

    perf_begin(PERF_PICTURE);
    perf_begin(PERF_PICTURE);
    perf_end(PERF_PICTURE);
    perf_snap(&snap);
    expect(snap.frame[PERF_PICTURE].last == 11, "inner end does not add");
    perf_end(PERF_PICTURE);

    perf_frame_reset();
    perf_snap(&snap);
    expect(snap.frame[PERF_PAINT].last == 0, "frame reset clears the current total");
    expect(snap.frame[PERF_PAINT].peak == 42, "frame reset keeps the peak");
    expect(snap.clip_w == 0, "frame reset clears the clip");
    expect(snap.task[PERF_TASK_FILE].last == 20, "frame reset keeps the last task");

    perf_add(PERF_PAINT, 7);
    perf_snap(&snap);
    expect(snap.frame[PERF_PAINT].peak == 42, "a smaller sample keeps the peak");
    perf_add(PERF_PAINT, 100);
    perf_snap(&snap);
    expect(snap.frame[PERF_PAINT].last == 107, "later samples still sum");
    expect(snap.frame[PERF_PAINT].peak == 107, "a larger sample raises the peak");

    perf_prepare_paint();
    perf_add(PERF_PAINT, 15);
    perf_add(PERF_PICTURE, 11);
    perf_picture_clip(10, 8, 100, 80);
    n = perf_format(rows, 8);
    expect(n >= 2, "the panel has a frame line and a peak line");
    expect(row_has(rows, n, "Paint 15"), "paint line shows the latest frame");
    expect(row_has(rows, n, "pic 11"), "picture time is part of the paint line");
    expect(row_has(rows, n, "10x8"), "clip size is on the paint line");
    expect(row_has(rows, n, "other 4"), "other paint is paint minus picture");
    expect(row_has(rows, n, "Copy 20 ms 1000 b"), "last file operation stays");
    expect(row_has(rows, n, "Pic read 12"), "picture read stays");

    perf_begin(PERF_DISPATCH);
    perf_set(0);
    perf_end(PERF_DISPATCH);
    perf_set(1);
    perf_snap(&snap);
    expect(snap.frame[PERF_DISPATCH].last == 0, "turning off drops an open span");
    expect(snap.task[PERF_TASK_FILE].seen == 0, "turning on clears old tasks");
    perf_set(0);
}

int
main(void)
{
    test_log();
    test_perf();
    test_dos_version();
    test_dos_paths();
    test_cpu_label();
    test_cpu_name();
    test_bios_ram();
    test_mem();
    if (g_fail) {
        return 1;
    }
    printf("plat info ok\n");
    return 0;
}
