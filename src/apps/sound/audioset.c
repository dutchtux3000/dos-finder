#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "apps/sound/audioset.h"
#include "host/app_storage.h"
#include "platform/plat.h"
#include "shell/prefs.h"

static const char *const g_vol_key[4] = {"volmaster", "volpcm", "volmidi", "volcd"};
static const char *const g_mute_key[4] = {"mutemaster", "mutepcm", "mutemidi",
                                          "mutecd"};

static AppStorage g_store;

static void
drop_store(void)
{
    app_storage_dispose(&g_store);
    memset(&g_store, 0, sizeof(g_store));
}

void
audio_levels_reset(void)
{
    drop_store();
    prefs_set_levels_legacy(1);
}

static int
read_key(const char *key, char *buf, int n, int *found)
{
    int result;

    result = app_flat_get(&g_store, "AUDIO.INI", key, buf, (uint32_t)n);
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
parse_span(const char *text, int max, int *out)
{
    char *end;
    long value;

    if (text == NULL || text[0] == '\0') {
        return -1;
    }
    value = strtol(text, &end, 10);
    if (end == text || *end != '\0') {
        return -1;
    }
    if (value < 0) {
        value = 0;
    }
    if (value > (long)max) {
        value = (long)max;
    }
    *out = (int)value;
    return 0;
}

static int
vol_of(const FinderPrefs *p, int row)
{
    switch (row) {
    case 0:
        return p->volmaster;
    case 1:
        return p->volpcm;
    case 2:
        return p->volmidi;
    default:
        return p->volcd;
    }
}

static int
mute_of(const FinderPrefs *p, int row)
{
    switch (row) {
    case 0:
        return p->mutemaster;
    case 1:
        return p->mutepcm;
    case 2:
        return p->mutemidi;
    default:
        return p->mutecd;
    }
}

static int
put_num(const char *key, int value)
{
    char text[16];

    snprintf(text, sizeof(text), "%d", value);
    return app_flat_set(&g_store, "AUDIO.INI", key, text);
}

static int
store_levels(const int *vol, const int *mute)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (put_num(g_vol_key[i], vol[i]) != 0
            || put_num(g_mute_key[i], mute[i] ? 1 : 0) != 0) {
            drop_store();
            return -1;
        }
    }
    if (app_flat_set(&g_store, "AUDIO.INI", "migrated", "1") != 0
        || app_flat_commit(&g_store, "AUDIO.INI") != 0) {
        drop_store();
        return -1;
    }
    return 0;
}

static void
apply_levels(const int *vol, const int *mute)
{
    FinderPrefs pref;

    prefs_get(&pref);
    pref.volmaster = vol[0];
    pref.volpcm = vol[1];
    pref.volmidi = vol[2];
    pref.volcd = vol[3];
    pref.mutemaster = mute[0] ? 1 : 0;
    pref.mutepcm = mute[1] ? 1 : 0;
    pref.mutemidi = mute[2] ? 1 : 0;
    pref.mutecd = mute[3] ? 1 : 0;
    prefs_set(&pref);
    prefs_set_levels_legacy(0);
}

static int
strip_legacy(void)
{
    if (!prefs_levels_in_file()) {
        return 0;
    }
    return prefs_save();
}

static int
read_row(int row, int *vol, int *mute, int import, const FinderPrefs *pref)
{
    char text[16];
    int found;

    found = 0;
    if (read_key(g_vol_key[row], text, (int)sizeof(text), &found) != 0) {
        return -1;
    }
    if (!found) {
        *vol = import ? vol_of(pref, row) : 31;
    } else if (parse_span(text, 31, vol) != 0) {
        return -1;
    }
    found = 0;
    if (read_key(g_mute_key[row], text, (int)sizeof(text), &found) != 0) {
        return -1;
    }
    if (!found) {
        *mute = import ? (mute_of(pref, row) ? 1 : 0) : 0;
    } else if (parse_span(text, 1, mute) != 0) {
        return -1;
    }
    return 0;
}

static int
read_rows(int *vol, int *mute, int import, const FinderPrefs *pref)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (read_row(i, &vol[i], &mute[i], import, pref) != 0) {
            return -1;
        }
    }
    return 0;
}

int
audio_levels_migrate(void)
{
    FinderPrefs pref;
    char migrated[8];
    int vol[4], mute[4];
    int found_m, error;
    unsigned long started;

    started = plat_msec();
    found_m = 0;
    error = 0;
    prefs_get(&pref);
    prefs_sanitize(&pref);
    if (read_key("migrated", migrated, (int)sizeof(migrated), &found_m) != 0) {
        error = -1;
    } else if (flag_on(migrated, found_m)) {
        /* The marker is committed. A later Finder default cannot
         * import the old keys over the saved levels. */
        if (read_rows(vol, mute, 0, &pref) != 0) {
            error = -1;
        } else {
            apply_levels(vol, mute);
            if (strip_legacy() != 0) {
                error = -1;
            }
        }
    } else if (read_rows(vol, mute, 1, &pref) != 0) {
        error = -1;
    } else if (store_levels(vol, mute) != 0) {
        error = -1;
    } else {
        apply_levels(vol, mute);
        if (strip_legacy() != 0) {
            error = -1;
        }
    }
    plat_log_step(started, "audio levels migrate: error %d (%s)", error == 0 ? 0 : 1,
                  error == 0 ? "ok" : "failed");
    return error;
}

int
audio_levels_commit(void)
{
    FinderPrefs pref;
    int vol[4], mute[4], i;

    prefs_get(&pref);
    prefs_sanitize(&pref);
    for (i = 0; i < 4; i++) {
        vol[i] = vol_of(&pref, i);
        mute[i] = mute_of(&pref, i) ? 1 : 0;
    }
    if (store_levels(vol, mute) != 0) {
        return -1;
    }
    apply_levels(vol, mute);
    if (strip_legacy() != 0) {
        return -1;
    }
    return 0;
}
