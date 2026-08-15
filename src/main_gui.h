/*
 * DOS FINDER GUI Interface
 * Classic Mac OS style black interface with 16 colors
 */

#ifndef MAIN_GUI_H
#define MAIN_GUI_H

#include <dos/dos.h>
#include <video.h>

/* Main window dimensions (simulated) */
#define GUI_WIDTH    80   /* Console width */
#define GUI_HEIGHT   25   /* Console height */

/* Video mode for classic Mac look */
#define VGA_MODE     0x13      /* CGA-like: 640x480, 16 colors */

static char current_dir[PATH_MAX];
static FILE *finder_output = NULL;

#endif /* MAIN_GUI_H */
