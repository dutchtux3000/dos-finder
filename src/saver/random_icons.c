#include <stdlib.h>
#include <time.h>

#include "res/resources.h"
#include "saver/saver.h"
#include "saver/styles.h"

enum { SAVER_ICON_PAD = 2, SAVER_TILE_SIZE = ICON_SIZE + 2 * SAVER_ICON_PAD };

static const UiIcon *(*const k_icons[])(void) = {
    icon_finder,   icon_folder, icon_apps,  icon_program, icon_app,
    icon_document, icon_image,  icon_sound, icon_midi,    icon_zip,
    icon_disk,     icon_floppy, icon_cdrom, icon_trash,   icon_search};

static int g_icon_index;
static int g_tile_x, g_tile_y;

int
saver_icon_count(void)
{
    return (int)(sizeof(k_icons) / sizeof(k_icons[0]));
}

const UiIcon *
saver_icon(int index)
{
    if (index < 0 || index >= saver_icon_count()) {
        return NULL;
    }
    return k_icons[index]();
}

void
saver_random_icons_init(void)
{
    g_icon_index = -1;
    srand((unsigned int)time(NULL));
}

void
saver_random_icons_draw(int transition, int exposed)
{
    int n;

    if (transition == SAVER_START || exposed) {
        saver_blank_draw();
    } else if (transition == SAVER_NEXT_ICON) {
        /* Once black, erase only the previous desktop tile. */
        GrFilledBox(g_tile_x, g_tile_y, g_tile_x + SAVER_TILE_SIZE - 1,
                    g_tile_y + SAVER_TILE_SIZE - 1, ui_hw_black());
    }
    n = saver_icon_count();
    if (n < 1) {
        return;
    }
    if (transition == SAVER_START || transition == SAVER_NEXT_ICON) {
        if (g_icon_index < 0 || n == 1) {
            g_icon_index = rand() % n;
        } else {
            g_icon_index = (g_icon_index + 1 + rand() % (n - 1)) % n;
        }
        g_tile_x = rand() % (GrSizeX() - SAVER_TILE_SIZE + 1);
        g_tile_y = rand() % (GrSizeY() - SAVER_TILE_SIZE + 1);
    }
    if (g_icon_index < 0 || g_icon_index >= n) {
        g_icon_index = 0;
    }
    ui_fill_desktop(g_tile_x, g_tile_y, g_tile_x + SAVER_TILE_SIZE - 1,
                    g_tile_y + SAVER_TILE_SIZE - 1);
    ui_icon_blit(g_tile_x + SAVER_ICON_PAD, g_tile_y + SAVER_ICON_PAD,
                 saver_icon(g_icon_index), 0);
}
