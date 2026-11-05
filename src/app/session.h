#ifndef FINDER_SESSION_H
#define FINDER_SESSION_H

/* FINDER.WIN, beside the executable. No FINDER.INI key. */
void session_load(void);
int session_enabled(void);
/* Settings commits the choice; keep the last quit's list until next quit. */
int session_save_enabled(int enabled);
/* Call after document save confirmations, before disposing any window. */
int session_save_windows(void);
/* Desktop and menus must be ready. Normal frames stay behind the boot screen. */
void session_restore(void);

#endif
