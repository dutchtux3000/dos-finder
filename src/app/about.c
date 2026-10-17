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

/* Same units as file sizes (K, MB, GB, TB), with a space: "1.12 MB", "46.97 GB". */
static void
fmt_mem(unsigned long kb, char *buf, int n)
{
    char raw[32];
    int i, j;

    if (buf == NULL || n < 2) {
        return;
    }
    fs_format_k(kb, raw, (int)sizeof(raw));
    j = 0;
    for (i = 0; raw[i] != '\0' && j < n - 1; i++) {
        if (raw[i] >= 'A' && raw[i] <= 'Z' && j > 0
            && buf[j - 1] >= '0' && buf[j - 1] <= '9') {
            buf[j++] = ' ';
            if (j >= n - 1) {
                break;
            }
        }
        buf[j++] = raw[i];
    }
    buf[j] = '\0';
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
        sprintf(out, "%d x %d %d-bit (%lu colors)", w, h, bpp, nc);
    } else if (bpp > 0) {
        sprintf(out, "%d x %d %d-bit", w, h, bpp);
    } else {
        sprintf(out, "%d x %d %lu colors", w, h, nc);
    }
    out[n - 1] = '\0';
}

static void
draw_thin(int x, int y, const char *s)
{
    ui_text_font(&GrFont_PC8x8, x, y, s, GrBlack(), GrWhite());
}

static void
draw_about(UiWindow *w)
{
    char line[96], mem[32], ver[48];
    unsigned long tot, unused, used;
    int cx, cy, cw, ch, tx, iy, y;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cw;
    (void)ch;
    plat_mem_info(&tot, &unused);
    if (unused > tot) {
        unused = tot;
    }
    used = tot - unused;

    iy = cy + 8;
    ui_icon_blit(cx + 16, iy, icon_finder(), 0);
    tx = cx + 16 + UI_ICON + 12;
    sprintf(ver, "DOS Finder version %s", FINDER_VERSION);
    ui_text(tx, iy + (UI_ICON - ui_text_height()) / 2, ver, GrBlack(), GrWhite());

    y = iy + UI_ICON + 8;
    draw_thin(tx, y, "DOS Finder contributors");

    y += 24;
    draw_thin(tx, y, "Graphics: MGRX (mgrx.fgrim.com)");
    y += 12;
    fmt_video(line, (int)sizeof(line));
    draw_thin(tx, y, line);

    y += 24;
    fmt_mem(used, mem, (int)sizeof(mem));
    sprintf(line, "Used memory: %s", mem);
    draw_thin(tx, y, line);
    y += 12;
    fmt_mem(unused, mem, (int)sizeof(mem));
    sprintf(line, "Free memory: %s", mem);
    draw_thin(tx, y, line);
    y += 12;
    fmt_mem(tot, mem, (int)sizeof(mem));
    sprintf(line, "Total memory: %s", mem);
    draw_thin(tx, y, line);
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
