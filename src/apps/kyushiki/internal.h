#ifndef KYU_INTERNAL_H
#define KYU_INTERNAL_H

#include "shell/menus.h"
#include "ui/finderui.h"

enum {
    CMD_PRP_FIND = CMD_APP_ACTION_BASE + 32,
    CMD_PRP_SELECT_DOCUMENT,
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
    CMD_KYU_REFRESH = CMD_APP_ACTION_BASE + 80,
    CMD_KYU_DEBUG,
    CMD_KYU_FORWARD,
    CMD_KYU_DITHER_0 = CMD_APP_ACTION_BASE + 90,
    CMD_PRP_NEW = CMD_APP_ACTION_BASE + 120,
    CMD_PRP_CLOSE,
    CMD_PRP_LIST,
    CMD_PRP_PAGE_0 = CMD_APP_ACTION_BASE + 130,
    CMD_KYU_BOOK_ADD = CMD_APP_ACTION_BASE + 140,
    CMD_KYU_BOOKMARKS,
    CMD_KYU_BOOK_0
};

#define CMD_KYU_TYPE_0 (CMD_APP_ACTION_BASE + 50)
#define CMD_KYU_COLOR_0 (CMD_APP_ACTION_BASE + 60)
#define CMD_KYU_ZOOM_0 (CMD_APP_ACTION_BASE + 70)
#define CMD_PRP_ZOOM_0 (CMD_APP_ACTION_BASE + 100)

void kyu_books_init(UiWindow *owner);
void kyu_books_shutdown(void);
UiWindow *kyu_books_window(void);
void kyu_books_dispose(void);
void kyu_books_menu(UiMenu *m);
void kyu_books_open(void);
void kyu_books_add(void);
void kyu_books_visit(int row);
int kyu_books_ready(void);
int kyu_books_current_row(void);
void kyu_books_toggle(void);
const char *kyu_current_url(void);
const char *kyu_current_title(void);
int kyu_can_visit(void);
void kyu_visit(const char *url);
int kyu_input_enabled(void);
void kyu_send_input(void);
void kyu_edit_menu(UiMenu *m, int level2);
void kyu_file_menu(UiMenu *m, int pages);
void kyu_protocol_menu(UiMenu *m, int options);
int kyu_prp_selected(void);
int kyu_register_menus(void);
void kyu_sync_menu(void);
int kyu_checked(int cmd);
int kyu_shortcut(int key);
int kyu_command(int cmd);

#endif
