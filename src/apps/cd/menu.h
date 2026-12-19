#ifndef FINDER_CD_MENU_H
#define FINDER_CD_MENU_H

#include "shell/menus.h"
#include "platform/plat.h"

enum {
    CMD_CD_INFO = CMD_APP_ACTION_BASE + 1,
    CMD_CD_PLAY,
    CMD_CD_STOP,
    CMD_CD_PREV,
    CMD_CD_NEXT,
    CMD_CD_DRIVE_BASE,
    CMD_CD_TRACK_BASE = CMD_CD_DRIVE_BASE + 26,
    CMD_CD_TRACK_END = CMD_CD_TRACK_BASE + PLAT_CD_MAX
};

int cd_register_menus(void);

#endif
