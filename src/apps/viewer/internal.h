#ifndef VIEWER_INTERNAL_H
#define VIEWER_INTERNAL_H

#include <stdio.h>
#include <stdint.h>
#include "ui/finderui.h"
#include "shell/window.h"
#include "shell/menus.h"
#include "fs/fs.h"

enum { BODY, QUERY, FIND_PREV, FIND_NEXT, PERCENT };

enum {
    CMD_VIEWER_NEXT = CMD_APP_ACTION_BASE + 1,
    CMD_VIEWER_PREV,
    CMD_VIEWER_GOTO,
    CMD_VIEWER_TEXT,
    CMD_VIEWER_BINARY,
    CMD_VIEWER_HEX,
    CMD_VIEWER_WRAP
};

typedef struct {
    char path[FS_PATH_N];
    uint32_t reader;
    FILE *file;
    long size, base;
    unsigned char cache[4096];
    int error;
    int width, height, mode, wrap, cols, rows, thumb, percent, dirty;
    long top, end, anchor, caret;
    long line_begin, line_until;
    long starts[129];
    int searching, focus, pressed, inside;
    UiTextField field;
    char query[UI_FIELD_N];
} Viewer;

UiWindow *viewer_front(void);
UiWindow *viewer_front_window(void);
void viewer_window_action(UiWindow *w, int cmd);
int viewer_register_menus(void);

#endif
