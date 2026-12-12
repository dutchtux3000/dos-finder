#include <string.h>
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/selection.h"
#include "shell/connections.h"
#include "shell/file_clipboard.h"
#include "shell/menus.h"
#include "platform/plat.h"
#include "apps/search/search.h"
#include "host/assoc.h"

void
app_set_view(int view, int sort)
{
    FolderView *m;
    m = app_selection_front_folder();
    if (m == NULL) {
        plat_beep();
        return;
    }
    if (m->view != view) {
        UiState *ui;

        ui = ui_get();
        ui->windows[ui->active_win].scroll_x = 0;
    }
    if (view == 0) {
        m->view = 0;
    } else {
        folder_state_choose_column(m, sort, m->view == 1);
    }
    app_sync_menus();
    ui_mark_dirty();
}

int
app_view_checked(int cmd)
{
    FolderView *m;
    int checked;

    checked = cd_menu_checked(cmd);
    if (checked >= 0) {
        return checked;
    }
    checked = picture_menu_checked(cmd);
    if (checked >= 0) {
        return checked;
    }
    checked = editor_menu_checked(cmd);
    if (checked >= 0) {
        return checked;
    }
    checked = sound_menu_checked(cmd);
    if (checked >= 0) {
        return checked;
    }
    if (cmd >= CMD_WINDOW_BASE && cmd < CMD_WINDOW_BASE + UI_MAX_WINDOWS) {
        return ui_window_front() == (cmd - CMD_WINDOW_BASE);
    }
    if (cmd == CMD_DESKTOP) {
        return ui_window_front() < 0;
    }
    m = app_selection_front_folder();
    if (cmd == CMD_VIEW_ICON) {
        return m == NULL || m->view == 0;
    }
    if (m == NULL || m->view == 0) {
        return 0;
    }
    if (cmd == CMD_VIEW_NAME) {
        return m->sort == 0;
    }
    if (cmd == CMD_VIEW_SIZE) {
        return m->sort == 1;
    }
    if (cmd == CMD_VIEW_KIND) {
        return m->sort == 2;
    }
    if (cmd == CMD_VIEW_DATE) {
        return m->sort == 3;
    }
    return 0;
}

/* Shift retitles Extract and Compress. Invalidate the open pulldown
 * before the text changes, then again so a wider row is covered. */
static void
set_archive_label(UiMenuItem *it, const char *label, int *painted)
{
    if (strcmp(it->label, label) == 0) {
        return;
    }
    if (!*painted) {
        ui_menu_invalidate_open();
        *painted = 1;
    }
    strncpy(it->label, label, sizeof(it->label) - 1);
    it->label[sizeof(it->label) - 1] = '\0';
}

void
app_sync_menus(void)
{
    UiState *ui;
    const UiTextField *field;
    FolderView *m;
    int i, j, files, vols, paste_on, zip_on, compress_on, eject_on;
    int put_on, empty_on, label_paint;
    const char *extract_label;
    const char *compress_label;
    UiMenu *vm;
    ui = ui_get();
    field = ui_active_edit_field(ui);
    m = app_selection_front_folder();
    files = app_selection_copyable(&vols);
    paste_on = app_file_can_paste();
    zip_on = app_selection_has_zip();
    compress_on = files > 0;
    eject_on = app_connection_eject_target() != 0 || app_selection_cdrom() != 0;
    put_on = m != NULL && files > 0 && fs_trash_is(m->path);
    empty_on = fs_trash_count() > 0;
    extract_label = ui->kb_shift ? "Extract to" : "Extract";
    compress_label = ui->kb_shift ? "Compress to" : "Compress";
    for (i = 0; i < ui->nmenus; i++) {
        vm = &ui->menus[i];
        if (strcmp(vm->title, "File") == 0) {
            label_paint = 0;
            for (j = 0; j < vm->nitems; j++) {
                if (vm->items[j].command == CMD_EXTRACT) {
                    set_archive_label(&vm->items[j], extract_label, &label_paint);
                    vm->items[j].disabled = !zip_on;
                } else if (vm->items[j].command == CMD_COMPRESS) {
                    set_archive_label(&vm->items[j], compress_label, &label_paint);
                    vm->items[j].disabled = !compress_on;
                } else if (vm->items[j].command == CMD_LOCATE) {
                    vm->items[j].disabled = !app_search_can_locate();
                } else if (vm->items[j].command == CMD_OPEN_WITH) {
                    vm->items[j].disabled = !app_open_with_enabled();
                } else if (vm->items[j].command == CMD_PUT_AWAY) {
                    vm->items[j].disabled = !put_on;
                }
            }
            if (label_paint) {
                ui_menu_invalidate_open();
            }
        } else if (strcmp(vm->title, "Special") == 0) {
            for (j = 0; j < vm->nitems; j++) {
                if (vm->items[j].command == CMD_EJECT) {
                    vm->items[j].disabled = !eject_on;
                } else if (vm->items[j].command == CMD_EMPTY_TRASH) {
                    vm->items[j].disabled = !empty_on;
                }
            }
        } else if (strcmp(vm->title, "View") == 0) {
            for (j = 0; j < vm->nitems; j++) {
                if (vm->items[j].command == CMD_VIEW_ICON) {
                    vm->items[j].disabled = 0;
                } else if (vm->items[j].command >= CMD_VIEW_NAME
                           && vm->items[j].command <= CMD_VIEW_DATE) {
                    vm->items[j].disabled = (m == NULL);
                } else if (vm->items[j].command == CMD_REFRESH) {
                    vm->items[j].disabled =
                        (m == NULL && !app_selection_desktop_front());
                }
            }
        } else if (strcmp(vm->title, "Edit") == 0) {
            for (j = 0; j < vm->nitems; j++) {
                UiMenuItem *item = &vm->items[j];

                if (item->command == CMD_CUT || item->command == CMD_COPY) {
                    item->disabled = field != NULL ? field->sel_a == field->sel_b
                                                         || (item->command == CMD_COPY
                                                             && field->masked)
                                                   : files <= 0 && !vols;
                } else if (item->command == CMD_PASTE) {
                    item->disabled = field == NULL && !paste_on;
                } else if (item->command == CMD_CLEAR) {
                    item->disabled = field != NULL && field->sel_a == field->sel_b;
                } else if (item->command == CMD_UNDO) {
                    item->disabled = field == NULL || field->undo_pos == 0;
                } else if (item->command == CMD_REDO) {
                    item->disabled =
                        field == NULL || field->undo_pos >= field->undo_count;
                }
            }
        }
    }
}
