#include "apps/editor/editor.h"
#include "apps/editor/menu.h"

int
editor_menu_command(int cmd)
{
    EditorDoc *doc;

    if (!editor_front_is_doc()) {
        return 0;
    }
    doc = editor_front();
    switch (cmd) {
    case CMD_WORD_WRAP:
        editor_toggle_wrap();
        return 1;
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
    case CMD_CLEAR:
        editor_clear(doc);
        return 1;
    case CMD_SELECT_ALL:
        editor_select_all(doc);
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
