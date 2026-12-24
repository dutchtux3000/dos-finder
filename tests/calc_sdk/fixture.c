#ifdef FIXTURE_EXTENDED
#define finder_app_v1 known_descriptor_layout
#endif
#include "finder_app.h"
#undef finder_app_v1
#include <string.h>
#ifdef FIXTURE_EXTENDED
#include <stdlib.h>
#endif

#define PICK_TOKEN 8u

#ifdef FIXTURE_FORBIDDEN_IMPORT
#include <stdio.h>
#endif

static const DfAppHostApiV1 *host;
static DfAppHandle app;
static DfAppWindow window;
static int loops, veto_shutdown;
static DfAppDocument picked;

#ifdef FIXTURE_EXTENDED
static int32_t
start_session(const DfAppOpenRequest *request)
{
    const char *state = "view 2";

    if (request->reason == DF_APP_LAUNCH_RESTORE) {
        state = request->saved_state;
        if (!state || strcmp(state, "view 3") != 0) return DF_APP_ERROR;
        host->log_line(app, "Fixture received restored view");
    }
    if (host->window_set_help_topic(app, window, "calc.md") != DF_APP_OK
        || host->menu_item(app, window, "View", "Change view", 1, 0, 1) != DF_APP_OK
        || host->window_set_session(app, window, request->document, state)
               != DF_APP_OK) {
        return DF_APP_ERROR;
    }
    return host->window_set_session(app, window, 0, "bad\nstate") == DF_APP_ERROR
               ? DF_APP_OK
               : DF_APP_ERROR;
}
#endif

static int32_t
fixture_init(const DfAppHostApiV1 *services, DfAppHandle owner, void **state)
{
#ifdef FIXTURE_INIT_FAIL
    DfAppActivityDesc stream = {sizeof(stream), DF_APP_ACTIVITY_STREAM, 0};
    DfAppActivityDesc device = {sizeof(device), DF_APP_ACTIVITY_DEVICE, 'D'};
    DfAppActivity stream_id, device_id;
#endif
#ifdef FIXTURE_FORBIDDEN_IMPORT
    puts("Finder must reject this import before init");
#endif
    host = services;
    app = owner;
    *state = 0;
#ifdef FIXTURE_EXTENDED
    if (services->size < sizeof(*services) || services->session_enable(owner) != 0)
        return DF_APP_ERROR;
    *state = calloc(20, 1024);
    if (!*state) return DF_APP_ERROR;
#endif
#ifdef FIXTURE_INIT_FAIL
    stream_id = services->activity_register(owner, &stream);
    device_id = services->activity_register(owner, &device);
    if (stream_id != 0 && device_id != 0) {
        services->log_line(owner, "Fixture registered stream and device in init");
    }
    return DF_APP_ERROR;
#else
    return DF_APP_OK;
#endif
}

static int32_t
fixture_open(void *state, const DfAppOpenRequest *request)
{
    char resource[2], saved[2];
    uint32_t file;
    int32_t bytes, present;

    (void)state;
    (void)request;
    file = host->resource_open(app, "DEMO.TXT");
    if (!file) return DF_APP_ERROR;
    bytes = host->resource_read(app, file, resource, sizeof(resource));
    host->resource_close(app, file);
    if (bytes != 1) return DF_APP_ERROR;

    /* The sound suite stages this fixture with a one-byte playback request. */
    if (resource[0] == 'X' || resource[0] == 'Y') {
        int32_t got, rc;

        rc = host->audio_open(app, 22050, 1, 16, 512, &got);
        if (resource[0] == 'X') {
            if (rc != DF_APP_AUDIO_BUSY || got != 0) return DF_APP_ERROR;
            host->audio_pause(app);
            host->audio_resume(app);
            host->audio_silence(app);
            host->audio_close(app);
            return !host->audio_ready(app) && host->audio_drain(app) < 0
                           && host->audio_write(app, "xx", 2) < 0
                       ? DF_APP_OK
                       : DF_APP_ERROR;
        }
        if (rc != DF_APP_OK || got <= 0) return DF_APP_ERROR;
        /* Deliberately leave the device open on shutdown. */
        window = host->window_create(app, "Audio owner", 112, 52);
        return window ? DF_APP_OK : DF_APP_ERROR;
    }
    present = host->settings_get(app, "value", saved, sizeof(saved));
    if (present < 0 || (present == 1 && saved[0] != resource[0])) return DF_APP_ERROR;
    resource[1] = 0;
    if (host->settings_set(app, "value", resource) != DF_APP_OK
        || host->settings_commit(app) != DF_APP_OK) {
        return DF_APP_ERROR;
    }
    if (window) return host->window_raise(app, window);
    window = host->window_create(app, "SDK Fixture", 112, 52);
    if (!window) return DF_APP_ERROR;
#ifdef FIXTURE_EXTENDED
    if (request->document && start_session(request) != DF_APP_OK) {
        return DF_APP_ERROR;
    }
#endif
    loops = 0;
    return host->schedule_work(app, 7, 0, DF_APP_WORK_NORMAL);
}

static int32_t
fixture_event(void *state, const DfAppEvent *event)
{
    DfAppDialogRequest request;
    const DfAppDialogEvent *result;
    const DfAppKey *key;

    (void)state;
#ifdef FIXTURE_EXTENDED
    if (event->window == window && event->kind == DF_APP_EVENT_COMMAND) {
        return host->window_set_session(app, window, 0, "view 3") == DF_APP_OK
                   ? DF_APP_HANDLED
                   : DF_APP_ERROR;
    }
    if (event->window == window && event->kind == DF_APP_EVENT_DOCUMENT_MOVED
        && event->payload_size >= sizeof(DfAppDocumentMove)) {
        const DfAppDocumentMove *move = event->payload;

        if (strcmp(move->previous_path, "C:/SDK.TXT") == 0
            && strcmp(move->path, "C:/RENAMED.TXT") == 0) {
            host->log_line(app, "Fixture received document rename");
        }
        return DF_APP_HANDLED;
    }
#endif
    if (event->window != window || event->payload == NULL) return DF_APP_UNHANDLED;
    if (event->kind == DF_APP_EVENT_KEY && event->payload_size >= sizeof(*key)) {
        key = event->payload;
        if (key->key == 'v' || key->key == 'a') {
            veto_shutdown = key->key == 'v';
            return DF_APP_HANDLED;
        }
        if (key->key != 'o') return DF_APP_UNHANDLED;
        memset(&request, 0, sizeof(request));
        request.size = sizeof(request);
        request.kind = DF_APP_DIALOG_OPEN;
        request.window = window;
        request.token = PICK_TOKEN;
        return host->dialog_request(app, &request) == DF_APP_OK ? DF_APP_HANDLED
                                                                : DF_APP_ERROR;
    }
    if (event->kind != DF_APP_EVENT_DIALOG || event->payload_size < sizeof(*result)) {
        return DF_APP_UNHANDLED;
    }
    result = event->payload;
    if (result->size < sizeof(*result) || result->token != PICK_TOKEN) {
        return DF_APP_UNHANDLED;
    }
    if (result->result == 0 && result->document == 0 && result->path[0] == '\0') {
        host->log_line(app, "Fixture picker cancelled without a document");
        return DF_APP_HANDLED;
    }
    if (result->result != 1 || result->document == 0 || result->path[0] == '\0'
        || host->document_retain(app, result->document) != DF_APP_OK) {
        return DF_APP_ERROR;
    }
    if (picked != 0) {
        host->document_release(app, picked);
    }
    picked = result->document;
    if (host->schedule_work(app, PICK_TOKEN, 0, DF_APP_WORK_NORMAL) != DF_APP_OK) {
        host->document_release(app, picked);
        picked = 0;
        return DF_APP_ERROR;
    }
    return DF_APP_HANDLED;
}

static void
read_picked_document(void)
{
    DfAppDocumentInfo info;
    uint32_t reader;
    char byte;

    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (host->document_info(app, picked, &info) == DF_APP_OK
        && (strcmp(info.name, "PICK.TXT") == 0 || strcmp(info.name, "pick.txt") == 0)
        && info.size_bytes == 1) {
        reader = host->document_open_read(app, picked);
        if (reader != 0) {
            if (host->document_read(app, reader, &byte, 1) == 1) {
                if (info.source == DF_APP_SOURCE_LOCAL && byte == 'L') {
                    host->log_line(app, "Fixture read local picker document");
                } else if (info.source == DF_APP_SOURCE_ZIP && byte == 'Z') {
                    host->log_line(app, "Fixture read ZIP picker document");
                }
            }
            host->document_close(app, reader);
        }
    }
    host->document_release(app, picked);
    picked = 0;
}

static void
fixture_loop(void *state, const DfAppWorkEvent *work)
{
    (void)state;
    if (work->token == PICK_TOKEN && picked != 0) {
        read_picked_document();
    }
    if (work->token == 7 && ++loops == 1) {
        host->schedule_work(app, 7, 0, DF_APP_WORK_NORMAL);
    }
}

static int32_t
fixture_can_close(void *state, DfAppWindow closing, uint32_t reason)
{
    (void)state;
    if (closing != window || reason != DF_APP_CLOSE_SHUTDOWN) return DF_APP_CLOSE_ALLOW;
    if (veto_shutdown) {
        host->log_line(app, "Fixture vetoed shutdown");
        return DF_APP_CLOSE_CANCEL;
    }
    host->log_line(app, "Fixture approved shutdown");
    return DF_APP_CLOSE_ALLOW;
}

static void
fixture_closed(void *state, DfAppWindow closing, uint32_t reason)
{
    (void)state;
    if (closing == window && reason == DF_APP_CLOSE_SHUTDOWN) {
        host->log_line(app, "Fixture closed for shutdown");
    }
}

static void
fixture_shutdown(void *state)
{
#ifdef FIXTURE_EXTENDED
    free(state);
#else
    (void)state;
#endif
    if (picked != 0) {
        host->document_release(app, picked);
    }
    picked = 0;
    window = 0;
}

#ifndef FIXTURE_ABI
#define FIXTURE_ABI DF_APP_ABI_MAJOR
#endif

#define FIXTURE_CALLBACKS \
    fixture_init, fixture_open, fixture_event, 0, fixture_loop, \
    fixture_can_close, fixture_closed, fixture_shutdown

#ifdef FIXTURE_EXTENDED
typedef struct {
    DfAppApiV1 api;
    uint32_t optional_tail;
} ExtendedDescriptor;

const ExtendedDescriptor finder_app_v1 = {
    {sizeof(ExtendedDescriptor), FIXTURE_ABI, 1, FIXTURE_CALLBACKS}, 0};
#else
const DfAppApiV1 finder_app_v1 = {sizeof(DfAppApiV1), FIXTURE_ABI, 0,
                                  FIXTURE_CALLBACKS};
#endif
