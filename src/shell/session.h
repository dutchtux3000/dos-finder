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
int session_has_remote_windows(void);
void session_transient_paths(int (*is_transient)(const char *));
void session_remote_handler(unsigned long (*path_id)(const char *),
                            int (*restore)(const char *, int, int, int));
/* Temporary launch snapshot, independent of the remembered-window choice. */
int session_save_run(const char *dir);
void session_load_run(const char *dir);

#endif
