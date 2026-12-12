#include <string.h>
#include "apps/sound/soundset.h"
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
sound_soundbg_reset(void)
{
    drop_store();
    prefs_set_soundbg_legacy(1);
}

static int
read_key(const char *key, char *buf, int n, int *found)
{
    int result;

    result = app_storage_get(&g_store, "SOUND.APP", key, buf, (uint32_t)n);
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
store_soundbg(int soundbg)
{
    char value[2];

    value[0] = soundbg ? '1' : '0';
    value[1] = '\0';
    if (app_storage_set(&g_store, "SOUND.APP", "soundbg", value) != 0
        || app_storage_set(&g_store, "SOUND.APP", "migrated", "1") != 0
        || app_storage_commit(&g_store, "SOUND.APP") != 0) {
        drop_store();
        return -1;
    }
    return 0;
}

static void
apply_soundbg(int soundbg)
{
    FinderPrefs pref;

    prefs_get(&pref);
    pref.soundbg = soundbg ? 1 : 0;
    prefs_set(&pref);
    prefs_set_soundbg_legacy(0);
}

static int
strip_legacy(void)
{
    if (!prefs_soundbg_in_file()) {
        return 0;
    }
    return prefs_save();
}

int
sound_migrate_soundbg(void)
{
    FinderPrefs pref;
    char migrated[8], value_text[8];
    int found_m, found_v, value, error;
    unsigned long started;

    started = plat_msec();
    found_m = 0;
    found_v = 0;
    error = 0;
    prefs_get(&pref);
    if (read_key("migrated", migrated, (int)sizeof(migrated), &found_m) != 0) {
        error = -1;
    } else if (flag_on(migrated, found_m)) {
        if (read_key("soundbg", value_text, (int)sizeof(value_text), &found_v) != 0) {
            error = -1;
        } else {
            /* The marker is committed. A later Finder default cannot
             * import the old key over the player's own value. */
            apply_soundbg(flag_on(value_text, found_v));
            if (strip_legacy() != 0) {
                error = -1;
            }
        }
    } else {
        if (read_key("soundbg", value_text, (int)sizeof(value_text), &found_v) != 0) {
            error = -1;
        } else {
            /* A value already in the player store wins. Otherwise import. */
            value = found_v ? flag_on(value_text, 1) : (pref.soundbg ? 1 : 0);
            if (store_soundbg(value) != 0) {
                error = -1;
            } else {
                apply_soundbg(value);
                if (strip_legacy() != 0) {
                    error = -1;
                }
            }
        }
    }
    plat_log_step(started, "sound background migrate: error %d (%s)",
                  error == 0 ? 0 : 1, error == 0 ? "ok" : "failed");
    return error;
}

int
sound_soundbg_commit(int soundbg)
{
    if (store_soundbg(soundbg ? 1 : 0) != 0) {
        return -1;
    }
    apply_soundbg(soundbg);
    if (strip_legacy() != 0) {
        return -1;
    }
    return 0;
}
