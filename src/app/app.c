#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "app/menus.h"

static int g_quit;

typedef struct DummyItem {
    const char *name;
    int is_folder;
    int col;
    int row;
} DummyItem;

typedef struct DummyFolder {
    DummyItem items[8];
    int nitems;
} DummyFolder;

static DummyFolder g_utils;
static DummyFolder g_tools;
static int g_dummy_ready;

static void
dummy_init(void)
{
    if (g_dummy_ready) {
        return;
    }
    g_utils.nitems = 6;
    g_utils.items[0].name = "Desk Accessories";
    g_utils.items[0].is_folder = 1;
    g_utils.items[0].col = 0;
    g_utils.items[0].row = 0;
    g_utils.items[1].name = "Fonts";
    g_utils.items[1].is_folder = 1;
    g_utils.items[1].col = 1;
    g_utils.items[1].row = 0;
    g_utils.items[2].name = "Installer";
    g_utils.items[2].is_folder = 0;
    g_utils.items[2].col = 0;
    g_utils.items[2].row = 1;
    g_utils.items[3].name = "Installer Scripts";
    g_utils.items[3].is_folder = 1;
    g_utils.items[3].col = 1;
    g_utils.items[3].row = 1;
    g_utils.items[4].name = "TeachText";
    g_utils.items[4].is_folder = 0;
    g_utils.items[4].col = 0;
    g_utils.items[4].row = 2;
    g_utils.items[5].name = "SysVersion";
    g_utils.items[5].is_folder = 0;
    g_utils.items[5].col = 1;
    g_utils.items[5].row = 2;

    g_tools.nitems = 1;
    g_tools.items[0].name = "Utilities Folder";
    g_tools.items[0].is_folder = 1;
    g_tools.items[0].col = 0;
    g_tools.items[0].row = 0;
    g_dummy_ready = 1;
}

static void
draw_dummy(UiWindow *w)
{
    DummyFolder *f;
    int cx, cy, cw, ch;
    int i, ix, iy;
    const UiIcon *ic;

    f = (DummyFolder *)w->model;
    if (f == NULL) {
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    for (i = 0; i < f->nitems; i++) {
        ix = cx + 28 + f->items[i].col * 120 - w->scroll_x;
        iy = cy + 12 + f->items[i].row * UI_ICON_GRID_H - w->scroll_y;
        ic = f->items[i].is_folder ? icon_folder() : icon_document();
        ui_icon_blit(ix, iy, ic, 0);
        ui_draw_label(ix + UI_ICON / 2, iy + UI_ICON + 2, f->items[i].name, 0);
    }
}

static int
find_window_title(const char *title)
{
    UiState *ui;
    int i;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && strcmp(ui->windows[i].title, title) == 0) {
            return i;
        }
    }
    return -1;
}

void
dummy_open_named(const char *title, int x, int y, int w, int h,
                 int nitems, const char *info)
{
    int idx;
    UiWindow *win;
    DummyFolder *model;
    char buf[80];

    dummy_init();
    idx = find_window_title(title);
    if (idx >= 0) {
        ui_window_raise(idx);
        return;
    }
    idx = ui_window_create(UI_WK_FOLDER, title, x, y, w, h);
    if (idx < 0) {
        return;
    }
    win = &ui_get()->windows[idx];
    if (strcmp(title, "Utilities Folder") == 0) {
        model = &g_utils;
    } else {
        model = &g_tools;
    }
    win->model = model;
    win->draw_content = draw_dummy;
    win->content_w = 16 + 3 * UI_ICON_GRID_W;
    win->content_h = 12 + 4 * UI_ICON_GRID_H;
    if (info) {
        strncpy(win->info_text, info, sizeof(win->info_text) - 1);
        win->info_text[sizeof(win->info_text) - 1] = '\0';
    } else {
        sprintf(buf, "%d items    720K in disk    65K available", nitems);
        strncpy(win->info_text, buf, sizeof(win->info_text) - 1);
        win->info_text[sizeof(win->info_text) - 1] = '\0';
    }
}

void
dummy_open_utilities(void)
{
    dummy_open_named("Utilities Folder", 48, 36, 400, 280, 6,
                     "6 items    720K in disk    65K available");
}

void
dummy_open_system_tools(void)
{
    dummy_open_named("System Tools", 220, 200, 300, 180, 1,
                     "1 item    720K in disk    65K available");
}

void
app_init(void)
{
    g_quit = 0;
    dummy_init();
    dummy_open_system_tools();
    dummy_open_utilities();
}

void
app_request_quit(void)
{
    g_quit = 1;
}

int
app_should_quit(void)
{
    return g_quit;
}
