#ifndef FINDER_SOUND_H
#define FINDER_SOUND_H

/* Open a .WAV, .MP3, .MID, or .MIDI. One modeless window.
 * A second file replaces that window and plays from the start.
 * Returns the window index, or -1. */
int  sound_open_path(const char *logical);
/* DF → CD-Player. Already showing a disc only raises the window. */
void sound_show_player(void);
/* Play one audio track from the start. letter is the CD-ROM.
 * number is the track number on that disc. Returns the window, or -1. */
int  sound_open_track(int letter, int number);
/* Letter of the disc that is playing, or 0. A paused or stopped
 * disc, and a file, return 0. */
int  sound_cd_drive(void);
/* Letter of the disc in the player, or 0. A paused or stopped
 * disc still returns its letter. A file returns 0. */
int  sound_cd_loaded(void);
void sound_tick(void);
/* While a sound is playing, wake the idle wait about every 10 ms.
 * A pause does not shorten the wait. */
long sound_wake_ms(long until);
/* Freeze playback without rewinding. Resume continues.
 * Nothing playing, or an existing pause, makes pause a no-op.
 * Resume does nothing unless playback is paused. */
void sound_pause(void);
void sound_resume(void);
void sound_shutdown(void);

#endif
