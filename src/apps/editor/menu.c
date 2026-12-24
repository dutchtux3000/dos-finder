#include <string.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "apps/editor/editor.h"
#include "apps/editor/menu.h"
#include "host/app_module.h"
#include "host/menuutil.h"

static void
editor_build_menu(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "New", UI_KEY_CONTROL_N, 'N', 0, CMD_NEW_DOC);
    menu_add_item(m, "Open", UI_KEY_CONTROL_O, 'O', 0, CMD_OPEN);
    menu_add_item(m, "Close", UI_KEY_CONTROL_W, 'W', 0, CMD_CLOSE);
    menu_add_item(m, "Save", UI_KEY_CONTROL_S, 'S', 0, CMD_SAVE);
    menu_add_item(m, "Save As...", 0, 0, 0, CMD_SAVE_AS);
    menu_add_item(m, "Revert", 0, 0, 0, CMD_REVERT);
    menu_add_sep(m);
    menu_add_item(m, "Print", 0, 0, 1, CMD_PRINT);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Edit");
    menu_add_item(m, "Undo", UI_KEY_CONTROL_Z, 'Z', 1, CMD_UNDO);
    menu_add_item(m, "Redo", UI_KEY_CONTROL_Y, 'Y', 1, CMD_REDO);
    menu_add_sep(m);
    menu_add_item(m, "Cut", UI_KEY_CONTROL_X, 'X', 0, CMD_CUT);
    menu_add_item(m, "Copy", UI_KEY_CONTROL_C, 'C', 0, CMD_COPY);
    menu_add_item(m, "Paste", UI_KEY_CONTROL_V, 'V', 0, CMD_PASTE);
    menu_add_item(m, "Clear", 0, 0, 0, CMD_CLEAR);
    menu_add_item(m, "Select All", UI_KEY_CONTROL_A, 'A', 0, CMD_SELECT_ALL);
    menu_add_sep(m);
    menu_add_item(m, "Word Wrap", 0, 0, 0, CMD_WORD_WRAP);
    menu_add_sep(m);
    menu_add_item(m, "Find", UI_KEY_CONTROL_F, 'F', 0, CMD_FIND);
    menu_add_item(m, "Replace", UI_KEY_CONTROL_R, 'R', 0, CMD_REPLACE);
}

static void
editor_sync_undo(void)
{
    UiState *ui;
    UiMenu *vm;
    int i, j, can_undo, can_redo;

    ui = ui_get();
    can_undo = editor_can_undo();
    can_redo = editor_can_redo();
    for (i = 0; i < ui->nmenus; i++) {
        vm = &ui->menus[i];
        if (strcmp(vm->title, "Edit") != 0) {
            continue;
        }
        for (j = 0; j < vm->nitems; j++) {
            if (vm->items[j].command == CMD_UNDO) {
                vm->items[j].disabled = !can_undo;
            } else if (vm->items[j].command == CMD_REDO) {
                vm->items[j].disabled = !can_redo;
            }
        }
    }
}

static int
editor_shortcut(int key)
{
    switch (key) {
    case UI_KEY_CONTROL_N:
        return CMD_NEW_DOC;
    case UI_KEY_CONTROL_O:
        return CMD_OPEN;
    case UI_KEY_CONTROL_W:
        return CMD_CLOSE;
    case UI_KEY_CONTROL_S:
        return CMD_SAVE;
    case UI_KEY_CONTROL_Q:
        return CMD_QUIT;
    case UI_KEY_CONTROL_A:
        return CMD_SELECT_ALL;
    case UI_KEY_CONTROL_X:
        return CMD_CUT;
    case UI_KEY_CONTROL_C:
        return CMD_COPY;
    case UI_KEY_CONTROL_V:
        return CMD_PASTE;
    case UI_KEY_CONTROL_Z:
        if (ui_get()->kb_shift) {
            return CMD_REDO;
        }
        return CMD_UNDO;
    case UI_KEY_CONTROL_Y:
        return CMD_REDO;
    case UI_KEY_CONTROL_F:
        return CMD_FIND;
    case UI_KEY_CONTROL_R:
        return CMD_REPLACE;
    default:
        return CMD_NONE;
    }
}

static int
editor_menu_checked(int cmd)
{
    FinderPrefs pref;

    if (cmd != CMD_WORD_WRAP) {
        return -1;
    }
    prefs_get(&pref);
    return pref.wrap ? 1 : 0;
}

int
editor_register_menus(void)
{
    static const AppBoundMenus menus = {editor_build_menu, editor_sync_undo,
                                        editor_menu_checked, editor_shortcut,
                                        editor_menu_command};

    return app_module_set_bound_menus(&menus);
}
