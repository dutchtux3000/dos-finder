#ifndef FINDER_KBD_DOS_H
#define FINDER_KBD_DOS_H

/* Real-mode INT 15h AH=4Fh hook. BIOS drops Ctrl+0, Ctrl+1, Ctrl+3,
 * and Ctrl+4. Install stores those scans as ASCII 0, the same form
 * Ctrl+2 already has. Safe to call more than once. */
void plat_kbd_hook_install(void);
void plat_kbd_hook_remove(void);

#endif
