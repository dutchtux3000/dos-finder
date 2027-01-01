#include "res/resources.h"
#include "ui/finderui.h"
#include "glyphs_data.h"

/*
 * Glyphs. Art is the PNGs in gfx/glyphs, baked into glyphs_data.h.
 * df.png is the menu-bar monogram. check.png is the menu check.
 * down.png is the arrow on the right of a pulldown button.
 * submenu.png is the mark on a row that opens a submenu.
 * folder_lock.png is the padlock for a locked folder. The info strip
 * draws it beside the item count and does not invert it. List view
 * draws it on a read-only folder, and a selected row does invert it.
 * folder_trash.png is 8x8, the same size as the folder lock.
 * The info strip draws it on the Trash folder and on every
 * folder inside it. The strip does not invert it.
 * icon_lock.png is the badge on a 32 px icon. icon_lock_16.png is the
 * same badge for a file in a 16 px list row. A selected icon inverts it.
 * play.png, pause.png, and stop.png are the sound-window buttons.
 * prev.png and next.png are the previous and next track marks.
 * Those two are drawn only while a disc is loaded.
 * help_back.png and help_forward.png are Help history arrows.
 * move_up.png and move_down.png are the Settings pin-order buttons.
 * tab_add.png and tab_close.png are the tab strip's add and close marks.
 * Edit those PNGs and rebuild. The strip draws the baked pixels.
 * An open title, a highlighted row, a pressed button, or a
 * selected icon inverts each opaque pixel to its EGA complement.
 * Dark mode also swaps black and white, except on the menu-bar
 * DOS Finder mark.
 */

static void
draw_glyph_px(int x, int y, const unsigned char *px, int w, int h, int invert, int dark)
{
    int r, c;
    unsigned char v;
    GrColor color;

    for (r = 0; r < h; r++) {
        for (c = 0; c < w; c++) {
            v = px[(r * w) + c];
            if (v != 0) {
                if (dark) {
                    color = glyph_color(v, invert);
                } else {
                    color = icon_color(v, invert);
                }
                GrPlot(x + c, y + r, color);
            }
        }
    }
}

static void
draw_glyph(int x, int y, const unsigned char *px, int w, int h, int invert)
{
    draw_glyph_px(x, y, px, w, h, invert, 1);
}

int
ui_df_glyph_w(void)
{
    return FINDER_DF_W;
}

int
ui_df_glyph_h(void)
{
    return FINDER_DF_H;
}

void
ui_draw_df_glyph(int x, int y, int invert)
{
    /* The menu-bar mark keeps its authored colors in dark mode. */
    draw_glyph_px(x, y, finder_df, FINDER_DF_W, FINDER_DF_H, invert, 0);
}

int
ui_play_glyph_w(void)
{
    return FINDER_PLAY_W;
}

int
ui_play_glyph_h(void)
{
    return FINDER_PLAY_H;
}

void
ui_draw_play_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_play, FINDER_PLAY_W, FINDER_PLAY_H, invert);
}

int
ui_pause_glyph_w(void)
{
    return FINDER_PAUSE_W;
}

int
ui_pause_glyph_h(void)
{
    return FINDER_PAUSE_H;
}

void
ui_draw_pause_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_pause, FINDER_PAUSE_W, FINDER_PAUSE_H, invert);
}

int
ui_stop_glyph_w(void)
{
    return FINDER_STOP_W;
}

int
ui_stop_glyph_h(void)
{
    return FINDER_STOP_H;
}

void
ui_draw_stop_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_stop, FINDER_STOP_W, FINDER_STOP_H, invert);
}

int
ui_prev_glyph_w(void)
{
    return FINDER_PREV_W;
}

int
ui_prev_glyph_h(void)
{
    return FINDER_PREV_H;
}

void
ui_draw_prev_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_prev, FINDER_PREV_W, FINDER_PREV_H, invert);
}

int
ui_next_glyph_w(void)
{
    return FINDER_NEXT_W;
}

int
ui_next_glyph_h(void)
{
    return FINDER_NEXT_H;
}

void
ui_draw_next_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_next, FINDER_NEXT_W, FINDER_NEXT_H, invert);
}

int
ui_reload_glyph_w(void)
{
    return FINDER_RELOAD_W;
}

int
ui_reload_glyph_h(void)
{
    return FINDER_RELOAD_H;
}

void
ui_draw_reload_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_reload, FINDER_RELOAD_W, FINDER_RELOAD_H, invert);
}

int
ui_tab_add_glyph_w(void)
{
    return FINDER_TAB_ADD_W;
}

int
ui_tab_add_glyph_h(void)
{
    return FINDER_TAB_ADD_H;
}

void
ui_draw_tab_add_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_tab_add, FINDER_TAB_ADD_W, FINDER_TAB_ADD_H, invert);
}

int
ui_tab_close_glyph_w(void)
{
    return FINDER_TAB_CLOSE_W;
}

int
ui_tab_close_glyph_h(void)
{
    return FINDER_TAB_CLOSE_H;
}

void
ui_draw_tab_close_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_tab_close, FINDER_TAB_CLOSE_W, FINDER_TAB_CLOSE_H, invert);
}

int
ui_bookmark_glyph_w(void)
{
    return FINDER_BOOKMARK_W;
}

int
ui_bookmark_glyph_h(void)
{
    return FINDER_BOOKMARK_H;
}

void
ui_draw_bookmark_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_bookmark, FINDER_BOOKMARK_W, FINDER_BOOKMARK_H, invert);
}

void
ui_draw_bookmark_empty_glyph(int x, int y, int invert)
{
    _Static_assert(FINDER_BOOKMARK_EMPTY_W == FINDER_BOOKMARK_W
                       && FINDER_BOOKMARK_EMPTY_H == FINDER_BOOKMARK_H,
                   "Bookmark states use the same button geometry");
    draw_glyph(x, y, finder_bookmark_empty, FINDER_BOOKMARK_W, FINDER_BOOKMARK_H,
               invert);
}

int
ui_refresh_glyph_w(void)
{
    return FINDER_REFRESH_W;
}

int
ui_refresh_glyph_h(void)
{
    return FINDER_REFRESH_H;
}

void
ui_draw_refresh_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_refresh, FINDER_REFRESH_W, FINDER_REFRESH_H, invert);
}

int
ui_help_back_glyph_w(void)
{
    return FINDER_HELP_BACK_W;
}

int
ui_help_back_glyph_h(void)
{
    return FINDER_HELP_BACK_H;
}

void
ui_draw_help_back_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_help_back, FINDER_HELP_BACK_W, FINDER_HELP_BACK_H, invert);
}

int
ui_help_forward_glyph_w(void)
{
    return FINDER_HELP_FORWARD_W;
}

int
ui_help_forward_glyph_h(void)
{
    return FINDER_HELP_FORWARD_H;
}

void
ui_draw_help_forward_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_help_forward, FINDER_HELP_FORWARD_W, FINDER_HELP_FORWARD_H,
               invert);
}

int
ui_move_up_glyph_w(void)
{
    return FINDER_MOVE_UP_W;
}

int
ui_move_up_glyph_h(void)
{
    return FINDER_MOVE_UP_H;
}

void
ui_draw_move_up_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_move_up, FINDER_MOVE_UP_W, FINDER_MOVE_UP_H, invert);
}

int
ui_move_down_glyph_w(void)
{
    return FINDER_MOVE_DOWN_W;
}

int
ui_move_down_glyph_h(void)
{
    return FINDER_MOVE_DOWN_H;
}

void
ui_draw_move_down_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_move_down, FINDER_MOVE_DOWN_W, FINDER_MOVE_DOWN_H, invert);
}

int
ui_check_glyph_w(void)
{
    return FINDER_CHECK_W;
}

int
ui_check_glyph_h(void)
{
    return FINDER_CHECK_H;
}

void
ui_draw_check_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_check, FINDER_CHECK_W, FINDER_CHECK_H, invert);
}

int
ui_down_glyph_w(void)
{
    return FINDER_DOWN_W;
}

int
ui_down_glyph_h(void)
{
    return FINDER_DOWN_H;
}

void
ui_draw_down_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_down, FINDER_DOWN_W, FINDER_DOWN_H, invert);
}

int
ui_submenu_glyph_w(void)
{
    return FINDER_SUBMENU_W;
}

int
ui_submenu_glyph_h(void)
{
    return FINDER_SUBMENU_H;
}

void
ui_draw_submenu_glyph(int x, int y, int invert)
{
    draw_glyph(x, y, finder_submenu, FINDER_SUBMENU_W, FINDER_SUBMENU_H, invert);
}

int
ui_folder_lock_w(void)
{
    return FINDER_FOLDER_LOCK_W;
}

int
ui_folder_lock_h(void)
{
    return FINDER_FOLDER_LOCK_H;
}

void
ui_draw_folder_lock(int x, int y, int invert)
{
    draw_glyph(x, y, finder_folder_lock, FINDER_FOLDER_LOCK_W, FINDER_FOLDER_LOCK_H,
               invert);
}

int
ui_folder_trash_w(void)
{
    return FINDER_FOLDER_TRASH_W;
}

int
ui_folder_trash_h(void)
{
    return FINDER_FOLDER_TRASH_H;
}

void
ui_draw_folder_trash(int x, int y, int invert)
{
    draw_glyph(x, y, finder_folder_trash, FINDER_FOLDER_TRASH_W, FINDER_FOLDER_TRASH_H,
               invert);
}

int
ui_icon_lock_w(void)
{
    return FINDER_ICON_LOCK_W;
}

int
ui_icon_lock_h(void)
{
    return FINDER_ICON_LOCK_H;
}

void
ui_draw_icon_lock(int x, int y, int invert)
{
    draw_glyph(x, y, finder_icon_lock, FINDER_ICON_LOCK_W, FINDER_ICON_LOCK_H, invert);
}

int
ui_icon_lock_16_w(void)
{
    return FINDER_ICON_LOCK_16_W;
}

int
ui_icon_lock_16_h(void)
{
    return FINDER_ICON_LOCK_16_H;
}

void
ui_draw_icon_lock_16(int x, int y, int invert)
{
    draw_glyph(x, y, finder_icon_lock_16, FINDER_ICON_LOCK_16_W, FINDER_ICON_LOCK_16_H,
               invert);
}

/* Lower right. A glyph larger than the icon is not drawn, so a list
 * row stays 16 px. */
static void
draw_badge(int x, int y, int icon, const unsigned char *px, int w, int h, int invert)
{
    if (w < 1 || h < 1 || w > icon || h > icon) {
        return;
    }
    draw_glyph(x + icon - w, y + icon - h, px, w, h, invert);
}

void
ui_draw_folder_lock_badge(int x, int y, int icon, int invert)
{
    draw_badge(x, y, icon, finder_folder_lock, FINDER_FOLDER_LOCK_W,
               FINDER_FOLDER_LOCK_H, invert);
}

void
ui_draw_icon_lock_badge(int x, int y, int icon, int invert)
{
    if (icon <= UI_LIST_ICON) {
        draw_badge(x, y, icon, finder_icon_lock_16, FINDER_ICON_LOCK_16_W,
                   FINDER_ICON_LOCK_16_H, invert);
        return;
    }
    draw_badge(x, y, icon, finder_icon_lock, FINDER_ICON_LOCK_W, FINDER_ICON_LOCK_H,
               invert);
}

int
ui_list_lock_badge_h(void)
{
    int h;

    h = FINDER_ICON_LOCK_16_H;
    if (FINDER_FOLDER_LOCK_H > h) {
        h = FINDER_FOLDER_LOCK_H;
    }
    return h;
}
