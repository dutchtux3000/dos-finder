/* Window System for DOS Finder */
#ifndef WINDOW_H
#define WINDOW_H

#include <dos/dos.h>
#include "finder.h"

/* Window state */
typedef struct _WINDOW {
    int x;
    int y;
    int width;
    int height;
    ICON_TYPE icon_type;
    char title[64];
    unsigned long color_scheme;
} WINDOW;

#define MAX_WINDOWS 8
WINDOW windows[MAX_WINDOWS];

/* Window operations */
int init_window(void);
int create_new_window(WINDOW *win, const char *title, int x, int y);
int close_window(int index);
int focus_window(int index);
int move_window(WINDOW *win, int x, int y);
int resize_window(WINDOW *win, int width, int height);

/* Color schemes for classic Mac look */
#define SCHEME_DEFAULT (COLOR_BLACK | 1)      /* Standard finder window */
#define SCHEME_FOLDER (COLOR_BLACK | 2)        /* Folder style */
#define SCHEME_TRASH (COLOR_BLACK | 4)         /* Trash bin */

#endif /* WINDOW_H */
