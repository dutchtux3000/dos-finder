#ifndef FINDER_APP_CONNECTIONS_H
#define FINDER_APP_CONNECTIONS_H

#include <stdint.h>
#include "shell/folder_state.h"
#include "net/ftp.h"

struct UiWindow;

void app_connections_init(void);
void app_connections_close(void);
void app_connections_show(void);
/* Held list-scrollbar arrows. The main loop calls both. */
long app_connections_wake(long until);
void app_connections_tick(void);
int app_connections_active_count(void);
const ConnectionProfile *app_connection_at(int index);
FtpSession *app_connection_session(unsigned long id);
int app_connection_list(const char *logical, FolderListing *listing);
int app_connection_open(unsigned long id, int raise_existing);
unsigned long app_connection_eject_target(void);
void app_connection_eject(unsigned long id);
/* Prepare a temporary download. The caller owns the returned document. */
int app_connection_document(const char *location, const char *folder,
                            const FolderRecord *record, int readonly, uint32_t *out);
int app_connection_document_path(const char *location, unsigned long size,
                                 uint32_t *out);
void app_connection_open_entry(FolderView *view, int index);
/* Returns 1 if this is a direct FTP picture and the step was handled. */
int app_connection_picture_step(struct UiWindow *window, const char *path, int dir);
int app_connection_copy_path(const char *path);
void app_connection_files_update(void);
void app_connection_files_close(void);
void app_connection_download(FolderView *view, const char *dest);
void app_connection_upload(const char *dest, char *const *sources, int count);
/* Completed cut entries are set to NULL so a retry only moves remaining items. */
void app_connection_paste(const char *source, char **items, int count, const char *dest,
                          int cut);
void app_connection_refresh_folder(const char *path);
int app_connection_command(int command);
int app_connection_front(void);
int app_connection_menu_enabled(int command, int enabled);

#endif
