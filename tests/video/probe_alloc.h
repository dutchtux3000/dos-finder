#ifndef VIDEO_PROBE_ALLOC_H
#define VIDEO_PROBE_ALLOC_H
#include <stddef.h>
size_t probe_live_bytes(void);
size_t probe_peak_bytes(void);
void probe_reset_peak(void);
#endif
