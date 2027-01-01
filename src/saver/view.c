#include "saver/saver.h"
#include "saver/styles.h"
#include "saver/view.h"
#include "platform/plat_input.h"

void
saver_view_init(void)
{
    saver_random_icons_init();
    saver_dvd_init();
}

void
saver_view_shutdown(void)
{
    saver_dvd_init();
}

int
saver_view_busy(const UiState *ui)
{
    int i;

    if (ui_is_tracking() || ui->menu_open >= 0) return 1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].pop_open) return 1;
    }
    return 0;
}

/* Draw directly on the current screen, leaving the desktop buffer intact. */
void
saver_view_draw(int style, int transition, int exposed)
{
    GrContext saved;
    int x1, y1, x2, y2;

    if (transition == SAVER_UNCHANGED && !exposed) return;
    if (transition == SAVER_START) {
        ui_cursor_blank(1);
    }
    GrSaveContext(&saved);
    GrSetContext(GrScreenContext());
    GrGetClipBox(&x1, &y1, &x2, &y2);
    GrResetClipBox();
    if (style == PREFS_SAVER_ICONS) {
        saver_random_icons_draw(transition, exposed);
    } else if (style == PREFS_SAVER_DVD) {
        saver_dvd_draw(transition, exposed);
    } else {
        saver_blank_draw();
    }
    GrSetClipBox(x1, y1, x2, y2);
    GrSetContext(&saved);
    plat_pause_ms(0);
}
