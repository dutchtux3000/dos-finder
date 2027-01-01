#ifndef FINDER_SAVER_VIEW_H
#define FINDER_SAVER_VIEW_H

#include "ui/finderui.h"

void saver_view_init(void);
/* Release offscreen tiles before a video-mode change. */
void saver_view_shutdown(void);
int saver_view_busy(const UiState *ui);
/* Call while the screensaver is active. */
void saver_view_draw(int style, int transition, int exposed);

#endif
