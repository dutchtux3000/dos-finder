/*
 * Window System Implementation
 * Simplified window management for DOS Finder
 */

#include <dos/dos.h>
#include <stdio.h>
#include <string.h>
#include "finder.h"
#include "window.h"

static WINDOW windows[MAX_WINDOWS];
static WINDOW *current_window = NULL;

/* Init window (called once at startup) */
int init_window(void) {
    for (int i = 0; i < MAX_WINDOWS; i++) {
        windows[i].x = 10 + (i % 2) * 40;
        windows[i].y = 5;
        windows[i].width = 280;
        windows[i].height = 340;
        windows[i].icon_type = ICON_APPLE;
        strcpy(windows[i].title, "Finder");
    }
    
    return 0;
}

/* Create new window */
int create_new_window(WINDOW *win, const char *title, int x, int y) {
    if (win == NULL) return -1;
    
    static int next_id = 0;
    win->x = 10 + (next_id % 2) * 40 + x;
    win->y = 5 + (next_id % 3) * 20 + y;
    win->width = 280;
    win->height = 340;
    win->icon_type = ICON_APPLE;
    strcpy(win->title, title);
    
    return 0;
}

/* Close window */
int close_window(int index) {
    if (index < 0 || index >= MAX_WINDOWS) {
        return -1;
    }
    
    /* In real implementation: would restore previous windows */
    /* For simple single-window app: could show main finder window */
    
    return 0;
}

/* Focus window */
int focus_window(int index) {
    if (index < 0 || index >= MAX_WINDOWS) {
        return -1;
    }
    
    current_window = &windows[index];
    return current_window == NULL ? -1 : 0;
}

/* Move window */
int move_window(WINDOW *win, int x, int y) {
    if (win == NULL) return -1;
    win->x = x;
    win->y = y;
    return 0;
}

/* Resize window */
int resize_window(WINDOW *win, int width, int height) {
    if (win == NULL) return -1;
    win->width = width;
    win->height = height;
    return 0;
}
