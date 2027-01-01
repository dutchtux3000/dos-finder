#ifndef FINDER_FILEUI_H
#define FINDER_FILEUI_H

#include "ui/finderui.h"

void fileui_field_name_set(char *text, UiTextField *f, const char *name, int select_all,
                           const char *dir);
void fileui_field_short_set(char *text, UiTextField *f, const char *name,
                            int select_all);
void fileui_field_volume_set(char *text, UiTextField *f, const char *name,
                             int select_all);
/* FTP component: no slash, backslash, or control byte; not "." or "..". */
int fileui_remote_name_ok(const char *name);
void fileui_field_remote_set(char *text, UiTextField *f, const char *name,
                             int select_all);
int fileui_prompt_remote_name(const char *msg, const char *ok, const char *def,
                              char *out, int n);
int fileui_prompt_name(const char *msg, const char *ok, const char *def, char *out,
                       int n, const char *dir);
int fileui_prompt_volume(const char *def, char *out, int n);

void fileui_picker_prepare(int mode);
int fileui_picker_mode(void);
void fileui_picker_hidden_handler(int (*show_hidden)(void));
void fileui_picker_media_handler(void (*handler)(int volume));
int fileui_pick_file_checked(char *out, int n, const char *action,
                             int (*keep_open)(void *), void *ctx);
int fileui_pick_file(char *out, int n);
int fileui_pick_save(char *out, int n, const char *defname);
int fileui_pick_save_at(const char *start, char *out, int n, const char *defname);
/* Compress to. A normal window. ... opens the save dialog. Password may
 * be empty. fn runs when Compress is chosen. Cancel and the close box
 * do not call fn. 1 means the window is open. 0 means it could not open.
 * A window that is already open is raised and keeps its path. */
typedef void (*FileuiCompressFn)(void *ctx, const char *path, const char *pass);
int fileui_compress_is_open(void);
int fileui_compress_show(const char *defpath, FileuiCompressFn fn, void *ctx);
int fileui_pick_folder(char *out, int n);
int fileui_pick_folder_at(const char *start, char *out, int n);
void fileui_draw_picker(void);
int fileui_picker_hits(int x, int y, int w, int h);
int fileui_picker_ibeam(int x, int y);
void fileui_picker_wheel(int mx, int my, int dy);
void fileui_progress_begin(const char *title, unsigned long total);
void fileui_progress_discover(const char *title, const char *path, unsigned long nfiles,
                              unsigned long ndirs);
void fileui_progress_update(const char *src, const char *dest, unsigned long done,
                            unsigned long total, unsigned long n_done,
                            unsigned long n_total);
/* path is the entry's logical path. NULL uses the ordinary icon for directories.
 * A directory uses icon_apps only when path is the APPS folder beside Finder,
 * and icon_app for .APP directories directly inside that folder. */
const UiIcon *icon_for_name(int is_dir, const char *name, const char *path);
/* Optional association lookup. NULL keeps the built-in icon chain. */
void fileui_set_assoc_icon(int (*fn)(const char *name, char *icon, int n));
#endif
