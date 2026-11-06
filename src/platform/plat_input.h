#ifndef FINDER_PLAT_INPUT_H
#define FINDER_PLAT_INPUT_H

/* Configure BIOS repeat on DOS; a no-op where UI filters host repeats.
 * Rate zero requests the fastest hardware rate. Delay is milliseconds. */
void plat_keyboard_repeat(int delay, int rate);
int plat_keyboard_repeat_is_hardware(void);
/* Hide/show the hardware driver cursor during custom busy sprites.
 * Idempotent; show returns 1 only if it repainted a driver cursor.
 * Other hosts do nothing and return 0. */
void plat_mouse_driver_hide(void);
int plat_mouse_driver_show(void);
/* Flush a custom cursor before blocking I/O; DOS waits one scan-out frame. */
void plat_cursor_present(void);

#endif
