#ifndef FINDER_SOUND_H
#define FINDER_SOUND_H

/* Open a .WAV, .MP3, .MID, or .MIDI. One modeless window.
 * A second file replaces that window and plays from the start.
 * Returns the window index, or -1. */
int  sound_open_path(const char *logical);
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
