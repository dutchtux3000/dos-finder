#ifndef FINDER_SAVER_STYLES_H
#define FINDER_SAVER_STYLES_H

#include "ui/finderui.h"

/* Finder icons shared by the icon screensavers. */
int saver_icon_count(void);
const UiIcon *saver_icon(int index);

/* Draw into the screen context set up by the shared view. */
void saver_blank_draw(void);
void saver_random_icons_init(void);
void saver_random_icons_draw(int transition, int exposed);
void saver_dvd_init(void);
void saver_dvd_draw(int transition, int exposed);

#endif
