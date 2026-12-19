#ifndef FINDER_SOUND_MENU_H
#define FINDER_SOUND_MENU_H

#include "shell/menus.h"

enum {
    CMD_SND_INFO = CMD_APP_ACTION_BASE + 1,
    CMD_SND_PLAY,
    CMD_SND_STOP,
    CMD_SND_SOUNDBG
};

int sound_register_menus(void);

#endif
