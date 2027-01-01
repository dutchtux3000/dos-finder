#ifndef FINDER_SAVER_H
#define FINDER_SAVER_H

#include "shell/prefs.h"

typedef struct FinderSaver {
    unsigned long activity;
    unsigned long frame;
    int active;
} FinderSaver;

enum { SAVER_WAKE = -1, SAVER_UNCHANGED, SAVER_START, SAVER_NEXT_ICON, SAVER_FRAME };

/* Call once the desktop is visible. Times come from GrMsecTime. */
void saver_init(FinderSaver *s, unsigned long now);
/* Input is a key, mouse button, or move; busy is a drag or open menu.
 * A wake input is consumed by the caller. */
int saver_step(FinderSaver *s, const FinderPrefs *p, unsigned long now, int input,
               int busy);
/* Time until the saver starts or the active style advances, or -1. */
long saver_remaining(const FinderSaver *s, const FinderPrefs *p, unsigned long now);
/* Shorten an event wait to the next screensaver deadline, if there is one. */
long saver_wake_ms(const FinderSaver *s, const FinderPrefs *p, unsigned long now,
                   long until);

#endif
