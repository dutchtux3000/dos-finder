#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/plat.h"
#include "app/types.h"
#include "app/app.h"

static void
fmt_video(char *out, int n)
{
    const GrVideoMode *vm;
    int w, h, bpp;
    unsigned long nc;

    if (out == NULL || n < 8) {
        return;
    }
    w = GrScreenX();
    h = GrScreenY();
    nc = (unsigned long)GrNumColors();
    vm = GrCurrentVideoMode();
    bpp = (vm != NULL) ? (int)(unsigned char)vm->bpp : 0;
    if (bpp > 0 && bpp <= 8 && nc > 0 && nc <= 256ul) {
        sprintf(out, "%d x %d, %d-bit (%lu colors)", w, h, bpp, nc);
    } else if (bpp > 0) {
        sprintf(out, "%d x %d, %d-bit", w, h, bpp);
    } else {
        sprintf(out, "%d x %d, %lu colors", w, h, nc);
    }
    out[n - 1] = '\0';
}

static void
paint_about(int x, int y, int w, int h, unsigned long tot, unsigned long unused,
            int fill_f, int fill_s, int barw)
{
    char line[80];
    ui_drop_shadow(x, y, w, h);
    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    ui_fill_stripes(x + 1, y + 1, x + w - 2, y + UI_TITLEBAR_H);
    ui_fill_white(x + w / 2 - 90, y + 3, x + w / 2 + 90, y + UI_TITLEBAR_H - 3);
    ui_text_center(x + w / 2, y + 3, "About DOS Finder", GrBlack(), GrWhite());
    GrBox(x, y, x + w - 1, y + UI_TITLEBAR_H, GrBlack());

    ui_text(x + 16, y + 28, "DOS Finder", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + 16, y + 46, FINDER_VERSION, GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + 16, y + 58, "32-bit DPMI", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + w / 2, y + 28, "DOS Finder contributors", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + w / 2, y + 46, "Graphics: MGRX", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + w / 2, y + 58, "mgrx.fgrim.com", GrBlack(), GrWhite());
    fmt_video(line, (int)sizeof(line));
    ui_text_font(&GrFont_PC8x8, x + 16, y + 72, line, GrBlack(), GrWhite());
    sprintf(line, "Total Memory %luK    Unused %luK", tot, unused);
    ui_text_font(&GrFont_PC8x8, x + 16, y + 90, line, GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + 16, y + 112, "Finder", GrBlack(), GrWhite());
    GrBox(x + 70, y + 112, x + 70 + barw, y + 112 + UI_ABOUT_BAR_H, GrBlack());
    if (fill_f > 0) {
        ui_fill_black(x + 70, y + 113, x + 69 + fill_f, y + 111 + UI_ABOUT_BAR_H);
    }
    ui_text_font(&GrFont_PC8x8, x + 16, y + 132, "System", GrBlack(), GrWhite());
    GrBox(x + 70, y + 132, x + 70 + barw, y + 132 + UI_ABOUT_BAR_H, GrBlack());
    if (fill_s > 0) {
        ui_fill_black(x + 70, y + 133, x + 69 + fill_s, y + 131 + UI_ABOUT_BAR_H);
    }
    ui_draw_button(x + w - 16 - UI_BTN_W, y + h - 16 - UI_BTN_H,
                   UI_BTN_W, UI_BTN_H, "OK", 0, 1);
}

void
app_about(void)
{
    UiState *ui;
    GrEvent ev;
    int x, y, w, h, done, mb;
    unsigned long tot, unused;
    int barw, fill_f, fill_s;
    GrContext saved;

    ui = ui_get();
    w = UI_ABOUT_W;
    h = UI_ABOUT_H;
    x = (UI_SCREEN_W - w) / 2;
    y = (UI_SCREEN_H - h) / 2;
    plat_mem_info(&tot, &unused);
    barw = UI_ABOUT_BAR_W;
    fill_f = tot ? (int)((160ul * (unsigned long)barw) / tot) : 20;
    fill_s = tot ? (int)((unused * (unsigned long)barw) / tot) : barw / 2;
    if (fill_f < 4) {
        fill_f = 4;
    }
    if (fill_f > barw) {
        fill_f = barw;
    }
    if (fill_s > barw) {
        fill_s = barw;
    }
    ui->dialog_open = 1;
    done = 0;
    while (!done) {
        if (ui->back) {
            GrSaveContext(&saved);
            GrSetContext(ui->back);
            ui_draw_desktop_layer();
            ui_draw_windows();
            ui_draw_menubar();
            paint_about(x, y, w, h, tot, unused, fill_f, fill_s, barw);
            GrSetContext(&saved);
            mb = GrMouseBlock(NULL, 0, 0, GrMaxX(), GrMaxY());
            GrBitBlt(GrScreenContext(), 0, 0, ui->back, 0, 0,
                     ui->back->gc_xmax, ui->back->gc_ymax, GrWRITE);
            GrMouseUnBlock(mb);
        }
        GrEventWait(&ev);
        if (ev.type == GREV_KEY
            && (ev.p1 == GrKey_Return || ev.p1 == GrKey_Escape || ev.p1 == 27
                || ev.p1 == '\n' || ev.p1 == '\r')) {
            done = 1;
        }
        if (ev.type == GREV_MOUSE && ev.p1 == GRMOUSE_LB_PRESSED) {
            if (ui_in_rect((int)ev.p2, (int)ev.p3,
                           x + w - 16 - UI_BTN_W, y + h - 16 - UI_BTN_H,
                           UI_BTN_W, UI_BTN_H)) {
                done = 1;
            }
        }
        if (ev.type == GREV_WMEND) {
            done = 1;
        }
    }
    ui->dialog_open = 0;
    ui_mark_dirty();
    ui_frame();
}
