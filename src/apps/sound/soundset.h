#ifndef FINDER_SOUNDSET_H
#define FINDER_SOUNDSET_H

/* Continue playing out of focus. The live value stays FinderPrefs.soundbg.
 * The durable copy is APPDATA/SOUND.APP/SETTINGS.INI. */
int sound_migrate_soundbg(void);
int sound_soundbg_commit(int soundbg);
void sound_soundbg_reset(void);

#endif
