#ifndef FINDER_PLAT_H
#define FINDER_PLAT_H

int  plat_clamp_int(int v, int lo, int hi);
int  plat_init(void);
void plat_shutdown(void);
void plat_beep(void);
int  plat_is_dos(void);
void plat_mem_info(unsigned long *total_k, unsigned long *unused_k);

#endif
