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
#include "platform/memmeter.h"
#include "shell/switches.h"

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
    expect(plat_cpu_identify_file("tests/fixtures/missing.cpuid", got, (int)sizeof(got))
               == 0,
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
        expect(plat_cpu_name(got, (int)sizeof(got)) == 0, "no model leaves cpu out");
        return;
    }
    expect(plat_cpu_name(got, (int)sizeof(got)) == 1, "cpu name reads model");
    expect(strcmp(got, want) == 0, "cpu name matches model name");
    expect(strchr(got, '\n') == NULL, "model name has no newline");
}

static void
test_cpu_fallback_names(void)
{
    static const struct {
        const char *vendor_regs;
        unsigned signature;
        unsigned max_extended;
        const char *want;
    } cases[] = {
        {"756e6547 6c65746e 49656e69", 0x0673, 0x80000000u, "Pentium III (Katmai)"},
        {"756e6547 6c65746e 49656e69", 0x0673, 0x80000004u, "Pentium III (Katmai)"},
        {"756e6547 6c65746e 49656e69", 0x0683, 0x80000000u, "Unknown Intel CPU"},
        {"756e6547 6c65746e 49656e69", 0x10676, 0x80000004u, "Unknown Intel CPU"},
        {"68747541 444d4163 69746e65", 0x058c, 0x80000001u, "K6-2 (Chomper)"},
        {"68747541 444d4163 69746e65", 0x0622, 0x80000004u, "Unknown AMD CPU"},
        {"746e6543 736c7561 48727561", 0x0540, 0x80000000u, "IDT WinChip C6"},
        {"746e6543 736c7561 48727561", 0x0660, 0x80000004u, "Unknown Centaur CPU"},
    };
    char path[] = "/tmp/finder-cpuid-XXXXXX";
    char got[160];
    FILE *fp;
    int fd;
    size_t i;

    fd = mkstemp(path);
    expect(fd >= 0, "create raw CPUID fixture");
    if (fd < 0) {
        return;
    }
    close(fd);
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        fp = fopen(path, "w");
        expect(fp != NULL, "open raw CPUID fixture");
        if (fp == NULL) {
            break;
        }
        fprintf(fp, "basic_cpuid[0]=00000001 %s\n", cases[i].vendor_regs);
        fprintf(fp, "basic_cpuid[1]=%08x 00000000 00000000 00000000\n",
                cases[i].signature);
        fprintf(fp, "ext_cpuid[0]=%08x 00000000 00000000 00000000\n",
                cases[i].max_extended);
        expect(fclose(fp) == 0, "write raw CPUID fixture");
        expect(plat_cpu_identify_file(path, got, sizeof(got)) == 1
                   && strcmp(got, cases[i].want) == 0,
               cases[i].want);
    }
    unlink(path);
}

static void
test_cpu_speed(void)
{
    const char *speed, *end;
    char buf[64];
    const unsigned long long per = 1193180ull;
    const unsigned long long ticks = per / 10ull;

    expect(plat_cpu_name_has_speed(NULL) == 0, "null name has no speed");
    expect(plat_cpu_name_has_speed("") == 0, "empty name has no speed");
    expect(plat_cpu_name_has_speed("3.20GHz") == 1, "tight gigahertz");
    expect(plat_cpu_name_has_speed("3.20ghz") == 1, "lower gigahertz");
    expect(plat_cpu_name_has_speed("450 MHz") == 1, "spaced megahertz");
    expect(plat_cpu_name_has_speed("66MHz") == 1, "tight megahertz");
    expect(plat_cpu_name_has_speed("1.0 GHz") == 1, "spaced gigahertz");
    expect(plat_cpu_name_has_speed("Intel(R) Core(TM) i7-8700 CPU @ 3.20GHz") == 1,
           "brand string keeps its speed");
    expect(plat_cpu_name_has_speed("Pentium II (Dixon)") == 0, "dixon speed");
    expect(plat_cpu_name_has_speed("Intel Pentium II") == 0, "brand speed");
    expect(plat_cpu_name_has_speed("80486") == 0, "486 speed");
    expect(plat_cpu_name_has_speed("DX-50") == 0, "dx-50 is not a unit");
    expect(plat_cpu_name_has_speed("Core i7-8700") == 0, "model digits");
    speed = plat_cpu_name_speed("Model (3.20GHz) 8-Core CPU", &end);
    expect(speed != NULL && end - speed == 7 && strncmp(speed, "3.20GHz", 7) == 0
               && *end == ')',
           "embedded speed can be moved without its surrounding text");
    speed = plat_cpu_name_speed("Pentium II @ 450 MHz", &end);
    expect(speed != NULL && strcmp(speed, "450 MHz") == 0 && *end == '\0',
           "measured DOS speed includes the number and unit");
    expect(plat_cpu_name_speed("Core i7-6700", NULL) == NULL,
           "model number does not supply a clock speed");

    expect(plat_cpu_mhz(0, ticks, per) == 0, "zero cycles");
    expect(plat_cpu_mhz(30000000ull, 0, per) == 0, "zero ticks");
    expect(plat_cpu_mhz(30000000ull, ticks, 0) == 0, "zero rate");
    expect(plat_cpu_mhz(30000000ull, per / 25ull, per) == 0, "under 50 ms");
    expect(plat_cpu_mhz(30000000ull, ticks, per) == 300, "300 MHz");
    expect(plat_cpu_mhz(30050000ull, ticks, per) == 301, "rounds up");
    expect(plat_cpu_mhz(30049999ull, ticks, per) == 300, "rounds down");
    expect(plat_cpu_mhz(15000000ull, per / 20ull, per) == 300, "50 ms sample");
    expect(plat_cpu_mhz(100000ull, ticks, per) == 1, "1 MHz");
    expect(plat_cpu_mhz(999900000ull, ticks, per) == 9999, "9999 MHz");
    expect(plat_cpu_mhz(1000000000ull, ticks, per) == 0, "10000 MHz rejected");
    expect(plat_cpu_loop_cycles(2) == 0, "286 has no loop");
    expect(plat_cpu_loop_cycles(3) == 12, "386 loop cycles");
    expect(plat_cpu_loop_cycles(4) == 5, "486 loop cycles");
    expect(plat_cpu_loop_cycles(5) == 0, "pentium uses the counter");
    /* 33 MHz 386: 275000 iterations of 12 cycles in 100 ms. */
    expect(plat_cpu_mhz(275000ull * 12ull, ticks, per) == 33, "33 MHz 386");
    /* 66 MHz 486: 1320000 iterations of 5 cycles in 100 ms. */
    expect(plat_cpu_mhz(1320000ull * 5ull, ticks, per) == 66, "66 MHz 486");

    strcpy(buf, "Pentium II (Dixon)");
    plat_cpu_append_mhz(buf, (int)sizeof(buf), 300);
    expect(strcmp(buf, "Pentium II (Dixon) @ 300 MHz") == 0, "append dixon");
    strcpy(buf, "Intel Pentium II");
    plat_cpu_append_mhz(buf, (int)sizeof(buf), 450);
    expect(strcmp(buf, "Intel Pentium II @ 450 MHz") == 0, "append brand");
    strcpy(buf, "Intel(R) Core(TM) i7-8700 CPU @ 3.20GHz");
    plat_cpu_append_mhz(buf, (int)sizeof(buf), 3200);
    expect(strcmp(buf, "Intel(R) Core(TM) i7-8700 CPU @ 3.20GHz") == 0,
           "brand speed stays");
    strcpy(buf, "Pentium II (Dixon)");
    plat_cpu_append_mhz(buf, 19, 300);
    expect(strcmp(buf, "Pentium II (Dixon)") == 0, "short buffer stays");
    plat_cpu_append_mhz(buf, (int)sizeof(buf), 0);
    expect(strcmp(buf, "Pentium II (Dixon)") == 0, "zero mhz stays");
    plat_cpu_append_mhz(buf, (int)sizeof(buf), -1);
    expect(strcmp(buf, "Pentium II (Dixon)") == 0, "negative mhz stays");
    buf[0] = '\0';
    plat_cpu_append_mhz(buf, (int)sizeof(buf), 300);
    expect(buf[0] == '\0', "empty name stays empty");
    plat_cpu_append_mhz(NULL, 16, 300);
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
    expect(access("dosroot/C/FINDER.LOG", F_OK) != 0, "logging off creates no file");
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
        expect(sscanf(line, "%lu ms: timed boot (%lu ms)%c", &elapsed, &duration, &tail)
                   == 3,
               "timestamp and duration");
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
expect_user(const char *arg, const char *want)
{
    char got[300];
    int e;

    e = plat_user_path(arg, got, (int)sizeof(got));
    if (e != 0 || strcmp(got, want) != 0) {
        fprintf(stderr, "fail: path '%s' -> '%s' (err %d), want '%s'\n",
                arg != NULL ? arg : "(null)", e == 0 ? got : "", e, want);
        g_fail = 1;
    }
}

static void
test_user_paths(void)
{
    char cwd[PLAT_PATH_N], tmp[] = "/tmp/finder-userpath-XXXXXX";
    char abs[PLAT_PATH_N], got[16], longname[280];
    int i;

    if (getcwd(cwd, sizeof(cwd)) == NULL || mkdtemp(tmp) == NULL) {
        expect(0, "user path sandbox");
        return;
    }
    if (chdir(tmp) != 0) {
        expect(0, "user path chdir");
        rmdir(tmp);
        return;
    }
    mkdir("dosroot", 0755);
    mkdir("dosroot/C", 0755);
    mkdir("dosroot/C/DESKTOP", 0755);
    mkdir("dosroot/D", 0755);
    mkdir("dosroot/D/WORK", 0755);
    if (plat_init_ex("dosroot") != 0) {
        expect(0, "user path sandbox init");
        goto done;
    }
    expect_user("C:/DESKTOP/NOTE.TXT", "C:/DESKTOP/NOTE.TXT");
    expect_user("c:\\DESKTOP\\NOTE.TXT", "C:/DESKTOP/NOTE.TXT");
    expect_user("c:/DESKTOP/./x/../NOTE.TXT", "C:/DESKTOP/NOTE.TXT");
    expect_user("C:/DESKTOP/", "C:/DESKTOP");
    expect_user("C:", "C:/");
    expect_user("C:DESKTOP", "C:/DESKTOP");
    expect_user("D:WORK", "D:/WORK");
    expect_user("\\DESKTOP", "C:/DESKTOP");
    expect_user("/DESKTOP", "C:/DESKTOP");
    expect_user("DESKTOP", "C:/DESKTOP");
    expect_user("DESKTOP/NOTE.TXT", "C:/DESKTOP/NOTE.TXT");
    expect_user(".\\DESKTOP", "C:/DESKTOP");
    expect_user(".", "C:/");
    expect_user("dosroot/C/DESKTOP", "C:/DESKTOP");
    expect_user("dosroot\\C\\DESKTOP", "C:/DESKTOP");
    expect_user("dosroot/C", "C:/");
    expect_user("dosroot/C/../../outside", "C:/outside");
    snprintf(abs, sizeof(abs), "%s/C/DESKTOP", plat_sandbox());
    expect_user(abs, "C:/DESKTOP");
    snprintf(abs, sizeof(abs), "%s/C/DESKTOP/../WELCOME.TXT", plat_sandbox());
    expect_user(abs, "C:/WELCOME.TXT");
    strcpy(got, "KEEP");
    expect(plat_user_path(NULL, got, (int)sizeof(got)) == PLAT_ERR_SANDBOX
               && strcmp(got, "KEEP") == 0,
           "null path is rejected");
    expect(plat_user_path("", got, (int)sizeof(got)) == PLAT_ERR_SANDBOX
               && strcmp(got, "KEEP") == 0,
           "empty path is rejected");
    expect(plat_user_path("C:/FOO", got, 4) == ENAMETOOLONG && strcmp(got, "KEEP") == 0,
           "a short buffer is left unchanged");
    for (i = 0; i < 256; i++) {
        longname[i] = 'a';
    }
    longname[256] = '\0';
    expect(plat_user_path(longname, got, (int)sizeof(got)) == ENAMETOOLONG,
           "an overlong relative name is rejected");

    if (chdir("dosroot/C/DESKTOP") != 0) {
        expect(0, "chdir desktop");
        goto done;
    }
    expect_user("NOTE.TXT", "C:/DESKTOP/NOTE.TXT");
    expect_user(".", "C:/DESKTOP");
    expect_user("..", "C:/");
    expect_user("..\\WELCOME.TXT", "C:/WELCOME.TXT");
    expect_user("\\", "C:/");
    expect_user("/SUB", "C:/SUB");
    expect_user("C:", "C:/DESKTOP");
    expect_user("C:\\", "C:/");
    expect_user("C:NOTE.TXT", "C:/DESKTOP/NOTE.TXT");
    expect_user("D:WORK", "D:/WORK");
    expect_user("D:", "D:/");

    if (chdir("../../D/WORK") != 0) {
        expect(0, "chdir work");
        goto done;
    }
    expect_user("FILE.TXT", "D:/WORK/FILE.TXT");
    expect_user("C:/DESKTOP", "C:/DESKTOP");
    expect_user("c:\\DESKTOP\\NOTE.TXT", "C:/DESKTOP/NOTE.TXT");
    expect_user("C:", "C:/");
    expect_user("D:", "D:/WORK");
    expect_user("D:FILE.TXT", "D:/WORK/FILE.TXT");
    expect_user("\\ROOT.TXT", "D:/ROOT.TXT");
    expect_user(".", "D:/WORK");

done:
    if (chdir(tmp) != 0) {
        expect(0, "user path cleanup dir");
    }
    unlink("dosroot/C.VOL");
    rmdir("dosroot/C/SYSTOOLS");
    rmdir("dosroot/C/DESKTOP");
    rmdir("dosroot/C");
    rmdir("dosroot/D/WORK");
    rmdir("dosroot/D");
    rmdir("dosroot");
    if (chdir(cwd) != 0) {
        expect(0, "restore user path cwd");
    }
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
    expect(
        plat_dos_path("c:\\Long folder name\\Long image filename.PNG", out, sizeof(out))
                == 0
            && strcmp(out, "C:/Long folder name/Long image filename.PNG") == 0,
        "DOS picture and Info paths preserve all components");
    expect(plat_dos_path("c:/Long folder/./discard/../Long image.PNG", out, sizeof(out))
                   == 0
               && strcmp(out, "C:/Long folder/Long image.PNG") == 0,
           "DOS dot and parent normalization retains long names");
    expect(plat_dos_path("C:/../../SHORT.TXT", out, sizeof(out)) == 0
               && strcmp(out, "C:/SHORT.TXT") == 0,
           "DOS parent stays at drive root");
    expect(plat_dos_path("C:/SHORT.TXT", out, sizeof(out)) == 0
               && strcmp(out, "C:/SHORT.TXT") == 0,
           "DOS 8.3 path unchanged");
    strcpy(input, "C:/");
    for (i = 0; i < 40; i++) {
        strcat(input, "a/");
    }
    strcat(input, "Long filename.TXT");
    expect(plat_dos_path(input, out, sizeof(out)) == 0 && strcmp(input, out) == 0,
           "DOS paths retain more than sixteen components");
    strcpy(input, "C:/");
    memset(input + 3, 'x', 255);
    input[258] = '\0';
    expect(plat_dos_path(input, out, sizeof(out)) == 0 && strcmp(input, out) == 0,
           "DOS maximum component is not shortened");
    input[258] = 'x';
    input[259] = '\0';
    expect(plat_dos_path(input, out, sizeof(out)) == ENAMETOOLONG,
           "DOS overlong component is rejected");
    strcpy(input, "C:/a/");
    memset(input + 5, 'x', 254);
    input[259] = '\0';
    expect(plat_dos_path(input, out, sizeof(out)) == 0 && strcmp(input, out) == 0,
           "DOS 259-character joined path fits");
    input[259] = 'x';
    input[260] = '\0';
    expect(plat_dos_path(input, out, sizeof(out)) == ENAMETOOLONG,
           "DOS 260-character path rejected even with large caller buffer");
    strcpy(shortout, "unchanged");
    expect(plat_dos_path("C:/Long filename.TXT", shortout, sizeof(shortout))
                   == ENAMETOOLONG
               && strcmp(shortout, "unchanged") == 0,
           "DOS small output buffer fails without truncated path");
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
burn_ms(unsigned long ms)
{
    unsigned long start;

    start = plat_msec();
    while (plat_msec() - start < ms) {
    }
}

static void
test_perf(void)
{
    PerfSnap snap;
    PerfPassTotals before, after;
    char rows[8][PERF_ROW];
    unsigned long loop_last;
    int n;

    perf_pass_totals(&before);
    perf_pass_record(PASS_POLL, 10, 12);
    perf_pass_record(PASS_WAIT, 12, 30);
    perf_pass_record(PASS_IDLE, 30, 25);
    perf_pass_record(PASS_WORK, ~0ul - 2, 1);
    perf_pass_totals(&after);
    expect(after.polls - before.polls == 1 && after.waits - before.waits == 1
               && after.ms[PASS_POLL] - before.ms[PASS_POLL] == 2
               && after.ms[PASS_WAIT] - before.ms[PASS_WAIT] == 18,
           "overdue input polls are separate from scheduled waits");
    expect(after.ms[PASS_IDLE] == before.ms[PASS_IDLE]
               && after.ms[PASS_WORK] - before.ms[PASS_WORK] == 4,
           "pass timer rejects backwards samples and handles rollover");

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
    expect(row_has(rows, n, "Copy 20 ms 1000B"), "last file operation stays");
    expect(row_has(rows, n, "Pic read 12"), "picture read stays");
    expect(row_has(rows, n, "Loop 0 peak 0"), "the loop line starts at zero");

    perf_set(0);
    perf_loop_begin();
    perf_loop_end();
    perf_snap(&snap);
    expect(snap.frame[PERF_LOOP].last == 0 && snap.frame[PERF_LOOP].peak == 0,
           "an off meter does not time a pass");

    perf_set(1);
    perf_loop_begin();
    perf_loop_pause();
    burn_ms(80);
    perf_loop_resume();
    perf_loop_end();
    perf_snap(&snap);
    expect(snap.frame[PERF_LOOP].last < 40, "a paused wait stays out of the pass");

    perf_loop_begin();
    burn_ms(80);
    perf_loop_end();
    perf_snap(&snap);
    expect(snap.frame[PERF_LOOP].last >= 60, "loop work is timed");
    expect(snap.frame[PERF_LOOP].peak >= snap.frame[PERF_LOOP].last,
           "the loop peak follows the pass");

    perf_loop_begin();
    perf_loop_end();
    perf_snap(&snap);
    expect(snap.frame[PERF_LOOP].last < 40, "a fast pass replaces the sample");
    expect(snap.frame[PERF_LOOP].peak >= 60, "a fast pass keeps the peak");

    perf_loop_begin();
    perf_loop_begin();
    burn_ms(80);
    perf_loop_end();
    perf_snap(&snap);
    expect(snap.frame[PERF_LOOP].last >= 60, "a nested pass records itself");
    perf_loop_pause();
    burn_ms(80);
    perf_loop_resume();
    perf_loop_end();
    perf_snap(&snap);
    expect(snap.frame[PERF_LOOP].last < 40, "the outer pass leaves out the nested one");
    expect(snap.frame[PERF_LOOP].peak >= 60, "the nested pass keeps the peak");

    loop_last = snap.frame[PERF_LOOP].last;
    perf_frame_reset();
    perf_snap(&snap);
    expect(snap.frame[PERF_LOOP].last == loop_last,
           "a frame reset keeps the loop sample");
    expect(snap.frame[PERF_LOOP].peak >= 60, "a frame reset keeps the loop peak");
    n = perf_format(rows, 8);
    expect(row_has(rows, n, "Loop "), "the panel shows the loop pass");

    perf_loop_begin();
    perf_set(0);
    perf_loop_end();
    perf_set(1);
    perf_snap(&snap);
    expect(snap.frame[PERF_LOOP].last == 0, "turning off drops an open loop pass");

    perf_begin(PERF_DISPATCH);
    perf_set(0);
    perf_end(PERF_DISPATCH);
    perf_set(1);
    perf_snap(&snap);
    expect(snap.frame[PERF_DISPATCH].last == 0, "turning off drops an open span");
    expect(snap.task[PERF_TASK_FILE].seen == 0, "turning on clears old tasks");
    perf_set(0);
}

static unsigned long sample_app_bytes;

static int
sample_mem_apps(MemAppUsage *out, int max)
{
    if (max == 0 || !sample_app_bytes) return 0;
    strcpy(out[0].name, "Sample app");
    out[0].bytes = sample_app_bytes;
    return 1;
}

static void
test_mem_meter(void)
{
    MemSnap snap;
    MemAppUsage usage;
    char rows[4][PERF_ROW];
    int n;

    mem_set(0);
    expect(mem_switch(NULL) == 0, "null switch is off");
    expect(mem_switch("--mem") == 1, "--mem turns the meter on");
    expect(mem_switch("--MEM") == 1, "the switch ignores case");
    expect(mem_switch("--memory") == 0, "a longer switch is left alone");
    expect(mem_switch("/mem") == 0, "the DOS switch is not accepted here");
    expect(mem_note(1536) == 0, "a note while off is ignored");
    mem_snap(&snap);
    expect(!snap.on && !snap.seen, "the meter starts off");
    expect(mem_format(rows, 4) == 0, "off formats no row");
    mem_snap(NULL);
    expect(mem_format(NULL, 4) == 0, "a missing row buffer formats nothing");

    mem_set(1);
    expect(mem_format(rows, 4) == 0, "a new meter waits for a sample");
    expect(mem_note(1536) == 1, "the first sample is a change");
    mem_snap(&snap);
    expect(snap.on && snap.seen, "the meter has a sample");
    expect(snap.used_k == 1536ul && snap.peak_k == 1536ul, "peak starts at the sample");
    n = mem_format(rows, 4);
    expect(n == 1, "the panel is one row");
    expect(row_has(rows, n, "Memory 1.50 MB (1536KB)"),
           "scaled memory and exact kilobytes");
    expect(row_has(rows, n, "peak 1.50 MB (1536KB)"), "the first peak matches");
    expect(mem_note(1536) == 0, "the same total does not redraw");

    expect(mem_note(2048) == 1, "growth is a change");
    n = mem_format(rows, 4);
    expect(row_has(rows, n, "Memory 2.00 MB (2048KB)"), "two megabytes");
    expect(row_has(rows, n, "peak 2.00 MB (2048KB)"), "the peak follows growth");

    expect(mem_note(512) == 1, "a drop is a change");
    mem_snap(&snap);
    expect(snap.used_k == 512ul && snap.peak_k == 2048ul, "a drop keeps the peak");
    n = mem_format(rows, 4);
    expect(row_has(rows, n, "Memory 512.00 KB (512KB)"),
           "a smaller total stays in kilobytes");
    expect(row_has(rows, n, "peak 2.00 MB (2048KB)"),
           "the peak line keeps the high total");
    expect(mem_format(rows, 0) == 0, "no room formats nothing");

    mem_set(1);
    mem_snap(&snap);
    expect(snap.peak_k == 2048ul, "setting the meter on again keeps the peak");
    mem_set(0);
    mem_set(1);
    mem_snap(&snap);
    expect(snap.on && !snap.seen && snap.peak_k == 0, "turning on clears the peak");
    expect(mem_sample() == 1, "a live sample fills the meter");
    mem_snap(&snap);
    expect(snap.seen && snap.used_k == snap.peak_k,
           "the live peak starts at the sample");
    n = mem_format(rows, 4);
    expect(n == 1 && row_has(rows, n, "Memory ") && row_has(rows, n, "KB)"),
           "a live sample formats a row");
    mem_set_app_reader(sample_mem_apps);
    sample_app_bytes = 16 * 1024 + 512;
    mem_set(0);
    expect(mem_read_apps(&usage, 1) == 1 && usage.bytes == sample_app_bytes
               && strcmp(usage.name, "Sample app") == 0,
           "About can read app attribution while the meter is off");
    expect(mem_shared_k(512, &usage, 1) == 496 && mem_shared_k(1, &usage, 1) == 0,
           "shared memory uses the meter's KiB rounding and clamps at zero");
    expect(mem_format(rows, 4) == 0, "reading app usage leaves the meter off");
    mem_set(1);
    expect(mem_sample() == 1, "an attributed app changes the meter");
    mem_note(512);
    n = mem_format(rows, 4);
    expect(n == 3 && row_has(rows, n, "Finder and shared  496 KiB")
               && row_has(rows, n, "Sample app  16.5 KiB"),
           "the breakdown shows the app and subtracts it from the shared reading");
    sample_app_bytes = 0;
    expect(mem_sample() == 1 && mem_format(rows, 4) == 2,
           "removing the app keeps the shared line");
    mem_set_app_reader(NULL);
    mem_set(0);
    expect(mem_sample() == 0, "sampling while off does nothing");
}

static void
test_dosbox_rescan(void)
{
    expect(plat_dosbox_rescan('C') == 0, "linux has no rescan program");
    expect(plat_dosbox_rescan(0) == 0, "linux does not spawn for a bad drive");
    expect(plat_dosbox_rescan('C') == 0, "a second call still does not spawn");
}

static void
test_startup_switches(void)
{
    expect(debug_redraw_switch(NULL) == 0, "null redraw switch is off");
    expect(debug_redraw_switch("--debug-redraw") == 1, "--debug-redraw");
    expect(debug_redraw_switch("--DEBUG-REDRAW") == 1, "redraw switch ignores case");
    expect(debug_redraw_switch("--debug-redraws") == 0,
           "redraw switch matches the whole argument");
    expect(debug_redraw_switch("/debug-redraw") == 0, "slash redraw is DOS only");
    expect(about_switch(NULL) == 0, "null about switch is off");
    expect(about_switch("--about") == 1, "--about opens About");
    expect(about_switch("--ABOUT") == 1, "about switch ignores case");
    expect(about_switch("--aboutx") == 0, "about switch matches the whole argument");
    expect(about_switch("/about") == 0, "slash about is DOS only");
}

int
main(void)
{
    test_log();
    test_perf();
    test_mem_meter();
    test_startup_switches();
    test_dosbox_rescan();
    test_dos_version();
    test_dos_paths();
    test_user_paths();
    test_cpu_label();
    test_cpu_name();
    test_cpu_fallback_names();
    test_cpu_speed();
    test_bios_ram();
    test_mem();
    if (g_fail) {
        return 1;
    }
    printf("plat info ok\n");
    return 0;
}
