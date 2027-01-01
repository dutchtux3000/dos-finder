/* DOS-only check for the INT 15h keyboard intercept.
 * A real BIOS calls AH=4Fh with the scan code before it drops
 * Ctrl+0, Ctrl+1, Ctrl+3, Ctrl+4, Ctrl+[, and Ctrl+]. This drives
 * that call. */
#include <stdio.h>
#include <string.h>
#include <dpmi.h>
#include <go32.h>
#include <pc.h>
#include <sys/farptr.h>
#include <sys/movedata.h>
#include "platform/kbd_dos.h"
#include "kbdhook_bytes.h"

static int g_fails;
static FILE *g_out;
static unsigned char g_flags;

static void
note(const char *msg)
{
    fputs(msg, g_out);
    fputc('\n', g_out);
    fflush(g_out);
}

static void
set_flags(unsigned char flags)
{
    _farpokeb(_dos_ds, 0x417, flags);
}

static int
buf_count(void)
{
    unsigned short head, tail, start, end, n;

    head = _farpeekw(_dos_ds, 0x41a);
    tail = _farpeekw(_dos_ds, 0x41c);
    start = _farpeekw(_dos_ds, 0x480);
    end = _farpeekw(_dos_ds, 0x482);
    if (end <= start || (unsigned)(end - start) > 64) {
        return -1;
    }
    if (tail >= head) {
        n = (unsigned short)(tail - head);
    } else {
        n = (unsigned short)((end - head) + (tail - start));
    }
    return (int)(n / 2);
}

static int
buf_capacity(void)
{
    unsigned short start, end;

    start = _farpeekw(_dos_ds, 0x480);
    end = _farpeekw(_dos_ds, 0x482);
    if (end <= start) {
        return -1;
    }
    return (int)((end - start) / 2) - 1;
}

static void
drain(void)
{
    int guard;

    guard = 64;
    while (kbhit() && guard-- > 0) {
        (void)getkey();
    }
}

static int
call_15(unsigned char ah, unsigned char al, unsigned short *ax, int *cf)
{
    __dpmi_regs r;

    memset(&r, 0, sizeof r);
    r.h.ah = ah;
    r.h.al = al;
    if (__dpmi_int(0x15, &r) != 0) {
        return -1;
    }
    *ax = r.x.ax;
    *cf = (r.x.flags & 1) ? 1 : 0;
    return 0;
}

/* Simulate the BIOS keyboard intercept without replacing any live vector.
 * The previous handler returns its entry flags in DX (pushf, pop dx, iret). */
static void
check_scan_chain(void)
{
    static const unsigned char previous[] = {0x9c, 0x5a, 0xcf};
    static const unsigned char scans[] = {0x1d, 0x9d, 0xe0, 0x14, 0x94, 0x2a,
                                          0xaa, 0x1e, 0x9e, 0x39, 0xb9};
    __dpmi_regs regs;
    unsigned long base;
    unsigned i;
    int seg, sel;

    seg = __dpmi_allocate_dos_memory(
        (sizeof(kbd_hook_stub) + sizeof(previous) + 15) / 16, &sel);
    if (seg < 0) {
        note("FAIL allocate keyboard hook test");
        g_fails++;
        return;
    }
    base = (unsigned long)seg << 4;
    dosmemput(kbd_hook_stub, sizeof(kbd_hook_stub), base);
    dosmemput(previous, sizeof(previous), base + sizeof(kbd_hook_stub));
    _farpokew(_dos_ds, base + KBD_HOOK_OLDVEC, sizeof(kbd_hook_stub));
    _farpokew(_dos_ds, base + KBD_HOOK_OLDVEC + 2, seg);
    for (i = 0; i < sizeof(scans); i++) {
        memset(&regs, 0, sizeof(regs));
        regs.x.cs = seg;
        regs.x.ip = KBD_HOOK_ENTRY;
        regs.x.ax = 0x4f00 | scans[i];
        regs.x.flags = 1;
        if (__dpmi_simulate_real_mode_procedure_iret(&regs) || !(regs.x.dx & 1)
            || regs.x.ax != (0x4f00 | scans[i])) {
            note("FAIL keyboard chain lost scan or carry");
            g_fails++;
            break;
        }
    }
    if (i == sizeof(scans)) {
        note("ok Ctrl, prefix, T, Shift, A and Space preserve scan and carry");
    }
    __dpmi_free_dos_memory(sel);
}

static void
expect_key(unsigned char scan, int want)
{
    unsigned short ax;
    int cf, key;
    char line[80];

    set_flags(0x04);
    drain();
    if (call_15(0x4f, scan, &ax, &cf) != 0) {
        sprintf(line, "FAIL int15 scan %02X", scan);
        note(line);
        g_fails++;
        return;
    }
    if (cf != 0) {
        sprintf(line, "FAIL carry still set for scan %02X", scan);
        note(line);
        g_fails++;
    }
    if (!kbhit()) {
        sprintf(line, "FAIL no key for scan %02X", scan);
        note(line);
        g_fails++;
        return;
    }
    key = getkey();
    if (key != want) {
        sprintf(line, "FAIL scan %02X key %04X want %04X", scan, (unsigned)key,
                (unsigned)want);
        note(line);
        g_fails++;
        return;
    }
    sprintf(line, "ok scan %02X key %04X", scan, (unsigned)key);
    note(line);
}

static void
expect_none(unsigned char flags, unsigned char scan, const char *why)
{
    unsigned short ax;
    int cf, before, after;
    char line[96];

    set_flags(flags);
    drain();
    before = buf_count();
    if (call_15(0x4f, scan, &ax, &cf) != 0) {
        sprintf(line, "FAIL int15 %s", why);
        note(line);
        g_fails++;
        return;
    }
    after = buf_count();
    if (after != before || kbhit()) {
        sprintf(line, "FAIL %s inserted a key (%d -> %d)", why, before, after);
        note(line);
        g_fails++;
        drain();
        return;
    }
    sprintf(line, "ok %s", why);
    note(line);
}

static void
expect_full(void)
{
    unsigned short ax;
    int cf, i, count, cap;
    char line[80];

    set_flags(0x04);
    drain();
    cap = buf_capacity();
    if (cap < 8 || cap > 32) {
        sprintf(line, "FAIL buffer capacity %d", cap);
        note(line);
        g_fails++;
        return;
    }
    for (i = 0; i < cap + 8; i++) {
        if (call_15(0x4f, 0x0b, &ax, &cf) != 0) {
            note("FAIL int15 while filling");
            g_fails++;
            drain();
            return;
        }
    }
    count = buf_count();
    if (count != cap) {
        sprintf(line, "FAIL full buffer held %d, capacity %d", count, cap);
        note(line);
        g_fails++;
    } else {
        sprintf(line, "ok full buffer held %d", count);
        note(line);
    }
    drain();
    if (kbhit() || buf_count() != 0) {
        note("FAIL buffer did not drain");
        g_fails++;
        drain();
    }
}

int
main(void)
{
    unsigned short before, after;
    int cf;

    g_out = fopen("KBD.OUT", "w");
    if (g_out == NULL) {
        return 1;
    }
    note("started");
    g_flags = _farpeekb(_dos_ds, 0x417);
    g_fails = 0;
    check_scan_chain();
    drain();
    if (call_15(0x88, 0, &before, &cf) != 0) {
        note("FAIL int15 AH=88 before hook");
        g_fails++;
    }
    plat_kbd_hook_install();
    if (call_15(0x88, 0, &after, &cf) != 0 || before != after) {
        note("FAIL int15 AH=88 changed");
        g_fails++;
    } else {
        note("ok int15 AH=88 chained");
    }

    expect_key(0x0b, 0x010b);
    expect_key(0x02, 0x0102);
    expect_key(0x04, 0x0104);
    expect_key(0x05, 0x0105);
    expect_key(0x06, 0x0106);
    expect_key(0x07, 0x0107);
    expect_key(0x08, 0x0108);
    expect_key(0x09, 0x0109);
    expect_key(0x0a, 0x010a);
    expect_key(0x1a, 0x01d0);
    expect_key(0x1b, 0x01d1);
    expect_none(0x04, 0x03, "ctrl+2 left for the BIOS");
    expect_none(0x00, 0x1a, "[ without ctrl");
    expect_none(0x05, 0x1a, "ctrl+shift+[");
    expect_none(0x04, 0x9a, "break of the [ key");
    expect_none(0x00, 0x02, "1 without ctrl");
    expect_none(0x05, 0x02, "ctrl+shift+1");
    expect_none(0x0c, 0x02, "ctrl+alt+1");
    expect_none(0x04, 0x82, "break of the 1 key");
    expect_none(0x04, 0x1e, "ctrl+A scan");
    expect_full();

    set_flags(g_flags);
    drain();
    plat_kbd_hook_remove();
    if (g_fails == 0) {
        note("RESULT OK");
    } else {
        note("RESULT FAIL");
    }
    fclose(g_out);
    return g_fails == 0 ? 0 : 1;
}
