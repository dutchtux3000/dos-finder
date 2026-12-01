#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "apps/editor/editor.h"
#include "host/host.h"
#include "host/menuutil.h"

void
menus_build_editor(void)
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
    menu_add_item(m, "New", GrKey_Control_N, 'N', 0, CMD_NEW_DOC);
    menu_add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    menu_add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    menu_add_item(m, "Save", GrKey_Control_S, 'S', 0, CMD_SAVE);
    menu_add_item(m, "Save As...", 0, 0, 0, CMD_SAVE_AS);
    menu_add_item(m, "Revert", 0, 0, 0, CMD_REVERT);
    menu_add_sep(m);
    menu_add_item(m, "Print", 0, 0, 1, CMD_PRINT);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Edit");
    menu_add_item(m, "Undo", GrKey_Control_Z, 'Z', 1, CMD_UNDO);
    menu_add_item(m, "Redo", GrKey_Control_Y, 'Y', 1, CMD_REDO);
    menu_add_sep(m);
    menu_add_item(m, "Cut", GrKey_Control_X, 'X', 0, CMD_CUT);
    menu_add_item(m, "Copy", GrKey_Control_C, 'C', 0, CMD_COPY);
    menu_add_item(m, "Paste", GrKey_Control_V, 'V', 0, CMD_PASTE);
    menu_add_item(m, "Clear", 0, 0, 0, CMD_CLEAR);
    menu_add_item(m, "Select All", GrKey_Control_A, 'A', 0, CMD_SELECT_ALL);
    menu_add_sep(m);
    menu_add_item(m, "Word Wrap", 0, 0, 0, CMD_WORD_WRAP);
    menu_add_sep(m);
    menu_add_item(m, "Find", GrKey_Control_F, 'F', 0, CMD_FIND);
    menu_add_item(m, "Replace", GrKey_Control_R, 'R', 0, CMD_REPLACE);

    menu_add_window_menu();
    menu_add_help_menu();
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
editor_mode(void)
{
    return editor_front_is_doc() ? 1 : 0;
}

static int
editor_shortcut(int key)
{
    switch (key) {
    case GrKey_Control_N: return CMD_NEW_DOC;
    case GrKey_Control_O: return CMD_OPEN;
    case GrKey_Control_W: return CMD_CLOSE;
    case GrKey_Control_S: return CMD_SAVE;
    case GrKey_Control_Q: return CMD_QUIT;
    case GrKey_Control_A: return CMD_SELECT_ALL;
    case GrKey_Control_X: return CMD_CUT;
    case GrKey_Control_C: return CMD_COPY;
    case GrKey_Control_V: return CMD_PASTE;
    case GrKey_Control_Z:
        if (ui_get()->kb_shift) {
            return CMD_REDO;
        }
        return CMD_UNDO;
    case GrKey_Control_Y: return CMD_REDO;
    case GrKey_Control_F: return CMD_FIND;
    case GrKey_Control_R: return CMD_REPLACE;
    default: return CMD_NONE;
    }
}

int
editor_menu_command(int cmd)
{
    EditorDoc *doc;

    if (!editor_front_is_doc()) {
        return 0;
    }
    doc = editor_front();
    switch (cmd) {
    case CMD_SAVE:
        editor_save(doc);
        return 1;
    case CMD_SAVE_AS:
        editor_save_as(doc);
        return 1;
    case CMD_REVERT:
        editor_revert(doc);
        return 1;
    case CMD_CUT:
        editor_cut(doc);
        return 1;
    case CMD_COPY:
        editor_copy(doc);
        return 1;
    case CMD_PASTE:
        editor_paste(doc);
        return 1;
    case CMD_UNDO:
        editor_undo(doc);
        return 1;
    case CMD_REDO:
        editor_redo(doc);
        return 1;
    case CMD_FIND:
        editor_find_open();
        return 1;
    case CMD_REPLACE:
        editor_find_replace_open();
        return 1;
    default:
        return 0;
    }
}

int
editor_menu_checked(int cmd)
{
    FinderPrefs pref;

    if (cmd != CMD_WORD_WRAP) {
        return -1;
    }
    prefs_get(&pref);
    return pref.wrap ? 1 : 0;
}

const HostApp editor_host_app = {
    "Text editor",
    editor_mode,
    menus_build_editor,
    editor_sync_undo,
    1,
    editor_shortcut
};
