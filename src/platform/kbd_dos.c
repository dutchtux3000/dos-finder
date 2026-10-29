#include <stdlib.h>
#include <string.h>
#include <dpmi.h>
#include <go32.h>
#include <sys/movedata.h>
#include "platform/kbd_dos.h"
#include "kbdhook_bytes.h"

/* Conventional-memory copy of the stub. -1 means it is not installed. */
static int g_seg = -1;
static int g_sel;
static unsigned short g_old_off;
static unsigned short g_old_seg;

void
plat_kbd_hook_remove(void)
{
    __dpmi_raddr old;

    if (g_seg < 0) {
        return;
    }
    old.offset16 = g_old_off;
    old.segment = g_old_seg;
    __dpmi_set_real_mode_interrupt_vector(0x15, &old);
    __dpmi_free_dos_memory(g_sel);
    g_seg = -1;
}

void
plat_kbd_hook_install(void)
{
    __dpmi_raddr old, neu;
    unsigned char stub[sizeof kbd_hook_stub];
    int sel, seg, paras;

    if (g_seg >= 0) {
        return;
    }
    if (__dpmi_get_real_mode_interrupt_vector(0x15, &old) != 0) {
        return;
    }
    memcpy(stub, kbd_hook_stub, sizeof stub);
    stub[KBD_HOOK_OLDVEC] = (unsigned char)(old.offset16 & 0xff);
    stub[KBD_HOOK_OLDVEC + 1] = (unsigned char)((old.offset16 >> 8) & 0xff);
    stub[KBD_HOOK_OLDVEC + 2] = (unsigned char)(old.segment & 0xff);
    stub[KBD_HOOK_OLDVEC + 3] = (unsigned char)((old.segment >> 8) & 0xff);
    paras = ((int)sizeof stub + 15) / 16;
    seg = __dpmi_allocate_dos_memory(paras, &sel);
    if (seg < 0) {
        return;
    }
    dosmemput(stub, sizeof stub, (unsigned long)seg * 16ul);
    neu.offset16 = (unsigned short)KBD_HOOK_ENTRY;
    neu.segment = (unsigned short)seg;
    if (__dpmi_set_real_mode_interrupt_vector(0x15, &neu) != 0) {
        __dpmi_free_dos_memory(sel);
        return;
    }
    g_old_off = old.offset16;
    g_old_seg = old.segment;
    g_sel = sel;
    g_seg = seg;
    /* exit() and Ctrl-Break's SIGINT both run this. plat_shutdown does too. */
    atexit(plat_kbd_hook_remove);
}
