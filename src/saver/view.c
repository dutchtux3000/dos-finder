#include <stdlib.h>
#include <time.h>

#include "res/resources.h"
#include "saver/saver.h"
#include "saver/view.h"

enum {
    SAVER_ICON_PAD = 2,
    SAVER_TILE_SIZE = ICON_SIZE + 2 * SAVER_ICON_PAD
};

static int g_icon_index;
static int g_tile_x, g_tile_y;

void
saver_view_init(void)
{
    g_icon_index = -1;
    srand((unsigned int)time(NULL));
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

/* Draw directly on the current screen, leaving the desktop buffer intact.
 * Once black, only the old and new desktop tiles need to be touched. */
void
saver_view_draw(int style, int transition, int exposed)
{
    static const UiIcon *(*const icons[])(void) = {
        icon_finder, icon_folder, icon_program, icon_document, icon_image,
        icon_sound, icon_midi, icon_zip, icon_disk, icon_floppy, icon_cdrom,
        icon_trash, icon_search
    };
    GrContext saved;
    int x1, y1, x2, y2, n;

    if (transition == SAVER_UNCHANGED && !exposed) return;
    if (transition == SAVER_START) ui_cursor_blank(1);
    GrSaveContext(&saved);
    GrSetContext(GrScreenContext());
    GrGetClipBox(&x1, &y1, &x2, &y2);
    GrResetClipBox();
    if (transition == SAVER_START || exposed) {
        GrFilledBox(0, 0, GrMaxX(), GrMaxY(), GrBlack());
    } else if (transition == SAVER_NEXT_ICON) {
        GrFilledBox(g_tile_x, g_tile_y, g_tile_x + SAVER_TILE_SIZE - 1,
                    g_tile_y + SAVER_TILE_SIZE - 1, GrBlack());
    }
    if (style == PREFS_SAVER_ICONS) {
        if (transition == SAVER_START || transition == SAVER_NEXT_ICON) {
            n = sizeof(icons) / sizeof(icons[0]);
            if (g_icon_index < 0) {
                g_icon_index = rand() % n;
            } else {
                g_icon_index = (g_icon_index + 1 + rand() % (n - 1)) % n;
            }
            g_tile_x = rand() % (GrSizeX() - SAVER_TILE_SIZE + 1);
            g_tile_y = rand() % (GrSizeY() - SAVER_TILE_SIZE + 1);
        }
        ui_fill_desktop(g_tile_x, g_tile_y, g_tile_x + SAVER_TILE_SIZE - 1,
                        g_tile_y + SAVER_TILE_SIZE - 1);
        ui_icon_blit(g_tile_x + SAVER_ICON_PAD, g_tile_y + SAVER_ICON_PAD,
                     icons[g_icon_index](), 0);
    }
    GrSetClipBox(x1, y1, x2, y2);
    GrSetContext(&saved);
    GrSleep(0);
}
