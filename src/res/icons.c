#include "res/resources.h"
#include <mgrxcolr.h>
#include "ui/finderui.h"
/* The generated header defines every Finder icon as a static array.
 * The installer names four of them. The rest are unused in that build. */
#ifdef FINDER_INSTALL
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#endif
#include "icons_data.h"
#ifdef FINDER_INSTALL
#pragma GCC diagnostic pop
#endif

typedef char finder_icon_size_ok
    [(FINDER_ICON_W == ICON_SIZE && FINDER_ICON_SMALL == ICON_SMALL) ? 1 : -1];

#ifndef FINDER_INSTALL
static const UiIcon ic_key = {"key", finder_icon_key, finder_icon_key_16};
const UiIcon *
icon_key(void)
{
    return &ic_key;
}

static const UiIcon ic_folder = {"folder", finder_icon_folder, finder_icon_folder_16};
static const UiIcon ic_apps = {"apps", finder_icon_apps, finder_icon_apps_16};
static const UiIcon ic_program = {"program", finder_icon_program,
                                  finder_icon_program_16};
static const UiIcon ic_app = {"app", finder_icon_app, finder_icon_app_16};
static const UiIcon ic_doc = {"document", finder_icon_document,
                              finder_icon_document_16};
static const UiIcon ic_file = {"file", finder_icon_file, finder_icon_file_16};
static const UiIcon ic_image = {"image", finder_icon_image, finder_icon_image_16};
static const UiIcon ic_sound = {"sound", finder_icon_sound, finder_icon_sound_16};
static const UiIcon ic_movie = {"movie", finder_icon_movie, finder_icon_movie_16};
static const UiIcon ic_midi = {"midi", finder_icon_midi, finder_icon_midi_16};
static const UiIcon ic_zip = {"zip", finder_icon_zip, finder_icon_zip_16};
#endif
static const UiIcon ic_disk = {"disk", finder_icon_disk, finder_icon_disk_16};
#ifndef FINDER_INSTALL
static const UiIcon ic_ftp = {"ftp", finder_icon_ftp, finder_icon_ftp_16};
static const UiIcon ic_floppy = {"floppy", finder_icon_floppy, finder_icon_floppy_16};
static const UiIcon ic_cdrom = {"cdrom", finder_icon_cdrom, finder_icon_cdrom_16};
static const UiIcon ic_track = {"track", finder_icon_track, finder_icon_track_16};
static const UiIcon ic_trash = {"trash", finder_icon_trash, finder_icon_trash_16};
static const UiIcon ic_trash_full = {"trash_full", finder_icon_trash_full,
                                     finder_icon_trash_full_16};
#endif
static const UiIcon ic_alert = {"alert", finder_icon_alert, finder_icon_alert_16};
static const UiIcon ic_info = {"info", finder_icon_info, finder_icon_info_16};
static const UiIcon ic_error = {"error", finder_icon_error, finder_icon_error_16};
#ifndef FINDER_INSTALL
static const UiIcon ic_settings[] = {
    {"general", finder_icon_settings_general, finder_icon_settings_general_16},
    {"applications", finder_icon_settings_applications,
     finder_icon_settings_applications_16},
    {"screen", finder_icon_settings_screen, finder_icon_settings_screen_16},
    {"mouse", finder_icon_settings_mouse, finder_icon_settings_mouse_16},
    {"keyboard", finder_icon_settings_keyboard, finder_icon_settings_keyboard_16},
    {"datetime", finder_icon_settings_datetime, finder_icon_settings_datetime_16},
    {"network", finder_icon_settings_network, finder_icon_settings_network_16}};
static const UiIcon ic_finder = {"finder", finder_icon_finder, finder_icon_finder_16};
static const UiIcon ic_power = {"power", finder_icon_power, finder_icon_power_16};
static const UiIcon ic_search = {"search", finder_icon_search, finder_icon_search_16};
#endif

static const long ega_rgb[16] = {
    EGAR_BLACK,    EGAR_BLUE,         EGAR_GREEN,      EGAR_CYAN,
    EGAR_RED,      EGAR_MAGENTA,      EGAR_BROWN,      EGAR_LIGHTGRAY,
    EGAR_DARKGRAY, EGAR_LIGHTBLUE,    EGAR_LIGHTGREEN, EGAR_LIGHTCYAN,
    EGAR_LIGHTRED, EGAR_LIGHTMAGENTA, EGAR_YELLOW,     EGAR_WHITE};

/* RGB complement of each EGA index, snapped back onto the palette.
 * Brown pairs with light blue. The other pairs are exact inverses. */
static const unsigned char ega_inv[16] = {15, 14, 13, 12, 11, 10, 9, 8,
                                          7,  6,  5,  4,  3,  2,  1, 0};

static GrColor g_ega[16];
static int g_ready;
/* Dark mode swaps the two MGRX color-info fields. The header qualifies
 * the pointer; the object in clrinfo.c is writable. Palette cells stay,
 * so shadows, desktop colors, and picture pixels do not move. The mouse
 * pointer is painted from the colors captured before the swap. */
static int g_dark;
static int g_swapped;
static int g_hw_ready;
static GrColor g_hw_white;
static GrColor g_hw_black;

static struct _GR_colorInfo *
color_info(void)
{
    return (struct _GR_colorInfo *)(void *)GrColorInfo;
}

void
icons_init(void)
{
    int i;

    for (i = 0; i < 16; i++) {
        g_ega[i] = GrAllocColor2(ega_rgb[i]);
    }
    g_ready = 1;
    /* Mode changes hand out new color handles. Rebuild every pattern. */
    patterns_rebind();
}

GrColor
icons_ega(int index)
{
    if (index < 0) {
        index = 0;
    }
    if (index > 15) {
        index = 15;
    }
    if (!g_ready) {
        icons_init();
    }
    return g_ega[index];
}

void
ui_colors_reset(void)
{
    struct _GR_colorInfo *info;

    /* The driver already restored real black and white. Do not swap back. */
    g_swapped = 0;
    g_dark = 0;
    g_hw_ready = 0;
    info = color_info();
    if (info->black == GrNOCOLOR) {
        (void)GrBlack();
    }
    if (info->white == GrNOCOLOR) {
        (void)GrWhite();
    }
    g_hw_black = info->black;
    g_hw_white = info->white;
    g_hw_ready = 1;
}

void
ui_set_dark(int on)
{
    struct _GR_colorInfo *info;
    GrColor tmp;

    on = on ? 1 : 0;
    if (!g_hw_ready) {
        ui_colors_reset();
    }
    if (on == g_swapped) {
        g_dark = on;
        return;
    }
    info = color_info();
    tmp = info->black;
    info->black = info->white;
    info->white = tmp;
    g_swapped = on;
    g_dark = on;
}

int
ui_dark(void)
{
    return g_dark;
}

GrColor
ui_color_black(void)
{
    return GrBlack();
}

GrColor
ui_color_white(void)
{
    return GrWhite();
}

GrColor
ui_hw_white(void)
{
    if (!g_hw_ready) {
        ui_colors_reset();
    }
    return g_hw_white;
}

GrColor
ui_hw_black(void)
{
    if (!g_hw_ready) {
        ui_colors_reset();
    }
    return g_hw_black;
}

/* invert complements every EGA index. swap_bw then exchanges black and
 * white while dark mode is on. Icons pass 0. Glyphs pass 1. The menu-bar
 * DOS Finder mark is drawn with icon_color, so it does not swap. */
static GrColor
indexed_color(unsigned char pix, int invert, int swap_bw)
{
    int idx;

    if (pix == 0 || pix > 16) {
        return GrBlack();
    }
    if (!g_ready) {
        icons_init();
    }
    idx = (int)pix - 1;
    if (invert) {
        idx = (int)ega_inv[idx];
    }
    if (swap_bw && ui_dark() && (idx == 0 || idx == 15)) {
        idx = 15 - idx;
    }
    return g_ega[idx];
}

GrColor
icon_color(unsigned char pix, int invert)
{
    return indexed_color(pix, invert, 0);
}

GrColor
glyph_color(unsigned char pix, int invert)
{
    return indexed_color(pix, invert, 1);
}

#ifndef FINDER_INSTALL
const UiIcon *
icon_folder(void)
{
    return &ic_folder;
}
const UiIcon *
icon_apps(void)
{
    return &ic_apps;
}
const UiIcon *
icon_program(void)
{
    return &ic_program;
}
const UiIcon *
icon_app(void)
{
    return &ic_app;
}
const UiIcon *
icon_document(void)
{
    return &ic_doc;
}
const UiIcon *
icon_file(void)
{
    return &ic_file;
}
const UiIcon *
icon_image(void)
{
    return &ic_image;
}
const UiIcon *
icon_movie(void)
{
    return &ic_movie;
}

const UiIcon *
icon_sound(void)
{
    return &ic_sound;
}
const UiIcon *
icon_midi(void)
{
    return &ic_midi;
}
const UiIcon *
icon_zip(void)
{
    return &ic_zip;
}
#endif
const UiIcon *
icon_disk(void)
{
    return &ic_disk;
}

#ifndef FINDER_INSTALL

const UiIcon *
icon_ftp(void)
{
    return &ic_ftp;
}
const UiIcon *
icon_floppy(void)
{
    return &ic_floppy;
}
const UiIcon *
icon_cdrom(void)
{
    return &ic_cdrom;
}
const UiIcon *
icon_track(void)
{
    return &ic_track;
}
const UiIcon *
icon_trash(void)
{
    return &ic_trash;
}
const UiIcon *
icon_trash_full(void)
{
    return &ic_trash_full;
}
#endif
const UiIcon *
icon_alert(void)
{
    return &ic_alert;
}
const UiIcon *
icon_info(void)
{
    return &ic_info;
}
const UiIcon *
icon_error(void)
{
    return &ic_error;
}
#ifndef FINDER_INSTALL
const UiIcon *
icon_finder(void)
{
    return &ic_finder;
}
const UiIcon *
icon_power(void)
{
    return &ic_power;
}
const UiIcon *
icon_search(void)
{
    return &ic_search;
}
const UiIcon *
icon_settings(int page)
{
    return &ic_settings[page];
}
#endif
