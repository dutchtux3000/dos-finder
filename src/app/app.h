#ifndef FINDER_APP_H
#define FINDER_APP_H

#include "fs/fs.h"

void desktop_init(void);
void desktop_rebuild(void);
void app_init(void);
void boot_begin(void);
void boot_step(const char *status, int done, int total);
void boot_end(void);
void app_request_quit(void);
int  app_should_quit(void);
int  app_open_folder(const char *logical, int x, int y);
void app_open_entry(FolderModel *m, int idx);
void app_refresh_folders(void);
void app_open_desk_icon(int idx);
void app_handle_key(GrEvent *ev);
void app_new_folder(void);
void app_open_selection(void);
void app_duplicate(void);
void app_delete_sel(void);
void app_rename_sel(void);
void app_copy_to(int move);
void app_get_info(void);
void app_info_show(const char *logical);
void app_select_all(void);
void app_clear_sel(void);
void app_deselect_folders(void);
void app_deselect_desktop(void);
void app_set_view(int view, int sort);
void app_sync_menus(void);
void app_drag_update(int mx, int my);
void app_drag_drop(int mx, int my, int ctrl);
void app_marquee_update(int mx, int my);
void app_marquee_end(int mx, int my);
int  app_desk_hit(int mx, int my);
int  app_view_checked(int cmd);
void app_about(void);
void app_settings(void);
/* 1 on success. 0 if the mode failed, -1 if the backbuffer failed.
 * On failure the previous mode is restored. */
int  app_set_video(int width, int height, int bpp);
int  app_open_document(const char *logical);

#endif
