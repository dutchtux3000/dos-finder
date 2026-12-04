#ifndef FINDER_MIXER_H
#define FINDER_MIXER_H

void mixer_apply_startup(void);
void mixer_show(void);
int mixer_is_front(void);
/* Writes FINDER.INI when a level or mute change has not been saved. */
void mixer_save_on_quit(void);

#endif
