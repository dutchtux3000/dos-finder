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

#define FINDER_VERSION "1.0.0"

#define FINDER_RES_VGA_W    640
#define FINDER_RES_VGA_H    480
#define FINDER_RES_SVGA_W   800
#define FINDER_RES_SVGA_H   600
#define FINDER_RES_XGA_W    1024
#define FINDER_RES_XGA_H    768

/* Shared video helper (hello and later the real app).
 * Default request is 640x480. Optional 800x600 and 1024x768 (VESA). */
int  finder_parse_geometry(const char *s, int *width, int *height);
int  finder_set_mode(int width, int height);
int  finder_try_mode(int width, int height);
/* Exact bpp (4, 8, 16, or 32). Does not fall back to another size. */
int  finder_try_mode_bpp(int width, int height, int bpp);
int  finder_screen_bpp(void);
void finder_init_input(void);
void finder_restore_gfx(void);

#endif /* FINDER_TYPES_H */
