#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "host/menuutil.h"
#include "platform/plat.h"
#include "res/resources.h"

void
menu_add_item(UiMenu *m, const char *label, int shortcut, char letter,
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

void
menu_add_sep(UiMenu *m)
{
    UiMenuItem *it;
    if (m->nitems >= UI_MAX_ITEMS) {
        return;
    }
    it = &m->items[m->nitems++];
    memset(it, 0, sizeof(*it));
    it->separator = 1;
}

/* Same cut menu_add_item uses: 31 characters, and the 32nd byte stays 0. */
void
menu_clip_label(char *dst, const char *src)
{
    memset(dst, 0, 32);
    if (src != NULL) {
        strncpy(dst, src, 31);
    }
}

/* Slots with in_use set, highest z first. */
static void
menu_window_order(int *order, int *n_out)
{
    UiState *ui;
    int i, n, j, z;

    ui = ui_get();
    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) {
            continue;
        }
        z = ui->windows[i].z;
        j = n;
        while (j > 0 && ui->windows[order[j - 1]].z < z) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
        n++;
    }
    *n_out = n;
}

/* The title-bar zoom box is drawn only on the front window, and only
 * when that window has one. A zoomed window's box restores instead. */
UiWindow *
menu_front_zoom_window(void)
{
    UiState *ui;
    UiWindow *w;
    int front;

    ui = ui_get();
    front = ui_window_front();
    if (front < 0) {
        return NULL;
    }
    w = &ui->windows[front];
    if (!w->in_use || !w->has_zoom) {
        return NULL;
    }
    return w;
}

static const char *
menu_zoom_label(void)
{
    UiWindow *w;

    w = menu_front_zoom_window();
    if (w != NULL && w->zoomed) {
        return "Restore";
    }
    return "Maximize";
}

static int
menu_window_index(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < ui->nmenus; i++) {
        if (strcmp(ui->menus[i].title, "Window") == 0) {
            return i;
        }
    }
    return -1;
}

static int
menu_window_rows_match(const UiMenu *m, const int *order, int n)
{
    UiState *ui;
    char label[32];
    int i, row, dis;

    dis = menu_front_zoom_window() != NULL ? 0 : 1;
    if (m->nitems < 3
        || m->items[0].command != CMD_MAXIMIZE
        || m->items[0].separator
        || m->items[0].disabled != dis
        || strcmp(m->items[0].label, menu_zoom_label()) != 0
        || m->items[1].command != CMD_DESKTOP
        || !m->items[2].separator) {
        return 0;
    }
    if (n == 0) {
        return m->nitems == 4
            && m->items[3].disabled
            && !m->items[3].separator
            && strcmp(m->items[3].label, "Empty") == 0;
    }
    if (m->nitems != n + 3) {
        return 0;
    }
    ui = ui_get();
    for (i = 0; i < n; i++) {
        row = i + 3;
        if (m->items[row].separator || m->items[row].disabled) {
            return 0;
        }
        if (m->items[row].command != CMD_WINDOW_BASE + order[i]) {
            return 0;
        }
        menu_clip_label(label, ui->windows[order[i]].title);
        if (strcmp(m->items[row].label, label) != 0) {
            return 0;
        }
    }
    return 1;
}

/* Replace the Window rows from the live window list. The title stays.
 * An open Window menu is invalidated before and after, so a shorter
 * list still erases the rows that left. */
void
menus_sync_windows(void)
{
    UiState *ui;
    UiMenu *m;
    int order[UI_MAX_WINDOWS];
    int idx, n, i, open, hilite_cmd;

    idx = menu_window_index();
    if (idx < 0) {
        return;
    }
    ui = ui_get();
    m = &ui->menus[idx];
    menu_window_order(order, &n);
    if (menu_window_rows_match(m, order, n)) {
        return;
    }
    open = (ui->menu_open == idx);
    hilite_cmd = -1;
    if (open && ui->menu_hilite >= 0 && ui->menu_hilite < m->nitems) {
        hilite_cmd = m->items[ui->menu_hilite].command;
    }
    if (open) {
        ui_menu_invalidate_open();
    }
    m->nitems = 0;
    menu_add_item(m, menu_zoom_label(), 0, 0,
                  menu_front_zoom_window() != NULL ? 0 : 1, CMD_MAXIMIZE);
    menu_add_item(m, "Desktop", 0, 0, 0, CMD_DESKTOP);
    menu_add_sep(m);
    if (n == 0) {
        menu_add_item(m, "Empty", 0, 0, 1, CMD_NONE);
    } else {
        for (i = 0; i < n; i++) {
            menu_add_item(m, ui->windows[order[i]].title, 0, 0, 0,
                          CMD_WINDOW_BASE + order[i]);
        }
    }
    if (open) {
        ui->menu_hilite = -1;
        for (i = 0; i < m->nitems; i++) {
            if (m->items[i].command == hilite_cmd
                && !m->items[i].disabled && !m->items[i].separator) {
                ui->menu_hilite = i;
                break;
            }
        }
        ui_menu_invalidate_open();
    }
}

void
menu_add_window_menu(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Window");
    menus_sync_windows();
}

void
menu_add_help_menu(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Help");
    menu_add_item(m, "Help", GrKey_F1, 0, 0, CMD_HELP);
    menu_add_item(m, "First time use", 0, 0, 0, CMD_FIRST_USE);
}

void
menu_build_df(UiMenu *m)
{
    memset(m, 0, sizeof(*m));
    m->glyph.draw = ui_draw_df_glyph;
    m->glyph.w = ui_df_glyph_w();
    m->glyph.h = ui_df_glyph_h();
    menu_add_item(m, "About DOS Finder", 0, 0, 0, CMD_ABOUT);
    menu_add_sep(m);
    menu_add_item(m, "Search", GrKey_Alt_F7, 0, 0, CMD_SEARCH);
    menu_add_item(m, "Calculator", 0, 0, 0, CMD_CALC);
    menu_add_item(m, "CD-Player", 0, 0, 0, CMD_CD);
    menu_add_item(m, "Sound mixer", 0, 0, 0, CMD_MIXER);
    menu_add_item(m, "DOS Command Shell", 0, 0, !plat_is_dos(), CMD_DOS_SHELL);
    menu_add_item(m, "Settings", 0, 0, 0, CMD_SETTINGS);
    menu_add_sep(m);
    menu_add_item(m, "Quit to DOS", GrKey_Control_Q, 'Q', 0, CMD_QUIT);
}
