#ifndef FINDER_APP_MODULE_H
#define FINDER_APP_MODULE_H

#include <stdint.h>
#include "finder_app.h"
#include "platform/plat_memory.h"
#include "ui/finderui.h"
#include "shell/prefs.h"

#define APP_CATALOG_MAX 96

typedef struct {
    char id[APP_ID_N];
    char name[64];
    int show_label;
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
void app_menu_build(void);
int app_menu_shortcut(int key);
int app_menu_action(int cmd);
PlatMemOwner app_module_alloc_owner(void);
PlatMemOwner app_module_new_owner(void);
void app_module_bind_resident(int slot, PlatMemOwner owner, const char *name);
void app_module_window_destroyed(int slot);
void app_module_tick(uint32_t context, unsigned long now);
long app_module_wake(uint32_t context, long until);
void app_module_collect(void);
struct MemAppUsage;
int app_module_memory(struct MemAppUsage *out, int max);
/* Ask SDK windows for permission before committing to an orderly shutdown. */
int app_module_confirm_shutdown(void);
void app_module_shutdown(void);
/* 0 when this app is already on the stack, 1 when an existing instance
 * was entered, 2 when a new instance was initialized. -1 on failure.
 * leave clears the call only for 1 and 2. */
int app_module_enter_linked(const char *id, const char *name);
void app_module_leave_linked(int entered);
int app_module_bind_window(int slot);
/* Dialog owner for a resident window bound with bind_window. 0 is none. */
DfAppWindow app_module_foreign_window(int slot);
int app_module_schedule_id(const char *id, uint32_t token, uint32_t delay,
                           uint32_t contexts);
void app_module_cancel_id(const char *id, uint32_t token);
/* kind 0 stores the record and sends no event. */
void app_module_display(const DfAppDisplayInfo *info, uint32_t kind, int outcome);
int app_module_front_is(const char *id);

#endif
