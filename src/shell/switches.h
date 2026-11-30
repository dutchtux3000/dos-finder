#ifndef FINDER_SWITCHES_H
#define FINDER_SWITCHES_H

/* 1 for --debug-redraw. On DOS, /debug-redraw does the same. */
int debug_redraw_switch(const char *arg);

/* 1 for --about. On DOS, /about does the same. */
int about_switch(const char *arg);

#endif
