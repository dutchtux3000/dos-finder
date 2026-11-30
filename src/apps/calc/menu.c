#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "apps/calc/calc.h"
#include "host/host.h"
#include "host/menuutil.h"

void
menus_build_calc(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    ui->nmenus = 0;
    m = &ui->menus[ui->nmenus++];
    menu_build_df(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Edit");
    menu_add_item(m, "Cut", GrKey_Control_X, 'X', 1, CMD_CUT);
    menu_add_item(m, "Copy", GrKey_Control_C, 'C', 0, CMD_COPY);
    menu_add_item(m, "Paste", GrKey_Control_V, 'V', 0, CMD_PASTE);
    menu_add_item(m, "Clear", 0, 0, 0, CMD_CLEAR);
    menu_add_item(m, "Select All", GrKey_Control_A, 'A', 0, CMD_SELECT_ALL);

    menu_add_window_menu();
    menu_add_help_menu();
}

static int
calc_mode(void)
{
    return app_calc_front_is() ? 3 : 0;
}

static int
calc_shortcut(int key)
{
    switch (key) {
    case GrKey_Control_W: return CMD_CLOSE;
    case GrKey_Control_Q: return CMD_QUIT;
    case GrKey_Control_C: return CMD_COPY;
    case GrKey_Control_V: return CMD_PASTE;
    case GrKey_Control_A: return CMD_SELECT_ALL;
    default: return CMD_NONE;
    }
}

const HostApp calc_host_app = {
    "Calculator",
    calc_mode,
    menus_build_calc,
    NULL,
    0,
    calc_shortcut
};
