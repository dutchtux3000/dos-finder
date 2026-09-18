#include <string.h>
#include "ui/finderui.h"

static UiIcon ic_folder;
static UiIcon ic_tools;
static UiIcon ic_doc;
static UiIcon ic_disk;
static UiIcon ic_trash;
static UiIcon ic_alert;
static UiIcon ic_finder;

static void
icon_plot(UiIcon *ic, int x, int y, int black)
{
    int i;
    unsigned char bit;

    if (x < 0 || x >= ICON_SIZE || y < 0 || y >= ICON_SIZE) {
        return;
    }
    i = y * ICON_ROWBYTES + (x >> 3);
    bit = (unsigned char)(0x80u >> (x & 7));
    ic->mask[i] |= bit;
    if (black) {
        ic->bits[i] |= bit;
    } else {
        ic->bits[i] &= (unsigned char)~bit;
    }
}

static void
icon_hline(UiIcon *ic, int x1, int x2, int y, int black)
{
    int x;
    if (x1 > x2) {
        x = x1; x1 = x2; x2 = x;
    }
    for (x = x1; x <= x2; x++) {
        icon_plot(ic, x, y, black);
    }
}

static void
icon_vline(UiIcon *ic, int x, int y1, int y2, int black)
{
    int y;
    if (y1 > y2) {
        y = y1; y1 = y2; y2 = y;
    }
    for (y = y1; y <= y2; y++) {
        icon_plot(ic, x, y, black);
    }
}

static void
icon_rect(UiIcon *ic, int x1, int y1, int x2, int y2, int fill, int black)
{
    int x, y;
    if (fill) {
        for (y = y1; y <= y2; y++) {
            for (x = x1; x <= x2; x++) {
                icon_plot(ic, x, y, black);
            }
        }
    } else {
        icon_hline(ic, x1, x2, y1, black);
        icon_hline(ic, x1, x2, y2, black);
        icon_vline(ic, x1, y1, y2, black);
        icon_vline(ic, x2, y1, y2, black);
    }
}

static void
icon_fill_white(UiIcon *ic)
{
    int x, y;
    for (y = 0; y < ICON_SIZE; y++) {
        for (x = 0; x < ICON_SIZE; x++) {
            icon_plot(ic, x, y, 0);
        }
    }
}

static void
make_folder(UiIcon *ic)
{
    memset(ic, 0, sizeof(*ic));
    strcpy(ic->name, "folder");
    icon_fill_white(ic);
    icon_rect(ic, 4, 8, 12, 12, 1, 1);     /* tab */
    icon_rect(ic, 3, 11, 28, 28, 0, 1);    /* body outline */
    icon_rect(ic, 4, 12, 27, 27, 1, 0);    /* body fill */
    icon_hline(ic, 3, 28, 11, 1);
}

static void
make_tools(UiIcon *ic)
{
    make_folder(ic);
    strcpy(ic->name, "tools");
    /* small wrench-like mark */
    icon_hline(ic, 10, 21, 18, 1);
    icon_hline(ic, 10, 21, 19, 1);
    icon_rect(ic, 18, 16, 22, 22, 0, 1);
}

static void
make_doc(UiIcon *ic)
{
    memset(ic, 0, sizeof(*ic));
    strcpy(ic->name, "document");
    icon_fill_white(ic);
    icon_rect(ic, 8, 4, 24, 28, 0, 1);
    icon_rect(ic, 9, 5, 23, 27, 1, 0);
    /* dog-ear */
    icon_hline(ic, 18, 24, 4, 1);
    icon_vline(ic, 18, 4, 10, 1);
    icon_hline(ic, 18, 24, 10, 1);
    icon_plot(ic, 24, 4, 0);
    icon_plot(ic, 23, 5, 0);
    icon_plot(ic, 22, 6, 0);
    icon_hline(ic, 11, 20, 14, 1);
    icon_hline(ic, 11, 20, 18, 1);
    icon_hline(ic, 11, 16, 22, 1);
}

static void
make_disk(UiIcon *ic)
{
    memset(ic, 0, sizeof(*ic));
    strcpy(ic->name, "disk");
    icon_fill_white(ic);
    icon_rect(ic, 6, 6, 26, 26, 0, 1);
    icon_rect(ic, 7, 7, 25, 25, 1, 0);
    icon_rect(ic, 12, 10, 20, 16, 0, 1);
    icon_rect(ic, 13, 11, 19, 15, 1, 1);
    icon_rect(ic, 10, 20, 22, 24, 1, 1);
    icon_hline(ic, 12, 20, 22, 0);
}

static void
make_trash(UiIcon *ic)
{
    int i;
    memset(ic, 0, sizeof(*ic));
    strcpy(ic->name, "trash");
    icon_fill_white(ic);
    icon_hline(ic, 10, 22, 6, 1);
    icon_rect(ic, 14, 4, 18, 6, 1, 1);
    icon_hline(ic, 8, 24, 8, 1);
    icon_vline(ic, 8, 8, 26, 1);
    icon_vline(ic, 24, 8, 26, 1);
    icon_hline(ic, 8, 24, 26, 1);
    for (i = 12; i <= 20; i += 4) {
        icon_vline(ic, i, 11, 23, 1);
    }
}

static void
make_alert(UiIcon *ic)
{
    memset(ic, 0, sizeof(*ic));
    strcpy(ic->name, "alert");
    icon_fill_white(ic);
    icon_rect(ic, 6, 4, 26, 28, 0, 1);
    icon_rect(ic, 7, 5, 25, 27, 1, 0);
    /* D */
    icon_vline(ic, 11, 8, 24, 1);
    icon_vline(ic, 12, 8, 24, 1);
    icon_hline(ic, 11, 20, 8, 1);
    icon_hline(ic, 11, 20, 24, 1);
    icon_vline(ic, 20, 10, 22, 1);
    icon_vline(ic, 21, 11, 21, 1);
}

static void
make_finder(UiIcon *ic)
{
    memset(ic, 0, sizeof(*ic));
    strcpy(ic->name, "finder");
    icon_fill_white(ic);
    icon_rect(ic, 0, 0, 31, 31, 0, 1);
    icon_rect(ic, 1, 1, 30, 30, 1, 0);
    /* D */
    icon_rect(ic, 4, 5, 6, 26, 1, 1);
    icon_rect(ic, 4, 5, 14, 7, 1, 1);
    icon_rect(ic, 4, 24, 14, 26, 1, 1);
    icon_rect(ic, 13, 8, 16, 23, 1, 1);
    icon_plot(ic, 16, 8, 0);
    icon_plot(ic, 16, 23, 0);
    /* F */
    icon_rect(ic, 19, 5, 21, 26, 1, 1);
    icon_rect(ic, 19, 5, 28, 7, 1, 1);
    icon_rect(ic, 19, 14, 26, 16, 1, 1);
}

void
icons_init(void)
{
    make_folder(&ic_folder);
    make_tools(&ic_tools);
    make_doc(&ic_doc);
    make_disk(&ic_disk);
    make_trash(&ic_trash);
    make_alert(&ic_alert);
    make_finder(&ic_finder);
}

const UiIcon *icon_folder(void)       { return &ic_folder; }
const UiIcon *icon_folder_tools(void) { return &ic_tools; }
const UiIcon *icon_document(void)     { return &ic_doc; }
const UiIcon *icon_disk(void)         { return &ic_disk; }
const UiIcon *icon_trash(void)        { return &ic_trash; }
const UiIcon *icon_alert(void)        { return &ic_alert; }
const UiIcon *icon_finder(void)       { return &ic_finder; }
