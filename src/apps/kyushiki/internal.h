#ifndef KYU_INTERNAL_H
#define KYU_INTERNAL_H

#include "shell/menus.h"

enum {
    CMD_KYU_STATS = CMD_APP_ACTION_BASE + 40,
    CMD_KYU_SETTINGS,
    CMD_KYU_ADDRESS,
    CMD_KYU_BACK,
    CMD_KYU_STOP,
    CMD_KYU_RELOAD,
    CMD_KYU_GO,
    CMD_KYU_QUALITY,
    CMD_KYU_KEYS,
    CMD_KYU_SPEED_TEST,
    CMD_KYU_REFRESH = CMD_APP_ACTION_BASE + 80
};

#define CMD_KYU_TYPE_0 (CMD_APP_ACTION_BASE + 50)
#define CMD_KYU_COLOR_0 (CMD_APP_ACTION_BASE + 60)
#define CMD_KYU_ZOOM_0 (CMD_APP_ACTION_BASE + 70)

int kyu_register_menus(void);
void kyu_sync_menu(void);
int kyu_checked(int cmd);
int kyu_shortcut(int key);
int kyu_command(int cmd);

#endif
