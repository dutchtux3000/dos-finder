#ifndef UTILS_H
#define UTILS_H

#include <dos/dos.h>
#include <conio.h>
#include <stdio.h>
#include <stdlib.h>

/* Video and Memory helpers */
int  init_video(USHORT width, USHORT height);
void deinit_video(void);
void fill_rect(USHORT x, USHORT y, USHORT w, USHORT h, BYTE color);
void set_pixel(USHORT x, USHORT y, BYTE color);
BYTE get_pixel(USHORT x, USHORT y);

#endif /* UTILS_H */
