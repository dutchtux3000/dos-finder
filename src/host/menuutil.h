#ifndef FINDER_MENUUTIL_H
#define FINDER_MENUUTIL_H

#include "ui/finderui.h"

void menu_add_item(UiMenu *m, const char *label, int shortcut, char letter,
                   int disabled, int cmd);
void menu_add_sep(UiMenu *m);
void menu_clip_label(char *dst, const char *src);
void menu_add_window_menu(void);
void menu_add_help_menu(void);
void menu_build_df(UiMenu *m);
/* The title-bar zoom box is drawn only on the front window. */
UiWindow *menu_front_zoom_window(void);

#endif
