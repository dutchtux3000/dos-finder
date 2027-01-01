#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <mgrxkeys.h>
#include <mgrxcolr.h>
#include "apps/help/topics.h"
#include "apps/kyushiki/internal.h"
#include "apps/kyushiki/wrp_proto.h"
#include "host/app_module.h"
#include "host/app_storage.h"
#include "net/curl_use.h"
#include "platform/plat.h"
#include "platform/memmeter.h"
#include "platform/plat_input.h"
#include "platform/plat_clip.h"
#include "platform/plat_memory.h"
#include "res/resources.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "fs/fs.h"
#include "shell/window.h"
#include "ui/finderui.h"
#include "fixtures/kyushiki/pics.h"

#define KYU_ID "KYUSHIKI.APP"

static FILE *report;
static int cancel_remove, remove_prompts;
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
static curl_write_callback wrp_write_body;
static void *write_data;
static struct curl_slist header;
static curl_xferinfo_callback transfer_progress;
static void *transfer_data;
static int speed_request, speed_requests, speed_abort, speed_unavailable;
static int speed_capture, speed_captures;
static int speed_setup_prompts, speed_results, speed_errors, speed_run, speed_apply;
static char speed_url[KYU_URL_N], speed_accept[32], speed_result[UI_MSG_N];

/* One black pixel in each format, so capture and decoder tests wrp_need no server. */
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

/* Solid 1-bit PNGs matching the 440 by 280 window's viewport. */
static const unsigned char blank_png[] = {
    137, 80, 78,  71,  13,  10,  26,  10,  0,   0,   0,   13,  73,  72,  68,
    82,  0,  0,   1,   166, 0,   0,   0,   223, 1,   0,   0,   0,   0,   149,
    80,  74, 19,  0,   0,   0,   62,  73,  68,  65,  84,  120, 156, 237, 203,
    161, 1,  0,   0,   12,  2,   32,  255, 127, 90,  127, 88,  89,  129, 78,
    122, 17, 203, 178, 44,  203, 178, 44,  203, 178, 44,  203, 178, 44,  203,
    178, 44, 203, 178, 44,  203, 178, 44,  203, 178, 44,  203, 178, 44,  203,
    178, 44, 203, 178, 44,  203, 122, 90,  3,   16,  136, 255, 121, 179, 123,
    92,  50, 0,   0,   0,   0,   73,  69,  78,  68,  174, 66,  96,  130};
static const unsigned char page_png[] = {
    137, 80, 78,  71,  13,  10,  26,  10,  0,   0,   0,   13,  73,  72,  68, 82,
    0,   0,  1,   166, 0,   0,   0,   223, 1,   0,   0,   0,   0,   149, 80, 74,
    19,  0,  0,   0,   35,  73,  68,  65,  84,  120, 156, 237, 193, 1,   13, 0,
    0,   0,  194, 160, 247, 79,  109, 14,  55,  160, 0,   0,   0,   0,   0,  0,
    0,   0,  0,   0,   0,   224, 201, 0,   47,  10,  0,   1,   16,  39,  14, 204,
    0,   0,  0,   0,   73,  69,  78,  68,  174, 66,  96,  130};
static int scroll_requests;
static int report_position, overflow, sample_step, sample_count;
static const unsigned char sample_gif[] = {
    'G', 'I', 'F', '8', '9', 'a', 1, 0, 1, 0, 128, 0, 0, 0,  0, 0, 255, 255,
    255, 44,  0,   0,   0,   0,   1, 0, 1, 0, 0,   2, 2, 68, 1, 0, 59};
static int show_areas, area_index;
static int close_delay, close_seen, retry_quit, reject_reload, reject_view, views;
static int ws_step, ws_ready, ws_nav, ws_quit, ws_closed;
static CURLMsg upgrade;
static int ws_limit = 20;
static int pause_push, reloads, slow_load, stops;
static int cancel_switch, switch_prompts;
static int cancel_close, close_prompts;
static int lose_socket, resumed_hello, resume_batch, reject_resume;
static int pages_mode, page_reply, page_step, default_rate;
static int full_requests, full_reply = 10;
static int challenge, login_count, chooser, deletes;
static int dialog_case, dialog_step, dialog_shown, dialog_replies;
static const char *const questions[] = {
    "DIALOG 7 11 alert https://site:8443 Hello\\nthere",
    "DIALOG 7 12 confirm https://site:8443 Continue?",
    "DIALOG 7 13 prompt https://site:8443 Name?",
    "DIALOG 7 14 prompt https://site:8443 Name?",
    "DIALOG 7 15 confirm https://site:8443 Expired?"};
static const char *const answers[] = {
    "DIALOGREPLY 7 11 ok\n", "DIALOGREPLY 7 12 cancel\n", "DIALOGREPLY 7 13 ok\n",
    "DIALOGREPLY 7 14 ok  A\\\\B \n", NULL};
static curl_read_callback upload_read;
static void *upload_data;
static int upload_bytes, upload_name, upload_posts;

static const char *
upload_folder(UiWindow *w)
{
    (void)w;
    return "C:/FILES";
}

static unsigned long staged_bytes;

/* Packed images can be smaller than the direct DPMI allocation threshold. */
static unsigned long
kyu_bytes(void)
{
    MemAppUsage usage[MEM_APP_MAX];
    int i, count = app_module_memory(usage, MEM_APP_MAX);

    for (i = 0; i < count; i++) {
        if (strstr(usage[i].name, "Kyushiki")) return usage[i].bytes;
    }
    return 0;
}

/* The matrix drives the shipped DXE through the normal curl boundary.
 * Only the WebSocket peer and measurement probes live in the test host. */
enum { SW_IDLE, SW_HELLO, SW_LIST, SW_FULL, SW_PATCH, SW_SELECT, SW_TEXT, SW_CLOSE };
static struct {
    int screen, width, height, reply, step, id, blue[11], replaced, hold;
    int selected, text_size, copies;
    int reads, writes, frames, decodes, full, unexpected, offset, connections;
    unsigned long peak, size[3], payload, remaining, read_ms;
    int timed, slow, chunks;
    FILE *reading;
    unsigned char data[3][32768];
} matrix;

static void
sample_usage(void)
{
    unsigned long bytes = kyu_bytes();

    if (bytes > matrix.peak) {
        matrix.peak = bytes;
    }
}

void *__real_plat_mem_block_realloc(PlatMemOwner owner, void *p, unsigned long n);
void *__wrap_plat_mem_block_realloc(PlatMemOwner owner, void *p, unsigned long n);
int __real_pic_decode_view(const unsigned char *, long, int, int *, int *,
                           unsigned char **, unsigned char **);
int __wrap_pic_decode_view(const unsigned char *, long, int, int *, int *,
                           unsigned char **, unsigned char **);
size_t __real_fwrite(const void *, size_t, size_t, FILE *);
size_t __wrap_fwrite(const void *, size_t, size_t, FILE *);
size_t __real_fread(void *, size_t, size_t, FILE *);
size_t __wrap_fread(void *, size_t, size_t, FILE *);

void *
__wrap_plat_mem_block_realloc(PlatMemOwner owner, void *p, unsigned long n)
{
    void *result = __real_plat_mem_block_realloc(owner, p, n);

    if (matrix.screen) {
        sample_usage();
    }
    return result;
}

int
__wrap_pic_decode_view(const unsigned char *data, long n, int fmt, int *w, int *h,
                       unsigned char **rgba, unsigned char **mono)
{
    int rc = __real_pic_decode_view(data, n, fmt, w, h, rgba, mono);

    if (matrix.screen) {
        matrix.decodes++;
        sample_usage();
    }
    return rc;
}

/* Count only KYSP headers. Each save writes a provisional header and
 * verifies it with one read. Retirement reads just the identity prefix. */
size_t
__wrap_fwrite(const void *p, size_t size, size_t count, FILE *fp)
{
    size_t n = __real_fwrite(p, size, count, fp);

    if (matrix.slow && n == 16384) {
        plat_pause_ms(17);
    }
    if (matrix.screen && size == 1 && n == 48 && !memcmp(p, "KYSP", 4)
        && !memcmp((const unsigned char *)p + 44, "\0\0\0\0", 4)) {
        matrix.writes++;
    }
    return n;
}

size_t
__wrap_fread(void *p, size_t size, size_t count, FILE *fp)
{
    unsigned long start = matrix.timed ? GrMsecTime() : 0;
    size_t n = __real_fread(p, size, count, fp);

    if (matrix.screen && size == 1 && n == 48 && !memcmp(p, "KYSP", 4)) {
        const unsigned char *h = p;
        unsigned long bytes =
            h[40] | (h[41] << 8) | (h[42] << 16) | ((unsigned long)h[43] << 24);

        matrix.reads++;
        if (bytes != matrix.payload) {
            check(0, "Cache header matches expected native storage");
        }
        if (matrix.timed) {
            matrix.reading = fp;
        }
    } else if (matrix.timed && fp == matrix.reading && n) {
        matrix.read_ms += GrMsecTime() - start;
        matrix.remaining -= n * size;
        matrix.chunks++;
        if (!matrix.remaining) {
            matrix.reading = NULL;
        }
    }
    if (matrix.slow && n == 16384) {
        plat_pause_ms(17);
    }
    return n;
}

static const char selected_text[] = " A\t\xc3\xa9\r\nB ";

static void
matrix_send(const void *data, size_t n)
{
    char line[160];
    int id, w, h;

    if (n >= sizeof(line)) {
        matrix.unexpected++;
        return;
    }
    memcpy(line, data, n);
    line[n] = 0;
    matrix.step = 0;
    if (sscanf(line, "HELLO 1 %d %d", &w, &h) == 2) {
        matrix.connections++;
        check(w == matrix.width && h == matrix.height,
              "HELLO matches maximized viewport");
    } else if (!strcmp(line, "READY\n")) {
        matrix.reply = SW_HELLO;
    } else if (!strcmp(line, "GETSELECTION 7\n")) {
        matrix.copies++;
        matrix.reply = SW_TEXT;
    } else if (!strcmp(line, "SELECTALL 7\n") || !strcmp(line, "SELECTALL 7 document\n")
               || !strcmp(line, "CLEARSELECTION 7\n")) {
        matrix.selected = line[0] == 'C' ? 0 : strstr(line, "document") ? 42 : 5;
        matrix.reply = SW_SELECT;
    } else if (!strcmp(line, "LIST\n")) {
        matrix.reply = SW_LIST;
    } else if (sscanf(line, "REFRESH %d", &id) == 1 && id >= 0 && id < 11
               && strstr(line, " full\n")) {
        matrix.id = id;
        matrix.full++;
        matrix.reply = matrix.hold ? SW_IDLE : SW_FULL;
    } else if (!strcmp(line, "QUIT\n")) {
        matrix.reply = SW_CLOSE;
    } else if (strncmp(line, "PREFER ", 7) && strncmp(line, "FEATURES ", 9)
               && strncmp(line, "FORMATS ", 8)) {
        fprintf(report, "Unexpected command %s", line);
        matrix.unexpected++;
    }
}

static CURLcode
matrix_recv(void *buf, size_t cap, size_t *n, const struct curl_ws_frame **meta)
{
    static struct curl_ws_frame frame;
    static const char *const hello[] = {
        "SESSION test", "FEATURES scroll multipage partial updates newpage selection",
        "FORMATS png", "PAGE 0 /tests/updates"};
    int id = matrix.id, step = matrix.step, patch = matrix.reply == SW_PATCH;
    int image = patch ? 1 : matrix.blue[id] ? 2 : 0;

    if (!matrix.reply) return CURLE_AGAIN;
    matrix.step++;
    memset(&frame, 0, sizeof(frame));
    frame.flags = CURLWS_TEXT;
    *meta = &frame;
    if (matrix.reply == SW_CLOSE) {
        frame.flags = CURLWS_CLOSE;
        *n = 0;
        matrix.reply = SW_IDLE;
        return CURLE_OK;
    }
    if (matrix.reply == SW_TEXT) {
        if (matrix.hold) {
            matrix.step = step;
            return CURLE_AGAIN;
        }
        if (!step) {
            snprintf(buf, cap, "TEXT 7 %d", matrix.text_size);
            if (!matrix.text_size) {
                matrix.reply = SW_IDLE;
            }
        } else {
            frame.flags = CURLWS_BINARY;
            *n = matrix.text_size - matrix.offset;
            if (*n > cap) {
                *n = cap;
            }
            if (matrix.text_size == sizeof(selected_text) - 1) {
                memcpy(buf, selected_text + matrix.offset, *n);
            } else {
                memset(buf, 'x', *n);
            }
            matrix.offset += *n;
            frame.bytesleft = matrix.text_size - matrix.offset;
            if (!frame.bytesleft) {
                matrix.offset = 0;
                matrix.reply = SW_IDLE;
            }
            return CURLE_OK;
        }
    } else if (matrix.reply == SW_LIST) {
        if (!step) {
            strcpy(buf, "PAGES 8");
        } else {
            snprintf(buf, cap, "PAGE %d /tests/updates",
                     step == 1 ? 0 : step - 1 + matrix.replaced);
            if (step == 8) {
                matrix.reply = SW_IDLE;
            }
        }
    } else if (matrix.reply == SW_HELLO && step < 4) {
        strcpy(buf, hello[step]);
    } else if (patch && !step) {
        snprintf(buf, cap, "CHANGED %d", id);
    } else {
        step -= matrix.reply == SW_HELLO ? 4 : patch;
        if (matrix.reply == SW_SELECT && step >= 3) {
            step += 2;
        }
        switch (step) {
        case 0:
            snprintf(buf, cap, "TITLE %d Updates %d", id, id);
            break;
        case 1:
            snprintf(buf, cap, "HISTORY %d 0 0", id);
            break;
        case 2:
            snprintf(buf, cap, "SIZE %d %d %d 0 0 0", id, matrix.width, matrix.height);
            break;
        case 3:
            snprintf(buf, cap, "FRAME %d png %d %d %lu%s", id,
                     patch ? 80 : matrix.width, patch ? 80 : matrix.height,
                     matrix.size[image], patch ? " 0 0" : "");
            matrix.frames++;
            break;
        case 4:
            frame.flags = CURLWS_BINARY;
            *n = matrix.size[image] - matrix.offset;
            if (*n > cap) {
                *n = cap;
                matrix.step--;
            }
            memcpy(buf, matrix.data[image] + matrix.offset, *n);
            matrix.offset += *n;
            frame.bytesleft = matrix.size[image] - matrix.offset;
            if (!frame.bytesleft) {
                matrix.offset = 0;
            }
            return CURLE_OK;
        case 5:
            snprintf(buf, cap, "MAP %d 1", id);
            break;
        case 6:
            snprintf(buf, cap, "AREA %d 0 100 20 80 28 a /tests/updates", id);
            break;
        case 7:
            snprintf(buf, cap, "FOCUS %d %s", id, id == 7 ? "0" : "none");
            break;
        case 8:
            snprintf(buf, cap, "SELECTION %d %d", id, id == 7 ? matrix.selected : 0);
            break;
        default:
            snprintf(buf, cap, "STATUS %d 0 /tests/updates", id);
            matrix.reply = SW_IDLE;
            break;
        }
    }
    *n = strlen(buf);
    return CURLE_OK;
}

static char input_log[512];
static char last_action[128], live_preferences[512];
static const char *grant_name;
static int grant, grant_running, grant_step, grant_ping, pongs;

const CurlWsApi *__wrap_finder_curl_websocket(void);

static CURLM *
ws_init(void)
{
    if (grant_running) {
        return (CURLM *)&grant_step;
    }
    overflow = 0;
    ws_step = ws_ready = ws_nav = 0;
    return (CURLM *)&upgrade;
}

static CURLMcode
ws_attach(CURLM *multi, CURL *easy)
{
    (void)multi;
    upgrade.msg = CURLMSG_DONE;
    upgrade.easy_handle = easy;
    upgrade.data.result = CURLE_OK;
    return CURLM_OK;
}

static CURLMcode
ws_perform(CURLM *multi, int *running)
{
    if (multi == (CURLM *)&grant_step) {
        if (pages_mode) {
            check(ui_get()->progress_open, "Upload owns progress");
            *running = 0;
            if (upload_read) {
                char bytes[4];
                size_t n = upload_read(bytes, 1, sizeof(bytes), upload_data);

                check(n == 4 && !memcmp(bytes, "data", 4),
                      "POST streams the selected file without a wrapper");
                upload_bytes += n;
                *running = n == 4 && upload_bytes < 12;
            }
            return CURLM_OK;
        }
        check(ui_get()->progress_open && wrp_write_body("data", 1, 4, write_data) == 4,
              "PRP streams into a temporary file with progress");
        *running = ++grant_step < 3;
        if (grant_step == 1) {
            grant_ping = 1;
        }
        return CURLM_OK;
    }
    *running = 0;
    return CURLM_OK;
}

static CURLMsg *
ws_info(CURLM *multi, int *remaining)
{
    (void)multi;
    *remaining = 0;
    return ws_limit == -1 ? NULL : &upgrade;
}

static CURLMcode
ws_cleanup(CURLM *multi)
{
    if (multi == (CURLM *)&grant_step) {
        grant_running = 0;
    } else {
        ws_closed++;
    }
    return CURLM_OK;
}

static CURLcode
ws_send(CURL *easy, const void *data, size_t n, size_t *sent, curl_off_t size,
        unsigned flags)
{
    (void)easy;
    (void)size;
    (void)flags;
    *sent = n;
    if (matrix.screen) {
        matrix_send(data, n);
        return CURLE_OK;
    }
    if (n >= 12 && !memcmp(data, "DIALOGREPLY ", 12)) {
        const char *answer = answers[dialog_case];

        check(answer && n == strlen(answer) && !memcmp(data, answer, n),
              "Dialog reply preserves ids, action and escaped text");
        dialog_replies++;
        if (pages_mode) {
            page_step = 0;
            page_reply = 7;
        } else {
            ws_step = 12;
        }
        return CURLE_OK;
    }
    if (n >= 7 && !memcmp(data, "RELOAD ", 7)) {
        reloads++;
    }
    if (n >= 5 && !memcmp(data, "STOP ", 5)) {
        check(n == 7 && !memcmp(data, "STOP 7\n", 7),
              "STOP names only the active page");
        stops++;
        if (slow_load == 2 && pages_mode) {
            page_reply = 10;
            page_step = 0;
        }
        slow_load = 0;
        return CURLE_OK;
    }
    if (n >= 7 && !memcmp(data, "SCROLL ", 7)) {
        scroll_requests++;
    }
    if (((n >= 5 && !memcmp(data, "TYPE ", 5)) || (n >= 4 && !memcmp(data, "KEY ", 4)))
        && strlen(input_log) + n < sizeof(input_log)) {
        strncat(input_log, data, n);
    }
    if (pages_mode && n >= 8 && !memcmp(data, "HELLO ", 6)
        && !memcmp((const char *)data + n - 8, " secret\n", 8)) {
        resumed_hello++;
        resume_batch = 1;
    }
    if (pages_mode && n >= 9 && !memcmp(data, "FEATURES ", 9)) {
        const char *features =
            "FEATURES scroll multipage partial resume search updates newpage auth upload selection\n";

        check(n == strlen(features) && !memcmp(data, features, n),
              "Level 2 offers all Level 2 features");
    }
    if (pages_mode && n == 17 && !memcmp(data, "PREFER updates 4\n", 17)) {
        default_rate++;
    }
    if (pages_mode && ws_step == 12 && n < sizeof(last_action)) {
        memcpy(last_action, data, n);
        last_action[n] = 0;
        page_step = 0;
        if (!strncmp(last_action, "AUTH ", 5)) {
            check(!strcmp(last_action, login_count == 1 ? "AUTH 7 basic a:b :c\n"
                                                        : "AUTH 7 basic\n"),
                  "Basic reply has the expected page and value");
            memset(last_action, 0, sizeof(last_action));
            page_reply = 7;
        } else if (!strcmp(last_action, "NEWPAGE\n")) {
            page_reply = 1;
        } else if (!strcmp(last_action, "REFRESH 7 full\n")) {
            full_requests++;
            page_reply = full_reply;
            page_step = full_reply == 4;
        } else if (!strcmp(last_action, "REFRESH 23 full\n")) {
            page_reply = 1;
            page_step = 1;
        } else if (!strcmp(last_action, "CLOSE 23\n")) {
            page_reply = 2;
        } else if (!strcmp(last_action, "LIST\n")) {
            page_reply = 3;
        } else if (!strncmp(last_action, "UP ", 3) || !strncmp(last_action, "CLICK ", 6)
                   || !strncmp(last_action, "SCROLL ", 7)
                   || !strncmp(last_action, "CLEAR ", 6)) {
            page_reply = 7;
        } else if (!strncmp(last_action, "SEARCH ", 7)
                   || !strncmp(last_action, "NEXT ", 5)) {
            page_reply = 8;
        }
    }
    if (n == 6 && !memcmp(data, "READY\n", 6)) {
        ws_ready = 1;
    } else if (n >= 4 && !memcmp(data, "NAV ", 4)) {
        if (ws_nav) {
            check(ws_step == 20 && n == 12 && !memcmp(data, "NAV 7 /last\n", 12),
                  "Go sends only the newest queued address");
            ws_step = 12;
        } else {
            check(ws_step == 12 && n == 15 && !memcmp(data, "NAV 7 /fixture\n", 15),
                  "PRP sends NAV after the blank snapshot");
        }
        ws_nav++;
    } else if (n == 5 && !memcmp(data, "QUIT\n", 5)) {
        if (retry_quit) {
            retry_quit = 0;
            *sent = 0;
            return CURLE_AGAIN;
        }
        close_delay = 2;
        ws_quit++;
    } else if (n == 5 && !memcmp(data, "PONG\n", 5)) {
        if (grant_running) {
            pongs++;
        }
    } else if (n >= 5 && !memcmp(data, "TEST ", 5)) {
        static const char *const formats[] = {"png", "jpeg", "gif"};
        char expected[48];

        if (sample_count >= 3) return CURLE_SEND_ERROR;
        snprintf(expected, sizeof(expected), "TEST %s 634 %d\n", formats[sample_count],
                 pages_mode ? 379 : 399);
        check(n == strlen(expected) && !memcmp(data, expected, n),
              "PRP tests negotiated formats at the maximized page size");
        sample_step = 1;
    } else if (ws_step == 20 && n >= 7 && !memcmp(data, "PREFER ", 7)) {
        size_t used = strlen(live_preferences);

        if (used + n < sizeof(live_preferences)) {
            memcpy(live_preferences + used, data, n);
            live_preferences[used + n] = 0;
        }
    } else if (ws_step == 20 && n < sizeof(last_action)) {
        if (n >= 10 && !memcmp(data, "VIEW 7 ", 7)) {
            views++;
        }
        memcpy(last_action, data, n);
        last_action[n] = 0;
        ws_step = 12;
    }
    return CURLE_OK;
}

static CURLcode
ws_recv(CURL *easy, void *buf, size_t cap, size_t *n, const struct curl_ws_frame **meta)
{
    static const char *const replies[] = {"SESSION secret",
                                          "FEATURES xxxxx"
                                          "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                                          "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                                          "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                                          "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                                          "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                                          "TAIL scroll",
                                          "FORMATS png jpeg gif",
                                          "PAGE 7 about:blank",
                                          "TITLE 7 Local",
                                          "HISTORY 7 0 0",
                                          "SIZE 7 422 223 0",
                                          NULL,
                                          NULL,
                                          "MAP 7 0",
                                          "FOCUS 7 none",
                                          "STATUS 7 0 about:blank"};
    static struct curl_ws_frame frame;
    const unsigned char *png = ws_nav ? page_png : blank_png;
    size_t size = ws_nav ? sizeof(page_png) : sizeof(blank_png);
    int i = ws_step >= 12 ? ws_step - 8 : ws_step;

    (void)easy;
    if (matrix.screen) return matrix_recv(buf, cap, n, meta);
    if (close_delay) {
        if (--close_delay) return CURLE_AGAIN;
        frame.flags = CURLWS_CLOSE;
        *meta = &frame;
        *n = 0;
        close_seen++;
        return CURLE_OK;
    }
    if (slow_load) {
        if (slow_load == 2) return CURLE_AGAIN;
        slow_load = 2;
        frame.flags = CURLWS_TEXT;
        *meta = &frame;
        strcpy(buf, "STATUS 7 1 /slow");
        *n = strlen(buf);
        return CURLE_OK;
    }
    if (reject_view && ws_step == 12) {
        reject_view = 0;
        frame.flags = CURLWS_TEXT;
        *meta = &frame;
        strcpy(
            buf,
            "ERROR 7 The server could not render the requested zoom. Try another zoom level.");
        *n = strlen(buf);
        ws_step = 20;
        return CURLE_OK;
    }
    if (reject_reload && ws_step == 12) {
        frame.flags = CURLWS_TEXT;
        *meta = &frame;
        strcpy(buf, reject_reload == 2 ? "ERROR 7 navigation failed"
                                       : "STATUS 7 0 /fixture");
        *n = strlen(buf);
        if (!--reject_reload) {
            ws_step = 20;
        }
        return CURLE_OK;
    }
    if (sample_step) {
        static const char *const names[] = {"png", "jpeg", "gif"};
        static const char *const extensions[] = {"PNG", "JPG", "GIF"};
        static unsigned char image[4096];
        static size_t length;
        int height = pages_mode ? 379 : 399;

        *meta = &frame;
        if (sample_step == 1) {
            char path[32];
            FILE *file;

            snprintf(path, sizeof(path), "TESTIMG/%d.%s", height,
                     extensions[sample_count]);
            file = fopen(path, "rb");
            if (!file) return CURLE_READ_ERROR;
            length = fread(image, 1, sizeof(image), file);
            fclose(file);
            if (!length || length > cap) return CURLE_READ_ERROR;
            frame.flags = CURLWS_TEXT;
            snprintf(buf, cap, "TEST %s 634 %d %u", names[sample_count], height,
                     (unsigned)length);
            *n = strlen(buf);
            sample_step++;
        } else {
            frame.flags = CURLWS_BINARY;
            /* Keep JPEG fastest even when DOSBox takes over 500 ms to decode it. */
            if (sample_count != 1) {
                plat_pause_ms(750);
            }
            *n = length;
            memcpy(buf, image, length);
            sample_count++;
            sample_step = 0;
        }
        return CURLE_OK;
    }
    if (ws_step == 20 && (grant || grant_ping)) {
        frame.flags = CURLWS_TEXT;
        *meta = &frame;
        if (grant) {
            grant_name = grant == 1 ? "TEST.BIN" : "ABORT.BIN";
            strcpy(buf, grant == 1 ? "DOWNLOAD 7 a TEST.BIN 12 /file"
                                   : "DOWNLOAD 7 b ABORT.BIN 0 /cancel");
            grant = 0;
            grant_running = 1;
            grant_step = 0;
        } else {
            strcpy(buf, "PING");
            grant_ping = 0;
        }
        *n = strlen(buf);
        return CURLE_OK;
    }
    if (lose_socket) {
        lose_socket = 0;
        return CURLE_RECV_ERROR;
    }
    if (dialog_step) {
        frame.flags = CURLWS_TEXT;
        *meta = &frame;
        if (dialog_step == 1) {
            strcpy(buf, questions[dialog_case]);
            dialog_step = dialog_case == 2 || dialog_case == 3 ? 2 : 0;
        } else if (dialog_step == 2) {
            strcpy(buf, dialog_case == 2 ? "DIALOGDEFAULT 7 13 Ada Lovelace"
                                         : "DIALOGDEFAULT 7 14");
            dialog_step = 0;
        } else {
            strcpy(buf, "DIALOGEND 7 15");
            dialog_step = 0;
        }
        *n = strlen(buf);
        return CURLE_OK;
    }
    if (challenge || chooser) {
        frame.flags = CURLWS_TEXT;
        *meta = &frame;
        if (challenge) {
            strcpy(buf, "AUTHREQ 7 basic Test account");
            challenge = 0;
        } else {
            strcpy(buf,
                   chooser == 2 ? "UPLOAD 7 old /obsolete" : "UPLOAD 7 grant /upload");
            chooser--;
            grant_running = 1;
        }
        *n = strlen(buf);
        return CURLE_OK;
    }
    if (pause_push && page_step == 1) return CURLE_AGAIN;
    if (page_reply) {
        static const char *const created[] = {"PAGE 23 about:blank",
                                              "TITLE 23 Second page",
                                              "HISTORY 23 0 0",
                                              "SIZE 23 422 223 0",
                                              NULL,
                                              NULL,
                                              "MAP 23 0",
                                              "FOCUS 23 none",
                                              "STATUS 23 0 about:blank"};
        static const char *const list[] = {"PAGES 2", "PAGE 7 about:blank",
                                           "PAGE 23 about:blank"};
        int step = page_step++;

        frame.flags = CURLWS_TEXT;
        *meta = &frame;
        if (page_reply == 11) {
            strcpy(buf, "ERROR 7 rejected");
            page_reply = 0;
        } else if (page_reply == 10) {
            static const char *const full[] = {
                "TITLE 7 Local", "HISTORY 7 0 0", "SIZE 7 422 223 0",      NULL, NULL,
                "MAP 7 0",       "FOCUS 7 0",     "STATUS 7 0 about:blank"};

            if (step == 3) {
                snprintf(buf, cap, "FRAME 7 png 422 223 %u",
                         (unsigned)sizeof(blank_png));
            } else if (step == 4) {
                memcpy(buf, blank_png, sizeof(blank_png));
                frame.flags = CURLWS_BINARY;
                *n = sizeof(blank_png);
                return CURLE_OK;
            } else {
                strcpy(buf, full[step]);
            }
            if (step == 7) {
                page_reply = 0;
            }
        } else if (page_reply == 7 || page_reply == 8) {
            static const char *const reply[] = {
                "TITLE 7 Local", "HISTORY 7 0 0", "SIZE 7 422 223 0",
                "MAP 7 0",       "FOCUS 7 0",     "STATUS 7 0 about:blank"};

            if (page_reply == 8 && !step) {
                strcpy(buf, !strncmp(last_action, "NEXT ", 5) ? "MATCH 7 2 3"
                                                              : "MATCH 7 1 3");
            } else {
                step -= page_reply == 8;
                strcpy(buf, reply[step]);
                if (step == 5) {
                    page_reply = 0;
                }
            }
        } else if (page_reply >= 4) {
            static const char *const update[] = {"CHANGED 7",
                                                 "TITLE 7 Painted",
                                                 "HISTORY 7 0 0",
                                                 "SIZE 7 422 223 0",
                                                 NULL,
                                                 NULL,
                                                 NULL,
                                                 NULL,
                                                 "MAP 7 0",
                                                 "FOCUS 7 none",
                                                 "STATUS 7 0 about:blank"};

            if (page_reply == 5 && step == 4) {
                page_step = 9;
                step = 8;
            }
            if (page_reply == 9 && step == 4) {
                snprintf(buf, cap, "FRAME 7 gif 422 223 %u",
                         (unsigned)sizeof(sample_gif));
            } else if (page_reply == 9 && step == 5) {
                unsigned char *gif = buf;

                /* One red pixel on a full-size GIF logical screen. */
                memcpy(gif, sample_gif, sizeof(sample_gif));
                gif[6] = 422 & 255;
                gif[7] = 422 >> 8;
                gif[8] = 223;
                gif[13] = 255;
                frame.flags = CURLWS_BINARY;
                *n = sizeof(sample_gif);
                page_step = 8;
                return CURLE_OK;
            } else if (page_reply == 6 && (step == 4 || step == 6)) {
                snprintf(buf, cap, "FRAME 7 gif 1 1 %u %d 8",
                         (unsigned)sizeof(sample_gif), step == 4 ? 21 : 25);
            } else if (page_reply == 6 && (step == 5 || step == 7)) {
                memcpy(buf, sample_gif, sizeof(sample_gif));
                ((unsigned char *)buf)[13] = 255; /* palette entry zero is red */
                frame.flags = CURLWS_BINARY;
                *n = sizeof(sample_gif);
                return CURLE_OK;
            } else if (step == 4 || step == 6) {
                snprintf(buf, cap, "FRAME 7 png 1 1 %u %d 8",
                         (unsigned)sizeof(speed_png), step == 4 ? 9 : 17);
            } else if (step == 5 || step == 7) {
                memcpy(buf, speed_png, sizeof(speed_png));
                frame.flags = CURLWS_BINARY;
                *n = sizeof(speed_png);
                return CURLE_OK;
            } else if (page_reply == 4 && step == 8) {
                staged_bytes = kyu_bytes();
                strcpy(buf, update[step]);
            } else if (page_reply == 5 && step == 1) {
                strcpy(buf, "TITLE 7");
            } else {
                strcpy(buf, update[step]);
            }
            if (step == 10) {
                page_reply = 0;
            }
        } else if (page_reply == 1) {
            if (step == 4) {
                snprintf(buf, cap, "FRAME 23 png 422 223 %u",
                         (unsigned)sizeof(page_png));
            } else if (step == 5) {
                memcpy(buf, page_png, sizeof(page_png));
                frame.flags = CURLWS_BINARY;
                *n = sizeof(page_png);
                return CURLE_OK;
            } else {
                strcpy(buf, created[step]);
            }
            if (step == 8) {
                page_reply = 0;
            }
        } else {
            strcpy(buf, page_reply == 2 && !step ? "PAGES 1" : list[step]);
            if (step == (page_reply == 2 ? 1 : 2)) {
                page_reply = 0;
            }
        }
        *n = strlen(buf);
        return CURLE_OK;
    }
    if (ws_step == ws_limit) return CURLE_AGAIN;
    if (!ws_ready || (!ws_nav && ws_step >= 12) || ws_step >= 20) return CURLE_AGAIN;
    frame.flags = CURLWS_TEXT;
    *meta = &frame;
    if (ws_limit == -2) {
        strcpy(buf, "SHUTDOWN maintenance");
        *n = strlen(buf);
        ws_limit = 1;
        ws_step++;
        return CURLE_OK;
    }
    if (ws_limit == -3) return CURLE_RECV_ERROR;
    if (resume_batch && reject_resume) {
        resume_batch = reject_resume = 0;
        strcpy(buf, "ERROR resume failed");
        *n = strlen(buf);
        close_delay = 1;
        return CURLE_OK;
    }
    if (resume_batch && i == 3) {
        resume_batch = 0;
        strcpy(buf, "PAGES 1");
        *n = strlen(buf);
        return CURLE_OK;
    }
    if (pages_mode && i == 1) {
        strcpy(
            buf,
            "FEATURES scroll multipage partial resume search updates newpage auth upload");
        *n = strlen(buf);
        ws_step++;
        return CURLE_OK;
    }
    if (i == 7) {
        snprintf(buf, cap, "FRAME 7 png 422 223 %u", (unsigned)size);
    } else if (i == 8) {
        memcpy(buf, png, size);
        frame.flags = CURLWS_BINARY;
    } else if (i == 9 && show_areas) {
        static const char *const map[] = {
            "MAP 7 4", "AREA 7 0 10 10 20 12 a https://example.org",
            "AREA 7 1 30 10 20 12 input", "AREA 7 2 50 10 20 12 textarea",
            "AREA 7 3 70 10 20 12 button"};

        strcpy(buf, map[area_index++]);
        *n = strlen(buf);
        if (area_index < 5) return CURLE_OK;
        area_index = 0;
    } else {
        if (report_position && i == 6) {
            strcpy(buf, "SIZE 7 600 600 1 28 90");
        } else if (overflow && i == 6) {
            snprintf(buf, cap, "SIZE 7 %d %d 1", overflow & 1 ? 600 : 422,
                     overflow & 2 ? 600 : 223);
        } else if (ws_nav && i == 5) {
            strcpy(buf, "HISTORY 7 1 1");
        } else if (ws_nav && i == 10) {
            strcpy(buf, "FOCUS 7 0");
        } else {
            strcpy(buf, i == 11 && ws_nav ? "STATUS 7 0 https://site.test/fixture"
                                          : replies[i]);
        }
    }
    *n = i == 8 ? size : strlen(buf);
    ws_step++;
    return CURLE_OK;
}

const CurlWsApi *
__wrap_finder_curl_websocket(void)
{
    static const CurlWsApi ws = {sizeof(CurlWsApi), ws_init,   ws_cleanup,
                                 ws_attach,         ws_attach, ws_perform,
                                 ws_info,           ws_send,   ws_recv};

    return &ws;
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
    if (pages_mode && option == CURLOPT_READFUNCTION) {
        upload_read = va_arg(args, curl_read_callback);
    } else if (pages_mode && option == CURLOPT_READDATA) {
        upload_data = va_arg(args, void *);
    } else if (pages_mode && option == CURLOPT_POST) {
        upload_posts++;
        upload_bytes = 0;
    }
    if (pages_mode && option == CURLOPT_CUSTOMREQUEST) {
        check(!strcmp(va_arg(args, const char *), "DELETE")
                  && strstr(page_url, "/upload") != NULL,
              "Picker cancellation uses DELETE");
        deletes++;
    }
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
        wrp_write_body = (curl_write_callback)va_arg(args, const void *);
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
    *va_arg(args, long *) = pages_mode && grant_running ? 204
                            : (speed_request || speed_capture) && speed_unavailable
                                ? 404
                                : 200;
    va_end(args);
    return CURLE_OK;
}

static CURLcode
mock_speed_test(void)
{
    static const char *const accept[WRP_TYPE_COUNT] = {"image/x-ab8",  "image/x-abm",
                                                       "image/x-abm3", "image/gif",
                                                       "image/png",    "image/jpeg"};
    UiState *ui;
    unsigned long step;
    const unsigned char *body;
    size_t size;

    ui = ui_get();
    step = (unsigned long)speed_requests % WRP_TYPE_COUNT;
    speed_requests++;
    check(ui->progress_open && ui->progress.done == step
              && ui->progress.total == WRP_TYPE_COUNT,
          "speed test advances the visible progress bar for each format");
    check(strcmp(speed_accept, accept[step]) == 0
              && (step < WRP_TYPE_PNG ? strstr(speed_url, "?w=") != NULL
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
    if (step != (speed_apply ? WRP_TYPE_JPEG : WRP_TYPE_PNG)) {
        plat_pause_ms(100);
    }
    if (step == WRP_TYPE_ABM) {
        body = kyu_fix_abm;
        size = sizeof(kyu_fix_abm);
    } else if (step == WRP_TYPE_GIF) {
        body = (const unsigned char *)"GIF89a bad image";
        size = strlen((const char *)body);
    } else if (step == WRP_TYPE_PNG) {
        body = speed_png;
        size = sizeof(speed_png);
    } else if (step == WRP_TYPE_JPEG) {
        body = speed_jpeg;
        size = sizeof(speed_jpeg);
    }
    /* AB8 gets a fallback. */
    return wrp_write_body((char *)body, 1, size, write_data) == size
               ? CURLE_OK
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
        return wrp_write_body(body, 1, size, write_data) == size ? CURLE_OK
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
    if (wrp_write_body(body, 1, size, write_data) != size) return CURLE_WRITE_ERROR;
    if (image_request) {
        for (sent = 0; sent < slice_padding; sent += sizeof(padding)) {
            if (wrp_write_body(padding, 1, sizeof(padding), write_data)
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
    if (pages_mode && !strncmp(line, "Content-Disposition:", 20)) {
        /* DJGPP may return the 8.3 name in lower case. */
        fprintf(report, "Fixture %s\n", line);
        if (!strcasecmp(line,
                        "Content-Disposition: attachment; filename=\"TEST.BIN\"")) {
            upload_name++;
        }
    }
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
    if (!strcmp(ui->dialog.message, "Example login\nTest account")) {
        check(!ui->dialog.edit.focused && !strcmp(ui->dialog.field, "demo")
                  && ui->dialog.edit.sel_a == 0 && ui->dialog.edit.sel_b == 4,
              "Prefilled username leaves focus on Password");
        memset(&ev, 0, sizeof(ev));
        ev.type = GREV_KEY;
        ev.p2 = GRKEY_KEYCODE;
        ev.p1 = GrKey_Return;
        ui_dialog_handle_key(&ev);
        return;
    }
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p2 = GRKEY_KEYCODE;
    if (!strcmp(ui->dialog.message, "Close Kyushiki and all open pages?")) {
        close_prompts++;
        check(!strcmp(ui->dialog.btn_left, "Cancel")
                  && !strcmp(ui->dialog.btn_right, "Close"),
              "Browser close offers Cancel and Close");
        ev.p1 = cancel_close ? GrKey_Escape : GrKey_Return;
        ui_dialog_handle_key(&ev);
        return;
    }
    if (!strcmp(ui->dialog.message, "Changing settings will close all PRP pages.")) {
        switch_prompts++;
        ev.p1 = cancel_switch ? GrKey_Escape : GrKey_Return;
        ui_dialog_handle_key(&ev);
        return;
    }
    if (!strncmp(ui->dialog.message, "From https://site:8443\n\n", 24)) {
        dialog_shown++;
        check(!strcmp(ui->dialog.btn_right, "OK")
                  && !!ui->dialog.btn_left[0] == (dialog_case != 0),
              "Site origin is separate and only alerts omit Cancel");
        if (dialog_case == 4) {
            dialog_step = 3;
            return;
        }
        if (!dialog_case) {
            check(strstr(ui->dialog.message, "Hello\nthere") != NULL,
                  "Alert displays the decoded line break");
        }
        if (dialog_case == 2 || dialog_case == 3) {
            check(ui->dialog.has_field && ui->dialog.edit.focused
                      && !strcmp(ui->dialog.field,
                                 dialog_case == 2 ? "Ada Lovelace" : ""),
                  "Prompt waits for its default and focuses the field");
            if (dialog_case == 2) {
                ev.p1 = GrKey_BackSpace;
                ui_dialog_handle_key(&ev);
            } else {
                strcpy(ui->dialog.field, " A\\B ");
            }
        }
        ev.p1 = dialog_case < 2 ? GrKey_Escape : GrKey_Return;
        ui_dialog_handle_key(&ev);
        return;
    }
    if (pages_mode && !strcmp(ui->dialog.btn_right, "Login")) {
        const char *input = "a\tb :c";

        check(ui->dialog.icon == icon_key() && ui->dialog.has_field == 2
                  && ui->dialog.focus_btn == 0 && !*ui->dialog.field
                  && !strcmp(ui->dialog.message,
                             "Authentication required\nRealm: Test account"),
              "Login opens with key, challenge and blank username");
        login_count++;
        if (login_count == 1) {
            while (*input) {
                ev.p1 = *input == '\t' ? GrKey_Tab : *input;
                ui_dialog_handle_key(&ev);
                input++;
            }
            ev.p1 = GrKey_Return;
        } else {
            ev.p1 = GrKey_Escape;
        }
        ui_dialog_handle_key(&ev);
        return;
    }
    if (show_areas && !strcmp(ui->dialog.message, "Text to send")) {
        check(ui->dialog.has_field && !ui->dialog.edit.masked,
              "PRP KB shows plain text");
        strcpy(ui->dialog.field, "abc");
        ev.p1 = GrKey_Return;
    } else if (!strcmp(ui->dialog.message, "JPEG quality (1-100)")) {
        strcpy(ui->dialog.field, "83");
        ev.p1 = GrKey_Return;
    } else if (!strcmp(ui->dialog.btn_right, "Remove")) {
        remove_prompts++;
        ev.p1 = cancel_remove ? GrKey_Escape : GrKey_Return;
    } else if (!strcmp(ui->dialog.btn_right, "Download")) {
        if (grant_running) {
            check(strstr(ui->dialog.message, grant_name) != NULL,
                  "PRP confirmation names the offered file");
        }
        ev.p1 = GrKey_Return;
    } else if (strcmp(ui->dialog.btn_right, "Run test") == 0) {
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
pointer_with_modifiers(int x, int y, int button, int modifiers)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = button;
    ev.kbstat = modifiers;
    ev.p2 = x;
    ev.p3 = y;
    ui_dispatch(&ev);
}

static void
pointer(int x, int y, int button)
{
    pointer_with_modifiers(x, y, button, 0);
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
text_at(int x, int y, const char *label, const GrFont *font)
{
    const unsigned char *glyph;
    int i, col, row;

    for (i = 0; label[i] != '\0'; i++) {
        glyph = (const unsigned char *)GrFontCharBitmap(font, label[i]);
        for (row = 0; row < 8; row++) {
            for (col = 0; col < (int)font->h.width; col++) {
                if (GrPixel(x + i * font->h.width + col, y + row)
                    != ((glyph[row] & (0x80 >> col)) ? GrBlack() : GrWhite())) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static int
debug_text(int x, int y, const char *label)
{
    int i;

    for (i = 0; i < 15; i++) {
        if (text_at(x + 172, y + 40 + i * UI_LIST_ROW_H, label, &GrFont_PC6x8)) {
            return FINDER_TRUE;
        }
    }
    return FINDER_FALSE;
}

static int
page_error_visible(UiWindow *doc, const char *message)
{
    int x, y, w, h, width = 8 * strlen(message) + 32;

    ui_frame();
    ui_window_scroll_rect(doc, &x, &y, &w, &h);
    if (text_at(x + 4, y + 4, message, &GrFont_PC6x8)) return 0;
    x += (w - width) / 2;
    y += (h - 36) / 2;
    return GrPixel(x, y) == GrBlack() && GrPixel(x + 1, y + 1) == GrWhite()
           && GrPixel(x + 2, y + 2) == GrWhite() && GrPixel(x + 3, y + 3) == GrBlack()
           && GrPixel(x + 4, y + 4) == GrBlack() && GrPixel(x + 5, y + 5) == GrWhite()
           && GrPixel(x + width - 1, y + 35) == GrBlack()
           && text_at(x + 16, y + 14, message, &GrFont_PC8x8);
}

static int
footer_text(UiWindow *doc, const char *label, int align_right)
{
    int x, y, w, h;

    ui_frame();
    ui_window_scroll_rect(doc, &x, &y, &w, &h);
    if (!align_right) {
        int divider = doc->footer_scroll_left ? 44 : 26;
        const char *protocol = !doc->footer_scroll_left                      ? "WRP"
                               : doc->fixed_top >= UI_INFOSTRIP_H + UI_TAB_H ? "PRP L2"
                                                                             : "PRP L1";

        if (!text_at(x + 4, y + h + (doc->fixed_bottom - 8) / 2, protocol,
                     &GrFont_PC6x8))
            return 0;
        {
            int row;

            for (row = 0; row < doc->fixed_bottom; row++) {
                if (GrPixel(x + divider, y + h + row) != ui_color_black()) {
                    return 0;
                }
            }
        }
        x += divider + 5;
    } else {
        x += w - 4 - 6 * (int)strlen(label);
    }
    y += h + (doc->fixed_bottom - 8) / 2;
    return text_at(x, y, label, &GrFont_PC6x8);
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
test_bookmarks(UiWindow *doc)
{
    UiMenu *menu;
    UiWindow *list;
    const UiTextField *field;
    const char *p;
    int x, y, w, h, i, id, requests;

    menus_apply_front();
    menu = menu_named("Bookmarks");
    check(menu && menu->nitems == 6 && menu->items[2].separator
              && strstr(menu->items[3].label, "GitHub")
              && strstr(menu->items[3].label, "/dos-finder")
              && !strcmp(menu->items[4].label, "Github - Page Render Protocol")
              && !strcmp(menu->items[5].label, "Github - Web Rendering Proxy"),
          "new bookmarks appear in DOS Finder, PRP, WRP order");
    if (!menu) return;
    menus_handle_command(CMD_KYU_BOOKMARKS);
    for (i = 0; i < 3; i++) {
        type_key(GrKey_Delete);
    }
    type_key(GrKey_Escape);
    menus_apply_front();
    menu = menu_named("Bookmarks");
    check(menu && menu->nitems == 2 && !menu->items[0].disabled
              && !strcmp(menu->items[0].label, "Add as bookmark")
              && !strcmp(menu->items[1].label, "Bookmarks"),
          "empty Bookmarks menu has two commands");
    if (!menu) return;
    ui_window_content_rect(doc, &x, &y, &w, &h);
    x += 4 + 4 * 27 + 11;
    y += 8;
    ui_frame();
    check(GrPixel(x, y) == GrWhite() && GrPixel(x, y - 5) == GrBlack()
              && ui_cursor_at(x + 22, y) == UI_CUR_IBEAM,
          "an outlined star sits immediately before the address");
    pointer(x, y, GRMOUSE_LB_PRESSED);
    pointer(x, y, GRMOUSE_LB_RELEASED);
    field = ui_active_edit_field(ui_get());
    check(find_titled("Add bookmark", UI_WK_DIALOG) >= 0 && field && field->sel_b == 17,
          "star selects the WRP destination as the default name");
    if (!field) return;
    type_key('A');
    type_key(GrKey_Return);
    ui_frame();
    check(GrPixel(x, y) == GrBlack(), "saving the displayed WRP page fills the star");
    remove_prompts = 0;
    cancel_remove = 1;
    pointer(x, y, GRMOUSE_LB_PRESSED);
    pointer(x, y, GRMOUSE_LB_RELEASED);
    ui_frame();
    check(remove_prompts == 1 && GrPixel(x, y) == GrBlack(),
          "Cancel preserves the filled star");
    cancel_remove = 0;
    pointer(x, y, GRMOUSE_LB_PRESSED);
    pointer(x, y, GRMOUSE_LB_RELEASED);
    ui_frame();
    check(remove_prompts == 2 && GrPixel(x, y) == GrWhite()
              && GrPixel(x, y - 5) == GrBlack(),
          "removing the only matching URL restores the outline");
    menus_apply_front();
    check(menu_named("Bookmarks")->items[0].shortcut == GrKey_Control_D,
          "Add as bookmark advertises Ctrl+D");
    type_key_with_modifiers(GrKey_Control_D, GRKBS_CTRL);
    check(find_titled("Add bookmark", UI_WK_DIALOG) >= 0, "Ctrl+D opens Add bookmark");
    type_key('A');
    type_key(GrKey_Return);
    menus_apply_front();
    menus_handle_command(CMD_KYU_BOOK_ADD);
    type_key('X');
    type_key(GrKey_Escape);
    menus_apply_front();
    menus_handle_command(CMD_KYU_BOOKMARKS);
    id = find_titled("Bookmarks", UI_WK_DIALOG);
    check(id >= 0 && ui_window_front() == id, "Bookmarks opens the manager");
    if (id < 0) return;
    list = &ui_get()->windows[id];
    ui_window_content_rect(list, &x, &y, &w, &h);
    ui_frame();
    check(list->fixed_top == UI_INFOSTRIP_H + UI_LIST_HEADER_H
              && text_at(x + 12, y + 5, "Add", &GrFont_PC6x8)
              && text_at(x + 50, y + 5, "Remove", &GrFont_PC6x8)
              && text_at(x + 106, y + 5, "Edit", &GrFont_PC6x8),
          "compact Bookmarks buttons use address bar typography");
    for (i = 1; i < 6; i++) {
        pointer(x + 21, y + 9, GRMOUSE_LB_PRESSED);
        pointer(x + 21, y + 9, GRMOUSE_LB_RELEASED);
        if (!ui_active_edit_field(ui_get())) break;
        type_key('A' + i);
        type_key(GrKey_Tab);
        for (p = "https://example.org/"; *p; p++) {
            type_key(*p);
        }
        type_key('0' + i);
        type_key(GrKey_Return);
    }
    ui_frame();
    menus_apply_front();
    menu = menu_named("Bookmarks");
    check(list->content_h == 96 && menu && menu->nitems == 8 && menu->items[2].separator
              && !strcmp(menu->items[7].label, "E"),
          "six rows expose only the first five menu names");
    if (!menu || list->content_h != 96) return;
    pointer(x + w + UI_SCROLL_W - 43, y + 8, GRMOUSE_LB_PRESSED);
    pointer(x + w + UI_SCROLL_W - 43, y + 8, GRMOUSE_LB_RELEASED);
    menus_apply_front();
    check(!strcmp(menu_named("Bookmarks")->items[7].label, "F"),
          "Up moves the sixth bookmark into the menu");
    type_key(GrKey_Tab);
    type_key(GrKey_Return);
    menus_apply_front();
    check(!strcmp(menu_named("Bookmarks")->items[7].label, "E"),
          "Tab and Return on Down move the same bookmark back");
    pointer(x + w + UI_SCROLL_W - 43, y + 8, GRMOUSE_LB_PRESSED);
    pointer(x + w + UI_SCROLL_W - 43, y + 8, GRMOUSE_LB_RELEASED);
    pointer(x + w + UI_SCROLL_W - 16, y + 8, GRMOUSE_LB_PRESSED);
    pointer(x + w + UI_SCROLL_W - 16, y + 8, GRMOUSE_LB_RELEASED);
    menus_apply_front();
    check(!strcmp(menu_named("Bookmarks")->items[7].label, "E"),
          "rightmost Down glyph moves the selected bookmark");
    pointer(x + w + UI_SCROLL_W - 43, y + 8, GRMOUSE_LB_PRESSED);
    pointer(x + w + UI_SCROLL_W - 43, y + 8, GRMOUSE_LB_RELEASED);
    pointer(x + 118, y + 9, GRMOUSE_LB_PRESSED);
    pointer(x + 118, y + 9, GRMOUSE_LB_RELEASED);
    type_key('Z');
    type_key(GrKey_Return);
    menus_apply_front();
    check(!strcmp(menu_named("Bookmarks")->items[7].label, "Z"), "Edit keeps priority");
    type_key(GrKey_Delete);
    menus_apply_front();
    check(list->content_h == 80
              && !strcmp(menu_named("Bookmarks")->items[7].label, "E"),
          "Remove promotes the next bookmark");
    requests = page_requests;
    menus_handle_command(CMD_KYU_BOOK_0 + 4);
    check(page_requests == requests + 1 && strstr(page_url, "example.org%2F4")
              && ui_window_front() == (int)(doc - ui_get()->windows),
          "menu visits the matching saved URL");
    ui_window_raise(id);
    type_key(GrKey_Escape);
    check(!list->in_use && doc->in_use, "Esc closes just the manager");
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
    check(page_error_visible(doc, "Cannot open this page."),
          "WRP failure uses the centered alert frame in the scrolled viewport");
    refresh_fail = 0;
    ui_window_content_rect(doc, &x, &y, &w, &h);
    pointer(x + 4 + 27 + 11, y + 9, GRMOUSE_LB_PRESSED);
    pointer(x + 4 + 27 + 11, y + 9, GRMOUSE_LB_RELEASED);
    check(page_requests == captures + 2, "WRP Forward icon stays disabled");
    x += 4 + 3 * 27 + 11;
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
    check(page_error_visible(doc, "Cannot show this page."),
          "WRP decode failure uses the page error frame");
    slice_size = valid_size;
    password_page = 0;
    menus_handle_command(CMD_KYU_RELOAD);
    check(footer_text(doc, "Done in ", 0) && key_posts == 2
              && !page_error_visible(doc, "Cannot show this page."),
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
    x = ui_field_text_x(x + 4 + 5 * 27);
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
    char value[WRP_TYPE_N];
    int found;

    memset(&store, 0, sizeof(store));
    found = app_storage_get(&store, KYU_ID, "wrp_type", value, sizeof(value));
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
    check(speed_setup_prompts == 2 && speed_requests == WRP_TYPE_COUNT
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
    check(speed_requests == WRP_TYPE_COUNT + 1 && speed_results == 1
              && !ui_get()->progress_open && slices == requests && saved_type("ab8"),
          "Escape cancels an active test without applying or recapturing");
    speed_requests = 0;
    speed_unavailable = 1;
    menus_handle_command(CMD_KYU_SPEED_TEST);
    speed_unavailable = 0;
    check(speed_requests == WRP_TYPE_PNG && speed_captures == 4 && speed_results == 1
              && speed_errors == 1 && !ui_get()->progress_open && saved_type("ab8")
              && plat_block_direct_bytes() == bytes,
          "an unavailable test reports failure and preserves settings and the page");
    speed_requests = 0;
    slice_body = (char *)speed_jpeg;
    slice_size = sizeof(speed_jpeg);
    speed_apply = 1;
    menus_handle_command(CMD_KYU_SPEED_TEST);
    speed_apply = 0;
    check(speed_requests == WRP_TYPE_COUNT && speed_captures == 6 && speed_results == 2
              && strstr(speed_result, "JPEG (") && strstr(speed_result, "ms)")
              && saved_type("jpg") && slices == requests + 1
              && !ui_get()->progress_open,
          "retry can recommend JPEG and Apply saves it and recaptures the page");
}

static int
saved(const char *name, const char *expected)
{
    AppStorage store = {0};
    char buf[128];
    int found = app_storage_get(&store, KYU_ID, name, buf, sizeof(buf));

    app_storage_dispose(&store);
    return expected ? found == 1 && !strcmp(buf, expected) : found == 0;
}

static void
select_protocol(int prp)
{
    int i;

    menus_handle_command(CMD_KYU_SETTINGS);
    for (i = 0; i < 3; i++) {
        type_key(GrKey_BackTab);
    }
    type_key(GrKey_Return);
    check(ui_get()->windows[ui_window_front()].pop_open, "Protocol choice opens");
    type_key(prp ? GrKey_End : GrKey_Home);
    type_key(GrKey_Return);
    for (i = 0; i < 3; i++) {
        type_key(GrKey_Tab);
    }
}

static void
test_choices(void)
{
    UiWindow *w;
    int x, y, width, height;

    menus_handle_command(CMD_KYU_SETTINGS);
    w = &ui_get()->windows[ui_window_front()];
    ui_window_content_rect(w, &x, &y, &width, &height);
    x += 175;
    y += 31;
    pointer(x + 10, y + 8, GRMOUSE_LB_PRESSED);
    pointer(x + 10, y + 8, GRMOUSE_LB_RELEASED);
    check(w->pop_open && w->pop_x == x && w->pop_y == y && w->pop_h == 34,
          "Protocol opens on its face and stays up after the opening click");
    pointer(x + 10, y + 24, GRMOUSE_LB_PRESSED);
    pointer(x + 10, y + 24, GRMOUSE_LB_RELEASED);
    check(!w->pop_open && w->h == 296, "second click selects Level 1 PRP settings");
    ui_window_content_rect(w, &x, &y, &width, &height);
    x += 175;
    y += 31;
    pointer(x + 10, y + 176, GRMOUSE_LB_PRESSED);
    pointer(x + 10, y + 176, GRMOUSE_LB_RELEASED);
    check(w->pop_open && w->pop_x == x && w->pop_y == y + 168 && w->pop_h == 82,
          "Typing delay opens five standard rows in Level 1");
    type_key(GrKey_End);
    type_key(GrKey_Escape);
    check(!w->pop_open && saved("prp_debounce", "500"),
          "Escape leaves the delay unchanged");
    type_key(GrKey_Return);
    check(w->pop_open && w->pop_h == 82, "Typing delay retains keyboard focus");
    pointer(x + 10, y + 192, GRMOUSE_LB_PRESSED);
    pointer(x + 10, y + 192, GRMOUSE_LB_RELEASED);
    check(!w->pop_open, "Typing delay accepts a second click");
    pointer(x + 10, y + 176, GRMOUSE_LB_PRESSED);
    pointer(x + 10, y + 224, GRMOUSE_LB_RELEASED);
    check(!w->pop_open, "Typing delay accepts drag selection");
    pointer(x + 10, y + 128, GRMOUSE_LB_PRESSED);
    pointer(x + 10, y + 128, GRMOUSE_LB_RELEASED);
    check(w->pop_open && w->pop_y == y + 120 && w->pop_h == 34,
          "Level opens on the face with both levels");
    type_key(GrKey_End);
    type_key(GrKey_Return);
    check(!w->pop_open && w->h == 408 && saved("prp_level", "1"),
          "Level selection expands Settings without saving");
    ui_window_content_rect(w, &x, &y, &width, &height);
    pointer(x + 225, y + 320, GRMOUSE_LB_PRESSED);
    pointer(x + 225, y + 320, GRMOUSE_LB_RELEASED);
    check(w->pop_open && w->pop_h == 146 && w->pop_y + w->pop_h <= 480,
          "Inactive tabs opens all nine rows within the screen");
    type_key(GrKey_End);
    type_key(GrKey_Escape);
    check(!w->pop_open, "Escape dismisses the inactive tab list");
    type_key(GrKey_Return);
    pointer(x + 225, w->pop_y + 24, GRMOUSE_LB_PRESSED);
    pointer(x + 225, w->pop_y + 24, GRMOUSE_LB_RELEASED);
    check(!w->pop_open, "Inactive tabs accepts a second click");
    pointer(x + 225, y + 320, GRMOUSE_LB_PRESSED);
    pointer(x + 225, w->pop_y + 56, GRMOUSE_LB_RELEASED);
    check(!w->pop_open, "Inactive tabs accepts drag selection");
    x += 175;
    y += 31;
    if (w->pop_open) {
        type_key(GrKey_Escape);
    }
    pointer(x + 10, y + 8, GRMOUSE_LB_PRESSED);
    pointer(x + 10, y + 24, GRMOUSE_LB_RELEASED);
    check(!w->pop_open, "drag from the button into row two selects on release");
    if (w->pop_open) {
        type_key(GrKey_Escape);
    }
    type_key(GrKey_Escape);
}

static void
test_site_dialogs(void)
{
    int i;

    for (i = 0; i < 5; i++) {
        int shown = dialog_shown, replies = dialog_replies;

        dialog_case = i;
        dialog_step = 1;
        wait_for_work(70);
        wait_for_work(70);
        check(dialog_shown == shown + 1 && dialog_replies == replies + (i != 4)
                  && !ui_get()->dialog_open && !dialog_step,
              "Answer once or withdraw a live dialog on DIALOGEND");
    }
}

static void
test_prp_live_scroll(UiWindow *doc)
{
    int x, y, w, h, vx, vy, vh, track, thumb, grab, hx, hy;
    int live = ui_live_scroll();
    int requests = scroll_requests;

    ui_set_live_scroll(1);
    ui_window_scroll_rect(doc, &x, &y, &w, &h);
    ui_vscroll_rect(doc, &vx, &vy, &vh);
    track = vh - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, h, doc->content_h);
    grab =
        vy + UI_ARROW + ui_thumb_pos(track, thumb, 90, h, doc->content_h) + thumb / 2;
    pointer(vx + 2, grab, GRMOUSE_LB_PRESSED);
    pointer_move(vx + 2, vy + UI_ARROW);
    wait_for_work(140);
    ui_frame();
    check(doc->scroll_y == 0 && GrPixel(x + 10, y + 89) == ui_hw_white()
              && GrPixel(x + 10, y + 90) == ui_hw_black()
              && !strcmp(last_action, "REFRESH 7\n"),
          "PRP drags the last frame down from the reported Y without a request");
    wait_for_work(1050);
    wait_for_work(70);
    check(scroll_requests == requests + 1
              && !strcmp(last_action, "SCROLL 7 28 0 -1 -1\n"),
          "A one-second pause renders the held vertical thumb position");
    pointer(vx + 2, vy + UI_ARROW, GRMOUSE_LB_RELEASED);
    wait_for_work(140);
    wait_for_work(70);
    ui_frame();
    check(scroll_requests == requests + 1
              && !strcmp(last_action, "SCROLL 7 28 0 -1 -1\n") && doc->scroll_y == 90
              && GrPixel(x + 10, y + 89) == ui_hw_black(),
          "PRP release keeps the returned position without another request");

    hx = x + doc->footer_scroll_left;
    hy = doc->y + doc->h - UI_FRAME - UI_SCROLL_W + 2;
    track = w - doc->footer_scroll_left - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, w, doc->content_w);
    grab =
        hx + UI_ARROW + ui_thumb_pos(track, thumb, 28, w, doc->content_w) + thumb / 2;
    pointer(grab, hy, GRMOUSE_LB_PRESSED);
    pointer_move(x + w - UI_ARROW, hy);
    wait_for_work(140);
    ui_frame();
    check(doc->scroll_x == 178 && GrPixel(x + w - 151, y + 10) == ui_hw_black()
              && GrPixel(x + w - 150, y + 10) == ui_hw_white()
              && !strcmp(last_action, "SCROLL 7 28 0 -1 -1\n"),
          "PRP horizontal drag exposes white beside the cached frame");
    pointer(x + w - UI_ARROW, hy, GRMOUSE_LB_RELEASED);
    wait_for_work(300);
    wait_for_work(70);
    check(scroll_requests == requests + 1, "Horizontal release waits for scroll idle");
    wait_for_work(750);
    wait_for_work(70);
    check(!strcmp(last_action, "SCROLL 7 178 90 -1 -1\n") && doc->scroll_x == 28,
          "PRP horizontal release respects the returned position");

    requests = scroll_requests;
    ws_limit = 14;
    pointer(x + 10, y + 10, GRMOUSE_B5_PRESSED);
    pointer(x + 10, y + 10, GRMOUSE_B5_RELEASED);
    pointer(x + 10, y + 10, GRMOUSE_B5_PRESSED);
    wait_for_work(70);
    check(scroll_requests == requests + 1
              && !strcmp(last_action, "SCROLL 7 0 48 10 10\n") && doc->scroll_x == 28
              && doc->scroll_y == 90,
          "The first wheel notch targets the viewport without moving the thumbs");
    menus_apply_front();
    check(ws_step == 14 && !menu_command(menu_named("Navigate"), CMD_KYU_STOP)->disabled
              && !menu_command(menu_named("Navigate"), CMD_KYU_REFRESH)->disabled
              && !menu_command(menu_named("Navigate"), CMD_KYU_RELOAD)->disabled,
          "Level 1 scroll keeps Refresh and Reload and allows Stop");
    ws_limit = 20;
    wait_for_work(70);
    wait_for_work(70);
    check(scroll_requests == requests + 2
              && !strcmp(last_action, "SCROLL 7 0 48 10 10\n") && doc->scroll_y == 90,
          "An identical notch survives the pending snapshot and unchanged SIZE");
    pointer(x + 25, y + 30, GRMOUSE_B4_PRESSED);
    wait_for_work(70);
    check(scroll_requests == requests + 3
              && !strcmp(last_action, "SCROLL 7 0 -48 25 30\n"),
          "Wheel up sends a negative delta at the new pointer position");
    ui_set_live_scroll(live);
}

static void
stage_window(const char *frame)
{
    AppStorage store = {0};

    check(!app_storage_set(&store, KYU_ID, "window", frame)
              && !app_storage_commit(&store, KYU_ID),
          "stage window settings");
    app_storage_dispose(&store);
}

static void
test_window_restore(void)
{
    UiWindow *w;
    int page, pass;

    app_launch_id(KYU_ID);
    page = ui_window_front();
    if (page < 0) {
        check(0, "launch Kyushiki for window restore");
        return;
    }
    w = &ui_get()->windows[page];
    w->x = 35;
    w->y = 63;
    w->w = 505;
    w->h = 321;
    ui_window_zoom_toggle(w);
    close_page(page);

    for (pass = 0; pass < 4; pass++) {
        app_launch_id(KYU_ID);
        page = ui_window_front();
        check(page >= 0, "relaunch Kyushiki for window restore");
        if (page < 0) return;
        w = &ui_get()->windows[page];
        if (pass == 0) {
            check(w->zoomed && w->w == UI_SCREEN_W - 2 * UI_ZOOM_MARGIN,
                  "reopen maximized");
            if (w->zoomed) {
                ui_window_zoom_toggle(w);
            }
        }
        if (pass < 2) {
            check(!w->zoomed && w->x == 35 && w->y == 63 && w->w == 505 && w->h == 321,
                  "restore normal frame after zoom and normal close");
        } else if (pass == 2) {
            check(w->x == 0 && w->y == UI_MENUBAR_H && w->w == UI_SCREEN_W
                      && w->h == UI_SCREEN_H - UI_MENUBAR_H,
                  "fit a saved frame from a larger display");
        } else {
            check(!w->zoomed && w->w == 440 && w->h == 280,
                  "ignore incomplete window settings");
        }
        close_page(page);
        if (pass == 1) {
            stage_window("700,500,1600,1200,0");
        } else if (pass == 2) {
            stage_window("10,20,500");
        }
    }
}

static void
test_prp_window(void)
{
    AppStorage store = {0};
    UiState *ui = ui_get();
    const char *p;
    int page, debug, x, y, width, height, requests = page_requests;

    check(!app_storage_set(&store, KYU_ID, "host", "obsolete")
              && !app_storage_set(&store, KYU_ID, "refresh", "8")
              && !app_storage_set(&store, KYU_ID, "wrp_refresh", NULL)
              && !app_storage_set(&store, KYU_ID, "download", "C:/FILES")
              && !app_storage_set(&store, KYU_ID, "other", "keep")
              && !app_storage_commit(&store, KYU_ID),
          "stage mixed legacy and prefixed settings");
    app_storage_dispose(&store);
    app_launch_id(KYU_ID);
    page = ui_window_front();
    check(saved("host", NULL) && saved("refresh", NULL) && saved("wrp_host", "h2")
              && saved("wrp_refresh", "8") && saved("other", "keep")
              && saved("prp_type", "png"),
          "migration preserves prefixed values and unrelated settings");
    menus_apply_front();
    menus_handle_command(CMD_KYU_DEBUG);
    debug = ui_window_front();
    check(debug >= 0 && debug != page && !strcmp(ui->windows[debug].title, "Debug")
              && ui->windows[debug].has_zoom,
          "open resizable Debug before connecting");
    if (debug < 0 || debug == page) return;
    menus_apply_front();
    test_choices();
    /* Change the draft but keep WRP active so Debug sees no protocol switch. */
    select_protocol(1);
    type_key(GrKey_Tab);
    type_key(GrKey_Return);
    type_key(GrKey_End);
    type_key(GrKey_Return);
    for (x = 0; x < 4; x++) {
        type_key(GrKey_BackTab);
    }
    type_key(GrKey_Return);
    type_key(GrKey_Home);
    type_key(GrKey_Return);
    for (x = 0; x < 3; x++) {
        type_key(GrKey_Tab);
    }
    type_key(GrKey_Return);
    check(saved("protocol", "wrp") && saved("prp_level", "2"),
          "WRP saves the inactive Level 2 profile without switching protocols");
    select_protocol(1);
    type_key('x');
    type_key(GrKey_Tab);
    type_key(GrKey_Return);
    type_key(GrKey_Home);
    type_key(GrKey_Return);
    type_key(GrKey_Escape);
    check(saved("protocol", "wrp") && saved("prp_host", ""),
          "cancel discards profile changes");
    check(saved("prp_level", "2"), "cancel restores the saved level");
    select_protocol(1);
    for (p = "home:4173"; *p; p++) {
        type_key(*p);
    }
    type_key(GrKey_Tab);
    type_key(GrKey_Return);
    check(ui->windows[ui_window_front()].pop_open, "Level is a pulldown");
    type_key(GrKey_Home);
    type_key(GrKey_Return);
    type_key(GrKey_BackTab);
    type_key(GrKey_Return);
    check(saved("protocol", "prp") && saved("prp_host", "home:4173")
              && saved("prp_level", "1") && saved("download", "C:/FILES"),
          "save PRP with one shared download folder");
    ui_window_raise(page);
    menus_apply_front();
    type_key(GrKey_Control_L);
    for (p = "/fixture"; *p; p++) {
        type_key(*p);
    }
    type_key(GrKey_Return);
    ui_frame();
    ui_window_scroll_rect(&ui->windows[page], &x, &y, &width, &height);
    check(ws_step == 12 && !strcmp(page_url, "ws://home:4173/prp"),
          "connect to the PRP endpoint using plain WS");
    /* Sample the zero-offset Bayer cell in the 16-color display. */
    check(GrPixel(x + 9, y + 8) == ui_hw_white(),
          "blank PRP PNG displayed through the bundle");
    wait_for_work(40);
    ui_frame();
    check(!strcmp(ui->windows[page].title, "Local - Kyushiki") && !menu_named("Pages"),
          "Level 1 displays the document title without a Pages menu");
    check(ws_nav == 1 && ws_step == 20 && page_requests == requests
              && GrPixel(x + 9, y + 8) == ui_hw_black(),
          "scheduled PRP navigation paints the fixture without WRP");
    menus_apply_front();
    check(menu_command(menu_named("Bookmarks"), CMD_KYU_BOOK_0 + 4)
              && !strcmp(menu_named("Bookmarks")->items[7].label, "E"),
          "PRP reuses WRP bookmarks after bundle unload");
    type_key_with_modifiers(GrKey_Control_D, GRKBS_CTRL);
    check(ui_active_edit_field(ui) && ui_active_edit_field(ui)->sel_b == 5,
          "PRP selects the page title as the bookmark name");
    if (find_titled("Add bookmark", UI_WK_DIALOG) >= 0) {
        int i;
        UiWindow *list;

        type_key(GrKey_Return);
        ui_frame();
        check(GrPixel(x + 4 + 4 * 27 + 11,
                      ui->windows[page].y + UI_FRAME + UI_TITLEBAR_H + 8)
                  == GrBlack(),
              "a PRP bookmark beyond the five menu entries fills the star");
        for (i = 0; i < 7; i++) {
            menus_apply_front();
            menus_handle_command(CMD_KYU_BOOK_ADD);
            if (find_titled("Add bookmark", UI_WK_DIALOG) < 0) break;
            type_key(GrKey_Return);
        }
        menus_apply_front();
        menus_handle_command(CMD_KYU_BOOKMARKS);
        list = &ui->windows[ui_window_front()];
        check(list->content_h == 13 * UI_LIST_ROW_H,
              "PRP appends duplicate bookmarks to the same list");
        type_key(GrKey_End);
        check(list->scroll_y == UI_LIST_ROW_H, "End reveals the thirteenth bookmark");
        {
            int gx = list->x + list->w - UI_FRAME - UI_GROWBOX + 2;
            int gy = list->y + list->h - UI_FRAME - UI_GROWBOX + 2;

            pointer(gx, gy, GRMOUSE_LB_PRESSED);
            check(ui->tracking == UI_TRACK_GROW, "Bookmarks tracks a corner resize");
            pointer_move(gx - 225, gy - 135);
            pointer(gx - 225, gy - 135, GRMOUSE_LB_RELEASED);
            ui_frame();
            check(list->w == 320 && list->h == 137
                      && list->scroll_y == 8 * UI_LIST_ROW_H,
                  "minimum Bookmarks shows five rows and keeps selection visible");
            type_key(GrKey_Home);
            type_key(GrKey_PageDown);
            check(list->scroll_y == UI_LIST_ROW_H,
                  "Page Down uses the resized viewport");
            ui_window_zoom_toggle(list);
            ui_frame();
            check(list->zoomed && list->scroll_y == 0 && list->w > 520,
                  "zoom expands Bookmarks and clamps scrolling");
            ui_window_zoom_toggle(list);
            ui_frame();
            check(list->w == 320 && list->scroll_y == UI_LIST_ROW_H,
                  "restoring Bookmarks reveals the selection");
        }
        type_key(GrKey_Home);
        check(list->scroll_y == 0, "Home reveals the first bookmark");
        type_key(GrKey_Escape);
    }
    ui_window_raise(debug);
    ui_frame();
    ui_window_content_rect(&ui->windows[debug], &x, &y, &width, &height);
    width = ui->windows[debug].w - 2 * UI_FRAME;
    {
        int vx, vy, vh;

        ui_vscroll_rect(&ui->windows[debug], &vx, &vy, &vh);
        check(vy == y + UI_INFOSTRIP_H - 1 && vx == x + width - UI_SCROLL_W,
              "Debug scrollbar starts beside the column headings");
        check(GrPixel(x + width - 2, y + 17) == ui_color_black()
                  && GrPixel(x + width - 2, y + 18) == ui_color_white()
                  && GrPixel(x + width - 2, y + 19) == ui_color_black(),
              "Debug double rule spans the toolbar above the list");
        check(
            GrPixel(x + 6, y + 33) == ui_color_white()
                && GrPixel(x + 6, y + 35) == ui_color_black()
                && GrPixel(vx - 2, y + 35) == ui_color_black()
                && GrPixel(x + 64, y + 34) == ui_color_black(),
            "Debug headings share continuous dividers and one baseline with the list");
    }
    check(ui_cursor_at(x + 24, y + 45) == UI_CUR_NORMAL,
          "Debug rows use the normal arrow cursor");
    check(text_at(x + 4, y + 23, "Time", &GrFont_PC8x8)
              && text_at(x + 68, y + 23, "Prot.", &GrFont_PC8x8)
              && text_at(x + 116, y + 23, "In/Out", &GrFont_PC8x8)
              && text_at(x + 172, y + 23, "Message", &GrFont_PC8x8),
          "Debug uses Finder list headings");
    check(GrPixel(x + 64, y + 23) == ui_color_black()
              && GrPixel(x + 112, y + 23) == ui_color_black()
              && GrPixel(x + 168, y + 23) == ui_color_black()
              && GrPixel(x + 64, y + 45) == ui_color_black()
              && GrPixel(x + 112, y + 45) == ui_color_black()
              && GrPixel(x + 168, y + 45) == ui_color_black(),
          "Debug headings and rows share column rules");
    check(ui->windows[debug].content_h > 300,
          "Debug receives PRP controls and image notifications");
    ui->windows[debug].scroll_y = 0;
    ui_invalidate_window(&ui->windows[debug]);
    ui_frame();
    check(debug_text(x, y, "SESSION ******") && !debug_text(x, y, "SESSION secret")
              && debug_text(x, y, "TAIL"),
          "Debug wraps full received text beyond 160 bytes");
    type_key(' ');
    ui_frame();
    check(text_at(x + 68, y + 40, "PRP", &GrFont_PC6x8)
              && text_at(x + 116, y + 40, "-", &GrFont_PC6x8)
              && text_at(x + 172, y + 40, "Switched from WRP", &GrFont_PC6x8),
          "Debug rows use compact Finder list text with four-pixel padding");
    check(ui->windows[debug].content_h < 200,
          "Debug In filter hides incoming control lines");
    check(debug_text(x, y, "NAV 7 /fixture"), "Debug shows the outgoing NAV target");
    type_key(GrKey_Tab);
    type_key(' ');
    ui_frame();
    check(ui->windows[debug].content_h == UI_LIST_HEADER_H + 3 * UI_LIST_ROW_H,
          "Out filter leaves one switch and exactly two image receipts");
    type_key(GrKey_Tab);
    type_key(' ');
    ui_frame();
    check(ui->windows[debug].content_h == UI_LIST_HEADER_H + UI_LIST_ROW_H,
          "Images filter leaves only the local switch");
    pointer(x + width - 12, y + 9, GRMOUSE_LB_PRESSED);
    pointer(x + width - 12, y + 9, GRMOUSE_LB_RELEASED);
    check(ui->windows[debug].content_h == UI_LIST_HEADER_H,
          "Clear responds at the right edge of the full header");
    type_key(GrKey_BackTab);
    type_key(GrKey_BackTab);
    type_key(' ');
    type_key(GrKey_BackTab);
    type_key(' ');
    type_key(GrKey_BackTab);
    type_key(' ');
    ui_frame();
    check(ui->windows[debug].content_h == UI_LIST_HEADER_H,
          "Clear removes even filtered messages");
    ui_window_raise(page);
    menus_apply_front();
    ui_window_scroll_rect(&ui->windows[page], &x, &y, &width, &height);
    check(width == 422 && height == 223 && ui->windows[page].has_scroll
              && ui->windows[page].scroll_vertical_only
              && ui->windows[page].content_h == height,
          "PRP keeps the vertical bar when the page fits");
    reject_reload = 2;
    menus_handle_command(CMD_KYU_RELOAD);
    wait_for_work(70);
    check(page_error_visible(&ui->windows[page], "navigation failed"),
          "PRP failure uses the centered alert frame");
    type_key('z');
    wait_for_work(560);
    check(!strcmp(last_action, "TYPE 7 z\n")
              && !page_error_visible(&ui->windows[page], "navigation failed"),
          "PRP typing recovers after a failed reload");
    show_areas = 1;
    menus_handle_command(CMD_KYU_REFRESH);
    ui_frame();
    check(ui_cursor_at(x + 10, y + 10) == UI_CUR_HAND
              && ui_cursor_at(x + 29, y + 21) == UI_CUR_HAND
              && ui_cursor_at(x + 10, y + 22) == UI_CUR_NORMAL,
          "PRP link cursor respects AREA edges");
    check(ui_cursor_at(x + 30, y + 10) == UI_CUR_IBEAM
              && ui_cursor_at(x + 50, y + 10) == UI_CUR_IBEAM
              && ui_cursor_at(x + 70, y + 10) == UI_CUR_NORMAL,
          "PRP input and textarea use I-beam, button uses arrow");
    pointer_move(x + 15, y + 15);
    pointer(x + 15, y + 15, GRMOUSE_LB_PRESSED);
    pointer(x + 15, y + 15, GRMOUSE_LB_RELEASED);
    check(!strcmp(last_action, "CLICK 7 15 15\n"), "PRP clicks a mapped link");
    pointer(x + 35, y + 15, GRMOUSE_LB_PRESSED);
    pointer(x + 35, y + 15, GRMOUSE_LB_RELEASED);
    check(!strcmp(last_action, "CLICK 7 35 15\n"),
          "PRP sends CLICK over a mapped input");
    pointer_with_modifiers(x + 16, y + 15, GRMOUSE_LB_PRESSED, GRKBS_NUMLOCK);
    pointer_with_modifiers(x + 16, y + 15, GRMOUSE_LB_RELEASED, GRKBS_NUMLOCK);
    check(!strcmp(last_action, "CLICK 7 16 15\n"), "PRP link click with Num Lock");
    pointer_with_modifiers(x + 17, y + 15, GRMOUSE_LB_PRESSED, GRKBS_CAPSLOCK);
    pointer_with_modifiers(x + 17, y + 15, GRMOUSE_LB_RELEASED, GRKBS_CAPSLOCK);
    check(!strcmp(last_action, "CLICK 7 17 15\n"), "PRP link click with Caps Lock");
    pointer_with_modifiers(x + 18, y + 15, GRMOUSE_LB_PRESSED, GRKBS_CTRL);
    pointer_with_modifiers(x + 18, y + 15, GRMOUSE_LB_RELEASED, GRKBS_CTRL);
    check(strcmp(last_action, "CLICK 7 18 15\n") != 0, "PRP ignores Ctrl-click");
    menus_handle_command(CMD_KYU_KEYS);
    wait_for_work(65);
    check(!strcmp(last_action, "TYPE 7 abc\n"), "PRP KB sends visible text");
    show_areas = 0;
    menus_handle_command(CMD_KYU_REFRESH);
    ui_frame();
    check(ui_cursor_at(x + 10, y + 10) == UI_CUR_NORMAL,
          "PRP empty map clears link cursor");
    pointer(x + 31, y + 40, GRMOUSE_LB_PRESSED);
    pointer(x + 31, y + 40, GRMOUSE_LB_RELEASED);
    check(!strcmp(last_action, "CLICK 7 31 40\n"),
          "PRP clicks use viewport coordinates");
    input_log[0] = 0;
    type_key('a');
    wait_for_work(300);
    type_key(' ');
    type_key('b');
    wait_for_work(275);
    check(!input_log[0], "PRP waits for a pause after the latest character");
    wait_for_work(300);
    check(!strcmp(input_log, "TYPE 7 a b\n"), "PRP groups text and spaces once");
    type_key(GrKey_BackSpace);
    wait_for_work(65);
    check(!strcmp(last_action, "KEY 7 backspace\n"), "PRP backspace");
    input_log[0] = 0;
    type_key('z');
    type_key(GrKey_Return);
    wait_for_work(65);
    check(!strcmp(input_log, "TYPE 7 z\nKEY 7 enter\n"),
          "Level 1 sends text before Enter");
    plat_clip_put(" two words ", 11);
    type_key(GrKey_Control_V);
    wait_for_work(65);
    check(!strcmp(last_action, "TYPE 7  two words \n"),
          "PRP preserves leading and trailing spaces in Paste");
    plat_clip_put("first\nsecond", 12);
    type_key(GrKey_Control_V);
    wait_for_work(65);
    check(!strcmp(last_action, "TYPE 7  two words \n"),
          "PRP rejects multiline Paste without sending a prefix");
    {
        int before = reloads;

        ws_limit = 14;
        menus_handle_command(CMD_KYU_REFRESH);
        menus_apply_front();
        check(!menu_command(menu_named("Navigate"), CMD_KYU_BACK)->disabled
                  && !menu_command(menu_named("Navigate"), CMD_KYU_RELOAD)->disabled
                  && !menu_command(menu_named("Navigate"), CMD_KYU_STOP)->disabled,
              "Level 1 navigation stays enabled during a partial reply");
        menus_handle_command(CMD_KYU_RELOAD);
        menus_handle_command(CMD_KYU_RELOAD);
        check(reloads == before, "Reload waits for the current snapshot");
        ws_limit = 20;
        wait_for_work(70);
        wait_for_work(70);
        wait_for_work(70);
        check(reloads == before + 1 && ws_step == 20,
              "Repeated queued reloads run once after the snapshot");
    }
    {
        UiWindow *doc = &ui->windows[page];
        int before = reloads, left, top, bw, bh;

        slow_load = 1;
        menus_handle_command(CMD_KYU_RELOAD);
        menus_handle_command(CMD_KYU_RELOAD);
        ui_window_content_rect(doc, &left, &top, &bw, &bh);
        pointer(left + 96, top + 8, GRMOUSE_LB_PRESSED);
        pointer(left + 96, top + 8, GRMOUSE_LB_RELEASED);
        wait_for_work(70);
        ui_frame();
        check(stops == 1 && !slow_load && !ws_quit && ws_step == 20
                  && reloads == before + 1 && footer_text(doc, "Stopped", 0),
              "Level 1 toolbar Stop drops queued navigation and keeps the session");
    }
    menus_handle_command(CMD_KYU_FORWARD);
    check(!strcmp(last_action, "FORWARD 7\n"), "PRP history forward");
    menus_handle_command(CMD_KYU_BACK);
    check(!strcmp(last_action, "BACK 7\n"), "PRP history back");
    menus_handle_command(CMD_KYU_RELOAD);
    check(!strcmp(last_action, "RELOAD 7\n"), "PRP reload");
    menus_handle_command(CMD_KYU_REFRESH);
    check(!strcmp(last_action, "REFRESH 7\n"), "PRP refresh");
    menus_handle_command(CMD_KYU_STATS);
    check(ui_window_front() != page
              && !strcmp(ui->windows[ui_window_front()].title, "Statistics"),
          "PRP Statistics opens");
    if (ui_window_front() != page) {
        UiWindow *stats = &ui->windows[ui_window_front()];

        ui_frame();
        ui_window_content_rect(stats, &x, &y, &width, &height);
        check(text_at(x + 110, y + 32, "Level 1", &GrFont_PC6x8)
                  && text_at(x + 110, y + 48, "scroll", &GrFont_PC6x8),
              "Statistics shows Level 1 and the negotiated feature");
        ui_close_window(ui_window_front());
    }
    ui_window_raise(page);
    menus_apply_front();
    menus_handle_command(CMD_KYU_SPEED_TEST);
    wait_for_work(70);
    wait_for_work(70);
    wait_for_work(70);
    ui_frame();
    check(strstr(speed_result, "Fastest: jpeg")
              && strstr(speed_result, "634x399 receive/decode"),
          "PRP recommends the fastest sample with timings");
    check(sample_count == 3 && saved("prp_type", "png")
              && GrPixel(x + 9, y + 8) == ui_hw_black(),
          "PRP sample decode preserves displayed page and preference");
    test_site_dialogs();
    views = 0;
    overflow = 1;
    menus_handle_command(CMD_KYU_REFRESH);
    ui_frame();
    check(ui->windows[page].has_scroll && !ui->windows[page].scroll_horizontal_only
              && !ui->windows[page].scroll_vertical_only
              && ui->windows[page].footer_scroll_left == 136,
          "PRP horizontal bar shares fixed footer");
    overflow = 3;
    menus_handle_command(CMD_KYU_REFRESH);
    wait_for_work(140);
    wait_for_work(60);
    check(views == 0 && ui->windows[page].content_h == 600,
          "PRP vertical overflow requires no new VIEW");
    report_position = 1;
    menus_handle_command(CMD_KYU_REFRESH);
    wait_for_work(70);
    wait_for_work(70);
    check(ui->windows[page].scroll_x == 28 && ui->windows[page].scroll_y == 90
              && !strcmp(last_action, "REFRESH 7\n"),
          "PRP SIZE moves both thumbs without echoing SCROLL");
    test_prp_live_scroll(&ui->windows[page]);
    report_position = 0;
    type_key(GrKey_PageDown);
    wait_for_work(70);
    wait_for_work(70);
    check(!strcmp(last_action, "SCROLL 7 28 313 -1 -1\n"),
          "PRP Page Down advances from the reported position");
    overflow = 2;
    menus_handle_command(CMD_KYU_REFRESH);
    check(ui->windows[page].scroll_vertical_only && ui->windows[page].has_scroll,
          "PRP vertical bar alone");
    overflow = 0;
    menus_handle_command(CMD_KYU_REFRESH);
    wait_for_work(140);
    wait_for_work(60);
    check(views == 0 && ui->windows[page].has_scroll && !ui->windows[page].scroll_y
              && !ui->windows[page].scroll_x,
          "PRP clears offsets without a new VIEW when the page fits again");
    menus_handle_command(CMD_PRP_ZOOM_0 + 6);
    wait_for_work(70);
    wait_for_work(70);
    check(!strcmp(last_action, "VIEW 7 422 223 1.1\n") && saved("prp_zoom", "1.1"),
          "PRP zoom changes live with VIEW");
    reject_view = 1;
    views = 0;
    menus_handle_command(CMD_PRP_ZOOM_0 + 14);
    wait_for_work(70);
    wait_for_work(70);
    wait_for_work(70);
    check(views == 1 && !strcmp(last_action, "VIEW 7 422 223 4.0\n"),
          "PRP does not repeatedly send a rejected zoom");
    ui_frame();
    ui_window_scroll_rect(&ui->windows[page], &x, &y, &width, &height);
    check(text_at(x + (width - 47 * 8) / 2, y + (height - 48) / 2 + 14,
                  "The server could not render the requested zoom.", &GrFont_PC8x8)
              && text_at(x + (width - 23 * 8) / 2, y + (height - 48) / 2 + 26,
                         "Try another zoom level.", &GrFont_PC8x8),
          "Long PRP errors wrap and center both lines within the viewport");
    menus_handle_command(CMD_PRP_ZOOM_0 + 10);
    wait_for_work(70);
    wait_for_work(70);
    check(!strcmp(last_action, "VIEW 7 422 223 1.75\n") && saved("prp_zoom", "1.75"),
          "PRP 175 percent zoom recovers after rejected VIEW");
    menus_apply_front();
    check(!menu_named("Options")->items[3].disabled
              && !menu_named("Options")->items[6].disabled,
          "PRP PNG allows palette and dither even at full color");
    sample_count = 0;
    speed_apply = 1;
    menus_handle_command(CMD_KYU_SPEED_TEST);
    wait_for_work(70);
    wait_for_work(70);
    wait_for_work(70);
    speed_apply = 0;
    check(sample_count == 3 && saved("prp_type", "jpeg")
              && !strcmp(live_preferences, "PREFER format jpeg\n") && !ws_quit,
          "Apply saves the recommended PRP format without reconnecting");
    menus_handle_command(CMD_KYU_QUALITY);
    check(saved("prp_type", "jpeg") && saved("prp_quality", "83")
              && !strcmp(live_preferences, "PREFER format jpeg\nPREFER quality 83\n"),
          "PRP applies JPEG and quality live");
    menus_handle_command(CMD_KYU_TYPE_0 + 2);
    menus_apply_front();
    check(!menu_named("Options")->items[3].disabled
              && !menu_named("Options")->items[6].disabled,
          "PRP GIF allows palette and dither");
    menus_handle_command(CMD_KYU_COLOR_0 + 2);
    menus_handle_command(CMD_KYU_DITHER_0 + 2);
    menus_handle_command(CMD_KYU_TYPE_0);
    check(
        strstr(
            live_preferences,
            "PREFER format gif\nPREFER colors 16\nPREFER dither n\nPREFER dither p\nPREFER format png\n")
            && saved("prp_colors", "16") && saved("prp_dither", "p")
            && !strcmp(last_action, "REFRESH 7\n") && !ws_quit && !ws_closed
            && ws_nav == 1,
        "PRP live preferences refresh without reconnect or navigation");
    grant = 1;
    wait_for_work(70);
    check(ui->progress_open && strstr(ui->progress.lines[0], "TEST.BIN")
              && strstr(ui->progress.lines[1], "Waiting for server")
              && !fs_exists("C:/FILES/TEST.BIN"),
          "PRP file stays unpublished while pending");
    {
        UiWindow *browser = &ui->windows[page];
        int left = browser->x, top = browser->y;
        int tx = left + browser->w / 2, ty = top + 8;

        pointer(tx, ty, GRMOUSE_LB_PRESSED);
        pointer_move(tx + 20, ty + 20);
        pointer(tx + 20, ty + 20, GRMOUSE_LB_RELEASED);
        check(browser->x == left && browser->y == top && ui->tracking == UI_TRACK_NONE
                  && ui->progress_open,
              "PRP download blocks browser title dragging between transfer steps");
    }
    wait_for_work(70);
    wait_for_work(70);
    check(pongs == 1 && !ui->progress_open && fs_exists("C:/FILES/TEST.BIN"),
          "PRP serves PING during an HTTP download");
    grant = 2;
    wait_for_work(70);
    check(ui->progress_open && ui->progress.indeterminate
              && strstr(ui->progress.lines[0], "ABORT.BIN"),
          "PRP unknown-size download shows its name and animated progress");
    wait_for_work(70);
    GrEventParEnqueue(GREV_KEY, GrKey_Escape, GRKEY_KEYCODE, 0, 0);
    wait_for_work(70);
    check(pongs == 2 && !ui->progress_open && !fs_exists("C:/FILES/ABORT.BIN")
              && !fs_exists("C:/FILES/PRP00000.TMP"),
          "PRP Cancel removes partial data while servicing PING");
    menus_handle_command(CMD_KYU_RELOAD);
    check(!strcmp(last_action, "RELOAD 7\n"), "PRP session survives Cancel");
    ws_limit = 14;
    menus_handle_command(CMD_KYU_REFRESH);
    type_key(GrKey_Control_L);
    type_key_with_modifiers(GrKey_Control_A, GRKBS_CTRL);
    type_key('a');
    type_key(GrKey_Return);
    type_key(GrKey_Control_L);
    type_key_with_modifiers(GrKey_Control_A, GRKBS_CTRL);
    for (p = "/last"; *p; p++) {
        type_key(*p);
    }
    type_key(GrKey_Return);
    check(ws_nav == 1 && ws_step == 14, "Go waits for the current snapshot");
    ws_limit = 20;
    wait_for_work(70);
    wait_for_work(70);
    check(ws_nav == 2 && ws_step == 20, "Queued Go completes on the same connection");
    menus_apply_front();
    retry_quit = 1;
    select_protocol(0);
    type_key(GrKey_Return);
    check(!strcmp(ui->windows[page].title, "Kyushiki"),
          "WRP restores the browser title");
    check(close_seen == 1 && !retry_quit,
          "PRP retries blocked QUIT and waits for close");
    check(ws_quit == 1 && ws_closed == 1 && saved("protocol", "wrp")
              && saved("prp_host", "home:4173") && saved("wrp_host", "h2")
              && ui->windows[debug].in_use,
          "switch back closes PRP and keeps both profiles and Debug");
    ui_window_raise(page);
    menus_apply_front();
    slice_body = (char *)speed_jpeg;
    slice_size = sizeof(speed_jpeg);
    slice_padding = 0;
    menus_handle_command(CMD_KYU_GO);
    ui_frame();
    check(page_requests == requests + 1
              && ui->windows[debug].content_h >= UI_LIST_HEADER_H + 7 * UI_LIST_ROW_H,
          "WRP logs both HTTP exchanges, map and image after a switch");
    menus_handle_command(CMD_KYU_TYPE_0 + WRP_TYPE_PNG);
    menus_apply_front();
    check(!menu_named("Options")->items[3].disabled
              && !menu_named("Options")->items[6].disabled,
          "WRP PNG allows palette and dither");
    menus_handle_command(CMD_KYU_COLOR_0 + 2);
    menus_handle_command(CMD_KYU_DITHER_0 + 1);
    check(saved("wrp_colors", "216d") && strstr(page_url, "c=216d")
              && saved("prp_colors", "16"),
          "WRP sends the combined PNG setting independently");
    menus_handle_command(CMD_KYU_TYPE_0 + WRP_TYPE_GIF);
    menus_handle_command(CMD_KYU_COLOR_0 + 1);
    check(saved("wrp_colors", "16d") && strstr(page_url, "c=16d"),
          "WRP GIF palette keeps the selected dither");
    close_page(page);
    check(!app_module_loaded(KYU_ID) && !ui->windows[debug].in_use,
          "parent close releases Debug and bundle");
}

static void
test_prp_close(void)
{
    static const int limits[] = {-1, 0, 8, 9, 12, -2, -3};
    static const char *const labels[] = {"connecting", "offering", "expecting binary",
                                         "staged PNG", "active",   "shutdown",
                                         "lost"};
    AppStorage store = {0};
    unsigned long long bytes = plat_block_direct_bytes();
    size_t i;
    int page, closed;
    char label[80];

    check(!app_storage_set(&store, KYU_ID, "protocol", "prp")
              && !app_storage_commit(&store, KYU_ID),
          "select saved PRP profile at launch");
    app_storage_dispose(&store);
    for (i = 0; i < sizeof(limits) / sizeof(*limits); i++) {
        closed = ws_closed;
        ws_limit = limits[i];
        app_launch_id(KYU_ID);
        page = ui_window_front();
        menus_apply_front();
        menus_handle_command(CMD_KYU_GO);
        close_page(page);
        wait_for_work(60);
        snprintf(label, sizeof(label),
                 "close PRP while %s releases transport, decoder and work", labels[i]);
        check(ws_closed == closed + 1 && !app_module_loaded(KYU_ID)
                  && plat_block_direct_bytes() == bytes
                  && (limits[i] < 0 || ws_step == limits[i]),
              label);
    }
}

static void
set_prp_preference(int tabs, int value, int save)
{
    UiWindow *settings;
    int i;

    menus_handle_command(CMD_KYU_SETTINGS);
    settings = &ui_get()->windows[ui_window_front()];
    check(settings->h == 408, "Level 2 expands the PRP settings group");
    for (i = 0; i < tabs; i++) {
        type_key(GrKey_Tab);
    }
    type_key(GrKey_Return);
    ui_frame();
    check(settings->pop_open && settings->pop_y >= UI_MENUBAR_H
              && settings->pop_y + settings->pop_h <= UI_SCREEN_H
              && (tabs == 3   ? settings->pop_h == 50
                  : tabs == 6 ? settings->pop_h == 82
                  : tabs == 7 ? settings->pop_h == 146
                              : settings->pop_h > 400),
          "Level 2 pulldown fits the desktop");
    type_key(value == 30 ? GrKey_End : GrKey_Home);
    for (i = 0; i < value && value < 30; i++) {
        type_key(GrKey_Down);
    }
    type_key(GrKey_Return);
    if (save) {
        for (i = 0; i < tabs; i++) {
            type_key(GrKey_BackTab);
        }
        type_key(GrKey_Return);
    } else {
        type_key(GrKey_Escape);
    }
    menus_apply_front();
}

static void
test_color_storage(UiWindow *w)
{
    int x, y, width, height, depth = finder_bpp_label(finder_screen_bpp());
    unsigned long count = 422UL * 223;
    unsigned long packed = (count * depth + 7) / 8;
    unsigned long before = kyu_bytes(), after;
    UiColor red;

    ui_window_scroll_rect(w, &x, &y, &width, &height);
    page_step = 0;
    page_reply = 6;
    wait_for_work(130);
    ui_frame();
    after = kyu_bytes();
    fprintf(report, "PRP %d bpp mono to color: %lu to %lu bytes\n", depth, before,
            after);
    check(after > before && after - before <= packed - (count + 7) / 8 + 4096,
          "Color promotion uses display depth storage");
    red = GrPixel(x + 21, y + 8);
    check(red != ui_hw_white() && red != ui_hw_black() && red == GrPixel(x + 25, y + 8)
              && GrPixel(x + 20, y + 8) == ui_hw_white()
              && GrPixel(x + 22, y + 8) == ui_hw_white(),
          "Odd-position color patches preserve adjacent pixels");
    page_step = 0;
    page_reply = 4;
    wait_for_work(130);
    ui_frame();
    fprintf(report, "PRP packed %lu, staged %lu, committed %lu bytes\n", packed,
            staged_bytes, kyu_bytes());
    check(staged_bytes >= after + packed && staged_bytes <= after + packed + 4096
              && kyu_bytes() == after && GrPixel(x + 21, y + 8) == red
              && GrPixel(x + 9, y + 8) == ui_hw_black(),
          "One packed staging copy retains colors across monochrome patches");
    page_step = 0;
    page_reply = 9;
    wait_for_work(130);
    ui_frame();
    check(kyu_bytes() == after && GrPixel(x, y) != ui_hw_white()
              && GrPixel(x, y) != ui_hw_black() && GrPixel(x + 1, y) == ui_hw_white(),
          "Full color frame uses the same compact allocation");
}

static void
test_prp_pages(void)
{
    UiWindow *w;
    UiMenu *pages;
    unsigned long long bytes = plat_block_direct_bytes();
    int slot, x, y, width, height;
    int quits = ws_quit, prompts = switch_prompts;

    ws_limit = 20;
    app_launch_id(KYU_ID);
    slot = ui_window_front();
    w = &ui_get()->windows[slot];
    menus_apply_front();
    menus_handle_command(CMD_KYU_GO);
    wait_for_work(70);
    menus_apply_front();
    check(!menu_named("Pages") && saved("prp_level", "1"), "Start in Level 1");
    menus_handle_command(CMD_KYU_SETTINGS);
    type_key(GrKey_Tab);
    type_key(GrKey_Return);
    type_key(GrKey_End);
    type_key(GrKey_Return);
    type_key(GrKey_BackTab);
    cancel_switch = 1;
    type_key(GrKey_Return);
    check(switch_prompts == prompts + 1 && saved("prp_level", "1") && ws_quit == quits
              && ui_window_front() != slot,
          "Cancel the level change without closing the session");
    cancel_switch = 0;
    pages_mode = 1;
    /* Keep the scripted 422 by 223 viewport when adding the tab row. */
    w->h += UI_TAB_H;
    type_key(GrKey_Return);
    wait_for_work(70);
    menus_apply_front();
    check(switch_prompts == prompts + 2 && saved("prp_level", "2")
              && ws_quit == quits + 1 && !ws_nav && ws_step == 12,
          "Apply the new level and connect once without replaying navigation");
    {
        UiMenu *edit = menu_named("Edit");

        check(edit && edit->nitems == 13
                  && edit->items[8].command == CMD_PRP_SELECT_DOCUMENT
                  && edit->items[8].disabled && edit->items[10].command == CMD_PRP_FIND
                  && edit->items[11].separator
                  && edit->items[12].command == CMD_KYU_KEYS,
              "Edit separates Find and Keyboard and omits Send input");
    }
    pages = menu_named("File");
    check(!menu_named("Pages") && menu_named("Navigate")->nitems == 9
              && menu_named("Navigate")->items[8].submenu
              && !strcmp(menu_named("Navigate")->items[8].label, "Pages"),
          "Navigate ends with a Pages submenu");
    check(pages && pages->items[0].command == CMD_PRP_NEW && !pages->items[0].disabled
              && pages->items[1].command == CMD_PRP_CLOSE && pages->items[1].disabled
              && !strcmp(w->title, "Local - Kyushiki"),
          "File enables New Page and protects the last page");
    check(app_module_confirm_shutdown() && !close_prompts,
          "One open page needs no close confirmation");
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    {
        int requests = scroll_requests;

        pointer(x + 2, y - 1, GRMOUSE_B5_PRESSED);
        pointer(x + width, y + 2, GRMOUSE_B5_PRESSED);
        check(scroll_requests == requests, "Wheel outside the PRP viewport is ignored");
        pointer(x, y, GRMOUSE_B6_PRESSED);
        wait_for_work(70);
        check(scroll_requests == requests + 1
                  && !strcmp(last_action, "SCROLL 7 -48 0 0 0\n") && !w->scroll_x
                  && !w->scroll_y,
              "Level 2 forwards horizontal wheel even when the document fits");
        test_site_dialogs();
    }
    if (pages) {
        UiState *ui = ui_get();
        UiMenu *options = menu_named("Options");
        UiColor neighbor;
        unsigned long retained;
        int bpp;

        sample_count = 0;
        menus_handle_command(CMD_KYU_SPEED_TEST);
        wait_for_work(70);
        wait_for_work(70);
        wait_for_work(70);
        check(sample_count == 3 && strstr(speed_result, "634x379 receive/decode")
                  && !strcmp(w->title, "Local - Kyushiki"),
              "Level 2 excludes the tab strip and preserves the page");
        menus_handle_command(CMD_KYU_STATS);
        ui_frame();
        ui_window_content_rect(&ui->windows[ui_window_front()], &x, &y, &width,
                               &height);
        check(text_at(x + 110, y + 32, "Level 2", &GrFont_PC6x8)
                  && text_at(x + 110, y + 48, "scroll multipage partial resume search",
                             &GrFont_PC6x8)
                  && text_at(x + 110, y + 64, "updates newpage auth upload",
                             &GrFont_PC6x8),
              "Level 2 Statistics fits every negotiated feature on two rows");
        if (ui_window_front() != slot) {
            ui_close_window(ui_window_front());
        }
        menus_apply_front();
        check(default_rate == 1 && options && options->nitems == 9,
              "Level 2 preferences are in Settings only");
        set_prp_preference(7, 1, 0);
        check(saved("prp_inactive_tabs", "all"), "Cancel preserves All inactive tabs");
        set_prp_preference(7, 1, 1);
        check(saved("prp_inactive_tabs", "0") && ws_quit == quits + 1,
              "Zero inactive tabs saves without reconnecting");
        set_prp_preference(7, 8, 1);
        check(saved("prp_inactive_tabs", "7"), "Last row saves seven inactive tabs");
        set_prp_preference(7, 0, 1);
        check(saved("prp_inactive_tabs", "all") && ws_quit == quits + 1,
              "All remains distinct from seven without reconnecting");
        set_prp_preference(4, 30, 0);
        check(saved("prp_updates", "4") && default_rate == 1 && ws_quit == quits + 1,
              "Cancel keeps the saved update rate and session");
        set_prp_preference(4, 30, 1);
        check(saved("prp_updates", "30") && !strcmp(last_action, "PREFER updates 30\n"),
              "30 updates per second applies live");
        set_prp_preference(4, 0, 1);
        check(saved("prp_updates", "off")
                  && !strcmp(last_action, "PREFER updates off\n"),
              "Off disables updates without requesting a frame");
        set_prp_preference(4, 4, 1);
        set_prp_preference(3, 1, 1);
        check(saved("prp_newpage", "block") && pages->items[0].disabled
                  && !strcmp(last_action, "PREFER newpage block\n"),
              "Block saves and applies without reconnect");
        set_prp_preference(3, 0, 1);
        check(!strcmp(last_action, "PREFER newpage allow\n") && ws_quit == quits + 1,
              "Allow restores the policy without reconnecting");
        type_key_with_modifiers(GrKey_Control_N, GRKBS_CTRL);
        wait_for_work(70);
        wait_for_work(70);
        menus_apply_front();
        ui_frame();
        ui_window_scroll_rect(w, &x, &y, &width, &height);
        check(
            GrPixel(x + 20, y - 5) == icons_ega(7)
                && GrPixel(x + 150, y - 5) == ui_color_white()
                && GrPixel(x + 150, y - 1) == ui_color_white()
                && GrPixel(x + 247, y - 10) == ui_color_black()
                && footer_text(w, "Done", 0),
            "Light gray inactive tab, open white tab with close glyph and PRP L2 footer");
        cancel_close = 1;
        check(!ui_close_window(slot) && close_prompts == 1 && w->in_use
                  && ws_quit == quits + 1,
              "Escape keeps both pages and the connection open");
        check(!app_module_confirm_shutdown() && close_prompts == 2,
              "Two pages require confirmation before Finder quits");
        cancel_close = 0;
        check(app_module_confirm_shutdown() && close_prompts == 3,
              "Close allows shutdown with two pages");
        ui->menu_open = (int)(menu_named("Navigate") - ui->menus);
        ui->menu_sub = 1;
        ui->menu_sub_item = 8;
        menus_apply_front();
        check(ui->submenu.nitems == 4
                  && !strcmp(ui->submenu.items[3].label, "Second page")
                  && ui->submenu.items[0].command == CMD_PRP_LIST,
              "Pages submenu lists the current pages and refresh action");
        ui_menu_close();
        menus_apply_front();
        check(!pages->items[1].disabled && app_menu_checked(CMD_PRP_PAGE_0 + 1)
                  && !strcmp(w->title, "Second page - Kyushiki")
                  && GrPixel(x + 9, y + 8) == ui_hw_black(),
              "New Page selects the completed sparse id and paints its picture");
        {
            const char *cache = "C:/APPDATA/KYUSHIKI.APP/CACHE";
            const char *first = "C:/APPDATA/KYUSHIKI.APP/CACHE/KY000001.SWP";
            const char *second = "C:/APPDATA/KYUSHIKI.APP/CACHE/KY000002.SWP";
            const char *third = "C:/APPDATA/KYUSHIKI.APP/CACHE/KY000003.SWP";
            int tick;

            check(!fs_exists(cache), "All and single-page sessions create no cache");
            retained = kyu_bytes();
            set_prp_preference(7, 1, 1);
            for (tick = 0; tick < 5; tick++) {
                wait_for_work(65);
            }
            check(fs_exists(first) && kyu_bytes() < retained,
                  "Zero saves the inactive picture and releases memory");
            page_reply = 4;
            page_step = 0;
            wait_for_work(70);
            check(fs_exists(first) && !full_requests,
                  "Inactive patches leave disk preview alone");
            type_key_with_modifiers('1', GRKBS_CTRL);
            for (tick = 0; tick < 6; tick++) {
                wait_for_work(65);
            }
            ui_frame();
            check(!fs_exists(first) && fs_exists(second)
                      && GrPixel(x + 9, y + 8) == ui_hw_white(),
                  "Switch restores the first picture and caches the second");
            check(!full_requests, "Disk preview paints before the first full request");
            wait_for_work(70);
            wait_for_work(70);
            check(full_requests == 1 && !strcmp(last_action, "REFRESH 7 full\n"),
                  "Disk preview receives one complete replacement");
            set_prp_preference(7, 0, 1);
            for (tick = 0; tick < 4; tick++) {
                wait_for_work(65);
            }
            type_key(0x10b);
            ui_frame();
            check(!fs_exists(second) && saved("prp_inactive_tabs", "all")
                      && GrPixel(x + 9, y + 8) == ui_hw_black() && ws_quit == quits + 1,
                  "All retires the cache and restores both tabs without reconnecting");
            type_key_with_modifiers('1', GRKBS_CTRL);
            set_prp_preference(7, 1, 1);
            for (tick = 0; tick < 5; tick++) {
                wait_for_work(65);
            }
            check(!remove(third), "Simulate a missing inactive cache file");
            type_key(0x10b);
            for (tick = 0; tick < 8; tick++) {
                wait_for_work(65);
            }
            ui_frame();
            check(!strcmp(last_action, "REFRESH 23 full\n")
                      && GrPixel(x + 9, y + 8) == ui_hw_black() && ws_quit == quits + 1,
                  "Missing cache requests a full frame without losing the connection");
            type_key_with_modifiers('1', GRKBS_CTRL);
            type_key(0x10b);
            type_key_with_modifiers('1', GRKBS_CTRL);
            type_key(0x10b);
            set_prp_preference(7, 0, 1);
            for (tick = 0; tick < 5; tick++) {
                wait_for_work(65);
            }
            ui_frame();
            check(GrPixel(x + 9, y + 8) == ui_hw_black()
                      && !strcmp(w->title, "Second page - Kyushiki")
                      && !strcmp(last_action, "REFRESH 23 full\n"),
                  "Rapid reselection cancels obsolete writes without refreshing");
        }
        retained = kyu_bytes();
        page_step = 0;
        page_reply = 4;
        wait_for_work(70);
        check(staged_bytes == retained && full_requests == 1,
              "Inactive RAM patches do not allocate a composite or request a frame");
        page_step = 1;
        page_reply = 9;
        wait_for_work(70);
        page_step = 0;
        page_reply = 5;
        wait_for_work(70);
        check(full_requests == 1 && !strcmp(w->title, "Second page - Kyushiki"),
              "Full frame without CHANGED and later metadata leave active tab alone");
        type_key_with_modifiers('1', GRKBS_CTRL);
        wait_for_work(70);
        ui_frame();
        check(full_requests == 1 && GrPixel(x + 9, y + 8) == ui_hw_white(),
              "RAM preview still shows original pixels before refresh");
        full_reply = 0;
        wait_for_work(70);
        wait_for_work(70);
        check(full_requests == 2 && !strcmp(last_action, "REFRESH 7 full\n"),
              "Coalesce three missed snapshots into one full request");
        page_reply = 4;
        page_step = 0;
        wait_for_work(70);
        ui_frame();
        pointer(x + 9, y + 8, GRMOUSE_LB_PRESSED);
        pointer(x + 9, y + 8, GRMOUSE_LB_RELEASED);
        check(GrPixel(x + 9, y + 8) == ui_hw_white()
                  && !strcmp(last_action, "REFRESH 7 full\n"),
              "Interleaved push cannot acknowledge recovery or enable page clicks");
        type_key(0x10b);
        page_reply = 10;
        page_step = 0;
        wait_for_work(70);
        ui_frame();
        check(!strcmp(w->title, "Second page - Kyushiki") && full_requests == 2,
              "Switch during refresh drains the reply in the background");
        full_reply = 7;
        type_key_with_modifiers('1', GRKBS_CTRL);
        ui_frame();
        wait_for_work(70);
        wait_for_work(70);
        wait_for_work(70);
        ui_frame();
        check(full_requests == 3 && footer_text(w, "Retry F5", 0),
              "Missing full picture keeps the preview and allows manual retry");
        full_reply = 4;
        menus_handle_command(CMD_KYU_REFRESH);
        wait_for_work(70);
        ui_frame();
        check(full_requests == 4 && footer_text(w, "Retry F5", 0)
                  && GrPixel(x + 9, y + 8) == ui_hw_white(),
              "Patch-only response cannot modify the stale preview");
        full_reply = 11;
        menus_handle_command(CMD_KYU_REFRESH);
        wait_for_work(70);
        ui_frame();
        check(full_requests == 5 && footer_text(w, "Retry F5", 0),
              "Rejected full refresh does not loop");
        full_reply = 10;
        menus_handle_command(CMD_KYU_REFRESH);
        wait_for_work(70);
        ui_frame();
        check(full_requests == 6 && footer_text(w, "Done", 0),
              "Manual full retry restores interaction");
        slow_load = 1;
        menus_handle_command(CMD_KYU_RELOAD);
        menus_handle_command(CMD_KYU_STOP);
        wait_for_work(70);
        ui_frame();
        check(stops == 2 && !slow_load && footer_text(w, "Stopped", 0)
                  && !strcmp(w->title, "Local - Kyushiki"),
              "Level 2 Navigate Stop accepts the remaining document");
        type_key(0x10b);
        check(!strcmp(w->title, "Second page - Kyushiki"),
              "Stopping the first page leaves the second tab intact");
        menus_handle_command(CMD_PRP_LIST);
        menus_apply_front();
        type_key_with_modifiers('1', GRKBS_CTRL);
        check(!strcmp(w->title, "Local - Kyushiki"), "Ctrl+1 selects the first tab");
        type_key_with_modifiers('9', GRKBS_CTRL);
        check(!strcmp(w->title, "Local - Kyushiki"),
              "Ctrl+9 cannot select past eight tabs");
        type_key_with_modifiers(GrKey_Control_F, GRKBS_CTRL);
        type_key('z');
        check(w->fixed_top == 2 * UI_INFOSTRIP_H + UI_TAB_H, "First tab opens Find");
        type_key(0x10b);
        check(w->fixed_top == UI_INFOSTRIP_H + UI_TAB_H,
              "Second tab keeps Find closed");
        check(!strcmp(w->title, "Second page - Kyushiki"),
              "DOS Ctrl+0 selects the last tab");
        pointer(x + 40, y - 10, GRMOUSE_LB_PRESSED);
        pointer(x + 40, y - 10, GRMOUSE_LB_RELEASED);
        check(w->fixed_top == 2 * UI_INFOSTRIP_H + UI_TAB_H, "First tab restores Find");
        type_key(GrKey_BackSpace);
        type_key(GrKey_Escape);
        ui_frame();
        check(!strcmp(w->title, "Local - Kyushiki") && !strcmp(last_action, "LIST\n")
                  && GrPixel(x + 9, y + 8) == ui_hw_white(),
              "LIST retains both pictures and switching restores the first");
        wait_for_work(130);
        wait_for_work(70);
        check(!strcmp(last_action, "LIST\n") && full_requests == 6,
              "Closing Find before resize settles preserves the current baseline");
        neighbor = GrPixel(x + 13, y + 8);
        check(
            neighbor == ui_hw_white() && GrPixel(x + 17, y + 8) == neighbor,
            "Both test positions and their neighbor start white at the same dither phase");
        retained = kyu_bytes();
        page_step = 0;
        page_reply = 4;
        pause_push = 1;
        wait_for_work(130);
        menus_apply_front();
        check(page_step == 1
                  && !menu_command(menu_named("Navigate"), CMD_KYU_STOP)->disabled
                  && !menu_command(menu_named("Navigate"), CMD_KYU_REFRESH)->disabled
                  && !menu_command(menu_named("Navigate"), CMD_KYU_RELOAD)->disabled
                  && !menu_command(menu_named("File"), CMD_PRP_NEW)->disabled,
              "Level 2 keeps navigation and page commands available during CHANGED");
        type_key(GrKey_Escape);
        check(stops == 3 && page_step == 1,
              "Escape sends STOP during a push without interrupting the picture");
        pause_push = 0;
        wait_for_work(130);
        ui_frame();
        fprintf(
            report,
            "PRP pixels %u %u %u neighbor %u, two pages %lu, staged %lu, committed %lu app bytes\n",
            GrPixel(x + 9, y + 8), GrPixel(x + 13, y + 8), GrPixel(x + 17, y + 8),
            neighbor, retained, staged_bytes, kyu_bytes());
        check(retained && staged_bytes >= retained + (422 * 223 + 7) / 8
                  && kyu_bytes() == retained,
              "Both patches share one temporary composite released at commit");
        check(!strcmp(w->title, "Painted - Kyushiki")
                  && GrPixel(x + 9, y + 8) == ui_hw_black()
                  && GrPixel(x + 13, y + 8) == neighbor
                  && GrPixel(x + 17, y + 8) == ui_hw_black()
                  && !strcmp(last_action, "LIST\n"),
              "CHANGED applies both patches without refreshing or damaging neighbors");
        test_color_storage(w);
        page_step = 0;
        page_reply = 4;
        wait_for_work(130);
        page_step = 0;
        page_reply = 6;
        wait_for_work(130);
        ui_frame();
        fprintf(report, "PRP mixed mapped/mono pages %lu app bytes\n", kyu_bytes());
        retained = kyu_bytes();
        check(GrPixel(x + 21, y + 8) != ui_hw_white()
                  && GrPixel(x + 21, y + 8) != ui_hw_black()
                  && GrPixel(x + 21, y + 8) == GrPixel(x + 25, y + 8)
                  && GrPixel(x + 17, y + 8) == ui_hw_black()
                  && GrPixel(x + 13, y + 8) == neighbor,
              "Color patches promote packed mono once and preserve surrounding bits");
        menus_handle_command(CMD_PRP_PAGE_0 + 1);
        page_step = 0;
        page_reply = 5;
        wait_for_work(130);
        ui_frame();
        check(!strcmp(w->title, "Second page - Kyushiki"),
              "Background metadata leaves the displayed title alone");
        menus_handle_command(CMD_PRP_CLOSE);
        wait_for_work(70);
        menus_apply_front();
        check(close_prompts == 3 && !strcmp(last_action, "CLOSE 23\n")
                  && pages->items[1].disabled && !strcmp(w->title, "Kyushiki"),
              "confirmed closure selects the now untitled survivor");
        ui_frame();
        check(GrPixel(x + 9, y + 8) == ui_hw_black()
                  && GrPixel(x + 13, y + 8) == neighbor,
              "A metadata-only update keeps the patched preview");
        wait_for_work(70);
        wait_for_work(70);
        check(full_requests == 7,
              "CHANGED without frame requires a full refresh on selection");
        page_step = 0;
        page_reply = 1;
        wait_for_work(90);
        wait_for_work(90);
        wait_for_work(90);
        menus_apply_front();
        check(app_menu_checked(CMD_PRP_PAGE_0 + 1)
                  && !strcmp(w->title, "Second page - Kyushiki"),
              "Allow selects a spontaneous popup after its first picture");
        type_key(0x102);
        pointer(x + 249, y - 10, GRMOUSE_LB_PRESSED);
        pointer(x + 249, y - 10, GRMOUSE_LB_RELEASED);
        wait_for_work(70);
        menus_apply_front();
        check(pages->items[1].disabled && app_menu_checked(CMD_PRP_PAGE_0),
              "A background tab closes without selecting it");
        pointer(w->x + w->w - UI_FRAME - 12, y - 10, GRMOUSE_LB_PRESSED);
        pointer(w->x + w->w - UI_FRAME - 12, y - 10, GRMOUSE_LB_RELEASED);
        wait_for_work(70);
        wait_for_work(70);
        menus_apply_front();
        check(app_menu_checked(CMD_PRP_PAGE_0 + 1),
              "Right-aligned Plus adds and selects a page");
        menus_handle_command(CMD_PRP_CLOSE);
        wait_for_work(70);
        menus_apply_front();
        pointer_move(x + 8, y + 7);
        check(!strcmp(last_action, "MOUSE 7 8 7\n"),
              "Idle hover sends viewport coordinates");
        set_prp_preference(5, 0, 1);
        pointer_move(x + 34, y + 70);
        check(saved("prp_mouse", "off") && !strcmp(last_action, "MOUSE 7 8 7\n"),
              "Mouse Off suppresses hover");
        pointer(x + 9, y + 8, GRMOUSE_RB_PRESSED);
        check(!strcmp(last_action, "DOWN 7 9 8 3 1\n"),
              "Right press outside the map uses DOWN");
        pointer_move(x + 19, y + 18);
        pointer(x + 19, y + 18, GRMOUSE_RB_RELEASED);
        wait_for_work(70);
        check(!strcmp(last_action, "UP 7 19 18 3 1\n"),
              "Right release sends matching UP without CLICK");
        set_prp_preference(6, 4, 0);
        check(saved("prp_debounce", "500"), "Cancel discards typing delay changes");
        set_prp_preference(6, 4, 1);
        check(saved("prp_debounce", "1000"), "Save the one-second typing delay");
        input_log[0] = 0;
        type_key('x');
        wait_for_work(560);
        check(!input_log[0], "One-second typing delay keeps the burst past 500 ms");
        type_key(' ');
        type_key('y');
        type_key(GrKey_Left);
        check(!strcmp(input_log, "TYPE 7 x y\nKEY 7 left\n"),
              "Level 2 sends the whole burst before the arrow");
        wait_for_work(560);
        check(!strcmp(input_log, "TYPE 7 x y\nKEY 7 left\n"),
              "Level 2 does not repeat flushed text");
        check(!strcmp(last_action, "KEY 7 left\n"),
              "FOCUS zero routes arrows to the server");
        set_prp_preference(6, 0, 1);
        check(saved("prp_debounce", "100"), "Save the shortest typing delay");
        {
            int pos;

            input_log[0] = 0;
            for (pos = 0; pos < 255; pos++) {
                type_key('e');
            }
            type_key('f');
            wait_for_work(170);
            check(!strncmp(input_log, "TYPE 7 ", 7) && strspn(input_log + 7, "e") == 255
                      && !strcmp(input_log + 262, "\nTYPE 7 f\n"),
                  "Level 2 splits a full typing buffer without losing the next key");
        }
        {
            int debug_slot, dx, dy, dw, dh;

            menus_handle_command(CMD_KYU_DEBUG);
            ui_frame();
            debug_slot = ui_window_front();
            ui_window_content_rect(&ui->windows[debug_slot], &dx, &dy, &dw, &dh);
            dx += ui->windows[debug_slot].w - 2 * UI_FRAME - 105;
            pointer(dx, dy + 9, GRMOUSE_LB_PRESSED);
            pointer(dx, dy + 9, GRMOUSE_LB_RELEASED);
            ui_frame();
            check(ui_window_front() != slot && ui_window_front() != debug_slot,
                  "Debug Send input opens a dialog");
        }
        type_key(GrKey_Tab);
        type_key(GrKey_Return);
        type_key(GrKey_End);
        type_key(GrKey_Return);
        type_key(GrKey_Tab);
        type_key(GrKey_Tab);
        type_key(GrKey_Tab);
        type_key(GrKey_Tab);
        type_key(GrKey_Tab);
        type_key(' ');
        type_key(GrKey_Tab);
        type_key(GrKey_Return);
        check(ui_window_front() == slot, "Send input arms the next click");
        pointer(x + 9, y + 8, GRMOUSE_LB_PRESSED);
        pointer(x + 9, y + 8, GRMOUSE_LB_RELEASED);
        wait_for_work(70);
        check(!strcmp(last_action, "CLICK 7 9 8 1 3 meta\n"),
              "Triple Meta click is one command");
        type_key_with_modifiers(GrKey_Control_F, GRKBS_CTRL);
        ui_frame();
        check(w->fixed_top == 2 * UI_INFOSTRIP_H + UI_TAB_H, "Find adds one row");
        type_key('a');
        type_key(' ');
        type_key('b');
        type_key(GrKey_Return);
        check(!strcmp(last_action, "SEARCH 7 a b\n"),
              "Find keeps spaces local until Enter");
        type_key(GrKey_Return);
        check(!strcmp(last_action, "NEXT 7\n"),
              "Repeated Enter advances the current match");
        type_key(GrKey_Escape);
        check(w->fixed_top == UI_INFOSTRIP_H + UI_TAB_H, "Escape restores page height");
        menus_handle_command(CMD_PRP_FIND);
        type_key(GrKey_Return);
        check(!strcmp(last_action, "NEXT 7\n"),
              "Reopening Find preserves the selected page query");
        type_key(GrKey_Escape);
        type_key_with_modifiers(GrKey_Control_A, GRKBS_CTRL);
        check(!strcmp(last_action, "KEY 7 a ctrl\n"),
              "Ctrl+A targets the focused remote field");
        menus_handle_command(CMD_KYU_DEBUG);
        /* Keep the authentication rows in the first screen of the log. */
        {
            UiWindow *log_window = &ui->windows[ui_window_front()];
            int clear_x = log_window->x + log_window->w - UI_FRAME - 33;
            int clear_y = log_window->y + UI_FRAME + UI_TITLEBAR_H + 9;

            pointer(clear_x, clear_y, GRMOUSE_LB_PRESSED);
            pointer(clear_x, clear_y, GRMOUSE_LB_RELEASED);
            check(log_window->content_h == UI_LIST_HEADER_H,
                  "Clear the input trace before authentication");
        }
        ui_window_raise(slot);
        menus_apply_front();
        challenge = 1;
        wait_for_work(90);
        check(login_count == 1 && !ui->dialog_open && !*ui->dialog.field,
              "Login clears the shared field");
        challenge = 1;
        wait_for_work(90);
        check(login_count == 2 && !ui->dialog_open,
              "Escape cancels the next challenge");
        {
            int debug = find_titled("Debug", UI_WK_DOCUMENT);
            int dx, dy, dw, dh;

            check(debug >= 0, "Open Debug for authentication");
            if (debug >= 0) {
                ui_window_raise(debug);
                ui_window_content_rect(&ui->windows[debug], &dx, &dy, &dw, &dh);
                ui_frame();
                check(debug_text(dx, dy, "AUTHREQ 7 basic ****")
                          && debug_text(dx, dy, "AUTH 7 basic ****"),
                      "Authentication and realm are masked by default");
                pointer(dx + 178, dy + 9, GRMOUSE_LB_PRESSED);
                pointer(dx + 178, dy + 9, GRMOUSE_LB_RELEASED);
                ui_frame();
                check(debug_text(dx, dy, "AUTHREQ 7 basic Test account")
                          && debug_text(dx, dy, "AUTH 7 basic a:b :c"),
                      "Show auth explicitly reveals only authentication rows");
                ui_close_window(debug);
                ui_window_raise(slot);
                menus_apply_front();
            }
        }
        chooser = 2;
        GrEventParEnqueue(GREV_KEY, GrKey_Escape, GRKEY_KEYCODE, 0, 0);
        wait_for_work(90);
        check(deletes == 1 && !ui->modal.open && !ui->progress_open && !grant_running,
              "Escape dismisses the chooser and releases the HTTP handle");
        {
            const char *(*previous)(UiWindow *) = w->location;
            int left = w->x, top = w->y, tx = left + w->w / 2, ty = top + 8;

            w->location = upload_folder;
            chooser = 1;
            GrEventParEnqueue(GREV_KEY, GrKey_End, GRKEY_KEYCODE, 0, 0);
            GrEventParEnqueue(GREV_KEY, GrKey_Return, GRKEY_KEYCODE, 0, 0);
            wait_for_work(90);
            check(
                upload_posts == 1 && upload_name == 1 && ui->progress_open
                    && upload_bytes == 4,
                "The Open picker submits one basename and shows modal upload progress");
            pointer(tx, ty, GRMOUSE_LB_PRESSED);
            pointer_move(tx + 20, ty + 20);
            pointer(tx + 20, ty + 20, GRMOUSE_LB_RELEASED);
            check(w->x == left && w->y == top && ui->progress_open,
                  "POST blocks title dragging");
            wait_for_work(70);
            wait_for_work(70);
            check(upload_bytes == 12 && !ui->progress_open && !grant_running,
                  "The completed upload closes its file and progress window");
            chooser = 1;
            GrEventParEnqueue(GREV_KEY, GrKey_End, GRKEY_KEYCODE, 0, 0);
            GrEventParEnqueue(GREV_KEY, GrKey_Return, GRKEY_KEYCODE, 0, 0);
            wait_for_work(90);
            GrEventParEnqueue(GREV_KEY, GrKey_Escape, GRKEY_KEYCODE, 0, 0);
            wait_for_work(70);
            check(upload_posts == 2 && upload_bytes == 4 && !ui->progress_open
                      && !grant_running && deletes == 1,
                  "Escape interrupts POST without replay or DELETE");
            chooser = 1;
            GrEventParEnqueue(GREV_KEY, GrKey_End, GRKEY_KEYCODE, 0, 0);
            GrEventParEnqueue(GREV_KEY, GrKey_Return, GRKEY_KEYCODE, 0, 0);
            wait_for_work(90);
            check(upload_posts == 3 && ui->progress_open,
                  "Start POST before socket loss");
            lose_socket = 1;
            wait_for_work(90);
            wait_for_work(90);
            check(!ui->progress_open && !grant_running && upload_posts == 3 && !ws_nav
                      && resumed_hello == 1 && ws_step == 12
                      && !strcmp(w->title, "Local - Kyushiki"),
                  "Loss revokes POST and restores the page once without replay");
            w->location = previous;
        }
        quits = ws_quit;
        bpp = finder_bpp_label(finder_screen_bpp());
        check(app_set_video(640, 480, bpp == 8 ? 4 : 8) == FINDER_TRUE,
              "Change display depth with a partial picture");
        ui_frame();
        check(kyu_bytes() < retained && footer_text(w, "Offline", 0)
                  && page_error_visible(w, "Press Go to reconnect."),
              "Changing display depth drops obsolete patch baselines");
        menus_apply_front();
        check(ws_quit == quits && resumed_hello == 1,
              "Display change preserves the session until Go without QUIT");
        menus_handle_command(CMD_KYU_GO);
        wait_for_work(100);
        ui_frame();
        check(resumed_hello == 2 && !ws_nav && ws_step == 12
                  && !strcmp(w->title, "Local - Kyushiki"),
              "Go resumes after display change without replaying navigation");
        test_color_storage(w);
        check(app_set_video(800, 600, 8) == FINDER_TRUE, "Change screen resolution");
        menus_apply_front();
        menus_handle_command(CMD_KYU_GO);
        wait_for_work(100);
        check(resumed_hello == 3 && !ws_nav && ws_step == 12 && ws_quit == quits
                  && !strcmp(w->title, "Local - Kyushiki"),
              "Go restores the retained page at 800 x 600");
        check(app_set_video(640, 480, bpp) == FINDER_TRUE, "Restore display depth");
        menus_apply_front();
        reject_resume = 1;
        menus_handle_command(CMD_KYU_GO);
        wait_for_work(100);
        wait_for_work(100);
        check(resumed_hello == 4 && !reject_resume && ws_step == 12
                  && !strcmp(w->title, "Local - Kyushiki"),
              "Expired display session falls back to a fresh connection once");
        check(app_set_video(800, 600, 8) && app_set_video(640, 480, bpp),
              "Switch back before reconnecting");
        menus_apply_front();
        menus_handle_command(CMD_KYU_ADDRESS);
        type_key_with_modifiers(GrKey_Control_A, GRKBS_CTRL);
        type_key(GrKey_BackSpace);
        menus_handle_command(CMD_KYU_GO);
        wait_for_work(100);
        check(resumed_hello == 4 && ws_step == 12 && !ws_nav,
              "Clearing the address after a display change starts fresh");
    }
    close_page(slot);
    wait_for_work(60);
    check(!app_module_loaded(KYU_ID) && plat_block_direct_bytes() == bytes,
          "closing the multipage browser frees all pictures and session state");
    app_launch_id(KYU_ID);
    slot = ui_window_front();
    wait_for_work(100);
    menus_apply_front();
    check(saved("prp_level", "2") && menu_named("File")->items[0].command == CMD_PRP_NEW
              && resumed_hello == 4,
          "Reopening Kyushiki keeps Level 2 without restoring a server session");
    check(ws_step == 12 && !ws_nav
              && !strcmp(ui_get()->windows[slot].title, "Local - Kyushiki")
              && menu_named("File")->items[1].disabled,
          "Level 2 opens one fresh page on launch without Go or navigation");
    close_page(slot);
    wait_for_work(60);
    check(!app_module_loaded(KYU_ID) && plat_block_direct_bytes() == bytes,
          "Level 2 restart releases the bundle");
    pages_mode = 0;
}

static void
matrix_pump(int passes)
{
    /* Advance pending work without sleeping between setup/cleanup chunks.
     * Timed selections below use the real guest clock instead. */
    while (passes-- > 0) {
        app_module_tick(DF_APP_WORK_NORMAL, GrMsecTime() + 100);
    }
}

static void
matrix_selection(void)
{
    char clip[32];
    int n;

    plat_clip_put("old", 3);
    check(edit_enabled(CMD_SELECT_ALL) && edit_enabled(CMD_PRP_SELECT_DOCUMENT)
              && !edit_enabled(CMD_COPY) && !edit_enabled(CMD_CLEAR),
          "Empty page selection allows Select All only");
    type_key_with_modifiers(GrKey_Control_A, GRKBS_CTRL);
    matrix_pump(3);
    check(matrix.selected == 5 && edit_enabled(CMD_COPY) && edit_enabled(CMD_CLEAR)
              && !edit_enabled(CMD_CUT) && !matrix.copies
              && plat_clip_get(clip, sizeof(clip)) == 3 && !memcmp(clip, "old", 3),
          "Ctrl+A selects remote field without touching the clipboard");
    matrix.text_size = sizeof(selected_text) - 1;
    type_key_with_modifiers(GrKey_Control_C, GRKBS_CTRL);
    matrix_pump(3);
    n = plat_clip_get(clip, sizeof(clip));
    check(matrix.copies == 1 && n == matrix.text_size
              && !memcmp(clip, selected_text, n),
          "Ctrl+C copies actual UTF-8 bytes including tabs and line breaks");
    invoke_edit(CMD_PRP_SELECT_DOCUMENT);
    matrix_pump(3);
    check(matrix.selected == 42, "Select Document overrides remote field focus");
    matrix.text_size = PLAT_CLIP_MAX_CHARS + 1;
    invoke_edit(CMD_COPY);
    matrix_pump(3);
    n = plat_clip_get(clip, sizeof(clip));
    check(matrix.copies == 2 && n == sizeof(selected_text) - 1
              && !memcmp(clip, selected_text, n),
          "Oversized Copy preserves clipboard");
    matrix.text_size = 0;
    invoke_edit(CMD_COPY);
    matrix_pump(3);
    n = plat_clip_get(clip, sizeof(clip));
    check(matrix.copies == 3 && n == sizeof(selected_text) - 1
              && !memcmp(clip, selected_text, n),
          "Empty Copy preserves clipboard");
    invoke_edit(CMD_CLEAR);
    matrix_pump(3);
    check(!matrix.selected && !edit_enabled(CMD_COPY) && !edit_enabled(CMD_CLEAR),
          "Edit Clear collapses the page selection");
    invoke_edit(CMD_SELECT_ALL);
    matrix_pump(3);
    matrix.text_size = PLAT_CLIP_MAX_CHARS;
    invoke_edit(CMD_COPY);
    matrix_pump(3);
    check(matrix.copies == 4 && GrGetClipBoardLen(NULL) == PLAT_CLIP_MAX_CHARS,
          "Copy accepts the exact clipboard limit");
    matrix.text_size = sizeof(selected_text) - 1;
    matrix.hold = 1;
    invoke_edit(CMD_COPY);
    matrix_pump(2);
    check(matrix.copies == 5 && !edit_enabled(CMD_COPY),
          "Copy cannot overlap a pending reply");
    type_key_with_modifiers(GrKey_Control_L, GRKBS_CTRL);
    type_key_with_modifiers(GrKey_Control_A, GRKBS_CTRL);
    type_key_with_modifiers(GrKey_Control_C, GRKBS_CTRL);
    matrix.hold = 0;
    matrix_pump(3);
    n = plat_clip_get(clip, sizeof(clip));
    check(matrix.copies == 5 && !edit_enabled(CMD_PRP_SELECT_DOCUMENT) && n == 14
              && !memcmp(clip, "/tests/updates", 14),
          "Late page text leaves a newer address copy intact");
}

static int
matrix_files(void)
{
    FolderListing files = {0};
    const char *path = "C:/APPDATA/KYUSHIKI.APP/CACHE";
    int count;

    if (!fs_exists(path)) return 0;
    if (fs_listing_read(&files, path)) return -1;
    count = files.n;
    fs_listing_clear(&files);
    return count;
}

static void
matrix_push(int id)
{
    matrix.id = id;
    matrix.blue[id] = 1;
    matrix.step = 0;
    matrix.reply = SW_PATCH;
    matrix_pump(2);
}

static unsigned long
matrix_switch(int id, int x, int y, UiColor before, UiColor after, int chunks)
{
    unsigned long start = GrMsecTime(), elapsed;
    unsigned long paint, waited = 0;
    int requests = matrix.full, passes = 1;

    /* Time until the payload actually arrives, independent of batch size. */
    matrix.timed = chunks != 0;
    matrix.remaining = chunks ? matrix.payload : 0;
    type_key_with_modifiers('1' + id, GRKBS_CTRL);
    while (matrix.remaining && passes <= chunks) {
        unsigned long now = GrMsecTime(), until = now + 1000;

        while ((long)(app_module_wake(DF_APP_WORK_NORMAL, until) - GrMsecTime()) > 0
               && (long)(until - GrMsecTime()) > 0) {
            plat_pause_ms(1);
        }
        waited += GrMsecTime() - now;
        app_module_tick(DF_APP_WORK_NORMAL, GrMsecTime());
        passes++;
    }
    matrix.timed = 0;
    paint = GrMsecTime();
    ui_frame();
    elapsed = GrMsecTime() - start;
    if (chunks) {
        fprintf(report,
                "Restore chunks=%d passes=%d read_ms=%lu wait_ms=%lu paint_ms=%lu\n",
                matrix.chunks, passes, matrix.read_ms, waited, GrMsecTime() - paint);
        check(!matrix.remaining && matrix.chunks == chunks && passes < chunks,
              "Adaptive restore batches reads and delivers the full payload");
    }
    check(GrPixel(x + 10, y + 10) == before && matrix.full == requests
              && ui_cursor_at(x + 140, y + 32) == UI_CUR_NORMAL,
          "Restored red preview paints before REFRESH");
    matrix_pump(4 * chunks + 8);
    ui_frame();
    check(GrPixel(x + 10, y + 10) == after && matrix.full == requests + 1
              && ui_cursor_at(x + 140, y + 32) == UI_CUR_HAND,
          "Exactly one full refresh matches the active swatch");
    return elapsed;
}

/* A server roster can replace pages even when the local Close action
 * is unavailable. Keep page zero, retire IDs 1, 2 and 3 in order. */
static void
matrix_replace(void)
{
    matrix.replaced++;
    matrix.step = 0;
    matrix.reply = SW_LIST;
    matrix_pump(2);
}

static void
matrix_interruptions(UiWindow *doc, int chunks, int x, int y, UiColor red)
{
    int writes = matrix.writes, reads;

    /* Keep interruptions reproducible even on a very fast host. */
    matrix.slow = 1;
    set_prp_preference(7, 1, 1);
    matrix_pump(1);
    check(matrix.writes == writes + 1, "Start saving least recently selected page 1");
    matrix.slow = 0;
    matrix_replace();
    matrix_pump(14 * chunks);
    check(matrix_files() == 6 && matrix.writes == writes + 7,
          "Closing during save retires the provisional file");
    reads = matrix.reads;
    matrix.slow = 1;
    type_key_with_modifiers('2', GRKBS_CTRL);
    matrix.slow = 0;
    check(matrix.reads == reads + 1, "Start restoring page 2");
    matrix_replace();
    matrix_pump(4 * chunks);
    check(matrix_files() == 5 && matrix.full == 9,
          "Closing during restore discards the partial read");
    type_key_with_modifiers('1', GRKBS_CTRL);
    matrix_pump(4 * chunks);
    matrix_push(3);
    matrix.hold = 1;
    type_key_with_modifiers('2', GRKBS_CTRL);
    matrix_pump(4 * chunks);
    ui_frame();
    matrix_pump(3);
    check(matrix.id == 3 && matrix.full == 10, "Hold recovery response for page 3");
    matrix.hold = 0;
    matrix_replace();
    matrix_pump(4 * chunks);
    type_key_with_modifiers('8', GRKBS_CTRL);
    matrix_pump(4 * chunks);
    ui_frame();
    check(!strcmp(doc->title, "Updates 10 - Kyushiki") && matrix.id == 10
              && matrix.full == 11 && !matrix.unexpected
              && GrPixel(x + 10, y + 10) == red && matrix_files() == 5,
          "Closing during refresh lets a new ID reuse the slot with its own image");
}

static void
test_swap_mode(int screen, int depth)
{
    int height = screen * 3 / 4, i, slot, x, y, w, h, chunks, before, reads, writes;
    unsigned long all, one, zero, ram_ms, disk_ms, packed, baseline;
    AppStorage store = {0};
    UiWindow *doc;
    UiColor red, blue;
    char path[20];
    FILE *fp;

    memset(&matrix, 0, sizeof(matrix));
    fprintf(report, "Mode %d x %d depth %d\n", screen, height, depth);
    fflush(report);
    check(app_set_video(screen, height, depth) && GrScreenX() == screen
              && GrScreenY() == height
              && finder_bpp_label(finder_screen_bpp()) == depth,
          "Requested native display mode");
    if (failures) return;
    snprintf(path, sizeof(path), "S%d.DAT", screen);
    fp = fopen(path, "rb");
    check(fp != NULL, "Open Updates fixtures");
    if (!fp) return;
    for (i = 0; i < 3; i++) {
        check(fread(&matrix.size[i], 4, 1, fp) == 1 && matrix.size[i] > 0
                  && matrix.size[i] <= sizeof(matrix.data[i])
                  && fread(matrix.data[i], 1, matrix.size[i], fp) == matrix.size[i],
              "Read bounded PNG");
    }
    fclose(fp);
    if (failures) return;
    check(!app_storage_set(&store, KYU_ID, "protocol", "prp")
              && !app_storage_set(&store, KYU_ID, "prp_host", "home:4173")
              && !app_storage_set(&store, KYU_ID, "prp_level", "2")
              && (depth != 4
                  || !app_storage_set(&store, KYU_ID, "window", "20,40,440,280,1"))
              && !app_storage_set(&store, KYU_ID, "prp_mouse", "off")
              && !app_storage_set(&store, KYU_ID, "prp_inactive_tabs", "all")
              && !app_storage_commit(&store, KYU_ID),
          "Stage Level 2 profile");
    app_storage_dispose(&store);
    baseline = plat_block_direct_bytes();
    matrix.screen = screen;
    matrix.width = screen - 6 - UI_SCROLL_W;
    matrix.height = height - 101;
    app_launch_id(KYU_ID);
    slot = ui_window_front();
    if (slot < 0 || !app_module_loaded(KYU_ID)) {
        check(0, "Launch Kyushiki bundle");
        return;
    }
    doc = &ui_get()->windows[slot];
    check(doc->zoomed,
          "Start maximized and keep maximized state across color depth changes");
    menus_apply_front();
    matrix_pump(3);
    ui_frame();
    ui_window_scroll_rect(doc, &x, &y, &w, &h);
    check(w == matrix.width && h == matrix.height && matrix.decodes == 1,
          "Decode first maximized viewport");
    fprintf(report, "Viewport %d x %d decoded %d title %s\n", w, h, matrix.decodes,
            doc->title);
    fflush(report);
    if (failures) goto done;
    packed = ((unsigned long)w * h * depth + 7) / 8;
    matrix.payload = packed;
    chunks = (packed + 16383) / 16384;
    red = GrPixel(x + 10, y + 10);
    menus_apply_front();
    menus_handle_command(CMD_PRP_LIST);
    matrix_pump(2);
    for (i = 1; i < 8; i++) {
        type_key_with_modifiers('1' + i, GRKBS_CTRL);
        matrix_pump(3);
    }
    ui_frame();
    all = kyu_bytes();
    check(matrix.decodes == 8 && matrix.full == 7 && !matrix_files() && !matrix.writes
              && !strcmp(doc->title, "Updates 7 - Kyushiki"),
          "All keeps eight pictures");
    fprintf(report, "All %lu peak %lu decoded %d full %d title %s\n", all, matrix.peak,
            matrix.decodes, matrix.full, doc->title);
    fflush(report);
    if (failures) goto done;
    if (screen == 640 && depth == 4) {
        matrix_selection();
    }
    set_prp_preference(7, 2, 1);
    matrix_pump(12 * chunks + 12);
    one = kyu_bytes();
    check(matrix_files() == 6 && matrix.writes == 6 && matrix.reads == 6 && one < all,
          "One inactive resident and six verified saves");
    matrix_push(7);
    ui_frame();
    blue = GrPixel(x + 10, y + 10);
    check(red != blue && ui_cursor_at(x + 140, y + 32) == UI_CUR_HAND,
          "Continuously rendered control applies the blue patch");
    before = matrix.decodes;
    reads = matrix.reads;
    writes = matrix.writes;
    for (i = 0; i < 3; i++) {
        matrix_push(0);
        matrix_push(6);
    }
    check(matrix.decodes == before && matrix.reads == reads && matrix.writes == writes
              && matrix.full == 7 && matrix.frames == before + 6,
          "Six inactive updates skip decoding and disk work");
    ram_ms = matrix_switch(6, x, y, red, blue, 0);
    disk_ms = matrix_switch(0, x, y, red, blue, chunks);
    matrix_push(0);
    ui_frame();
    check(GrPixel(x + 10, y + 10) == blue
              && ui_cursor_at(x + 140, y + 32) == UI_CUR_HAND
              && matrix.decodes == before + 3,
          "Restored tab applies the next patch and matches the control");
    check(matrix_files() == 6 && matrix.reads == matrix.writes + 1,
          "Disk switch reads one picture");
    type_key_with_modifiers('7', GRKBS_CTRL);
    matrix_pump(4);
    check(matrix.full == 9, "Clean switch needs no refresh");
    set_prp_preference(7, 1, 1);
    matrix_pump(2 * chunks + 6);
    zero = kyu_bytes();
    check(matrix_files() == 7 && zero < one && all - zero >= 7 * packed,
          "Zero frees at least seven packed images");
    fprintf(
        report,
        "SWAP %dx%d %dbpp packed=%lu all=%lu one=%lu zero=%lu peak=%lu writes=%d reads=%d skipped=%d full=%d ram_ms=%lu disk_ms=%lu\n",
        screen, height, depth, packed, all, one, zero, matrix.peak, matrix.writes,
        matrix.reads - matrix.writes, matrix.frames - matrix.decodes, matrix.full - 7,
        ram_ms, disk_ms);
    fflush(report);
    set_prp_preference(7, 0, 1);
    matrix_pump(7 * chunks + 8);
    check(!matrix_files() && matrix.reads == matrix.writes + 8 && !matrix.unexpected
              && matrix.full == 9,
          "All restores seven files without VIEW or another refresh");
    if (screen == 640 && depth == 4 && !failures) {
        matrix_interruptions(doc, chunks, x, y, red);
    }

done:
    close_page(slot);
    check(matrix.connections == 1 && !matrix_files() && !app_module_loaded(KYU_ID)
              && plat_block_direct_bytes() == baseline,
          "One connection, then release cache, module and direct blocks");
    matrix.screen = 0;
    fflush(report);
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

    report = fopen("KYUAPP.OUT", "w");
    if (report == NULL) {
        return 1;
    }
    plat_set_exe(argv[0]);
    plat_log_open("KYUAPP.LOG");
    if (plat_init() != 0) return 1;
    if (argc > 1 && atoi(argv[1]) > 640) {
        extern GrFrameDriver _GrFrameDriverRAM4;
        int width = atoi(argv[1]);

        /* DOSBox-X VESA lacks the larger planar modes. RAM4 has no
         * video partner, so use RAM4 itself for the back buffer. */
        _GrFrameDriverRAM4.rmode = GR_frameRAM4;
        _GrFrameDriverRAM4.bltv2r = _GrFrameDriverRAM4.bitblt;
        _GrFrameDriverRAM4.bltr2v = _GrFrameDriverRAM4.bitblt;
        if (!GrSetDriver("memory")
            || !GrSetMode(GR_width_height_bpp_graphics, width, width * 3 / 4, 4))
            return 1;
    } else if (!finder_set_mode(640, 480)) {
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
    if (argc > 1) {
        test_swap_mode(atoi(argv[1]), 4);
        if (!failures) {
            test_swap_mode(atoi(argv[1]), 8);
        }
        if (!failures && atoi(argv[1]) == 800) {
            test_swap_mode(800, 16);
            if (!failures && finder_mode_has(800, 600, 24)) {
                test_swap_mode(800, 24);
            }
            if (!failures) {
                test_swap_mode(800, 32);
            }
        }
        goto finish;
    }
    {
        char user[16] = "demo", password[16] = "unused";

        check(ui_authenticate("Example login", "Test account", user, user, sizeof(user),
                              password, sizeof(password), NULL, NULL)
                  && !strcmp(user, "demo") && !*password,
              "Login keeps the supplied username and starts with an empty password");
    }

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
    check(front >= 0 && ui->windows[front].w == 432 && ui->windows[front].h == 268
              && ui->windows[front].x == (UI_SCREEN_W - 432) / 2
              && ui->windows[front].y == (UI_SCREEN_H - 268) / 2,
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
    check(strcmp(ui->menu_context, "Kyushiki (Web renderer)") == 0 && file != NULL
              && options != NULL && file->nitems >= 4 && file->items[0].disabled
              && file->items[0].command == CMD_KYU_STATS
              && file->items[1].command == CMD_KYU_DEBUG
              && file->items[3].command == CMD_CLOSE,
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
    check(file != NULL && file->nitems >= 4 && !file->items[0].disabled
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
    test_bookmarks(&ui->windows[page]);
    test_display_change(&ui->windows[page]);
    test_indexed_repaint(&ui->windows[page]);
    test_speed_menu();
    type_key_with_modifiers(GrKey_Control_I, GRKBS_CTRL);
    front = ui_window_front();
    menus_apply_front();
    file = menu_named("File");
    options = menu_named("Options");
    check(front >= 0 && strcmp(ui->windows[front].title, "Statistics") == 0
              && strcmp(ui->menu_context, "Kyushiki (Web renderer)") == 0
              && file != NULL && options != NULL && file->nitems >= 4
              && file->items[0].command == CMD_KYU_STATS
              && file->items[1].command == CMD_KYU_DEBUG
              && file->items[3].command == CMD_CLOSE,
          "Statistics keeps the Kyushiki menu");
    menus_handle_command(CMD_KYU_BOOKMARKS);
    check(count_titled("Bookmarks", UI_WK_DIALOG) == 1,
          "Statistics can raise Bookmarks");
    close_page(page);
    check(count_titled("Bookmarks", UI_WK_DIALOG) == 0
              && count_titled("Statistics", UI_WK_DIALOG) == 0
              && count_titled("Kyushiki", UI_WK_DOCUMENT) == 0
              && count_titled("Settings", UI_WK_DIALOG) == 0
              && !app_module_loaded(KYU_ID) && plat_block_direct_bytes() == baseline,
          "closing Kyushiki closes Statistics and releases its raster and decoder");

    test_window_restore();
    test_prp_window();
    test_prp_close();
    test_prp_pages();
finish:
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
