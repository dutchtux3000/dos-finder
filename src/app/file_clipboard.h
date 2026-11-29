#ifndef FINDER_APP_FILE_CLIPBOARD_H
#define FINDER_APP_FILE_CLIPBOARD_H

/* Menu availability only. Paths and cut/copy state stay private. */
int app_file_can_paste(void);
int app_file_clipboard_copy_count(void);
int app_file_clipboard_copy_paths(char **paths, int max);

#endif
