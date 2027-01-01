#ifndef FINDER_APP_H
#define FINDER_APP_H

int app_run_program(const char *logical);
int app_run_pending(void);
int app_power_pending(void);
int app_queue_power(int reboot);
void app_run_shell(void);

#include "fs/fs.h"
#include "shell/folder_state.h"

void desktop_init(void);
void desktop_rebuild(void);
int desktop_sort_column(void);
void desktop_choose_sort(int sort);
void app_focus_desktop(void);
void app_init(void);
void boot_begin(void);
void boot_step(const char *status, int done, int total);
void boot_end(void);
void boot_power_begin(int reboot);
void boot_power_result(const char *message, int can_reboot);
/* Save pending comments and check applications before saving the session. */
int app_confirm_exit(void);
void app_request_quit(void);
void app_request_power(int reboot);
int app_clear_folder_views(int remote_removable_only);
int app_should_quit(void);
/* x < 0 or y < 0 takes the next cascade step. Folders and documents
 * share those steps. A saved frame passes its own coordinates and is
 * not moved onto a step. */
int app_open_folder(const char *logical, int x, int y);
/* Let the caller handle a listing error instead of showing the folder alert. */
int app_open_folder_checked(const char *logical, int x, int y, int *load_error);
/* Next cascade corner for a frame of this size. */
void app_cascade_point(int frame_w, int frame_h, int *x, int *y);
/* Folder window title. A zip uses the archive name and the path inside it. */
void app_folder_title(const char *logical, char *out, int n);
/* Scroll the front list-view folder so the primary row stays visible. */
void app_list_reveal(void);
/* Fully visible list rows under the header. At least 1. */
int app_list_page_rows(void);
/* Shift list scroll by delta rows. The highlight stays put on screen. */
void app_list_scroll_rows(int delta);
/* Scroll the front icon-view folder so the primary icon stays visible. */
void app_icon_reveal(void);
/* Icons in one screen: visible grid rows times columns. At least 1. */
int app_icon_page_items(void);
/* Shift icon scroll by the grid rows between the two indexes. */
void app_icon_scroll_items(int old_idx, int new_idx);
void app_open_entry(FolderView *m, int idx);
/* Arm the open zoom from this folder icon or list glyph. */
void app_zoom_from_entry(FolderView *m, int idx);
/* Arm the close zoom from this window's icon. When that folder is gone,
 * aim at the nearest open folder window, or at the drive icon. */
typedef struct UiWindow UiWindow;
void app_arm_zoom_close(UiWindow *w);
void app_refresh_folders(void);
/* Reload the front folder window, or the desktop when that is front. */
void app_toggle_hidden(void);
void app_toggle_comments(void);
void app_refresh_front(void);
void app_open_desk_icon(int idx);
void app_handle_key(GrEvent *ev);
void app_new_folder(void);
void app_open_selection(void);
void app_duplicate(void);
void app_delete_sel(void);
/* Confirm, then remove the selection. A hard-disk item is not set aside. */
void app_delete_now(void);
void app_trash_sel(void);
void app_put_away(void);
void app_empty_trash(void);
void app_rename_sel(void);
void app_eject_sel(void);
void app_copy_to(int move);
/* Extract each selected .ZIP. A writable folder gets a new folder beside
 * that zip. Shift, a CD-ROM, or another read-only folder asks where to
 * put it. The new folder still uses the archive name without .ZIP. */
void app_extract_zips(void);
/* Compress the selection into one zip. A writable folder writes it beside
 * the first item, without a password. Shift, a CD-ROM, or another
 * read-only folder opens a normal window. ... uses the save dialog to
 * name the zip, and an optional password encrypts a new or replaced
 * archive. Cancel, the close box, or Esc writes nothing. */
void app_compress_sel(void);
/* Ask for a zip password when the archive needs one. 0 continues.
 * Cancel is -1 with no alert. A bad archive or password alerts. */
int app_zip_prepare(const char *logical);
void app_file_cut(void);
void app_file_copy(void);
void app_file_paste(void);
void app_get_info(void);
int app_info_save_all(void);
void app_info_show(const char *logical);
void app_info_show_remote(const char *folder, const FolderRecord *record);
/* Refill open Info windows whose path is on this volume letter. */
void app_info_refresh_volume(int letter);
/* Folder strips, the desktop caption, and open Info windows on this path's volume. */
void app_refresh_volume_chrome(const char *logical);
/* Reload open parent listings after an attribute or comment change. */
void app_folder_entry_changed(const char *logical);
/* The open folder window for this path updates the lock beside its item count. */
void app_folder_sync_lock(const char *logical);
/* 1 when this folder or drive cannot be written. */
int app_path_is_locked(const char *logical);
/* A child entry and the desktop icons follow this Read only change. */
void app_folder_note_readonly(const char *logical, int on);
void app_select_all(void);
void app_clear_sel(void);
void app_deselect_folders(void);
void app_deselect_desktop(void);
/* Repaint one folder icon or list row. */
void app_inval_folder_entry(FolderView *m, int idx);
void app_set_view(int view);
void app_set_sort(int sort);
void app_sync_menus(void);
void app_drag_update(int mx, int my);
void app_drag_drop(int mx, int my, int ctrl);
/* Folder icon-drag ghosts. 0 leaves one box centered on the pointer.
 * struct UiBox is the toolkit outline: a rectangle, or an icon bitmap. */
int app_drag_ghosts(int mx, int my, struct UiBox *out, int max);
/* Finish a folder click that waited for mouse-up. moved drops it. */
void app_folder_click_release(int moved);
void app_marquee_update(int mx, int my);
void app_marquee_end(int mx, int my);
int app_desk_hit(int mx, int my);
int app_view_checked(int cmd);
void app_about(void);
void app_about_tick(unsigned long now);
long app_about_wake(long until);
void app_licenses(void);
/* Search and Settings are apps/search/search.h,
 * and apps/settings/settings.h. */
/* File-player focus. Disc polling runs on the CDPLAYER.APP scheduler.
 * A dialog and the main loop still call these so a file keeps its focus. */
void app_screensaver_frame(int style, int transition, int exposed);
/* 1 on success. 0 if the mode failed, -1 if the backbuffer failed.
 * On failure the previous mode is restored. */
int app_set_video(int width, int height, int bpp);
int app_open_document(const char *logical);
/* Folders, programs, archives, bundles, and CD tracks included.
 * attr carries FS_ATTR_DIR and FS_ATTR_TRACK when the path alone is not enough. */
int finder_open_item(const char *logical, unsigned attr);
/* Open one file in a chosen app. remember writes the extension default
 * only after a successful open. This does not prompt. */
int finder_open_app(const char *logical, const char *app_id, int remember);
/* Explicit open with the listing's size available for remote transfer progress. */
int finder_open_app_sized(const char *logical, const char *app_id, unsigned long size,
                          int remember);

#endif
