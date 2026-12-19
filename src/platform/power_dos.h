#ifndef FINDER_POWER_DOS_H
#define FINDER_POWER_DOS_H

/* Zero means the request returned or was unavailable. -1 means flushing
 * DOS buffers failed. A successful hardware transition never returns. */
int plat_power_reboot(void);
int plat_power_off(const char *helper);
int plat_power_flush(void);

#endif
