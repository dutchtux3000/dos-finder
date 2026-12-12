#ifndef FINDER_MIXER_H
#define FINDER_MIXER_H

void mixer_apply_startup(void);
int mixer_is_front(void);
/* Writes APPDATA/AUDIO.INI when a level or mute change has not been saved. */
void mixer_save_on_quit(void);
void mixer_shutdown(void);
/* Host-owned levels. The mixer window reads and writes them through the SDK. */
int mixer_levels_get(int row, int *level, int *mute);
int mixer_levels_set(int row, int level, int mute);
int mixer_levels_commit(const char *when);
void mixer_alert_reset(void);

#endif
