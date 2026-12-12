#include <string.h>
#include "apps/mixer/mixer.h"
#include "apps/sound/audioset.h"
#include "apps/sound/volume.h"
#include "host/app_module.h"
#include "platform/plat.h"
#include "shell/prefs.h"
#include "ui/finderui.h"

static int g_dirty;
static int g_save_alerted;

static int
level_get(const FinderPrefs *p, int row)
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
mute_get(const FinderPrefs *p, int row)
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

static void
level_put(FinderPrefs *p, int row, int level)
{
    switch (row) {
    case 0:
        p->volmaster = level;
        break;
    case 1:
        p->volpcm = level;
        break;
    case 2:
        p->volmidi = level;
        break;
    default:
        p->volcd = level;
        break;
    }
}

static void
mute_put(FinderPrefs *p, int row, int mute)
{
    switch (row) {
    case 0:
        p->mutemaster = mute;
        break;
    case 1:
        p->mutepcm = mute;
        break;
    case 2:
        p->mutemidi = mute;
        break;
    default:
        p->mutecd = mute;
        break;
    }
}

void
mixer_apply_startup(void)
{
    FinderPrefs p;
    int i, failed;

    prefs_get(&p);
    failed = 0;
    for (i = 0; i < 4; i++) {
        if (plat_mixer_set(i, level_get(&p, i), mute_get(&p, i)) < 0) {
            failed = 1;
        }
    }
    plat_log("mixer startup: Master=%d/%d PCM=%d/%d MIDI=%d/%d CD=%d/%d (level/mute)%s",
             p.volmaster, p.mutemaster, p.volpcm, p.mutepcm, p.volmidi, p.mutemidi,
             p.volcd, p.mutecd, failed ? " port write failed" : "");
}

int
mixer_is_front(void)
{
    return app_module_front_is("MIXER.APP");
}

int
mixer_levels_get(int row, int *level, int *mute)
{
    FinderPrefs p;

    if (row < 0 || row > 3 || level == NULL || mute == NULL) return -1;
    prefs_get(&p);
    *level = level_get(&p, row);
    *mute = mute_get(&p, row) ? 1 : 0;
    return 0;
}

int
mixer_levels_set(int row, int level, int mute)
{
    FinderPrefs p;
    int changed;

    if (row < 0 || row > 3) return -1;
    prefs_get(&p);
    level = snd_volume_clamp(level);
    mute = mute ? 1 : 0;
    changed = level != level_get(&p, row) || mute != (mute_get(&p, row) ? 1 : 0);
    level_put(&p, row, level);
    mute_put(&p, row, mute);
    prefs_set(&p);
    if (changed) {
        g_dirty = 1;
    }
    if (plat_mixer_set(row, level, mute) < 0) return -1;
    return 0;
}

int
mixer_levels_commit(const char *when)
{
    int failed;

    failed = audio_levels_commit() != 0;
    plat_log("mixer %s: save AUDIO.INI=%d", when != NULL ? when : "close",
             failed ? -1 : 0);
    if (failed && !g_save_alerted) {
        g_save_alerted = 1;
        ui_error("Cannot save sound levels.");
    }
    if (!failed) {
        g_save_alerted = 0;
        g_dirty = 0;
    }
    return failed ? -1 : 0;
}

void
mixer_alert_reset(void)
{
    g_save_alerted = 0;
}

void
mixer_save_on_quit(void)
{
    if (!g_dirty) return;
    mixer_levels_commit("quit");
}

void
mixer_shutdown(void)
{
    mixer_save_on_quit();
}
