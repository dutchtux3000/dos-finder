/* Standalone DOS experiment. Both actions can stop the machine running DOS. */
#include <conio.h>
#include <dos.h>
#include <dpmi.h>
#include <pc.h>
#include <process.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int flush_disks(void);

static void
trace(const char *format, ...)
{
    FILE *log;
    va_list args;

    log = fopen("POWER.LOG", "a");
    if (log == NULL) return;
    va_start(args, format);
    vfprintf(log, format, args);
    va_end(args);
    fclose(log);
}

static int
apm_call(__dpmi_regs *regs, unsigned ax, unsigned bx, unsigned cx, int record)
{
    int status;

    memset(regs, 0, sizeof(*regs));
    regs->x.ax = ax;
    regs->x.bx = bx;
    regs->x.cx = cx;
    status = __dpmi_int(0x15, regs);
    if (record) {
        trace("APM %04X %04X %04X: DPMI=%d CF=%u AX=%04X BX=%04X CX=%04X\n", ax, bx, cx,
              status, regs->x.flags & 1u, regs->x.ax, regs->x.bx, regs->x.cx);
    }
    if (status != 0) return -1;
    if (!(regs->x.flags & 1)) return 0;
    return regs->h.ah ? regs->h.ah : -1;
}

static int
try_power_off(void)
{
    __dpmi_regs regs;
    unsigned version, flags;
    int enabled, engaged, connect, ready, flushed;

    if (apm_call(&regs, 0x5300, 0, 0, 1) != 0 || regs.x.bx != 0x504d
        || regs.x.ax < 0x0101) {
        return 0;
    }
    version = regs.x.ax >= 0x0102 ? 0x0102 : 0x0101;
    flags = regs.x.cx;
    connect = apm_call(&regs, 0x5301, 0, 0, 1);
    if (connect != 0 && connect != 2) return 0;
    enabled = engaged = 0;
    if (connect == 2) {
        /* Use an active real-mode connection without changing its settings. */
        ready = !(flags & 0x18);
    } else {
        ready = apm_call(&regs, 0x530e, 0, version, 1) == 0 && regs.x.ax >= 0x0101;
        if (!ready && version == 0x0102) {
            ready = apm_call(&regs, 0x530e, 0, 0x0101, 1) == 0 && regs.x.ax >= 0x0101;
        }
        if (ready && (flags & 0x08)) {
            enabled = apm_call(&regs, 0x5308, 1, 1, 1) == 0;
            ready = enabled;
        }
        if (ready && (flags & 0x10)) {
            engaged = apm_call(&regs, 0x530f, 1, 1, 1) == 0;
            ready = engaged;
        }
    }
    flushed = 1;
    if (ready) {
        trace("Requesting APM Off\n");
        flushed = flush_disks();
        if (flushed) apm_call(&regs, 0x5307, 1, 3, 1);
    }
    if (engaged) apm_call(&regs, 0x530f, 1, 0, 1);
    if (enabled) apm_call(&regs, 0x5308, 1, 0, 1);
    if (connect == 0) apm_call(&regs, 0x5304, 0, 0, 1);
    return flushed ? 0 : -1;
}

static int
flush_disks(void)
{
    __dpmi_regs regs = {0};

    regs.h.ah = 0x0d;
    if (__dpmi_int(0x21, &regs) != 0) return 0;

    memset(&regs, 0, sizeof(regs));
    regs.x.ax = 0x4a10;
    regs.x.cx = 0xebab;
    if (__dpmi_int(0x2f, &regs) != 0) return 0;
    if (regs.x.ax == 0xbabe) {
        memset(&regs, 0, sizeof(regs));
        regs.x.ax = 0x4a10;
        regs.x.bx = 1;
        if (__dpmi_int(0x2f, &regs) != 0) return 0;
    }
    return 1;
}

static int
find_piix4(unsigned *bdf)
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
    if (__dpmi_int(0x1a, &regs) != 0 || (regs.x.flags & 1) || regs.h.ah) return 0;
    *bdf = regs.x.bx;
    return 1;
}

static int
try_reboot(void)
{
    int elapsed;
    unsigned bdf;

    if (find_piix4(&bdf)) {
        trace("Requesting PIIX4 hard reset at PCI %02X:%02X.%u\n", bdf >> 8,
              (bdf >> 3) & 31, bdf & 7);
        if (!flush_disks()) return -1;
        /* CF9 is a chipset-specific reset port. Bit 2 triggers on a rising edge. */
        outportb(0xcf9, 0x02);
        delay(1);
        outportb(0xcf9, 0x06);
        delay(1000);
        trace("PIIX4 reset returned\n");
    }
    trace("Requesting 8042 reset\n");
    if (!flush_disks()) return -1;
    for (elapsed = 0; elapsed < 250; elapsed++) {
        if (!(inportb(0x64) & 2)) {
            outportb(0x64, 0xfe);
            delay(1000);
            trace("8042 reset returned\n");
            return 0;
        }
        delay(1);
    }
    trace("8042 input buffer stayed busy\n");
    return 0;
}

static int
try_acpi(char *helper)
{
    char *args[] = {helper, "ACPIOFF", NULL};
    int result;

    trace("Requesting ACPI S5 through %s\n", helper);
    if (!flush_disks()) return -1;
    result = spawnv(P_WAIT, helper, args);
    trace("ACPI helper returned %d\n", result);
    return 0;
}

static void
show_info(void)
{
    __dpmi_regs regs;
    unsigned bdf;
    int status;

    status = apm_call(&regs, 0x5300, 0, 0, 0);
    printf("APM installation: status=%d AX=%04X BX=%04X CX=%04X\n", status, regs.x.ax,
           regs.x.bx, regs.x.cx);
    if (find_piix4(&bdf)) {
        printf("Intel 8086:7110 present at PCI %02X:%02X.%u\n", bdf >> 8,
               (bdf >> 3) & 31, bdf & 7);
    } else {
        puts("Intel 8086:7110 not found through PCI BIOS");
    }
}

static void
show_screen(const char *message, const char *action)
{
    textbackground(BLACK);
    textcolor(LIGHTGRAY);
    clrscr();
    gotoxy(1 + (80 - (int)strlen(message)) / 2, 12);
    cputs(message);
    if (action != NULL) {
        gotoxy(1 + (80 - (int)strlen(action)) / 2, 14);
        cputs(action);
    }
}

int
main(int argc, char **argv)
{
    int shutdown, acpi_only, key;
    const char *message;

    if (argc == 2 && strcmp(argv[1], "--info") == 0) {
        show_info();
        return 0;
    }
    shutdown = argc >= 2 && strcmp(argv[1], "--shutdown") == 0;
    acpi_only = argc == 3 && strcmp(argv[1], "--acpi") == 0;
    if ((!shutdown && !acpi_only && (argc != 2 || strcmp(argv[1], "--reboot")))
        || argc > 3) {
        fputs("Usage: POWERCHK --info | --reboot | --shutdown [FDAPM.COM]\n"
              "       POWERCHK --acpi FDAPM.COM\n",
              stderr);
        return 2;
    }
    trace("\nPOWERCHK %s\n", argv[1]);
    signal(SIGINT, SIG_IGN);
    textmode(C80);
    _setcursortype(_NOCURSOR);
    show_screen("Flushing disk buffers...", NULL);
    if (!flush_disks()) {
        goto flush_failed;
    }
    if (shutdown || acpi_only) {
        show_screen("Powering off...", NULL);
        if ((!acpi_only && try_power_off() != 0)
            || (argc == 3 && try_acpi(argv[2]) != 0)) {
            goto flush_failed;
        }
        trace("Waiting for manual power-off or reboot\n");
        if (!flush_disks()) goto flush_failed;
        message = "It is now safe to turn off your computer.";
    } else {
        show_screen("Rebooting...", NULL);
        if (try_reboot() != 0) goto flush_failed;
        message = "Automatic reboot failed.";
    }
    do {
        key = kbhit() ? getch() : -1;
        if (key == 0) getch();
    } while (key != -1);
    for (;;) {
        show_screen(message, "Press R to reboot.");
        key = getch();
        if (key == 0) {
            getch();
        } else if (key == 'r' || key == 'R') {
            show_screen("Rebooting...", NULL);
            if (try_reboot() != 0) goto flush_failed;
            if (shutdown || acpi_only) {
                if (!flush_disks()) goto flush_failed;
            } else {
                message = "Automatic reboot failed.";
            }
        }
    }

flush_failed:
    _setcursortype(_NORMALCURSOR);
    show_screen("Cannot flush disk buffers.", NULL);
    gotoxy(1, 25);
    return 1;
}
