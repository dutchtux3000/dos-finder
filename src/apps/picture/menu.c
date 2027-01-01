#include <string.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "apps/picture/picture.h"
#include "apps/picture/menu.h"
#include "host/app_module.h"
#include "host/menuutil.h"

static void
picture_build_menu(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "File");
    menu_add_item(m, "Open", UI_KEY_CONTROL_O, 'O', 0, CMD_OPEN);
    menu_add_item(m, "Image information", UI_KEY_CONTROL_I, 'I', 0, CMD_PIC_INFO);
    menu_add_sep(m);
    menu_add_item(m, "Next image", 'N', 0, 0, CMD_PIC_NEXT);
    menu_add_item(m, "Previous image", 'P', 0, 0, CMD_PIC_PREV);
    menu_add_sep(m);
    menu_add_item(m, "Close", UI_KEY_CONTROL_W, 'W', 0, CMD_CLOSE);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Image");
    menu_add_item(m, ui->fullscreen ? "Exit fullscreen" : "Fullscreen", UI_KEY_F4, 0, 0,
                  CMD_PIC_FULLSCREEN);
    menu_add_item(m, "Slideshow", 0, 0, 0, CMD_NONE);
    m->items[m->nitems - 1].submenu = 1;
    menu_add_sep(m);
    menu_add_item(m, "Half-size", 0, '0', 0, CMD_PIC_HALF);
    menu_add_item(m, "Full-Size", 0, '1', 0, CMD_PIC_FULL);
    menu_add_item(m, "Double size", 0, '2', 0, CMD_PIC_DOUBLE);
    menu_add_item(m, "Fill screen", 0, '3', 0, CMD_PIC_FILL);
    menu_add_item(m, "Fit screen", 0, '4', 0, CMD_PIC_FIT);
    menu_add_sep(m);
    menu_add_item(m, "Rotate counterclockwise", UI_KEY_CONTROL_LBRACKET, '[', 0,
                  CMD_PIC_ROT_CCW);
    menu_add_item(m, "Rotate clockwise", UI_KEY_CONTROL_RBRACKET, ']', 0,
                  CMD_PIC_ROT_CW);

    m = &ui->submenu;
    menu_add_item(m, "5 sec", 0, 0, 0, CMD_PIC_SLIDESHOW_5);
    menu_add_item(m, "10 sec", 0, 0, 0, CMD_PIC_SLIDESHOW_10);
    menu_add_item(m, "30 sec", 0, 0, 0, CMD_PIC_SLIDESHOW_30);
    menu_add_item(m, "1 min", 0, 0, 0, CMD_PIC_SLIDESHOW_60);
    menu_add_sep(m);
    menu_add_item(m, "Stop slideshow", 0, 0, !picture_slideshow_running(),
                  CMD_PIC_SLIDESHOW_STOP);
}

static void
picture_sync_slideshow(void)
{
    UiState *ui = ui_get();
    UiMenuItem *fullscreen = &ui->menus[2].items[0];
    const char *label = ui->fullscreen ? "Exit fullscreen" : "Fullscreen";

    if (strcmp(fullscreen->label, label) != 0) {
        ui_menu_close();
        menu_clip_label(fullscreen->label, label);
    }
    ui->submenu.items[ui->submenu.nitems - 1].disabled = !picture_slideshow_running();
}

static int
picture_shortcut(int key)
{
    /* Linux delivers the digit with Ctrl still in kbstat.
     * DOS Ctrl+2 is ASCII 0, scan 3 (UI_KEY_CONTROL_AT). The INT
     * 15h hook stores the remaining digits the same way, and
     * getkey() reports those as 0x100 + scan. kbstat is read
     * later, so the scan itself is the chord. */
    if (key == UI_KEY_CONTROL_AT) {
        return CMD_PIC_DOUBLE;
    }
    if (key == 0x010b) {
        return CMD_PIC_HALF;
    }
    if (key == 0x0102) {
        return CMD_PIC_FULL;
    }
    if (key == 0x0104) {
        return CMD_PIC_FILL;
    }
    if (key == 0x0105) {
        return CMD_PIC_FIT;
    }
    /* Ctrl+[ is ASCII 27, the same code as Escape. Linux reports
     * that with CTRL in kbstat. A real BIOS hook stores scan 0xD0
     * as 0x01D0 so the chord does not depend on the shift flags.
     * DOSBox leaves the BIOS Escape, so the CTRL bit is the other
     * path. Ctrl+] is ASCII 29, or 0x01D1 from that hook. */
    if (key == 0x01d0 || (ui_get()->kb_ctrl && key == UI_KEY_CONTROL_LBRACKET)) {
        return CMD_PIC_ROT_CCW;
    }
    if (key == 0x01d1 || key == UI_KEY_CONTROL_RBRACKET) {
        return CMD_PIC_ROT_CW;
    }
    if (ui_get()->kb_ctrl) {
        if (key == '0') {
            return CMD_PIC_HALF;
        }
        if (key == '1') {
            return CMD_PIC_FULL;
        }
        if (key == '2') {
            return CMD_PIC_DOUBLE;
        }
        if (key == '3') {
            return CMD_PIC_FILL;
        }
        if (key == '4') {
            return CMD_PIC_FIT;
        }
    }
    switch (key) {
    case 'n':
    case 'N':
        return CMD_PIC_NEXT;
    case 'p':
    case 'P':
        return CMD_PIC_PREV;
    case UI_KEY_F4:
        return CMD_PIC_FULLSCREEN;
    case UI_KEY_CONTROL_O:
        return CMD_OPEN;
    case UI_KEY_CONTROL_W:
        return CMD_CLOSE;
    case UI_KEY_CONTROL_I:
        return CMD_PIC_INFO;
    case UI_KEY_CONTROL_Q:
        return CMD_QUIT;
    default:
        return CMD_NONE;
    }
}

static int
picture_menu_command(int cmd)
{
    UiState *ui;
    int front;

    if (!picture_front_is()) {
        return 0;
    }
    ui = ui_get();
    front = ui->active_win;
    switch (cmd) {
    case CMD_OPEN:
        picture_open_another();
        return 1;
    case CMD_PIC_INFO:
        picture_show_info();
        return 1;
    case CMD_PIC_HALF:
        picture_set_zoom(PIC_ZOOM_HALF);
        return 1;
    case CMD_PIC_FULL:
        picture_set_zoom(PIC_ZOOM_FULL);
        return 1;
    case CMD_PIC_DOUBLE:
        picture_set_zoom(PIC_ZOOM_DOUBLE);
        return 1;
    case CMD_PIC_FILL:
        picture_set_zoom(PIC_ZOOM_FILL);
        return 1;
    case CMD_PIC_FIT:
        picture_set_zoom(PIC_ZOOM_FIT);
        return 1;
    case CMD_PIC_PREV:
        picture_step(-1);
        return 1;
    case CMD_PIC_NEXT:
        picture_step(1);
        return 1;
    case CMD_PIC_ROT_CCW:
        picture_rotate(0);
        return 1;
    case CMD_PIC_ROT_CW:
        picture_rotate(1);
        return 1;
    case CMD_PIC_FULLSCREEN:
        if (front >= 0
            && (ui->fullscreen || picture_prepare_fullscreen(&ui->windows[front]))) {
            ui_window_toggle_fullscreen(&ui->windows[front]);
        }
        return 1;
    case CMD_PIC_SLIDESHOW_5:
        picture_slideshow_set(5);
        return 1;
    case CMD_PIC_SLIDESHOW_10:
        picture_slideshow_set(10);
        return 1;
    case CMD_PIC_SLIDESHOW_30:
        picture_slideshow_set(30);
        return 1;
    case CMD_PIC_SLIDESHOW_60:
        picture_slideshow_set(60);
        return 1;
    case CMD_PIC_SLIDESHOW_STOP:
        picture_slideshow_set(0);
        return 1;
    default:
        return 0;
    }
}

static int
picture_menu_checked(int cmd)
{
    if (cmd == CMD_PIC_HALF) {
        return picture_zoom_matches(PIC_ZOOM_HALF);
    }
    if (cmd == CMD_PIC_FULL) {
        return picture_zoom_matches(PIC_ZOOM_FULL);
    }
    if (cmd == CMD_PIC_DOUBLE) {
        return picture_zoom_matches(PIC_ZOOM_DOUBLE);
    }
    if (cmd == CMD_PIC_FILL) {
        return picture_zoom_matches(PIC_ZOOM_FILL);
    }
    if (cmd == CMD_PIC_FIT) {
        return picture_zoom_matches(PIC_ZOOM_FIT);
    }
    return -1;
}

int
picture_register_menus(void)
{
    static const AppBoundMenus menus = {picture_build_menu, picture_sync_slideshow,
                                        picture_menu_checked, picture_shortcut,
                                        picture_menu_command};

    return app_module_set_bound_menus(&menus);
}
