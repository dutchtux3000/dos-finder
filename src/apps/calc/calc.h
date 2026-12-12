#ifndef FINDER_CALC_H
#define FINDER_CALC_H

#include "finder_app.h"

enum { CALC_CUT = 1, CALC_COPY, CALC_PASTE, CALC_CLEAR, CALC_SELECT_ALL };

int calc_install_menu(const DfAppHostApiV1 *, DfAppHandle, DfAppWindow);

#endif
