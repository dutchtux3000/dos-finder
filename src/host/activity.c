#include <string.h>
#include "host/activity.h"
#include "fs/fs.h"
#include "platform/plat.h"

#define ACT_MAX 8
#define OP_MAX 4
#define TOK_MAX 8

typedef struct {
    uint32_t activity;
    uint32_t token;
} ActTok;

typedef struct {
    int alive;
    uint32_t id;
    uint32_t activity_class;
    uint32_t device;
    AppActivityHoldFn hold;
    AppActivityReleaseFn release;
    void *ctx;
} ActSlot;

typedef struct {
    int used;
    uint32_t id;
    int want_stream;
    uint32_t stream_reason;
    uint32_t device_bits;
    uint32_t device_reason;
    ActTok tok[TOK_MAX];
    int ntok;
} ActOp;

static ActSlot g_act[ACT_MAX];
static ActOp g_op[OP_MAX];
static uint32_t g_act_serial = 1;
static uint32_t g_op_serial = 1;
static uint32_t g_tok_serial = 1;
static int g_dialog_pending;
static uint32_t g_dialog_app;
static DfAppDialogRequest g_dialog_req;

static uint32_t
next_serial(uint32_t *serial)
{
    uint32_t id;

    id = (*serial)++;
    if (id == 0) {
        id = (*serial)++;
    }
    return id;
}

static int
letter_bit(uint32_t device, uint32_t *bit)
{
    if (device < (uint32_t)'A' || device > (uint32_t)'Z') {
        return 0;
    }
    *bit = 1u << (device - (uint32_t)'A');
    return 1;
}

static ActSlot *
find_alive(uint32_t activity)
{
    int i;

    if (activity == 0) {
        return NULL;
    }
    for (i = 0; i < ACT_MAX; i++) {
        if (g_act[i].alive && g_act[i].id == activity) {
            return &g_act[i];
        }
    }
    return NULL;
}

static ActOp *
find_op(uint32_t op)
{
    int i;

    if (op == 0) {
        return NULL;
    }
    for (i = 0; i < OP_MAX; i++) {
        if (g_op[i].used && g_op[i].id == op) {
            return &g_op[i];
        }
    }
    return NULL;
}

static int
op_matches(const ActOp *op, uint32_t activity_class, uint32_t device)
{
    uint32_t bit;

    if (op == NULL || !op->used) {
        return 0;
    }
    if (activity_class == DF_APP_ACTIVITY_STREAM) {
        return op->want_stream;
    }
    if (activity_class != DF_APP_ACTIVITY_DEVICE) {
        return 0;
    }
    if (!letter_bit(device, &bit)) {
        return 0;
    }
    return (op->device_bits & bit) != 0;
}

static int
op_has(const ActOp *op, uint32_t activity)
{
    int i;

    for (i = 0; i < op->ntok; i++) {
        if (op->tok[i].activity == activity) {
            return 1;
        }
    }
    return 0;
}

static void
release_one(ActOp *op, int index)
{
    ActSlot *slot;
    ActTok tok;
    uint32_t class, device;

    tok = op->tok[index];
    op->ntok--;
    if (index != op->ntok) {
        op->tok[index] = op->tok[op->ntok];
    }
    slot = find_alive(tok.activity);
    if (slot == NULL || slot->release == NULL) {
        return;
    }
    class = slot->activity_class;
    device = slot->device;
    plat_log("activity release class %u device %u token %u", (unsigned)class,
             (unsigned)device, (unsigned)tok.token);
    slot->release(slot->ctx, tok.activity, tok.token);
}

/* 1 when a new token was recorded, 0 when this activity was already
 * held, -1 when the activity refused or the operation is full. */
static int
deliver_hold(ActSlot *slot, ActOp *op)
{
    uint32_t token, reason;
    int result;

    if (op_has(op, slot->id)) {
        return 0;
    }
    if (op->ntok >= TOK_MAX) {
        return -1;
    }
    token = next_serial(&g_tok_serial);
    if (slot->activity_class == DF_APP_ACTIVITY_STREAM) {
        reason = op->stream_reason;
    } else {
        reason = op->device_reason;
    }
    result = slot->hold(slot->ctx, slot->id, token, reason);
    plat_log("activity hold class %u device %u token %u: result %d",
             (unsigned)slot->activity_class, (unsigned)slot->device, (unsigned)token,
             result);
    if (result != DF_APP_HANDLED) {
        return -1;
    }
    op->tok[op->ntok].activity = slot->id;
    op->tok[op->ntok].token = token;
    op->ntok++;
    return 1;
}

static void
rollback_last(ActOp *op, int added)
{
    while (added > 0 && op->ntok > 0) {
        release_one(op, op->ntok - 1);
        added--;
    }
}

uint32_t
app_activity_listen(uint32_t activity_class, uint32_t device, AppActivityHoldFn hold,
                    AppActivityReleaseFn release, void *ctx)
{
    ActSlot *slot;
    uint32_t bit;
    int i, free_slot, rc, nwhich, which[OP_MAX];

    if (hold == NULL) {
        return 0;
    }
    if (activity_class != DF_APP_ACTIVITY_STREAM
        && activity_class != DF_APP_ACTIVITY_DEVICE) {
        return 0;
    }
    bit = 0;
    if (activity_class == DF_APP_ACTIVITY_DEVICE && !letter_bit(device, &bit)) {
        return 0;
    }
    free_slot = -1;
    for (i = 0; i < ACT_MAX; i++) {
        if (!g_act[i].alive) {
            free_slot = i;
            break;
        }
    }
    if (free_slot < 0) {
        return 0;
    }
    slot = &g_act[free_slot];
    memset(slot, 0, sizeof(*slot));
    slot->alive = 1;
    slot->id = next_serial(&g_act_serial);
    slot->activity_class = activity_class;
    slot->device = activity_class == DF_APP_ACTIVITY_DEVICE ? device : 0;
    slot->hold = hold;
    slot->release = release;
    slot->ctx = ctx;
    nwhich = 0;
    for (i = 0; i < OP_MAX; i++) {
        if (!op_matches(&g_op[i], slot->activity_class, slot->device)) {
            continue;
        }
        rc = deliver_hold(slot, &g_op[i]);
        if (rc < 0) {
            while (nwhich > 0) {
                nwhich--;
                rollback_last(&g_op[which[nwhich]], 1);
            }
            slot->alive = 0;
            return 0;
        }
        if (rc > 0) {
            which[nwhich++] = i;
        }
    }
    return slot->id;
}

void
app_activity_silence(uint32_t activity)
{
    ActSlot *slot;
    int i;

    for (i = 0; i < ACT_MAX; i++) {
        if (g_act[i].id == activity && activity != 0) {
            slot = &g_act[i];
            slot->alive = 0;
            slot->hold = NULL;
            slot->release = NULL;
            slot->ctx = NULL;
            return;
        }
    }
}

int
app_activity_acquire(uint32_t reason, uint32_t activity_class, uint32_t device,
                     uint32_t *op)
{
    ActOp *rec;
    uint32_t bit;
    int i, created, added, set_stream, set_bit, rc;

    if (op == NULL) {
        return -1;
    }
    if (activity_class != DF_APP_ACTIVITY_STREAM
        && activity_class != DF_APP_ACTIVITY_DEVICE) {
        return -1;
    }
    bit = 0;
    if (activity_class == DF_APP_ACTIVITY_DEVICE && !letter_bit(device, &bit)) {
        return -1;
    }
    created = 0;
    if (*op == 0) {
        rec = NULL;
        for (i = 0; i < OP_MAX; i++) {
            if (!g_op[i].used) {
                rec = &g_op[i];
                break;
            }
        }
        if (rec == NULL) {
            return -1;
        }
        memset(rec, 0, sizeof(*rec));
        rec->used = 1;
        rec->id = next_serial(&g_op_serial);
        *op = rec->id;
        created = 1;
    } else {
        rec = find_op(*op);
        if (rec == NULL) {
            return -1;
        }
    }
    set_stream = 0;
    set_bit = 0;
    if (activity_class == DF_APP_ACTIVITY_STREAM) {
        if (rec->want_stream) {
            return 0;
        }
        rec->want_stream = 1;
        rec->stream_reason = reason;
        set_stream = 1;
    } else {
        if ((rec->device_bits & bit) != 0) {
            return 0;
        }
        rec->device_bits |= bit;
        rec->device_reason = reason;
        set_bit = 1;
    }
    added = 0;
    for (i = 0; i < ACT_MAX; i++) {
        if (!g_act[i].alive || g_act[i].activity_class != activity_class) {
            continue;
        }
        if (activity_class == DF_APP_ACTIVITY_DEVICE && g_act[i].device != device) {
            continue;
        }
        rc = deliver_hold(&g_act[i], rec);
        if (rc < 0) {
            rollback_last(rec, added);
            if (set_stream) {
                rec->want_stream = 0;
            }
            if (set_bit) {
                rec->device_bits &= ~bit;
            }
            if (created && rec->ntok == 0) {
                rec->used = 0;
                rec->id = 0;
                *op = 0;
            }
            return -1;
        }
        if (rc > 0) {
            added++;
        }
    }
    return 0;
}

void
app_activity_release_op(uint32_t op)
{
    ActOp *rec;

    rec = find_op(op);
    if (rec == NULL) {
        return;
    }
    while (rec->ntok > 0) {
        release_one(rec, 0);
    }
    rec->used = 0;
    rec->id = 0;
    rec->want_stream = 0;
    rec->device_bits = 0;
}

int
app_file_hold_begin(const char *title, const char *path, uint32_t *op)
{
    uint32_t stream_reason;
    int letter, rc;

    if (op == NULL || title == NULL) {
        return op == NULL ? -1 : 0;
    }
    if (strcmp(title, "Search") == 0) {
        stream_reason = DF_APP_HOLD_SCAN;
    } else if (strcmp(title, "Copy") == 0 || strcmp(title, "Move") == 0
               || strcmp(title, "Delete") == 0) {
        stream_reason = DF_APP_HOLD_MUTATION;
    } else {
        return 0;
    }
    rc = app_activity_acquire(stream_reason, DF_APP_ACTIVITY_STREAM, 0, op);
    if (rc != 0) {
        return -1;
    }
    if (strcmp(title, "Copy") != 0 || path == NULL) {
        return 0;
    }
    letter = fs_volume_of(path);
    if (letter == 0) {
        return 0;
    }
    rc = app_activity_acquire(DF_APP_HOLD_DEVICE, DF_APP_ACTIVITY_DEVICE,
                              (uint32_t)letter, op);
    if (rc != 0) {
        app_activity_release_op(*op);
        *op = 0;
        return -1;
    }
    return 0;
}

int
app_dialog_submit(uint32_t app, const DfAppDialogRequest *req)
{
    if (g_dialog_pending || app == 0 || req == NULL) {
        return -1;
    }
    if (req->size < sizeof(*req) || req->window == 0) {
        return -1;
    }
    if (req->kind != DF_APP_DIALOG_ALERT && req->kind != DF_APP_DIALOG_CONFIRM
        && req->kind != DF_APP_DIALOG_OPEN) {
        return -1;
    }
    g_dialog_req = *req;
    g_dialog_req.size = sizeof(g_dialog_req);
    g_dialog_req.text[sizeof(g_dialog_req.text) - 1] = '\0';
    g_dialog_req.accept[sizeof(g_dialog_req.accept) - 1] = '\0';
    g_dialog_req.cancel[sizeof(g_dialog_req.cancel) - 1] = '\0';
    g_dialog_app = app;
    g_dialog_pending = 1;
    return 0;
}

void
app_dialog_drop_window(uint32_t window)
{
    if (g_dialog_pending && g_dialog_req.window == window) {
        g_dialog_pending = 0;
    }
}

int
app_dialog_flush(AppDialogOpenFn open, uint32_t *app, uint32_t *window,
                 DfAppDialogEvent *event)
{
    DfAppDialogRequest req;
    uint32_t owner;

    if (!g_dialog_pending || open == NULL || event == NULL) {
        return 0;
    }
    req = g_dialog_req;
    owner = g_dialog_app;
    g_dialog_pending = 0;
    memset(event, 0, sizeof(*event));
    event->size = sizeof(*event);
    event->token = req.token;
    open(&req, event);
    if (app != NULL) {
        *app = owner;
    }
    if (window != NULL) {
        *window = req.window;
    }
    return 1;
}
