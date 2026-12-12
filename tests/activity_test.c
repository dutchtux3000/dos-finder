#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fs/fs.h"
#include "platform/plat.h"
#include "host/activity.h"

static int g_holds, g_releases, g_device_holds, g_bad_releases;
static int g_playing, g_paused, g_op_holds, g_op_paused, g_resumes;
static int g_opened;

void
plat_log(const char *fmt, ...)
{
    (void)fmt;
}
void
plat_log_step(unsigned long started, const char *fmt, ...)
{
    (void)started;
    (void)fmt;
}

int
fs_volume_of(const char *logical)
{
    char c;

    if (logical == NULL || logical[1] != ':') {
        return 0;
    }
    c = logical[0];
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    return (int)c;
}

static int
stream_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)activity;
    (void)token;
    (void)reason;
    g_holds++;
    return DF_APP_HANDLED;
}

static void
stream_release(void *ctx, uint32_t activity, uint32_t token)
{
    (void)ctx;
    (void)activity;
    (void)token;
    g_releases++;
}

static int
device_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)activity;
    (void)token;
    (void)reason;
    g_device_holds++;
    return DF_APP_HANDLED;
}

static void
device_release(void *ctx, uint32_t activity, uint32_t token)
{
    (void)ctx;
    (void)activity;
    (void)token;
    g_device_holds--;
}

static int
bad_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)activity;
    (void)token;
    (void)reason;
    return DF_APP_ERROR;
}

static void
bad_release(void *ctx, uint32_t activity, uint32_t token)
{
    (void)ctx;
    (void)activity;
    (void)token;
    g_bad_releases++;
}

static int
player_hold(void *ctx, uint32_t activity, uint32_t token, uint32_t reason)
{
    (void)ctx;
    (void)activity;
    (void)token;
    (void)reason;
    if (!g_playing) {
        return DF_APP_ERROR;
    }
    if (!g_paused) {
        g_paused = 1;
        g_op_paused = 1;
    }
    g_op_holds++;
    return DF_APP_HANDLED;
}

static void
player_release(void *ctx, uint32_t activity, uint32_t token)
{
    (void)ctx;
    (void)activity;
    (void)token;
    if (g_op_holds > 0) {
        g_op_holds--;
    }
    if (g_op_holds == 0 && g_op_paused) {
        g_op_paused = 0;
        g_paused = 0;
        g_resumes++;
    }
}

static int
open_alert(const DfAppDialogRequest *req, DfAppDialogEvent *event)
{
    assert(req->kind == DF_APP_DIALOG_ALERT);
    assert(strcmp(req->text, "Held") == 0);
    event->result = 1;
    event->path[0] = '\0';
    g_opened++;
    return 0;
}

static int
open_alert_and_queue(const DfAppDialogRequest *req, DfAppDialogEvent *event)
{
    DfAppDialogRequest next = *req;

    next.token = 10;
    next.window = 5;
    assert(app_dialog_submit(7, &next) == 0);
    return open_alert(req, event);
}

static void
test_nested_and_repeat(void)
{
    uint32_t stream, op1, op2;

    g_holds = 0;
    g_releases = 0;
    stream = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, stream_hold, stream_release,
                                 NULL);
    assert(stream != 0);
    op1 = 0;
    op2 = 0;
    assert(app_activity_acquire(DF_APP_HOLD_MUTATION, DF_APP_ACTIVITY_STREAM, 0, &op1)
           == 0);
    assert(app_activity_acquire(DF_APP_HOLD_MUTATION, DF_APP_ACTIVITY_STREAM, 0, &op1)
           == 0);
    assert(g_holds == 1);
    assert(app_activity_acquire(DF_APP_HOLD_SCAN, DF_APP_ACTIVITY_STREAM, 0, &op2)
           == 0);
    assert(g_holds == 2 && op1 != op2);
    app_activity_release_op(op1);
    assert(g_releases == 1);
    app_activity_release_op(op2);
    assert(g_releases == 2);
    app_activity_release_op(0);
    app_activity_silence(stream);
}

static void
test_file_policy(void)
{
    uint32_t stream, device, op;

    g_holds = 0;
    g_releases = 0;
    g_device_holds = 0;
    stream = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, stream_hold, stream_release,
                                 NULL);
    device = app_activity_listen(DF_APP_ACTIVITY_DEVICE, (uint32_t)'E', device_hold,
                                 device_release, NULL);
    assert(stream != 0 && device != 0);
    op = 0;
    assert(app_file_hold_begin("Search", "E:/SONG.TXT", &op) == 0);
    assert(g_holds == 1 && g_device_holds == 0);
    app_activity_release_op(op);
    op = 0;
    assert(app_file_hold_begin("Copy", "C:/SRC/HOLD.TXT", &op) == 0);
    assert(g_holds == 2 && g_device_holds == 0);
    app_activity_release_op(op);
    op = 0;
    assert(app_file_hold_begin("Copy", "E:/SONG.TXT", &op) == 0);
    assert(g_holds == 3 && g_device_holds == 1);
    assert(app_file_hold_begin("Copy", "E:/OTHER.TXT", &op) == 0);
    assert(g_holds == 3 && g_device_holds == 1);
    app_activity_release_op(op);
    assert(g_releases == 3 && g_device_holds == 0);
    op = 0;
    assert(app_file_hold_begin("Move", "E:/SONG.TXT", &op) == 0);
    assert(g_holds == 4 && g_device_holds == 0);
    app_activity_release_op(op);
    op = 0;
    assert(app_file_hold_begin("Delete", "E:/SONG.TXT", &op) == 0);
    assert(g_holds == 5 && g_device_holds == 0);
    app_activity_release_op(op);
    op = 0;
    assert(app_file_hold_begin("Extract", "E:/SONG.TXT", &op) == 0);
    assert(op == 0 && g_holds == 5);
    app_activity_silence(stream);
    app_activity_silence(device);
}

static void
test_failed_ack(void)
{
    uint32_t ok, bad, op;

    g_holds = 0;
    g_releases = 0;
    g_bad_releases = 0;
    ok = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, stream_hold, stream_release,
                             NULL);
    bad = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, bad_hold, bad_release, NULL);
    assert(ok != 0 && bad != 0);
    op = 0;
    assert(app_activity_acquire(DF_APP_HOLD_MUTATION, DF_APP_ACTIVITY_STREAM, 0, &op)
           == -1);
    assert(op == 0 && g_holds == 1 && g_releases == 1 && g_bad_releases == 0);
    app_activity_silence(ok);
    app_activity_silence(bad);

    g_holds = 0;
    g_releases = 0;
    g_device_holds = 0;
    ok = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, stream_hold, stream_release,
                             NULL);
    bad = app_activity_listen(DF_APP_ACTIVITY_DEVICE, (uint32_t)'E', bad_hold,
                              bad_release, NULL);
    op = 0;
    assert(app_file_hold_begin("Copy", "E:/SONG.TXT", &op) == -1);
    assert(op == 0 && g_holds == 1 && g_releases == 1 && g_device_holds == 0);
    app_activity_silence(ok);
    app_activity_silence(bad);
}

static void
test_paused_and_replacement(void)
{
    uint32_t player, op, replaced;

    g_playing = 1;
    g_paused = 1;
    g_op_holds = 0;
    g_op_paused = 0;
    g_resumes = 0;
    player = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, player_hold, player_release,
                                 NULL);
    op = 0;
    assert(app_activity_acquire(DF_APP_HOLD_MUTATION, DF_APP_ACTIVITY_STREAM, 0, &op)
           == 0);
    app_activity_release_op(op);
    assert(g_resumes == 0 && g_paused == 1 && g_op_paused == 0);

    g_paused = 0;
    op = 0;
    assert(app_activity_acquire(DF_APP_HOLD_MUTATION, DF_APP_ACTIVITY_STREAM, 0, &op)
           == 0);
    assert(g_paused == 1 && g_op_paused == 1);
    app_activity_release_op(op);
    assert(g_resumes == 1 && g_paused == 0);

    g_playing = 1;
    g_paused = 0;
    g_op_holds = 0;
    g_op_paused = 0;
    g_resumes = 0;
    op = 0;
    assert(app_activity_acquire(DF_APP_HOLD_MUTATION, DF_APP_ACTIVITY_STREAM, 0, &op)
           == 0);
    assert(g_op_holds == 1);
    app_activity_silence(player);
    g_op_holds = 0;
    g_op_paused = 0;
    g_paused = 0;
    replaced = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, player_hold,
                                   player_release, NULL);
    assert(replaced != 0 && g_op_holds == 1 && g_paused == 1);
    app_activity_release_op(op);
    assert(g_resumes == 1 && g_op_holds == 0);
    app_activity_silence(replaced);
}

static void
test_starts_held_and_dialog(void)
{
    uint32_t op, stream, ids[4];
    DfAppDialogRequest req;
    DfAppDialogEvent event;
    uint32_t app, window;
    int i;

    g_holds = 0;
    g_releases = 0;
    op = 0;
    assert(app_activity_acquire(DF_APP_HOLD_SCAN, DF_APP_ACTIVITY_STREAM, 0, &op) == 0);
    stream = app_activity_listen(DF_APP_ACTIVITY_STREAM, 0, stream_hold, stream_release,
                                 NULL);
    assert(stream != 0 && g_holds == 1);
    app_activity_release_op(op);
    assert(g_releases == 1);
    app_activity_silence(stream);

    memset(&req, 0, sizeof(req));
    req.size = sizeof(req);
    req.kind = DF_APP_DIALOG_ALERT;
    req.window = 4;
    req.token = 9;
    memcpy(req.text, "Held", 5);
    g_opened = 0;
    assert(app_dialog_submit(3, &req) == 0);
    assert(app_dialog_submit(3, &req) == -1);
    assert(g_opened == 0);
    app = 0;
    window = 0;
    memset(&event, 0, sizeof(event));
    assert(app_dialog_flush(open_alert_and_queue, &app, &window, &event) == 1);
    assert(g_opened == 1 && app == 3 && window == 4);
    assert(event.token == 9 && event.result == 1 && event.document == 0);
    assert(app_dialog_flush(open_alert, &app, &window, &event) == 1);
    assert(g_opened == 2 && app == 7 && window == 5);
    assert(event.token == 10 && event.result == 1 && event.document == 0);
    assert(app_dialog_submit(3, &req) == 0);
    app_dialog_drop_window(4);
    assert(app_dialog_flush(open_alert, &app, &window, &event) == 0);
    assert(g_opened == 2);

    for (i = 0; i < 4; i++) {
        ids[i] = 0;
        assert(
            app_activity_acquire(DF_APP_HOLD_SCAN, DF_APP_ACTIVITY_STREAM, 0, &ids[i])
            == 0);
    }
    op = 0;
    assert(app_activity_acquire(DF_APP_HOLD_SCAN, DF_APP_ACTIVITY_STREAM, 0, &op)
           == -1);
    for (i = 0; i < 4; i++) {
        app_activity_release_op(ids[i]);
    }
}

int
main(void)
{
    test_nested_and_repeat();
    test_file_policy();
    test_failed_ack();
    test_paused_and_replacement();
    test_starts_held_and_dialog();
    puts("Activity hold tests passed");
    return 0;
}
