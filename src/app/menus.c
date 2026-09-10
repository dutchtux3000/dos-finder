#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "app/menus.h"
#include "app/app.h"
#include "platform/plat.h"

static void
add_item(UiMenu *m, const char *label, int shortcut, char letter,
         int disabled, int cmd)
{
    UiMenuItem *it;
    if (m->nitems >= UI_MAX_ITEMS) {
        return;
    }
    it = &m->items[m->nitems++];
    memset(it, 0, sizeof(*it));
    if (label) {
        strncpy(it->label, label, 31);
    }
    it->shortcut = shortcut;
    it->shortcut_letter = letter;
    it->disabled = disabled;
    it->command = cmd;
}

static void
add_sep(UiMenu *m)
{
    UiMenuItem *it;
    if (m->nitems >= UI_MAX_ITEMS) {
        return;
    }
    it = &m->items[m->nitems++];
    memset(it, 0, sizeof(*it));
    it->separator = 1;
}

void
menus_init(void)
{
    UiState *ui;
    UiMenu *m;
    ui = ui_get();
    ui->nmenus = 0;

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    m->apple = 1;
    add_item(m, "About DOS Finder...", 0, 0, 0, CMD_ABOUT);
    add_sep(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    add_item(m, "New Folder", GrKey_Control_N, 'N', 0, CMD_NEW_FOLDER);
    add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    add_item(m, "Print", 0, 0, 1, CMD_PRINT);
    add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    add_sep(m);
    add_item(m, "Get Info", GrKey_Control_I, 'I', 0, CMD_GET_INFO);
    add_item(m, "Duplicate", GrKey_Control_D, 'D', 0, CMD_DUPLICATE);
    add_item(m, "Put Away", 0, 0, 1, CMD_PUT_AWAY);
    add_sep(m);
    add_item(m, "Eject", GrKey_Control_E, 'E', 1, CMD_EJECT);
    add_item(m, "Copy To...", 0, 0, 0, CMD_COPY_TO);
    add_item(m, "Move To...", 0, 0, 0, CMD_MOVE_TO);
    add_item(m, "Delete...", 0, 0, 0, CMD_DELETE);
    add_sep(m);
    add_item(m, "Quit", GrKey_Control_Q, 'Q', 0, CMD_QUIT);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Edit");
    add_item(m, "Undo", GrKey_Control_Z, 'Z', 1, CMD_UNDO);
    add_sep(m);
    add_item(m, "Cut", GrKey_Control_X, 'X', 1, CMD_CUT);
    add_item(m, "Copy", GrKey_Control_C, 'C', 1, CMD_COPY);
    add_item(m, "Paste", GrKey_Control_V, 'V', 1, CMD_PASTE);
    add_item(m, "Clear", 0, 0, 0, CMD_CLEAR);
    add_item(m, "Select All", GrKey_Control_A, 'A', 0, CMD_SELECT_ALL);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "View");
    add_item(m, "by Icon", 0, 0, 0, CMD_VIEW_ICON);
    add_item(m, "by Name", 0, 0, 1, CMD_VIEW_NAME);
    add_item(m, "by Size", 0, 0, 1, CMD_VIEW_SIZE);
    add_item(m, "by Kind", 0, 0, 1, CMD_VIEW_KIND);
    add_item(m, "by Date", 0, 0, 1, CMD_VIEW_DATE);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Special");
    add_item(m, "Clean Up", 0, 0, 1, CMD_CLEAN_UP);
    add_item(m, "Empty Trash", 0, 0, 1, CMD_EMPTY_TRASH);
    add_item(m, "Erase Disk", 0, 0, 1, CMD_ERASE_DISK);
}

int
menus_shortcut_command(int key)
{
    switch (key) {
    case GrKey_Control_N: return CMD_NEW_FOLDER;
    case GrKey_Control_O: return CMD_OPEN;
    case GrKey_Control_W: return CMD_CLOSE;
    case GrKey_Control_I: return CMD_GET_INFO;
    case GrKey_Control_D: return CMD_DUPLICATE;
    case GrKey_Control_Q: return CMD_QUIT;
    case GrKey_Control_A: return CMD_SELECT_ALL;
    default: return CMD_NONE;
    }
}

void
menus_handle_command(int cmd)
{
    UiState *ui;
    int front;
    ui = ui_get();
    front = ui_window_front();

    switch (cmd) {
    case CMD_ABOUT:
        ui_alert("DOS Finder " FINDER_VERSION "\n32-bit DPMI  |  GNU C89 + MGRX");
        break;
    case CMD_NEW_FOLDER:
        app_new_folder();
        break;
    case CMD_OPEN:
        app_open_selection();
        break;
    case CMD_CLOSE:
        if (front >= 0) {
            if (ui->windows[front].close_query == NULL
                || ui->windows[front].close_query(&ui->windows[front])) {
                ui_window_destroy(front);
            }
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
    case CMD_DELETE:
        app_delete_sel();
        break;
    case CMD_QUIT:
        app_request_quit();
        break;
    case CMD_SELECT_ALL:
        app_select_all();
        break;
    case CMD_CLEAR:
        app_clear_sel();
        break;
    case CMD_VIEW_ICON:
        app_set_view(0, 0);
        break;
    case CMD_VIEW_NAME:
        app_set_view(1, 0);
        break;
    case CMD_VIEW_SIZE:
        app_set_view(1, 1);
        break;
    case CMD_VIEW_KIND:
        app_set_view(1, 2);
        break;
    case CMD_VIEW_DATE:
        app_set_view(1, 3);
        break;
    case CMD_PRINT:
    case CMD_PUT_AWAY:
    case CMD_EJECT:
    case CMD_UNDO:
    case CMD_CUT:
    case CMD_COPY:
    case CMD_PASTE:
    case CMD_CLEAN_UP:
    case CMD_EMPTY_TRASH:
    case CMD_ERASE_DISK:
        plat_beep();
        break;
    default:
        break;
    }
}
