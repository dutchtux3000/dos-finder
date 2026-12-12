#ifndef FINDER_MENUS_H
#define FINDER_MENUS_H

enum {
    CMD_NONE = 0,
    CMD_ABOUT,
    CMD_SETTINGS,
    CMD_CALC,
    CMD_CD,
    CMD_NEW_FOLDER,
    CMD_OPEN,
    CMD_PRINT,
    CMD_CLOSE,
    CMD_GET_INFO,
    CMD_DUPLICATE,
    CMD_COPY_TO,
    CMD_MOVE_TO,
    CMD_DELETE,
    CMD_DELETE_NOW,
    CMD_RENAME,
    CMD_QUIT,
    CMD_UNDO,
    CMD_REDO,
    CMD_CUT,
    CMD_COPY,
    CMD_PASTE,
    CMD_CLEAR,
    CMD_SELECT_ALL,
    CMD_VIEW_ICON,
    CMD_VIEW_NAME,
    CMD_VIEW_SIZE,
    CMD_VIEW_KIND,
    CMD_VIEW_DATE,
    CMD_CLEAN_UP,
    CMD_EMPTY_TRASH,
    CMD_EJECT,
    CMD_MANAGE_CONNECTIONS,
    CMD_SAVE,
    CMD_SAVE_AS,
    CMD_REVERT,
    CMD_NEW_DOC,
    CMD_WORD_WRAP,
    CMD_FIND,
    CMD_REPLACE,
    CMD_MAXIMIZE,
    CMD_DESKTOP,
    CMD_PIC_INFO,
    CMD_PIC_HALF,
    CMD_PIC_FULL,
    CMD_PIC_DOUBLE,
    CMD_PIC_FILL,
    CMD_PIC_FIT,
    CMD_PIC_PREV,
    CMD_PIC_NEXT,
    CMD_PIC_ROT_CCW,
    CMD_PIC_ROT_CW,
    CMD_PIC_FULLSCREEN,
    CMD_PIC_SLIDESHOW_5,
    CMD_PIC_SLIDESHOW_10,
    CMD_PIC_SLIDESHOW_30,
    CMD_PIC_SLIDESHOW_60,
    CMD_PIC_SLIDESHOW_STOP,
    CMD_EXTRACT,
    CMD_COMPRESS,
    CMD_REFRESH,
    CMD_SEARCH,
    CMD_LOCATE,
    CMD_MIXER,
    CMD_FIRST_USE,
    CMD_HELP,
    CMD_SHORTCUTS,
    CMD_PUT_AWAY,
    CMD_SND_INFO,
    CMD_SND_PLAY,
    CMD_SND_STOP,
    CMD_SND_SOUNDBG,
    CMD_CD_INFO,
    CMD_CD_PLAY,
    CMD_CD_STOP,
    CMD_CD_PREV,
    CMD_CD_NEXT,
    CMD_DOS_SHELL,
    CMD_APPLICATIONS,
    CMD_OPEN_APPLICATIONS,
    CMD_OPEN_WITH,
    /* Skip the retired Open as Text command ID used before the CD rows. */
    /* One drive row is CMD_CD_DRIVE_BASE plus its index, 0..25.
     * One track row is CMD_CD_TRACK_BASE plus its index, 0..98. */
    CMD_CD_DRIVE_BASE = CMD_OPEN_WITH + 2,
    CMD_CD_TRACK_BASE = CMD_CD_DRIVE_BASE + 26,
    /* A Window row is CMD_WINDOW_BASE plus that window's slot. */
    CMD_WINDOW_BASE = CMD_CD_TRACK_BASE + 99,
    CMD_APP_ENTRY_BASE = CMD_WINDOW_BASE + 100,
    CMD_APP_ACTION_BASE = CMD_APP_ENTRY_BASE + 100
};

void menus_init(void);
void menus_apply_front(void);
void menus_handle_command(int cmd);
int menus_shortcut_command(int key);
/* While a menu is open, Shift changes Extract and Compress. */
void menus_poll_shift(void);

/* Each bar lives with its window. src/host/menubar.c calls these. */
void menus_build_finder(void);
void menus_build_editor(void);
void menus_build_picture(void);
void menus_build_sound(void);
void menus_build_cd(void);
void menus_sync_windows(void);
void finder_menu_sync(void);
int finder_menu_shortcut(int key);
void finder_menu_command(int cmd, int front);
int editor_menu_command(int cmd);
/* 1 or 0 when this command belongs to the editor. -1 otherwise. */
int editor_menu_checked(int cmd);
int picture_menu_command(int cmd, int front);
int picture_menu_checked(int cmd);
int sound_menu_command(int cmd);
/* 1 or 0 when this command belongs to the sound player. -1 otherwise. */
int sound_menu_checked(int cmd);
int cd_menu_command(int cmd);
int cd_menu_checked(int cmd);

#endif
