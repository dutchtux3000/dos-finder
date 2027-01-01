#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "apps/kyushiki/kyu_common.h"
#include "apps/kyushiki/prp_session.h"
#include "platform/plat_memory.h"
#include "shell/types.h"

enum {
    GOT_TITLE = 1,
    GOT_HISTORY = 2,
    GOT_SIZE = 4,
    GOT_MAP = 8,
    GOT_FOCUS = 16,
    GOT_SELECTION = 32
};

static void
prp_release_input(PrpSession *s)
{
    plat_block_free(s->input);
    s->input = NULL;
    s->capacity = s->used = 0;
    s->partial = FINDER_FALSE;
}

static int
prp_dialog_index(const PrpSession *s, int page)
{
    int i;

    for (i = 0; i < s->dialog_count; i++) {
        if (s->dialogs[i].page == page) return i;
    }
    return -1;
}

static void
prp_remove_dialog(PrpSession *s, int index)
{
    PrpDialog *d;

    if (index < 0) return;
    d = &s->dialogs[index];
    plat_block_free(d->origin);
    plat_block_free(d->value);
    s->dialog_count--;
    memmove(d, d + 1, (s->dialog_count - index) * sizeof(*d));
    s->dialogs[s->dialog_count] = (PrpDialog){0};
}

static void
prp_clear_dialogs(PrpSession *s)
{
    while (s->dialog_count) {
        prp_remove_dialog(s, s->dialog_count - 1);
    }
}

static int
prp_needs_default(const PrpDialog *d)
{
    return d->type == PRP_PROMPT && !d->value;
}

const PrpDialog *
prp_dialog(const PrpSession *s)
{
    if (!s->dialog_count || prp_needs_default(s->dialogs)) return NULL;
    return s->dialogs;
}

void
prp_dispose(PrpSession *s)
{
    prp_clear_dialogs(s);
    prp_release_input(s);
    plat_block_free(s->batch);
    memset(s, 0, sizeof(*s));
}

void
prp_fail(PrpSession *s, const char *reason)
{
    char error[sizeof(s->error)];

    if (s->binary.kind && s->binary.kind != PRP_TEXT && s->trace_image) {
        s->trace_image(&s->binary.image, s->used, FINDER_TRUE);
    }
    kyu_copy_text(error, sizeof(error), reason);
    prp_dispose(s);
    s->state = PRP_LOST;
    kyu_copy_text(s->error, sizeof(s->error), error);
}

static void
prp_lost(PrpSession *s, const char *reason)
{
    PrpResume saved = {0};
    int i;

    if ((s->state == PRP_ACTIVE || s->state == PRP_INITIALIZING)
        && (s->features & PRP_F_RESUME) && *s->resume.id && !s->resume.count) {
        strcpy(saved.id, s->resume.id);
        saved.count = s->page_count;
        for (i = 0; i < saved.count; i++) {
            PrpPage *p = i ? &s->others[i - 1] : &s->page;

            saved.pages[i].id = p->id;
            saved.pages[i].view = p->requested_view;
        }
    }
    prp_fail(s, reason);
    s->resume = saved;
}

void
prp_closed(PrpSession *s)
{
    if (s->state == PRP_CLOSING) {
        char reason[sizeof(s->error)];

        kyu_copy_text(reason, sizeof(reason), s->error);
        prp_dispose(s);
        kyu_copy_text(s->error, sizeof(s->error), reason);
    } else if (s->state != PRP_LOST && s->state != PRP_DISCONNECTED) {
        prp_lost(s, "Connection lost");
    }
}

static int
prp_queue(PrpSession *s, const char *line)
{
    size_t n = strlen(line);

    if (n > sizeof(s->output) - s->queued) return -1;
    memcpy(s->output + s->queued, line, n);
    s->queued += n;
    return 0;
}

const char *
prp_output(const PrpSession *s, size_t *length)
{
    const char *end = memchr(s->output, '\n', s->queued);

    *length = end ? (size_t)(end - s->output) + 1 - s->sent : 0;
    return end ? s->output + s->sent : NULL;
}

void
prp_sent(PrpSession *s, size_t count, uint32_t now)
{
    size_t remaining;

    prp_output(s, &remaining);
    if (!count || count > remaining) {
        prp_fail(s, "Invalid write length");
        return;
    }
    s->activity = now;
    s->sent += count;
    if (remaining != count) return;
    if (s->trace_sent) {
        s->trace_sent(s->output, s->sent);
    }
    if (s->state == PRP_OFFERING && s->sent == 6 && !memcmp(s->output, "READY\n", 6)) {
        s->handshake = PRP_SESSION;
    }
    s->queued -= s->sent;
    memmove(s->output, s->output + s->sent, s->queued);
    memset(s->output + s->queued, 0, s->sent);
    s->sent = 0;
}

void
prp_quit(PrpSession *s, uint32_t now)
{
    size_t remaining;

    memset(&s->resume, 0, sizeof(s->resume));
    if (s->state == PRP_CLOSING) return;
    if (s->state != PRP_ACTIVE && s->state != PRP_INITIALIZING) {
        prp_dispose(s);
        return;
    }
    /* A partially transmitted WebSocket message must finish before QUIT. */
    prp_output(s, &remaining);
    s->queued = s->sent ? s->sent + remaining : 0;
    memset(s->output + s->queued, 0, sizeof(s->output) - s->queued);
    prp_clear_dialogs(s);
    prp_release_input(s);
    s->state = PRP_CLOSING;
    s->since = now;
    if (prp_queue(s, "QUIT\n")) {
        prp_fail(s, "Cannot queue QUIT");
    }
}

static int
prp_image_options_valid(const PrpOffer *offer)
{
    return !(!prp_format_name(offer->preferred) || !(offer->formats & offer->preferred)
             || (offer->formats & ~(PRP_PNG | PRP_JPEG | PRP_GIF)) || offer->quality < 1
             || offer->quality > 100
             || (offer->colors && offer->colors != 2 && offer->colors != 16
                 && offer->colors != 216 && offer->colors != 256)
             || (offer->colors && (!offer->dither || !strchr("ndp", offer->dither))));
}

int
prp_begin(PrpSession *s, const PrpOffer *offer, const char *target, PrpSink sink,
          void *ctx, uint32_t now)
{
    PrpRequest nav = {.action = PRP_NAV, .text = target};
    char line[PRP_LINE_N];

    if (s->state != PRP_DISCONNECTED && s->state != PRP_LOST) return -1;
    prp_dispose(s);
    if (!sink || (offer->features & ~PRP_F_ALL)
        || ((offer->features & PRP_F_UPDATES) && (unsigned)offer->updates > 30)
        || ((offer->features & PRP_F_NEWPAGE) && !prp_popup_name(offer->popup))
        || !prp_view_valid(offer->view) || !prp_image_options_valid(offer)
        || (target && *target && prp_encode(&nav, INT_MAX, line))) {
        prp_fail(s, "Invalid PRP settings or target");
        return -1;
    }
    s->offer = *offer;
    s->applied_popup = offer->popup;
    s->closing_id = s->select_id = -1;
    s->page.requested_view = s->page.view = offer->view;
    s->page.id = s->page.focus = -1;
    s->sink = sink;
    s->ctx = ctx;
    kyu_copy_text(s->target, sizeof(s->target), target);
    s->state = PRP_CONNECTING;
    s->since = s->activity = now;
    return 0;
}

int
prp_resume(PrpSession *s, const PrpOffer *offer, const PrpResume *saved, PrpSink sink,
           void *ctx, uint32_t now)
{
    PrpResume copy = *saved;

    if (!(offer->features & PRP_F_RESUME) || !*copy.id || copy.count < 1
        || copy.count > PRP_PAGE_LIMIT || prp_begin(s, offer, NULL, sink, ctx, now))
        return -1;
    s->resume = copy;
    return 0;
}

int
prp_opened(PrpSession *s, uint32_t now)
{
    const PrpOffer *o = &s->offer;
    char line[PRP_LINE_N];
    int n;

    if (s->state != PRP_CONNECTING) return -1;
    s->state = PRP_OFFERING;
    s->since = s->activity = now;
    if (prp_hello(o->view, s->resume.count ? s->resume.id : NULL, line)
        || prp_queue(s, line) || prp_features(o->features, line)
        || prp_queue(s, line)) {
        return -1;
    }
    n = snprintf(
        line, sizeof(line), "FORMATS%s%s%s\nPREFER format %s\nPREFER quality %d\n",
        o->formats & PRP_PNG ? " png" : "", o->formats & PRP_JPEG ? " jpeg" : "",
        o->formats & PRP_GIF ? " gif" : "", prp_format_name(o->preferred), o->quality);
    if (n < 0 || (size_t)n >= sizeof(line) || prp_queue(s, line)) return -1;
    if (o->colors) {
        snprintf(line, sizeof(line), "PREFER colors %d\nPREFER dither %c\n", o->colors,
                 o->dither);
        if (prp_queue(s, line)) return -1;
    }
    if (o->features & PRP_F_UPDATES) {
        if (o->updates) {
            snprintf(line, sizeof(line), "PREFER updates %d\n", o->updates);
        } else {
            strcpy(line, "PREFER updates off\n");
        }
        if (prp_queue(s, line)) return -1;
    }
    if (o->features & PRP_F_NEWPAGE) {
        snprintf(line, sizeof(line), "PREFER newpage %s\n", prp_popup_name(o->popup));
        if (prp_queue(s, line)) return -1;
    }
    return prp_queue(s, "READY\n");
}

int
prp_dialog_reply(PrpSession *s, int page, int id, int ok, const char *value,
                 uint32_t now)
{
    const PrpDialog *d = prp_dialog(s);
    PrpPage *p = prp_find_page(s, page);
    char line[PRP_LINE_N];

    if (!d || !p || d->page != page || d->id != id || p->stopping
        || (s->state != PRP_ACTIVE && s->state != PRP_INITIALIZING)
        || (value && d->type != PRP_PROMPT)
        || prp_encode_dialog(page, id, ok, value, line) || prp_queue(s, line)) {
        return -1;
    }
    prp_remove_dialog(s, 0);
    p->waiting = FINDER_TRUE;
    p->since = now;
    return 0;
}

int
prp_auth_reply(PrpSession *s, int id, const char *user, const char *password,
               uint32_t now)
{
    PrpPage *p = prp_find_page(s, id);
    char value[PRP_LINE_N], line[PRP_LINE_N];
    PrpRequest reply = {.action = PRP_AUTH};
    int n, rc;
    size_t i;
    volatile char *secret;

    if (!p || !p->auth_pending || !(s->features & PRP_F_AUTH)
        || (s->state != PRP_ACTIVE && s->state != PRP_INITIALIZING)
        || (!user != !password))
        return -1;
    if (user) {
        if (strchr(user, ':') || strlen(user) + strlen(password) + 2 > sizeof(value))
            return -1;
        n = snprintf(value, sizeof(value), "%s:%s", user, password);
        if (n < 0 || (size_t)n >= sizeof(value)) return -1;
        reply.text = value;
    }
    rc = prp_encode(&reply, id, line) || prp_queue(s, line);
    secret = value;
    for (i = 0; i < sizeof(value); i++) {
        secret[i] = 0;
    }
    secret = line;
    for (i = 0; i < sizeof(line); i++) {
        secret[i] = 0;
    }
    if (rc) return -1;
    p->auth_pending = FINDER_FALSE;
    p->since = now;
    return 0;
}

int
prp_ready(const PrpSession *s)
{
    return s->state == PRP_ACTIVE && !s->batch && !s->listing && !s->creating
           && s->closing_id < 0 && s->select_id < 0 && !s->sample.format
           && s->page.complete && prp_dialog_index(s, s->page.id) < 0
           && !s->page.auth_pending && !s->page.upload_pending && !s->page.held_button
           && !s->page.reading_selection && !s->page.waiting && !s->page.loading
           && !s->page.fields && !s->page.received_frame && !s->binary.kind
           && !s->partial;
}

int
prp_close_page(PrpSession *s, int id, uint32_t now)
{
    PrpRequest r = {.action = PRP_CLOSE};
    char line[PRP_LINE_N];

    if (!prp_can_manage(s, PRP_CLOSE) || !prp_find_page(s, id)
        || prp_encode(&r, id, line) || prp_queue(s, line)) {
        return -1;
    }
    s->management_since = now;
    s->closing_id = id;
    s->error[0] = 0;
    return 0;
}

int
prp_request(PrpSession *s, const PrpRequest *r, uint32_t now)
{
    PrpPage *p = &s->page;
    char line[PRP_LINE_N];

    /* STOP is a base command, independent of the snapshot in progress.
     * It never creates a new wait or cancels an unrelated picture reply. */
    if (r->action == PRP_STOP) {
        if (s->state != PRP_ACTIVE || prp_encode(r, p->id, line)
            || prp_queue(s, line)) {
            return -1;
        }
        if (p->loading || p->auth_pending) {
            p->auth_pending = FINDER_FALSE;
            p->stopping = FINDER_TRUE;
            p->since = now;
        } else if (p->navigating) {
            /* Before STATUS 1 the server may cancel without any reply.
             * Drain any snapshot already arriving, including a push that
             * would otherwise keep waiting for the cancelled command. */
            p->navigating = FINDER_FALSE;
            p->interrupted = FINDER_FALSE;
            p->waiting = p->changed || p->fields || p->received_frame
                         || (s->binary.kind && s->binary.page == p->id);
        }
        return 0;
    }
    if (r->action == PRP_CLOSE) return prp_close_page(s, p->id, now);
    if (r->action == PRP_NEWPAGE || r->action == PRP_LIST) {
        if (!prp_can_manage(s, r->action) || prp_encode(r, p->id, line)
            || prp_queue(s, line)) {
            return -1;
        }
        s->management_since = now;
        s->creating = r->action == PRP_NEWPAGE;
        s->listing = r->action == PRP_LIST;
        s->error[0] = 0;
        return 0;
    }
    /* Extended input has no feature token. Level 1 offers only scroll. */
    if (!(s->offer.features & ~PRP_F_SCROLL)
        && (r->action > PRP_SAMPLE || r->modifiers || r->button || r->count)) {
        return -1;
    }
    if ((r->button || r->count) && r->action != PRP_DOWN && r->action != PRP_UP
        && r->action != PRP_CLICK)
        return -1;
    if (s->state != PRP_ACTIVE || r->action == PRP_AUTH || prp_encode(r, p->id, line)) {
        return -1;
    }
    if (p->held_button) {
        if (r->action != PRP_MOUSE && r->action != PRP_UP) return -1;
    } else if (!prp_ready(s) || r->action == PRP_UP) {
        return -1;
    }
    switch (r->action) {
    case PRP_BACK:
        if (!p->back) return -1;
        break;
    case PRP_FORWARD:
        if (!p->forward) return -1;
        break;
    case PRP_GETSELECTION:
    case PRP_CLEARSELECTION:
    case PRP_SELECTALL:
    case PRP_SELECTALL_DOCUMENT:
        if (!(s->features & PRP_F_SELECTION)) return -1;
        break;
    case PRP_SEARCH:
    case PRP_NEXT:
    case PRP_PREV:
    case PRP_CLEAR:
        if (!(s->features & PRP_F_SEARCH)) return -1;
        break;
    case PRP_WHEEL:
        if (!s->scroll) return -1;
        if (r->x >= p->view.width || r->y >= p->view.height) return -1;
        break;
    case PRP_UP:
        if (r->button != p->held_button || r->count != p->held_count) return -1;
        /* fall through */
    case PRP_MOUSE:
    case PRP_DOWN:
    case PRP_CLICK:
        if (r->x >= p->view.width || r->y >= p->view.height) return -1;
        break;
    case PRP_SCROLL:
        if (!s->scroll || (r->x && r->x > p->width - p->view.width)
            || (r->y && r->y > p->height - p->view.height)) {
            return -1;
        }
        break;
    case PRP_KEY:
    case PRP_TYPE:
    case PRP_BACKSPACE:
    case PRP_ENTER:
        if (p->focus < 0) return -1;
        break;
    case PRP_SAMPLE:
        if (!(s->formats & r->format)) return -1;
        break;
    default:
        break;
    }
    if (prp_queue(s, line)) return -1;
    if (r->action == PRP_MOUSE) return 0;
    if (r->action == PRP_DOWN) {
        p->held_button = r->button;
        p->held_count = r->count;
        return 0;
    }
    if (r->action == PRP_UP) {
        p->held_button = p->held_count = 0;
        if (p->changed) {
            p->interrupted = FINDER_TRUE;
        }
    }
    s->error[0] = 0;
    if (r->action == PRP_GETSELECTION) {
        /* TEXT has no snapshot. A pushed STATUS cannot complete this read. */
        p->reading_selection = FINDER_TRUE;
        p->selection_since = now;
        return 0;
    }
    if (r->action == PRP_CLEAR) {
        int active = p->matches;

        p->match = p->matches = p->no_match = 0;
        if (!active) return 0;
    } else if (r->action == PRP_SEARCH || r->action == PRP_NEXT
               || r->action == PRP_PREV) {
        p->searching = FINDER_TRUE;
    } else if (r->action == PRP_NAV || r->action == PRP_BACK || r->action == PRP_FORWARD
               || r->action == PRP_RELOAD) {
        p->match = p->matches = p->no_match = 0;
    }
    /* An ignored KEY or TYPE has no completion. Incoming snapshots acquire
     * their own timeout on the first field. */
    if (r->action == PRP_KEY
        || (r->action == PRP_TYPE && (s->offer.features & ~PRP_F_SCROLL))) {
        return 0;
    }
    s->since = now;
    if (r->action != PRP_SAMPLE) {
        p->since = now;
        p->waiting = FINDER_TRUE;
        p->navigating = r->action == PRP_NAV || r->action == PRP_BACK
                        || r->action == PRP_FORWARD || r->action == PRP_RELOAD;
        p->refreshing = r->action == PRP_REFRESH;
        p->recovering = r->full && (r->action == PRP_REFRESH || r->action == PRP_VIEW);
    }
    s->error[0] = '\0';
    if (r->action == PRP_SAMPLE) {
        s->sample.format = r->format;
        s->sample.width = r->view.width ? r->view.width : 640;
        s->sample.height = r->view.height ? r->view.height : 480;
        return 0;
    }
    s->page.rejected_view = (PrpView){0};
    if (r->action == PRP_VIEW) {
        s->page.requested_view = r->view;
        p->view_pending = FINDER_TRUE;
    } else if (r->action == PRP_SCROLL) {
        s->page.requested_x = r->x;
        s->page.requested_y = r->y;
    }
    return 0;
}

/* PREFER has no reply. Pair the settings with a capture on the same page.
 * Legacy peers can ignore live preferences, including the full-color reset. */
int
prp_prefer(PrpSession *s, const PrpOffer *image, uint32_t now)
{
    PrpOffer *old = &s->offer;
    PrpRequest refresh = {.action = PRP_REFRESH};
    char lines[160], palette[12];
    size_t before = s->queued, used = 0;
    int format = image->preferred != old->preferred;
    int colors = image->colors != old->colors;
    int dither = image->dither != old->dither;

    if (!prp_ready(s) || !prp_image_options_valid(image)
        || (format && !(s->formats & image->preferred))
        || (dither && (!image->dither || !strchr("ndp", image->dither))))
        return -1;

    /* All fields are bounded tokens or integers validated above. */
    if (format) {
        used += snprintf(lines + used, sizeof(lines) - used, "PREFER format %s\n",
                         prp_format_name(image->preferred));
    }
    if (colors) {
        if (image->colors) {
            snprintf(palette, sizeof(palette), "%d", image->colors);
        } else {
            strcpy(palette, "full");
        }
        used +=
            snprintf(lines + used, sizeof(lines) - used, "PREFER colors %s\n", palette);
    }
    if (dither || (colors && image->colors && !old->colors)) {
        used += snprintf(lines + used, sizeof(lines) - used, "PREFER dither %c\n",
                         image->dither);
    }
    if (image->quality != old->quality) {
        used += snprintf(lines + used, sizeof(lines) - used, "PREFER quality %d\n",
                         image->quality);
    }
    if (!used) return 0;
    if (prp_queue(s, lines)) return -1;
    if (prp_request(s, &refresh, now)) {
        memset(s->output + before, 0, s->queued - before);
        s->queued = before;
        return -1;
    }
    if (s->features & PRP_F_PARTIAL) {
        int i;

        for (i = 0; i < s->page_count; i++) {
            PrpPage *p = i ? &s->others[i - 1] : &s->page;

            p->need_full = FINDER_TRUE;
        }
    }
    old->preferred = image->preferred;
    old->colors = image->colors;
    old->dither = image->dither;
    old->quality = image->quality;
    return 0;
}

void
prp_tick(PrpSession *s, uint32_t now)
{
    uint32_t elapsed = now - s->since;
    int i;

    if (s->state == PRP_CLOSING) {
        if (elapsed >= 2000) {
            prp_closed(s);
        }
        return;
    }
    if (s->state == PRP_CONNECTING || s->state == PRP_OFFERING) {
        if (elapsed >= 10000) {
            prp_fail(s, "PRP handshake timed out");
        }
        return;
    }
    if (s->state != PRP_ACTIVE && s->state != PRP_INITIALIZING) return;
    for (i = 0; i < s->page_count; i++) {
        const PrpPage *p = i ? &s->others[i - 1] : &s->page;

        if (p->reading_selection && now - p->selection_since >= 30000) {
            prp_lost(s, "PRP selection timed out");
            return;
        }
        if (p->waiting && !p->auth_pending && !p->upload_pending
            && (p->stopping || prp_dialog_index(s, p->id) < 0)
            && now - p->since >= 30000) {
            prp_lost(s, "PRP page timed out");
            return;
        }
    }
    if (s->dialog_count) {
        const PrpDialog *last = &s->dialogs[s->dialog_count - 1];

        if (prp_needs_default(last) && now - last->since >= 30000) {
            prp_lost(s, "PRP prompt default timed out");
            return;
        }
    }
    if (s->excess_count && now - s->excess_since >= 30000) {
        prp_fail(s, "Cannot close excess PRP page");
        return;
    }
    if ((s->sample.format && elapsed >= 30000)
        || ((s->batch || s->listing || s->creating || s->closing_id >= 0)
            && now - s->management_since >= 30000)
        || (s->partial && now - s->fragment_at >= 30000)
        || (s->ping && now - s->ping_at >= 30000)) {
        prp_lost(s, "PRP response timed out");
    } else if (!s->ping && now - s->activity >= 60000) {
        if (prp_queue(s, "PING\n")) {
            prp_fail(s, "PRP output queue full");
            return;
        }
        s->ping = FINDER_TRUE;
        s->ping_at = now;
    }
}

static void
prp_url(PrpPage *p, const char *url)
{
    p->url_clipped = strlen(url) >= sizeof(p->url);
    kyu_copy_text(p->url, sizeof(p->url), url);
}

/* A list is a membership transaction. Bound even an untrusted count before
 * allocating temporary URL storage. No page pictures belong to this batch. */
typedef struct PrpBatch {
    int count, used;
    struct {
        int id;
        char url[sizeof(((PrpPage *)0)->url) + 1];
    } rows[];
} PrpBatch;

static PrpPage *
prp_at(PrpSession *s, int i)
{
    return i ? &s->others[i - 1] : &s->page;
}

PrpPage *
prp_find_page(PrpSession *s, int id)
{
    int i;

    for (i = 0; i < s->page_count; i++) {
        PrpPage *p = prp_at(s, i);

        if (p->id == id) return p;
    }
    return NULL;
}

static void
prp_swap_page(PrpSession *s, PrpPage *p)
{
    if (p != &s->page) {
        PrpPage old = s->page;

        s->page = *p;
        *p = old;
        s->error[0] = 0;
    }
}

/* Selecting a tab is local. A push or a recovery reply can finish against
 * its original page after selection changes, even between binary fragments. */
int
prp_can_select(const PrpSession *s, const PrpPage *p)
{
    const PrpPage *old = &s->page;

    if (!p || !p->complete || p->auth_pending || p->upload_pending
        || (p->waiting && !p->recovering && !p->changed)) {
        return FINDER_FALSE;
    }
    if (prp_ready(s)) return FINDER_TRUE;
    return s->state == PRP_ACTIVE && !s->batch && !s->listing && !s->creating
           && s->closing_id < 0 && s->select_id < 0 && !s->sample.format
           && old->complete && !old->auth_pending && !old->upload_pending
           && !old->held_button && (old->recovering || old->changed);
}

int
prp_select_page(PrpSession *s, int id)
{
    PrpPage *p = prp_find_page(s, id);

    if (!prp_can_select(s, p)) return -1;
    prp_swap_page(s, p);
    return 0;
}

int
prp_can_manage(const PrpSession *s, PrpAction action)
{
    return prp_ready(s) && prp_supports_action(s, action);
}

int
prp_supports_action(const PrpSession *s, PrpAction action)
{
    if (s->state != PRP_ACTIVE) return FINDER_FALSE;
    if (action == PRP_LIST) return FINDER_TRUE;
    if (!(s->features & PRP_F_MULTIPAGE)) return FINDER_FALSE;
    if (action == PRP_CLOSE) return s->page_count > 1;
    return action == PRP_NEWPAGE && s->page_count < PRP_PAGE_LIMIT
           && (!(s->features & PRP_F_NEWPAGE) || s->offer.popup == PRP_ALLOW);
}

int
prp_update_rate(PrpSession *s, int rate)
{
    char line[48];

    if (s->state != PRP_ACTIVE || !(s->features & PRP_F_UPDATES)
        || (unsigned)rate > 30) {
        return -1;
    }
    if (rate == s->offer.updates) return 0;
    if (rate) {
        snprintf(line, sizeof(line), "PREFER updates %d\n", rate);
    } else {
        strcpy(line, "PREFER updates off\n");
    }
    if (prp_queue(s, line)) return -1;
    s->offer.updates = rate;
    return 0;
}

int
prp_zoom(PrpSession *s, int percent, uint32_t now)
{
    char scale[PRP_SCALE_N], line[48];
    int i;

    if (!prp_ready(s) || percent < 1 || percent > 400) return -1;
    if (percent == s->offer.view.percent) return 0;
    prp_scale(scale, percent);
    snprintf(line, sizeof(line), "PREFER scale %s\n", scale);
    if (prp_queue(s, line)) return -1;
    s->offer.view.percent = percent;
    for (i = 0; i < s->page_count; i++) {
        PrpPage *p = prp_at(s, i);

        p->requested_view.percent = percent;
        p->view_pending = p->waiting = FINDER_TRUE;
        p->since = now;
    }
    return 0;
}

int
prp_popup_policy(PrpSession *s, PrpPopup policy)
{
    PrpPopup effective;
    char line[48];

    if (!(s->features & PRP_F_NEWPAGE) || !prp_popup_name(policy)) return -1;
    effective =
        policy == PRP_ALLOW && s->page_count >= PRP_PAGE_LIMIT ? PRP_BLOCK : policy;
    if (effective != s->applied_popup) {
        snprintf(line, sizeof(line), "PREFER newpage %s\n", prp_popup_name(effective));
        if (prp_queue(s, line)) return -1;
        s->applied_popup = effective;
    }
    s->offer.popup = policy;
    return 0;
}

static int
prp_limit_popups(PrpSession *s)
{
    if (!(s->features & PRP_F_NEWPAGE)) return 0;
    return prp_popup_policy(s, s->offer.popup);
}

static int
prp_excess(const PrpSession *s, int id)
{
    int i;

    for (i = 0; i < s->excess_count; i++) {
        if (s->excess[i] == id) return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

static int
prp_close_excess(PrpSession *s, int id, uint32_t now)
{
    char line[32];

    if (prp_excess(s, id)) return 0;
    if (!(s->features & PRP_F_MULTIPAGE) || s->excess_count >= PRP_LIST_LIMIT) {
        s->state = PRP_LOST;
        strcpy(s->error, "Too many PRP pages");
        return -1;
    }
    if (!s->excess_count) {
        s->excess_since = now;
    }
    s->excess[s->excess_count++] = id;
    snprintf(line, sizeof(line), "CLOSE %d\n", id);
    return prp_queue(s, line);
}

static PrpPage *
prp_add_page(PrpSession *s, int id, const char *url, uint32_t now)
{
    PrpPage *p;
    int i, slot = 0, used = 0;

    for (i = 0; i < s->page_count; i++) {
        used |= 1 << prp_at(s, i)->slot;
    }
    while (used & (1 << slot)) {
        slot++;
    }
    p = prp_at(s, s->page_count++);
    memset(p, 0, sizeof(*p));
    p->slot = slot;
    p->id = id;
    p->focus = -1;
    p->requested_view = p->view = s->offer.view;
    p->since = now;
    p->waiting = FINDER_TRUE;
    prp_url(p, url);
    return p;
}

static int
prp_list_contains(const PrpBatch *b, int id)
{
    int i;

    for (i = 0; i < b->count; i++) {
        if (b->rows[i].id == id) return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

/* Page commands carry the decimal id as their second field. Preserve
 * connection traffic and commands for other pages. A partially sent line
 * must finish as a single WebSocket message. */
static void
prp_drop_actions(PrpSession *s, int id)
{
    char field[16];
    size_t i = 0, kept = 0, len;

    prp_remove_dialog(s, prp_dialog_index(s, id));
    len = snprintf(field, sizeof(field), " %d", id);
    while (i < s->queued) {
        char *start = s->output + i;
        char *end = memchr(start, '\n', s->queued - i);
        char *arg = memchr(start, ' ', end - start);
        size_t n = (size_t)(end - start) + 1;

        if ((!i && s->sent) || !arg || (size_t)(end - arg) < len
            || memcmp(arg, field, len) || (arg[len] != ' ' && arg[len] != '\n')) {
            memmove(s->output + kept, start, n);
            kept += n;
        }
        i += n;
    }
    memset(s->output + kept, 0, s->queued - kept);
    s->queued = kept;
}

static int
prp_commit_list(PrpSession *s, PrpBatch *b, uint32_t now)
{
    int i;

    /* Seed only surviving ids. Rebuild all metadata and pixels from scratch. */
    if (s->state == PRP_OFFERING) {
        for (i = 0; i < s->resume.count; i++) {
            int id = s->resume.pages[i].id;

            if (prp_list_contains(b, id)) {
                PrpPage *p = prp_add_page(s, id, "", now);

                p->view = p->requested_view = s->resume.pages[i].view;
            }
        }
        s->state = PRP_INITIALIZING;
    }
    for (i = s->excess_count - 1; i >= 0; i--) {
        if (!prp_list_contains(b, s->excess[i])) {
            s->excess[i] = s->excess[--s->excess_count];
        }
    }
    if (!prp_list_contains(b, s->page.id)) {
        PrpPage *neighbor = NULL;
        int distance = PRP_PAGE_LIMIT;

        for (i = 1; i < s->page_count; i++) {
            PrpPage *p = prp_at(s, i);
            int delta = p->slot - s->page.slot;

            if (delta < 0) {
                delta = -delta;
            }
            if (delta < distance && prp_list_contains(b, p->id)) {
                neighbor = p;
                distance = delta;
            }
        }
        if (neighbor) {
            prp_swap_page(s, neighbor);
        }
    }
    for (i = s->page_count - 1; i >= 0; i--) {
        PrpPage *p = prp_at(s, i);

        if (!prp_list_contains(b, p->id)) {
            prp_drop_actions(s, p->id);
            if (s->select_id == p->id) {
                s->select_id = -1;
            }
            s->page_count--;
            *p = *prp_at(s, s->page_count);
            memset(prp_at(s, s->page_count), 0, sizeof(*p));
        }
    }
    for (i = 0; i < b->count; i++) {
        int id = b->rows[i].id;
        PrpPage *p = prp_find_page(s, id);

        if (prp_excess(s, id)) continue;
        if (p) {
            prp_url(p, b->rows[i].url);
        } else if (s->page_count < PRP_PAGE_LIMIT) {
            PrpPage *added = prp_add_page(s, id, b->rows[i].url, now);

            if (s->resume.count) continue;
            /* A LIST record is selectable but has no patch baseline. Fetch
             * its first picture only when this page becomes active. */
            added->waiting = FINDER_FALSE;
            added->complete = added->need_full = FINDER_TRUE;
        } else if (prp_close_excess(s, id, now)) {
            return -1;
        }
    }
    s->listing = FINDER_FALSE;
    if (!prp_find_page(s, s->closing_id)) {
        s->closing_id = -1;
    }
    return prp_limit_popups(s);
}

static int
prp_list_message(PrpSession *s, const PrpMessage *m, uint32_t now)
{
    PrpBatch *b = s->batch;
    int result;

    if (!b) {
        if (m->count < 1
            || (s->state != PRP_ACTIVE
                && !(s->state == PRP_OFFERING && s->handshake == PRP_PAGES)))
            return -1;
        if (m->count > PRP_LIST_LIMIT
            || (m->count > 1 && !(s->features & PRP_F_MULTIPAGE)
                && (m->count > PRP_PAGE_LIMIT
                    || (!s->resume.count && s->page_count < 2)))) {
            s->state = PRP_LOST;
            strcpy(s->error, "Too many PRP pages");
            return -1;
        }
        b = plat_block_realloc(NULL, sizeof(*b) + m->count * sizeof(b->rows[0]));
        if (!b) return -1;
        s->batch = b;
        b->count = m->count;
        b->used = 0;
        s->management_since = now;
        return 0;
    }
    if (m->kind != PRP_PAGE || (b->used && m->page <= b->rows[b->used - 1].id)) {
        return -1;
    }
    b->rows[b->used].id = m->page;
    kyu_copy_text(b->rows[b->used].url, sizeof(b->rows[0].url), m->text);
    if (++b->used < b->count) return 0;
    result = prp_commit_list(s, b, now);
    plat_block_free(b);
    s->batch = NULL;
    if (result) return -1;
    /* Publish a single membership event. No intermediate PAGE resets the UI. */
    return s->sink(s->ctx,
                   &(PrpMessage){.kind = PRP_PAGES, .page = -1, .count = s->page_count},
                   NULL);
}

static int
prp_handshake(PrpSession *s, const PrpMessage *m)
{
    if (s->handshake != (int)m->kind) return -1;
    switch (m->kind) {
    case PRP_SESSION:
        if (s->resume.count && strcmp(s->resume.id, m->text)) return -1;
        if ((s->offer.features & PRP_F_RESUME)
            && strlen(m->text) < sizeof(s->resume.id)) {
            strcpy(s->resume.id, m->text);
        }
        s->handshake = PRP_FEATURES;
        break;
    case PRP_FEATURES:
        s->features = s->offer.features & m->features;
        s->scroll = !!(s->features & PRP_F_SCROLL);
        if (!(s->features & PRP_F_RESUME)) {
            memset(s->resume.id, 0, sizeof(s->resume.id));
        }
        s->handshake = PRP_FORMATS;
        break;
    case PRP_FORMATS:
        s->formats = s->offer.formats & m->formats;
        if (!s->formats) return -1;
        s->handshake = s->resume.count ? PRP_PAGES : PRP_PAGE;
        break;
    default:
        return -1;
    }
    return 0;
}

static int
prp_clamp(int requested, int content, int extent)
{
    if (content <= extent) return 0;
    return requested > content - extent ? content - extent : requested;
}

static int
prp_snapshot_end(PrpSession *s, PrpPage *p, uint32_t now)
{
    unsigned required = GOT_TITLE | GOT_HISTORY | GOT_MAP | GOT_FOCUS;
    PrpRequest nav = {.action = PRP_NAV, .text = s->target};
    /* An otherwise valid response to REFRESH full can be retried if the
     * server omitted the required full frame. Keep the old baseline rule
     * for VIEW, initialization and unsolicited snapshots. */
    int missing = p->recovering && !p->interrupted && !p->view_pending && !p->full;
    int baseline = p->complete && (s->features & PRP_F_PARTIAL)
                   && (p->interrupted || (!p->view_pending && !p->need_full));

    if (s->scroll) {
        required |= GOT_SIZE;
    }
    if (s->features & PRP_F_SELECTION) {
        required |= GOT_SELECTION;
    }
    if ((!baseline && !p->full && !missing) || (p->fields & required) != required) {
        /* A failed reload can end in STATUS without a snapshot. */
        if (s->state == PRP_ACTIVE && p->failed && !p->fields && !p->received_frame) {
            p->waiting = FINDER_FALSE;
            return 0;
        }
        return -1;
    }
    if (!p->interrupted) {
        p->navigating = p->refreshing = p->stopping = FINDER_FALSE;
        p->recovering = FINDER_FALSE;
        p->view = p->requested_view;
        p->view_pending = FINDER_FALSE;
        if (!missing) {
            p->need_full = FINDER_FALSE;
        }
    }
    p->x = prp_clamp(p->position_reported ? p->snapshot_x
                     : p->interrupted     ? p->x
                                          : p->requested_x,
                     p->width, p->view.width);
    p->y = prp_clamp(p->position_reported ? p->snapshot_y
                     : p->interrupted     ? p->y
                                          : p->requested_y,
                     p->height, p->view.height);
    if (!p->interrupted) {
        p->requested_x = p->x;
        p->requested_y = p->y;
    }
    p->selection_bytes = p->snapshot_selection;
    p->fields = 0;
    p->waiting = p->interrupted || p->searching;
    p->changed = p->interrupted = p->failed = FINDER_FALSE;
    p->received_frame = p->full = FINDER_FALSE;
    p->complete = FINDER_TRUE;
    if (s->resume.count) {
        int i;

        for (i = 0; i < s->page_count; i++) {
            if (!prp_at(s, i)->complete) return 0;
        }
        s->resume.count = 0;
    } else if (s->select_id == p->id) {
        s->select_id = -1;
        prp_swap_page(s, p);
    } else if (p != &s->page) {
        return 0;
    }
    s->state = PRP_ACTIVE;
    if (*s->target) {
        if (prp_request(s, &nav, now)) return -1;
        memset(s->target, 0, sizeof(s->target));
    }
    return 0;
}

static int
prp_page_message(PrpSession *s, const PrpMessage *m, uint32_t now)
{
    PrpPage *p;
    PrpView view;

    if (m->kind == PRP_PAGE) {
        int initial = s->state == PRP_OFFERING;
        int multiple = s->offer.features & PRP_F_MULTIPAGE;

        if (initial && s->handshake != PRP_PAGE) return -1;
        if (!initial && !multiple) {
            prp_drop_actions(s, s->page.id);
            s->page_count = 0;
        }
        if (prp_find_page(s, m->page)) return -1;
        if (s->page_count == PRP_PAGE_LIMIT
            || (s->creating && s->page_count == PRP_PAGE_LIMIT - 1
                && strcmp(m->text, "about:blank"))) {
            return prp_close_excess(s, m->page, now);
        }
        p = prp_add_page(s, m->page, m->text, now);
        if (initial || !multiple) {
            s->state = PRP_INITIALIZING;
        } else if (s->creating && !strcmp(m->text, "about:blank")) {
            s->creating = FINDER_FALSE;
            s->select_id = p->id;
        } else {
            if (!s->creating && s->applied_popup == PRP_ALLOW
                && (s->features & PRP_F_NEWPAGE)) {
                /* Switch only when the popup's first snapshot commits. */
                s->select_id = p->id;
            }
            if (!s->listing && (s->page_count == 2 || s->creating)) {
                /* LIST distinguishes a replacement from a spontaneous popup. */
                if (prp_queue(s, "LIST\n")) return -1;
                s->listing = FINDER_TRUE;
                s->management_since = now;
            }
        }
        return prp_limit_popups(s);
    }
    if (s->state == PRP_OFFERING) return prp_handshake(s, m);
    p = m->page < 0 ? &s->page : prp_find_page(s, m->page);
    if (!p) return -1;
    if (m->kind == PRP_CHANGED) {
        if (!p->complete || p->changed || p->fields || p->received_frame) return -1;
        /* A push already in flight cannot acknowledge a new command. */
        p->changed = FINDER_TRUE;
        p->interrupted = p->waiting;
    }
    view = p->interrupted ? p->view : p->requested_view;
    if (m->kind == PRP_SIZE && !s->scroll) return 0;
    if (!p->waiting && m->kind != PRP_DOWNLOAD && m->kind != PRP_TEST) {
        p->waiting = FINDER_TRUE;
        p->since = now;
    }
    switch (m->kind) {
    case PRP_MATCH:
    case PRP_NOMATCH:
        if (!p->searching) return -1;
        p->searching = FINDER_FALSE;
        p->no_match = m->kind == PRP_NOMATCH;
        p->match = m->index;
        p->matches = m->count;
        p->waiting = !p->no_match;
        break;
    case PRP_CHANGED:
        break;
    case PRP_TITLE:
        kyu_copy_text(p->title, sizeof(p->title), m->text);
        p->fields |= GOT_TITLE;
        break;
    case PRP_HISTORY:
        p->back = m->back;
        p->forward = m->forward;
        p->fields |= GOT_HISTORY;
        break;
    case PRP_SIZE:
        p->width = m->width;
        p->height = m->height;
        p->scrollable = m->scroll;
        p->position_reported = m->scroll_x >= 0;
        if (p->position_reported) {
            /* Commit and clamp with the matching frame at snapshot end. */
            p->snapshot_x = m->scroll_x;
            p->snapshot_y = m->scroll_y;
        }
        p->fields |= GOT_SIZE;
        break;
    case PRP_MAP:
        s->map_id = m->page;
        s->areas = m->count;
        p->fields |= GOT_MAP;
        break;
    case PRP_AREA:
        if (!s->areas) return -1;
        s->areas--;
        break;
    case PRP_SELECTION:
        if (!(p->fields & GOT_FOCUS) || (p->fields & GOT_SELECTION)) return -1;
        p->snapshot_selection = m->count;
        p->fields |= GOT_SELECTION;
        break;
    case PRP_FOCUS:
        if (p->fields & GOT_SELECTION) return -1;
        p->focus = m->focus;
        p->fields |= GOT_FOCUS;
        break;
    case PRP_STATUS:
        if (!p->interrupted) {
            p->loading = m->loading;
        }
        if (p->complete && !p->url_clipped && strcmp(p->url, m->text)) {
            p->match = p->matches = p->no_match = 0;
        }
        prp_url(p, m->text);
        if (!m->loading) return prp_snapshot_end(s, p, now);
        break;
    case PRP_FRAME:
    case PRP_TEST:
        if (!(s->formats & m->image.format)) return -1;
        if (m->kind == PRP_TEST) {
            if (s->sample.format != m->image.format || m->image.width != s->sample.width
                || m->image.height != s->sample.height) {
                return -1;
            }
        } else if (m->patch) {
            if ((!p->full
                 && (!p->complete
                     || (!p->interrupted
                         && (p->view_pending || (p->need_full && !p->recovering)))))
                || m->patch_x > view.width || m->patch_y > view.height
                || m->image.width > view.width - m->patch_x
                || m->image.height > view.height - m->patch_y) {
                return -1;
            }
        } else if (!p->complete && !p->full
                   && (s->state == PRP_ACTIVE || s->resume.count)) {
            p->requested_view.width = m->image.width;
            p->requested_view.height = m->image.height;
            if (!s->resume.count) {
                p->requested_view.percent = s->page.view.percent;
            }
        } else if (m->image.width != view.width || m->image.height != view.height) {
            return -1;
        }
        s->binary = *m;
        break;
    case PRP_DOWNLOAD:
        break;
    default:
        return -1;
    }
    return 0;
}

static int
prp_dialog_message(PrpSession *s, const PrpMessage *m, uint32_t now)
{
    PrpPage *p = prp_find_page(s, m->page);
    int index = prp_dialog_index(s, m->page), i;
    PrpDialog *d;
    size_t n;

    if (m->kind == PRP_DIALOGEND) {
        if (index >= 0 && s->dialogs[index].id == m->dialog_id) {
            prp_remove_dialog(s, index);
            if (p) {
                p->since = now;
            }
        }
        return 0;
    }
    if (!p) return -1;
    if (m->kind == PRP_DIALOGDEFAULT) {
        if (index < 0 || index != s->dialog_count - 1) return -1;
        d = &s->dialogs[index];
        if (!prp_needs_default(d) || d->id != m->dialog_id) return -1;
        d->value = plat_block_realloc(NULL, strlen(m->text) + 1);
        if (!d->value) return -1;
        strcpy(d->value, m->text);
        return 0;
    }
    if (index >= 0 || s->dialog_count == PRP_PAGE_LIMIT) return -1;
    for (i = 0; i < s->dialog_count; i++) {
        if (s->dialogs[i].id == m->dialog_id) return -1;
    }
    d = &s->dialogs[s->dialog_count];
    n = strlen(m->origin) + 1;
    d->origin = plat_block_realloc(NULL, n + strlen(m->text) + 1);
    if (!d->origin) return -1;
    strcpy(d->origin, m->origin);
    d->message = d->origin + n;
    strcpy(d->message, m->text);
    d->type = m->dialog_type;
    d->page = m->page;
    d->id = m->dialog_id;
    d->since = now;
    s->dialog_count++;
    return 0;
}

static int
prp_line(PrpSession *s, uint32_t now)
{
    PrpMessage m;

    /* Parsing splits the input in place. Trace the assembled text first. */
    if (s->trace_received) {
        s->trace_received((const char *)s->input, s->used);
    }
    if (prp_parse((char *)s->input, s->used, s->features, &m)) return -1;
    if (s->dialog_count && prp_needs_default(&s->dialogs[s->dialog_count - 1])
        && m.kind != PRP_DIALOGDEFAULT) {
        return -1;
    }
    if (m.kind == PRP_SHUTDOWN
        || (m.kind == PRP_ERROR && s->state == PRP_OFFERING && s->resume.count)) {
        prp_clear_dialogs(s);
        memset(&s->resume, 0, sizeof(s->resume));
        memset(s->output, 0, sizeof(s->output));
        s->queued = s->sent = 0;
        s->state = PRP_CLOSING;
        s->since = now;
        kyu_copy_text(s->error, sizeof(s->error), m.text);
        return 0;
    }
    if (s->batch || m.kind == PRP_PAGES) {
        if (s->areas) return -1;
        return prp_list_message(s, &m, now);
    }
    if (m.kind == PRP_UNKNOWN
        || (m.kind == PRP_SELECTION && !(s->features & PRP_F_SELECTION))
        || ((m.kind == PRP_MATCH || m.kind == PRP_NOMATCH)
            && !(s->features & PRP_F_SEARCH))
        || (m.kind == PRP_AUTHREQ
            && (!(s->features & PRP_F_AUTH) || strcmp(m.scheme, "basic")))
        || (m.kind == PRP_UPLOAD && !(s->features & PRP_F_UPLOAD))
        || (m.kind == PRP_CHANGED && !(s->features & PRP_F_UPDATES))) {
        return 0;
    }
    if (s->areas && (m.kind != PRP_AREA || m.page != s->map_id)) return -1;
    if (m.kind == PRP_TEXT) {
        PrpPage *p = prp_find_page(s, m.page);

        if (!p || !p->reading_selection || !(s->features & PRP_F_SELECTION)) return -1;
        if (m.count) {
            s->binary = m;
            return 0;
        }
        p->reading_selection = FINDER_FALSE;
        return s->sink(s->ctx, &m, NULL);
    }
    /* Drain a racing popup's snapshot without allocating a sixth picture. */
    if (prp_excess(s, m.page)) {
        if (m.kind == PRP_FRAME) {
            if (!(s->formats & m.image.format)) return -1;
            s->binary = m;
        } else if (m.kind == PRP_MAP) {
            s->map_id = m.page;
            s->areas = m.count;
        } else if (m.kind == PRP_AREA) {
            if (!s->areas) return -1;
            s->areas--;
        } else if (m.kind == PRP_ERROR) {
            s->state = PRP_LOST;
            strcpy(s->error, "Cannot close excess PRP page");
            return -1;
        }
        return 0;
    }
    switch (m.kind) {
    case PRP_DIALOG:
    case PRP_DIALOGDEFAULT:
    case PRP_DIALOGEND:
        return prp_dialog_message(s, &m, now);
    case PRP_AUTHREQ:
    case PRP_UPLOAD: {
        PrpPage *p = prp_find_page(s, m.page);

        if (!p) return 0;
        if (m.kind == PRP_AUTHREQ) {
            if (p->auth_pending || p->stopping) return 0;
            p->auth_pending = FINDER_TRUE;
            p->waiting = FINDER_TRUE;
            p->since = now;
        } else {
            p->upload_pending = FINDER_TRUE;
        }
        break;
    }
    case PRP_PING:
        return prp_queue(s, "PONG\n");
    case PRP_PONG:
        s->ping = FINDER_FALSE;
        return 0;
    case PRP_ERROR: {
        PrpPage *p = m.page < 0 ? &s->page : prp_find_page(s, m.page);

        if (!p) return -1;
        if (p == &s->page) {
            kyu_copy_text(s->error, sizeof(s->error), m.text);
        }
        if (p->reading_selection) {
            p->reading_selection = FINDER_FALSE;
            return 0;
        }
        if (prp_dialog_index(s, p->id) >= 0) return 0;
        if (s->state != PRP_ACTIVE) return -1;
        if (m.page < 0 && s->sample.format) {
            s->sample.format = 0;
            break;
        }
        if ((m.page < 0 && (s->creating || s->listing || s->closing_id >= 0))
            || (m.page >= 0 && m.page == s->closing_id)) {
            s->creating = s->listing = FINDER_FALSE;
            s->closing_id = -1;
            return 0;
        }
        p->rejected_view = p->requested_view;
        p->requested_view = p->view;
        p->requested_x = p->x;
        p->requested_y = p->y;
        p->fields = 0;
        p->navigating = p->refreshing = p->stopping = FINDER_FALSE;
        p->recovering = FINDER_FALSE;
        p->view_pending = p->changed = p->interrupted = p->full = FINDER_FALSE;
        p->searching = FINDER_FALSE;
        p->auth_pending = p->upload_pending = FINDER_FALSE;
        p->failed = FINDER_TRUE;
        p->received_frame = p->waiting = p->loading = FINDER_FALSE;
        if (p == &s->page) {
            s->sample.format = 0;
        }
        break;
    }
    default:
        if (prp_page_message(s, &m, now)) return -1;
        if (m.kind == PRP_FRAME || m.kind == PRP_TEST || prp_excess(s, m.page)) {
            return 0;
        }
        break;
    }
    return s->sink(s->ctx, &m, NULL);
}

size_t
prp_binary_length(const PrpSession *s)
{
    if (s->binary.kind == PRP_TEXT) return (size_t)s->binary.count;
    return s->binary.kind ? (size_t)s->binary.image.length : 0;
}

static int
prp_text_body(PrpSession *s)
{
    PrpPage *p = prp_find_page(s, s->binary.page);
    int result = 0;

    if (!p || !p->reading_selection || s->used != prp_binary_length(s)) return -1;
    p->reading_selection = FINDER_FALSE;
    if (s->used > PRP_SELECTION_MAX) {
        strcpy(s->error, "Selection too large.");
    } else {
        if (!prp_utf8_valid(s->input, s->used)) return -1;
        result = s->sink(s->ctx, &s->binary, s->input);
        memset(s->input, 0, s->used);
    }
    s->binary.kind = PRP_UNKNOWN;
    return result;
}

static int
prp_body(PrpSession *s)
{
    int drop = prp_excess(s, s->binary.page);

    if (s->binary.kind == PRP_TEXT) return prp_text_body(s);
    if (!prp_image_matches(&s->binary.image, s->input, s->used)) return -1;
    if (!drop) {
        int rc = s->sink(s->ctx, &s->binary, s->input);

        if (rc) {
            s->state = PRP_LOST;
            strcpy(s->error, rc == -2
                                 ? "Out of memory. Resize smaller and press Go."
                                 : "Cannot decode PRP image. Press Go to reconnect.");
            return -1;
        }
    }
    if (s->trace_image) {
        s->trace_image(&s->binary.image, s->used, FINDER_FALSE);
    }
    if (s->binary.kind == PRP_TEST) {
        s->sample.format = 0;
    } else if (!drop) {
        PrpPage *p = prp_find_page(s, s->binary.page);

        if (!p) return -1;
        p->received_frame = FINDER_TRUE;
        if (!s->binary.patch) {
            p->full = FINDER_TRUE;
        }
    }
    s->binary.kind = PRP_UNKNOWN;
    return 0;
}

int
prp_receive(PrpSession *s, int binary, const void *bytes, size_t n, int final,
            uint32_t now)
{
    size_t limit, needed, capacity;
    unsigned char *buffer;
    int result, discard;

    if (s->state < PRP_OFFERING || s->state > PRP_ACTIVE) return -1;
    limit = binary ? prp_binary_length(s) : PRP_TEXT_MAX;
    if (!!binary != (s->binary.kind != PRP_UNKNOWN) || s->used > limit
        || n > limit - s->used) {
        goto invalid;
    }
    /* Count oversized TEXT fragments without allocating or exposing a prefix. */
    discard = s->binary.kind == PRP_TEXT && limit > PRP_SELECTION_MAX;
    needed = discard ? 0 : s->used + n + 1;
    if (needed > s->capacity) {
        capacity = s->capacity ? s->capacity : 256;
        while (capacity < needed) {
            capacity *= 2;
        }
        if (capacity > limit + 1) {
            capacity = limit + 1;
        }
        buffer = plat_block_realloc(s->input, capacity);
        if (!buffer) {
            prp_fail(s, "Out of memory receiving PRP");
            return -1;
        }
        s->input = buffer;
        s->capacity = capacity;
    }
    if (n && !discard) {
        memcpy(s->input + s->used, bytes, n);
    }
    s->used += n;
    s->activity = now;
    if (!s->partial) {
        s->fragment_at = now;
    }
    s->partial = !final;
    if (!final) return 0;
    result = binary ? prp_body(s) : prp_line(s, now);
    if (!binary) {
        memset(s->input, 0, s->used);
    }
    if (result) goto invalid;
    s->used = 0;
    if (s->capacity > 4096) {
        prp_release_input(s);
    }
    return 0;

invalid:
    prp_fail(s,
             s->state != PRP_ACTIVE && s->error[0] ? s->error : "Invalid PRP message");
    return -1;
}
