#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <mgrxkeys.h>
#include "apps/help/topics.h"
#include "apps/kyushiki/internal.h"
#include "apps/kyushiki/kyu_proto.h"
#include "host/app_module.h"
#include "host/app_storage.h"
#include "net/curl_use.h"
#include "platform/plat.h"
#include "platform/plat_input.h"
#include "platform/plat_clip.h"
#include "platform/plat_memory.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/window.h"
#include "ui/finderui.h"
#include "fixtures/kyushiki/pics.h"

#define KYU_ID "KYUSHIKI.APP"

static FILE *report;
static int checks, failures;
static char large_slice[32768];
static size_t large_slice_size;
static int image_request, keys_request, slices, key_posts, password_page, request_delay;
static int keys_fail;
static int page_requests, refresh_test, refresh_fail;
static char page_url[KYU_URL_N];
static char keys_body[32], keys_tail[4];
static size_t keys_size;
static int slice_scroll_y;
static int count_paint, color_maps, scanlines, widest_scanline;
static char *slice_body;
static size_t slice_size;
static size_t slice_padding;
static curl_write_callback write_body;
static void *write_data;
static struct curl_slist header;
static curl_xferinfo_callback transfer_progress;
static void *transfer_data;
static int speed_request, speed_requests, speed_abort, speed_unavailable;
static int speed_capture, speed_captures;
static int speed_setup_prompts, speed_results, speed_errors, speed_run, speed_apply;
static char speed_url[KYU_URL_N], speed_accept[32], speed_result[UI_MSG_N];

/* One black pixel in each format, so capture and decoder tests need no server. */
static const unsigned char speed_png[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48,
    0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00, 0x00,
    0x00, 0x3a, 0x7e, 0x9b, 0x55, 0x00, 0x00, 0x00, 0x0a, 0x49, 0x44, 0x41, 0x54, 0x78,
    0xda, 0x63, 0x60, 0x00, 0x00, 0x00, 0x02, 0x00, 0x01, 0xe5, 0x27, 0xde, 0xfc, 0x00,
    0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
};
static const unsigned char speed_jpeg[] = {
    0xff, 0xd8, 0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x00,
    0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0xff, 0xdb, 0x00, 0x43, 0x00, 0x08, 0x06, 0x06,
    0x07, 0x06, 0x05, 0x08, 0x07, 0x07, 0x07, 0x09, 0x09, 0x08, 0x0a, 0x0c, 0x14, 0x0d,
    0x0c, 0x0b, 0x0b, 0x0c, 0x19, 0x12, 0x13, 0x0f, 0x14, 0x1d, 0x1a, 0x1f, 0x1e, 0x1d,
    0x1a, 0x1c, 0x1c, 0x20, 0x24, 0x2e, 0x27, 0x20, 0x22, 0x2c, 0x23, 0x1c, 0x1c, 0x28,
    0x37, 0x29, 0x2c, 0x30, 0x31, 0x34, 0x34, 0x34, 0x1f, 0x27, 0x39, 0x3d, 0x38, 0x32,
    0x3c, 0x2e, 0x33, 0x34, 0x32, 0xff, 0xc0, 0x00, 0x0b, 0x08, 0x00, 0x01, 0x00, 0x01,
    0x01, 0x01, 0x11, 0x00, 0xff, 0xc4, 0x00, 0x14, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0xff, 0xc4,
    0x00, 0x14, 0x10, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xda, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00,
    0x3f, 0x00, 0x3f, 0xbf, 0xff, 0xd9,
};

static void check(int ok, const char *label);

int __wrap_finder_curl_acquire(const CurlApi **out);
void __wrap_finder_curl_release(void);
GrColor __real_GrAllocColor(int r, int g, int b);
GrColor __wrap_GrAllocColor(int r, int g, int b);
void __real_GrPutScanline(int x1, int x2, int y, const GrColor *colors, GrColor op);
void __wrap_GrPutScanline(int x1, int x2, int y, const GrColor *colors, GrColor op);

GrColor
__wrap_GrAllocColor(int r, int g, int b)
{
    if (count_paint) {
        color_maps++;
    }
    return __real_GrAllocColor(r, g, b);
}

void
__wrap_GrPutScanline(int x1, int x2, int y, const GrColor *colors, GrColor op)
{
    if (count_paint) {
        scanlines++;
        if (x2 - x1 + 1 > widest_scanline) {
            widest_scanline = x2 - x1 + 1;
        }
    }
    __real_GrPutScanline(x1, x2, y, colors, op);
}

static CURL *
mock_init(void)
{
    transfer_progress = NULL;
    speed_accept[0] = '\0';
    return (CURL *)&header;
}

static void
mock_cleanup(CURL *easy)
{
    (void)easy;
}

static CURLcode
mock_setopt(CURL *easy, CURLoption option, ...)
{
    va_list args;

    (void)easy;
    va_start(args, option);
    if (option == CURLOPT_URL) {
        const char *url, *y;

        url = va_arg(args, const char *);
        image_request = strstr(url, "/img/") != NULL;
        keys_request = strstr(url, "/keys") != NULL;
        speed_request =
            strstr(url, "/archaic-test?") != NULL || strstr(url, "/img/speed-") != NULL;
        speed_capture = ui_get()->progress_open && strstr(url, "Fn=St") != NULL;
        if (!image_request && !keys_request && !speed_request && !speed_capture) {
            snprintf(page_url, sizeof(page_url), "%s", url);
        }
        if (speed_request || speed_capture) {
            snprintf(speed_url, sizeof(speed_url), "%s", url);
        }
        y = image_request ? strstr(url, "?y=") : NULL;
        if (y != NULL) {
            sscanf(y + 3, "%d", &slice_scroll_y);
        }
    } else if (option == CURLOPT_POSTFIELDS) {
        const char *body;

        body = va_arg(args, const void *);
        keys_size = strlen(body);
        snprintf(keys_body, sizeof(keys_body), "%s", body);
        snprintf(keys_tail, sizeof(keys_tail), "%s",
                 keys_size >= 3 ? body + keys_size - 3 : body);
    } else if (option == CURLOPT_WRITEFUNCTION) {
        write_body = (curl_write_callback)va_arg(args, const void *);
    } else if (option == CURLOPT_WRITEDATA) {
        write_data = (void *)va_arg(args, const void *);
    } else if (option == CURLOPT_XFERINFOFUNCTION) {
        transfer_progress = (curl_xferinfo_callback)va_arg(args, const void *);
    } else if (option == CURLOPT_XFERINFODATA) {
        transfer_data = (void *)va_arg(args, const void *);
    }
    va_end(args);
    return CURLE_OK;
}

static CURLcode
mock_getinfo(CURL *easy, CURLINFO info, ...)
{
    va_list args;

    (void)easy;
    if (info != CURLINFO_RESPONSE_CODE) {
        return CURLE_UNKNOWN_OPTION;
    }
    va_start(args, info);
    *va_arg(args, long *) =
        (speed_request || speed_capture) && speed_unavailable ? 404 : 200;
    va_end(args);
    return CURLE_OK;
}

static CURLcode
mock_speed_test(void)
{
    static const char *const accept[KYU_TYPE_COUNT] = {"image/x-ab8",  "image/x-abm",
                                                       "image/x-abm3", "image/gif",
                                                       "image/png",    "image/jpeg"};
    UiState *ui;
    unsigned long step;
    const unsigned char *body;
    size_t size;

    ui = ui_get();
    step = (unsigned long)speed_requests % KYU_TYPE_COUNT;
    speed_requests++;
    check(ui->progress_open && ui->progress.done == step
              && ui->progress.total == KYU_TYPE_COUNT,
          "speed test advances the visible progress bar for each format");
    check(strcmp(speed_accept, accept[step]) == 0
              && (step < KYU_TYPE_PNG ? strstr(speed_url, "?w=") != NULL
                                      : strstr(speed_url, "?y=0&h=") != NULL),
          "speed test requests the expected image type and slice");
    if (speed_abort) {
        GrEventParEnqueue(GREV_KEY, GrKey_Escape, GRKEY_KEYCODE, 0, 0);
    }
    if (transfer_progress != NULL && transfer_progress(transfer_data, 10, 0, 0, 0)) {
        return CURLE_ABORTED_BY_CALLBACK;
    }
    if (speed_unavailable) return CURLE_OK;
    body = kyu_fix_abm3;
    size = sizeof(kyu_fix_abm3);
    if (step != (speed_apply ? KYU_TYPE_JPEG : KYU_TYPE_PNG)) {
        plat_pause_ms(100);
    }
    if (step == KYU_TYPE_ABM) {
        body = kyu_fix_abm;
        size = sizeof(kyu_fix_abm);
    } else if (step == KYU_TYPE_GIF) {
        body = (const unsigned char *)"GIF89a bad image";
        size = strlen((const char *)body);
    } else if (step == KYU_TYPE_PNG) {
        body = speed_png;
        size = sizeof(speed_png);
    } else if (step == KYU_TYPE_JPEG) {
        body = speed_jpeg;
        size = sizeof(speed_jpeg);
    }
    /* AB8 gets a fallback. */
    return write_body((char *)body, 1, size, write_data) == size ? CURLE_OK
                                                                 : CURLE_WRITE_ERROR;
}

static CURLcode
mock_perform(CURL *easy)
{
    static char page[] =
        "<a href=\"/map/test\"><img ismap src=\"/img/test\" "
        "height=\"480\"></a>"
        "<input type=\"hidden\" name=\"url\" value=\"http://site.test/\">";
    static char refreshed[] =
        "<a href=\"/map/fresh\"><img ismap src=\"/img/fresh\" height=\"480\"></a>"
        "<input type=\"hidden\" name=\"url\" value=\"http://site.test/\">";
    static char password[] = "<a href=\"/map/test\"><img ismap src=\"/img/test\" "
                             "height=\"480\"></a>"
                             "<input type=\"hidden\" name=\"kb\" value=\"password\">";
    static char png_page[] = "<img ismap src=\"/img/speed-png\" height=\"480\">";
    static char jpeg_page[] = "<img ismap src=\"/img/speed-jpg\" height=\"480\">";
    static char padding[16 * 1024];
    char *body;
    size_t size, sent;

    (void)easy;
    if (speed_request) return mock_speed_test();
    if (speed_capture) {
        speed_captures++;
        check(strstr(speed_url, "&w=") != NULL && strstr(speed_url, "&h=") != NULL
                  && strstr(speed_url, "&sl=1") != NULL
                  && strstr(speed_url, "url=") == NULL
                  && (strstr(speed_url, "&t=png") != NULL
                      || strstr(speed_url, "&t=jpg&z=1.0&q=75") != NULL),
              "PNG and JPEG capture the current WRP page at the configured size");
        body = strstr(speed_url, "&t=png") != NULL ? png_page : jpeg_page;
        size = strlen(body);
        return write_body(body, 1, size, write_data) == size ? CURLE_OK
                                                             : CURLE_WRITE_ERROR;
    }
    if (keys_request) {
        key_posts++;
        return keys_fail ? CURLE_COULDNT_CONNECT : CURLE_OK;
    }
    if (request_delay) {
        plat_pause_ms(request_delay);
    }
    if (image_request) {
        slices++;
    } else {
        page_requests++;
        if (refresh_test && refresh_fail) return CURLE_COULDNT_CONNECT;
    }
    body = page;
    if (image_request) {
        body = slice_body;
    } else if (password_page) {
        body = password;
    } else if (refresh_test && strstr(page_url, "Fn=St") != NULL) {
        body = refreshed;
    }
    size = image_request ? slice_size : strlen(body);
    if (write_body(body, 1, size, write_data) != size) return CURLE_WRITE_ERROR;
    if (image_request) {
        for (sent = 0; sent < slice_padding; sent += sizeof(padding)) {
            if (write_body(padding, 1, sizeof(padding), write_data)
                != sizeof(padding)) {
                return CURLE_WRITE_ERROR;
            }
        }
    }
    return CURLE_OK;
}

static struct curl_slist *
mock_header_add(struct curl_slist *list, const char *line)
{
    (void)list;
    if (strncmp(line, "Accept: ", 8) == 0) {
        snprintf(speed_accept, sizeof(speed_accept), "%s", line + 8);
    }
    return &header;
}

static void
mock_header_free(struct curl_slist *list)
{
    (void)list;
}

int
__wrap_finder_curl_acquire(const CurlApi **out)
{
    static const CurlApi api = {.easy_init = mock_init,
                                .easy_cleanup = mock_cleanup,
                                .easy_setopt = mock_setopt,
                                .easy_getinfo = mock_getinfo,
                                .easy_perform = mock_perform,
                                .slist_append = mock_header_add,
                                .slist_free_all = mock_header_free};

    *out = &api;
    return 0;
}

void
__wrap_finder_curl_release(void)
{
}

static void
check(int ok, const char *label)
{
    checks++;
    if (!ok) {
        failures++;
    }
    fprintf(report, "%s %s\n", ok ? "OK" : "FAIL", label);
    fflush(report);
}

static void
dismiss_alert(void)
{
    UiState *ui;
    GrEvent ev;

    ui = ui_get();
    if (!ui->dialog_open) return;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p2 = GRKEY_KEYCODE;
    if (strcmp(ui->dialog.btn_right, "Run test") == 0) {
        speed_setup_prompts++;
        ev.p1 = speed_run ? GrKey_Return : GrKey_Escape;
    } else if (strcmp(ui->dialog.btn_left, "Keep current") == 0) {
        speed_results++;
        snprintf(speed_result, sizeof(speed_result), "%s", ui->dialog.message);
        ev.p1 = speed_apply ? GrKey_Return : GrKey_Escape;
    } else {
        if (strncmp(ui->dialog.message, "Cannot test image speed.", 24) == 0) {
            speed_errors++;
        }
        ui->dialog_open = 0;
        return;
    }
    ui_dialog_handle_key(&ev);
}

static long
wake_now(long until)
{
    (void)until;
    return GrMsecTime();
}

static void
type_key_with_modifiers(int key, int modifiers)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = key;
    ev.p2 = GRKEY_KEYCODE;
    ev.kbstat = modifiers;
    ui_dispatch(&ev);
}

static void
type_key(int key)
{
    type_key_with_modifiers(key, 0);
}

static void
pointer(int x, int y, int button)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = button;
    ev.p2 = x;
    ev.p3 = y;
    ui_dispatch(&ev);
}

static void
pointer_move(int x, int y)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MMOVE;
    ev.p2 = x;
    ev.p3 = y;
    ui_dispatch(&ev);
}

static int
find_titled(const char *title, UiWindowKind kind)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == kind
            && strcmp(ui->windows[i].title, title) == 0) {
            return i;
        }
    }
    return -1;
}

static int
count_titled(const char *title, UiWindowKind kind)
{
    UiState *ui;
    int i, n;

    ui = ui_get();
    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == kind
            && strcmp(ui->windows[i].title, title) == 0) {
            n++;
        }
    }
    return n;
}

static UiMenuItem *
menu_command(UiMenu *menu, int cmd)
{
    int i;

    if (menu == NULL) {
        return NULL;
    }
    for (i = 0; i < menu->nitems; i++) {
        if (menu->items[i].command == cmd) {
            return &menu->items[i];
        }
    }
    return NULL;
}

static UiMenu *
menu_named(const char *title)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < ui->nmenus; i++) {
        if (strcmp(ui->menus[i].title, title) == 0) {
            return &ui->menus[i];
        }
    }
    return NULL;
}

static void
open_finder_settings_from_menu(void)
{
    UiMenu *df;
    UiMenuItem *settings, *row;

    menus_apply_front();
    df = &ui_get()->menus[0];
    settings = menu_command(df, CMD_SETTINGS);
    check(settings != NULL && !settings->disabled, "DF > Settings is enabled");
    if (settings == NULL || settings->disabled) return;

    pointer(UI_MENU_PAD_X + 1, 4, GRMOUSE_LB_PRESSED);
    pointer(UI_MENU_PAD_X + 1, 4, GRMOUSE_LB_RELEASED);
    type_key(GrKey_Home);
    for (row = df->items; row < settings; row++) {
        if (!row->separator && !row->disabled) {
            type_key(GrKey_Down);
        }
    }
    type_key(GrKey_Return);
}

static void
test_finder_settings(int kyushiki_settings)
{
    UiState *ui;
    int finder_settings;

    ui = ui_get();
    open_finder_settings_from_menu();
    finder_settings = ui_window_front();
    check(finder_settings >= 0 && finder_settings != kyushiki_settings
              && ui->windows[finder_settings].context_tag == HELP_SETTINGS
              && count_titled("Settings", UI_WK_DIALOG) == 2,
          "DF > Settings opens Finder Settings alongside Kyushiki Settings");
    if (finder_settings < 0
        || ui->windows[finder_settings].context_tag != HELP_SETTINGS) {
        return;
    }

    ui_window_raise(kyushiki_settings);
    open_finder_settings_from_menu();
    check(ui_window_front() == finder_settings
              && count_titled("Settings", UI_WK_DIALOG) == 2,
          "DF > Settings raises the existing Finder Settings window");

    type_key(GrKey_Escape);
    check(ui_window_front() == kyushiki_settings
              && count_titled("Settings", UI_WK_DIALOG) == 1,
          "closing Finder Settings returns to Kyushiki Settings");
}

static void
close_page(int slot)
{
    if (slot >= 0) {
        ui_close_window(slot);
    }
    app_module_collect();
}

static int
stb_loads(void)
{
    FILE *log;
    char line[256];
    int loads;

    log = fopen("KYUAPP.LOG", "r");
    if (log == NULL) return -1;
    loads = 0;
    while (fgets(line, sizeof(line), log) != NULL) {
        if (strstr(line, "/PIC/STB.DXE:") != NULL
            && strstr(line, "image bytes") != NULL) {
            loads++;
        }
    }
    fclose(log);
    return loads;
}

static void
test_slice_repaint(UiWindow *doc)
{
    UiMenu *options;
    GrColor pixel;
    int x, y, w, h, requests;

    ui_frame();
    ui_window_scroll_rect(doc, &x, &y, &w, &h);
    x += 16;
    y += 16;
    pixel = GrPixel(x + 2, y + 1);
    requests = slices;
    color_maps = scanlines = widest_scanline = 0;
    count_paint = 1;
    ui_clip_push(x, y, x + 12, y + 4);
    doc->draw_content(doc);
    ui_clip_pop();
    count_paint = 0;
    check(scanlines == 5 && widest_scanline == 13,
          "a small repaint processes only the clipped image rows and columns");
    check(color_maps == 0 && slices == requests && GrPixel(x + 2, y + 1) == pixel,
          "a small repaint reuses the loaded colors and preserves the page pixels");
    options = menu_named("Options");
    check(options != NULL, "the Options menu is available over the loaded page");
    if (options != NULL) {
        color_maps = scanlines = widest_scanline = 0;
        count_paint = 1;
        ui_menu_open((int)(options - ui_get()->menus));
        ui_frame();
        count_paint = 0;
        check(scanlines > 0 && widest_scanline < w && slices == requests,
              "opening the menu repaints only the covered strip from mapped pixels");
        ui_menu_close();
        ui_frame();
    }
}

static void
test_slice_memory(UiWindow *doc)
{
    static unsigned char small_slice[] = {
        'G', 'I',  'F', '8', '9', 'a', 1, 0, 1, 0, 0x80, 0, 0, 0,    0, 0, 255, 255,
        255, 0x2c, 0,   0,   0,   0,   1, 0, 1, 0, 0,    2, 2, 0x44, 1, 0, 0x3b};
    FILE *fixture;
    unsigned long long before, large, small;
    unsigned long used_before, used_after;
    int loads_before;

    fixture = fopen("VIEW.PNG", "rb");
    check(fixture != NULL, "open a PNG fixture for the WRP slice");
    if (fixture == NULL) return;
    large_slice_size = fread(large_slice, 1, sizeof(large_slice), fixture);
    check(feof(fixture) && large_slice_size > 0, "read the full PNG fixture");
    fclose(fixture);
    loads_before = stb_loads();
    before = plat_block_direct_bytes();
    slice_body = large_slice;
    slice_size = large_slice_size;
    menus_handle_command(CMD_KYU_GO);
    large = plat_block_direct_bytes();
    check(slices == 1 && large >= before + 640ull * 480 * 4
              && large < before + 640ull * 480 * 4 + 128 * 1024,
          "the first PNG retains one page-backed raster and its decoder");
    test_slice_repaint(doc);
    menus_handle_command(CMD_KYU_RELOAD);
    check(slices == 2 && plat_block_direct_bytes() == large,
          "replacing a view does not accumulate raster pages");
    slice_size = 8;
    menus_handle_command(CMD_KYU_RELOAD);
    check(slices == 3 && plat_block_direct_bytes() == large,
          "a truncated PNG leaves the previous view allocated");
    slice_body = (char *)small_slice;
    slice_size = sizeof(small_slice);
    menus_handle_command(CMD_KYU_RELOAD);
    small = plat_block_direct_bytes();
    check(slices == 4 && small > before && small < before + 128 * 1024,
          "a valid GIF replaces the previous PNG and releases its raster pages");
    slice_body = large_slice;
    slice_size = large_slice_size;
    menus_handle_command(CMD_KYU_RELOAD);
    check(slices == 5 && plat_block_direct_bytes() == large,
          "a PNG can replace the GIF using the same decoder");
    /* A large response with the same decoded raster isolates HTTP storage. */
    plat_mem_info(NULL, &used_before);
    slice_padding = 4 * 1024 * 1024 - 64 * 1024;
    menus_handle_command(CMD_KYU_RELOAD);
    slice_padding = 0;
    plat_mem_info(NULL, &used_after);
    fprintf(report, "Large response settled memory: %lu -> %lu KiB\n", used_before,
            used_after);
    check(slices == 6 && plat_block_direct_bytes() == large
              && used_after <= used_before + 256,
          "releasing a large HTTP response returns its DOS allocation");
    slice_padding = 4 * 1024 * 1024;
    menus_handle_command(CMD_KYU_RELOAD);
    slice_padding = 0;
    plat_mem_info(NULL, &used_after);
    check(slices == 7 && plat_block_direct_bytes() == large
              && used_after <= used_before + 256,
          "an oversized response returns its buffer and leaves the raster in place");
    check(stb_loads() == loads_before + 1, "all PNG and GIF slices share one STB load");
    slice_body = (char *)small_slice;
    slice_size = sizeof(small_slice);
}

static int
footer_text(UiWindow *doc, const char *label, int align_right)
{
    const GrFont *font;
    const unsigned char *glyph;
    int x, y, w, h, i, col, row;

    ui_frame();
    ui_window_scroll_rect(doc, &x, &y, &w, &h);
    x += align_right ? w - 4 - 6 * (int)strlen(label) : 4;
    y += h + (doc->fixed_bottom - 8) / 2;
    font = &GrFont_PC6x8;
    for (i = 0; label[i] != '\0'; i++) {
        glyph = (const unsigned char *)GrFontCharBitmap(font, label[i]);
        for (row = 0; row < 8; row++) {
            for (col = 0; col < 6; col++) {
                if (GrPixel(x + i * 6 + col, y + row)
                    != ((glyph[row] & (0x80 >> col)) ? GrBlack() : GrWhite())) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static void
wait_for_work(int ms)
{
    plat_pause_ms(ms);
    app_module_tick(DF_APP_WORK_NORMAL, (unsigned long)GrMsecTime());
}

static void
test_display_change(UiWindow *doc)
{
    int bpp, requests;

    slice_body = large_slice;
    slice_size = large_slice_size;
    menus_handle_command(CMD_KYU_RELOAD);
    bpp = finder_bpp_label(finder_screen_bpp());
    requests = slices;
    check(app_set_video(640, 480, bpp == 8 ? 4 : 8) == FINDER_TRUE,
          "switch display depth with a color page open");
    ui_frame();
    wait_for_work(500);
    check(slices == requests + 1 && footer_text(doc, "Done in ", 0),
          "the page is remapped after the display palette changes");
    check(app_set_video(640, 480, bpp) == FINDER_TRUE,
          "restore the original display depth");
    ui_frame();
    wait_for_work(500);
    check(slices == requests + 2 && footer_text(doc, "Done in ", 0),
          "the page is remapped again after restoring the depth");
}

static void
test_indexed_repaint(UiWindow *doc)
{
    /* A black AB8 slice, with one palette entry and one 63-pixel run. */
    static char indexed_slice[] = {'A', 'B', '8', '1', 0, 8, 0,   8,
                                   0,   0,   0,   0,   0, 0, 0x7e};
    int x, y, w, h;

    slice_body = indexed_slice;
    slice_size = sizeof(indexed_slice);
    menus_handle_command(CMD_KYU_RELOAD);
    ui_frame();
    ui_window_scroll_rect(doc, &x, &y, &w, &h);
    count_paint = 1;
    color_maps = scanlines = widest_scanline = 0;
    ui_clip_push(x, y, x + 3, y + 3);
    doc->draw_content(doc);
    ui_clip_pop();
    count_paint = 0;
    check(color_maps == 0 && scanlines == 4 && widest_scanline == 4
              && GrPixel(x, y) == GrBlack() && GrPixel(x + 8, y) == GrWhite(),
          "AB8 repaints from its mapped palette and clips to the dirty region");
    ui_set_dark(1);
    ui_invalidate_window(doc);
    ui_frame();
    check(GrPixel(x, y) == ui_hw_black() && GrPixel(x + 8, y) == ui_hw_white(),
          "dark mode preserves the AB8 palette and viewport background");
    ui_set_dark(0);
    ui_invalidate_window(doc);
    ui_frame();
}

static void
test_live_scroll(UiWindow *doc)
{
    /* A black ABM slice, 8 pixels wide by 128 rows. */
    static char black_slice[] = {
        'A', 'B', 'M', '1', 0, 8, 0, 128, 1, 0, 0, (char)0xff, (char)0xbe, (char)0xbf};
    int x, y, w, h, vx, vy, vh, track, thumb, top_grab, bottom_grab, requests;

    slice_body = black_slice;
    slice_size = sizeof(black_slice);
    ui_set_live_scroll(1);
    menus_handle_command(CMD_KYU_RELOAD);
    ui_window_scroll_rect(doc, &x, &y, &w, &h);
    ui_vscroll_rect(doc, &vx, &vy, &vh);
    track = vh - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, h, doc->content_h);
    top_grab = vy + UI_ARROW + thumb / 2;
    bottom_grab = top_grab + track - thumb;
    requests = slices;
    ui_frame();
    check(GrPixel(x + 2, y + 127) == GrBlack() && GrPixel(x + 2, y + 128) == GrWhite(),
          "the scroll fixture has a visible bottom edge");
    ui_set_dark(1);
    ui_invalidate_window(doc);
    ui_frame();
    check(ui_color_black() != ui_hw_black()
              && GrPixel(x + 2, y + 127) == ui_color_black()
              && GrPixel(x + 2, y + 128) == ui_hw_white(),
          "ABM uses theme ink and the viewport keeps hardware white in dark mode");
    ui_set_dark(0);
    ui_invalidate_window(doc);
    ui_frame();

    pointer(vx + 2, top_grab, GRMOUSE_LB_PRESSED);
    pointer_move(vx + 2, top_grab + 20);
    ui_frame();
    check(doc->scroll_y > 0 && doc->scroll_y < 128 && GrPixel(x + 2, y) == GrBlack()
              && GrPixel(x + 2, y + 127 - doc->scroll_y) == GrBlack()
              && GrPixel(x + 2, y + 128 - doc->scroll_y) == GrWhite(),
          "the cached slice moves up and exposes white below");
    pointer_move(vx + 2, bottom_grab);
    ui_frame();
    wait_for_work(500);
    check(doc->scroll_y >= 128 && GrPixel(x + 2, y) == GrWhite() && slices == requests,
          "scrolling beyond the cached slice leaves white and defers the request");
    pointer(vx + 2, bottom_grab, GRMOUSE_LB_RELEASED);
    wait_for_work(500);
    ui_frame();
    requests++;
    check(slices == requests && slice_scroll_y == doc->scroll_y
              && GrPixel(x + 2, y) == GrBlack(),
          "release fetches and paints one slice at the final scroll position");

    pointer(vx + 2, bottom_grab, GRMOUSE_LB_PRESSED);
    pointer_move(vx + 2, bottom_grab - 20);
    ui_frame();
    check(GrPixel(x + 2, y) == GrWhite()
              && GrPixel(x + 2, y + slice_scroll_y - doc->scroll_y) == GrBlack(),
          "scrolling back moves the cached slice down and exposes white above");
    pointer_move(vx + 2, bottom_grab);
    pointer(vx + 2, bottom_grab, GRMOUSE_LB_RELEASED);
    wait_for_work(500);
    check(slices == requests, "returning to the cached position needs no request");

    ui_set_live_scroll(0);
    pointer(vx + 2, bottom_grab, GRMOUSE_LB_PRESSED);
    pointer_move(vx + 2, top_grab);
    ui_frame();
    check(doc->scroll_y == slice_scroll_y && GrPixel(x + 2, y) == GrBlack(),
          "with live scrolling off the cached slice stays fixed while dragging");
    pointer(vx + 2, top_grab, GRMOUSE_LB_RELEASED);
    ui_frame();
    check(doc->scroll_y == 0 && GrPixel(x + 2, y) == GrBlack() && slices == requests,
          "with live scrolling off the old image stays visible until the refresh");
    wait_for_work(500);
    requests++;
    check(slices == requests && slice_scroll_y == 0,
          "with live scrolling off release still fetches the final slice");

    ui_set_live_scroll(1);
    pointer(x + 2, y + 10, GRMOUSE_B5_PRESSED);
    ui_frame();
    check(doc->scroll_y > 0 && GrPixel(x + 2, y + 128 - doc->scroll_y) == GrWhite(),
          "the mouse wheel also moves the cached slice");
    wait_for_work(250);
    pointer(x + 2, y + 10, GRMOUSE_B4_PRESSED);
    ui_frame();
    pointer(x + 2, y + 10, GRMOUSE_B5_PRESSED);
    ui_frame();
    wait_for_work(250);
    check(slices == requests, "reversing the wheel restarts the scroll idle delay");
    wait_for_work(250);
    check(slices == requests + 1 && slice_scroll_y == doc->scroll_y,
          "wheel scrolling fetches once at the final position after a pause");
}

static void
test_navigation(UiWindow *doc)
{
    UiMenu *navigate;
    UiMenuItem *refresh;
    int start_y, captures, images, x, y, w, h;

    menus_apply_front();
    navigate = menu_named("Navigate");
    refresh = menu_command(navigate, CMD_KYU_REFRESH);
    check(menu_command(navigate, CMD_KYU_KEYS) == NULL, "Navigate omits Keyboard");
    check(menu_command(navigate, CMD_KYU_BACK) != NULL
              && menu_command(navigate, CMD_KYU_STOP) != NULL
              && menu_command(navigate, CMD_KYU_RELOAD) != NULL
              && menu_command(navigate, CMD_KYU_ADDRESS) != NULL
              && menu_command(navigate, CMD_KYU_GO) == NULL,
          "Navigate offers Back, Stop, Reload, and Address and omits Go");
    check(refresh != NULL && !refresh->disabled && refresh->shortcut == GrKey_F5,
          "a loaded page enables Navigate > Refresh");
    if (refresh == NULL) return;

    start_y = doc->scroll_y;
    captures = page_requests;
    images = slices;
    refresh_test = 1;
    ui_menu_open((int)(navigate - ui_get()->menus));
    type_key(GrKey_Home);
    type_key(GrKey_Down);
    type_key(GrKey_Down);
    type_key(GrKey_Down);
    type_key(GrKey_Return);
    check(page_requests == captures + 1 && slices == images + 1
              && strstr(page_url, "Fn=St&") != NULL
              && strstr(page_url, "url=http%3A%2F%2Fsite.test%2F") != NULL
              && doc->scroll_y == start_y && slice_scroll_y == start_y && start_y > 0,
          "Navigate > Refresh recaptures the current page and keeps the scroll offset");

    refresh_fail = 1;
    type_key(GrKey_F5);
    check(page_requests == captures + 2 && slices == images + 1
              && footer_text(doc, "Failed", 0) && doc->scroll_y == start_y,
          "failed F5 refresh keeps the current page and permits retry");
    refresh_fail = 0;
    ui_window_content_rect(doc, &x, &y, &w, &h);
    x += 4 + 40 + 40 + 52 + 26;
    y += 9;
    pointer(x, y, GRMOUSE_LB_PRESSED);
    pointer(x, y, GRMOUSE_LB_RELEASED);
    check(page_requests == captures + 3 && slices == images + 2
              && strstr(page_url, "Fn=St&") != NULL && footer_text(doc, "Done in ", 0),
          "toolbar Refresh retries the screenshot request successfully");
    refresh_test = 0;
    type_key(GrKey_Control_R);
    check(page_requests == captures + 4 && strstr(page_url, "Fn=Re&") != NULL,
          "Ctrl+R still sends WRP Reload");
}

static void
test_status_bar(UiWindow *doc)
{
    UiMenuItem *keys;
    size_t valid_size;

    password_page = 1;
    request_delay = 550;
    menus_handle_command(CMD_KYU_RELOAD);
    request_delay = 0;
    menus_apply_front();
    keys = menu_command(menu_named("Edit"), CMD_KYU_KEYS);
    check(keys != NULL && !keys->disabled, "Edit > Keyboard enables for text input");
    check(footer_text(doc, "Done in 1.", 0),
          "page load time includes the page request and its picture");
    type_key('a');
    type_key(GrKey_BackSpace);
    check(footer_text(doc, "Done in ", 0) && !footer_text(doc, "(3s)", 1)
              && key_posts == 0,
          "removing the pending text clears its countdown");
    type_key('b');
    check(footer_text(doc, "Keyboard: * (3s)", 1) && key_posts == 0,
          "the countdown starts beside the masked text");
    wait_for_work(1050);
    check(footer_text(doc, "Keyboard: * (2s)", 1) && key_posts == 0,
          "the countdown updates while the keys are still pending");
    type_key('c');
    check(footer_text(doc, "Keyboard: ** (3s)", 1) && key_posts == 0,
          "more typing restarts the countdown");
    wait_for_work(2050);
    check(footer_text(doc, "Keyboard: ** (1s)", 1) && key_posts == 0,
          "the original send time does not flush the new batch");
    wait_for_work(1000);
    check(footer_text(doc, "Keyboard: **", 1) && footer_text(doc, "Done in ", 0)
              && key_posts == 1,
          "expiry sends one batch and refreshes the page without a countdown");
    type_key('d');
    type_key(GrKey_Return);
    check(footer_text(doc, "Keyboard: ***", 1) && key_posts == 2,
          "Return sends the batch immediately and clears its countdown");
    type_key('e');
    valid_size = slice_size;
    slice_size = 8;
    menus_handle_command(CMD_KYU_RELOAD);
    check(footer_text(doc, "Failed", 0) && !footer_text(doc, "(3s)", 1)
              && key_posts == 2,
          "failed navigation clears the countdown and shows failure");
    slice_size = valid_size;
    password_page = 0;
    menus_handle_command(CMD_KYU_RELOAD);
    check(footer_text(doc, "Done in ", 0) && key_posts == 2,
          "a successful reload replaces failure with a fresh load time");
}

static void
invoke_edit(int cmd)
{
    UiMenu *edit;
    UiMenuItem *item, *row;

    menus_apply_front();
    edit = menu_named("Edit");
    item = menu_command(edit, cmd);
    if (item == NULL || item->disabled) {
        check(0, "the requested Edit command is enabled");
        return;
    }
    ui_menu_open((int)(edit - ui_get()->menus));
    type_key(GrKey_Home);
    for (row = edit->items; row < item; row++) {
        if (!row->separator && !row->disabled) {
            type_key(GrKey_Down);
        }
    }
    type_key(GrKey_Return);
}

static int
edit_enabled(int cmd)
{
    UiMenuItem *item;

    menus_apply_front();
    item = menu_command(menu_named("Edit"), cmd);
    return item != NULL && !item->disabled;
}

static void
test_address_mouse(UiWindow *doc)
{
    const UiTextField *field;
    char copied[8];
    int x, y, w, h, start_x, end_x, posts, requests, n;

    ui_window_content_rect(doc, &x, &y, &w, &h);
    x = ui_field_text_x(x + 4 + 40 + 40 + 52 + 56);
    y += 9;
    start_x = x + 7 * 6;
    end_x = x + 12 * 6;
    posts = key_posts;
    requests = page_requests;
    type_key(GrKey_Tab);
    check(ui_active_edit_field(ui_get()) == NULL
              && ui_cursor_at(start_x, y) == UI_CUR_IBEAM,
          "the address shows an I-beam before it has focus");
    pointer(start_x, y, GRMOUSE_LB_PRESSED);
    field = ui_active_edit_field(ui_get());
    check(field != NULL && field->sel_a == 7 && field->sel_b == 7,
          "clicking the address focuses it and places the caret");
    pointer_move(end_x, y + 24);
    check(field != NULL && field->sel_a == 7 && field->sel_b == 12
              && ui_cursor_at(end_x, y + 24) == UI_CUR_IBEAM,
          "dragging below the address extends the selection");
    pointer(end_x, y + 24, GRMOUSE_LB_RELEASED);
    pointer_move(start_x, y);
    check(
        ui_get()->tracking == UI_TRACK_NONE && key_posts == posts
            && page_requests == requests && field != NULL && field->sel_b == 12,
        "release ends the selection drag without clicking the page or changing the range");
    GrClearClipBoard();
    invoke_edit(CMD_COPY);
    n = plat_clip_get(copied, sizeof(copied));
    check(n == 5 && memcmp(copied, "local", 5) == 0,
          "Edit > Copy reads the mouse selection from the address");
}

static void
test_address_edit(UiWindow *doc)
{
    static const char address[] = "http://local.test/";
    const UiTextField *field;
    char copied[sizeof(address)];
    int posts, n;

    posts = key_posts;
    type_key(GrKey_Control_L);
    check(edit_enabled(CMD_PASTE) && edit_enabled(CMD_SELECT_ALL)
              && !edit_enabled(CMD_CUT) && !edit_enabled(CMD_COPY)
              && !edit_enabled(CMD_CLEAR) && !edit_enabled(CMD_UNDO)
              && !edit_enabled(CMD_REDO),
          "the focused address enables Paste and Select All before any edits");
    invoke_edit(CMD_SELECT_ALL);
    check(edit_enabled(CMD_CUT) && edit_enabled(CMD_COPY) && edit_enabled(CMD_CLEAR),
          "selecting the address enables Cut, Copy, and Clear");
    plat_clip_put(address, sizeof(address) - 1);
    invoke_edit(CMD_PASTE);
    check(key_posts == posts && edit_enabled(CMD_UNDO) && !edit_enabled(CMD_REDO),
          "pasting into the address creates a local undo step");
    test_address_mouse(doc);
    invoke_edit(CMD_SELECT_ALL);
    GrClearClipBoard();
    invoke_edit(CMD_COPY);
    n = plat_clip_get(copied, sizeof(copied));
    check(n == (int)sizeof(address) - 1 && memcmp(copied, address, (size_t)n) == 0,
          "Copy reads the pasted address from the field");

    invoke_edit(CMD_CUT);
    field = ui_active_edit_field(ui_get());
    check(field != NULL && field->caret == 0 && !edit_enabled(CMD_COPY),
          "Cut removes the selected address");
    invoke_edit(CMD_UNDO);
    check(edit_enabled(CMD_COPY) && edit_enabled(CMD_REDO),
          "Undo restores the cut address and its selection");
    invoke_edit(CMD_REDO);
    check(!edit_enabled(CMD_COPY) && !edit_enabled(CMD_REDO),
          "Redo removes the address again");
    invoke_edit(CMD_UNDO);
    invoke_edit(CMD_CLEAR);
    n = plat_clip_get(copied, sizeof(copied));
    check(field != NULL && field->caret == 0 && n == (int)sizeof(address) - 1
              && memcmp(copied, address, (size_t)n) == 0,
          "Clear deletes the selection and preserves the clipboard");

    type_key(GrKey_Tab);
    check(!edit_enabled(CMD_UNDO) && !edit_enabled(CMD_SELECT_ALL)
              && !edit_enabled(CMD_PASTE),
          "leaving the address disables local commands on a page without key input");
    type_key_with_modifiers(GrKey_Tab, GRKBS_SHIFT);
    check(edit_enabled(CMD_UNDO) && edit_enabled(CMD_PASTE),
          "Shift+Tab returns to the address with its edit history");
    type_key(GrKey_Tab);
    type_key(GrKey_Tab);
    GrClearClipBoard();
    menus_handle_command(CMD_KYU_RELOAD);
}

static void
test_paste(UiWindow *doc)
{
    static const char clip[] = "a &+\r\nb";
    static char long_clip[PLAT_CLIP_MAX_CHARS];
    UiMenu *edit;
    UiMenuItem *paste;
    int posts;

    edit = menu_named("Edit");
    paste = menu_command(edit, CMD_PASTE);
    if (paste == NULL) {
        check(0, "Edit contains Paste");
        return;
    }
    posts = key_posts;
    plat_clip_put(clip, sizeof(clip) - 1);
    menus_apply_front();
    type_key(GrKey_Control_V);
    check(paste->disabled && key_posts == posts,
          "Paste sends nothing while the page does not take keys");

    password_page = 1;
    menus_handle_command(CMD_KYU_RELOAD);
    menus_apply_front();
    GrClearClipBoard();
    type_key(GrKey_Control_V);
    check(!paste->disabled && key_posts == posts, "an empty clipboard sends nothing");

    type_key('x');
    plat_clip_put(clip, sizeof(clip) - 1);
    invoke_edit(CMD_PASTE);
    check(
        key_posts == posts + 1 && strcmp(keys_body, "k=xa%20%26%2B%0D%0Ab") == 0,
        "Edit > Paste immediately posts queued keys followed by encoded clipboard text");
    check(footer_text(doc, "Keyboard: ******", 1) && !footer_text(doc, "a &+", 1),
          "the password page masks pasted text");

    memset(long_clip, '&', sizeof(long_clip));
    long_clip[sizeof(long_clip) - 1] = '!';
    plat_clip_put(long_clip, sizeof(long_clip));
    keys_fail = 1;
    type_key(GrKey_Control_V);
    check(key_posts == posts + 2 && keys_size == 2 + 3 * sizeof(long_clip)
              && strcmp(keys_tail, "%21") == 0,
          "Ctrl+V posts the full clipboard at the size limit");
    keys_fail = 0;
    type_key(GrKey_Control_V);
    check(key_posts == posts + 3 && keys_size == 2 + 3 * sizeof(long_clip)
              && strcmp(keys_tail, "%21") == 0,
          "the clipboard can be pasted again after a failed post");
    type_key(GrKey_Control_L);
    invoke_edit(CMD_PASTE);
    check(key_posts == posts + 3,
          "Edit > Paste stays local while the address has focus");
    type_key(GrKey_Control_V);
    check(key_posts == posts + 3, "Ctrl+V stays local when the address has focus");

    GrClearClipBoard();
    password_page = 0;
    menus_handle_command(CMD_KYU_RELOAD);
    type_key(GrKey_Tab);
    type_key(GrKey_Tab);
}

static int
saved_type(const char *type)
{
    AppStorage store;
    char value[KYU_TYPE_N];
    int found;

    memset(&store, 0, sizeof(store));
    found = app_storage_get(&store, KYU_ID, "type", value, sizeof(value));
    app_storage_dispose(&store);
    return found == 1 && strcmp(value, type) == 0;
}

static void
test_speed_setup(void)
{
    unsigned long long bytes;

    bytes = plat_block_direct_bytes();
    check(speed_setup_prompts == 1 && speed_requests == 0,
          "skipping the first server setup test sends no requests");
    menus_handle_command(CMD_KYU_SETTINGS);
    type_key(GrKey_Return);
    check(speed_setup_prompts == 1 && speed_requests == 0,
          "saving the same server does not offer a test again");
    menus_handle_command(CMD_KYU_SETTINGS);
    type_key('2');
    speed_run = 1;
    type_key(GrKey_Return);
    speed_run = 0;
    check(speed_setup_prompts == 2 && speed_requests == KYU_TYPE_COUNT
              && speed_captures == 2 && speed_results == 1
              && strstr(speed_result, "PNG (") != NULL && saved_type("ab8"),
          "setup tests all six types and can recommend PNG without applying it");
    check(!ui_get()->progress_open && plat_block_direct_bytes() == bytes && slices == 0,
          "the setup test releases its buffers and decoder without requesting a page");
}

static void
test_speed_menu(void)
{
    UiMenuItem *speed;
    unsigned long long bytes;
    int requests;

    menus_apply_front();
    speed = menu_command(menu_named("Options"), CMD_KYU_SPEED_TEST);
    check(speed != NULL && !speed->disabled,
          "the Options speed test is enabled with a server");
    bytes = plat_block_direct_bytes();
    requests = slices;
    speed_abort = 1;
    menus_handle_command(CMD_KYU_SPEED_TEST);
    speed_abort = 0;
    check(speed_requests == KYU_TYPE_COUNT + 1 && speed_results == 1
              && !ui_get()->progress_open && slices == requests && saved_type("ab8"),
          "Escape cancels an active test without applying or recapturing");
    speed_requests = 0;
    speed_unavailable = 1;
    menus_handle_command(CMD_KYU_SPEED_TEST);
    speed_unavailable = 0;
    check(speed_requests == KYU_TYPE_PNG && speed_captures == 4 && speed_results == 1
              && speed_errors == 1 && !ui_get()->progress_open && saved_type("ab8")
              && plat_block_direct_bytes() == bytes,
          "an unavailable test reports failure and preserves settings and the page");
    speed_requests = 0;
    slice_body = (char *)speed_jpeg;
    slice_size = sizeof(speed_jpeg);
    speed_apply = 1;
    menus_handle_command(CMD_KYU_SPEED_TEST);
    speed_apply = 0;
    check(speed_requests == KYU_TYPE_COUNT && speed_captures == 6 && speed_results == 2
              && strstr(speed_result, "JPEG (") && strstr(speed_result, "ms)")
              && saved_type("jpg") && slices == requests + 1
              && !ui_get()->progress_open,
          "retry can recommend JPEG and Apply saves it and recaptures the page");
}

int
main(int argc, char **argv)
{
    FinderPrefs prefs;
    UiState *ui;
    UiMenu *file;
    UiMenu *options;
    UiMenuItem *keys, *speed;
    unsigned long long baseline;
    int front, page;

    (void)argc;
    report = fopen("KYUAPP.OUT", "w");
    if (report == NULL) {
        return 1;
    }
    plat_set_exe(argv[0]);
    plat_log_open("KYUAPP.LOG");
    if (plat_init() != 0 || !finder_set_mode(640, 480)) {
        return 1;
    }
    prefs_load();
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) {
        return 1;
    }
    app_init();
    menus_init();
    prefs_get(&prefs);
    prefs.menutitle = 1;
    prefs_set(&prefs);
    ui = ui_get();
    ui->handlers.idle_tick = dismiss_alert;
    ui->handlers.idle_wake = wake_now;

    check(app_catalog_cached(KYU_ID, NULL, 0) && !app_module_loaded(KYU_ID),
          "catalog discovers Kyushiki without loading its image");
    baseline = plat_block_direct_bytes();
    app_launch_id(KYU_ID);
    front = ui_window_front();
    check(front >= 0 && ui->windows[front].kind == UI_WK_DIALOG
              && strcmp(ui->windows[front].title, "Settings") == 0
              && count_titled("Kyushiki", UI_WK_DOCUMENT) == 1
              && app_module_loaded(KYU_ID) && plat_block_direct_bytes() > baseline,
          "an empty host opens Settings over the Kyushiki window");
    check(front >= 0 && ui->windows[front].w == 360 && ui->windows[front].h == 176
              && ui->windows[front].x == (UI_SCREEN_W - 360) / 2
              && ui->windows[front].y == (UI_SCREEN_H - 176) / 2,
          "Settings is centered, with room for the hint and the footer rule");
    if (front >= 0 && ui->windows[front].context_tag == HELP_KYUSHIKI) {
        test_finder_settings(front);
    }
    type_key(GrKey_Escape);
    page = ui_window_front();
    check(page >= 0 && page != front && ui->windows[page].kind == UI_WK_DOCUMENT
              && strcmp(ui->windows[page].title, "Kyushiki") == 0
              && ui->windows[page].context_tag == HELP_KYUSHIKI
              && count_titled("Settings", UI_WK_DIALOG) == 0,
          "Escape closes Settings and leaves the Kyushiki window");
    {
        UiWindow *doc;
        int cx, cy, cw, ch;

        doc = &ui->windows[page];
        ui_window_content_rect(doc, &cx, &cy, &cw, &ch);
        check(doc->cursor_at != NULL
                  && ui_cursor_at(cx + cw / 2, cy + 9) == UI_CUR_IBEAM,
              "the address uses the text cursor");
        check(ui_cursor_at(doc->x + doc->w / 2, doc->y + doc->h / 2) == UI_CUR_NORMAL,
              "the page uses the normal cursor");
        ui_window_scroll_rect(doc, &cx, &cy, &cw, &ch);
        check(doc->fixed_bottom == UI_SCROLL_W && doc->draw_footer != NULL
                  && cy + ch == doc->y + doc->h - UI_FRAME - UI_SCROLL_W,
              "a status bar the height of a horizontal scrollbar sits under the page");
    }
    {
        UiWindow *doc;
        int x, y;

        doc = &ui->windows[page];
        x = doc->x + doc->w / 2;
        y = doc->y + doc->h / 2;
        pointer(x, y, GRMOUSE_LB_PRESSED);
        check(ui->tracking == UI_TRACK_BTN && ui->track_win == page,
              "a press on the page is tracked so the release can navigate");
        pointer(x, y, GRMOUSE_LB_RELEASED);
        check(ui->tracking == UI_TRACK_NONE, "releasing the page ends the press");
    }
    {
        UiWindow *doc;
        int x, y, cw, ch, vx, vy, vh, track, thumb, gx, gy, ow, oh;

        doc = &ui->windows[page];
        ui_set_live_scroll(1);
        ui_set_live_drag(0);
        ui_window_scroll_rect(doc, &x, &y, &cw, &ch);
        doc->content_h = ch * 4;
        doc->scroll_y = 0;
        ui_vscroll_rect(doc, &vx, &vy, &vh);
        track = vh - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, ch, doc->content_h);
        pointer(vx + 2, vy + UI_ARROW + thumb / 2, GRMOUSE_LB_PRESSED);
        check(ui->tracking == UI_TRACK_SCROLL_V && ui->track_win == page,
              "a scrollbar drag is tracked until the thumb is released");
        pointer_move(vx + 2, vy + vh - UI_ARROW - 2);
        check(ui->tracking == UI_TRACK_SCROLL_V && doc->scroll_y > 0,
              "the page moves while the thumb is dragged");
        pointer(vx + 2, vy + vh - UI_ARROW - 2, GRMOUSE_LB_RELEASED);
        check(ui->tracking == UI_TRACK_NONE, "releasing the thumb ends the scroll");
        gx = doc->x + doc->w - UI_FRAME - UI_GROWBOX + 1;
        gy = doc->y + doc->h - UI_FRAME - UI_GROWBOX + 1;
        ow = doc->w;
        oh = doc->h;
        pointer(gx, gy, GRMOUSE_LB_PRESSED);
        check(ui->tracking == UI_TRACK_GROW && ui->track_win == page
                  && ui_hit_growbox(doc, gx, gy),
              "a resize is tracked until the corner is released");
        pointer_move(gx + 30, gy + 20);
        check(doc->w == ow && doc->h == oh,
              "the page keeps its size until the resize finishes");
        pointer(gx + 30, gy + 20, GRMOUSE_LB_RELEASED);
        check(ui->tracking == UI_TRACK_NONE && doc->w > ow && doc->h > oh,
              "releasing the corner applies the new size once");
        doc->scroll_y = 0;
    }
    menus_apply_front();
    file = menu_named("File");
    options = menu_named("Options");
    check(menu_named("Navigate") != NULL, "the Kyushiki bar includes Navigate");
    {
        UiMenuItem *refresh;
        int requests;

        refresh = menu_command(menu_named("Navigate"), CMD_KYU_REFRESH);
        requests = page_requests;
        type_key(GrKey_F5);
        check(refresh != NULL && refresh->disabled && page_requests == requests,
              "Refresh is disabled until a page is loaded");
    }
    check(strcmp(ui->menu_context, "Kyushiki (WRP client)") == 0 && file != NULL
              && options != NULL && file->nitems >= 3 && file->items[0].disabled
              && file->items[0].command == CMD_KYU_STATS
              && file->items[2].command == CMD_CLOSE,
          "the Kyushiki bar shows File and Options, with Statistics disabled");
    check(menu_command(options, CMD_KYU_KEYS) == NULL,
          "Options has no duplicate Keyboard command");
    keys = menu_command(menu_named("Edit"), CMD_KYU_KEYS);
    check(keys != NULL && keys->disabled && keys->shortcut == GrKey_Control_K,
          "Keyboard stays disabled until the page accepts keys");
    {
        UiMenu *edit;

        edit = menu_named("Edit");
        check(edit != NULL && edit->nitems == 10 && file != NULL && edit == file + 1
                  && edit->items[0].command == CMD_UNDO
                  && edit->items[1].command == CMD_REDO && edit->items[2].separator
                  && edit->items[3].command == CMD_CUT
                  && edit->items[4].command == CMD_COPY
                  && edit->items[5].command == CMD_PASTE
                  && edit->items[5].shortcut == GrKey_Control_V
                  && edit->items[6].command == CMD_CLEAR
                  && edit->items[7].command == CMD_SELECT_ALL
                  && edit->items[8].separator && edit->items[9].command == CMD_KYU_KEYS,
              "Edit has the standard editing commands and ends with Keyboard");
    }
    speed = menu_command(options, CMD_KYU_SPEED_TEST);
    check(speed != NULL && speed->disabled, "speed test is disabled without a server");
    app_launch_id(KYU_ID);
    check(ui_window_front() == page && count_titled("Kyushiki", UI_WK_DOCUMENT) == 1
              && count_titled("Settings", UI_WK_DIALOG) == 0,
          "opening Kyushiki again raises the same window");
    close_page(page);
    check(!app_module_loaded(KYU_ID) && plat_block_direct_bytes() == baseline,
          "closing Kyushiki releases its image");

    check(rename("C:/APPS/KYUSHIKI.APP/MAIN.APP", "C:/APPS/KYUSHIKI.APP/MAIN.BAK") == 0,
          "remove the Kyushiki image outside Finder");
    app_catalog_changed("C:/APPS/KYUSHIKI.APP/MAIN.APP");
    app_catalog_ensure();
    app_launch_id(KYU_ID);
    check(!app_catalog_cached(KYU_ID, NULL, 0) && !app_module_loaded(KYU_ID)
              && plat_block_direct_bytes() == baseline,
          "a missing bundle stays missing and does not load");
    check(rename("C:/APPS/KYUSHIKI.APP/MAIN.BAK", "C:/APPS/KYUSHIKI.APP/MAIN.APP") == 0,
          "restore the Kyushiki image");
    app_catalog_changed("C:/APPS/KYUSHIKI.APP/MAIN.APP");
    app_catalog_ensure();
    check(app_catalog_cached(KYU_ID, NULL, 0),
          "Kyushiki returns after the bundle is repaired");
    app_launch_id(KYU_ID);
    front = ui_window_front();
    page = -1;
    if (front >= 0 && strcmp(ui->windows[front].title, "Settings") == 0) {
        type_key(GrKey_Escape);
        page = ui_window_front();
    }
    check(page >= 0 && strcmp(ui->windows[page].title, "Kyushiki") == 0,
          "the repaired bundle opens again");
    close_page(page);
    check(!app_module_loaded(KYU_ID) && plat_block_direct_bytes() == baseline,
          "the repaired bundle releases its image after close");

    app_launch_id(KYU_ID);
    front = ui_window_front();
    page = find_titled("Kyushiki", UI_WK_DOCUMENT);
    check(front >= 0 && page >= 0 && front != page
              && strcmp(ui->windows[front].title, "Settings") == 0,
          "Settings is open over Kyushiki");
    close_page(page);
    check(count_titled("Settings", UI_WK_DIALOG) == 0
              && count_titled("Kyushiki", UI_WK_DOCUMENT) == 0
              && count_titled("Statistics", UI_WK_DIALOG) == 0
              && !app_module_loaded(KYU_ID) && plat_block_direct_bytes() == baseline,
          "closing Kyushiki closes Settings and releases the image");

    app_launch_id(KYU_ID);
    front = ui_window_front();
    page = find_titled("Kyushiki", UI_WK_DOCUMENT);
    check(front >= 0 && page >= 0 && front != page
              && strcmp(ui->windows[front].title, "Settings") == 0,
          "Settings opens again before a request");
    type_key('h');
    type_key(GrKey_Return);
    check(count_titled("Settings", UI_WK_DIALOG) == 0 && ui_window_front() == page,
          "a server name closes Settings");
    test_speed_setup();
    menus_apply_front();
    test_slice_memory(&ui->windows[page]);
    menus_apply_front();
    file = menu_named("File");
    check(file != NULL && file->nitems >= 3 && !file->items[0].disabled
              && file->items[0].command == CMD_KYU_STATS,
          "a finished request enables Statistics");
    keys = menu_command(menu_named("Edit"), CMD_KYU_KEYS);
    check(keys != NULL && keys->disabled && keys->shortcut == GrKey_Control_K,
          "Keyboard stays disabled when the page does not take keys");
    test_status_bar(&ui->windows[page]);
    test_paste(&ui->windows[page]);
    test_address_edit(&ui->windows[page]);
    test_live_scroll(&ui->windows[page]);
    test_navigation(&ui->windows[page]);
    test_display_change(&ui->windows[page]);
    test_indexed_repaint(&ui->windows[page]);
    test_speed_menu();
    type_key_with_modifiers(GrKey_Control_I, GRKBS_CTRL);
    front = ui_window_front();
    menus_apply_front();
    file = menu_named("File");
    options = menu_named("Options");
    check(front >= 0 && strcmp(ui->windows[front].title, "Statistics") == 0
              && strcmp(ui->menu_context, "Kyushiki (WRP client)") == 0 && file != NULL
              && options != NULL && file->nitems >= 3
              && file->items[0].command == CMD_KYU_STATS
              && file->items[2].command == CMD_CLOSE,
          "Statistics keeps the Kyushiki menu");
    close_page(page);
    check(count_titled("Statistics", UI_WK_DIALOG) == 0
              && count_titled("Kyushiki", UI_WK_DOCUMENT) == 0
              && count_titled("Settings", UI_WK_DIALOG) == 0
              && !app_module_loaded(KYU_ID) && plat_block_direct_bytes() == baseline,
          "closing Kyushiki closes Statistics and releases its raster and decoder");

    app_module_shutdown();
    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    plat_log_close();
    fprintf(report, "%d checks, %d failures\nRESULT %s\n", checks, failures,
            failures ? "FAIL" : "OK");
    fclose(report);
    return failures != 0;
}
