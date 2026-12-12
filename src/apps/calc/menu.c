#include "calc.h"

int
calc_install_menu(const DfAppHostApiV1 *host, DfAppHandle app, DfAppWindow window)
{
    if (host->menu_item(app, window, "Edit", "Cut", CALC_CUT, 'X', 0) != DF_APP_OK
        || host->menu_item(app, window, "Edit", "Copy", CALC_COPY, 'C', 1) != DF_APP_OK
        || host->menu_item(app, window, "Edit", "Paste", CALC_PASTE, 'V', 1)
               != DF_APP_OK
        || host->menu_item(app, window, "Edit", "Clear", CALC_CLEAR, 0, 1) != DF_APP_OK
        || host->menu_item(app, window, "Edit", "Select All", CALC_SELECT_ALL, 'A', 1)
               != DF_APP_OK) {
        return DF_APP_ERROR;
    }
    return DF_APP_OK;
}
