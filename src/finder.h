/* DOS Finder - Macintosh System Finder Clone 
 * Pure C implementation for 32-bit DOS with MRGX library
 */

#ifndef FINDER_H
#define FINDER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __DOS__
  #include <dos/dos.h>
#else
  #define MK12LIB 0   /* Disable DOS-specific macros */
#endif

/* Color palette for classic Mac OS (16 colors) */
#define COLOR_BLACK       0   /* B0 - Background */
#define COLOR_BLUE        9   /* B2 - Light blue highlight */
#define COLOR_GREEN       15  /* B3 - Folder green */
#define COLOR_BROWN      12  /* Drives/disks */

/* Window dimensions (80x25 for DOS console) */
#define CON_WIDTH         80
#define CON_HEIGHT        25
#define WIN_WIDTH         76
#define WIN_HEIGHT        23

/* Max directory entries */
#define MAX_FILES         100
#define MAX_PATH          128

/* Return codes */
typedef enum {
    F_OK = 0,              /* Success */
    F_ERR_FILE,           /* No such file */
    F_ERR_DIR             /* Directory not found */
} FILE_STATUS;

#endif /* FINDER_H */
