#include <mgrx.h>

#include "saver/styles.h"
#include "ui/finderui.h"

void
saver_blank_draw(void)
{
    /* Hardware black. Dark mode must not turn the blank saver white. */
    GrFilledBox(0, 0, GrMaxX(), GrMaxY(), ui_hw_black());
}
