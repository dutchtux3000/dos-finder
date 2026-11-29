#include "res/resources.h"
#include <string.h>
#include "help/window.h"
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "app/menus.h"
#include "app/app.h"
#include "app/connections.h"
#include "platform/plat.h"
#include "editor/editor.h"
#include "picture/picture.h"
#include "sound/mixer.h"
#include "sound/sound.h"
#include "cd/cdplay.h"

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

/* Same cut add_item uses: 31 characters, and the 32nd byte stays 0. */
static void
clip_menu_label(char *dst, const char *src)
{
    memset(dst, 0, 32);
    if (src != NULL) {
        strncpy(dst, src, 31);
    }
}

/* Slots with in_use set, highest z first. */
static void
window_order(int *order, int *n_out)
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
static UiWindow *
front_zoom_window(void)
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
zoom_item_label(void)
{
    UiWindow *w;

    w = front_zoom_window();
    if (w != NULL && w->zoomed) {
        return "Restore";
    }
    return "Maximize";
}

static int
window_menu_index(void)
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
window_rows_match(const UiMenu *m, const int *order, int n)
{
    UiState *ui;
    char label[32];
    int i, row, dis;

    dis = front_zoom_window() != NULL ? 0 : 1;
    if (m->nitems < 3
        || m->items[0].command != CMD_MAXIMIZE
        || m->items[0].separator
        || m->items[0].disabled != dis
        || strcmp(m->items[0].label, zoom_item_label()) != 0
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
        clip_menu_label(label, ui->windows[order[i]].title);
        if (strcmp(m->items[row].label, label) != 0) {
            return 0;
        }
    }
    return 1;
}

/* Replace the Window rows from the live window list. The title stays.
 * An open Window menu is invalidated before and after, so a shorter
 * list still erases the rows that left. */
static void
menus_sync_windows(void)
{
    UiState *ui;
    UiMenu *m;
    int order[UI_MAX_WINDOWS];
    int idx, n, i, open, hilite_cmd;

    idx = window_menu_index();
    if (idx < 0) {
        return;
    }
    ui = ui_get();
    m = &ui->menus[idx];
    window_order(order, &n);
    if (window_rows_match(m, order, n)) {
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
    add_item(m, zoom_item_label(), 0, 0,
             front_zoom_window() != NULL ? 0 : 1, CMD_MAXIMIZE);
    add_item(m, "Desktop", 0, 0, 0, CMD_DESKTOP);
    add_sep(m);
    if (n == 0) {
        add_item(m, "Empty", 0, 0, 1, CMD_NONE);
    } else {
        for (i = 0; i < n; i++) {
            add_item(m, ui->windows[order[i]].title, 0, 0, 0,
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

static void
add_window_menu(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Window");
    menus_sync_windows();
}

static void
add_help_menu(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Help");
    add_item(m, "Help", GrKey_F1, 0, 0, CMD_HELP);
    add_item(m, "First time use", 0, 0, 0, CMD_FIRST_USE);
}

static void
build_df_menu(UiMenu *m)
{
    memset(m, 0, sizeof(*m));
    m->glyph.draw = ui_draw_df_glyph;
    m->glyph.w = ui_df_glyph_w();
    m->glyph.h = ui_df_glyph_h();
    add_item(m, "About DOS Finder", 0, 0, 0, CMD_ABOUT);
    add_sep(m);
    add_item(m, "Search", GrKey_Alt_F7, 0, 0, CMD_SEARCH);
    add_item(m, "Calculator", 0, 0, 0, CMD_CALC);
    add_item(m, "CD-Player", 0, 0, 0, CMD_CD);
    add_item(m, "Sound mixer", 0, 0, 0, CMD_MIXER);
    add_item(m, "DOS Command Shell", 0, 0, !plat_is_dos(), CMD_DOS_SHELL);
    add_item(m, "Settings", 0, 0, 0, CMD_SETTINGS);
    add_sep(m);
    add_item(m, "Quit to DOS", GrKey_Control_Q, 'Q', 0, CMD_QUIT);
}

static void
menus_build_finder(void)
{
    UiState *ui;
    UiMenu *m;
    ui = ui_get();
    ui->nmenus = 0;

    m = &ui->menus[ui->nmenus++];
    build_df_menu(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    add_item(m, "New Folder", GrKey_Control_N, 'N', 0, CMD_NEW_FOLDER);
    add_item(m, "New text file", 0, 0, 0, CMD_NEW_DOC);
    add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    add_item(m, "Locate", 0, 0, 1, CMD_LOCATE);
    add_item(m, "Extract", 0, 0, 1, CMD_EXTRACT);
    add_item(m, "Compress", 0, 0, 1, CMD_COMPRESS);
    add_item(m, "Print", 0, 0, 1, CMD_PRINT);
    add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    add_sep(m);
    add_item(m, "Get Info", GrKey_Control_I, 'I', 0, CMD_GET_INFO);
    add_item(m, "Duplicate", GrKey_Control_D, 'D', 0, CMD_DUPLICATE);
    add_item(m, "Put Away", GrKey_Control_Y, 'Y', 1, CMD_PUT_AWAY);
    add_item(m, "Rename...", GrKey_F2, 0, 0, CMD_RENAME);
    add_sep(m);
    add_item(m, "Copy To...", 0, 0, 0, CMD_COPY_TO);
    add_item(m, "Move To...", 0, 0, 0, CMD_MOVE_TO);
    add_item(m, "Delete...", GrKey_Delete, 0, 0, CMD_DELETE);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Edit");
    add_item(m, "Undo", GrKey_Control_Z, 'Z', 1, CMD_UNDO);
    add_item(m, "Redo", GrKey_Control_Y, 'Y', 1, CMD_REDO);
    add_sep(m);
    add_item(m, "Cut", GrKey_Control_X, 'X', 0, CMD_CUT);
    add_item(m, "Copy", GrKey_Control_C, 'C', 0, CMD_COPY);
    add_item(m, "Paste", GrKey_Control_V, 'V', 0, CMD_PASTE);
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
    add_sep(m);
    add_item(m, "Refresh", GrKey_F5, 0, 0, CMD_REFRESH);

    add_window_menu();

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Special");
    add_item(m, "Clean Up", 0, 0, 1, CMD_CLEAN_UP);
    add_item(m, "Empty Trash", 0, 0, 1, CMD_EMPTY_TRASH);
    add_item(m, "Eject", 0, 0, 1, CMD_EJECT);
    add_item(m, "Erase Disk", 0, 0, 1, CMD_ERASE_DISK);
    add_sep(m);
    add_item(m, "Manage Connections...", 0, 0, 0, CMD_MANAGE_CONNECTIONS);

    add_help_menu();
}

static void
sync_connection_commands(void)
{
    UiState *ui;
    UiMenuItem *item;
    int i, j;

    ui = ui_get();
    for (i = 0; i < ui->nmenus; i++) {
        for (j = 0; j < ui->menus[i].nitems; j++) {
            item = ui_menu_row(&ui->menus[i], j);
            item->disabled = !app_connection_menu_enabled(item->command, !item->disabled);
        }
    }
}

static void
menus_build_editor(void)
{
    UiState *ui;
    UiMenu *m;
    ui = ui_get();
    ui->nmenus = 0;

    m = &ui->menus[ui->nmenus++];
    build_df_menu(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    add_item(m, "New", GrKey_Control_N, 'N', 0, CMD_NEW_DOC);
    add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    add_item(m, "Save", GrKey_Control_S, 'S', 0, CMD_SAVE);
    add_item(m, "Save As...", 0, 0, 0, CMD_SAVE_AS);
    add_item(m, "Revert", 0, 0, 0, CMD_REVERT);
    add_sep(m);
    add_item(m, "Print", 0, 0, 1, CMD_PRINT);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Edit");
    add_item(m, "Undo", GrKey_Control_Z, 'Z', 1, CMD_UNDO);
    add_item(m, "Redo", GrKey_Control_Y, 'Y', 1, CMD_REDO);
    add_sep(m);
    add_item(m, "Cut", GrKey_Control_X, 'X', 0, CMD_CUT);
    add_item(m, "Copy", GrKey_Control_C, 'C', 0, CMD_COPY);
    add_item(m, "Paste", GrKey_Control_V, 'V', 0, CMD_PASTE);
    add_item(m, "Clear", 0, 0, 0, CMD_CLEAR);
    add_item(m, "Select All", GrKey_Control_A, 'A', 0, CMD_SELECT_ALL);
    add_sep(m);
    add_item(m, "Word Wrap", 0, 0, 0, CMD_WORD_WRAP);

    add_window_menu();
    add_help_menu();
}

static void
menus_build_picture(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    ui->nmenus = 0;

    m = &ui->menus[ui->nmenus++];
    build_df_menu(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    add_sep(m);
    add_item(m, "Image information", GrKey_Control_I, 'I', 0, CMD_PIC_INFO);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Image");
    add_item(m, "Previous image", GrKey_Control_Left, 0, 0, CMD_PIC_PREV);
    add_item(m, "Next image", GrKey_Control_Right, 0, 0, CMD_PIC_NEXT);
    add_sep(m);
    add_item(m, ui->fullscreen ? "Exit fullscreen" : "Fullscreen",
             GrKey_F4, 0, 0, CMD_PIC_FULLSCREEN);
    add_item(m, "Slideshow", 0, 0, 0, CMD_NONE);
    m->items[m->nitems - 1].submenu = 1;
    add_sep(m);
    add_item(m, "Half-size", 0, '0', 0, CMD_PIC_HALF);
    add_item(m, "Full-Size", 0, '1', 0, CMD_PIC_FULL);
    add_item(m, "Double size", 0, '2', 0, CMD_PIC_DOUBLE);
    add_item(m, "Fill screen", 0, '3', 0, CMD_PIC_FILL);
    add_item(m, "Fit screen", 0, '4', 0, CMD_PIC_FIT);
    add_sep(m);
    add_item(m, "Rotate counterclockwise", GrKey_Control_LBracket, '[', 0,
             CMD_PIC_ROT_CCW);
    add_item(m, "Rotate clockwise", GrKey_Control_RBracket, ']', 0,
             CMD_PIC_ROT_CW);

    add_window_menu();
    add_help_menu();

    m = &ui->submenu;
    add_item(m, "5 sec", 0, 0, 0, CMD_PIC_SLIDESHOW_5);
    add_item(m, "10 sec", 0, 0, 0, CMD_PIC_SLIDESHOW_10);
    add_item(m, "30 sec", 0, 0, 0, CMD_PIC_SLIDESHOW_30);
    add_item(m, "1 min", 0, 0, 0, CMD_PIC_SLIDESHOW_60);
    add_sep(m);
    add_item(m, "Stop slideshow", 0, 0, !picture_slideshow_running(),
             CMD_PIC_SLIDESHOW_STOP);
}

static void
sync_picture_slideshow(void)
{
    UiMenu *m;

    m = &ui_get()->submenu;
    m->items[m->nitems - 1].disabled = !picture_slideshow_running();
}

static const char *
sound_play_label(void)
{
    return sound_is_playing() ? "Pause" : "Play";
}

static void
menus_build_sound(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    ui->nmenus = 0;

    m = &ui->menus[ui->nmenus++];
    build_df_menu(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    add_sep(m);
    add_item(m, "Sound information", GrKey_Control_I, 'I', 0, CMD_SND_INFO);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Controls");
    add_item(m, sound_play_label(), GrKey_Space, 0, 0, CMD_SND_PLAY);
    add_item(m, "Stop", GrKey_Control_S, 'S', 0, CMD_SND_STOP);

    add_window_menu();
    add_help_menu();
}

static UiMenuItem g_cd_tracks[PLAT_CD_MAX];
static UiMenuItem g_cd_drives[26];
static int g_cd_saw_file;
static int g_cd_saw_sub;

static void
fill_cd_drives(UiMenu *m)
{
    int i, n;
    const char *lab;

    memset(m, 0, sizeof(*m));
    n = cdplay_drive_count();
    if (n < 0) {
        n = 0;
    }
    if (n > 26) {
        n = 26;
    }
    if (n == 0) {
        add_item(m, "Empty", 0, 0, 1, CMD_NONE);
        return;
    }
    m->more = g_cd_drives;
    m->nitems = n;
    for (i = 0; i < n; i++) {
        memset(&g_cd_drives[i], 0, sizeof(g_cd_drives[i]));
        lab = cdplay_drive_label(i);
        clip_menu_label(g_cd_drives[i].label, lab != NULL ? lab : "");
        g_cd_drives[i].command = CMD_CD_DRIVE_BASE + i;
    }
}

static void
fill_cd_tracks(UiMenu *m)
{
    int i, n;
    const char *lab;

    n = cdplay_track_count();
    if (n < 0) {
        n = 0;
    }
    if (n > PLAT_CD_MAX) {
        n = PLAT_CD_MAX;
    }
    m->more = NULL;
    m->nitems = 0;
    if (n == 0) {
        add_item(m, "Empty", 0, 0, 1, CMD_NONE);
        return;
    }
    m->more = g_cd_tracks;
    m->nitems = n;
    for (i = 0; i < n; i++) {
        memset(&g_cd_tracks[i], 0, sizeof(g_cd_tracks[i]));
        lab = cdplay_track_label(i);
        clip_menu_label(g_cd_tracks[i].label, lab != NULL ? lab : "");
        g_cd_tracks[i].command = CMD_CD_TRACK_BASE + i;
    }
}

static int
cd_menu_index(const char *title)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < ui->nmenus; i++) {
        if (strcmp(ui->menus[i].title, title) == 0) {
            return i;
        }
    }
    return -1;
}

static int
cd_drives_differ(const UiMenu *m)
{
    int n, i;
    const char *lab;

    n = cdplay_drive_count();
    if (n < 0) {
        n = 0;
    }
    if (n > 26) {
        n = 26;
    }
    if (n == 0) {
        return !(m->nitems == 1 && m->more == NULL
                 && m->items[0].disabled
                 && strcmp(m->items[0].label, "Empty") == 0);
    }
    if (m->more != g_cd_drives || m->nitems != n) {
        return 1;
    }
    for (i = 0; i < n; i++) {
        lab = cdplay_drive_label(i);
        if (lab == NULL) {
            lab = "";
        }
        if (strcmp(g_cd_drives[i].label, lab) != 0
            || g_cd_drives[i].command != CMD_CD_DRIVE_BASE + i) {
            return 1;
        }
    }
    return 0;
}

static int
cd_tracks_differ(const UiMenu *m)
{
    int n, i;
    const char *lab;

    n = cdplay_track_count();
    if (n < 0) {
        n = 0;
    }
    if (n > PLAT_CD_MAX) {
        n = PLAT_CD_MAX;
    }
    if (n == 0) {
        return !(m->nitems == 1 && m->more == NULL
                 && m->items[0].disabled
                 && strcmp(m->items[0].label, "Empty") == 0);
    }
    if (m->more != g_cd_tracks || m->nitems != n) {
        return 1;
    }
    for (i = 0; i < n; i++) {
        lab = cdplay_track_label(i);
        if (lab == NULL) {
            lab = "";
        }
        if (strcmp(g_cd_tracks[i].label, lab) != 0
            || g_cd_tracks[i].command != CMD_CD_TRACK_BASE + i) {
            return 1;
        }
    }
    return 0;
}

static void
clamp_open_hilite(UiMenu *m, int *hilite)
{
    if (m == NULL || hilite == NULL || *hilite < 0) {
        return;
    }
    if (m->nitems < 1 || *hilite >= m->nitems) {
        *hilite = -1;
    }
}

/* Drive letters are logged by the platform scan, so refresh only when
 * File or its submenu opens, and once when this bar is built. */
static void
cd_refresh_if_opened(void)
{
    UiState *ui;
    int file_open, sub, refresh;

    ui = ui_get();
    file_open = (ui->menu_open >= 0
                 && ui->menu_open == cd_menu_index("File"));
    sub = ui->menu_sub ? 1 : 0;
    refresh = (file_open && !g_cd_saw_file) || (sub && !g_cd_saw_sub);
    g_cd_saw_file = file_open;
    g_cd_saw_sub = sub;
    if (refresh) {
        cdplay_refresh_drives();
    }
}

static const char *
cd_play_label(void)
{
    return cdplay_is_playing() ? "Pause" : "Play";
}

static void
sync_cd_controls(void)
{
    UiState *ui;
    UiMenu *m;
    UiMenuItem *it;
    const char *label;
    int i, j, can_play, can_prev, can_next, changed;

    label = cd_play_label();
    can_play = cdplay_can_play();
    can_prev = cdplay_can_prev();
    can_next = cdplay_can_next();
    ui = ui_get();
    for (i = 0; i < ui->nmenus; i++) {
        m = &ui->menus[i];
        if (strcmp(m->title, "Controls") != 0) {
            continue;
        }
        changed = 0;
        for (j = 0; j < m->nitems && j < UI_MAX_ITEMS; j++) {
            it = &m->items[j];
            if (it->command == CMD_CD_PLAY) {
                it->disabled = can_play ? 0 : 1;
                if (strcmp(it->label, label) != 0) {
                    changed = 1;
                }
            } else if (it->command == CMD_CD_STOP) {
                it->disabled = can_play ? 0 : 1;
            } else if (it->command == CMD_CD_PREV) {
                it->disabled = can_prev ? 0 : 1;
            } else if (it->command == CMD_CD_NEXT) {
                it->disabled = can_next ? 0 : 1;
            }
        }
        if (!changed) {
            return;
        }
        if (ui->menu_open == i) {
            ui_menu_invalidate_open();
        }
        for (j = 0; j < m->nitems && j < UI_MAX_ITEMS; j++) {
            if (m->items[j].command == CMD_CD_PLAY) {
                clip_menu_label(m->items[j].label, label);
            }
        }
        if (ui->menu_open == i) {
            ui_menu_invalidate_open();
        }
        return;
    }
}

static void
sync_cd_lists(void)
{
    UiState *ui;
    UiMenu *m;
    int idx;

    ui = ui_get();
    if (cd_drives_differ(&ui->submenu)) {
        if (ui->menu_sub) {
            ui_menu_invalidate_open();
        }
        fill_cd_drives(&ui->submenu);
        clamp_open_hilite(&ui->submenu, &ui->menu_sub_hilite);
        if (ui->menu_sub) {
            ui_menu_invalidate_open();
        }
    }
    idx = cd_menu_index("Tracks");
    if (idx < 0) {
        return;
    }
    m = &ui->menus[idx];
    if (!cd_tracks_differ(m)) {
        return;
    }
    if (ui->menu_open == idx) {
        ui_menu_invalidate_open();
    }
    fill_cd_tracks(m);
    if (ui->menu_open == idx) {
        clamp_open_hilite(m, &ui->menu_hilite);
        ui_menu_invalidate_open();
    }
}

static void
menus_build_cd(void)
{
    UiState *ui;
    UiMenu *m;

    cdplay_refresh_drives();
    g_cd_saw_file = 0;
    g_cd_saw_sub = 0;
    ui = ui_get();
    ui->nmenus = 0;

    m = &ui->menus[ui->nmenus++];
    build_df_menu(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    add_item(m, "Open", 0, 0, 0, CMD_NONE);
    m->items[m->nitems - 1].submenu = 1;
    add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    add_sep(m);
    add_item(m, "Track information", GrKey_Control_I, 'I', 0, CMD_CD_INFO);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Controls");
    add_item(m, cd_play_label(), GrKey_Space, 0, cdplay_can_play() ? 0 : 1,
             CMD_CD_PLAY);
    add_item(m, "Stop", GrKey_Control_S, 'S', cdplay_can_play() ? 0 : 1,
             CMD_CD_STOP);
    add_sep(m);
    add_item(m, "Previous", GrKey_Control_Left, 0,
             cdplay_can_prev() ? 0 : 1, CMD_CD_PREV);
    add_item(m, "Next", GrKey_Control_Right, 0,
             cdplay_can_next() ? 0 : 1, CMD_CD_NEXT);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Tracks");
    fill_cd_tracks(m);

    add_window_menu();
    add_help_menu();
    fill_cd_drives(&ui->submenu);
}

static void
menus_build_calc(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    ui->nmenus = 0;
    m = &ui->menus[ui->nmenus++];
    build_df_menu(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Edit");
    add_item(m, "Cut", GrKey_Control_X, 'X', 1, CMD_CUT);
    add_item(m, "Copy", GrKey_Control_C, 'C', 0, CMD_COPY);
    add_item(m, "Paste", GrKey_Control_V, 'V', 0, CMD_PASTE);
    add_item(m, "Clear", 0, 0, 0, CMD_CLEAR);
    add_item(m, "Select All", GrKey_Control_A, 'A', 0, CMD_SELECT_ALL);

    add_window_menu();
    add_help_menu();
}

void
menus_init(void)
{
    menus_build_finder();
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
    app_sync_menus();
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

static void
sync_editor_undo(void)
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

/* Play becomes Pause while the file is playing. Invalidate an open
 * Controls menu before the text changes, then again so a wider row
 * is covered. */
static void
sync_sound_controls(void)
{
    UiState *ui;
    UiMenu *m;
    UiMenuItem *it;
    const char *label;
    int i, j;

    label = sound_play_label();
    ui = ui_get();
    for (i = 0; i < ui->nmenus; i++) {
        m = &ui->menus[i];
        if (strcmp(m->title, "Controls") != 0) {
            continue;
        }
        for (j = 0; j < m->nitems; j++) {
            it = &m->items[j];
            if (it->separator || it->command != CMD_SND_PLAY) {
                continue;
            }
            if (strcmp(it->label, label) == 0) {
                return;
            }
            if (ui->menu_open == i) {
                ui_menu_invalidate_open();
            }
            clip_menu_label(it->label, label);
            if (ui->menu_open == i) {
                ui_menu_invalidate_open();
            }
            return;
        }
    }
}

void
menus_apply_front(void)
{
    static int mode = -1;
    int want;

    /* Before the frame paints, so the focused picture's colors are
     * the ones on screen. A folder or document in front leaves them. */
    picture_sync_palette();
    /* 0 finder, 1 editor, 2 picture, 3 calculator, 4 sound, 5 cd,
     * 6 remote folder, 7 fullscreen picture. */
    if (app_calc_front_is()) {
        want = 3;
    } else if (editor_front_is_doc()) {
        want = 1;
    } else if (picture_front_is()) {
        want = ui_get()->fullscreen ? 7 : 2;
    } else if (sound_front_is()) {
        want = 4;
    } else if (cdplay_front_is()) {
        want = 5;
    } else if (app_connection_front()) {
        want = 6;
    } else {
        want = 0;
    }
    if (want == mode) {
        if (want == 0 || want == 6) {
            app_sync_menus();
            sync_connection_commands();
        } else if (want == 1) {
            sync_editor_undo();
        } else if (want == 2 || want == 7) {
            sync_picture_slideshow();
        } else if (want == 4) {
            sync_sound_controls();
        } else if (want == 5) {
            cd_refresh_if_opened();
            sync_cd_controls();
            sync_cd_lists();
        }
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
    mode = want;
    if (want == 3) {
        menus_build_calc();
    } else if (want == 1) {
        menus_build_editor();
        sync_editor_undo();
    } else if (want == 2 || want == 7) {
        menus_build_picture();
    } else if (want == 4) {
        menus_build_sound();
    } else if (want == 5) {
        menus_build_cd();
    } else {
        menus_build_finder();
        app_sync_menus();
        sync_connection_commands();
    }
    ui_invalidate(0, 0, UI_SCREEN_W, UI_MENUBAR_H);
}

int
menus_shortcut_command(int key)
{
    if (key == GrKey_F1) return CMD_HELP;
    if (key == GrKey_Alt_F7) {
        return CMD_SEARCH;
    }
    if ((key == GrKey_Control_Z || key == GrKey_Control_Y)
        && ui_active_edit_field(ui_get()) != NULL) {
        return (key == GrKey_Control_Y || ui_get()->kb_shift) ? CMD_REDO : CMD_UNDO;
    }
    if (app_calc_front_is()) {
        switch (key) {
        case GrKey_Control_W: return CMD_CLOSE;
        case GrKey_Control_Q: return CMD_QUIT;
        case GrKey_Control_C: return CMD_COPY;
        case GrKey_Control_V: return CMD_PASTE;
        case GrKey_Control_A: return CMD_SELECT_ALL;
        default: return CMD_NONE;
        }
    }
    if (editor_front_is_doc()) {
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
        default: return CMD_NONE;
        }
    }
    if (picture_front_is()) {
        /* Linux delivers the digit with Ctrl still in kbstat.
         * DOS Ctrl+2 is ASCII 0, scan 3 (GrKey_Control_At). The INT
         * 15h hook stores Ctrl+0, 1, 3, and 4 the same way, and
         * getkey() reports those as 0x100 + scan. kbstat is read
         * later, so the scan itself is the chord. */
        if (key == GrKey_Control_At) {
            return CMD_PIC_DOUBLE;
        }
        if (key == 0x010b) {
            return CMD_PIC_HALF;
        }
        if (key == 0x0102) {
            return CMD_PIC_FULL;
        }
        if (key == 0x0104) {
            return CMD_PIC_FILL;
        }
        if (key == 0x0105) {
            return CMD_PIC_FIT;
        }
        /* Linux reports Ctrl+Left as GrKey_Control_Left. DOS does too,
         * and also sets the Ctrl bit on the plain arrow. */
        if (key == GrKey_Control_Left
            || (ui_get()->kb_ctrl && key == GrKey_Left)) {
            return CMD_PIC_PREV;
        }
        if (key == GrKey_Control_Right
            || (ui_get()->kb_ctrl && key == GrKey_Right)) {
            return CMD_PIC_NEXT;
        }
        /* Ctrl+[ is ASCII 27, the same code as Escape. Linux reports
         * that with CTRL in kbstat. A real BIOS hook stores scan 0xD0
         * as 0x01D0 so the chord does not depend on the shift flags.
         * DOSBox leaves the BIOS Escape, so the CTRL bit is the other
         * path. Ctrl+] is ASCII 29, or 0x01D1 from that hook. */
        if (key == 0x01d0
            || (ui_get()->kb_ctrl && key == GrKey_Control_LBracket)) {
            return CMD_PIC_ROT_CCW;
        }
        if (key == 0x01d1 || key == GrKey_Control_RBracket) {
            return CMD_PIC_ROT_CW;
        }
        if (ui_get()->kb_ctrl) {
            if (key == '0') {
                return CMD_PIC_HALF;
            }
            if (key == '1') {
                return CMD_PIC_FULL;
            }
            if (key == '2') {
                return CMD_PIC_DOUBLE;
            }
            if (key == '3') {
                return CMD_PIC_FILL;
            }
            if (key == '4') {
                return CMD_PIC_FIT;
            }
        }
        switch (key) {
        case GrKey_F4: return CMD_PIC_FULLSCREEN;
        case GrKey_Control_O: return CMD_OPEN;
        case GrKey_Control_W: return CMD_CLOSE;
        case GrKey_Control_I: return CMD_PIC_INFO;
        case GrKey_Control_Q: return CMD_QUIT;
        default: return CMD_NONE;
        }
    }
    if (sound_front_is()) {
        if (key == GrKey_Space) {
            return CMD_SND_PLAY;
        }
        switch (key) {
        case GrKey_Control_O: return CMD_OPEN;
        case GrKey_Control_W: return CMD_CLOSE;
        case GrKey_Control_I: return CMD_SND_INFO;
        case GrKey_Control_S: return CMD_SND_STOP;
        case GrKey_Control_Q: return CMD_QUIT;
        default: return CMD_NONE;
        }
    }
    if (cdplay_front_is()) {
        if (key == GrKey_Space) {
            return CMD_CD_PLAY;
        }
        if (key == GrKey_Control_Left
            || (ui_get()->kb_ctrl && key == GrKey_Left)) {
            return CMD_CD_PREV;
        }
        if (key == GrKey_Control_Right
            || (ui_get()->kb_ctrl && key == GrKey_Right)) {
            return CMD_CD_NEXT;
        }
        switch (key) {
        case GrKey_Control_W: return CMD_CLOSE;
        case GrKey_Control_I: return CMD_CD_INFO;
        case GrKey_Control_S: return CMD_CD_STOP;
        case GrKey_Control_Q: return CMD_QUIT;
        default: return CMD_NONE;
        }
    }
    switch (key) {
    case GrKey_Control_N: return CMD_NEW_FOLDER;
    case GrKey_Control_O: return CMD_OPEN;
    case GrKey_Control_W: return CMD_CLOSE;
    case GrKey_Control_I: return CMD_GET_INFO;
    case GrKey_Control_D: return CMD_DUPLICATE;
    case GrKey_Control_Y: return CMD_PUT_AWAY;
    case GrKey_F2: return CMD_RENAME;
    case GrKey_F5:
    case GrKey_Control_R: return CMD_REFRESH;
    case GrKey_Control_Q: return CMD_QUIT;
    case GrKey_Control_A: return CMD_SELECT_ALL;
    case GrKey_Control_X: return CMD_CUT;
    case GrKey_Control_C: return CMD_COPY;
    case GrKey_Control_V: return CMD_PASTE;
    case GrKey_Delete:
        /* DOS reports Delete with GRKBS_SHIFT. Linux maps Shift+Delete
         * to the same key and keeps the shift bit. */
        if (ui_get()->kb_shift) {
            return CMD_DELETE_NOW;
        }
        return CMD_DELETE;
    case GrKey_Control_Backspace:
        return CMD_DELETE;
    default: return CMD_NONE;
    }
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
    case CMD_UNDO: ev.p1 = GrKey_Control_Z; break;
    case CMD_REDO: ev.p1 = GrKey_Control_Y; break;
    case CMD_SELECT_ALL: ev.p1 = GrKey_Control_A; break;
    case CMD_CUT: ev.p1 = GrKey_Control_X; break;
    case CMD_COPY: ev.p1 = GrKey_Control_C; break;
    case CMD_PASTE: ev.p1 = GrKey_Control_V; break;
    case CMD_CLEAR:
        if (field->sel_a == field->sel_b) return 1;
        ev.p1 = GrKey_Delete;
        break;
    default: return 0;
    }
    w = &ui->windows[ui->active_win];
    if (w->capture_key != NULL) w->capture_key(w, &ev);
    return 1;
}

void
menus_handle_command(int cmd)
{
    UiState *ui;
    int front;

    if (cmd >= CMD_CD_DRIVE_BASE && cmd < CMD_CD_TRACK_BASE) {
        cdplay_choose_drive(cmd - CMD_CD_DRIVE_BASE);
        return;
    }
    if (cmd >= CMD_CD_TRACK_BASE && cmd < CMD_WINDOW_BASE) {
        cdplay_choose_track(cmd - CMD_CD_TRACK_BASE);
        return;
    }
    if (cmd >= CMD_WINDOW_BASE && cmd < CMD_WINDOW_BASE + UI_MAX_WINDOWS) {
        ui_window_raise(cmd - CMD_WINDOW_BASE);
        return;
    }
    ui = ui_get();
    front = ui->active_win;
    if (focused_field_command(ui, cmd)) return;
    if (app_calc_front_is() && app_calc_command(cmd)) {
        return;
    }

    if (app_connection_command(cmd)) return;

    switch (cmd) {
    case CMD_FIRST_USE:
        help_show(HELP_FIRST_USE, -1);
        break;
    case CMD_HELP:
        help_front();
        break;
    case CMD_DOS_SHELL:
        app_run_shell();
        break;
    case CMD_ABOUT:
        app_about();
        break;
    case CMD_CALC:
        app_calc();
        break;
    case CMD_MIXER:
        mixer_show();
        break;
    case CMD_CD:
        app_cd_player();
        break;
    case CMD_SETTINGS:
        app_settings();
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
    case CMD_SAVE:
        if (editor_front()) {
            editor_save(editor_front());
        }
        break;
    case CMD_SAVE_AS:
        if (editor_front()) {
            editor_save_as(editor_front());
        }
        break;
    case CMD_REVERT:
        if (editor_front()) {
            editor_revert(editor_front());
        }
        break;
    case CMD_CUT:
        if (editor_front()) {
            editor_cut(editor_front());
        } else {
            app_file_cut();
        }
        break;
    case CMD_COPY:
        if (editor_front()) {
            editor_copy(editor_front());
        } else {
            app_file_copy();
        }
        break;
    case CMD_PASTE:
        if (editor_front()) {
            editor_paste(editor_front());
        } else {
            app_file_paste();
        }
        break;
    case CMD_NEW_FOLDER:
        app_new_folder();
        break;
    case CMD_OPEN:
        if (picture_front_is()) {
            picture_open_another();
        } else if (sound_front_is()) {
            sound_open_another();
        } else {
            app_open_selection();
        }
        break;
    case CMD_SND_INFO:
        sound_show_info();
        break;
    case CMD_SND_PLAY:
        sound_press_play();
        break;
    case CMD_SND_STOP:
        sound_press_stop();
        break;
    case CMD_CD_INFO:
        cdplay_show_info();
        break;
    case CMD_CD_PLAY:
        cdplay_press_play();
        break;
    case CMD_CD_STOP:
        cdplay_press_stop();
        break;
    case CMD_CD_PREV:
        cdplay_press_prev();
        break;
    case CMD_CD_NEXT:
        cdplay_press_next();
        break;
    case CMD_PIC_INFO:
        picture_show_info();
        break;
    case CMD_PIC_HALF:
        picture_set_zoom(PIC_ZOOM_HALF);
        break;
    case CMD_PIC_FULL:
        picture_set_zoom(PIC_ZOOM_FULL);
        break;
    case CMD_PIC_DOUBLE:
        picture_set_zoom(PIC_ZOOM_DOUBLE);
        break;
    case CMD_PIC_FILL:
        picture_set_zoom(PIC_ZOOM_FILL);
        break;
    case CMD_PIC_FIT:
        picture_set_zoom(PIC_ZOOM_FIT);
        break;
    case CMD_PIC_PREV:
        picture_step(-1);
        break;
    case CMD_PIC_NEXT:
        picture_step(1);
        break;
    case CMD_PIC_ROT_CCW:
        picture_rotate(0);
        break;
    case CMD_PIC_ROT_CW:
        picture_rotate(1);
        break;
    case CMD_PIC_FULLSCREEN:
        if (front >= 0) {
            ui_window_toggle_fullscreen(&ui->windows[front]);
        }
        break;
    case CMD_PIC_SLIDESHOW_5:
        picture_slideshow_set(5);
        break;
    case CMD_PIC_SLIDESHOW_10:
        picture_slideshow_set(10);
        break;
    case CMD_PIC_SLIDESHOW_30:
        picture_slideshow_set(30);
        break;
    case CMD_PIC_SLIDESHOW_60:
        picture_slideshow_set(60);
        break;
    case CMD_PIC_SLIDESHOW_STOP:
        picture_slideshow_set(0);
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
    case CMD_REFRESH:
        app_refresh_front();
        break;
    case CMD_QUIT:
        app_request_quit();
        break;
    case CMD_SELECT_ALL:
        app_select_all();
        break;
    case CMD_WORD_WRAP:
        editor_toggle_wrap();
        break;
    case CMD_MAXIMIZE:
        {
            UiWindow *zoom;
            zoom = front_zoom_window();
            if (zoom != NULL) {
                ui_window_end_fullscreen();
                ui_window_zoom_toggle(zoom);
            } else {
                plat_beep();
            }
        }
        break;
    case CMD_DESKTOP:
        app_focus_desktop();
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
    case CMD_UNDO:
        if (editor_front_is_doc()) {
            editor_undo(editor_front());
        } else {
            plat_beep();
        }
        break;
    case CMD_REDO:
        if (editor_front_is_doc()) {
            editor_redo(editor_front());
        } else {
            plat_beep();
        }
        break;
    case CMD_PRINT:
    case CMD_CLEAN_UP:
    case CMD_ERASE_DISK:
        plat_beep();
        break;
    default:
        break;
    }
}
