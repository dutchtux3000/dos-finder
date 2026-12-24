#ifndef FINDER_PLAT_INPUT_H
#define FINDER_PLAT_INPUT_H

#include <mgrx.h>

/* Poll once even if the deadline has passed. Only the DOS driver adds
 * an idle delay to a normal empty read (see scripts/patch-mgrx.sh). */
#ifdef __DJGPP__
void GrFinderPoll(GrEvent *event);
#define plat_event_poll GrFinderPoll
#else
#define plat_event_poll GrEventRead
#endif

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
/* Yield for the requested interval. Zero flushes X11 output. On DOS
 * return early if the clock stalls or moves backward. */
void plat_pause_ms(int ms);

#endif
