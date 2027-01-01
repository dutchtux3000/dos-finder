#ifndef FINDER_RESOURCES_H
#define FINDER_RESOURCES_H
#include "ui/finderui.h"

int ui_folder_lock_w(void);
int ui_folder_lock_h(void);
void ui_draw_folder_lock(int x, int y, int invert);
/* Trash window info strip. Same slot and size as the folder lock. */
int ui_folder_trash_w(void);
int ui_folder_trash_h(void);
void ui_draw_folder_trash(int x, int y, int invert);
int ui_icon_lock_w(void);
int ui_icon_lock_h(void);
void ui_draw_icon_lock(int x, int y, int invert);
int ui_icon_lock_16_w(void);
int ui_icon_lock_16_h(void);
void ui_draw_icon_lock_16(int x, int y, int invert);
/* Lower right of an icon. icon is the bitmap size, 32 or 16.
 * A 16 px icon uses icon_lock_16.png. */
void ui_draw_icon_lock_badge(int x, int y, int icon, int invert);
void ui_draw_folder_lock_badge(int x, int y, int icon, int invert);
/* Taller of the two list-view badges. Both fit in a 16 px row. */
int ui_list_lock_badge_h(void);
int ui_df_glyph_w(void);
int ui_df_glyph_h(void);
void ui_draw_df_glyph(int x, int y, int invert);
/* Sound-window marks. gfx/glyphs/play.png, pause.png, and stop.png.
 * invert is set while the button is pressed. */
int ui_play_glyph_w(void);
int ui_play_glyph_h(void);
void ui_draw_play_glyph(int x, int y, int invert);
int ui_pause_glyph_w(void);
int ui_pause_glyph_h(void);
void ui_draw_pause_glyph(int x, int y, int invert);
int ui_stop_glyph_w(void);
int ui_stop_glyph_h(void);
void ui_draw_stop_glyph(int x, int y, int invert);
/* Previous and next track. gfx/glyphs/prev.png and next.png.
 * The sound window draws these only while a disc is loaded. */
int ui_prev_glyph_w(void);
int ui_prev_glyph_h(void);
void ui_draw_prev_glyph(int x, int y, int invert);
int ui_next_glyph_w(void);
int ui_next_glyph_h(void);
void ui_draw_next_glyph(int x, int y, int invert);
/* Help history arrows. Separate from the audio CD track marks. */
int ui_reload_glyph_w(void);
int ui_reload_glyph_h(void);
void ui_draw_reload_glyph(int x, int y, int invert);
int ui_tab_add_glyph_w(void);
int ui_tab_add_glyph_h(void);
void ui_draw_tab_add_glyph(int x, int y, int invert);
int ui_tab_close_glyph_w(void);
int ui_tab_close_glyph_h(void);
void ui_draw_tab_close_glyph(int x, int y, int invert);
int ui_bookmark_glyph_w(void);
int ui_bookmark_glyph_h(void);
void ui_draw_bookmark_glyph(int x, int y, int invert);
void ui_draw_bookmark_empty_glyph(int x, int y, int invert);
int ui_refresh_glyph_w(void);
int ui_refresh_glyph_h(void);
void ui_draw_refresh_glyph(int x, int y, int invert);
int ui_help_back_glyph_w(void);
int ui_help_back_glyph_h(void);
void ui_draw_help_back_glyph(int x, int y, int invert);
int ui_help_forward_glyph_w(void);
int ui_help_forward_glyph_h(void);
void ui_draw_help_forward_glyph(int x, int y, int invert);
/* Settings pin order. gfx/glyphs/move_up.png and move_down.png. */
int ui_move_up_glyph_w(void);
int ui_move_up_glyph_h(void);
void ui_draw_move_up_glyph(int x, int y, int invert);
int ui_move_down_glyph_w(void);
int ui_move_down_glyph_h(void);
void ui_draw_move_down_glyph(int x, int y, int invert);
void icons_init(void);
UiColor icon_color(unsigned char pix, int invert);
/* Same as icon_color, then black and white swap while dark mode is on. */
UiColor glyph_color(unsigned char pix, int invert);
UiColor icons_ega(int index);
const UiIcon *icon_folder(void);
/* APPS directory beside Finder. Another folder named APPS stays icon_folder. */
const UiIcon *icon_apps(void);
const UiIcon *icon_program(void);
/* Directory whose name ends in .APP. The program window plus a folder tab. */
const UiIcon *icon_app(void);
const UiIcon *icon_document(void);
const UiIcon *icon_file(void);
const UiIcon *icon_image(void);
const UiIcon *icon_sound(void);
const UiIcon *icon_movie(void);
const UiIcon *icon_midi(void);
const UiIcon *icon_zip(void);
const UiIcon *icon_disk(void);
const UiIcon *icon_ftp(void);
const UiIcon *icon_floppy(void);
const UiIcon *icon_cdrom(void);
/* Audio CD track. Not a file, so it is not chosen by name. */
const UiIcon *icon_track(void);
const UiIcon *icon_trash(void);
/* Same can as icon_trash, with paper in the mouth. */
const UiIcon *icon_trash_full(void);
const UiIcon *icon_key(void);
const UiIcon *icon_alert(void);
const UiIcon *icon_info(void);
const UiIcon *icon_error(void);
const UiIcon *icon_finder(void);
const UiIcon *icon_power(void);
/* Search window mark. Art is gfx/icons/search.png. */
const UiIcon *icon_search(void);
const UiIcon *icon_settings(int page);

void patterns_init(void);
void patterns_set_desktop(int color, int pattern);
void patterns_rebind(void);
/* Frees the prerendered desktop picture. The next fill builds it again. */
void patterns_cache_drop(void);
void patterns_preview(int x1, int y1, int x2, int y2, int color, int pattern);

#endif
