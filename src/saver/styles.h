#ifndef FINDER_SAVER_STYLES_H
#define FINDER_SAVER_STYLES_H

/* Draw into the screen context set up by the shared view. */
void saver_blank_draw(void);
void saver_random_icons_init(void);
void saver_random_icons_draw(int transition, int exposed);

#endif
