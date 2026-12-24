#ifndef FINDER_TIMEZONE_H
#define FINDER_TIMEZONE_H

#include <time.h>

typedef int PlatTimeZone;
enum { PLAT_ZONE_SYSTEM };

int plat_timezone_count(void);
const char *plat_timezone_id(PlatTimeZone zone);
PlatTimeZone plat_timezone_find(const char *id);
const char *plat_timezone_label(PlatTimeZone zone);

/* Interpret a DOS wall clock with a fixed offset. Returns -1 if the date or
 * result is invalid or if the choice is System default. */
int plat_timezone_to_utc(PlatTimeZone zone, const struct tm *local, time_t *utc);
/* DOS interprets its local clock. Linux reads the host's UTC clock directly. */
int plat_utc_now(PlatTimeZone zone, time_t *utc);

#endif
