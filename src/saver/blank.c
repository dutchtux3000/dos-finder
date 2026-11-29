#include <mgrx.h>

#include "saver/styles.h"

void
saver_blank_draw(void)
{
    GrFilledBox(0, 0, GrMaxX(), GrMaxY(), GrBlack());
}
