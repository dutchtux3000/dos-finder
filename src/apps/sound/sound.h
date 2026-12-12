#ifndef FINDER_SOUND_H
#define FINDER_SOUND_H

/* File player for WAV, MP3, MIDI, and tracker modules.
 * One modeless window.
 * A second file replaces that window and plays from the start.
 * The audio CD player is separate and is not stopped by this.
 * Returns the window index, or -1. */
int sound_open_path(const char *logical);
/* Apply the out-of-focus pause. PCM refill runs on the app scheduler. */
void sound_tick(void);
/* Freeze playback without rewinding. Resume continues.
 * Nothing playing, or an existing pause, makes pause a no-op.
 * Resume does nothing unless playback is paused. */
void sound_pause(void);
void sound_resume(void);
/* 1 when a file is playing and not paused. */
int sound_is_playing(void);
/* 1 when the sound window is the front window. */
int sound_front_is(void);
/* Same actions as the Play/Pause and Stop buttons. */
void sound_press_play(void);
void sound_press_stop(void);
/* Controls menu. Toggles Continue playing out of focus and saves it. */
void sound_toggle_background(void);
/* File > Open and File > Sound information while that window is front. */
void sound_open_another(void);
void sound_show_info(void);
void sound_shutdown(void);

#endif
