#include <string.h>
#include <mgrxkeys.h>
#include "internal.h"
#include "host/app_module.h"
#include "host/menuutil.h"

static UiMenu *
new_menu(const char *title)
{
    UiState *ui = ui_get();
    UiMenu *m = &ui->menus[ui->nmenus++];

    memset(m, 0, sizeof(*m));
    strcpy(m->title, title);
    return m;
}

static void
build(void)
{
    UiMenu *m;

    m = new_menu("File");
    menu_add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    menu_add_item(m, "File information", GrKey_Control_I, 'I', 0, CMD_GET_INFO);
    menu_add_sep(m);
    menu_add_item(m, "Next file", 'N', 0, 0, CMD_VIEWER_NEXT);
    menu_add_item(m, "Previous file", 'P', 0, 0, CMD_VIEWER_PREV);
    menu_add_sep(m);
    menu_add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    m = new_menu("Edit");
    menu_add_item(m, "Copy as Text", GrKey_Control_C, 'C', 0, CMD_COPY);
    menu_add_item(m, "Select All", GrKey_Control_A, 'A', 0, CMD_SELECT_ALL);
    menu_add_sep(m);
    menu_add_item(m, "Find", GrKey_Control_F, 'F', 0, CMD_FIND);
    menu_add_sep(m);
    menu_add_item(m, "Go to", GrKey_Control_G, 'G', 0, CMD_VIEWER_GOTO);
    m = new_menu("Options");
    menu_add_item(m, "Text view", '1', 0, 0, CMD_VIEWER_TEXT);
    menu_add_item(m, "Binary view", '2', 0, 0, CMD_VIEWER_BINARY);
    menu_add_item(m, "Hex view", '3', 0, 0, CMD_VIEWER_HEX);
    menu_add_sep(m);
    menu_add_item(m, "Text Wrap", 0, 0, 0, CMD_VIEWER_WRAP);
}

static void
sync_viewer(void)
{
    UiState *ui = ui_get();
    Viewer *v = viewer_front_window()->model;
    int i, j;
    UiMenuItem *it;

    for (i = 1; i <= 3; i++) {
        for (j = 0; j < ui->menus[i].nitems; j++) {
            it = &ui->menus[i].items[j];
            if (it->command == CMD_VIEWER_WRAP) {
                it->disabled = v->mode != CMD_VIEWER_TEXT;
            } else if (it->command == CMD_COPY) {
                it->disabled = v->field.focused ? v->field.sel_a == v->field.sel_b
                                                : v->anchor == v->caret;
            }
        }
    }
}

static int
checked(int cmd)
{
    UiWindow *w = viewer_front_window();
    Viewer *v;

    if (!w || cmd < CMD_VIEWER_TEXT || cmd > CMD_VIEWER_WRAP) return -1;
    v = w->model;
    return cmd == CMD_VIEWER_WRAP ? v->wrap : cmd == v->mode;
}

static int
shortcut(int key)
{
    switch (key) {
    case GrKey_Control_Q:
        return CMD_QUIT;
    case GrKey_Control_W:
        return CMD_CLOSE;
    case GrKey_Control_O:
        return CMD_OPEN;
    case GrKey_Control_I:
        return CMD_GET_INFO;
    case GrKey_Control_C:
        return CMD_COPY;
    case GrKey_Control_A:
        return CMD_SELECT_ALL;
    case GrKey_Control_F:
        return CMD_FIND;
    case GrKey_Control_G:
        return CMD_VIEWER_GOTO;
    case 'n':
    case 'N':
        return CMD_VIEWER_NEXT;
    case 'p':
    case 'P':
        return CMD_VIEWER_PREV;
    case '1':
        return CMD_VIEWER_TEXT;
    case '2':
        return CMD_VIEWER_BINARY;
    case '3':
        return CMD_VIEWER_HEX;
    default:
        return CMD_NONE;
    }
}

static int
command(int cmd)
{
    UiWindow *w = viewer_front_window();

    if (!w) return FINDER_FALSE;
    if (cmd == CMD_OPEN || cmd == CMD_GET_INFO || cmd == CMD_COPY
        || cmd == CMD_SELECT_ALL || cmd == CMD_FIND
        || (cmd >= CMD_VIEWER_NEXT && cmd <= CMD_VIEWER_WRAP)) {
        viewer_window_action(w, cmd);
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

int
viewer_register_menus(void)
{
    static const AppBoundMenus menus = {build, sync_viewer, checked, shortcut, command};

    return app_module_set_bound_menus(&menus);
}
