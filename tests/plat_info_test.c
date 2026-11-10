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
    char got[160], want[160];
    int have;

    expect(plat_cpu_name(NULL, 16) == 0, "null cpu");
    expect(plat_cpu_name(got, 1) == 0, "short cpu buffer");
    have = read_model(want, (int)sizeof(want));
    if (!have) {
        expect(plat_cpu_name(got, (int)sizeof(got)) == 0, "no model leaves cpu out");
        return;
    }
    expect(plat_cpu_name(got, (int)sizeof(got)) == 1, "cpu name reads");
    expect(strcmp(got, want) == 0, "cpu name matches model name");
    expect(strchr(got, '\n') == NULL, "cpu name has no newline");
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

int
main(void)
{
    test_log();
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
