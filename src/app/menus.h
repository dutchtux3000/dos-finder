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
    CMD_ERASE_DISK,
    CMD_EJECT,
    CMD_MANAGE_CONNECTIONS,
    CMD_SAVE,
    CMD_SAVE_AS,
    CMD_REVERT,
    CMD_NEW_DOC,
    CMD_WORD_WRAP,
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
    CMD_EXTRACT,
    CMD_COMPRESS,
    CMD_REFRESH,
    CMD_SEARCH,
    CMD_LOCATE,
    CMD_MIXER,
    CMD_FIRST_USE,
    CMD_HELP,
    CMD_PUT_AWAY,
    CMD_SND_INFO,
    CMD_SND_PLAY,
    CMD_SND_STOP,
    CMD_CD_INFO,
    CMD_CD_PLAY,
    CMD_CD_STOP,
    CMD_CD_PREV,
    CMD_CD_NEXT,
    CMD_DOS_SHELL,
    /* One drive row is CMD_CD_DRIVE_BASE plus its index, 0..25.
     * One track row is CMD_CD_TRACK_BASE plus its index, 0..98. */
    CMD_CD_DRIVE_BASE,
    CMD_CD_TRACK_BASE = CMD_CD_DRIVE_BASE + 26,
    /* A Window row is CMD_WINDOW_BASE plus that window's slot. */
    CMD_WINDOW_BASE = CMD_CD_TRACK_BASE + 99
};

void menus_init(void);
void menus_apply_front(void);
void menus_handle_command(int cmd);
int  menus_shortcut_command(int key);
/* While a menu is open, Shift changes Extract and Compress. */
void menus_poll_shift(void);

#endif
