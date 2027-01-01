#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "host/app_module.h"
#include "shell/app.h"
#include "shell/connections.h"
#include "host/menuutil.h"
#include "apps/help/window.h"
#include "apps/editor/editor.h"
#include "apps/search/search.h"
#include "apps/viewer/viewer.h"
#include "apps/settings/settings.h"
#include "platform/plat.h"
#include "host/assoc.h"

void
menus_build_finder(void)
{
    UiState *ui;
    UiMenu *m;
    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "New Folder", GrKey_Control_N, 'N', 0, CMD_NEW_FOLDER);
    menu_add_item(m, "New text file", 0, 0, 0, CMD_NEW_DOC);
    menu_add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    menu_add_item(m, "Open With...", 0, 0, 1, CMD_OPEN_WITH);
    menu_add_item(m, "View file", GrKey_F3, 0, 1, CMD_VIEWER);
    menu_add_item(m, "Locate", 0, 0, 1, CMD_LOCATE);
    menu_add_item(m, "Extract", 0, 0, 1, CMD_EXTRACT);
    menu_add_item(m, "Compress", 0, 0, 1, CMD_COMPRESS);
    menu_add_item(m, "Print", 0, 0, 1, CMD_PRINT);
    menu_add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    menu_add_sep(m);
    menu_add_item(m, "Get Info", GrKey_Control_I, 'I', 0, CMD_GET_INFO);
    menu_add_item(m, "Duplicate", GrKey_Control_D, 'D', 0, CMD_DUPLICATE);
    menu_add_item(m, "Put Away", GrKey_Control_Y, 'Y', 1, CMD_PUT_AWAY);
    menu_add_item(m, "Rename...", GrKey_F2, 0, 0, CMD_RENAME);
    menu_add_sep(m);
    menu_add_item(m, "Copy To...", 0, 0, 0, CMD_COPY_TO);
    menu_add_item(m, "Move To...", 0, 0, 0, CMD_MOVE_TO);
    menu_add_item(m, "Delete...", GrKey_Delete, 0, 0, CMD_DELETE);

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

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "View");
    menu_add_item(m, "Icon view", 0, 0, 0, CMD_VIEW_ICON);
    menu_add_item(m, "List view", 0, 0, 1, CMD_VIEW_LIST);
    menu_add_sep(m);
    menu_add_item(m, "by Name", 0, 0, 1, CMD_VIEW_NAME);
    menu_add_item(m, "by Size", 0, 0, 1, CMD_VIEW_SIZE);
    menu_add_item(m, "by Kind", 0, 0, 1, CMD_VIEW_KIND);
    menu_add_item(m, "by Date", 0, 0, 1, CMD_VIEW_DATE);
    menu_add_sep(m);
    menu_add_item(m, "Show hidden files", 0, 0, 0, CMD_SHOW_HIDDEN);
    menu_add_item(m, "Show comments", 0, 0, 0, CMD_SHOW_COMMENTS);
    menu_add_sep(m);
    menu_add_item(m, "Refresh", GrKey_F5, 0, 0, CMD_REFRESH);

    menu_add_window_menu();

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Special");
    menu_add_item(m, "Manage Connections...", 0, 0, 0, CMD_MANAGE_CONNECTIONS);
    menu_add_sep(m);
    menu_add_item(m, "Clean Up", 0, 0, 1, CMD_CLEAN_UP);
    menu_add_item(m, "Empty Trash", 0, 0, 1, CMD_EMPTY_TRASH);
    menu_add_item(m, "Eject", 0, 0, 1, CMD_EJECT);
    menu_add_sep(m);
    menu_add_item(m, "Reboot", 0, 0, !plat_is_dos(), CMD_REBOOT);
    menu_add_item(m, "Shut Down", 0, 0, !plat_is_dos(), CMD_SHUTDOWN);

    menu_add_help_menu();
}

static void
finder_sync_connections(void)
{
    UiState *ui;
    UiMenuItem *item;
    int i, j;

    ui = ui_get();
    for (i = 0; i < ui->nmenus; i++) {
        for (j = 0; j < ui->menus[i].nitems; j++) {
            item = ui_menu_row(&ui->menus[i], j);
            item->disabled =
                !app_connection_menu_enabled(item->command, !item->disabled);
        }
    }
}

void
finder_menu_sync(void)
{
    app_sync_menus();
    finder_sync_connections();
}

int
finder_menu_shortcut(int key)
{
    switch (key) {
    case GrKey_Control_N:
        return CMD_NEW_FOLDER;
    case GrKey_Control_O:
        return CMD_OPEN;
    case GrKey_Control_W:
        return CMD_CLOSE;
    case GrKey_Control_I:
        return CMD_GET_INFO;
    case GrKey_Control_D:
        return CMD_DUPLICATE;
    case GrKey_Control_Y:
        return CMD_PUT_AWAY;
    case GrKey_F3:
        return CMD_VIEWER;
    case GrKey_F2:
        return CMD_RENAME;
    case GrKey_F5:
    case GrKey_Control_R:
        return CMD_REFRESH;
    case GrKey_Control_Q:
        return CMD_QUIT;
    case GrKey_Control_A:
        return CMD_SELECT_ALL;
    case GrKey_Control_X:
        return CMD_CUT;
    case GrKey_Control_C:
        return CMD_COPY;
    case GrKey_Control_V:
        return CMD_PASTE;
    case GrKey_Delete:
        /* DOS reports Delete with GRKBS_SHIFT. Linux maps Shift+Delete
         * to the same key and keeps the shift bit. */
        if (ui_get()->kb_shift) {
            return CMD_DELETE_NOW;
        }
        return CMD_DELETE;
    case GrKey_Control_Backspace:
        return CMD_DELETE;
    default:
        return CMD_NONE;
    }
}

void
finder_menu_command(int cmd, int front)
{
    UiState *ui;
    UiWindow *zoom;

    ui = ui_get();
    switch (cmd) {
    case CMD_FIRST_USE:
        help_show(HELP_FIRST_USE, -1);
        break;
    case CMD_HELP:
        help_front();
        break;
    case CMD_SHORTCUTS:
        help_show(HELP_SHORTCUTS, -1);
        break;
    case CMD_DOS_SHELL:
        app_run_shell();
        break;
    case CMD_ABOUT:
        app_about();
        break;
    case CMD_SETTINGS:
        app_settings();
        break;
    case CMD_VIEWER:
        viewer_launch();
        break;
    case CMD_SEARCH:
        app_search();
        break;
    case CMD_LOCATE:
        app_search_locate();
        break;
    case CMD_NEW_DOC:
        editor_new_untitled();
        break;
    case CMD_CUT:
        app_file_cut();
        break;
    case CMD_COPY:
        app_file_copy();
        break;
    case CMD_PASTE:
        app_file_paste();
        break;
    case CMD_NEW_FOLDER:
        app_new_folder();
        break;
    case CMD_OPEN:
        app_open_selection();
        break;
    case CMD_OPEN_WITH:
        app_open_with();
        break;
    case CMD_CLOSE:
        if (front >= 0 && front < UI_MAX_WINDOWS && ui->windows[front].in_use) {
            ui_close_window(front);
        }
        break;
    case CMD_GET_INFO:
        app_get_info();
        break;
    case CMD_DUPLICATE:
        app_duplicate();
        break;
    case CMD_COPY_TO:
        app_copy_to(0);
        break;
    case CMD_MOVE_TO:
        app_copy_to(1);
        break;
    case CMD_EXTRACT:
        app_extract_zips();
        break;
    case CMD_COMPRESS:
        app_compress_sel();
        break;
    case CMD_DELETE:
        app_delete_sel();
        break;
    case CMD_DELETE_NOW:
        app_delete_now();
        break;
    case CMD_PUT_AWAY:
        app_put_away();
        break;
    case CMD_EMPTY_TRASH:
        app_empty_trash();
        break;
    case CMD_RENAME:
        app_rename_sel();
        break;
    case CMD_EJECT:
        app_eject_sel();
        break;
    case CMD_SHOW_HIDDEN:
        app_toggle_hidden();
        break;
    case CMD_SHOW_COMMENTS:
        app_toggle_comments();
        break;
    case CMD_REFRESH:
        app_refresh_front();
        break;
    case CMD_QUIT:
        app_request_quit();
        break;
    case CMD_REBOOT:
    case CMD_SHUTDOWN:
        app_request_power(cmd == CMD_REBOOT);
        break;
    case CMD_SELECT_ALL:
        app_select_all();
        break;
    case CMD_MAXIMIZE:
        zoom = menu_front_zoom_window();
        if (zoom != NULL) {
            ui_window_end_fullscreen();
            ui_window_zoom_toggle(zoom);
        } else {
            plat_beep();
        }
        break;
    case CMD_DESKTOP:
        app_focus_desktop();
        break;
    case CMD_CLEAR:
        app_clear_sel();
        break;
    case CMD_VIEW_ICON:
        app_set_view(0);
        break;
    case CMD_VIEW_LIST:
        app_set_view(1);
        break;
    case CMD_VIEW_NAME:
    case CMD_VIEW_SIZE:
    case CMD_VIEW_KIND:
    case CMD_VIEW_DATE:
        app_set_sort(cmd - CMD_VIEW_NAME);
        break;
    case CMD_UNDO:
        plat_beep();
        break;
    case CMD_REDO:
        plat_beep();
        break;
    case CMD_PRINT:
    case CMD_CLEAN_UP:
        plat_beep();
        break;
    default:
        break;
    }
}
