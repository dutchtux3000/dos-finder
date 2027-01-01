#ifndef PRP_SESSION_H
#define PRP_SESSION_H

#include "apps/kyushiki/prp_proto.h"

typedef enum {
    PRP_DISCONNECTED,
    PRP_CONNECTING,
    PRP_OFFERING,
    PRP_INITIALIZING,
    PRP_ACTIVE,
    PRP_CLOSING,
    PRP_LOST
} PrpState;

enum { PRP_LIST_LIMIT = 32 };

typedef struct {
    int id, focus, back, forward, loading, scrollable;
    int width, height, x, y, position_reported;
    PrpView view;
    char title[256], url[480];
    int url_clipped;
    int slot, complete, waiting, received_frame, failed;
    int navigating, refreshing, stopping;
    int need_full, view_pending, full, changed, interrupted, recovering;
    int snapshot_x, snapshot_y;
    int match, matches, searching, no_match;
    int selection_bytes, snapshot_selection;
    int reading_selection;
    uint32_t selection_since;
    int held_button, held_count;
    int auth_pending, upload_pending;
    unsigned fields;
    uint32_t since;
    PrpView requested_view, rejected_view;
    int requested_x, requested_y;
} PrpPage;

/* Called synchronously. Strings and binary bytes expire on return. FRAME and TEST
 * arrive with their binary body. TEXT arrives once with count UTF-8 bytes, or
 * NULL for an empty selection. Return -2 for insufficient image memory or another nonzero value on failure.
 * Do not reenter. */
typedef int (*PrpSink)(void *ctx, const PrpMessage *message, const unsigned char *body);

/* Only these fields survive a resumable disconnect. Selected page is first. */
typedef struct {
    char id[512];
    int count;
    struct {
        int id;
        PrpView view;
    } pages[PRP_PAGE_LIMIT];
} PrpResume;

typedef struct {
    int page, id;
    PrpDialogType type;
    /* Origin and message share a block. A prompt owns a separate default
     * once DIALOGDEFAULT arrives, including for an empty value. */
    char *origin, *message, *value;
    uint32_t since;
} PrpDialog;

typedef struct {
    PrpState state;
    PrpDialog dialogs[PRP_PAGE_LIMIT];
    int dialog_count;
    PrpResume resume;
    /* The selected record is always page. Its slot follows it across swaps. */
    PrpPage page, others[PRP_PAGE_LIMIT - 1];
    int page_count, creating, select_id, closing_id, listing, map_id;
    int excess[PRP_LIST_LIMIT], excess_count;
    struct PrpBatch *batch;
    uint32_t management_since, excess_since;
    PrpPopup applied_popup;
    int scroll, formats;
    unsigned features;
    char error[160];

    PrpSink sink;
    void (*trace_sent)(const char *, size_t);
    void (*trace_received)(const char *, size_t);
    void (*trace_image)(const PrpImage *, size_t, int);
    void *ctx;
    PrpOffer offer;
    char target[PRP_LINE_N];
    char output[2048];
    size_t queued, sent;
    unsigned char *input;
    size_t used, capacity;
    PrpMessage binary;
    PrpImage sample;
    int handshake, areas, ping, partial;
    uint32_t since, activity, ping_at, fragment_at;
} PrpSession;

/* Start with a zeroed session. Dispose before reuse. Times are wrapping ms. */
int prp_begin(PrpSession *s, const PrpOffer *offer, const char *target, PrpSink sink,
              void *ctx, uint32_t now);
/* Reconnect only to the same endpoint. The saved record may be &s->resume. */
int prp_resume(PrpSession *s, const PrpOffer *offer, const PrpResume *saved,
               PrpSink sink, void *ctx, uint32_t now);
int prp_opened(PrpSession *s, uint32_t now);
void prp_dispose(PrpSession *s);
void prp_fail(PrpSession *s, const char *reason);
void prp_quit(PrpSession *s, uint32_t now);
void prp_closed(PrpSession *s);
void prp_tick(PrpSession *s, uint32_t now);
/* The first complete dialog is borrowed until the next session operation. */
const PrpDialog *prp_dialog(const PrpSession *s);
int prp_dialog_reply(PrpSession *s, int page, int id, int ok, const char *value,
                     uint32_t now);
int prp_auth_reply(PrpSession *s, int id, const char *user, const char *password,
                   uint32_t now);
int prp_ready(const PrpSession *s);
PrpPage *prp_find_page(PrpSession *s, int id);
int prp_close_page(PrpSession *s, int id, uint32_t now);
int prp_can_select(const PrpSession *s, const PrpPage *p);
int prp_select_page(PrpSession *s, int id);
int prp_supports_action(const PrpSession *s, PrpAction action);
int prp_can_manage(const PrpSession *s, PrpAction action);
int prp_update_rate(PrpSession *s, int rate);
int prp_zoom(PrpSession *s, int percent, uint32_t now);
int prp_popup_policy(PrpSession *s, PrpPopup policy);
/* Queue live image preference changes and one REFRESH, or nothing on failure. */
int prp_prefer(PrpSession *s, const PrpOffer *image, uint32_t now);
int prp_request(PrpSession *s, const PrpRequest *request, uint32_t now);

/* Transport consumes at most one LF-terminated message per send. */
const char *prp_output(const PrpSession *s, size_t *length);
void prp_sent(PrpSession *s, size_t count, uint32_t now);
size_t prp_binary_length(const PrpSession *s);
int prp_receive(PrpSession *s, int binary, const void *bytes, size_t n, int final,
                uint32_t now);

#endif
