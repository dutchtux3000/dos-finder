#include <string.h>
#include "ui/finderui.h"
#include "apps/video/menu.h"
#include "host/app_module.h"
#include "host/menuutil.h"

static const char *
video_menu_play_label(void)
{
    return video_is_playing() ? "Pause" : "Play";
}

static const char *
fullscreen_label(void)
{
    return ui_get()->fullscreen ? "Exit fullscreen" : "Fullscreen";
}

static void
build_video_menu(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "Open", UI_KEY_CONTROL_O, 'O', 0, CMD_OPEN);
    menu_add_item(m, "Close", UI_KEY_CONTROL_W, 'W', 0, CMD_CLOSE);
    menu_add_sep(m);
    menu_add_item(m, "Video information", UI_KEY_CONTROL_I, 'I', 0, CMD_VID_INFO);
    menu_add_item(m, "Playback statistics", UI_KEY_CONTROL_T, 'T', 0, CMD_VID_STATS);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Controls");
    menu_add_item(m, video_menu_play_label(), UI_KEY_SPACE, 0, 0, CMD_VID_PLAY);
    menu_add_item(m, "Stop", UI_KEY_CONTROL_S, 'S', 0, CMD_VID_STOP);
    menu_add_sep(m);
    menu_add_item(m, "Half size", 0, '0', 0, CMD_VID_HALF);
    menu_add_item(m, "Normal", 0, '1', 0, CMD_VID_NORMAL);
    menu_add_item(m, "Double size", 0, '2', 0, CMD_VID_DOUBLE);
    menu_add_item(m, fullscreen_label(), UI_KEY_F4, 0, 0, CMD_VID_FULLSCREEN);
    menu_add_sep(m);
    menu_add_item(m, "Always keep on playing", 0, 0, 0, CMD_VID_BACKGROUND);
}

/* Sync playback and fullscreen labels. Invalidate an open
 * Controls menu before the text changes, then again so a wider row
 * is covered. */
static void
video_sync_controls(void)
{
    UiState *ui;
    UiMenu *m;
    UiMenuItem *it;
    const char *label;
    int i, j;

    ui = ui_get();
    for (i = 0; i < ui->nmenus; i++) {
        m = &ui->menus[i];
        if (strcmp(m->title, "Controls") != 0) {
            continue;
        }
        for (j = 0; j < m->nitems; j++) {
            it = &m->items[j];
            if (it->command == CMD_VID_PLAY) {
                label = video_menu_play_label();
            } else if (it->command == CMD_VID_FULLSCREEN) {
                label = fullscreen_label();
            } else {
                continue;
            }
            if (strcmp(it->label, label) == 0) continue;
            if (ui->menu_open == i) {
                ui_menu_invalidate_open();
            }
            menu_clip_label(it->label, label);
            if (ui->menu_open == i) {
                ui_menu_invalidate_open();
            }
        }
    }
}

static int
video_shortcut(int key)
{
    if (key == UI_KEY_SPACE) {
        return CMD_VID_PLAY;
    }
    /* Match Picture Viewer on both DOS scan codes and Ctrl+digit events. */
    if (key == 0x010b || (ui_get()->kb_ctrl && key == '0')) return CMD_VID_HALF;
    if (key == 0x0102 || (ui_get()->kb_ctrl && key == '1')) return CMD_VID_NORMAL;
    if (key == UI_KEY_CONTROL_AT || (ui_get()->kb_ctrl && key == '2')) {
        return CMD_VID_DOUBLE;
    }
    switch (key) {
    case UI_KEY_F4:
        return CMD_VID_FULLSCREEN;
    case UI_KEY_CONTROL_O:
        return CMD_OPEN;
    case UI_KEY_CONTROL_I:
        return CMD_VID_INFO;
    case UI_KEY_CONTROL_T:
        return CMD_VID_STATS;
    case UI_KEY_CONTROL_S:
        return CMD_VID_STOP;
    default:
        return CMD_NONE;
    }
}

static int
video_menu_command(int cmd)
{
    if (!video_front_is()) {
        return 0;
    }
    switch (cmd) {
    case CMD_VID_HALF:
    case CMD_VID_NORMAL:
    case CMD_VID_DOUBLE:
        video_set_size(cmd);
        return 1;
    case CMD_VID_BACKGROUND:
        video_toggle_background();
        return 1;
    case CMD_VID_FULLSCREEN:
        video_toggle_fullscreen();
        return 1;
    case CMD_OPEN:
        video_open_another();
        return 1;
    case CMD_VID_INFO:
        video_show_info();
        return 1;
    case CMD_VID_PLAY:
        video_press_play();
        return 1;
    case CMD_VID_STATS:
        video_show_stats();
        return 1;
    case CMD_VID_STOP:
        video_press_stop();
        return 1;
    default:
        return 0;
    }
}

static int
video_menu_checked(int cmd)
{
    return cmd == CMD_VID_BACKGROUND ? video_background_enabled() : -1;
}

int
video_register_menus(void)
{
    static const AppBoundMenus menus = {build_video_menu, video_sync_controls,
                                        video_menu_checked, video_shortcut,
                                        video_menu_command};

    return app_module_set_bound_menus(&menus);
}
