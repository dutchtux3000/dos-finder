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

/* 1 when the CD window is the front window. */
int  cdplay_front_is(void);
/* 1 while a track is playing and not paused. */
int  cdplay_is_playing(void);
/* 1 when Play and Stop can run. Prev and Next follow the track ends. */
int  cdplay_can_play(void);
int  cdplay_can_prev(void);
int  cdplay_can_next(void);
void cdplay_press_play(void);
void cdplay_press_stop(void);
void cdplay_press_prev(void);
void cdplay_press_next(void);
/* Drive rows already remembered. Does not scan the drives. */
int  cdplay_drive_count(void);
/* Read the drive list again. Call when a drive menu opens. */
void cdplay_refresh_drives(void);
/* Label for a remembered drive, or "". The text stays until the next refresh. */
const char *cdplay_drive_label(int index);
/* Index of the loaded drive, or -1. */
int  cdplay_drive_selected(void);
int  cdplay_track_count(void);
/* "Track NN" for a loaded track, or "". */
const char *cdplay_track_label(int index);
/* Index of the current track, or -1. */
int  cdplay_track_selected(void);
/* Load that remembered drive. No-op when the window is closed. */
void cdplay_choose_drive(int index);
/* Play that track from the start. No-op when the window is closed. */
void cdplay_choose_track(int index);
/* Info for the current track. Beeps when none is current. */
void cdplay_show_info(void);

#endif
