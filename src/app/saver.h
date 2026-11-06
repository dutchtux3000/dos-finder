#ifndef FINDER_SAVER_H
#define FINDER_SAVER_H

#include "app/prefs.h"

typedef struct FinderSaver {
    unsigned long activity;
    int active;
} FinderSaver;

/* Call once the desktop is visible. Times come from GrMsecTime. */
void saver_init(FinderSaver *s, unsigned long now);
/* Input is a key, mouse button, or move; busy is a drag or open menu.
 * Returns 1 on blank, -1 on wake, 0 otherwise. A wake input is consumed. */
int saver_step(FinderSaver *s, const FinderPrefs *p, unsigned long now,
               int input, int busy);
long saver_remaining(const FinderSaver *s, const FinderPrefs *p,
                     unsigned long now);

#endif
