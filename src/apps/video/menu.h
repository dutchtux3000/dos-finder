#ifndef FINDER_VIDEO_MENU_H
#define FINDER_VIDEO_MENU_H

#include "shell/menus.h"

enum {
    CMD_VID_INFO = CMD_APP_ACTION_BASE + 1,
    CMD_VID_PLAY,
    CMD_VID_STOP,
    CMD_VID_STATS,
    CMD_VID_FULLSCREEN,
    CMD_VID_BACKGROUND,
    CMD_VID_HALF,
    CMD_VID_NORMAL,
    CMD_VID_DOUBLE
};

void video_set_size(int cmd);
void video_show_stats(void);
void video_toggle_fullscreen(void);
void video_toggle_background(void);
int video_background_enabled(void);

int video_is_playing(void);
int video_front_is(void);
void video_press_play(void);
void video_press_stop(void);
void video_open_another(void);
void video_show_info(void);
int video_register_menus(void);

#endif
