#ifndef FINDER_TYPES_H
#define FINDER_TYPES_H

/*
 * Application-wide types. Booleans are FINDER_TRUE / FINDER_FALSE so they
 * do not collide with DJGPP <dos.h> TRUE/FALSE.
 */

#define FINDER_TRUE  1
#define FINDER_FALSE 0

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;

#define FINDER_VERSION "0.1.0"

#define FINDER_RES_VGA_W    640
#define FINDER_RES_VGA_H    480
#define FINDER_RES_SVGA_W   800
#define FINDER_RES_SVGA_H   600
#define FINDER_RES_XGA_W    1024
#define FINDER_RES_XGA_H    768

/* Shared video helper.
 * Default request is 640x480. Settings lists modes the driver reports.
 * --800x600, --1024x768, and FINDER_RES stay session overrides. */
int  finder_parse_geometry(const char *s, int *width, int *height);
int  finder_set_mode(int width, int height);
int  finder_try_mode(int width, int height);
/* Label bpp 4, 8, 16, or 32. 16 accepts a present 15-bit or 16-bit
 * mode. 32 accepts a present 24-bit or 32-bit mode. A size or depth
 * the current driver did not report returns false before GrSetMode.
 * Any other bpp uses the size's fallback chain. */
int  finder_try_mode_bpp(int width, int height, int bpp);
int  finder_screen_bpp(void);
/* 4 and 8 stay. 15 and 16 become 16. 24 and 32 become 32. Else 0. */
int  finder_bpp_label(int raw_bpp);
/* Rebuild the size list from the current driver. Returns the count. */
int  finder_modes_scan(void);
int  finder_mode_count(void);
void finder_mode_size(int index, int *width, int *height);
int  finder_mode_depth_count(int width, int height);
/* Label bpp at that size, in order 4, 8, 16, 32. 0 when missing. */
int  finder_mode_depth_at(int width, int height, int index);
int  finder_mode_has(int width, int height, int bpp);
void finder_init_input(void);
void finder_restore_gfx(void);

#endif /* FINDER_TYPES_H */
