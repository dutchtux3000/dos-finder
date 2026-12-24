#ifndef TEST_DOS_FOLDER_MENU_H
#define TEST_DOS_FOLDER_MENU_H

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "host/app_module.h"
#include "platform/plat.h"
#include "platform/plat_input.h"
#include "shell/app.h"
#include "shell/folder_state.h"
#include "shell/menus.h"

static unsigned folder_menu_stats;

int __real_stat(const char *path, struct stat *info);
int __wrap_stat(const char *path, struct stat *info);

int
__wrap_stat(const char *path, struct stat *info)
{
    folder_menu_stats++;
    return __real_stat(path, info);
}

static int
select_folder_file(int slot, const char *name)
{
    FolderView *folder;
    int i;

    if (slot < 0) return 0;
    folder = ui_get()->windows[slot].model;
    for (i = 0; i < folder->n; i++) {
        if (plat_pathcasecmp(folder->ents[i].file->label, name) == 0) {
            folder_state_click_sel(folder, i, 0, 0);
            return 1;
        }
    }
    return 0;
}

static int
folder_menu_responsive(FILE *report, int slot)
{
    enum { MOVES = 80 };
    UiState *ui;
    UiMenu *menu;
    GrEvent ev;
    int x, y, w, h, i, moved, open_with, ok;
    unsigned long started, work, peak;

    menus_apply_front();
    ui = ui_get();
    menu = &ui->menus[1];
    ui_menu_open(1);
    ui_frame();
    ui_menu_pulldown_rect(1, &x, &y, &w, &h);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MMOVE;
    ev.p2 = x + w / 2;
    peak = 0;
    moved = 0;
    folder_menu_stats = 0;
    for (i = 0; i < MOVES; i++) {
        started = plat_msec();
        ev.p3 = y + UI_MENU_ITEM_H / 2 + (i % 2) * UI_MENU_ITEM_H;
        ui_dispatch(&ev);
        moved += ui->menu_hilite == i % 2;
        menus_poll_shift();
        app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime());
        app_module_idle();
        ui_frame();
        work = plat_msec() - started;
        if (work > peak) peak = work;
        plat_pause_ms(8);
    }
    open_with = 0;
    for (i = 0; i < menu->nitems; i++) {
        if (menu->items[i].command == CMD_OPEN_WITH) {
            open_with = !menu->items[i].disabled;
            break;
        }
    }
    fprintf(
        report,
        "Folder File menu: %d/%d pointer updates, %u stat calls, %lu ms peak work\n",
        moved, MOVES, folder_menu_stats, peak);
    ok = ui_window_front() == slot && moved == MOVES && folder_menu_stats == 0
         && open_with;
    ui_menu_close();
    return ok;
}

#endif
