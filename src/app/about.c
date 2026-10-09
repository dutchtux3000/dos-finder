#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "platform/plat.h"
#include "app/types.h"
#include "app/app.h"

static int
find_about(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use
            && strcmp(ui->windows[i].title, "About DOS Finder") == 0) {
            return i;
        }
    }
    return -1;
}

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
draw_about(UiWindow *w)
{
    char line[80], tot_s[24], free_s[24];
    unsigned long tot, unused;
    int x, y, barw, fill_f, fill_s;

    x = w->x;
    y = w->y;
    plat_mem_info(&tot, &unused);
    ui_icon_blit(x + 16, y + UI_TITLEBAR_H + 6, icon_finder(), 0);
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

    ui_text(x + 60, y + UI_TITLEBAR_H + 6, "DOS Finder", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + 60, y + UI_TITLEBAR_H + 22, FINDER_VERSION,
                 GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + 60, y + UI_TITLEBAR_H + 34, "32-bit DPMI",
                 GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + w->w / 2, y + 28, "DOS Finder contributors",
                 GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + w->w / 2, y + 46, "Graphics: MGRX",
                 GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + w->w / 2, y + 58, "mgrx.fgrim.com",
                 GrBlack(), GrWhite());
    fmt_video(line, (int)sizeof(line));
    ui_text_font(&GrFont_PC8x8, x + 16, y + 72, line, GrBlack(), GrWhite());
    fs_format_k(tot, tot_s, (int)sizeof(tot_s));
    fs_format_k(unused, free_s, (int)sizeof(free_s));
    sprintf(line, "Total Memory %s    Unused %s", tot_s, free_s);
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
}

static int
about_event(UiWindow *w, GrEvent *ev)
{
    (void)w;
    /* Front About window consumes keys so Return/arrows do not hit the desktop. */
    return ev->type == GREV_KEY;
}

void
app_about(void)
{
    UiState *ui;
    UiWindow *w;
    int idx, x, y;

    idx = find_about();
    if (idx >= 0) {
        ui_window_raise(idx);
        return;
    }

    x = (UI_SCREEN_W - UI_ABOUT_W) / 2;
    y = (UI_SCREEN_H - UI_ABOUT_H) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = ui_window_create(UI_WK_DIALOG, "About DOS Finder",
                           x, y, UI_ABOUT_W, UI_ABOUT_H);
    if (idx < 0) {
        return;
    }
    ui = ui_get();
    w = &ui->windows[idx];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = UI_ABOUT_W;
    w->min_h = UI_ABOUT_H;
    w->draw_content = draw_about;
    w->event_content = about_event;
    ui_mark_dirty();
}
