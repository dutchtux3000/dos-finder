#include <string.h>
#include "apps/kyushiki/internal.h"
#include "host/app_module.h"
#include "host/menuutil.h"
#include "ui/finderui.h"

static void
build(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "Statistics", UI_KEY_CONTROL_I, 'I', 1, CMD_KYU_STATS);
    menu_add_sep(m);
    menu_add_item(m, "Close", UI_KEY_CONTROL_W, 'W', 0, CMD_CLOSE);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Edit");
    menu_add_item(m, "Undo", UI_KEY_CONTROL_Z, 'Z', 1, CMD_UNDO);
    menu_add_item(m, "Redo", UI_KEY_CONTROL_Y, 'Y', 1, CMD_REDO);
    menu_add_sep(m);
    menu_add_item(m, "Cut", UI_KEY_CONTROL_X, 'X', 1, CMD_CUT);
    menu_add_item(m, "Copy", UI_KEY_CONTROL_C, 'C', 1, CMD_COPY);
    menu_add_item(m, "Paste", UI_KEY_CONTROL_V, 'V', 1, CMD_PASTE);
    menu_add_item(m, "Clear", 0, 0, 1, CMD_CLEAR);
    menu_add_item(m, "Select All", UI_KEY_CONTROL_A, 'A', 1, CMD_SELECT_ALL);
    menu_add_sep(m);
    menu_add_item(m, "Keyboard", UI_KEY_CONTROL_K, 'K', 1, CMD_KYU_KEYS);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Navigate");
    menu_add_item(m, "Back", UI_KEY_ALT_LEFT, 0, 0, CMD_KYU_BACK);
    menu_add_item(m, "Stop", UI_KEY_ESCAPE, 0, 0, CMD_KYU_STOP);
    menu_add_item(m, "Reload", UI_KEY_CONTROL_R, 'R', 0, CMD_KYU_RELOAD);
    menu_add_item(m, "Refresh", UI_KEY_F5, 0, 1, CMD_KYU_REFRESH);
    menu_add_sep(m);
    menu_add_item(m, "Address", UI_KEY_CONTROL_L, 'L', 0, CMD_KYU_ADDRESS);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Options");
    menu_add_item(m, "Settings", 0, 0, 0, CMD_KYU_SETTINGS);
    menu_add_sep(m);
    menu_add_item(m, "Image type", 0, 0, 0, CMD_NONE);
    m->items[m->nitems - 1].submenu = UI_SUBMENU_DEFAULT;
    menu_add_item(m, "Colors", 0, 0, 0, CMD_NONE);
    m->items[m->nitems - 1].submenu = UI_SUBMENU_DEFAULT;
    menu_add_item(m, "Zoom", 0, 0, 0, CMD_NONE);
    m->items[m->nitems - 1].submenu = UI_SUBMENU_DEFAULT;
    menu_add_item(m, "JPEG quality", 0, 0, 1, CMD_KYU_QUALITY);
    menu_add_sep(m);
    menu_add_item(m, "Speed test", 0, 0, 1, CMD_KYU_SPEED_TEST);
}

static const AppBoundMenus g_menus = {build, kyu_sync_menu, kyu_checked, kyu_shortcut,
                                      kyu_command};

int
kyu_register_menus(void)
{
    return app_module_set_bound_menus(&g_menus);
}
