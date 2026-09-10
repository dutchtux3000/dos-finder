#include <unistd.h>
#include "platform/plat.h"

int
plat_init(void)
{
    return 0;
}

void
plat_shutdown(void)
{
}

void
plat_beep(void)
{
    (void)write(1, "\a", 1);
}

int
plat_is_dos(void)
{
    return 1;
}

void
plat_mem_info(unsigned long *total_k, unsigned long *unused_k)
{
    if (total_k) {
        *total_k = 4096ul;
    }
    if (unused_k) {
        *unused_k = 2048ul;
    }
}
