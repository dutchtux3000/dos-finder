/* Pure C MRX-DOS Driver Integration Layer */
#include "mrx_makedos.h"

#ifndef _WIN32
#include <stdstring.h>
#endif

int load_directory(const char *path) {
#ifdef __DOS__
    return 0;  /* Real DOS: would load via mrx_init() */
#else
    char cwd[1024];
getcwd(cwd, sizeof(cwd));
    strcpy(path, cwd ? cwd : ".");
    return strlen(path);
#endif
} 

int delete_current_data(int) { return 0; }  /* Stub: always success in stub mode */

EOF
