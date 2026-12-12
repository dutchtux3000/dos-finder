#ifndef FINDER_AUDIOSET_H
#define FINDER_AUDIOSET_H

/* Shared Master, PCM, MIDI, and CD levels. APPDATA/AUDIO.INI is loaded
 * even when the mixer window has never opened. */
int audio_levels_migrate(void);
int audio_levels_commit(void);
void audio_levels_reset(void);

#endif
