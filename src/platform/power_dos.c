#include <dos.h>
#include <dpmi.h>
#include <fcntl.h>
#include <pc.h>
#include <process.h>
#include <string.h>
#include <unistd.h>
#include "platform/power_dos.h"

static int
apm_call(__dpmi_regs *regs, unsigned ax, unsigned bx, unsigned cx)
{
    memset(regs, 0, sizeof(*regs));
    regs->x.ax = ax;
    regs->x.bx = bx;
    regs->x.cx = cx;
    if (__dpmi_int(0x15, regs) != 0) return -1;
    if (!(regs->x.flags & 1)) return 0;
    return regs->h.ah ? regs->h.ah : -1;
}

static int
negotiate_apm(__dpmi_regs *regs, unsigned version)
{
    if (version >= 0x0102 && apm_call(regs, 0x530e, 0, 0x0102) == 0
        && regs->x.ax >= 0x0101) {
        return 1;
    }
    return apm_call(regs, 0x530e, 0, 0x0101) == 0 && regs->x.ax >= 0x0101;
}

static void
try_apm(void)
{
    __dpmi_regs regs;
    unsigned version, flags;
    int connect, ready, enabled, engaged;

    if (apm_call(&regs, 0x5300, 0, 0) != 0 || regs.x.bx != 0x504d
        || regs.x.ax < 0x0101) {
        return;
    }
    version = regs.x.ax;
    flags = regs.x.cx;
    connect = apm_call(&regs, 0x5301, 0, 0);
    if (connect == 2) {
        /* A resident driver's real-mode connection can already accept Off. */
        if (!(flags & 0x18)) apm_call(&regs, 0x5307, 1, 3);
        return;
    }
    if (connect != 0) return;
    enabled = engaged = 0;
    ready = negotiate_apm(&regs, version);
    if (ready && (flags & 0x08)) {
        enabled = apm_call(&regs, 0x5308, 1, 1) == 0;
        ready = enabled;
    }
    if (ready && (flags & 0x10)) {
        engaged = apm_call(&regs, 0x530f, 1, 1) == 0;
        ready = engaged;
    }
    if (ready) apm_call(&regs, 0x5307, 1, 3);
    if (engaged) apm_call(&regs, 0x530f, 1, 0);
    if (enabled) apm_call(&regs, 0x5308, 1, 0);
    apm_call(&regs, 0x5304, 0, 0);
}

static int
try_acpi(const char *helper)
{
    char *args[] = {(char *)helper, "ACPIOFF", NULL};
    int out, err, sink, result;

    /* Keep helper diagnostics off the graphic screen. ACPIOFF requests S5
     * only. A returned exit status, even zero, means the system is still on. */
    out = dup(STDOUT_FILENO);
    err = dup(STDERR_FILENO);
    sink = open("NUL", O_WRONLY);
    result = 0;
    if (out >= 0 && err >= 0 && sink >= 0 && dup2(sink, STDOUT_FILENO) >= 0
        && dup2(sink, STDERR_FILENO) >= 0) {
        result = plat_power_flush();
        if (result == 0) spawnv(P_WAIT, helper, args);
    }
    if (sink >= 0) close(sink);
    if (out >= 0) {
        dup2(out, STDOUT_FILENO);
        close(out);
    }
    if (err >= 0) {
        dup2(err, STDERR_FILENO);
        close(err);
    }
    return result;
}

int
plat_power_off(const char *helper)
{
    if (plat_power_flush() != 0) return -1;
    try_apm();
    return helper != NULL ? try_acpi(helper) : 0;
}

static int
has_piix4(void)
{
    __dpmi_regs regs = {0};

    regs.x.ax = 0xb101;
    if (__dpmi_int(0x1a, &regs) != 0 || (regs.x.flags & 1) || regs.h.ah
        || regs.d.edx != 0x20494350UL) {
        return 0;
    }
    memset(&regs, 0, sizeof(regs));
    regs.x.ax = 0xb102;
    regs.x.dx = 0x8086;
    regs.x.cx = 0x7110;
    return __dpmi_int(0x1a, &regs) == 0 && !(regs.x.flags & 1) && regs.h.ah == 0;
}

int
plat_power_reboot(void)
{
    int elapsed;

    if (plat_power_flush() != 0) return -1;
    if (has_piix4()) {
        /* The detected Intel southbridge supplies a full system reset. */
        outportb(0xcf9, 0x02);
        delay(1);
        outportb(0xcf9, 0x06);
        delay(1000);
    }
    for (elapsed = 0; elapsed < 250; elapsed++) {
        if (!(inportb(0x64) & 2)) {
            outportb(0x64, 0xfe);
            delay(1000);
            break;
        }
        delay(1);
    }
    return 0;
}
