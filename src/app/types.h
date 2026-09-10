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

#define FINDER_VERSION "0.1.0-hello"

/* Shared video helper (hello and later the real app). */
int finder_set_mode(void);

#endif /* FINDER_TYPES_H */
