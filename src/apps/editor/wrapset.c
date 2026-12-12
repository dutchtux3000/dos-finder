#include <string.h>
#include "apps/editor/wrapset.h"
#include "host/app_storage.h"
#include "platform/plat.h"
#include "shell/prefs.h"

static AppStorage g_store;

static void
drop_store(void)
{
    app_storage_dispose(&g_store);
    memset(&g_store, 0, sizeof(g_store));
}

void
editor_wrap_reset(void)
{
    drop_store();
    prefs_set_wrap_legacy(1);
}

static int
read_key(const char *key, char *buf, int n, int *found)
{
    int result;

    result = app_storage_get(&g_store, "EDITOR.APP", key, buf, (uint32_t)n);
    if (result < 0) {
        return -1;
    }
    if (found != NULL) {
        *found = result == 1;
    }
    return 0;
}

static int
flag_on(const char *buf, int found)
{
    return found && buf[0] == '1' && buf[1] == '\0';
}

static int
store_wrap(int wrap)
{
    char value[2];

    value[0] = wrap ? '1' : '0';
    value[1] = '\0';
    if (app_storage_set(&g_store, "EDITOR.APP", "wrap", value) != 0
        || app_storage_set(&g_store, "EDITOR.APP", "migrated", "1") != 0
        || app_storage_commit(&g_store, "EDITOR.APP") != 0) {
        drop_store();
        return -1;
    }
    return 0;
}

static void
apply_wrap(int wrap)
{
    FinderPrefs pref;

    prefs_get(&pref);
    pref.wrap = wrap ? 1 : 0;
    prefs_set(&pref);
    prefs_set_wrap_legacy(0);
}

static int
strip_legacy(void)
{
    if (!prefs_wrap_in_file()) {
        return 0;
    }
    return prefs_save();
}

int
editor_migrate_wrap(void)
{
    FinderPrefs pref;
    char migrated[8], wrapv[8];
    int found_m, found_w, value, error;
    unsigned long started;

    started = plat_msec();
    found_m = 0;
    found_w = 0;
    error = 0;
    prefs_get(&pref);
    if (read_key("migrated", migrated, (int)sizeof(migrated), &found_m) != 0) {
        error = -1;
    } else if (flag_on(migrated, found_m)) {
        if (read_key("wrap", wrapv, (int)sizeof(wrapv), &found_w) != 0) {
            error = -1;
        } else {
            /* The marker is committed. A later Finder default cannot
             * import the old key over the editor's own value. */
            apply_wrap(flag_on(wrapv, found_w));
            if (strip_legacy() != 0) {
                error = -1;
            }
        }
    } else {
        if (read_key("wrap", wrapv, (int)sizeof(wrapv), &found_w) != 0) {
            error = -1;
        } else {
            /* A value already in the editor store wins. Otherwise import. */
            value = found_w ? flag_on(wrapv, 1) : (pref.wrap ? 1 : 0);
            if (store_wrap(value) != 0) {
                error = -1;
            } else {
                apply_wrap(value);
                if (strip_legacy() != 0) {
                    error = -1;
                }
            }
        }
    }
    plat_log_step(started, "editor wrap migrate: error %d (%s)", error == 0 ? 0 : 1,
                  error == 0 ? "ok" : "failed");
    return error;
}

int
editor_wrap_commit(int wrap)
{
    if (store_wrap(wrap ? 1 : 0) != 0) {
        return -1;
    }
    apply_wrap(wrap);
    if (strip_legacy() != 0) {
        return -1;
    }
    return 0;
}
