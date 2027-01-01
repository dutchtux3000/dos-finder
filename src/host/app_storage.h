#ifndef FINDER_APP_STORAGE_H
#define FINDER_APP_STORAGE_H

#include <stdint.h>
#include <stdio.h>
#include "host/app_module.h"

typedef struct AppSetting AppSetting;
typedef struct {
    AppSetting *settings;
    FILE *resources[8];
    int loaded;
} AppStorage;

/* Resolve and create the bundle AppData directory. */
int app_storage_directory(const char *id, char *out, uint32_t size);
int app_storage_get(AppStorage *, const char *, const char *, char *, uint32_t);
int app_storage_set(AppStorage *, const char *, const char *, const char *);
int app_storage_commit(AppStorage *, const char *);
/* Host file APPDATA/AUDIO.INI. The name must be AUDIO.INI. */
int app_flat_get(AppStorage *, const char *, const char *, char *, uint32_t);
int app_flat_set(AppStorage *, const char *, const char *, const char *);
int app_flat_commit(AppStorage *, const char *);
FILE *app_resource_open(const char *, const char *);
void app_storage_dispose(AppStorage *);

#endif
