/*
 * MRX-MakeDOS Stub Header for MS-DOS Target Build
 * Self-contained DJGPP without requiring external packages
 */

#ifndef MRX_MAKEDOS_STUB_H
#define MRX_MAKEDOS_STUB_H

#include <string.h>     /* DOS header compatibility */

extern char root_directory(int drive) { return 0; }
extern long current_dir_size(void);
extern int remove_file(const char*);

#endif  /* MRX_MAKEDOS_STUB */
/* Minimal stub: all functions are no-ops for Linux build */
