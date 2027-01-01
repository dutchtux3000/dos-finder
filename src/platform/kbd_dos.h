#ifndef FINDER_KBD_DOS_H
#define FINDER_KBD_DOS_H

/* Real-mode INT 15h AH=4Fh hook. Normalize Ctrl+digit chords.
 * The hook stores digit scans as ASCII 0, the same form
 * Ctrl+2 already has. Safe to call more than once. */
void plat_kbd_hook_install(void);
void plat_kbd_hook_remove(void);

#endif
