#include <string.h>

#include "apps/kyushiki/wrp_proto.h"

int
wrp_plan_view(int held, int busy, int size_changed, int scroll_changed)
{
    if (busy || (size_changed == 0 && scroll_changed == 0)) {
        return WRP_VIEW_IDLE;
    }
    if (held) {
        return WRP_VIEW_PARK;
    }
    if (size_changed) {
        return WRP_VIEW_RECAPTURE;
    }
    return WRP_VIEW_SLICE;
}

unsigned
wrp_view_delay(int action)
{
    /* Longer than the default 250 ms key delay and the scrollbar arrow's
     * first repeat, so a hold does not fetch early. A parked drag waits
     * only for the pointer. */
    if (action == WRP_VIEW_PARK) {
        return 100u;
    }
    return 400u;
}

void
wrp_keys_echo(char *line, int cap, const char *sent, int mask)
{
    int n, i;
    unsigned char ch;

    if (line == NULL || cap < 2 || sent == NULL) {
        return;
    }
    line[cap - 1] = '\0';
    n = (int)strlen(line);
    if (n > cap - 1) {
        n = cap - 1;
    }
    for (i = 0; sent[i] != '\0'; i++) {
        ch = (unsigned char)sent[i];
        if (ch == 8) {
            if (n > 0) {
                n--;
                line[n] = '\0';
            }
            continue;
        }
        if (ch < 32 || ch > 126) {
            continue;
        }
        if (n >= cap - 1) {
            memmove(line, line + 1, (size_t)(n - 1));
            n--;
            line[n] = '\0';
        }
        line[n++] = mask ? '*' : (char)ch;
        line[n] = '\0';
    }
}

void
wrp_keys_push(char *pending, int cap, const char *text)
{
    int i, n;
    unsigned char ch;

    if (pending == NULL || cap < 2 || text == NULL) {
        return;
    }
    pending[cap - 1] = '\0';
    n = (int)strlen(pending);
    if (n > cap - 1) {
        n = cap - 1;
    }
    for (i = 0; text[i] != '\0'; i++) {
        ch = (unsigned char)text[i];
        if (ch == 8) {
            if (n > 0 && (unsigned char)pending[n - 1] >= 32) {
                n--;
                pending[n] = '\0';
            } else if (n < cap - 1) {
                pending[n++] = '\x08';
                pending[n] = '\0';
            }
            continue;
        }
        if (ch < 32 || ch > 126) {
            continue;
        }
        if (n >= cap - 1) {
            memmove(pending, pending + 1, (size_t)(n - 1));
            n--;
            pending[n] = '\0';
        }
        pending[n++] = (char)ch;
        pending[n] = '\0';
    }
}

void
wrp_keys_status(const char *typed, int max_chars, char *out, int n)
{
    static const char prefix[] = "Keyboard: ";
    int typed_n, keep;

    if (out == NULL || n < 1) {
        return;
    }
    out[0] = '\0';
    if (typed == NULL || typed[0] == '\0' || n < 12 || max_chars < 11) {
        return;
    }
    typed_n = (int)strlen(typed);
    if (typed_n <= max_chars - 10) {
        if (n < 10 + typed_n + 1) {
            return;
        }
        memcpy(out, prefix, 10);
        memcpy(out + 10, typed, (size_t)typed_n + 1);
        return;
    }
    keep = max_chars - 13;
    if (keep < 1 || n < 10 + 3 + keep + 1) {
        return;
    }
    if (keep > typed_n) {
        keep = typed_n;
    }
    memcpy(out, prefix, 10);
    memcpy(out + 10, "...", 3);
    memcpy(out + 13, typed + typed_n - keep, (size_t)keep + 1);
}
