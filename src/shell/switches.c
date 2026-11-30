#include <stddef.h>

#include "shell/switches.h"
#include "platform/plat.h"

int
debug_redraw_switch(const char *arg)
{
    if (arg == NULL) {
        return 0;
    }
    if (plat_pathcasecmp(arg, "--debug-redraw") == 0) {
        return 1;
    }
#ifdef __DJGPP__
    if (plat_pathcasecmp(arg, "/debug-redraw") == 0) {
        return 1;
    }
#endif
    return 0;
}

int
about_switch(const char *arg)
{
    if (arg == NULL) {
        return 0;
    }
    if (plat_pathcasecmp(arg, "--about") == 0) {
        return 1;
    }
#ifdef __DJGPP__
    if (plat_pathcasecmp(arg, "/about") == 0) {
        return 1;
    }
#endif
    return 0;
}
