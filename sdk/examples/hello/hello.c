#include "finder_app.h"

typedef struct HelloApp {
    const DfAppHostApiV1 *host;
    DfAppHandle app;
    DfAppWindow window;
} HelloApp;

static HelloApp hello;

static int32_t
hello_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    hello.host = host;
    hello.app = app;
    hello.window = 0;
    *state = &hello;
    return DF_APP_OK;
}

static int32_t
hello_open(void *state, const DfAppOpenRequest *request)
{
    HelloApp *instance = state;

    (void)request;
    if (instance->window) {
        return instance->host->window_raise(instance->app, instance->window);
    }
    instance->window =
        instance->host->window_create(instance->app, "Hello World", 160, 44);
    return instance->window ? DF_APP_OK : DF_APP_ERROR;
}

static void
hello_draw(void *state, DfAppWindow window, DfAppPaint paint)
{
    HelloApp *instance = state;
    const DfAppRect message = {12, 12, 136, 20};

    (void)window;
    instance->host->draw_readout(paint, &message, "Hello, world!", 0, 0);
}

static void
hello_closed(void *state, DfAppWindow window, uint32_t reason)
{
    HelloApp *instance = state;

    (void)window;
    (void)reason;
    instance->window = 0;
}

static void
hello_shutdown(void *state)
{
    /* The window is already closed and the app has no other resources. */
    (void)state;
}

const DfAppApiV1 finder_app_v1 = {
    .size = sizeof(DfAppApiV1),
    .abi_major = DF_APP_ABI_MAJOR,
    .min_host_minor = DF_APP_ABI_MINOR,
    .init = hello_init,
    .open = hello_open,
    .draw = hello_draw,
    .closed = hello_closed,
    .shutdown = hello_shutdown,
};
