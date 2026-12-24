#ifndef FINDER_APP_MODULE_H
#define FINDER_APP_MODULE_H

#include <stdint.h>
#include "finder_app.h"
#include "platform/plat_memory.h"
#include "ui/finderui.h"
#include "shell/prefs.h"

#define APP_CATALOG_MAX 96
#define APP_NATIVE_ABI 1

typedef struct {
    char id[APP_ID_N];
    char name[64];
    int show_label;
    int native_abi;
} FinderAppEntry;

int app_catalog_root(char *root, int capacity);
int app_catalog_entry(const char *id, FinderAppEntry *out);
int app_catalog_read(FinderAppEntry *entries, int capacity);
int app_catalog_id_valid(const char *id);
int app_catalog_cached(const char *id, char *name, int name_n);
void app_catalog_ensure(void);
int app_bundle_path(const char *path);
void app_launch_id(const char *id);
int app_launch_file(const char *path);
int app_open_bundle(const char *id);
int app_open_bundle_document(const char *id, uint32_t document);
void app_open_catalog(void);
void app_menu_init(void);
void app_catalog_changed(const char *logical);
void app_menu_prepare(int menu_index);
void app_menu_append(UiMenu *menu);
int app_menu_command(int cmd);
uint32_t app_menu_owner(void);
const char *app_menu_label(void);
void app_menu_begin(void);
void app_menu_build(void);
void app_menu_sync(void);
int app_menu_checked(int cmd);

/* Menu callbacks for bundles that bind their own Finder windows. The host
 * supplies DF, Window and Help. Build appends the menus between them.
 * Checked returns -1 for commands the app does not own. */
typedef struct {
    void (*build)(void);
    void (*sync)(void);
    int (*checked)(int cmd);
    int (*shortcut)(int key);
    int (*command)(int cmd);
} AppBoundMenus;
int app_module_set_bound_menus(const AppBoundMenus *menus);
/* Register before binding windows. Confirm may veto a user close or the
 * quit preflight. Dispose releases the model after window destruction
 * commits, while the app image and the window data are still available. */
int app_module_set_bound_close(int (*confirm)(UiWindow *), void (*dispose)(UiWindow *));
/* Bound-window providers can register work at the host's UI checkpoints. */
typedef struct {
    void (*prepare_frame)(void);
    void (*idle)(void);
    int (*inhibit_saver)(void);
} AppBoundHooks;
int app_module_set_bound_hooks(const AppBoundHooks *hooks);
#define APP_SESSION_STATE_N (DF_APP_SESSION_STATE_MAX + 1)

typedef struct {
    void (*moved)(UiWindow *, const char *, const char *);
    int (*capture)(const UiWindow *, char *, int, char *, int);
    int (*can_restore)(const char *, const char *);
    void (*restore)(UiWindow *, const char *);
} AppBoundDocuments;
int app_module_set_bound_documents(const AppBoundDocuments *documents);
/* In-tree window and media callbacks. These structs contain required function
 * pointers only. Register an immutable table before binding any windows. */
int app_module_set_native_interface(const char *name, const void *interface,
                                    size_t size);
const void *app_module_native_interface(const char *id, const char *name, size_t size);
void app_module_document_moved(const char *from, const char *to);
int app_module_capture_document(int slot, char *id, char *path, char *state);
int app_module_open_saved_document(const char *id, const char *path, const char *state);
void app_module_restore_document(int slot, const char *state);
int app_module_parse_session_state(const char *state, unsigned *values, int count);
void app_module_prepare_frame(void);
void app_module_idle(void);
int app_module_inhibits_saver(void);
int app_menu_shortcut(int key);
int app_menu_action(int cmd);
PlatMemOwner app_module_alloc_owner(void);
PlatMemOwner app_module_new_owner(void);
void app_module_bind_resident(int slot, PlatMemOwner owner, const char *name);
void app_module_window_destroyed(int slot);
void app_module_tick(uint32_t context, unsigned long now);
long app_module_wake(uint32_t context, long until);
void app_module_collect(void);
struct SndClip;
long app_module_audio_position_ms(DfAppHandle app);
int app_module_open_opl(DfAppHandle app, const struct SndClip *clip);
int app_module_owns_opl(const struct SndClip *clip);
struct MemAppUsage;
unsigned long app_module_owned_bytes(const char *id);
int app_module_memory(struct MemAppUsage *out, int max);
/* Ask hosted windows for permission before committing to an orderly shutdown. */
int app_module_confirm_shutdown(void);
void app_module_shutdown(void);
/* 0 when this app is already on the stack, 1 when an existing instance
 * was entered, 2 when a new instance was initialized. -1 on failure.
 * leave clears the call only for 1 and 2. */
int app_module_enter_linked(const char *id, const char *name);
void app_module_leave_linked(int entered);
int app_module_bind_window(int slot);
/* Session-local identity for an owned window. 0 is none. */
DfAppWindow app_module_window_id(int slot);
int app_module_schedule_id(const char *id, uint32_t token, uint32_t delay,
                           uint32_t contexts);
void app_module_cancel_id(const char *id, uint32_t token);
/* kind 0 stores the record and sends no event. */
void app_module_display(const DfAppDisplayInfo *info, uint32_t kind, int outcome);
int app_module_front_is(const char *id);
int app_module_loaded(const char *id);

#endif
