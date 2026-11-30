#ifndef FINDER_OPLWRAP_H
#define FINDER_OPLWRAP_H

/* Linux software OPL3. DOS does not link this. */
void opl3_chip_open(int rate);
void opl3_chip_write(unsigned reg, unsigned char val);
void opl3_chip_render(short *dst, int frames);

#endif
