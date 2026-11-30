#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "apps/cd/cdplay.h"
#include "platform/plat.h"
#include "host/host.h"
#include "host/menuutil.h"

static UiMenuItem g_cd_tracks[PLAT_CD_MAX];
static UiMenuItem g_cd_drives[26];
static int g_cd_saw_file;
static int g_cd_saw_sub;

static void
cd_fill_drives(UiMenu *m)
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
        menu_add_item(m, "Empty", 0, 0, 1, CMD_NONE);
        return;
    }
    m->more = g_cd_drives;
    m->nitems = n;
    for (i = 0; i < n; i++) {
        memset(&g_cd_drives[i], 0, sizeof(g_cd_drives[i]));
        lab = cdplay_drive_label(i);
        menu_clip_label(g_cd_drives[i].label, lab != NULL ? lab : "");
        g_cd_drives[i].command = CMD_CD_DRIVE_BASE + i;
    }
}

static void
cd_fill_tracks(UiMenu *m)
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
        menu_add_item(m, "Empty", 0, 0, 1, CMD_NONE);
        return;
    }
    m->more = g_cd_tracks;
    m->nitems = n;
    for (i = 0; i < n; i++) {
        memset(&g_cd_tracks[i], 0, sizeof(g_cd_tracks[i]));
        lab = cdplay_track_label(i);
        menu_clip_label(g_cd_tracks[i].label, lab != NULL ? lab : "");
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
cd_clamp_hilite(UiMenu *m, int *hilite)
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
cd_menu_play_label(void)
{
    return cdplay_is_playing() ? "Pause" : "Play";
}

static void
cd_sync_controls(void)
{
    UiState *ui;
    UiMenu *m;
    UiMenuItem *it;
    const char *label;
    int i, j, can_play, can_prev, can_next, changed;

    label = cd_menu_play_label();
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
                menu_clip_label(m->items[j].label, label);
            }
        }
        if (ui->menu_open == i) {
            ui_menu_invalidate_open();
        }
        return;
    }
}

static void
cd_sync_lists(void)
{
    UiState *ui;
    UiMenu *m;
    int idx;

    ui = ui_get();
    if (cd_drives_differ(&ui->submenu)) {
        if (ui->menu_sub) {
            ui_menu_invalidate_open();
        }
        cd_fill_drives(&ui->submenu);
        cd_clamp_hilite(&ui->submenu, &ui->menu_sub_hilite);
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
    cd_fill_tracks(m);
    if (ui->menu_open == idx) {
        cd_clamp_hilite(m, &ui->menu_hilite);
        ui_menu_invalidate_open();
    }
}

static void
cd_sync_bar(void)
{
    cd_refresh_if_opened();
    cd_sync_controls();
    cd_sync_lists();
}

void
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
    menu_build_df(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "Open", 0, 0, 0, CMD_NONE);
    m->items[m->nitems - 1].submenu = 1;
    menu_add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    menu_add_sep(m);
    menu_add_item(m, "Track information", GrKey_Control_I, 'I', 0, CMD_CD_INFO);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Controls");
    menu_add_item(m, cd_menu_play_label(), GrKey_Space, 0,
                  cdplay_can_play() ? 0 : 1, CMD_CD_PLAY);
    menu_add_item(m, "Stop", GrKey_Control_S, 'S',
                  cdplay_can_play() ? 0 : 1, CMD_CD_STOP);
    menu_add_sep(m);
    menu_add_item(m, "Previous", GrKey_Control_Left, 0,
                  cdplay_can_prev() ? 0 : 1, CMD_CD_PREV);
    menu_add_item(m, "Next", GrKey_Control_Right, 0,
                  cdplay_can_next() ? 0 : 1, CMD_CD_NEXT);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Tracks");
    cd_fill_tracks(m);

    menu_add_window_menu();
    menu_add_help_menu();
    cd_fill_drives(&ui->submenu);
}

static int
cd_mode(void)
{
    return cdplay_front_is() ? 5 : 0;
}

static int
cd_shortcut(int key)
{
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

int
cd_menu_command(int cmd)
{
    if (cmd >= CMD_CD_DRIVE_BASE && cmd < CMD_CD_TRACK_BASE) {
        cdplay_choose_drive(cmd - CMD_CD_DRIVE_BASE);
        return 1;
    }
    if (cmd >= CMD_CD_TRACK_BASE && cmd < CMD_WINDOW_BASE) {
        cdplay_choose_track(cmd - CMD_CD_TRACK_BASE);
        return 1;
    }
    if (!cdplay_front_is()) {
        return 0;
    }
    switch (cmd) {
    case CMD_CD_INFO:
        cdplay_show_info();
        return 1;
    case CMD_CD_PLAY:
        cdplay_press_play();
        return 1;
    case CMD_CD_STOP:
        cdplay_press_stop();
        return 1;
    case CMD_CD_PREV:
        cdplay_press_prev();
        return 1;
    case CMD_CD_NEXT:
        cdplay_press_next();
        return 1;
    default:
        return 0;
    }
}

int
cd_menu_checked(int cmd)
{
    if (cmd >= CMD_CD_DRIVE_BASE && cmd < CMD_CD_TRACK_BASE) {
        return cdplay_drive_selected() == (cmd - CMD_CD_DRIVE_BASE);
    }
    if (cmd >= CMD_CD_TRACK_BASE && cmd < CMD_WINDOW_BASE) {
        return cdplay_track_selected() == (cmd - CMD_CD_TRACK_BASE);
    }
    return -1;
}

const HostApp cd_host_app = {
    "CD player",
    cd_mode,
    menus_build_cd,
    cd_sync_bar,
    0,
    cd_shortcut
};
