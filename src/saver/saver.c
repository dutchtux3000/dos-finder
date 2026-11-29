#include "saver/saver.h"

#define SAVER_ICON_MS 2000UL

void
saver_init(FinderSaver *s, unsigned long now)
{
    s->activity = now;
    s->frame = now;
    s->active = 0;
}

long
saver_remaining(const FinderSaver *s, const FinderPrefs *p, unsigned long now)
{
    unsigned long elapsed, timeout;

    if (!p->saver) return -1;
    if (s->active) {
        if (p->saverstyle != PREFS_SAVER_ICONS) return -1;
        timeout = SAVER_ICON_MS;
        elapsed = now - s->frame;
    } else {
        timeout = (unsigned long)p->savermin * 60000UL;
        elapsed = now - s->activity;
    }
    return elapsed >= timeout ? 0 : (long)(timeout - elapsed);
}

long
saver_wake_ms(const FinderSaver *s, const FinderPrefs *p,
              unsigned long now, long until)
{
    long remaining;

    remaining = saver_remaining(s, p, now);
    if (remaining >= 0 && (long)((unsigned long)until - now) > remaining) {
        return (long)(now + (unsigned long)remaining);
    }
    return until;
}

int
saver_step(FinderSaver *s, const FinderPrefs *p, unsigned long now,
           int input, int busy)
{
    if (input || busy || !p->saver) {
        s->activity = now;
        if (s->active) {
            s->active = 0;
            return SAVER_WAKE;
        }
    } else if (saver_remaining(s, p, now) == 0) {
        s->frame = now;
        if (s->active) return SAVER_NEXT_ICON;
        s->active = 1;
        return SAVER_START;
    }
    return SAVER_UNCHANGED;
}
