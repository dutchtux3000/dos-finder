#ifndef FINDER_CDPLAY_H
#define FINDER_CDPLAY_H

/* Audio CD window. Independent of the file player: both can
 * be open, and neither stops the other.
 * prefer is a CD-ROM letter, or 0 to pick a listed drive.
 * A window that is already open is only raised. */
void cdplay_show(int prefer);
/* Play one track from the start. letter is the CD-ROM.
 * number is the track number on that disc.
 * Returns the window index, or -1. */
int  cdplay_open_track(int letter, int number);
/* Letter of the disc that is playing, or 0.
 * A paused or stopped disc returns 0. */
int  cdplay_drive(void);
void cdplay_tick(void);
/* While a disc is playing, wake the idle wait about every 10 ms.
 * A pause does not shorten the wait. */
long cdplay_wake_ms(long until);
/* Freeze the drive without rewinding. Resume continues.
 * Nothing playing, or an existing pause, makes pause a no-op.
 * Resume does nothing unless playback is paused. */
void cdplay_pause(void);
void cdplay_resume(void);
void cdplay_shutdown(void);

#endif
