#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "shell/app.h"
#include "shell/connections.h"
#include "shell/prefs.h"
#include "host/app_module.h"
#include "host/menuutil.h"
#include "platform/plat.h"

void
menus_init(void)
{
    app_menu_init();
    app_menu_begin();
    menus_build_finder();
}

static void
sync_menu_bar(uint32_t owner)
{
    if (owner) {
        app_menu_sync();
    } else {
        finder_menu_sync();
    }
}

/* Shift alone does not arrive as a key. Sample it while a menu is open
 * so Extract and Compress retitle before the user chooses the row. */
void
menus_poll_shift(void)
{
    UiState *ui;
    int shift;

    ui = ui_get();
    if (ui->menu_open < 0) {
        return;
    }
    /* A click can set kb_shift before this sample. Sync either way so
     * the open row matches the key that will run the command. */
    shift = plat_shift_down() ? 1 : 0;
    ui->kb_shift = shift;
    sync_menu_bar(app_menu_owner());
}

/* 1 when an enabled flag or a checkmark differs from the last frame.
 * The first sample only fills the record, so opening the desktop does
 * not repaint a menu that is not open. */
static int
menu_marks_changed(void)
{
    static unsigned char was_dis[(UI_MAX_MENUS + 1) * 99];
    static unsigned char was_chk[(UI_MAX_MENUS + 1) * 99];
    static int have, have_n;
    UiState *ui;
    UiMenu *m;
    UiMenuItem *it;
    int i, j, n, items, slot, changed, panels;
    unsigned char dis, chk;

    ui = ui_get();
    changed = 0;
    slot = 0;
    n = ui->nmenus;
    if (n > UI_MAX_MENUS) {
        n = UI_MAX_MENUS;
    }
    panels = n;
    if (ui->submenu.nitems > 0) {
        panels++;
    }
    for (i = 0; i < panels; i++) {
        m = (i < n) ? &ui->menus[i] : &ui->submenu;
        items = m->nitems;
        if (items > 99) {
            items = 99;
        }
        for (j = 0; j < items; j++) {
            if (slot >= (UI_MAX_MENUS + 1) * 99) {
                break;
            }
            it = ui_menu_row(m, j);
            dis = it->disabled ? 1 : 0;
            chk = 0;
            if (ui->handlers.command_checked != NULL
                && ui->handlers.command_checked(it->command)) {
                chk = 1;
            }
            if (!have || was_dis[slot] != dis || was_chk[slot] != chk) {
                changed = 1;
                was_dis[slot] = dis;
                was_chk[slot] = chk;
            }
            slot++;
        }
    }
    if (!have || have_n != slot) {
        changed = 1;
    }
    have_n = slot;
    if (!have) {
        have = 1;
        return 0;
    }
    return changed;
}

void
menus_apply_front(void)
{
    static int was_remote = -1;
    static uint32_t owner;
    uint32_t next_owner;
    const char *label;
    int remote;

    next_owner = app_menu_owner();
    label = prefs_menu_title_enabled() ? app_menu_label() : "";
    if (strcmp(ui_get()->menu_context, label) != 0) {
        strcpy(ui_get()->menu_context, label);
        ui_invalidate(0, 0, UI_SCREEN_W, UI_MENUBAR_H);
    }
    remote = !next_owner && app_connection_front();
    if (owner == next_owner && was_remote == remote) {
        sync_menu_bar(owner);
        /* A highlight already invalidates its row. Repaint the open
         * pulldown only when a check or an enabled flag changed. */
        if (menu_marks_changed()) {
            ui_menu_invalidate_open();
        }
        /* Titles and the stack change on either bar, including a document. */
        menus_sync_windows();
        return;
    }
    ui_menu_close();
    memset(&ui_get()->submenu, 0, sizeof(ui_get()->submenu));
    was_remote = remote;
    owner = next_owner;
    app_menu_begin();
    if (owner) {
        app_menu_build();
    } else {
        menus_build_finder();
        finder_menu_sync();
    }
    ui_invalidate(0, 0, UI_SCREEN_W, UI_MENUBAR_H);
}

int
menus_shortcut_command(int key)
{
    if (key == GrKey_F1) {
        return CMD_HELP;
    }
    if (key == GrKey_Alt_F7) {
        return CMD_SEARCH;
    }
    if ((key == GrKey_Control_Z || key == GrKey_Control_Y)
        && ui_active_edit_field(ui_get()) != NULL) {
        return (key == GrKey_Control_Y || ui_get()->kb_shift) ? CMD_REDO : CMD_UNDO;
    }
    if (app_menu_owner()) return app_menu_shortcut(key);
    return finder_menu_shortcut(key);
}

static int
focused_field_command(UiState *ui, int cmd)
{
    const UiTextField *field;
    UiWindow *w;
    GrEvent ev;

    field = ui_active_edit_field(ui);
    if (field == NULL) return 0;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p2 = GRKEY_KEYCODE;
    ev.kbstat = GRKBS_CTRL;
    switch (cmd) {
    case CMD_UNDO:
        ev.p1 = GrKey_Control_Z;
        break;
    case CMD_REDO:
        ev.p1 = GrKey_Control_Y;
        break;
    case CMD_SELECT_ALL:
        ev.p1 = GrKey_Control_A;
        break;
    case CMD_CUT:
        ev.p1 = GrKey_Control_X;
        break;
    case CMD_COPY:
        ev.p1 = GrKey_Control_C;
        break;
    case CMD_PASTE:
        ev.p1 = GrKey_Control_V;
        break;
    case CMD_CLEAR:
        if (field->sel_a == field->sel_b) return 1;
        ev.p1 = GrKey_Delete;
        break;
    default:
        return 0;
    }
    w = &ui->windows[ui->active_win];
    if (w->capture_key != NULL) {
        w->capture_key(w, &ev);
    }
    return 1;
}

void
menus_handle_command(int cmd)
{
    UiState *ui;
    int front;

    if (cmd >= CMD_WINDOW_BASE && cmd < CMD_WINDOW_BASE + UI_MAX_WINDOWS) {
        ui_window_raise(cmd - CMD_WINDOW_BASE);
        return;
    }
    ui = ui_get();
    front = ui->active_win;
    if (focused_field_command(ui, cmd)) {
        return;
    }
    if (app_menu_command(cmd) || app_menu_action(cmd)) {
        return;
    }
    if (app_connection_command(cmd)) {
        return;
    }
    finder_menu_command(cmd, front);
}
