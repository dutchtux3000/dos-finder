#include "res/resources.h"
#include <string.h>
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/types.h"
#include "platform/plat_input.h"

#define BOOT_PAUSE_MS  150
#define BOOT_STATUS_N  64
#define BOOT_ICON_X    16
#define BOOT_ICON_Y    16
#define BOOT_TEXT_X    60
#define BOOT_TITLE_Y   24
#define BOOT_STATUS_Y  56
#define BOOT_BAR_Y     76
#define POWER_PANEL_W  410

typedef struct {
    int x, y, w, h;
    int text_x;
    int barx, bary, barw;
    int status_y;
    int dirty_x1, dirty_y1, dirty_x2, dirty_y2;
} BootGeom;

static int g_open;
static int g_wmend;
static int g_done;
static int g_total;
static int g_synced_back;
static const char *g_power_title;
static char g_status[BOOT_STATUS_N];

static void boot_paint_full(void);
static void boot_paint_progress(void);

static void
boot_geom(BootGeom *g)
{
    g->w = UI_BOOT_W;
    g->h = UI_BOOT_H;
    g->x = (UI_SCREEN_W - g->w) / 2;
    g->y = (UI_SCREEN_H - g->h) / 2;
    g->text_x = g->x + BOOT_TEXT_X;
    g->barx = g->x + UI_BOOT_BAR_X;
    g->bary = g->y + BOOT_BAR_Y;
    g->barw = g->w - 2 * UI_BOOT_BAR_X;
    g->status_y = g->y + BOOT_STATUS_Y;
    g->dirty_x1 = g->x + 4;
    g->dirty_y1 = g->status_y;
    g->dirty_x2 = g->x + g->w - 5;
    g->dirty_y2 = g->bary + UI_PROGRESS_BAR_H - 1;
}

static void
boot_sync_back(void)
{
    UiState *ui;

    ui = ui_get();
    if (g_synced_back || ui == NULL || ui->back == NULL) {
        return;
    }
    GrBitBlt(ui->back, 0, 0, GrScreenContext(), 0, 0, GrMaxX(), GrMaxY(), GrWRITE);
    g_synced_back = 1;
}

static void
boot_present(int x1, int y1, int x2, int y2)
{
    UiState *ui;
    int mb;

    ui = ui_get();
    if (ui == NULL || ui->back == NULL) {
        return;
    }
    mb = GrMouseBlock(NULL, x1, y1, x2, y2);
    GrBitBlt(GrScreenContext(), x1, y1, ui->back, x1, y1, x2, y2, GrWRITE);
    GrMouseUnBlock(mb);
}

static int
boot_push(GrContext *saved)
{
    UiState *ui;

    ui = ui_get();
    if (ui != NULL && ui->back != NULL) {
        GrSaveContext(saved);
        GrSetContext(ui->back);
        return 1;
    }
    return 0;
}

static void
boot_pop(GrContext *saved, int pushed)
{
    if (pushed) {
        GrSetContext(saved);
    }
}

static void
boot_draw_chrome(const BootGeom *g)
{
    int ox, oy, ow, oh;

    ox = g->x - UI_DIALOG_FRAME;
    oy = g->y - UI_DIALOG_FRAME;
    ow = g->w + 2 * UI_DIALOG_FRAME;
    oh = g->h + 2 * UI_DIALOG_FRAME;

    if (g_power_title != NULL) {
        ui_fill_black(0, 0, UI_SCREEN_W - 1, UI_SCREEN_H - 1);
    } else {
        ui_fill_desktop(0, 0, UI_SCREEN_W - 1, UI_SCREEN_H - 1);
    }
    ui_draw_modal_frame(ox, oy, ow, oh);

    ui_icon_blit(g->x + BOOT_ICON_X, g->y + BOOT_ICON_Y,
                 g_power_title != NULL ? icon_power() : icon_finder(), 0);
    ui_text(g->text_x, g->y + BOOT_TITLE_Y,
            g_power_title != NULL ? g_power_title : "DOS Finder", GrBlack(), GrWhite());
}

static void
boot_draw_progress(const BootGeom *g)
{
    int fill;

    ui_fill_white(g->dirty_x1, g->dirty_y1, g->dirty_x2, g->dirty_y2);

    if (g_status[0] != '\0') {
        ui_text_font(&GrFont_PC6x8, g->text_x, g->status_y, g_status, GrBlack(),
                     GrWhite());
    }

    GrBox(g->barx, g->bary, g->barx + g->barw - 1, g->bary + UI_PROGRESS_BAR_H - 1,
          GrBlack());
    if (g_total > 0 && g_done > 0) {
        fill = (g_done * g->barw) / g_total;
        if (fill > g->barw) {
            fill = g->barw;
        }
        if (fill > 0) {
            ui_fill_black(g->barx, g->bary, g->barx + fill - 1,
                          g->bary + UI_PROGRESS_BAR_H - 1);
        }
    }
}

static void
boot_paint_full(void)
{
    BootGeom g;
    GrContext saved;
    int pushed, mb, dark;

    if (!g_open) {
        return;
    }
    boot_geom(&g);
    boot_sync_back();
    pushed = boot_push(&saved);
    mb = 0;
    if (!pushed) {
        mb = GrMouseBlock(NULL, 0, 0, GrMaxX(), GrMaxY());
    }
    dark = ui_dark();
    if (g_power_title != NULL) ui_set_dark(FINDER_FALSE);
    boot_draw_chrome(&g);
    boot_draw_progress(&g);
    if (g_power_title != NULL) ui_set_dark(dark);
    boot_pop(&saved, pushed);
    if (!pushed) {
        GrMouseUnBlock(mb);
    }
    boot_present(0, 0, GrMaxX(), GrMaxY());
}

static void
boot_paint_progress(void)
{
    BootGeom g;
    GrContext saved;
    int pushed, mb, dark;

    if (!g_open) {
        return;
    }
    boot_geom(&g);
    boot_sync_back();
    pushed = boot_push(&saved);
    mb = 0;
    if (!pushed) {
        mb = GrMouseBlock(NULL, g.dirty_x1, g.dirty_y1, g.dirty_x2, g.dirty_y2);
    }
    dark = ui_dark();
    if (g_power_title != NULL) ui_set_dark(FINDER_FALSE);
    boot_draw_progress(&g);
    if (g_power_title != NULL) ui_set_dark(dark);
    boot_pop(&saved, pushed);
    if (!pushed) {
        GrMouseUnBlock(mb);
    }
    boot_present(g.dirty_x1, g.dirty_y1, g.dirty_x2, g.dirty_y2);
}

static void
boot_pump(void)
{
    GrEvent ev;

    while (GrEventCheck()) {
        GrEventRead(&ev);
        if (ev.type == GREV_EXPOSE) {
            boot_paint_full();
        } else if (ev.type == GREV_WMEND) {
            g_wmend = 1;
        }
    }
}

static void
boot_begin_panel(const char *power_title)
{
    g_open = 1;
    g_wmend = 0;
    g_done = 0;
    g_total = 1;
    g_synced_back = 0;
    g_status[0] = '\0';
    g_power_title = power_title;
    icons_init();
    GrMouseEraseCursor();
    boot_paint_full();
    plat_pause_ms(BOOT_PAUSE_MS);
    boot_pump();
}

void
boot_begin(void)
{
    boot_begin_panel(NULL);
}

void
boot_power_begin(int reboot)
{
    boot_begin_panel(reboot ? "Rebooting..." : "Shutting down...");
}

void
boot_power_result(const char *message, int can_reboot)
{
    const char *prompt = "Press R to reboot.";
    int x, y, prompt_x;

    x = (UI_SCREEN_W - POWER_PANEL_W) / 2;
    y = (UI_SCREEN_H - UI_BOOT_H) / 2;
    prompt_x =
        (UI_SCREEN_W
         - GrFontStringWidth(&GrFont_PC6x8, prompt, (int)strlen(prompt), GR_BYTE_TEXT))
        / 2;
    ui_fill_black(0, 0, UI_SCREEN_W - 1, UI_SCREEN_H - 1);
    ui_draw_modal_frame(x - UI_DIALOG_FRAME, y - UI_DIALOG_FRAME,
                        POWER_PANEL_W + 2 * UI_DIALOG_FRAME,
                        UI_BOOT_H + 2 * UI_DIALOG_FRAME);
    ui_icon_blit(x + BOOT_ICON_X, y + BOOT_ICON_Y, icon_power(), 0);
    ui_text(x + BOOT_TEXT_X, y + BOOT_TITLE_Y, message, GrBlack(), GrWhite());
    if (can_reboot) {
        ui_text_font(&GrFont_PC6x8, prompt_x, y + BOOT_BAR_Y, prompt, GrBlack(),
                     GrWhite());
    }
}

void
boot_step(const char *status, int done, int total)
{
    if (!g_open) {
        return;
    }
    if (status != NULL) {
        strncpy(g_status, status, BOOT_STATUS_N - 1);
        g_status[BOOT_STATUS_N - 1] = '\0';
    }
    g_done = done;
    g_total = (total > 0) ? total : 1;
    boot_pump();
    boot_paint_progress();
    plat_pause_ms(BOOT_PAUSE_MS);
    boot_pump();
}

void
boot_end(void)
{
    if (!g_open) {
        return;
    }
    g_open = 0;
    if (g_wmend) {
        GrEventParEnqueue(GREV_WMEND, 0, 0, 0, 0);
    }
    GrMouseDisplayCursor();
}
