#ifndef FINDER_MENUS_H
#define FINDER_MENUS_H

enum {
    CMD_NONE = 0,
    CMD_ABOUT,
    CMD_SETTINGS,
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
    CMD_FIND,
    CMD_REPLACE,
    CMD_MAXIMIZE,
    CMD_DESKTOP,
    CMD_EXTRACT,
    CMD_COMPRESS,
    CMD_REFRESH,
    CMD_SEARCH,
    CMD_LOCATE,
    CMD_FIRST_USE,
    CMD_HELP,
    CMD_SHORTCUTS,
    CMD_PUT_AWAY,
    CMD_DOS_SHELL,
    CMD_APPLICATIONS,
    CMD_OPEN_APPLICATIONS,
    CMD_OPEN_WITH,
    /* A Window row is CMD_WINDOW_BASE plus that window's slot. */
    CMD_WINDOW_BASE,
    CMD_APP_ENTRY_BASE = CMD_WINDOW_BASE + 100,
    CMD_APP_ACTION_BASE = CMD_APP_ENTRY_BASE + 100,
    /* The private bundle menus can use up to 199 local action IDs. */
    CMD_VIEWER = CMD_APP_ACTION_BASE + 200,
    CMD_REBOOT,
    CMD_SHUTDOWN,
    CMD_VIEW_LIST,
    CMD_SHOW_HIDDEN,
    CMD_SHOW_COMMENTS
};

void menus_init(void);
void menus_apply_front(void);
void menus_handle_command(int cmd);
int menus_shortcut_command(int key);
/* While a menu is open, Shift changes Extract and Compress. */
void menus_poll_shift(void);

/* Called by src/host/menubar.c after it has added DF. */
void menus_build_finder(void);
void menus_sync_windows(void);
void finder_menu_sync(void);
int finder_menu_shortcut(int key);
void finder_menu_command(int cmd, int front);
/* 1 or 0 when this command belongs to the editor. -1 otherwise. */
/* 1 or 0 when this command belongs to the sound player. -1 otherwise. */

#endif
