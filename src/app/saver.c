#include "app/saver.h"

void
saver_init(FinderSaver *s, unsigned long now)
{
    s->activity = now;
    s->active = 0;
}

long
saver_remaining(const FinderSaver *s, const FinderPrefs *p, unsigned long now)
{
    unsigned long elapsed, timeout;

    if (!p->saver || s->active) return -1;
    timeout = (unsigned long)p->savermin * 60000UL;
    elapsed = now - s->activity;
    return elapsed >= timeout ? 0 : (long)(timeout - elapsed);
}

int
saver_step(FinderSaver *s, const FinderPrefs *p, unsigned long now,
           int input, int busy)
{
    if (input || busy || !p->saver) {
        s->activity = now;
        if (s->active) {
            s->active = 0;
            return -1;
        }
    } else if (!s->active && saver_remaining(s, p, now) == 0) {
        s->active = 1;
        return 1;
    }
    return 0;
}
