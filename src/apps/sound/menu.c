#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "apps/sound/sound.h"
#include "host/host.h"
#include "host/menuutil.h"

static const char *
sound_menu_play_label(void)
{
    return sound_is_playing() ? "Pause" : "Play";
}

void
menus_build_sound(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    ui->nmenus = 0;

    m = &ui->menus[ui->nmenus++];
    menu_build_df(m);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "Open", GrKey_Control_O, 'O', 0, CMD_OPEN);
    menu_add_item(m, "Close", GrKey_Control_W, 'W', 0, CMD_CLOSE);
    menu_add_sep(m);
    menu_add_item(m, "Sound information", GrKey_Control_I, 'I', 0, CMD_SND_INFO);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Controls");
    menu_add_item(m, sound_menu_play_label(), GrKey_Space, 0, 0, CMD_SND_PLAY);
    menu_add_item(m, "Stop", GrKey_Control_S, 'S', 0, CMD_SND_STOP);
    menu_add_sep(m);
    menu_add_item(m, "Always keep on playing", 0, 0, 0, CMD_SND_SOUNDBG);

    menu_add_window_menu();
    menu_add_help_menu();
}

/* Play becomes Pause while the file is playing. Invalidate an open
 * Controls menu before the text changes, then again so a wider row
 * is covered. */
static void
sound_sync_controls(void)
{
    UiState *ui;
    UiMenu *m;
    UiMenuItem *it;
    const char *label;
    int i, j;

    label = sound_menu_play_label();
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
            menu_clip_label(it->label, label);
            if (ui->menu_open == i) {
                ui_menu_invalidate_open();
            }
            return;
        }
    }
}

static int
sound_mode(void)
{
    return sound_front_is() ? 4 : 0;
}

static int
sound_shortcut(int key)
{
    if (key == GrKey_Space) {
        return CMD_SND_PLAY;
    }
    switch (key) {
    case GrKey_Control_O:
        return CMD_OPEN;
    case GrKey_Control_W:
        return CMD_CLOSE;
    case GrKey_Control_I:
        return CMD_SND_INFO;
    case GrKey_Control_S:
        return CMD_SND_STOP;
    case GrKey_Control_Q:
        return CMD_QUIT;
    default:
        return CMD_NONE;
    }
}

int
sound_menu_command(int cmd)
{
    if (!sound_front_is()) {
        return 0;
    }
    switch (cmd) {
    case CMD_OPEN:
        sound_open_another();
        return 1;
    case CMD_SND_INFO:
        sound_show_info();
        return 1;
    case CMD_SND_PLAY:
        sound_press_play();
        return 1;
    case CMD_SND_STOP:
        sound_press_stop();
        return 1;
    case CMD_SND_SOUNDBG:
        sound_toggle_background();
        return 1;
    default:
        return 0;
    }
}

int
sound_menu_checked(int cmd)
{
    FinderPrefs pref;

    if (cmd != CMD_SND_SOUNDBG) {
        return -1;
    }
    prefs_get(&pref);
    return pref.soundbg ? 1 : 0;
}

const HostApp sound_host_app = {
    "Sound", sound_mode, menus_build_sound, sound_sync_controls, 0, sound_shortcut};
